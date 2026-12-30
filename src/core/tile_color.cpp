#include "tile_color.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include "same_text.h"
#include "start_palette.h"

namespace {
// The value of attribute `name` in the tag that starts at `tag` (up to its '>'), with either quote character.
std::optional<std::string> Attribute(std::string_view xml, size_t tag, std::string_view name) {
    const size_t end = xml.find('>', tag);
    const std::string_view element = xml.substr(tag, end == std::string_view::npos ? std::string_view::npos : end - tag);
    for (size_t at = element.find(name); at != std::string_view::npos; at = element.find(name, at + 1)) {
        const size_t eq = at + name.size();
        const bool word = at > 0 && (element[at - 1] == ' ' || element[at - 1] == '\n' || element[at - 1] == '\t' || element[at - 1] == '\r');
        if (!word || eq + 1 >= element.size() || element[eq] != '=') continue;
        const char quote = element[eq + 1];
        if (quote != '"' && quote != '\'') continue;
        const size_t close = element.find(quote, eq + 2);
        if (close == std::string_view::npos) return std::nullopt;
        return std::string(element.substr(eq + 2, close - eq - 2));
    }
    return std::nullopt;
}

// The part of an AppxManifest.xml about <Application Id="appId">. Empty: it has none.
std::string_view ApplicationPart(std::string_view xml, std::wstring_view appId) {
    std::string id;
    for (const wchar_t c : appId) id += char(c);   // app IDs are ASCII
    for (size_t at = xml.find("<Application"); at != std::string_view::npos; at = xml.find("<Application", at + 1))
        if (Attribute(xml, at, "Id") == id) return xml.substr(at, xml.find("</Application>", at) - at);   // <Applications> has no Id
    return {};
}

// Attribute `name` of the first tag in `part` with `tag` in its name that has it.
std::optional<std::wstring> FirstAttribute(std::string_view part, std::string_view tag, std::string_view name) {
    for (size_t at = part.find(tag); at != std::string_view::npos; at = part.find(tag, at + 1))
        if (const auto value = Attribute(part, at, name)) return std::wstring(value->begin(), value->end());
    return std::nullopt;
}

double Luma(double r, double g, double b) { return (0.299 * r + 0.587 * g + 0.114 * b) / 255; }   // 0-1

double Luminance(uint32_t rgb) {   // 0-1, as contrast is reckoned
    const auto part = [rgb](int shift) {
        const double c = (rgb >> shift & 0xFF) / 255.0;
        return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * part(16) + 0.7152 * part(8) + 0.0722 * part(0);
}
}   // namespace

std::optional<std::wstring> ManifestBackground(std::string_view xml, std::wstring_view appId) {
    return FirstAttribute(ApplicationPart(xml, appId), "VisualElements", "BackgroundColor");
}

std::optional<std::wstring> ManifestToastActivator(std::string_view xml, std::wstring_view appId) {
    const std::string_view part = ApplicationPart(xml, appId);
    return FirstAttribute(part.empty() ? xml : part, "ToastNotificationActivation", "ToastActivatorCLSID");
}

std::optional<std::wstring> ManifestStartAddress(std::string_view xml, std::wstring_view appId) {
    // Edge's own notes: "parameters?...;profile-directory?Default;start-url?https://...;handlers?..."
    // ponytail: an address with a ';' of its own is cut off there, so that web app's notifications stay on Edge's tile.
    constexpr std::wstring_view kKey = L";start-url?", kAnd = L"&amp;";
    auto about = FirstAttribute(ApplicationPart(xml, appId), "AppExtension", "Description");
    if (!about) return std::nullopt;
    for (size_t at = 0; (at = about->find(kAnd, at)) != std::wstring::npos; ++at) about->replace(at, kAnd.size(), L"&");
    const size_t key = about->find(kKey);
    if (key == std::wstring::npos) return std::nullopt;
    const size_t from = key + kKey.size();
    return about->substr(from, about->find(L';', from) - from);
}

std::optional<uint32_t> ManifestColor(std::wstring_view value) {
    if (const auto c = ParseHexColor(value)) return c;
    if (SameText(value, L"white")) return 0xFFFFFFFFu;
    if (SameText(value, L"black")) return 0xFF000000u;
    return std::nullopt;   // "transparent", and names this list doesn't know
}

std::optional<uint32_t> IconColor(const uint8_t* bgra, int w, int h) {
    // A hue histogram of the clearly coloured, mostly opaque pixels; the heaviest of 24 hue buckets wins.
    struct Bucket {
        double weight = 0, r = 0, g = 0, b = 0;
    };
    std::array<Bucket, 24> buckets{};
    int opaque = 0;
    for (int i = 0; i < w * h; ++i) {
        const uint8_t* p = bgra + size_t(i) * 4;
        const int a = p[3];
        if (a < 160) continue;
        ++opaque;
        const double b = p[0] * 255.0 / a, g = p[1] * 255.0 / a, r = p[2] * 255.0 / a;   // un-premultiply
        const double hi = std::max({r, g, b}), lo = std::min({r, g, b});
        const double s = hi > 0 ? (hi - lo) / hi : 0, v = hi / 255.0;
        if (s < 0.3 || v < 0.25) continue;
        double hue = 0;   // degrees
        if (hi == r) hue = 60 * std::fmod((g - b) / (hi - lo) + 6, 6.0);
        else if (hi == g) hue = 60 * ((b - r) / (hi - lo) + 2);
        else hue = 60 * ((r - g) / (hi - lo) + 4);
        Bucket& k = buckets[size_t(hue / 15) % 24];
        const double weight = s * v;
        k.weight += weight, k.r += r * weight, k.g += g * weight, k.b += b * weight;
    }
    const Bucket& best = *std::max_element(buckets.begin(), buckets.end(), [](const Bucket& x, const Bucket& y) { return x.weight < y.weight; });
    if (opaque == 0 || best.weight < 0.05 * opaque) return std::nullopt;
    double r = best.r / best.weight, g = best.g / best.weight, b = best.b / best.weight;
    const double luma = Luma(r, g, b);
    if (luma > 0.55) r *= 0.55 / luma, g *= 0.55 / luma, b *= 0.55 / luma;   // white text must read on it
    const auto byte = [](double x) { return uint32_t(std::clamp(x + 0.5, 0.0, 255.0)); };
    return 0xFF000000u | byte(r) << 16 | byte(g) << 8 | byte(b);
}

uint32_t TileTextColor(uint32_t tile) {
    return Luma(tile >> 16 & 0xFF, tile >> 8 & 0xFF, tile & 0xFF) > 0.8 ? 0xFF000000u : 0xFFFFFFFFu;
}

uint32_t ButtonTextColor(uint32_t button) { return 1.05 / (Luminance(button) + 0.05) < 3 ? 0xFF000000u : 0xFFFFFFFFu; }

uint32_t LightEnough(uint32_t color, uint32_t background) {
    const double least = 4.5 * (Luminance(background) + 0.05) - 0.05;
    for (int white = 0; white < 100; white += 5) {
        uint32_t mixed = 0xFF;
        for (const int shift : {16, 8, 0}) {
            const uint32_t c = color >> shift & 0xFF;
            mixed = mixed << 8 | (c + (0xFF - c) * uint32_t(white) / 100);
        }
        if (Luminance(mixed) >= least) return mixed;
    }
    return 0xFFFFFFFF;
}
