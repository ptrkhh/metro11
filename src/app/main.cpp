#include <windows.h>
#include <shellapi.h>
#include <clocale>
#include <string_view>
#include "app.h"
#include "watchdog.h"

// Started plainly, metro11.exe is the watchdog; it starts itself again with --app as the app.
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    setlocale(LC_CTYPE, ".UTF8");   // Log's %ls: in the default "C" locale a name beyond Latin-1 empties the line
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    const bool app = argv && argc > 1 && std::wstring_view(argv[1]) == L"--app";
    LocalFree(argv);
    return app ? RunApp() : RunWatchdog();
}
