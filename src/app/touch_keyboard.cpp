#include "touch_keyboard.h"
#include <windows.h>
#include <unknwn.h>
#include <winrt/Windows.System.h>
#include <thread>
#include "app.h"
#include "files.h"

namespace {
// Not in the SDK: how the taskbar's button asks the touch keyboard's program (TabTip.exe).
struct __declspec(uuid("37c994e7-432b-4834-a2f7-dce1f13b834b")) ITipInvocation : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE Toggle(HWND window) = 0;
};
constexpr CLSID kTip{0x4ce576fa, 0x83dc, 0x4f88, {0x95, 0x1c, 0x9d, 0x07, 0x82, 0xb4, 0xe3, 0x76}};
}   // namespace

void ToggleTouchKeyboard() {
    std::thread([ui = winrt::Windows::System::DispatcherQueue::GetForCurrentThread()] {   // Windows may have to start that program
        Sleep(250);
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        winrt::com_ptr<ITipInvocation> tip;
        HRESULT hr = CoCreateInstance(kTip, nullptr, CLSCTX_INPROC_HANDLER | CLSCTX_LOCAL_SERVER, IID_PPV_ARGS(tip.put()));
        if (SUCCEEDED(hr)) hr = tip->Toggle(GetDesktopWindow());
        tip = nullptr;
        CoUninitialize();
        Log("touch keyboard: asked (0x%08lx)", static_cast<unsigned long>(hr));
        if (FAILED(hr)) ui.TryEnqueue([] { NotifyStart(L"Windows couldn't show or hide its touch keyboard.", L"Touch keyboard"); });
    }).detach();
}
