#include "tile_color.h"
#include <vector>
#include "check.h"

namespace {
// A w x h icon of one colour (premultiplied BGRA), optionally with a second colour in the first `n` pixels.
std::vector<uint8_t> Icon(int w, int h, uint32_t argb, int n = 0, uint32_t other = 0) {
    std::vector<uint8_t> px(size_t(w) * h * 4);
    for (int i = 0; i < w * h; ++i) {
        const uint32_t c = i < n ? other : argb;
        const uint32_t a = c >> 24;
        px[size_t(i) * 4 + 0] = uint8_t((c & 0xFF) * a / 255);
        px[size_t(i) * 4 + 1] = uint8_t((c >> 8 & 0xFF) * a / 255);
        px[size_t(i) * 4 + 2] = uint8_t((c >> 16 & 0xFF) * a / 255);
        px[size_t(i) * 4 + 3] = uint8_t(a);
    }
    return px;
}
}   // namespace

int main() {
    // the manifest's BackgroundColor for one app of a package (read as text)
    const char* manifest =
        "<Package><Applications>"
        "<Application\r\n Id=\"Helper\"><uap:VisualElements BackgroundColor=\"#112233\"/></Application>"
        "<Application Id='App' Executable='x.exe'>\n  <uap:VisualElements DisplayName='X' BackgroundColor='transparent'/>"
        "</Application></Applications></Package>";
    CHECK(ManifestBackground(manifest, L"App") == L"transparent");
    CHECK(ManifestBackground(manifest, L"Helper") == L"#112233");
    CHECK(!ManifestBackground(manifest, L"Other").has_value());
    CHECK(!ManifestBackground("<Package/>", L"App").has_value());

    // what opens an application's notifications: its own, not its neighbour's; the first for one the manifest doesn't have
    const char* toasts =
        "<Package><Applications><Application Id='Quiet'><uap:VisualElements DisplayName='X'/></Application>"
        "<Application Id='App'><Extensions><desktop:Extension Category='windows.toastNotificationActivation'>\n"
        "<desktop:ToastNotificationActivation ToastActivatorCLSID=\"01234567-89ab-cdef-0123-456789abcdef\"/>"
        "</desktop:Extension></Extensions></Application></Applications></Package>";
    CHECK(ManifestToastActivator(toasts, L"App") == L"01234567-89ab-cdef-0123-456789abcdef");
    CHECK(!ManifestToastActivator(toasts, L"Quiet").has_value());
    CHECK(ManifestToastActivator(toasts, L"https://example.org/") == L"01234567-89ab-cdef-0123-456789abcdef");
    CHECK(!ManifestToastActivator(manifest, L"App").has_value() && !ManifestToastActivator("", L"App").has_value());

    // the start address of one of Edge's web apps
    const auto web = [](std::string about) {
        return "<Package><Applications><Application Id=\"App\" uap10:HostId=\"PWA\"><uap:VisualElements Description=\"X\"/><Extensions>"
               "<uap3:Extension Category=\"windows.appExtension\">\n<uap3:AppExtension Name=\"com.ms.webapp.internals.4\" DisplayName=\"Edge\" "
               "Description=\"" + about + "\"/></uap3:Extension></Extensions></Application></Applications></Package>";
    };
    const std::string about = "parameters?--app-id=x --y=z;profile-directory?Default;start-url?https://example.org/mail?a=1";
    CHECK(ManifestStartAddress(web(about), L"App") == L"https://example.org/mail?a=1");
    CHECK(ManifestStartAddress(web(about + "&amp;b=2&amp;c=3;handlers?protocol_handlers"), L"App") == L"https://example.org/mail?a=1&b=2&c=3");
    CHECK(!ManifestStartAddress(web(about), L"Other") && !ManifestStartAddress(web("parameters?x"), L"App") && !ManifestStartAddress(web(""), L"App"));
    CHECK(!ManifestStartAddress(manifest, L"App") && !ManifestStartAddress("", L"App"));

    // its value: "#RRGGBB" or a colour name; "transparent" and unknown names are no colour
    CHECK(ManifestColor(L"#0182c3") == 0xFF0182C3u);
    CHECK(ManifestColor(L"white") == 0xFFFFFFFFu);
    CHECK(ManifestColor(L"Black") == 0xFF000000u);
    CHECK(!ManifestColor(L"transparent").has_value());
    CHECK(!ManifestColor(L"chartreuse").has_value());

    // an icon's dominant colour
    auto red = Icon(16, 16, 0xFFE81123);
    CHECK(IconColor(red.data(), 16, 16) == 0xFFE81123u);
    auto blueWithRed = Icon(16, 16, 0xFF0063B1, 40, 0xFFE81123);   // mostly blue
    const auto blue = IconColor(blueWithRed.data(), 16, 16);
    CHECK(blue.has_value() && (*blue & 0xFF) > 0x80 && (*blue >> 16 & 0xFF) < 0x40);
    auto grey = Icon(16, 16, 0xFF808080);
    CHECK(!IconColor(grey.data(), 16, 16).has_value());    // no clear colour
    auto clear = Icon(16, 16, 0x00000000);
    CHECK(!IconColor(clear.data(), 16, 16).has_value());   // nothing opaque
    auto faint = Icon(16, 16, 0x60E81123);
    CHECK(!IconColor(faint.data(), 16, 16).has_value());   // only half-transparent pixels
    auto yellow = Icon(16, 16, 0xFFFFFF00);                 // too light for white text: darkened
    const auto dark = IconColor(yellow.data(), 16, 16);
    CHECK(dark.has_value() && (*dark >> 16 & 0xFF) < 0xC0 && (*dark >> 16 & 0xFF) == (*dark >> 8 & 0xFF));

    // the name on a tile: white, or black where white wouldn't show
    CHECK(TileTextColor(0xFF4617B4u) == 0xFFFFFFFFu);
    CHECK(TileTextColor(0xFFFFC91Au) == 0xFFFFFFFFu);   // the lightest accent keeps Windows 8.1's white
    CHECK(TileTextColor(*dark) == 0xFFFFFFFFu);
    CHECK(TileTextColor(0xFFFFFFFFu) == 0xFF000000u);   // Clipchamp's manifest

    // a button's text: white, or black where white has a contrast of less than 3
    CHECK(ButtonTextColor(0xFF4617B4u) == 0xFFFFFFFFu && ButtonTextColor(0xFF5E5E5Eu) == 0xFFFFFFFFu && ButtonTextColor(0xFF008EE1u) == 0xFFFFFFFFu);
    CHECK(ButtonTextColor(0xFFFFC91Au) == 0xFF000000u && ButtonTextColor(0xFF00ABFFu) == 0xFF000000u && ButtonTextColor(0xFFFFFFFFu) == 0xFF000000u);
    CHECK(ButtonTextColor(0xFF949494u) == 0xFFFFFFFFu && ButtonTextColor(0xFF959595u) == 0xFF000000u);   // 3.03 and 2.99

    // text in the accent on Start's background: as it is, lighter in steps of 5%, or white
    CHECK(LightEnough(0xFFFFD800u, 0xFF180052u) == 0xFFFFD800u);
    CHECK(LightEnough(0xFF4617B4u, 0xFF180052u) == 0xFF9073D2u);   // 40% white
    CHECK(LightEnough(0xFF000000u, 0xFF000000u) == 0xFF7F7F7Fu);   // black needs a luminance of 0.175: 50%
    CHECK(LightEnough(0xFF123456u, 0xFF808080u) == 0xFFFFFFFFu);   // even white has only 3.9 there
}
