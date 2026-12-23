#include "launch.h"
#include <shellapi.h>
#include <shobjidl.h>
#include <propkey.h>
#include <dwmapi.h>
#include <appmodel.h>
#include <winrt/base.h>
#include <string>
#include <thread>
#include <utility>
#include "files.h"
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
ProcessFacts FactsOf(DWORD pid) {
    ProcessFacts f;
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

bool Candidate(HWND w) {   // a window the user could switch to
    if (!IsWindowVisible(w) || GetWindow(w, GW_OWNER) || ui::IsOurs(w)) return false;
    if (GetWindowLongPtrW(w, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) return false;
    DWORD cloaked = 0;
    return FAILED(DwmGetWindowAttribute(w, DWMWA_CLOAKED, &cloaked, sizeof cloaked)) || cloaked == 0;
}

bool Belongs(HWND w, const App& app, const std::vector<App>& apps) {
    if (SameText(app.id, L"Microsoft.Windows.Explorer")) return IsClass(w, L"CabinetWClass");   // answers none of the rest
    if (const std::wstring id = WindowAumid(w); !id.empty() && FindApp(apps, id)) return SameText(id, app.id);
    const HWND core = IsClass(w, L"ApplicationFrameWindow") ? FindWindowExW(w, nullptr, L"Windows.UI.Core.CoreWindow", nullptr) : nullptr;
    DWORD pid = 0;
    GetWindowThreadProcessId(core ? core : w, &pid);
    const ProcessFacts f = FactsOf(pid);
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

void LaunchOrSwitch(const App& app, const std::vector<App>& apps, bool newWindow) {
    if (const HWND w = newWindow ? nullptr : FindAppWindow(app, apps)) {
        if (!IsIconic(w) || ShowWindowAsync(w, SW_RESTORE)) {   // async, so a hung app can't freeze Start
            if (ui::Activate(w)) Log("launch: switched to %ls", app.name.c_str());
            else Log("launch: Windows refused to switch to %ls (error %lu)", app.name.c_str(), GetLastError());
            return;
        }
        // Minimized, and not ours to restore (an elevated app): launching it is what's left.
        Log("launch: Windows refused to restore %ls (error %lu)", app.name.c_str(), GetLastError());
    }
    ShellOpen(L"shell:AppsFolder\\" + app.id, app.name);
}

void ShellOpen(std::wstring target, std::wstring name) {
    AllowSetForegroundWindow(ASFW_ANY);   // now, while the user's tap still gives us the right: what opens may come forward
    std::thread([target = std::move(target), name = std::move(name)] {
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);   // ShellExecuteEx asks for COM, STA
        SHELLEXECUTEINFOW sei{sizeof sei};
        sei.fMask = SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI;   // this thread ends right after; never "runas": apps start unelevated
        sei.lpFile = target.c_str();
        sei.nShow = SW_SHOWNORMAL;
        if (ShellExecuteExW(&sei)) Log("launch: started %ls", name.c_str());
        else Log("launch: can't start %ls (error %lu)", name.c_str(), GetLastError());
        CoUninitialize();
    }).detach();
}
