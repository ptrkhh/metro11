#include "ui.h"
#include <DispatcherQueue.h>
#include <d3d11.h>
#include <dxgi.h>
#include <shellscalingapi.h>
#include <windows.ui.composition.interop.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.DirectX.h>
#include <winrt/Windows.System.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <vector>
#include "app.h"
#include "files.h"
#include "look.h"
#include "motion.h"

namespace ui {
namespace {
namespace abi = ABI::Windows::UI::Composition;
namespace dx = winrt::Windows::Graphics::DirectX;

winrt::Windows::System::DispatcherQueueController g_queue{nullptr};
wuc::Compositor g_compositor{nullptr};
wuc::CompositionGraphicsDevice g_graphics{nullptr};
unsigned g_device = 0;   // goes up when g_graphics gets a new device: every surface drawn before has lost its content
bool g_whole = true;     // the drawing under way has all its bitmaps so far
wuc::CompositionEasingFunction g_ease{nullptr}, g_linear{nullptr};
winrt::com_ptr<ID2D1Factory1> g_d2d;
winrt::com_ptr<IDWriteFactory> g_dwrite;
winrt::com_ptr<ID2D1PathGeometry> g_logo;
HWND g_previous = nullptr;
HWND g_home = nullptr;   // Start or a starting app's splash, while it is up
HWND g_inPlace = nullptr;   // ActivateInPlace is activating it (see Layer::Proc)
std::vector<HWND> g_outOfPictures;   // see OutOfPictures
float g_uiScale = 1;   // the charms size (tray menu)
float g_startScale = 1;   // the Start size (tray menu)

// Direct2D on a new Direct3D device: the GPU's, or WARP (software) if the GPU can't make one.
winrt::com_ptr<ID2D1Device> NewDevice() {
    winrt::com_ptr<ID3D11Device> d3d;
    HRESULT hr = E_FAIL;
    for (const D3D_DRIVER_TYPE type : {D3D_DRIVER_TYPE_HARDWARE, D3D_DRIVER_TYPE_WARP}) {
        hr = D3D11CreateDevice(nullptr, type, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION,
                               d3d.put(), nullptr, nullptr);
        if (SUCCEEDED(hr)) break;
    }
    winrt::check_hresult(hr);
    winrt::com_ptr<ID2D1Device> d2d;
    winrt::check_hresult(g_d2d->CreateDevice(d3d.as<IDXGIDevice>().get(), d2d.put()));
    return d2d;
}

// Draws into `surface`; false if that failed, even in part. After a GPU reset or removal (driver update, sleep), moves
// drawing to a new device first.
bool Draw(const wuc::CompositionDrawingSurface& surface, float scale, const DrawFn& draw) {
    const auto interop = surface.as<abi::ICompositionDrawingSurfaceInterop>();
    winrt::com_ptr<ID2D1DeviceContext> dc;
    POINT offset{};
    HRESULT hr = interop->BeginDraw(nullptr, __uuidof(ID2D1DeviceContext), dc.put_void(), &offset);
    if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET) {
        Log("ui: the graphics device was lost; making a new one");
        winrt::check_hresult(g_graphics.as<abi::ICompositionGraphicsDeviceInterop>()->SetRenderingDevice(NewDevice().get()));
        ++g_device;
        hr = interop->BeginDraw(nullptr, __uuidof(ID2D1DeviceContext), dc.put_void(), &offset);
    }
    if (FAILED(hr)) {
        Log("ui: can't draw (0x%08lx)", static_cast<unsigned long>(hr));
        return false;
    }
    dc->SetDpi(96.0f * scale, 96.0f * scale);   // from here on, the drawing code works in DIPs
    dc->SetTransform(D2D1::Matrix3x2F::Translation(float(offset.x) / scale, float(offset.y) / scale));
    dc->Clear(D2D1::ColorF(0, 0.0f));
    g_whole = true;
    draw(dc.get());
    const HRESULT end = interop->EndDraw();
    if (FAILED(end)) Log("ui: EndDraw failed (0x%08lx)", static_cast<unsigned long>(end));
    return SUCCEEDED(end) && g_whole;
}

winrt::com_ptr<IDWriteTextFormat> Format(const wchar_t* font, float size, DWRITE_FONT_WEIGHT weight) {
    winrt::com_ptr<IDWriteTextFormat> f;
    winrt::check_hresult(g_dwrite->CreateTextFormat(font, nullptr, weight, DWRITE_FONT_STYLE_NORMAL,
                                                    DWRITE_FONT_STRETCH_NORMAL, size, L"en-us", f.put()));
    f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    const DWRITE_TRIMMING trimming{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
    winrt::com_ptr<IDWriteInlineObject> ellipsis;   // a long name ends in "..." instead of running out of its box
    if (SUCCEEDED(g_dwrite->CreateEllipsisTrimmingSign(f.get(), ellipsis.put()))) f->SetTrimming(&trimming, ellipsis.get());
    return f;
}

winrt::com_ptr<ID2D1SolidColorBrush> Brush(ID2D1DeviceContext* dc, uint32_t argb) {
    winrt::com_ptr<ID2D1SolidColorBrush> b;
    winrt::check_hresult(dc->CreateSolidColorBrush(D2D1::ColorF(argb & 0xFFFFFF, float(argb >> 24) / 255.0f), b.put()));
    return b;
}

void Write(ID2D1DeviceContext* dc, std::wstring_view text, const wchar_t* font, float size, DWRITE_FONT_WEIGHT weight,
           D2D1_RECT_F box, uint32_t argb, DWRITE_TEXT_ALIGNMENT align, DWRITE_PARAGRAPH_ALIGNMENT valign) {
    const auto format = Format(font, size, weight);
    format->SetTextAlignment(align);
    format->SetParagraphAlignment(valign);
    dc->DrawText(text.data(), UINT32(text.size()), format.get(), box, Brush(dc, argb).get(), D2D1_DRAW_TEXT_OPTIONS_CLIP);
}
}   // namespace

void Init() {
    const DispatcherQueueOptions options{sizeof options, DQTYPE_THREAD_CURRENT, DQTAT_COM_STA};
    winrt::check_hresult(CreateDispatcherQueueController(
        options, reinterpret_cast<ABI::Windows::System::IDispatcherQueueController**>(winrt::put_abi(g_queue))));
    g_compositor = wuc::Compositor();
    g_ease = g_compositor.CreateCubicBezierEasingFunction({motion::kEaseX1, motion::kEaseY1},
                                                          {motion::kEaseX2, motion::kEaseY2});
    g_linear = g_compositor.CreateLinearEasingFunction();
    winrt::check_hresult(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, g_d2d.put()));
    winrt::check_hresult(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                             reinterpret_cast<IUnknown**>(g_dwrite.put())));
    winrt::check_hresult(g_compositor.as<abi::ICompositorInterop>()->CreateGraphicsDevice(
        NewDevice().get(), reinterpret_cast<abi::ICompositionGraphicsDevice**>(winrt::put_abi(g_graphics))));
    // The Start charm's logo: four quads in the 24-unit box of the mockup the user chose (visual-style.html).
    winrt::check_hresult(g_d2d->CreatePathGeometry(g_logo.put()));
    winrt::com_ptr<ID2D1GeometrySink> sink;
    winrt::check_hresult(g_logo->Open(sink.put()));
    const D2D1_POINT_2F quads[4][4] = {{{3, 5.5f}, {10, 4.5f}, {10, 11.5f}, {3, 11.5f}},
                                       {{11, 4.3f}, {21, 3}, {21, 11.5f}, {11, 11.5f}},
                                       {{3, 12.5f}, {10, 12.5f}, {10, 19.5f}, {3, 18.5f}},
                                       {{11, 12.5f}, {21, 12.5f}, {21, 21}, {11, 19.7f}}};
    for (const auto& q : quads) {
        sink->BeginFigure(q[0], D2D1_FIGURE_BEGIN_FILLED);
        sink->AddLines(q + 1, 3);
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    }
    winrt::check_hresult(sink->Close());
}

wuc::Compositor Compositor() { return g_compositor; }

Monitor MonitorOf(HMONITOR m, float size) {
    MONITORINFO mi{sizeof mi};
    GetMonitorInfoW(m, &mi);
    UINT dpiX = 96, dpiY = 96;
    GetDpiForMonitor(m, MDT_EFFECTIVE_DPI, &dpiX, &dpiY);
    const float scale = float(dpiX) / 96.0f * size;
    return {mi.rcMonitor, scale, float(mi.rcMonitor.right - mi.rcMonitor.left) / scale,
            float(mi.rcMonitor.bottom - mi.rcMonitor.top) / scale};
}

float Snap(float dip, float scale) { return std::round(dip * scale) / scale; }

void SetUiScale(float scale) { g_uiScale = scale; }
float UiScale() { return g_uiScale; }
void SetStartScale(float scale) { g_startScale = scale; }
float StartScale() { return g_startScale; }

wuc::SpriteVisual Sprite(float w, float h, float scale, const DrawFn& draw, Drawing* kept) {
    const float wPx = std::max(1.0f, std::ceil(w * scale)), hPx = std::max(1.0f, std::ceil(h * scale));
    wuc::CompositionBrush brush = kept && kept->device == g_device ? kept->brush : nullptr;
    if (!brush) {
        const wuc::CompositionDrawingSurface surface = g_graphics.CreateDrawingSurface(
            {wPx, hPx}, dx::DirectXPixelFormat::B8G8R8A8UIntNormalized, dx::DirectXAlphaMode::Premultiplied);
        const bool drawn = Draw(surface, scale, draw);
        brush = g_compositor.CreateSurfaceBrush(surface);
        if (kept) *kept = {drawn ? brush : nullptr, g_device};
    }
    if (kept) kept->used = true;
    wuc::SpriteVisual sprite = g_compositor.CreateSpriteVisual();
    sprite.Brush(brush);
    sprite.Size({wPx / scale, hPx / scale});
    return sprite;
}

winrt::Windows::UI::Color ColorOf(uint32_t argb) {
    return {uint8_t(argb >> 24), uint8_t(argb >> 16), uint8_t(argb >> 8), uint8_t(argb)};
}

wuc::SpriteVisual Fill(float w, float h, uint32_t argb) {
    wuc::SpriteVisual v = g_compositor.CreateSpriteVisual();
    v.Brush(g_compositor.CreateColorBrush(ColorOf(argb)));
    v.Size({w, h});
    return v;
}

wuc::SpriteVisual Shine(float w, float h, float scale, D2D1_RECT_F box, const DrawFn& mask) {
    const float band = look::kShineBand * (box.right - box.left), lean = look::kShineLean;
    const float dx = band / (1 + lean * lean);   // the gradient's vector is square to the band: (dx, lean * dx)
    const auto light = g_compositor.CreateLinearGradientBrush();
    light.MappingMode(wuc::CompositionMappingMode::Absolute);
    light.StartPoint({0, box.top});
    light.EndPoint({dx, box.top + lean * dx});
    light.ColorStops().Append(g_compositor.CreateColorGradientStop(0, ColorOf(0x00FFFFFF)));
    light.ColorStops().Append(g_compositor.CreateColorGradientStop(0.5f, ColorOf(0xFFFFFFFF)));
    light.ColorStops().Append(g_compositor.CreateColorGradientStop(1, ColorOf(0x00FFFFFF)));
    // From just left of the box's top-left corner to just right of its bottom-right one.
    Animate(light, L"Offset.X", box.left - band, box.right + lean * (box.bottom - box.top), motion::kShineDelayMs,
            motion::kShineMs, true);
    const wuc::SpriteVisual sprite = Sprite(w, h, scale, mask);
    const auto brush = g_compositor.CreateMaskBrush();
    brush.Mask(sprite.Brush());
    brush.Source(light);
    sprite.Brush(brush);
    return sprite;
}

void FillRect(ID2D1DeviceContext* dc, D2D1_RECT_F r, uint32_t argb) { dc->FillRectangle(r, Brush(dc, argb).get()); }

void Text(ID2D1DeviceContext* dc, std::wstring_view text, float size, DWRITE_FONT_WEIGHT weight, D2D1_RECT_F box,
          uint32_t argb, DWRITE_TEXT_ALIGNMENT align, DWRITE_PARAGRAPH_ALIGNMENT valign) {
    Write(dc, text, look::kFont, size, weight, box, argb, align, valign);
}

void Lines(ID2D1DeviceContext* dc, std::wstring_view text, float size, DWRITE_FONT_WEIGHT weight, float line, D2D1_RECT_F box,
           uint32_t argb) {
    const auto format = Format(look::kFont, size, weight);
    if (box.bottom - box.top >= 2 * line) format->SetWordWrapping(DWRITE_WORD_WRAPPING_EMERGENCY_BREAK);   // also in a word too long for a line
    // All lines the same height, whatever font a letter comes from; Segoe UI's letters in its middle.
    format->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM, line, line / 2 + 0.414f * size);
    dc->DrawText(text.data(), UINT32(text.size()), format.get(), box, Brush(dc, argb).get(),
                 D2D1_DRAW_TEXT_OPTIONS_CLIP | D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
}

float TextWidth(std::wstring_view text, float size, DWRITE_FONT_WEIGHT weight) {
    winrt::com_ptr<IDWriteTextLayout> layout;
    if (FAILED(g_dwrite->CreateTextLayout(text.data(), UINT32(text.size()), Format(look::kFont, size, weight).get(),
                                          1e4f, 1e3f, layout.put())))
        return 0;
    DWRITE_TEXT_METRICS m{};
    layout->GetMetrics(&m);
    return std::ceil(m.widthIncludingTrailingWhitespace);   // whole: a box that rounding made a hair too narrow ends the text in "..."
}

void Glyph(ID2D1DeviceContext* dc, wchar_t glyph, float size, D2D1_RECT_F box, uint32_t argb) {
    Write(dc, std::wstring_view(&glyph, 1), look::kIconFont, size, DWRITE_FONT_WEIGHT_NORMAL, box, argb,
          DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
}

void Symbol(ID2D1DeviceContext* dc, wchar_t symbol, float size, D2D1_POINT_2F middle, uint32_t argb) {
    const float box = 2 * size;   // room enough not to be cut
    winrt::com_ptr<IDWriteTextLayout> layout;
    if (FAILED(g_dwrite->CreateTextLayout(&symbol, 1, Format(look::kSymbolFont, size, DWRITE_FONT_WEIGHT_NORMAL).get(), box, box, layout.put())))
        return;
    DWRITE_OVERHANG_METRICS ink{};   // how far it sticks out of the box: here less than 0
    layout->GetOverhangMetrics(&ink);
    dc->DrawTextLayout({middle.x - (box + ink.right - ink.left) / 2, middle.y - (box + ink.bottom - ink.top) / 2}, layout.get(),
                       Brush(dc, argb).get(), D2D1_DRAW_TEXT_OPTIONS_NO_SNAP);
}

void Ring(ID2D1DeviceContext* dc, D2D1_POINT_2F middle, float width, float line, uint32_t argb) {
    const float radius = (width - line) / 2;
    dc->DrawEllipse({middle, radius, radius}, Brush(dc, argb).get(), line);
}

void StartLogo(ID2D1DeviceContext* dc, D2D1_RECT_F box, float size, uint32_t argb) {
    D2D1::Matrix3x2F old;
    dc->GetTransform(&old);
    const float x = (box.left + box.right - size) / 2, y = (box.top + box.bottom - size) / 2;
    dc->SetTransform(D2D1::Matrix3x2F::Scale(size / 24, size / 24) * D2D1::Matrix3x2F::Translation(x, y) * old);
    dc->FillGeometry(g_logo.get(), Brush(dc, argb).get());
    dc->SetTransform(old);
}

void Bitmap(ID2D1DeviceContext* dc, const Pixels& image, D2D1_RECT_F box) {
    if (image.Empty()) return;
    winrt::com_ptr<ID2D1Bitmap1> bitmap;
    const auto props = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE,
                                               D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
    if (FAILED(dc->CreateBitmap({UINT32(image.w), UINT32(image.h)}, image.bgra.data(), UINT32(image.w) * 4, props, bitmap.put()))) {
        g_whole = false;
        return;
    }
    dc->DrawBitmap(bitmap.get(), box, 1.0f, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC, nullptr, nullptr);
}

void Move(const wuc::Visual& v, const wchar_t* channel, float to, int ms) {
    const auto a = g_compositor.CreateScalarKeyFrameAnimation();
    a.InsertKeyFrame(1.0f, to, g_ease);
    a.Duration(std::chrono::milliseconds(ms));
    v.StartAnimation(channel, a);
}

void Fade(const wuc::Visual& v, float to, int ms) {
    const auto a = g_compositor.CreateScalarKeyFrameAnimation();
    a.InsertKeyFrame(1.0f, to, g_linear);
    a.Duration(std::chrono::milliseconds(ms));
    v.StartAnimation(L"Opacity", a);
}

void Press(const wuc::Visual& v, bool down) {
    const auto size = v.Size();
    v.CenterPoint({size.x / 2, size.y / 2, 0.0f});
    ScaleTo(v, down ? motion::kPressScale : 1.0f, motion::kPressMs);
}

void ScaleTo(const wuc::Visual& v, float scale, int ms) {
    const auto a = g_compositor.CreateVector3KeyFrameAnimation();
    a.InsertKeyFrame(1.0f, {scale, scale, 1.0f}, g_ease);
    a.Duration(std::chrono::milliseconds(ms));
    v.StartAnimation(L"Scale", a);
}

wuc::CompositionEasingFunction MainCurve() { return g_ease; }

void JumpX(const wuc::Visual& v, float x) {
    v.StopAnimation(L"Offset.X");
    auto o = v.Offset();
    o.x = x;
    v.Offset(o);
}

void JumpOpacity(const wuc::Visual& v, float o) {
    v.StopAnimation(L"Opacity");
    v.Opacity(o);
}

void Animate(const wuc::CompositionObject& v, const wchar_t* channel, float from, float to, int delayMs, int ms, bool linear,
             const wuc::CompositionEasingFunction& curve) {
    const auto a = g_compositor.CreateScalarKeyFrameAnimation();
    a.InsertKeyFrame(0.0f, from);
    a.InsertKeyFrame(1.0f, to, curve ? curve : linear ? g_linear : g_ease);
    a.Duration(std::chrono::milliseconds(ms));
    a.DelayTime(std::chrono::milliseconds(delayMs));
    a.DelayBehavior(wuc::AnimationDelayBehavior::SetInitialValueBeforeDelay);
    v.StartAnimation(channel, a);
}

void Then(const std::function<void()>& start, std::function<void()> done) {
    const auto batch = g_compositor.CreateScopedBatch(wuc::CompositionBatchTypes::Animation);
    batch.Completed([done = std::move(done)](auto&&, auto&&) { done(); });   // before End: it could be done by then
    start();
    batch.End();
}

bool IsOurs(HWND w) { return w && GetWindowThreadProcessId(w, nullptr) == GetCurrentThreadId(); }

bool Activate(HWND w) {
    if (SetForegroundWindow(w)) return true;
    INPUT input{};
    input.type = INPUT_MOUSE;   // moves nothing, clicks nothing
    SendInput(1, &input, sizeof input);
    return SetForegroundWindow(w) != FALSE;
}

void RememberForeground() {
    // Kept from when Start opened, also under a splash: now it could be Quick Settings, over a pane over Start.
    if (g_home) return;
    const HWND f = GetForegroundWindow();
    if (!IsOurs(f)) g_previous = f;
}

void RestoreForeground() {
    if (!IsOurs(GetForegroundWindow())) return;
    if (g_home && IsWindowVisible(g_home)) {   // back to Start or the splash under the charms
        ActivateInPlace(g_home);
    } else if (g_previous && IsWindow(g_previous)) {
        SetForegroundWindow(g_previous);
    }
}

void ActivateInPlace(HWND w) {
    g_inPlace = w;
    SetForegroundWindow(w);
    g_inPlace = nullptr;
}

void SetForegroundHome(HWND w) { g_home = w; }

HWND PreviousForeground() { return g_previous; }

void SetPreviousForeground(HWND w) { g_previous = w; }

bool CursorSuppressed() {
    CURSORINFO ci{sizeof ci};
    return GetCursorInfo(&ci) && (ci.flags & CURSOR_SUPPRESSED);
}

bool MouseButtonHeld() { return ((GetAsyncKeyState(VK_LBUTTON) | GetAsyncKeyState(VK_RBUTTON) | GetAsyncKeyState(VK_MBUTTON)) & 0x8000) != 0; }

void OutOfPictures() {
    EnumThreadWindows(
        GetCurrentThreadId(),
        [](HWND w, LPARAM) -> BOOL {
            if (IsWindowVisible(w) && SetWindowDisplayAffinity(w, WDA_EXCLUDEFROMCAPTURE)) g_outOfPictures.push_back(w);
            return TRUE;
        },
        0);
}

void BackInPictures() {   // a hidden one stays on the list, for Layer::Show
    std::erase_if(g_outOfPictures, [](HWND w) {
        return !IsWindow(w) || (IsWindowVisible(w) && SetWindowDisplayAffinity(w, WDA_NONE));
    });
}

Layer::Layer(DWORD exStyle, Handler handler) : handler_(std::move(handler)) {
    static const bool registered = [] {
        WNDCLASSW wc{};
        wc.lpfnWndProc = Proc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = L"metro11-layer";
        return RegisterClassW(&wc) != 0;
    }();
    if (!registered) Log("ui: can't register the window class (error %lu)", GetLastError());
    hwnd_ = CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | exStyle, L"metro11-layer", L"",
                            WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, GetModuleHandleW(nullptr), this);
    winrt::check_hresult(g_compositor.as<abi::Desktop::ICompositorDesktopInterop>()->CreateDesktopWindowTarget(
        hwnd_, TRUE, reinterpret_cast<abi::Desktop::IDesktopWindowTarget**>(winrt::put_abi(target_))));
    root_ = g_compositor.CreateContainerVisual();
    target_.Root(root_);
}

LRESULT CALLBACK Layer::Proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE)
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, LONG_PTR(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams));
    auto* self = reinterpret_cast<Layer*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    // Going back to the home (Start, a splash) or a menu's owner keeps its place in the Z order (activation raises a window,
    // and sends this first): raised, it would cover the closing bar, clock box, pane or menu for a frame.
    if (msg == WM_WINDOWPOSCHANGING && hwnd == g_inPlace)
        reinterpret_cast<WINDOWPOS*>(lp)->flags |= SWP_NOZORDER;
    LRESULT result = 0;
    if (self && self->handler_ && self->handler_(msg, wp, lp, result)) return result;
    if (msg == WM_SYSCOMMAND && (wp & 0xFFF0) == SC_CLOSE) return 0;   // Alt+F4: our windows never close themselves
    if (msg == WM_CLOSE) {   // a polite close of the process (taskkill, Restart Manager): quit through the app's own Quit path
        if (const HWND app = FindWindowW(kAppWindowClass, nullptr)) PostMessageW(app, WM_CLOSE, 0, 0);
        return 0;
    }
    const bool noActivate = (GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_NOACTIVATE) != 0;
    if (noActivate && msg == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    if (noActivate && msg == WM_POINTERACTIVATE) return PA_NOACTIVATE;
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void Layer::Place(HMONITOR monitor, D2D1_RECT_F r, float size) {
    const Monitor m = MonitorOf(monitor, size);
    monitorPx_ = m.px;
    scale_ = m.scale;
    const int left = int(std::lround(r.left * m.scale)), top = int(std::lround(r.top * m.scale));
    const int right = int(std::lround(r.right * m.scale)), bottom = int(std::lround(r.bottom * m.scale));
    SetWindowPos(hwnd_, HWND_TOPMOST, m.px.left + left, m.px.top + top, right - left, bottom - top, SWP_NOACTIVATE);
    root_.Scale({m.scale, m.scale, 1.0f});
    root_.Offset({float(-left), float(-top), 0.0f});
}

bool Layer::Show(bool activate) {
    SetWindowPos(hwnd_, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    if (std::erase(g_outOfPictures, hwnd_)) SetWindowDisplayAffinity(hwnd_, WDA_NONE);   // only now that it isn't hidden
    return !activate || Activate(hwnd_);
}

void Layer::Hide() { ShowWindow(hwnd_, SW_HIDE); }

D2D1_POINT_2F Layer::ToDip(POINT p) const {
    return {float(p.x - monitorPx_.left) / scale_, float(p.y - monitorPx_.top) / scale_};
}
}   // namespace ui
