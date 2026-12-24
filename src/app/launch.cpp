#include "launch.h"
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <propkey.h>
#include <dwmapi.h>
#include <appmodel.h>
#include <tlhelp32.h>
#include <winrt/base.h>
#include <algorithm>
#include <filesystem>
#include <string>
#include <thread>
#include <utility>
#include "files.h"
#include "maximizer.h"
#include "same_text.h"
#include "ui.h"

namespace {
bool IsClass(HWND w, const wchar_t* name) {
    wchar_t cls[64] = L"";
    return GetClassNameW(w, cls, 64) && wcscmp(cls, name) == 0;
}

std::wstring WindowAumid(HWND w) {   // an explicit AppUserModelID on the window (Edge, PWAs, UWP frames)
    winrt::com_ptr<IPropertyStore> store;
    if (FAILED(SHGetPropertyStoreForWindow(w, IID_PPV_ARGS(store.put())))) return {};
    PROPVARIANT v;
    PropVariantInit(&v);
    std::wstring id;
    if (SUCCEEDED(store->GetValue(PKEY_AppUserModel_ID, &v)) && v.vt == VT_LPWSTR && v.pwszVal) id = v.pwszVal;
    PropVariantClear(&v);
    return id;
}

struct ProcessFacts {
    std::wstring aumid, path;   // a packaged process's AUMID; the image path
};
ProcessFacts FactsOf(HWND w) {
    ProcessFacts f;
    const HWND core = IsClass(w, L"ApplicationFrameWindow") ? FindWindowExW(w, nullptr, L"Windows.UI.Core.CoreWindow", nullptr) : nullptr;
    DWORD pid = 0;
    GetWindowThreadProcessId(core ? core : w, &pid);
    const HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!p) return f;
    wchar_t aumid[APPLICATION_USER_MODEL_ID_MAX_LENGTH] = L"";
    UINT32 length = APPLICATION_USER_MODEL_ID_MAX_LENGTH;
    if (GetApplicationUserModelId(p, &length, aumid) == ERROR_SUCCESS) f.aumid = aumid;   // unpackaged: 15703
    wchar_t path[MAX_PATH * 2] = L"";
    DWORD size = MAX_PATH * 2;
    if (QueryFullProcessImageNameW(p, 0, path, &size)) f.path = path;
    CloseHandle(p);
    return f;
}

bool OnScreen(HWND w) {
    DWORD cloaked = 0;
    return IsWindowVisible(w) && (FAILED(DwmGetWindowAttribute(w, DWMWA_CLOAKED, &cloaked, sizeof cloaked)) || cloaked == 0);
}

bool Candidate(HWND w) {   // a window the user could switch to
    return OnScreen(w) && !GetWindow(w, GW_OWNER) && !ui::IsOurs(w) && !(GetWindowLongPtrW(w, GWL_EXSTYLE) & WS_EX_TOOLWINDOW);
}

bool Belongs(HWND w, const App& app, const std::vector<App>& apps) {
    if (SameText(app.id, L"Microsoft.Windows.Explorer")) return IsClass(w, L"CabinetWClass");   // answers none of the rest
    if (const std::wstring id = WindowAumid(w); !id.empty() && FindApp(apps, id)) return SameText(id, app.id);
    const ProcessFacts f = FactsOf(w);
    if (!f.aumid.empty() && FindApp(apps, f.aumid)) return SameText(f.aumid, app.id);
    return !f.path.empty() && SameText(f.path, app.exe);   // no path (unreadable process) matches no app without an exe
}
}   // namespace

HWND FindAppWindow(const App& app, const std::vector<App>& apps) {
    struct Search {
        const App* app;
        const std::vector<App>* apps;
        HWND found = nullptr, topmost = nullptr;
    } search{&app, &apps};
    EnumWindows(
        [](HWND w, LPARAM lp) -> BOOL {   // Z-order: the first match is the most recent; topmost ones come before all others
            auto& s = *reinterpret_cast<Search*>(lp);
            if (!Candidate(w) || !Belongs(w, *s.app, *s.apps)) return TRUE;
            if (GetWindowLongPtrW(w, GWL_EXSTYLE) & WS_EX_TOPMOST) {   // e.g. picture-in-picture: only if there is no other
                if (!s.topmost) s.topmost = w;
                return TRUE;
            }
            s.found = w;
            return FALSE;
        },
        reinterpret_cast<LPARAM>(&search));
    return search.found ? search.found : search.topmost;
}

const App* AppOfWindow(HWND w, const std::vector<App>& apps) {
    if (IsClass(w, L"CabinetWClass")) return FindApp(apps, L"Microsoft.Windows.Explorer");
    if (const App* app = FindApp(apps, WindowAumid(w))) return app;
    const ProcessFacts f = FactsOf(w);
    if (const App* app = FindApp(apps, f.aumid)) return app;
    const std::wstring_view program = std::wstring_view(f.path).substr(f.path.rfind(L'\\') + 1);
    if (program.empty() || SameText(program, L"explorer.exe")) return nullptr;   // also runs the taskbar and the desktop
    const App* found = nullptr;
    for (const App& app : apps) {
        if (!SameText(f.path, app.exe)) continue;
        if (found) return nullptr;   // several run that program (cmd.exe): which one, it doesn't say
        found = &app;
    }
    return found;
}

Switched SwitchTo(HWND w, const std::wstring& name) {
    if (IsIconic(w) && !ShowWindowAsync(w, SW_RESTORE)) {   // async, so a hung app can't freeze Start
        // Minimized, and not ours to restore (an elevated app): launching it is what's left.
        Log("launch: Windows refused to restore %ls (error %lu)", name.c_str(), GetLastError());
        return Switched::No;
    }
    if (ui::Activate(w)) {
        Log("launch: switched to %ls", name.c_str());
        return Switched::Yes;
    }
    Log("launch: Windows refused to switch to %ls (error %lu)", name.c_str(), GetLastError());
    return Switched::Refused;
}

std::vector<HWND> WindowsOnScreen() {
    std::vector<HWND> all;
    EnumWindows(
        [](HWND w, LPARAM lp) -> BOOL {
            if (OnScreen(w)) reinterpret_cast<std::vector<HWND>*>(lp)->push_back(w);
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&all));
    std::sort(all.begin(), all.end());
    return all;
}

LaunchSight LookForApp(const App& app, const std::vector<App>& apps, const std::vector<HWND>& before, HWND came) {
    struct Search {
        const App& app;
        const std::vector<App>& apps;
        const std::vector<HWND>& before;
        LaunchSight sight;
        bool Add(HWND w) {   // one of the app's. False: it fills the screen, so the others don't matter
            sight.settled = FillsScreen(w);
            if (sight.settled || !sight.window) sight.window = w;
            return !sight.settled;
        }
    } search{app, apps, before};
    HWND front = GetForegroundWindow();
    // A window can have the foreground before it shows (a Store app's frame is cloaked until it is ready): not there yet.
    if (front && (!OnScreen(front) || ui::IsOurs(front))) front = nullptr;
    if (front && Belongs(front, app, apps)) {
        search.sight.inFront = front;
        if (!search.Add(front)) return search.sight;
    } else {
        search.sight.other = front;
        if (came && OnScreen(came) && !search.Add(came)) return search.sight;
    }
    EnumWindows(
        [](HWND w, LPARAM lp) -> BOOL {
            auto& s = *reinterpret_cast<Search*>(lp);
            if (std::binary_search(s.before.begin(), s.before.end(), w) || !Candidate(w) || !Belongs(w, s.app, s.apps)) return TRUE;
            return s.Add(w);
        },
        reinterpret_cast<LPARAM>(&search));
    return search.sight;
}

void ShellOpen(std::wstring target, std::wstring name, HWND notify, WPARAM launch) {
    AllowSetForegroundWindow(ASFW_ANY);   // now, while the user's tap still gives us the right: what opens may come forward
    std::thread([target = std::move(target), name = std::move(name), notify, launch] {
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);   // ShellExecuteEx asks for COM, STA
        SHELLEXECUTEINFOW sei{sizeof sei};
        sei.fMask = SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI;   // this thread ends right after; no "runas" here: apps start unelevated
        sei.lpFile = target.c_str();
        sei.nShow = SW_SHOWNORMAL;
        if (ShellExecuteExW(&sei)) {
            Log("launch: started %ls", name.c_str());
        } else {
            Log("launch: can't start %ls (error %lu)", name.c_str(), GetLastError());
            if (notify) PostMessageW(notify, kLaunchFailedMessage, launch, 0);
        }
        CoUninitialize();
    }).detach();
}

void FindFile(std::wstring file, HWND notify, LPARAM request) {
    AllowSetForegroundWindow(ASFW_ANY);   // for ShowInFolder, should our window have closed by then
    std::thread([file = std::move(file), notify, request] {
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        PIDLIST_ABSOLUTE item = nullptr;
        const HRESULT hr = SHParseDisplayName(file.c_str(), nullptr, &item, 0, nullptr);
        CoTaskMemFree(item);
        if (FAILED(hr)) Log("launch: can't find %ls (0x%08lx)", file.c_str(), static_cast<unsigned long>(hr));
        PostMessageW(notify, kFolderMessage, SUCCEEDED(hr), request);
        CoUninitialize();
    }).detach();
}

void ShowInFolder(std::wstring file, HWND notify, LPARAM request, HWND splash, WPARAM launch) {
    AllowSetForegroundWindow(ASFW_ANY);   // as in ShellOpen
    std::thread([file = std::move(file), notify, request, splash, launch] {
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        PIDLIST_ABSOLUTE item = nullptr;
        HRESULT hr = SHParseDisplayName(file.c_str(), nullptr, &item, 0, nullptr);
        if (SUCCEEDED(hr)) hr = SHOpenFolderAndSelectItems(item, 0, nullptr, 0);   // no items: `item` itself, in its folder
        CoTaskMemFree(item);
        if (FAILED(hr)) {
            Log("launch: can't show %ls in its folder (0x%08lx)", file.c_str(), static_cast<unsigned long>(hr));
            PostMessageW(notify, kFolderMessage, 0, request);
            if (splash) PostMessageW(splash, kLaunchFailedMessage, launch, 0);
        }
        CoUninitialize();
    }).detach();
}

void RunAsAdmin(App app, HWND owner, LPARAM request) {
    Log("launch: asking Windows to start %ls as administrator", app.name.c_str());
    AllowSetForegroundWindow(ASFW_ANY);   // for a PC that doesn't ask
    std::thread([app = std::move(app), owner, request] {
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        SHELLEXECUTEINFOW sei{sizeof sei};
        sei.fMask = SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI;   // it returns once the app runs, or won't. Windows' question shows all the same
        sei.hwnd = owner;
        sei.lpVerb = L"runas";
        // The program, not its item in the Apps folder: for that one Windows builds the whole right-click menu, and an add-on in
        // it can hang (OneDrive's does, for a program in its folder).
        const std::wstring folder = std::filesystem::path(app.exe).parent_path();
        sei.lpFile = app.exe.c_str();
        sei.lpParameters = app.arguments.c_str();
        sei.lpDirectory = folder.c_str();
        sei.nShow = SW_SHOWMAXIMIZED;   // we can't maximize an elevated window, but the program can
        const bool started = ShellExecuteExW(&sei) != FALSE;
        const DWORD error = started ? 0 : GetLastError();
        if (started) {
            AllowSetForegroundWindow(ASFW_ANY);   // again: the answer to the question ended the first one
            Log("launch: started %ls as administrator", app.name.c_str());
        } else if (error == ERROR_CANCELLED) {
            Log("launch: %ls not started as administrator: the user said no", app.name.c_str());
        } else {
            Log("launch: can't start %ls as administrator (error %lu)", app.name.c_str(), error);
        }
        const AdminResult result = started ? AdminResult::Started : error == ERROR_CANCELLED ? AdminResult::SaidNo : AdminResult::Failed;
        PostMessageW(owner, kAdminMessage, WPARAM(result), request);
        CoUninitialize();
    }).detach();
}

bool IsAdminQuestion(HWND window) {
    DWORD pid = 0;
    const DWORD thread = GetWindowThreadProcessId(window, &pid);
    // consent.exe runs as SYSTEM, so this is refused, and its name comes from a list of all processes.
    if (const HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)) {
        CloseHandle(process);
        return false;
    }
    if (GetLastError() != ERROR_ACCESS_DENIED) return false;   // the window is gone
    // One change of the foreground asks twice, and Windows uses a closed window's handle again: then the thread is another one.
    static HWND lastWindow = nullptr;
    static DWORD lastThread = 0, lastPid = 0;
    static bool last = false;
    if (window == lastWindow && thread == lastThread && pid == lastPid) return last;
    const HANDLE all = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (all == INVALID_HANDLE_VALUE) return false;
    PROCESSENTRY32W p{sizeof p};
    bool found = false;
    for (BOOL more = Process32FirstW(all, &p); more && !found; more = Process32NextW(all, &p))
        found = p.th32ProcessID == pid && SameText(p.szExeFile, L"consent.exe");
    CloseHandle(all);
    lastWindow = window;
    lastThread = thread;
    lastPid = pid;
    return last = found;
}
