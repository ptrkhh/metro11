#include "start_background.h"
#include <atomic>
#include <memory>
#include <mutex>
#include <thread>
#include "app.h"
#include "files.h"
#include "images.h"
#include "look.h"
#include "start.h"
#include "start_view.h"

namespace {
namespace wuc = winrt::Windows::UI::Composition;

std::mutex g_wallpaperLock;
const auto g_noWallpaper = std::make_shared<const Pixels>();
std::shared_ptr<const Pixels> g_wallpaper = g_noWallpaper;   // decoded at a monitor's pixel size
std::atomic<unsigned> g_wallpaperLoad{0};   // the newest load: an older one that finishes later is dropped
int g_wallpaperW = 0, g_wallpaperH = 0;     // the size the newest load was asked for (UI thread)
std::shared_ptr<const Pixels> g_shown;       // the wallpaper g_background shows; null: the plain colour
wuc::SpriteVisual g_background{nullptr};
HWND g_app = nullptr;

std::shared_ptr<const Pixels> Wallpaper() {
    const std::lock_guard lock(g_wallpaperLock);
    return g_wallpaper;
}

void LoadWallpaper(int w, int h) {   // on a worker thread; posts kStartImagesMessage
    g_wallpaperW = w, g_wallpaperH = h;
    std::thread([w, h, load = ++g_wallpaperLoad, notify = g_app] {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);   // WIC
        auto loaded = g_noWallpaper;
        try {
            wchar_t path[MAX_PATH] = L"";
            Pixels p;
            if (SystemParametersInfoW(SPI_GETDESKWALLPAPER, MAX_PATH, path, 0) && path[0]) p = LoadImageFile(path, w, h);
            if (p.Empty()) Log("start: no wallpaper to show (%ls)", path);
            loaded = std::make_shared<const Pixels>(std::move(p));
        } catch (...) {   // out of memory, say (std::bad_alloc): the plain colour
            Log("start: can't load the wallpaper");
        }
        {
            const std::lock_guard lock(g_wallpaperLock);
            if (load == g_wallpaperLoad) g_wallpaper = std::move(loaded);
        }
        PostMessageW(notify, kStartImagesMessage, 0, 0);
        CoUninitialize();
    }).detach();
}

// The wallpaper, if it is wanted and has arrived at this monitor's size.
std::shared_ptr<const Pixels> WallpaperToShow() {
    const auto wallpaper = Wallpaper();
    const RECT& px = StartMon().px;
    const bool fits = wallpaper->w == px.right - px.left && wallpaper->h == px.bottom - px.top;
    return CurrentSettings().startWallpaper && fits ? wallpaper : nullptr;
}

// What lies under everything else: g_shown under a wash of the background colour, or the colour alone.
wuc::SpriteVisual Background() {
    const uint32_t color = CurrentSettings().startBackground;
    const ui::Monitor& mon = StartMon();
    if (!g_shown) return ui::Fill(mon.w, mon.h, color);
    const uint32_t wash = look::kWallpaperWash << 24 | (color & 0xFFFFFF);
    return ui::Sprite(mon.w, mon.h, mon.scale, [wallpaper = g_shown, wash, w = mon.w, h = mon.h](ID2D1DeviceContext* dc) {
        ui::Bitmap(dc, *wallpaper, {0, 0, w, h});
        ui::FillRect(dc, {0, 0, w, h}, wash);
    });
}
}   // namespace

void WarmStartBackground(HWND app) {
    g_app = app;
    ReloadStartWallpaper();
}

wuc::SpriteVisual BuildBackground() {
    const ui::Monitor& mon = StartMon();
    const int pxW = mon.px.right - mon.px.left, pxH = mon.px.bottom - mon.px.top;
    if (CurrentSettings().startWallpaper && (g_wallpaperW != pxW || g_wallpaperH != pxH)) LoadWallpaper(pxW, pxH);   // shown when it arrives
    g_shown = WallpaperToShow();
    g_background = Background();
    return g_background;
}

const wuc::SpriteVisual& StartBackground() { return g_background; }

void ReloadStartWallpaper() {   // at the size of the monitor Start last opened on (the primary before that)
    if (!CurrentSettings().startWallpaper || !g_app) return;
    const ui::Monitor m = ui::MonitorOf(StartMonitor() ? StartMonitor() : MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY), 1);
    LoadWallpaper(m.px.right - m.px.left, m.px.bottom - m.px.top);
}

void OnStartImages() {   // only the background: an opening's slide, the keyboard's tile and a press carry on
    if (!StartOpen()) return;
    auto next = WallpaperToShow();
    if (next == g_shown) return;
    g_shown = std::move(next);
    const wuc::SpriteVisual background = Background();
    PageVisual().Children().InsertAtBottom(background);
    PageVisual().Children().Remove(g_background);
    g_background = background;
}
