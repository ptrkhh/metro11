#include "apps.h"
#include <shlobj.h>
#include <shobjidl.h>
#include <propkey.h>
#include <propsys.h>
#include <appmodel.h>
#include <winrt/base.h>
#include <atomic>
#include <chrono>
#include <mutex>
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

std::optional<uint32_t> ManifestTileColor(const App& a) {   // packaged apps: the manifest's BackgroundColor
    const size_t bang = a.id.find(L'!');
    if (a.packageFullName.empty() || bang == std::wstring::npos) return std::nullopt;
    UINT32 length = 0;
    GetPackagePathByFullName(a.packageFullName.c_str(), &length, nullptr);
    std::wstring folder(length, L'\0');
    if (!length || GetPackagePathByFullName(a.packageFullName.c_str(), &length, folder.data()) != ERROR_SUCCESS)
        return std::nullopt;
    folder.resize(wcslen(folder.c_str()));
    const auto xml = ReadWholeFile(std::filesystem::path(folder) / L"AppxManifest.xml");
    if (!xml) return std::nullopt;
    const auto value = ManifestBackground(*xml, std::wstring_view(a.id).substr(bang + 1));
    return value ? ManifestColor(*value) : std::nullopt;
}
}   // namespace

void RefreshApps(HWND notify, std::vector<std::wstring> withIcons) {
    if (g_busy.exchange(true)) return;   // ponytail: one refresh at a time; Start asks again at its next opening
    const auto previous = Apps();
    std::thread([notify, withIcons = std::move(withIcons), previous] {
        try {
            winrt::init_apartment(winrt::apartment_type::multi_threaded);   // the shell's items, off the UI thread
            const auto start = std::chrono::steady_clock::now();
            std::vector<App> apps = List();
            int loaded = 0;
            for (App& a : apps) {
                bool wanted = false;
                for (const std::wstring& id : withIcons) wanted = wanted || SameText(id, a.id);
                if (!wanted) continue;
                if (const App* old = FindApp(*previous, a.id); old && old->icon) {   // already loaded
                    a.icon = old->icon;
                    a.tileColor = old->tileColor;
                    continue;
                }
                std::optional<uint32_t> color;
                if (Pixels icon = Icon(a.id); !icon.Empty()) {
                    color = IconColor(icon.bgra.data(), icon.w, icon.h);
                    a.icon = std::make_shared<const Pixels>(std::move(icon));
                }
                a.tileColor = ManifestTileColor(a).value_or(color.value_or(0));
                ++loaded;
            }
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
            Log("apps: %zu apps, %d new icons, in %.0f ms", apps.size(), loaded, ms);
            if (!apps.empty()) {   // empty: the shell isn't ready or failed; an empty list would drop every pinned tile
                const std::lock_guard lock(g_lock);
                g_apps = std::make_shared<const std::vector<App>>(std::move(apps));
            }
        } catch (...) {   // out of memory, say (std::bad_alloc): the previous list stays
            Log("apps: can't list the apps");
        }
        g_busy = false;
        PostMessageW(notify, kAppsMessage, 0, 0);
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
