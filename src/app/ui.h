#pragma once
#include <windows.h>
#include <unknwn.h>   // before C++/WinRT, so it can use classic COM interfaces
#include <d2d1_1.h>
#include <dwrite.h>
#include <winrt/Windows.UI.Composition.Desktop.h>
#include <winrt/Windows.UI.Composition.h>
#include <cstdint>
#include <functional>
#include <string_view>
#include "pixels.h"

// Our own UI's drawing and motion (spec section 13): Windows.UI.Composition visuals, with Direct2D and DirectWrite
// drawn into composition surfaces. UI thread only. Sizes and positions are DIPs unless a name says px.
namespace ui {
namespace wuc = winrt::Windows::UI::Composition;

// Once, on the UI thread, after winrt::init_apartment(single_threaded): DispatcherQueue, compositor, devices.
void Init();
wuc::Compositor Compositor();

struct Monitor {
    RECT px{};            // the monitor in physical pixels
    float scale = 1;      // its DPI / 96, times the size
    float w = 0, h = 0;   // its size in our DIPs
};
// `size` multiplies Windows' scale: the Charms size for the charms, pane and menus, the Start and the Switcher size for those.
// Our DIPs are Windows' DIPs divided by it, so everything one surface draws grows together. Edge strips and corner
// zones stay in Windows' DIPs.
Monitor MonitorOf(HMONITOR m, float size);
void SetUiScale(float scale);      // Charms size (1 = Windows' scale)
float UiScale();
void SetStartScale(float scale);   // Start size (1 = Windows' scale)
float StartScale();
inline Monitor MonitorOf(HMONITOR m) { return MonitorOf(m, UiScale()); }
float Snap(float dip, float scale);   // to the nearest whole pixel, so drawn text stays sharp

using DrawFn = std::function<void(ID2D1DeviceContext*)>;
// A Sprite's drawing, kept by whoever builds the same sprite again.
struct Drawing {
    wuc::CompositionBrush brush{nullptr};   // null: not drawn yet, or that failed
    unsigned device = 0;                    // which graphics device it was drawn on: a new one means it is lost
    bool used = false;                      // set by Sprite; for its keeper, to drop what a build didn't use
};
// A sprite of w x h DIPs (rounded up to whole pixels), drawn once by `draw` in DIPs at `scale`. With `kept`, which must be
// of the same drawing at the same size and scale, it is only drawn if that has none that is still good. Each build must
// draw something without `kept` first: only a real drawing notices a lost graphics device, and until one has, what was
// drawn on it counts as good.
wuc::SpriteVisual Sprite(float w, float h, float scale, const DrawFn& draw, Drawing* kept = nullptr);
wuc::SpriteVisual Fill(float w, float h, uint32_t argb);   // a plain colour
// A Sprite, clear but for a soft leaning band of white that soon crosses `box` once, left to right, and shows only on
// what `mask` draws (opaque). Lay it over a sprite of the same drawing. look.h and motion.h have its values.
wuc::SpriteVisual Shine(float w, float h, float scale, D2D1_RECT_F box, const DrawFn& mask);
winrt::Windows::UI::Color ColorOf(uint32_t argb);

// For DrawFn bodies.
void FillRect(ID2D1DeviceContext* dc, D2D1_RECT_F r, uint32_t argb);
void Text(ID2D1DeviceContext* dc, std::wstring_view text, float size, DWRITE_FONT_WEIGHT weight, D2D1_RECT_F box,
          uint32_t argb, DWRITE_TEXT_ALIGNMENT align = DWRITE_TEXT_ALIGNMENT_LEADING,
          DWRITE_PARAGRAPH_ALIGNMENT valign = DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
// A text of another program's, whatever letters it has, in lines of `line` DIPs. It wraps, unless `box` has room for one line only;
// what doesn't fit ends in "...". Emoji have their colours.
void Lines(ID2D1DeviceContext* dc, std::wstring_view text, float size, DWRITE_FONT_WEIGHT weight, float line, D2D1_RECT_F box,
           uint32_t argb);
float TextWidth(std::wstring_view text, float size, DWRITE_FONT_WEIGHT weight);
void Glyph(ID2D1DeviceContext* dc, wchar_t glyph, float size, D2D1_RECT_F box, uint32_t argb);   // centred in box
void Symbol(ID2D1DeviceContext* dc, wchar_t symbol, float size, D2D1_POINT_2F middle, uint32_t argb);   // look::kSymbolFont's; its ink around `middle`
void Ring(ID2D1DeviceContext* dc, D2D1_POINT_2F middle, float width, float line, uint32_t argb);   // `width` with its line
void StartLogo(ID2D1DeviceContext* dc, D2D1_RECT_F box, float size, uint32_t argb);   // our four-pane logo, centred
void Bitmap(ID2D1DeviceContext* dc, const Pixels& image, D2D1_RECT_F box);   // scaled into box (high-quality cubic)

// Motion with motion.h's values. Move slides one channel (L"Offset.X" or L"Offset.Y") on the main curve from where
// the visual is now; Fade is linear; Press scales to 0.975 and back around the visual's centre.
void Move(const wuc::Visual& v, const wchar_t* channel, float to, int ms);
void Fade(const wuc::Visual& v, float to, int ms);
void Press(const wuc::Visual& v, bool down);
void ScaleTo(const wuc::Visual& v, float scale, int ms);   // Press's motion to any size, around the centre point it has
wuc::CompositionEasingFunction MainCurve();
void JumpX(const wuc::Visual& v, float x);         // at once, stopping any slide
void JumpOpacity(const wuc::Visual& v, float o);   // at once, stopping any fade
// One channel (L"Opacity", L"Offset.X", L"Scale.X" ...) from `from` to `to`, starting after `delayMs` (holding `from`
// until then), on the main curve, or linear, or on `curve` if there is one. `v` is a visual or a brush.
void Animate(const wuc::CompositionObject& v, const wchar_t* channel, float from, float to, int delayMs, int ms, bool linear = false,
             const wuc::CompositionEasingFunction& curve = nullptr);
// Runs `start`, then `done` on the UI thread once every animation `start` began has finished.
void Then(const std::function<void()>& start, std::function<void()> done);

// Foreground. Windows only lets the process that got the last input take it; Activate tries plainly, then again
// after a no-op mouse input, which makes us that process.
bool Activate(HWND w);
// A window of the UI thread: our layers and strips, the tray's menu. Not our file dialogs (layout_files.cpp), which have a
// thread of their own: they count as another app's, so Start gives way to them and they are maximized (spec 9.8).
bool IsOurs(HWND w);
void RememberForeground();    // before we take the foreground: the window to give it back to (kept while there is a home)
void RestoreForeground();     // give it back, if one of ours still has it
// While a full-screen window of ours is up (Start, or a starting app's splash), RestoreForeground gives the foreground
// back to it rather than to the app before it; null when it closes.
void SetForegroundHome(HWND w);
// The foreground to `w`, a layer of ours under the one that has it, without raising it over that one and the edge strips.
void ActivateInPlace(HWND w);
HWND PreviousForeground();   // the window RememberForeground kept
void SetPreviousForeground(HWND w);   // instead of that one: the app that has started since
bool CursorSuppressed();      // Windows hides the cursor while touch or pen is in use
bool MouseButtonHeld();       // any of the three. Windows also reports one for a touch

// Our windows that are on the screen stay out of pictures of it until BackInPictures. A layer that is hidden by then comes
// back as it is shown next: SetWindowDisplayAffinity(WDA_NONE) on a hidden window, even if it changes nothing, makes Windows
// give that window all touch meant for what lies below it (docs/hidden-layer-touch-findings.md).
void OutOfPictures();
void BackInPictures();

// A borderless topmost tool window showing a composition visual tree. Hidden until Show. Lives as long as the app.
class Layer {
public:
    using Handler = std::function<bool(UINT msg, WPARAM wp, LPARAM lp, LRESULT& result)>;   // true: handled
    Layer(DWORD exStyle, Handler handler);   // exStyle adds to NOREDIRECTIONBITMAP | TOPMOST | TOOLWINDOW
    Layer(const Layer&) = delete;
    Layer& operator=(const Layer&) = delete;
    HWND Hwnd() const { return hwnd_; }
    wuc::ContainerVisual Root() const { return root_; }
    // Covers `rect` (DIPs from the monitor's top-left) of `monitor`. The root is scaled for the monitor's DPI and
    // shifted, so its children keep monitor-relative DIP positions whatever part of the monitor is covered.
    void Place(HMONITOR monitor, D2D1_RECT_F rect, float size = UiScale());
    bool Show(bool activate);   // false: Windows refused the foreground
    void Hide();
    D2D1_POINT_2F ToDip(POINT screenPx) const;   // a pointer position, in DIPs from the monitor's top-left

private:
    static LRESULT CALLBACK Proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    HWND hwnd_ = nullptr;
    Handler handler_;
    wuc::Desktop::DesktopWindowTarget target_{nullptr};
    wuc::ContainerVisual root_{nullptr};
    RECT monitorPx_{};
    float scale_ = 1;
};
}   // namespace ui
