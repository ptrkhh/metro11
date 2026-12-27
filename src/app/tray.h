#pragma once
#include <windows.h>
#include <shellapi.h>
#include <functional>

// The notification-area icon: a 2x2 tile glyph of our own, drawn at the taskbar's DPI.
class Tray {
public:
    // Again after Explorer restarts. The call it returns does it: it waits on Explorer, and any thread may make it, but before
    // the next Add or Remove. False: the taskbar didn't take the icon.
    std::function<bool()> Add(HWND owner, UINT callbackMessage);
    void SetTip(const wchar_t* tip);
    void Notify(const wchar_t* title, const wchar_t* text);   // a one-off Windows notification
    void Remove();

private:
    NOTIFYICONDATAW Data() const;
    HWND owner_ = nullptr;
    HICON icon_ = nullptr;
    wchar_t tip_[128] = L"metro11";
};
