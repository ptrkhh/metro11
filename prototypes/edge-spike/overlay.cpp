#include "overlay.h"
#include <windows.ui.composition.interop.h>
#include <winrt/Windows.Foundation.h>   // defines the TypedEventHandler used by Completed
#include <chrono>
#include "pose.h"

using namespace winrt::Windows::UI::Composition;
namespace abi = ABI::Windows::UI::Composition::Desktop;

Overlay::Overlay() {
    WNDCLASSW wc{};
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"metro11-edge-overlay";
    RegisterClassW(&wc);
    hwnd_ = CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                            wc.lpszClassName, L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, wc.hInstance, nullptr);

    compositor_ = Compositor();
    winrt::check_hresult(compositor_.as<abi::ICompositorDesktopInterop>()->CreateDesktopWindowTarget(
        hwnd_, TRUE, reinterpret_cast<abi::IDesktopWindowTarget**>(winrt::put_abi(target_))));
    root_ = compositor_.CreateContainerVisual();
    target_.Root(root_);
    card_ = compositor_.CreateSpriteVisual();
    root_.Children().InsertAtTop(card_);
}

void Overlay::Begin(Edge e, const RECT& m, UINT dpi) {
    ++generation_;
    edge_ = e;
    const float scale = float(dpi) / 96.0f;   // the root is scaled so its children use DIPs
    monW_ = float(m.right - m.left) / scale;
    monH_ = float(m.bottom - m.top) / scale;
    root_.Scale({scale, scale, 1.0f});
    card_.StopAnimation(L"Offset");
    card_.StopAnimation(L"Size");
    card_.Size({0.0f, 0.0f});   // nothing shows before the first Track
    card_.Brush(compositor_.CreateColorBrush(e == Edge::Right ? winrt::Windows::UI::Color{255, 0, 0, 0}
                                                              : winrt::Windows::UI::Color{255, 0x2B, 0x57, 0x9A}));
    SetWindowPos(hwnd_, HWND_TOPMOST, m.left, m.top, m.right - m.left, m.bottom - m.top,
                 SWP_SHOWWINDOW | SWP_NOACTIVATE);
}

void Overlay::Track(float fingerXDip, float fingerYDip) {
    const CardPose p = PoseFor(edge_, fingerXDip, fingerYDip, monW_, monH_);
    card_.Offset({p.x, p.y, 0.0f});
    card_.Size({p.w, p.h});
}

void Overlay::End(bool commit) {
    const auto size = card_.Size();
    const auto offset = card_.Offset();
    CardPose rest;
    if (commit)   // the bar fully in, or the card filling the monitor
        rest = edge_ == Edge::Right ? CardPose{monW_ - kBarWidthDip, 0, kBarWidthDip, monH_} : CardPose{0, 0, monW_, monH_};
    else if (edge_ == Edge::Right)   // otherwise slide back off its own edge
        rest = {monW_, offset.y, size.x, size.y};
    else if (edge_ == Edge::Left)
        rest = {-size.x, offset.y, size.x, size.y};
    else
        rest = {offset.x, -size.y, size.x, size.y};

    const auto ease = compositor_.CreateCubicBezierEasingFunction({0.1f, 0.9f}, {0.2f, 1.0f});
    const auto offsetAnimation = compositor_.CreateVector3KeyFrameAnimation();
    offsetAnimation.InsertKeyFrame(1.0f, {rest.x, rest.y, 0.0f}, ease);
    offsetAnimation.Duration(std::chrono::milliseconds(367));
    const auto sizeAnimation = compositor_.CreateVector2KeyFrameAnimation();
    sizeAnimation.InsertKeyFrame(1.0f, {rest.w, rest.h}, ease);
    sizeAnimation.Duration(std::chrono::milliseconds(367));

    const auto batch = compositor_.CreateScopedBatch(CompositionBatchTypes::Animation);
    card_.StartAnimation(L"Offset", offsetAnimation);
    card_.StartAnimation(L"Size", sizeAnimation);
    batch.End();
    batch.Completed([this, generation = generation_](auto&&, auto&&) {
        if (generation == generation_) ShowWindow(hwnd_, SW_HIDE);
    });
}
