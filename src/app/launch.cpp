#include "launch.h"
#include <shellapi.h>
#include <shobjidl.h>
#include <propkey.h>
#include <dwmapi.h>
#include <appmodel.h>
#include <winrt/base.h>
#include <string>
#include <thread>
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
        HWND found = nullptr;
    } search{&app, &apps};
    EnumWindows(
        [](HWND w, LPARAM lp) -> BOOL {   // Z-order: the first match is the most recent
            auto& s = *reinterpret_cast<Search*>(lp);
            if (!Candidate(w) || !Belongs(w, *s.app, *s.apps)) return TRUE;
            s.found = w;
            return FALSE;
        },
        reinterpret_cast<LPARAM>(&search));
    return search.found;
}

void LaunchOrSwitch(const App& app, const std::vector<App>& apps) {
    if (const HWND w = FindAppWindow(app, apps)) {
        if (IsIconic(w)) ShowWindowAsync(w, SW_RESTORE);   // async, so a hung app can't freeze Start
        SetForegroundWindow(w);   // we have the foreground: the tap was ours
        Log("launch: switched to %ls", app.name.c_str());
        return;
    }
    AllowSetForegroundWindow(ASFW_ANY);   // let the new app take the foreground from us
    std::thread([id = app.id, name = app.name] {
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);   // ShellExecuteEx asks for COM, STA
        const std::wstring target = L"shell:AppsFolder\\" + id;
        SHELLEXECUTEINFOW sei{sizeof sei};
        sei.fMask = SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI;   // this thread ends right after; never "runas": apps start unelevated
        sei.lpFile = target.c_str();
        sei.nShow = SW_SHOWNORMAL;
        if (ShellExecuteExW(&sei)) Log("launch: started %ls", name.c_str());
        else Log("launch: can't start %ls (error %lu)", name.c_str(), GetLastError());
        CoUninitialize();
    }).detach();
}
