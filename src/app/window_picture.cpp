#include "window_picture.h"
#include <unknwn.h>   // before C++/WinRT, so it can use classic COM interfaces
#include <d3d11.h>
#include <dwmapi.h>
#include <dxgi.h>
#include <windows.graphics.capture.interop.h>
#include <windows.graphics.directx.direct3d11.interop.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.Capture.h>
#include <winrt/Windows.Graphics.DirectX.Direct3D11.h>
#include <winrt/Windows.Graphics.DirectX.h>
#include <algorithm>
#include <chrono>
#include <mutex>
#include <thread>
#include <utility>
#include "files.h"

namespace {
namespace wgc = winrt::Windows::Graphics::Capture;
namespace dx = winrt::Windows::Graphics::DirectX;
using Clock = std::chrono::steady_clock;
using std::chrono::milliseconds;

constexpr milliseconds kLimit{400};     // from the tap: later than that, the flip is nearly over
constexpr milliseconds kNotBlank{60};   // a restored or maximized window's first frame can be blank; this much later it isn't
constexpr DWORD kPollMs = 5;

std::mutex g_lock;
WPARAM g_newest = 0;       // the last one asked for: an older one that finishes later is dropped
WindowPicture g_picture;   // that one, until it is handed over

struct Capture {   // closed however it ends
    wgc::Direct3D11CaptureFramePool pool{nullptr};
    wgc::GraphicsCaptureSession session{nullptr};
    ~Capture() {
        try { if (session) session.Close(); } catch (...) {}   // each on its own: nothing may leave a destructor
        try { if (pool) pool.Close(); } catch (...) {}
    }
};

// Null, or why there is no picture. Throws winrt::hresult_error, or std::bad_alloc.
const char* Take(HWND window, HWND notify, bool minimized, bool maximizing, Clock::time_point until, WindowPicture& picture) {
    DWORD affinity = WDA_NONE;
    if (!GetWindowDisplayAffinity(window, &affinity)) return "Windows doesn't say whether it is protected";
    if (affinity != WDA_NONE) return "it is protected";
    static const bool supported = wgc::GraphicsCaptureSession::IsSupported();   // once: each call leaves a handle open
    if (!supported) return "Windows can't capture windows";
    winrt::com_ptr<ID3D11Device> device;
    winrt::com_ptr<ID3D11DeviceContext> context;
    winrt::check_hresult(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0,
                                           D3D11_SDK_VERSION, device.put(), nullptr, context.put()));
    dx::Direct3D11::IDirect3DDevice wrapped{nullptr};
    winrt::check_hresult(CreateDirect3D11DeviceFromDXGIDevice(device.as<IDXGIDevice>().get(),
                                                              reinterpret_cast<IInspectable**>(winrt::put_abi(wrapped))));

    const auto elsewhere = [&] { return MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST) != MonitorFromWindow(notify, MONITOR_DEFAULTTONEAREST); };
    while (IsIconic(window) || elsewhere() || (maximizing && !IsZoomed(window))) {
        if (Clock::now() >= until) return IsIconic(window) ? "it is still minimized" : elsewhere() ? "it is on another monitor" : "it isn't maximized yet";
        Sleep(kPollMs);
    }

    wgc::GraphicsCaptureItem item{nullptr};
    winrt::check_hresult(winrt::get_activation_factory<wgc::GraphicsCaptureItem, IGraphicsCaptureItemInterop>()->CreateForWindow(
        window, winrt::guid_of<wgc::GraphicsCaptureItem>(), winrt::put_abi(item)));
    const auto size = item.Size();
    Capture capture;
    capture.pool = wgc::Direct3D11CaptureFramePool::CreateFreeThreaded(wrapped, dx::DirectXPixelFormat::B8G8R8A8UIntNormalized, 2, size);
    capture.session = capture.pool.CreateCaptureSession(item);
    capture.session.IsCursorCaptureEnabled(false);
    capture.session.IsBorderRequired(false);
    capture.session.StartCapture();
    wgc::Direct3D11CaptureFrame newest{nullptr};
    Clock::time_point enough = until;
    for (;; Sleep(kPollMs)) {
        while (const auto frame = capture.pool.TryGetNextFrame()) {
            if (!newest) enough = minimized || maximizing ? std::min(until, Clock::now() + kNotBlank) : Clock::now();
            newest = frame;
        }
        if (Clock::now() >= enough) break;
    }
    if (!newest) return "no frame came in time";

    RECT frame{}, monitor{}, seen{};
    winrt::check_hresult(DwmGetWindowAttribute(window, DWMWA_EXTENDED_FRAME_BOUNDS, &frame, sizeof frame));
    GetWindowRect(notify, &monitor);
    if (newest.ContentSize() != size || size.Width != frame.right - frame.left || size.Height != frame.bottom - frame.top)
        return "it doesn't have the size of the window's frame";   // the window is being resized
    if (!IntersectRect(&seen, &frame, &monitor)) return "it is outside the monitor";
    winrt::com_ptr<ID3D11Texture2D> texture, copy;
    winrt::check_hresult(newest.Surface().as<Windows::Graphics::DirectX::Direct3D11::IDirect3DDxgiInterfaceAccess>()->GetInterface(
        IID_PPV_ARGS(texture.put())));
    Pixels& p = picture.pixels;
    p.w = seen.right - seen.left;
    p.h = seen.bottom - seen.top;
    D3D11_TEXTURE2D_DESC desc{};
    texture->GetDesc(&desc);
    desc.Width = UINT(p.w);
    desc.Height = UINT(p.h);
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = desc.MiscFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    winrt::check_hresult(device->CreateTexture2D(&desc, nullptr, copy.put()));
    const D3D11_BOX box{UINT(seen.left - frame.left), UINT(seen.top - frame.top), 0, UINT(seen.right - frame.left),
                        UINT(seen.bottom - frame.top), 1};
    context->CopySubresourceRegion(copy.get(), 0, 0, 0, 0, texture.get(), 0, &box);
    D3D11_MAPPED_SUBRESOURCE map{};
    winrt::check_hresult(context->Map(copy.get(), 0, D3D11_MAP_READ, 0, &map));
    p.bgra.resize(size_t(p.w) * p.h * 4);
    // Opaque, so the card's icon never shows through what the window leaves clear. The cost: a window that isn't maximized
    // has black corners in its picture, where its rounded ones are clear.
    for (int y = 0; y < p.h; ++y) {
        const auto* from = reinterpret_cast<const uint32_t*>(static_cast<const BYTE*>(map.pData) + size_t(y) * map.RowPitch);
        auto* to = reinterpret_cast<uint32_t*>(p.bgra.data()) + size_t(y) * p.w;
        for (int x = 0; x < p.w; ++x) to[x] = from[x] | 0xFF000000;
    }
    context->Unmap(copy.get(), 0);
    picture.at = {seen.left - monitor.left, seen.top - monitor.top};
    return nullptr;
}
}   // namespace

void TakePicture(HWND window, HWND notify, WPARAM id, bool maximizing) {
    {
        const std::lock_guard lock(g_lock);
        g_newest = id;
        g_picture = {};
    }
    std::thread([window, notify, id, maximizing, minimized = IsIconic(window) != FALSE, start = Clock::now()] {
        const auto ms = [&] { return std::chrono::duration<double, std::milli>(Clock::now() - start).count(); };
        try {
            winrt::init_apartment(winrt::apartment_type::multi_threaded);
            WindowPicture picture;
            if (const char* why = Take(window, notify, minimized, maximizing, start + kLimit, picture)) {
                Log("picture: none of the window after %.0f ms: %s", ms(), why);
            } else {
                Log("picture: %dx%d of the window in %.0f ms%s", picture.pixels.w, picture.pixels.h, ms(),
                    maximizing ? ", it was being maximized" : minimized ? ", it was minimized" : "");
                {
                    const std::lock_guard lock(g_lock);
                    if (id == g_newest) g_picture = std::move(picture);
                }
                PostMessageW(notify, kWindowPictureMessage, id, 0);
            }
        } catch (const winrt::hresult_error& e) {
            Log("picture: none of the window after %.0f ms: 0x%08lx", ms(), static_cast<unsigned long>(e.code()));
        } catch (...) {   // out of memory, say (std::bad_alloc)
            Log("picture: none of the window after %.0f ms", ms());
        }
        winrt::uninit_apartment();
    }).detach();
}

WindowPicture TakenPicture(WPARAM id) {
    const std::lock_guard lock(g_lock);
    return id == g_newest ? std::exchange(g_picture, {}) : WindowPicture{};
}
