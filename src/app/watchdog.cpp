#include "watchdog.h"
#include <windows.h>
#include <filesystem>
#include <string>
#include <vector>
#include "app.h"
#include "crash_loop.h"
#include "files.h"
#include "mode.h"
#include "search_look.h"
#include "settings.h"
#include "taskbar.h"

namespace {
constexpr DWORD kCheckMs = 5000;   // how often the app's window is asked to answer
constexpr UINT kReplyMs = 5000;    // how long it gets
constexpr int kHungChecks = 2;     // unanswered checks in a row before the app counts as hung
constexpr int kStartChecks = 6;    // checks with no window yet before a starting app counts as hung (30 s)
constexpr UINT kHungExitCode = 0xE11D;
constexpr DWORD kFullScreenCheckMs = 1000;   // while Start (full screen) is up: about 3 s to clear a freeze [U]
constexpr UINT kFullScreenReplyMs = 1000;

// A visible window of process `pid` covers its whole monitor (Start). Reads rectangles only: never waits on the app.
bool CoversAMonitor(DWORD pid) {
    struct Search {
        DWORD pid;
        bool found = false;
    } search{pid};
    EnumWindows(
        [](HWND w, LPARAM lp) -> BOOL {
            auto& s = *reinterpret_cast<Search*>(lp);
            DWORD owner = 0;
            GetWindowThreadProcessId(w, &owner);
            if (owner != s.pid || !IsWindowVisible(w)) return TRUE;
            RECT r{};
            MONITORINFO mi{sizeof mi};
            if (GetWindowRect(w, &r) && GetMonitorInfoW(MonitorFromWindow(w, MONITOR_DEFAULTTONEAREST), &mi) &&
                EqualRect(&r, &mi.rcMonitor)) {
                s.found = true;
                return FALSE;
            }
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&search));
    return search.found;
}

HWND FindAppWindow(DWORD pid) {
    for (HWND w = nullptr; (w = FindWindowExW(nullptr, w, kAppWindowClass, nullptr)) != nullptr;) {
        DWORD owner = 0;
        GetWindowThreadProcessId(w, &owner);
        if (owner == pid) return w;
    }
    return nullptr;
}

// Waits for the app to exit. If its window stops answering, or never appears, kills it. Returns the exit code.
DWORD Supervise(const PROCESS_INFORMATION& app) {
    const auto kill = [&](const char* why) {
        Log("watchdog: %s, killing it", why);
        TerminateProcess(app.hProcess, kHungExitCode);
        WaitForSingleObject(app.hProcess, 5000);
    };
    int starting = 0, unanswered = 0;
    bool fullScreen = false;
    ULONGLONG last = GetTickCount64();   // when the last check ended
    for (;;) {
        // While full screen, a missed check is followed at once by the next, so two misses take 2-3 s.
        if (WaitForSingleObject(app.hProcess, fullScreen && unanswered ? 0 : kFullScreenCheckMs) != WAIT_TIMEOUT) break;
        const bool covers = CoversAMonitor(app.dwProcessId);
        if (covers != fullScreen) unanswered = 0;   // Start opened or closed: the app was alive since the last miss
        fullScreen = covers;
        if (!fullScreen && GetTickCount64() - last < kCheckMs) continue;   // the old pace
        const HWND w = FindAppWindow(app.dwProcessId);
        DWORD_PTR ignored = 0;
        if (!w) {
            if (++starting >= kStartChecks) kill("the app hasn't made its window");
        } else if (SendMessageTimeoutW(w, WM_NULL, 0, 0, SMTO_ABORTIFHUNG | SMTO_BLOCK, fullScreen ? kFullScreenReplyMs : kReplyMs, &ignored)) {
            unanswered = 0;
        } else if (++unanswered >= kHungChecks) {
            kill(fullScreen ? "the app isn't responding with Start open" : "the app isn't responding");
        }
        last = GetTickCount64();
    }
    DWORD code = 1;
    GetExitCodeProcess(app.hProcess, &code);
    return code;
}

void GiveUp() {
    UnshareSearchLook();
    const bool restored = ExitMode(RealWindowsSettings(), BackupPath());
    LoadedSettings s = LoadSettings(SettingsPath());
    s.settings.mode = false;   // the next start comes back with the mode off
    if (!s.unreadable) SaveSettings(SettingsPath(), s.settings);
    ShowTaskbars(true, true);   // the app can have asked for a hide right before its end
    Log("watchdog: crash loop; Windows restored=%d; stopping", restored);
    std::error_code ec;
    const bool incomplete = !restored && std::filesystem::exists(BackupPath(), ec);   // a backup is left to restore
    MessageBoxW(nullptr,
                incomplete
                    ? L"metro11 crashed 3 times in 5 minutes, so it stopped.\n\n"
                      L"It couldn't put all of Windows' own taskbar and edge-swipe settings back; the next time "
                      L"metro11 starts, it tries again (signing out and in also brings the edge swipes back). "
                      L"Windows 8 mode stays off until you turn it on from the tray icon."
                    : L"metro11 crashed 3 times in 5 minutes, so it stopped.\n\n"
                      L"Windows' own taskbar and edge-swipe settings are back. The next time metro11 starts, "
                      L"Windows 8 mode is off; turn it on from the tray icon.",
                L"metro11", MB_OK | MB_ICONWARNING | MB_SETFOREGROUND | MB_TOPMOST);
}
}   // namespace

int RunWatchdog() {
    CreateMutexW(nullptr, FALSE, L"Local\\metro11");   // held until the process ends
    if (GetLastError() == ERROR_ALREADY_EXISTS) return 0;
    RotateLog();
    Log("watchdog: start");
    const std::wstring base = L"\"" + ExePath() + L"\" --app";
    bool signin = wcsstr(GetCommandLineW(), L"--signin") != nullptr;   // from the Run key: only the first app lands on Start
    std::vector<uint64_t> crashes;
    for (;;) {
        std::wstring commandLine = base + (signin ? L" --signin" : L"");
        signin = false;
        STARTUPINFOW si{sizeof si};
        PROCESS_INFORMATION app{};
        if (CreateProcessW(nullptr, commandLine.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &app)) {
            CloseHandle(app.hThread);
            const DWORD code = Supervise(app);
            CloseHandle(app.hProcess);
            if (code == 0 || GetSystemMetrics(SM_SHUTTINGDOWN)) {   // quit, or sign-out/shutdown
                ShowTaskbars(true, false);   // Quit has seen to it, but the app can have ended without: a sign-out that is called off, a WM_QUIT from outside
                Log("watchdog: the app ended (0x%lx); stopping", code);
                return 0;
            }
            Log("watchdog: the app crashed (0x%lx)", code);
        } else {
            const DWORD error = GetLastError();   // before any other call can change it
            if (GetSystemMetrics(SM_SHUTTINGDOWN)) {   // sign-out: leave the mode's settings in place
                Log("watchdog: signing out; stopping");
                return 0;
            }
            Log("watchdog: can't start the app (error %lu)", error);   // counts like a crash
        }
        crashes.push_back(GetTickCount64());
        if (IsCrashLoop(crashes)) {
            GiveUp();
            return 1;
        }
        Sleep(1000);
    }
}
