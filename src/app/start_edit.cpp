#include "start_edit.h"
#include <windows.h>
#include <algorithm>
#include <filesystem>
#include <utility>
#include <vector>
#include "files.h"
#include "layout_edit.h"
#include "menu.h"
#include "motion.h"
#include "start.h"
#include "start_view.h"
#include "ui.h"

namespace {
bool g_unreadable = false;   // start.json couldn't be read, or set aside when broken: never saved over

// start.json as the user had it before the first change, kept once. False: it couldn't be, so saving could lose it.
bool KeepBackup() {
    const std::filesystem::path file = LayoutPath();
    std::filesystem::path backup = file;
    backup += L".bak";
    if (CopyFileW(file.c_str(), backup.c_str(), TRUE)) {
        Log("start: start.json kept as start.json.bak");
        return true;
    }
    const DWORD error = GetLastError();
    if (error == ERROR_FILE_EXISTS || error == ERROR_FILE_NOT_FOUND) return true;   // kept before, or nothing to keep
    Log("start: can't copy start.json to start.json.bak (error %lu), so the change isn't saved", error);
    return false;
}
}   // namespace

bool LoadStartLayout() {
    const LoadedLayout l = LoadLayout(LayoutPath());
    Layout() = l.layout;
    g_unreadable = l.unreadable;
    return l.existed && !l.broken;
}

void SaveStartLayout() {
    if (g_unreadable) Log("start: start.json couldn't be read, so the layout isn't saved over it");
    else if (!SaveLayout(LayoutPath(), Layout())) Log("start: can't save start.json");
}

void ChangeLayout(const std::function<void(StartLayout&)>& change) {
    StartLayout next = Layout();
    change(next);
    if (next == Layout()) return;
    Layout() = std::move(next);
    if (g_unreadable || KeepBackup()) SaveStartLayout();
    if (!StartOpen()) return;
    const std::vector<TileView> before = TileViews();
    const float scrolled = ScrollPosition();
    RedrawStart();
    const float now = std::min(ScrollPosition(), ScrollEnd());   // ScrollPosition() doesn't have RedrawStart's scroll yet
    const std::vector<TileView>& tiles = TileViews();
    for (size_t i = 0; i < tiles.size(); ++i) {
        const int was = SameTile(tiles, int(i), before);
        if (was < 0) continue;   // new: it just appears
        // ponytail: a slide still running isn't counted. The menu can't make two changes within its 200 ms; a caller
        // that can has to keep where its tiles are.
        const D2D1_RECT_F &from = before[size_t(was)].rect, &to = tiles[i].rect;
        const float dx = (from.left - scrolled) - (to.left - now), dy = from.top - to.top;
        const auto rest = tiles[i].visual.Offset();   // whole pixels
        if (dx != 0) ui::Animate(tiles[i].visual, L"Offset.X", rest.x + dx, rest.x, 0, motion::kTileSlideMs);
        if (dy != 0) ui::Animate(tiles[i].visual, L"Offset.Y", rest.y + dy, rest.y, 0, motion::kTileSlideMs);
    }
}

void OpenTileMenu(int tile, bool keyboard) {
    const TileView& view = TileViews()[size_t(tile)];
    const TileRef ref = view.ref;
    const Tile& t = Layout().groups[ref.group].tiles[ref.tile];
    const auto size = [&](const wchar_t* name, TileSize s) {
        return MenuItem{name, [ref, s] { ChangeLayout([ref, s](StartLayout& l) { ResizeTile(l, ref, s); }); }, t.size == s};
    };
    std::vector<MenuItem> items{size(L"Small", TileSize::Small), size(L"Medium", TileSize::Medium),
                                size(L"Wide", TileSize::Wide), size(L"Large", TileSize::Large)};
    if (t.app != kDesktopTile)
        items.push_back({L"Always open a new window", [ref, on = !t.newWindow] {
            ChangeLayout([ref, on](StartLayout& l) {
                if (ref.group < l.groups.size() && ref.tile < l.groups[ref.group].tiles.size())
                    l.groups[ref.group].tiles[ref.tile].newWindow = on;
            });
        }, t.newWindow, true});
    items.push_back({L"Unpin from Start", [ref] { ChangeLayout([ref](StartLayout& l) { UnpinTile(l, ref); }); }, false, true});
    const float scrolled = ScrollPosition();
    OpenMenu(StartMonitor(), ui::StartScale(),
             {view.rect.left - scrolled, view.rect.top, view.rect.right - scrolled, view.rect.bottom}, true, std::move(items),
             StartLayer()->Hwnd(), [] { CloseStart(true); }, keyboard);
}
