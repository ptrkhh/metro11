#include "search_flip.h"
#include <dwmapi.h>
#include <algorithm>
#include <memory>
#include <thread>
#include <utility>
#include <vector>
#include "app.h"
#include "apps.h"
#include "apps_view.h"
#include "edges.h"
#include "files.h"
#include "keys.h"
#include "launch.h"
#include "look.h"
#include "new_apps.h"
#include "pane.h"
#include "search_opening.h"
#include "splash.h"
#include "start.h"
#include "windows.h"

namespace {
constexpr UINT_PTR kLookTimer = 1;
constexpr UINT kLookMs = 30;
constexpr UINT kScreenMessage = WM_APP + 12;   // the picture was taken: wParam is its g_generation, lParam a Pixels to delete

std::unique_ptr<ui::Layer> g_cover;   // shows the picture
unsigned g_generation = 0;            // so an older picture or splash can't touch a newer cover
struct Opened {
    HWND search = nullptr;            // its window. Null: Search hasn't been opened, or it is over
    std::vector<HWND> old;            // the windows on the screen from before it, sorted
    HWND before = nullptr;            // the one of them that was in front
    HMONITOR monitor = nullptr;
    ui::Monitor mon;
    RECT at{};                        // where Search was as it lost the foreground
    ULONGLONG leftMs = 0;             // when that was; 0: it has it
    ULONGLONG openedMs = 0;
    bool picture = false, covered = false;   // the picture is there; it is on the screen
    bool flipping = false;            // the splash covers it soon, and it goes then
    SearchOpening opening;
} g_now;

// Our own windows (the charms, as Search was opened from them) aren't in the picture.
void HideFromPicture(bool hide) {
    EnumThreadWindows(
        GetCurrentThreadId(),
        [](HWND w, LPARAM hide) -> BOOL {
            if (!hide || IsWindowVisible(w)) SetWindowDisplayAffinity(w, hide ? WDA_EXCLUDEFROMCAPTURE : WDA_NONE);
            return TRUE;
        },
        hide);
}

// On a worker thread: it takes some 20 ms, and Search is on its way in.
void TakeScreen(RECT px, HWND notify, unsigned id) {
    std::thread([px, notify, id] {
        DwmFlush();   // the next frame is the first without our windows
        auto p = std::make_unique<Pixels>();
        const int w = px.right - px.left, h = px.bottom - px.top;
        const BITMAPINFO info{{sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB}};
        const HDC screen = GetDC(nullptr), dc = CreateCompatibleDC(screen);
        void* bits = nullptr;
        const HBITMAP bitmap = CreateDIBSection(screen, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (bitmap) {
            const HGDIOBJ old = SelectObject(dc, bitmap);
            if (BitBlt(dc, 0, 0, w, h, screen, px.left, px.top, SRCCOPY)) {
                GdiFlush();
                const auto* from = static_cast<const uint8_t*>(bits);
                p->bgra.assign(from, from + size_t(w) * h * 4);
                for (size_t i = 3; i < p->bgra.size(); i += 4) p->bgra[i] = 0xFF;
                p->w = w;
                p->h = h;
            }
            SelectObject(dc, old);
            DeleteObject(bitmap);
        }
        DeleteDC(dc);
        ReleaseDC(nullptr, screen);
        if (PostMessageW(notify, kScreenMessage, id, reinterpret_cast<LPARAM>(p.get()))) p.release();
    }).detach();
}

void ShowCover(bool show) {
    if (g_now.covered == show || !g_now.picture) return;
    g_now.covered = show;
    if (!show) return g_cover->Hide();
    g_cover->Show(false);
    RaiseEdges();
}

// Windows' question, on our desktop or, as is usual, on one of its own.
bool AdminAsked(HWND w) {
    const HDESK desktop = OpenInputDesktop(0, FALSE, DESKTOP_READOBJECTS);
    if (!desktop) return true;
    CloseDesktop(desktop);
    return w && IsAdminQuestion(w);
}

void Flip(const App& app, const std::shared_ptr<const std::vector<App>>& apps, HWND w) {
    Log("search: %ls opened after %llu ms%s", app.name.c_str(), GetTickCount64() - g_now.leftMs, g_now.picture ? "" : ", without a picture");
    g_now.flipping = true;
    KillTimer(g_cover->Hwnd(), kLookTimer);
    ShowCover(true);
    NoteAppOpened(app.id);
    OpenSplash(g_now.monitor, app, apps, w, LogoPlace(*g_cover, g_now.at, g_now.mon), AppPlate(app, g_now.mon.scale),
               [id = g_generation] { if (id == g_generation) EndSearchFlip(); }, [](HWND, WPARAM) {},
               app.tileColor ? app.tileColor : CurrentSettings().startAccent);
}

void Look(HWND w) {
    w = GetAncestor(w, GA_ROOT);   // a Store app's own window lies in a frame
    const auto apps = Apps();
    const App* app = nullptr;
    SearchFront front = SearchFront::Hidden;
    if (StartOpen() || LastLeaveKey() > g_now.openedMs || AdminAsked(w)) front = SearchFront::Elsewhere;   // Win+S also opens it
    else if (w && (w == g_now.before || ui::IsOurs(w))) front = SearchFront::Elsewhere;
    else if (w && (app = AppOfWindow(w, *apps))) front = MonitorFromWindow(w, MONITOR_DEFAULTTONEAREST) == g_now.monitor
                                                             ? SearchFront::App : SearchFront::Elsewhere;
    else if (w && OnScreen(w)) front = SearchFront::Nameless;
    const bool old = w && std::binary_search(g_now.old.begin(), g_now.old.end(), w);
    switch (g_now.opening.Look(GetTickCount64() - g_now.leftMs, front, old)) {
    case SearchAnswer::Cover: ShowCover(true); break;
    case SearchAnswer::Uncover: ShowCover(false); break;
    case SearchAnswer::Flip: return Flip(*app, apps, w);
    case SearchAnswer::End: return EndSearchFlip();
    }
    SetTimer(g_cover->Hwnd(), kLookTimer, kLookMs, nullptr);
}

bool CoverMessage(UINT msg, WPARAM wp, LPARAM lp, LRESULT& result) {
    switch (msg) {
    case kScreenMessage: {
        const std::unique_ptr<Pixels> taken(reinterpret_cast<Pixels*>(lp));
        HideFromPicture(false);
        if (wp != g_generation || taken->Empty()) return true;
        const ui::Monitor& mon = g_now.mon;
        g_cover->Place(g_now.monitor, {0, 0, mon.w, mon.h}, ui::StartScale());
        g_cover->Root().Children().InsertAtTop(ui::Sprite(mon.w, mon.h, mon.scale, [&](ID2D1DeviceContext* dc) {
            ui::Bitmap(dc, *taken, {0, 0, float(taken->w) / mon.scale, float(taken->h) / mon.scale});
        }));
        g_now.picture = true;
        return true;
    }
    case WM_TIMER:
        if (wp != kLookTimer) return false;
        Look(GetForegroundWindow());
        return true;
    case WM_POINTERACTIVATE:   // a tap on it takes the foreground from nobody
        result = PA_NOACTIVATE;
        return true;
    case WM_MOUSEACTIVATE:
        result = MA_NOACTIVATE;
        return true;
    case WM_POINTERDOWN:
        if (!g_now.flipping) EndSearchFlip();
        return true;
    default:
        return false;
    }
}
}   // namespace

D2D1_RECT_F LogoPlace(const ui::Layer& layer, const RECT& search, const ui::Monitor& mon) {
    const D2D1_POINT_2F a = layer.ToDip({search.left, search.top}), b = layer.ToDip({search.right, search.bottom});
    constexpr float half = look::kAppPlate / 2;
    const float x = std::clamp((a.x + b.x) / 2, half, mon.w - half), y = std::clamp((a.y + b.y) / 2, half, mon.h - half);
    return {x - half, y - half, x + half, y + half};
}

void SearchFlipForeground(HWND w) {
    if (!w) return;
    if (IsSearchWindow(w)) {
        if (StartOpen()) return EndSearchFlip();
        if (g_now.search && !g_now.flipping) {   // it has the foreground again. A new picture would show it
            KillTimer(g_cover->Hwnd(), kLookTimer);
            ShowCover(false);
            g_now.leftMs = 0;
            g_now.opening = {};
            return;
        }
        EndSearchFlip();
        if (!g_cover) g_cover = std::make_unique<ui::Layer>(WS_EX_NOACTIVATE, CoverMessage);
        g_now.search = w;
        g_now.openedMs = GetTickCount64();
        g_now.old = WindowsOnScreen();
        g_now.before = WindowInFront();
        g_now.monitor = MonitorFromWindow(w, MONITOR_DEFAULTTONEAREST);
        g_now.mon = ui::MonitorOf(g_now.monitor, ui::StartScale());
        HideFromPicture(true);
        TakeScreen(g_now.mon.px, g_cover->Hwnd(), g_generation);
        return;
    }
    if (!g_now.search || g_now.flipping) return;
    if (!g_now.leftMs) {
        g_now.leftMs = GetTickCount64();
        GetWindowRect(g_now.search, &g_now.at);
    }
    Look(w);
}

void EndSearchFlip() {
    if (!g_now.search) return;
    ++g_generation;
    KillTimer(g_cover->Hwnd(), kLookTimer);
    g_cover->Hide();
    g_cover->Root().Children().RemoveAll();
    g_now = {};
}
