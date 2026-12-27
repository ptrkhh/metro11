#include "tray.h"
#include <algorithm>
#include <cwchar>
#include <vector>
#include "files.h"

namespace {
// Four squares in a 2x2 grid, in Windows blue, which shows on light and dark taskbars alike.
HICON DrawTileIcon(int size) {
    BITMAPV5HEADER h{};
    h.bV5Size = sizeof h;
    h.bV5Width = size;
    h.bV5Height = -size;   // top-down
    h.bV5Planes = 1;
    h.bV5BitCount = 32;
    h.bV5Compression = BI_BITFIELDS;
    h.bV5RedMask = 0x00FF0000;
    h.bV5GreenMask = 0x0000FF00;
    h.bV5BlueMask = 0x000000FF;
    h.bV5AlphaMask = 0xFF000000;
    void* bits = nullptr;
    const HDC screen = GetDC(nullptr);
    const HBITMAP color = CreateDIBSection(screen, reinterpret_cast<BITMAPINFO*>(&h), DIB_RGB_COLORS, &bits, nullptr, 0);
    ReleaseDC(nullptr, screen);
    if (!color) return nullptr;
    auto* pixels = static_cast<DWORD*>(bits);
    const int gap = std::max(1, size / 8), tile = (size - gap) / 2;
    const auto inTile = [&](int v) { return v < tile || (v >= tile + gap && v < 2 * tile + gap); };
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x) pixels[y * size + x] = inTile(x) && inTile(y) ? 0xFF0078D7 : 0;
    std::vector<BYTE> maskBits(size_t((size + 15) / 16) * 2 * size, 0);   // rows are WORD-aligned
    const HBITMAP mask = CreateBitmap(size, size, 1, 1, maskBits.data());
    ICONINFO info{TRUE, 0, 0, mask, color};
    const HICON icon = CreateIconIndirect(&info);
    DeleteObject(mask);
    DeleteObject(color);
    return icon;
}
}   // namespace

NOTIFYICONDATAW Tray::Data() const {
    NOTIFYICONDATAW nid{sizeof nid};
    nid.hWnd = owner_;
    nid.uID = 1;
    return nid;
}

std::function<bool()> Tray::Add(HWND owner, UINT callbackMessage) {
    owner_ = owner;
    if (icon_) DestroyIcon(icon_);
    icon_ = DrawTileIcon(GetSystemMetricsForDpi(SM_CXSMICON, GetDpiForWindow(owner)));
    NOTIFYICONDATAW nid = Data();
    nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP;
    nid.uCallbackMessage = callbackMessage;
    nid.hIcon = icon_;
    wcsncpy_s(nid.szTip, tip_, _TRUNCATE);
    return [nid]() mutable {
        const bool added = Shell_NotifyIconW(NIM_ADD, &nid) != FALSE;
        nid.uVersion = NOTIFYICON_VERSION_4;
        Shell_NotifyIconW(NIM_SETVERSION, &nid);
        return added;
    };
}

void Tray::SetTip(const wchar_t* tip) {
    wcsncpy_s(tip_, tip, _TRUNCATE);
    NOTIFYICONDATAW nid = Data();
    nid.uFlags = NIF_TIP | NIF_SHOWTIP;
    wcsncpy_s(nid.szTip, tip_, _TRUNCATE);
    Shell_NotifyIconW(NIM_MODIFY, &nid);
}

void Tray::Notify(const wchar_t* title, const wchar_t* text) {
    NOTIFYICONDATAW nid = Data();
    nid.uFlags = NIF_INFO;
    wcsncpy_s(nid.szInfoTitle, title, _TRUNCATE);
    wcsncpy_s(nid.szInfo, text, _TRUNCATE);
    nid.dwInfoFlags = NIIF_WARNING;
    if (!Shell_NotifyIconW(NIM_MODIFY, &nid)) Log("tray: Windows didn't take a notification");
}

void Tray::Remove() {
    NOTIFYICONDATAW nid = Data();
    Shell_NotifyIconW(NIM_DELETE, &nid);
    if (icon_) DestroyIcon(icon_);
    icon_ = nullptr;
}
