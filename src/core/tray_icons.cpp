#include "tray_icons.h"
#include <algorithm>
#include <cstring>
#include <iterator>

namespace {
constexpr DWORD kSignature = 0x34753423;
constexpr size_t kMostIcons = 256;

// What comes with dwData 1, the same from 32- and 64-bit programs: the two, then NOTIFYICONDATAW as a 32-bit program has
// it. Older programs send less of it.
struct Head {
    DWORD signature, message;
};
struct Data {
    DWORD size, window, id, flags, callback, icon;
    wchar_t tip[128];
    DWORD state, stateMask;
    wchar_t info[256];
    DWORD version;
    wchar_t title[64];
    DWORD infoFlags;
    GUID guid;
    DWORD balloonIcon;
};
static_assert(sizeof(Data) == 956 && sizeof(Head) + sizeof(Data) == 964);

// With dwData 3.
struct Where {
    DWORD magic, message, size, padding, window, id;
    GUID guid;
};
static_assert(sizeof(Where) == 40);

size_t IndexOf(const std::vector<TrayIcon>& icons, uint32_t window, uint32_t id, const GUID& guid) {
    const auto it = std::find_if(icons.begin(), icons.end(), [&](const TrayIcon& i) {
        return guid != GUID{} ? i.guid == guid : i.window == window && i.id == id;
    });
    return static_cast<size_t>(it - icons.begin());
}
}

bool TrayIcon::Shown() const {
    GUID own = guid;
    own.Data1 = 0x7820ae73;
    const bool explorers = guid.Data1 - 0x7820ae73 <= 2 &&
                           own == GUID{0x7820ae73, 0x23e3, 0x4229, {0x82, 0xc1, 0xe4, 0x1c, 0xb6, 0x7d, 0x5b, 0x9c}};
    return !hidden && callback && !explorers;
}

bool TrayIcons::OnData(const void* data, size_t size, std::optional<bool> explorer, const Draw& draw) {
    const bool yes = explorer.value_or(false);
    if (!data || size < sizeof(Head) + offsetof(Data, tip)) return yes;
    const auto* const bytes = static_cast<const uint8_t*>(data);
    Head head;
    std::memcpy(&head, bytes, sizeof head);
    if (head.signature != kSignature) return yes;
    Data d{};   // what wasn't sent stays zero
    std::memcpy(&d, bytes + sizeof head, std::min(size - sizeof head, sizeof d));

    const GUID guid = d.flags & NIF_GUID ? d.guid : GUID{};
    const size_t at = IndexOf(icons_, d.window, d.id, guid);
    const bool known = at < icons_.size();
    switch (head.message) {
    case NIM_ADD:
        break;
    case NIM_MODIFY:
        if (!known && !yes) return false;   // the program must add it
        break;
    case NIM_SETVERSION:
        if (known && icons_[at].version != d.version) {
            icons_[at].version = d.version;
            ++changes_;
        }
        return yes;
    case NIM_DELETE:
        if (known) {
            icons_.erase(icons_.begin() + at);
            ++changes_;
        }
        return yes;
    default:
        return yes;
    }
    if (!known && icons_.size() >= kMostIcons) return yes;

    if (!known) icons_.emplace_back();
    TrayIcon& icon = icons_[at];
    const TrayIcon before = icon;
    icon.window = d.window;   // found by GUID, the program may have started anew
    icon.id = d.id;
    if (guid != GUID{}) icon.guid = guid;
    if (d.flags & NIF_MESSAGE) icon.callback = d.callback;
    if (d.flags & NIF_ICON) icon.picture = draw(d.icon);
    if (d.flags & NIF_TIP) icon.tip.assign(d.tip, wcsnlen(d.tip, std::size(d.tip)));
    if (d.flags & NIF_STATE && d.stateMask & NIS_HIDDEN) icon.hidden = d.state & NIS_HIDDEN;
    if (!(d.flags & NIF_INFO) && (d.version == 3 || d.version == NOTIFYICON_VERSION_4)) icon.version = d.version;   // else a balloon's time
    if (!known || icon != before) ++changes_;
    return head.message == NIM_ADD ? explorer.has_value() : yes;   // added: it may have it already, and then says no
}

bool TrayIcons::Drop(const std::function<bool(uint32_t window)>& alive) {
    if (!std::erase_if(icons_, [&](const TrayIcon& i) { return !alive(i.window); })) return false;
    ++changes_;
    return true;
}

const TrayIcon* FindIcon(const std::vector<TrayIcon>& icons, uint32_t window, uint32_t id, const GUID& guid) {
    const size_t at = IndexOf(icons, window, id, guid);
    return at < icons.size() ? &icons[at] : nullptr;
}

std::optional<WhereQuestion> ParseWhere(const void* data, size_t size) {
    Where w;
    if (!data || size < sizeof w) return std::nullopt;
    std::memcpy(&w, data, sizeof w);
    if (w.message != 1 && w.message != 2) return std::nullopt;
    return WhereQuestion{w.message == 2, w.window, w.id, w.guid};
}

std::vector<std::pair<WPARAM, LPARAM>> ClickMessages(const TrayIcon& icon, IconClick click, POINT at) {
    const bool menu = click == IconClick::Menu;
    std::vector<UINT> messages = {UINT(menu ? WM_RBUTTONDOWN : click == IconClick::Tap ? WM_LBUTTONDOWN : WM_LBUTTONDBLCLK),
                                  UINT(menu ? WM_RBUTTONUP : WM_LBUTTONUP)};
    if (icon.version >= 3) messages.push_back(menu ? WM_CONTEXTMENU : NIN_SELECT);
    std::vector<std::pair<WPARAM, LPARAM>> out;
    for (const UINT m : messages) {
        if (icon.version >= NOTIFYICON_VERSION_4) out.emplace_back(MAKEWPARAM(at.x, at.y), MAKELPARAM(m, icon.id));
        else out.emplace_back(icon.id, m);
    }
    return out;
}
