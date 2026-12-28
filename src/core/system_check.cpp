// Manual device check for system.cpp. With --flip it changes live Windows settings and puts them back,
// so it isn't a CTest test.
#include <cstdio>
#include <string_view>
#include "mode.h"

int wmain(int argc, wchar_t** argv) {
    const WindowsSettings w = RealWindowsSettings();
    const bool autoHide = w.readTaskbarAutoHide();
    const auto swipes = w.readEdgeSwipes();
    std::printf("autohide=%d left=%s right=%s assist=%d\n", autoHide ? 1 : 0, swipes ? (swipes->left ? "1" : "0") : "?",
                swipes ? (swipes->right ? "1" : "0") : "?", w.readSnapAssist() ? 1 : 0);
    if (argc < 2 || std::wstring_view(argv[1]) != L"--flip") return 0;

    const auto step = [](const char* what, bool ok) {
        std::printf("%s: %s\n", what, ok ? "ok" : "FAILED");
        return ok;
    };
    bool ok = step("auto-hide flipped", w.writeTaskbarAutoHide(!autoHide));
    ok = step("auto-hide restored", w.writeTaskbarAutoHide(autoHide)) && ok;
    if (swipes) {
        ok = step("right swipe flipped", w.writeEdgeSwipes({swipes->left, !swipes->right})) && ok;
        ok = step("swipes restored", w.writeEdgeSwipes(*swipes)) && ok;
    }
    return ok ? 0 : 1;
}
