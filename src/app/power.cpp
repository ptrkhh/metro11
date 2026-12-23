#include "power.h"
#include <powrprof.h>
#include "charms.h"
#include "files.h"
#include "start.h"

namespace {
bool FastStartup() {   // Windows' own Shut down is then a hybrid shutdown
    DWORD value = 0, size = sizeof value;
    return RegGetValueW(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\Session Manager\\Power",
                        L"HiberbootEnabled", RRF_RT_REG_DWORD, nullptr, &value, &size) == ERROR_SUCCESS &&
           value == 1;
}

void EnableShutdownPrivilege() {   // in every user's token, but disabled until asked for
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &token)) return;
    TOKEN_PRIVILEGES tp{};
    tp.PrivilegeCount = 1;
    tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
    if (LookupPrivilegeValueW(nullptr, SE_SHUTDOWN_NAME, &tp.Privileges[0].Luid))
        AdjustTokenPrivileges(token, FALSE, &tp, 0, nullptr, nullptr);
    CloseHandle(token);
}

void CloseEverything() {   // nothing of ours stays on screen
    CloseCharms(false);
    CloseStart(false);
}
}   // namespace

void PowerSleep(HWND window) {
    SYSTEM_POWER_CAPABILITIES caps{};
    if (GetPwrCapabilities(&caps) && caps.AoAc) {
        Log("power: sleep (display off: Modern Standby)");
        PostMessageW(window, WM_SYSCOMMAND, SC_MONITORPOWER, 2);   // DefWindowProc turns the display off
    } else {
        Log("power: sleep (suspend)");
        EnableShutdownPrivilege();   // SetSuspendState needs it too
        if (!SetSuspendState(FALSE, FALSE, FALSE)) Log("power: sleep failed (error %lu)", GetLastError());   // returns after waking
    }
}

void PowerOff(bool restart) {
    EnableShutdownPrivilege();
    DWORD flags = SHUTDOWN_INSTALL_UPDATES | (restart ? SHUTDOWN_RESTART : SHUTDOWN_POWEROFF);
    if (!restart && FastStartup()) flags |= SHUTDOWN_HYBRID;
    const DWORD reason = SHTDN_REASON_MAJOR_OTHER | SHTDN_REASON_MINOR_OTHER | SHTDN_REASON_FLAG_PLANNED;
    DWORD result = InitiateShutdownW(nullptr, nullptr, 0, flags, reason);
    if (result != ERROR_SUCCESS && (flags & SHUTDOWN_HYBRID))
        result = InitiateShutdownW(nullptr, nullptr, 0, flags & ~DWORD(SHUTDOWN_HYBRID), reason);
    Log("power: %s (flags 0x%lx): %lu", restart ? "restart" : "shut down", flags, result);
}

std::vector<MenuItem> PowerMenu(HWND window) {
    return {{L"Sleep", [window] { CloseEverything(); PowerSleep(window); }},
            {L"Shut down", [] { CloseEverything(); PowerOff(false); }},
            {L"Restart", [] { CloseEverything(); PowerOff(true); }}};
}

void PowerLock() {
    CloseEverything();
    if (!LockWorkStation()) Log("power: can't lock (error %lu)", GetLastError());
}

void PowerSignOut() {
    CloseEverything();
    if (!ExitWindowsEx(EWX_LOGOFF, SHTDN_REASON_MAJOR_OTHER | SHTDN_REASON_MINOR_OTHER | SHTDN_REASON_FLAG_PLANNED))
        Log("power: can't sign out (error %lu)", GetLastError());
}
