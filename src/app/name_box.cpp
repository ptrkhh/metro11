#include "name_box.h"
#include <unknwn.h>   // before C++/WinRT, so it can use classic COM interfaces
#include <dwmapi.h>
#include <inputpaneinterop.h>
#include <winrt/Windows.UI.ViewManagement.h>
#include <algorithm>
#include <cmath>
#include <thread>
#include <utility>
#include "edges.h"
#include "files.h"
#include "look.h"
#include "ui.h"

namespace {
constexpr UINT_PTR kLostTimer = 1;   // another window of ours took the foreground

HWND g_box = nullptr, g_edit = nullptr;   // made once; hidden while no name is asked for
WNDPROC g_editProc = nullptr;             // Windows' own
HFONT g_font = nullptr;
HWND g_owner = nullptr;
bool g_open = false;
std::function<void(const std::wstring&)> g_done;

bool Close(bool save) {
    if (!g_open) return false;
    g_open = false;   // first, so the WM_ACTIVATE it gets as the owner takes over does nothing
    KillTimer(g_box, kLostTimer);
    // Hidden with the foreground, it would let Windows pick the next window: if that is an app, Start closes.
    if (GetForegroundWindow() == g_box) ui::ActivateInPlace(g_owner);
    std::wstring name(size_t(GetWindowTextLengthW(g_edit)), L'\0');   // only now: losing the keyboard ends an input method's composing
    name.resize(size_t(GetWindowTextW(g_edit, name.data(), int(name.size()) + 1)));
    ShowWindow(g_box, SW_HIDE);
    const auto done = std::exchange(g_done, nullptr);
    Log("name box: %s", save ? "saved" : "closed");
    if (save) done(name);
    return true;
}

LRESULT CALLBACK EditProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    // An input method that is composing gets its keys first: they arrive as VK_PROCESSKEY, so these two are the box's.
    if (msg == WM_KEYDOWN && (wp == VK_RETURN || wp == VK_ESCAPE)) {
        if (!(HIWORD(lp) & KF_REPEAT)) Close(wp == VK_RETURN);   // a repeat: Enter still held from the menu that opened it
        return 0;
    }
    if (msg == WM_CHAR && wp == L' ' && (HIWORD(lp) & KF_REPEAT)) return 0;   // the same for Space, which chooses there too
    if (msg == WM_CHAR && (wp == L'\r' || wp == L'\n' || wp == L'\t' || wp == VK_ESCAPE)) return 0;   // it would beep
    return CallWindowProcW(g_editProc, hwnd, msg, wp, lp);
}

// Windows shows it by itself only for a tap on a text field. It doesn't come up while there is a hardware keyboard. On a
// thread of its own: this asks another process, and the UI thread never waits while Start is open.
void ShowTouchKeyboard() {
    std::thread([window = g_box] {
        namespace wuv = winrt::Windows::UI::ViewManagement;
        winrt::init_apartment(winrt::apartment_type::single_threaded);
        try {
            const auto interop = winrt::get_activation_factory<wuv::InputPane, IInputPaneInterop>();
            const bool shown = winrt::capture<wuv::IInputPane2>(interop, &IInputPaneInterop::GetForWindow, window).TryShow();
            Log("name box: touch keyboard %s", shown ? "asked for" : "refused");
        } catch (const winrt::hresult_error& e) {
            Log("name box: no touch keyboard (0x%08lx)", static_cast<unsigned long>(e.code()));
        }
        winrt::uninit_apartment();
    }).detach();
}

LRESULT CALLBACK BoxProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_SETFOCUS:
        SetFocus(g_edit);
        return 0;
    case WM_POINTERDOWN: {   // around the text field, which is only as high as its text: as on it, at the nearest letter
        POINTER_INFO pi{};
        if (!GetPointerInfo(GET_POINTERID_WPARAM(wp), &pi)) return 0;
        ScreenToClient(g_edit, &pi.ptPixelLocation);
        RECT r{};
        GetClientRect(g_edit, &r);
        const LONG x = std::clamp(pi.ptPixelLocation.x, 0L, std::max(0L, r.right - 1));
        const int at = LOWORD(SendMessageW(g_edit, EM_CHARFROMPOS, 0, MAKELPARAM(x, r.bottom / 2)));
        SendMessageW(g_edit, EM_SETSEL, WPARAM(at), at);
        if (pi.pointerType == PT_TOUCH) ShowTouchKeyboard();
        return 0;
    }
    case WM_CTLCOLOREDIT:   // whatever Windows' own colours are
        SetTextColor(HDC(wp), RGB(0, 0, 0));
        SetBkColor(HDC(wp), RGB(255, 255, 255));
        return LRESULT(GetStockObject(WHITE_BRUSH));
    case WM_ACTIVATE:
        if (LOWORD(wp) != WA_INACTIVE) KillTimer(hwnd, kLostTimer);
        // Not at once: a press on the owner makes it active first and arrives then, and has to find the box still open, so
        // that it does nothing but close it (SaveNameBox). The bar or a pane only waits until this activation is over.
        else if (g_open && ui::IsOurs(HWND(lp))) SetTimer(hwnd, kLostTimer, HWND(lp) == g_owner ? 100 : USER_TIMER_MINIMUM, nullptr);
        break;
    case WM_TIMER:
        Close(true);
        return 0;
    case WM_CLOSE:   // Alt+F4: our windows never close themselves
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void Create(HWND owner) {
    WNDCLASSW wc{};
    wc.lpfnWndProc = BoxProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH));
    wc.lpszClassName = L"metro11-name";
    RegisterClassW(&wc);
    g_box = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, wc.lpszClassName, L"Group name", WS_POPUP, 0, 0, 0, 0, owner,
                            nullptr, wc.hInstance, nullptr);
    g_edit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 0, 0, 0, 0, g_box, nullptr, wc.hInstance, nullptr);
    if (!g_edit) {
        Log("name box: can't make it (error %lu)", GetLastError());
        return;
    }
    g_editProc = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(g_edit, GWLP_WNDPROC, LONG_PTR(EditProc)));
    SendMessageW(g_edit, EM_SETLIMITTEXT, 64, 0);
}
}   // namespace

void AskName(HMONITOR monitor, float size, D2D1_RECT_F anchor, const std::wstring& current, HWND owner,
             std::function<void(const std::wstring&)> done) {
    if (!g_box) Create(owner);
    if (!g_edit) return;
    g_owner = owner;
    const ui::Monitor mon = ui::MonitorOf(monitor, size);
    const auto px = [&mon](float dip) { return int(std::lround(dip * mon.scale)); };
    const HFONT font = CreateFontW(-px(look::kMenuText), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                   CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, look::kFont);
    SendMessageW(g_edit, WM_SETFONT, WPARAM(font), FALSE);
    DeleteObject(std::exchange(g_font, font));
    SendMessageW(g_edit, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, 0);
    TEXTMETRICW text{};
    const HDC dc = GetDC(g_edit);
    const HGDIOBJ old = SelectObject(dc, font);
    GetTextMetricsW(dc, &text);
    SelectObject(dc, old);
    ReleaseDC(g_edit, dc);
    const int w = px(look::kNameBoxWidth), h = px(look::kNameBoxHeight), pad = px(look::kNameBoxPad);
    SetWindowPos(g_edit, nullptr, pad, (h - text.tmHeight) / 2, w - 2 * pad, text.tmHeight, SWP_NOZORDER | SWP_NOACTIVATE);
    SetWindowTextW(g_edit, current.c_str());
    SendMessageW(g_edit, EM_SETSEL, 0, -1);
    const float x = std::clamp(anchor.left - look::kNameBoxPad, 8.0f, mon.w - look::kNameBoxWidth - 8);
    const float y = std::clamp((anchor.top + anchor.bottom - look::kNameBoxHeight) / 2, 8.0f, mon.h - look::kNameBoxHeight - 8);
    const auto cloak = [](BOOL on) { DwmSetWindowAttribute(g_box, DWMWA_CLOAK, &on, sizeof on); };
    cloak(TRUE);   // until it is drawn: a new window's first frame can be black, or what it held last time
    SetWindowPos(g_box, HWND_TOPMOST, mon.px.left + px(x), mon.px.top + px(y), w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    RedrawWindow(g_box, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_UPDATENOW | RDW_ALLCHILDREN);
    cloak(FALSE);
    RaiseEdges();
    g_done = std::move(done);
    g_open = true;
    const bool keyboard = ui::Activate(g_box);
    Log("name box: open%s", keyboard ? "" : "; Windows refused it the keyboard");
    if (TouchedLately()) ShowTouchKeyboard();
}

bool NameBoxOpen() { return g_open; }
bool SaveNameBox() { return Close(true); }
void CloseNameBox() { Close(false); }
