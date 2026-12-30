#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

// A tile's colour [C, after spec 9.5]: a packaged app's manifest BackgroundColor unless "transparent"; else the icon's
// dominant colour, as Windows 8.1 did for desktop apps; else the accent. Colours are 0xFFRRGGBB.

// The BackgroundColor attribute of <Application Id="appId">'s VisualElements in an AppxManifest.xml, read as text.
std::optional<std::wstring> ManifestBackground(std::string_view manifestXml, std::wstring_view appId);
// Its ToastActivatorCLSID, which its notifications are opened with. Is there no such application, the manifest's first: Edge's
// websites send theirs as <Edge's family name>!<address>.
std::optional<std::wstring> ManifestToastActivator(std::string_view manifestXml, std::wstring_view appId);
// The start address of the web app that Edge installed as this application.
std::optional<std::wstring> ManifestStartAddress(std::string_view manifestXml, std::wstring_view appId);
// "#RRGGBB" or "white"/"black" (any case). "transparent" and other names: no colour.
std::optional<uint32_t> ManifestColor(std::wstring_view value);
// The dominant colour of an icon (premultiplied BGRA, w*h*4 bytes), darkened until white text reads on it. No colour
// when the icon is grey, black, white, faint or empty.
std::optional<uint32_t> IconColor(const uint8_t* bgra, int w, int h);
uint32_t TileTextColor(uint32_t tile);   // white, or black on a nearly white tile
uint32_t ButtonTextColor(uint32_t button);   // white, or black if white can't be read well on it (a contrast below 3)
// `color` made lighter until it can be read on `background` (a contrast of 4.5), or white.
uint32_t LightEnough(uint32_t color, uint32_t background);
