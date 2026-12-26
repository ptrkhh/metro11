#include "start_tip.h"
#include <cmath>
#include <memory>
#include "app.h"
#include "corners.h"
#include "look.h"
#include "start.h"
#include "ui.h"

namespace {
namespace wuc = winrt::Windows::UI::Composition;

std::unique_ptr<ui::Layer> g_tip;   // never takes the foreground; a click on it opens or leaves Start
HMONITOR g_tipMonitor = nullptr;
bool g_tipPressed = false;          // the first button went down on the tip

// In Windows' DIPs. The taskbar's window keeps its height while the taskbar is hidden. Nothing here waits on Explorer.
float TaskbarHeight() {
    const HWND bar = FindWindowW(L"Shell_TrayWnd", nullptr);
    const UINT dpi = bar ? GetDpiForWindow(bar) : 0;
    RECT r;
    if (!dpi || !GetWindowRect(bar, &r)) return look::kStartTip;
    const float h = float(r.bottom - r.top) * 96.0f / float(dpi);
    return h >= 24 && h <= 96 ? h : look::kStartTip;   // out of range: not a taskbar along the bottom
}

bool TipMessage(UINT msg, WPARAM wp, LPARAM, LRESULT&) {
    switch (msg) {
    case WM_POINTERUP: {   // the click landed on our window, so Windows lets us take the foreground
        const bool click = g_tipPressed && !IS_POINTER_CANCELED_WPARAM(wp);
        g_tipPressed = false;
        POINTER_INFO info;
        RECT tip;
        if (!click || !GetPointerInfo(GET_POINTERID_WPARAM(wp), &info) || !GetWindowRect(g_tip->Hwnd(), &tip) ||
            !PtInRect(&tip, info.ptPixelLocation))
            return true;   // released off the tip: nothing, as every other pressed item
        const HMONITOR m = g_tipMonitor;
        ResetStartCorner();   // hides the tip; the corner waits for the cursor to leave
        StartToggle(m);
        return true;
    }
    case WM_POINTERDOWN:
        g_tipPressed = IS_POINTER_FIRSTBUTTON_WPARAM(wp);   // a right click does nothing
        return true;
    }
    return false;
}
}   // namespace

LONG StartTipSide(HMONITOR m) { return std::lround(TaskbarHeight() * ui::MonitorOf(m, 1).scale); }

LONG ShowStartTip(HMONITOR m) {
    if (!g_tip) g_tip = std::make_unique<ui::Layer>(WS_EX_NOACTIVATE, TipMessage);
    g_tipMonitor = m;
    const ui::Monitor mon = ui::MonitorOf(m, 1);   // Windows' DIPs, like the corner zones
    const LONG px = StartTipSide(m);
    const float s = float(px) / mon.scale, logo = s * look::kStartTipLogo, pad = (s - logo) / 2;
    const uint32_t accent = CurrentSettings().startAccent;
    g_tip->Root().Children().RemoveAll();
    const wuc::SpriteVisual box = ui::Sprite(s, s, mon.scale, [=](ID2D1DeviceContext* dc) {
        ui::FillRect(dc, {0, 0, s, s}, accent);
        ui::StartLogo(dc, {0, 0, s, s}, logo, look::kStartTipLogoColor);
    });
    box.Children().InsertAtTop(ui::Shine(s, s, mon.scale, {pad, pad, pad + logo, pad + logo}, [=](ID2D1DeviceContext* dc) {
        ui::StartLogo(dc, {0, 0, s, s}, logo, look::kText);
    }));
    const float top = ui::Snap(mon.h - s, mon.scale);
    box.Offset({0, top, 0});   // Place keeps monitor positions: the sprite sits where the window is
    g_tip->Root().Children().InsertAtTop(box);
    g_tip->Place(m, {0, top, s, mon.h}, 1);
    g_tip->Show(false);   // above the taskbar, which shows itself when the cursor reaches the bottom edge
    return px;
}

void HideStartTip() {
    if (!g_tip) return;
    g_tip->Hide();
    g_tip->Root().Children().RemoveAll();   // and the shine stops; the next showing starts its own
}
