#include "apps.h"
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <propkey.h>
#include <propsys.h>
#include <appmodel.h>
#include <winrt/base.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <mutex>
#include <optional>
#include <thread>
#include "files.h"
#include "same_text.h"
#include "tile_color.h"

namespace {
std::mutex g_lock;
std::shared_ptr<const std::vector<App>> g_apps = std::make_shared<const std::vector<App>>();
std::atomic<bool> g_busy{false};

std::wstring Take(PWSTR s) {   // a CoTaskMem string
    std::wstring r = s ? s : L"";
    CoTaskMemFree(s);
    return r;
}

std::wstring StringProp(IShellItem2* item, const PROPERTYKEY& key) {
    PWSTR s = nullptr;
    return SUCCEEDED(item->GetString(key, &s)) ? Take(s) : L"";
}

std::vector<App> List() {
    std::vector<App> apps;
    winrt::com_ptr<IShellItem> folder;
    if (FAILED(SHGetKnownFolderItem(FOLDERID_AppsFolder, KF_FLAG_DEFAULT, nullptr, IID_PPV_ARGS(folder.put())))) return apps;
    winrt::com_ptr<IEnumShellItems> items;
    if (FAILED(folder->BindToHandler(nullptr, BHID_EnumItems, IID_PPV_ARGS(items.put())))) return apps;
    PROPERTYKEY packageKey{};   // not in propkey.h; resolved by name
    PSGetPropertyKeyFromName(L"System.AppUserModel.PackageFullName", &packageKey);
    HRESULT hr = S_OK;
    for (winrt::com_ptr<IShellItem> item; (hr = items->Next(1, item.put(), nullptr)) == S_OK; item = nullptr) {
        App a;
        PWSTR s = nullptr;
        if (SUCCEEDED(item->GetDisplayName(SIGDN_PARENTRELATIVEPARSING, &s))) a.id = Take(s);
        if (SUCCEEDED(item->GetDisplayName(SIGDN_NORMALDISPLAY, &s))) a.name = Take(s);
        if (const auto item2 = item.try_as<IShellItem2>()) {
            a.exe = StringProp(item2.get(), PKEY_Link_TargetParsingPath);
            a.arguments = StringProp(item2.get(), PKEY_Link_Arguments);
            a.packageFullName = StringProp(item2.get(), packageKey);
        }
        if (a.exe.starts_with(L"::")) a.exe.clear();   // a shell folder (File Explorer), not a program
        if (!a.id.empty()) apps.push_back(std::move(a));
    }
    if (hr != S_FALSE) {   // it broke off (S_FALSE is the end): no list rather than half of one
        Log("apps: the list broke off after %zu apps (0x%08lx)", apps.size(), static_cast<unsigned long>(hr));
        return {};
    }
    return apps;
}

Pixels Icon(const std::wstring& id) {   // unplated, kIconPx square, premultiplied (research, 2026-12-19)
    Pixels p;
    winrt::com_ptr<IShellItemImageFactory> factory;
    if (FAILED(SHCreateItemFromParsingName((L"shell:AppsFolder\\" + id).c_str(), nullptr, IID_PPV_ARGS(factory.put()))))
        return p;
    HBITMAP bitmap = nullptr;
    if (FAILED(factory->GetImage({kIconPx, kIconPx}, SIIGBF_ICONONLY, &bitmap)) || !bitmap) return p;
    DIBSECTION dib{};
    if (GetObjectW(bitmap, sizeof dib, &dib) == sizeof dib && dib.dsBm.bmBitsPixel == 32 && dib.dsBm.bmBits) {
        p.w = dib.dsBm.bmWidth;
        p.h = dib.dsBm.bmHeight;
        p.bgra.resize(size_t(p.w) * p.h * 4);
        const auto* bits = static_cast<const uint8_t*>(dib.dsBm.bmBits);
        const bool bottomUp = dib.dsBmih.biHeight > 0;
        for (int y = 0; y < p.h; ++y)
            memcpy(&p.bgra[size_t(y) * p.w * 4], bits + size_t(bottomUp ? p.h - 1 - y : y) * dib.dsBm.bmWidthBytes,
                   size_t(p.w) * 4);
    }
    DeleteObject(bitmap);
    return p;
}

void LoadIcon(App& a) {   // and its tile colour and web address
    std::optional<uint32_t> color;
    if (Pixels icon = Icon(a.id); !icon.Empty()) {
        color = IconColor(icon.bgra.data(), icon.w, icon.h);
        a.icon = std::make_shared<const Pixels>(std::move(icon));
    }
    const size_t bang = a.id.find(L'!');
    if (!a.packageFullName.empty() && bang != std::wstring::npos)
        if (const auto xml = PackageManifest(a.packageFullName)) {
            const std::wstring_view id = std::wstring_view(a.id).substr(bang + 1);
            if (const auto value = ManifestBackground(*xml, id))
                if (const auto its = ManifestColor(*value)) color = its;
            a.webAddress = ManifestStartAddress(*xml, id).value_or(L"");
        }
    a.tileColor = color.value_or(0);
}

int64_t Created(const std::wstring& path) {   // Unix time; 0: no such file or folder
    WIN32_FILE_ATTRIBUTE_DATA d{};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &d)) return 0;
    const int64_t ticks = int64_t(d.ftCreationTime.dwHighDateTime) << 32 | d.ftCreationTime.dwLowDateTime;
    return std::max(int64_t(0), (ticks - 116444736000000000) / 10000000);   // 100 ns ticks since 1601
}

struct Shortcut {
    std::wstring name;   // as Windows shows it, which can differ from the file's
    int64_t created = 0;
};
std::vector<Shortcut> Shortcuts() {
    std::vector<Shortcut> all;
    for (const std::filesystem::path& file : StartMenuShortcuts()) {
        SHFILEINFOW info{};
        if (SHGetFileInfoW(file.c_str(), 0, &info, sizeof info, SHGFI_DISPLAYNAME))
            all.push_back({info.szDisplayName, Created(file)});
    }
    return all;
}

// The install dates still missing: a packaged app's data folder was made then (Windows' own Package.InstalledDate is
// also the last update's), another app's shortcut.
void AddDates(std::vector<App>& apps) {
    const std::wstring packages = KnownFolder(FOLDERID_LocalAppData) + L"\\Packages\\";
    std::optional<std::vector<Shortcut>> shortcuts;   // only read if an app needs them
    for (App& a : apps) {
        if (a.installed) continue;
        if (!a.packageFullName.empty()) {
            a.installed = Created(packages + a.id.substr(0, a.id.find(L'!')));   // <family name>!<app>
            continue;
        }
        if (!shortcuts) shortcuts = Shortcuts();
        for (const Shortcut& s : *shortcuts)
            if (SameText(s.name, a.name)) a.installed = std::max(a.installed, s.created);
    }
}

void Publish(HWND notify, std::vector<App> apps, bool dated) {
    auto list = std::make_shared<const std::vector<App>>(std::move(apps));
    {
        const std::lock_guard lock(g_lock);
        g_apps.swap(list);
    }
    PostMessageW(notify, kAppsMessage, dated, 0);
}
}   // namespace

void RefreshApps(HWND notify, std::vector<std::wstring> pinned) {
    if (g_busy.exchange(true)) return;   // ponytail: one refresh at a time; Start asks again at its next opening
    // Quitting doesn't wait for the thread: it ends with the process, wherever it is (RunApp's _exit).
    std::thread([notify, pinned = std::move(pinned), previous = Apps()]() mutable {
        try {
            winrt::init_apartment(winrt::apartment_type::multi_threaded);   // the shell's items, off the UI thread
            const auto start = std::chrono::steady_clock::now();
            const auto ms = [&] { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count(); };
            std::vector<App> apps = List();
            if (apps.empty()) {   // the shell isn't ready or failed; an empty list would drop every pinned tile
                Log("apps: nothing listed, in %.0f ms", ms());
            } else {
                for (App& a : apps)
                    if (const App* old = FindApp(*previous, a.id)) {
                        a.icon = old->icon;
                        a.tileColor = old->tileColor;
                        a.webAddress = old->webAddress;
                        a.installed = old->installed;
                    }
                if (previous->empty()) Publish(notify, apps, false);   // Start needn't stay empty until the icons are there
                if (pinned.empty()) {
                    const StartLayout pins = FirstRunPins(apps);
                    for (const Tile& t : pins.groups[0].tiles) pinned.push_back(t.app);
                }
                int loaded = 0;
                for (App& a : apps) {
                    if (a.icon || std::none_of(pinned.begin(), pinned.end(), [&](const std::wstring& id) { return SameText(id, a.id); }))
                        continue;
                    LoadIcon(a);
                    ++loaded;
                }
                Publish(notify, apps, false);
                Log("apps: %zu apps, %d new icons, in %.0f ms", apps.size(), loaded, ms());

                AddDates(apps);
                const auto dated = std::count_if(apps.begin(), apps.end(), [](const App& a) { return a.installed != 0; });
                Log("apps: %d dates, after %.0f ms", int(dated), ms());
                if (std::any_of(apps.begin(), apps.end(), [](const App& a) { return !a.icon; })) {
                    Publish(notify, apps, true);   // what is new and the order by date don't wait for the icons
                    loaded = 0;
                    for (App& a : apps) {
                        if (a.icon) continue;
                        LoadIcon(a);
                        ++loaded;
                    }
                    Log("apps: %d more icons, after %.0f ms", loaded, ms());
                }
                Publish(notify, std::move(apps), true);
            }
        } catch (...) {   // out of memory, say (std::bad_alloc): the last list published stays
            Log("apps: can't list the apps");
        }
        g_busy = false;
        winrt::uninit_apartment();
    }).detach();
}

std::shared_ptr<const std::vector<App>> Apps() {
    const std::lock_guard lock(g_lock);
    return g_apps;
}

const App* FindApp(const std::vector<App>& apps, std::wstring_view id) {
    for (const App& a : apps)
        if (SameText(a.id, id)) return &a;
    return nullptr;
}

std::wstring KnownFolder(const KNOWNFOLDERID& id) {
    PWSTR s = nullptr;
    const HRESULT hr = SHGetKnownFolderPath(id, KF_FLAG_DEFAULT, nullptr, &s);
    std::wstring path = Take(s);   // to be freed also when it failed
    return SUCCEEDED(hr) ? path : L"";
}

std::vector<std::filesystem::path> StartMenuShortcuts() {
    std::vector<std::filesystem::path> all;
    for (const KNOWNFOLDERID& id : {FOLDERID_StartMenu, FOLDERID_CommonStartMenu}) {
        std::error_code ec;
        std::filesystem::recursive_directory_iterator it(KnownFolder(id), std::filesystem::directory_options::skip_permission_denied, ec);
        for (; !ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
            const std::wstring type = it->path().extension();
            if (SameText(type, L".lnk") || SameText(type, L".url")) all.push_back(it->path());
        }
    }
    return all;
}

std::optional<std::string> PackageManifest(const std::wstring& packageFullName) {
    UINT32 length = 0;
    GetPackagePathByFullName(packageFullName.c_str(), &length, nullptr);
    std::wstring folder(length, L'\0');
    if (!length || GetPackagePathByFullName(packageFullName.c_str(), &length, folder.data()) != ERROR_SUCCESS)
        return std::nullopt;
    folder.resize(wcslen(folder.c_str()));
    return ReadWholeFile(std::filesystem::path(folder) / L"AppxManifest.xml");
}

StartLayout FirstRunPins(const std::vector<App>& apps) {
    std::vector<AppName> names;
    for (const App& a : apps) names.push_back({a.id, a.name});
    return FirstRunLayout(names);
}
