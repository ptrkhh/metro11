#pragma once
#include <windows.h>
#include <shellapi.h>

// The notification-area icon: a 2x2 tile glyph of our own, drawn at the taskbar's DPI.
class Tray {
public:
    bool Add(HWND owner, UINT callbackMessage);   // again after Explorer restarts. False: the taskbar didn't take it
    void SetTip(const wchar_t* tip);
    void Notify(const wchar_t* title, const wchar_t* text);   // a one-off Windows notification
    void Remove();

private:
    NOTIFYICONDATAW Data() const;
    HWND owner_ = nullptr;
    HICON icon_ = nullptr;
    wchar_t tip_[128] = L"metro11";
};
