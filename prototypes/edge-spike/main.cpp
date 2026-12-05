// edge-spike: throwaway prototype for plan 1 (docs/superpowers/plans/2026-12-05-plan-1-edge-prototype.md).
// Thin topmost strips on the primary monitor's left, right and top edges catch touch swipes;
// mouse, touchpad and pen pass through. Everything is logged for the device session.
#include <windows.h>
#include <DispatcherQueue.h>
#include <shellscalingapi.h>
#include "overlay.h"
#include <winternl.h>   // NTSTATUS, needed by hidpi.h
#include <hidusage.h>
#include <hidpi.h>
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <string>
#include <vector>
#include "edgy.h"
#include "strip_geometry.h"
#include "swipe.h"

namespace {

struct Strip {
    Edge edge;
    HWND hwnd = nullptr;
    RECT rect{};
    bool passthrough = false;
};
Strip g_strips[] = {{Edge::Left}, {Edge::Right}, {Edge::Top}};
RECT g_monitor{};
UINT g_dpi = 96;
float g_widthDip = 4.0f;

struct Gesture {   // the one touch gesture in progress; strip == nullptr when there is none
    Strip* strip = nullptr;
    UINT32 id = 0;
    EdgeSwipe swipe;
    float downDip = 0, lastDip = 0;
    float fingerXDip = 0, fingerYDip = 0;   // monitor-relative, for the overlay
    uint64_t downMs = 0, lastMs = 0;
    double latencySumMs = 0;
    int latencyCount = 0;
    bool overlayShown = false;
} g_gesture;
Overlay* g_overlay = nullptr;

constexpr UINT_PTR kReturnTimer = 1, kQuitTimer = 2;
std::filesystem::path g_backup;
std::ofstream g_logFile;
std::mutex g_logMutex, g_restoreMutex;
ULONGLONG g_startMs = 0;
LARGE_INTEGER g_qpcFrequency{};

const char* EdgeName(Edge e) { return e == Edge::Left ? "left" : e == Edge::Right ? "right" : "top"; }

const char* ResultName(SwipeResult r) {
    switch (r) {
    case SwipeResult::Tap: return "tap";
    case SwipeResult::Commit: return "commit";
    case SwipeResult::Back: return "back";
    default: return "cancel";
    }
}

void Log(const char* format, ...) {
    char text[512], line[600];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof text, format, args);
    va_end(args);
    std::lock_guard lock(g_logMutex);
    snprintf(line, sizeof line, "%llu,%s\n", GetTickCount64() - g_startMs, text);
    fputs(line, stdout);
    fflush(stdout);
    g_logFile << line << std::flush;
}

// Safe from any thread, any number of times: only the first call finds the backup.
void RestoreOnce() {
    std::lock_guard lock(g_restoreMutex);
    try {
        if (RestoreWindowsSwipes(kWispTouchKey, g_backup)) Log("edgy,restored");
    } catch (const std::exception& e) {
        Log("edgy,restore-failed,%s", e.what());
    }
}

void PlaceStrips() {
    const HMONITOR monitor = MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{sizeof mi};
    GetMonitorInfoW(monitor, &mi);
    UINT dpiX = 96, dpiY = 96;
    GetDpiForMonitor(monitor, MDT_EFFECTIVE_DPI, &dpiX, &dpiY);
    g_monitor = mi.rcMonitor;
    g_dpi = dpiX;
    for (Strip& s : g_strips) {
        s.rect = StripRect(s.edge, g_monitor, g_dpi, g_widthDip);
        SetWindowPos(s.hwnd, HWND_TOPMOST, s.rect.left, s.rect.top, s.rect.right - s.rect.left,
                     s.rect.bottom - s.rect.top, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    }
    Log("strips,3,%g,%u,%ld,%ld,%ld,%ld", g_widthDip, g_dpi, g_monitor.left, g_monitor.top, g_monitor.right,
        g_monitor.bottom);
}

void SetPassthrough(Strip& s, bool on) {
    if (s.passthrough == on) return;
    s.passthrough = on;
    const LONG_PTR ex = GetWindowLongPtrW(s.hwnd, GWL_EXSTYLE);
    SetWindowLongPtrW(s.hwnd, GWL_EXSTYLE, on ? ex | WS_EX_TRANSPARENT : ex & ~LONG_PTR(WS_EX_TRANSPARENT));
    Log("passthrough,%s,%s", EdgeName(s.edge), on ? "on" : "off");
}

void RaiseStrips() {
    for (Strip& s : g_strips) SetWindowPos(s.hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

bool CursorSuppressed() {   // Windows hides the cursor while touch or pen is in use
    CURSORINFO ci{sizeof ci};
    return GetCursorInfo(&ci) && (ci.flags & CURSOR_SUPPRESSED);
}

void OnPointer(Strip& s, UINT msg, WPARAM wp) {
    Gesture& g = g_gesture;
    const UINT32 id = GET_POINTERID_WPARAM(wp);
    POINTER_INFO pi{};
    const bool haveInfo = GetPointerInfo(id, &pi);
    const bool active = g.strip && g.id == id;
    if (active && haveInfo) {
        g.lastDip = InwardDip(g.strip->edge, g_monitor, g_dpi, pi.ptPixelLocation);
        g.lastMs = pi.dwTime;
        g.fingerXDip = float(pi.ptPixelLocation.x - g_monitor.left) * 96.0f / float(g_dpi);
        g.fingerYDip = float(pi.ptPixelLocation.y - g_monitor.top) * 96.0f / float(g_dpi);
    }
    switch (msg) {
    case WM_POINTERDOWN:
        if (!haveInfo) return;
        if (pi.pointerType == PT_TOUCH && !g.strip) {
            g.strip = &s;
            g.id = id;
            g.downDip = g.lastDip = InwardDip(s.edge, g_monitor, g_dpi, pi.ptPixelLocation);
            g.downMs = g.lastMs = pi.dwTime;
            g.latencySumMs = 0;
            g.latencyCount = 0;
            g.swipe.Down(g.downDip, g.downMs);
        } else if (pi.pointerType == PT_PEN || pi.pointerType == PT_MOUSE) {
            Log("click-on-strip,%s,%s", EdgeName(s.edge), pi.pointerType == PT_PEN ? "pen" : "mouse");
        }
        return;
    case WM_POINTERUPDATE:
        if (active && haveInfo) {
            g.swipe.Move(g.lastDip, g.lastMs);
            if (g.swipe.Engaged()) {
                if (!g.overlayShown) {
                    g_overlay->Begin(g.strip->edge, g_monitor, g_dpi);
                    RaiseStrips();   // keep the strips above the overlay for the next swipe
                    g.overlayShown = true;
                }
                g_overlay->Track(g.fingerXDip, g.fingerYDip);
            }
            if (pi.PerformanceCount) {
                LARGE_INTEGER now;
                QueryPerformanceCounter(&now);
                g.latencySumMs +=
                    double(now.QuadPart - LONGLONG(pi.PerformanceCount)) * 1000.0 / double(g_qpcFrequency.QuadPart);
                ++g.latencyCount;
            }
        } else if (!IS_POINTER_INCONTACT_WPARAM(wp)) {
            SetPassthrough(s, true);   // a hovering pen
        }
        return;
    default:   // WM_POINTERUP, WM_POINTERCAPTURECHANGED
        if (!active) return;
        const SwipeResult r = g.swipe.Up(g.lastDip, g.lastMs);
        Log("gesture,%s,%.1f,%.1f,%.1f,%llu,%s,%.2f", EdgeName(g.strip->edge), g.downDip, g.swipe.MaxInward(),
            g.lastDip, g.lastMs - g.downMs, ResultName(r), g.latencyCount ? g.latencySumMs / g.latencyCount : 0.0);
        if (g.overlayShown) g_overlay->End(r == SwipeResult::Commit);
        g.overlayShown = false;
        g.strip = nullptr;
    }
}

// Raw Input probe: does the digitizer still report the touches Windows swallows at the top edge?
// Logs each contact's start and end, normalized 0-1 in the digitizer's own axes.
struct RawContact {
    float x0, y0, x, y;
    ULONGLONG startMs;
};
std::map<ULONG, RawContact> g_rawContacts;
std::map<HANDLE, std::vector<BYTE>> g_preparsed;

void OnRawInput(HRAWINPUT input) {
    UINT size = 0;
    GetRawInputData(input, RID_INPUT, nullptr, &size, sizeof(RAWINPUTHEADER));
    std::vector<BYTE> buffer(size);
    if (GetRawInputData(input, RID_INPUT, buffer.data(), &size, sizeof(RAWINPUTHEADER)) != size) return;
    const auto* ri = reinterpret_cast<const RAWINPUT*>(buffer.data());
    if (ri->header.dwType != RIM_TYPEHID) return;

    std::vector<BYTE>& pp = g_preparsed[ri->header.hDevice];
    if (pp.empty()) {
        UINT n = 0;
        GetRawInputDeviceInfoW(ri->header.hDevice, RIDI_PREPARSEDDATA, nullptr, &n);
        pp.resize(n);
        if (GetRawInputDeviceInfoW(ri->header.hDevice, RIDI_PREPARSEDDATA, pp.data(), &n) != n) return pp.clear();
    }
    const auto ppd = reinterpret_cast<PHIDP_PREPARSED_DATA>(pp.data());
    HIDP_CAPS caps;
    if (HidP_GetCaps(ppd, &caps) != HIDP_STATUS_SUCCESS) return;
    std::vector<HIDP_VALUE_CAPS> values(caps.NumberInputValueCaps);
    USHORT valueCount = caps.NumberInputValueCaps;
    HidP_GetValueCaps(HidP_Input, values.data(), &valueCount, ppd);
    auto capsFor = [&](USAGE usage, USHORT link) -> const HIDP_VALUE_CAPS* {
        for (const auto& v : values)
            if (v.UsagePage == HID_USAGE_PAGE_GENERIC && !v.IsRange && v.NotRange.Usage == usage && v.LinkCollection == link)
                return &v;
        return nullptr;
    };
    auto normalized = [](ULONG v, const HIDP_VALUE_CAPS* c) {
        return float(LONG(v) - c->LogicalMin) / float(c->LogicalMax - c->LogicalMin);
    };

    const ULONG reportSize = ri->data.hid.dwSizeHid;
    for (DWORD r = 0; r < ri->data.hid.dwCount; ++r) {
        auto report = reinterpret_cast<PCHAR>(const_cast<BYTE*>(ri->data.hid.bRawData) + r * reportSize);
        for (const auto& v : values) {   // one X per contact slot (link collection)
            if (v.UsagePage != HID_USAGE_PAGE_GENERIC || v.IsRange || v.NotRange.Usage != HID_USAGE_GENERIC_X) continue;
            const USHORT link = v.LinkCollection;
            const HIDP_VALUE_CAPS* yCaps = capsFor(HID_USAGE_GENERIC_Y, link);
            ULONG x = 0, y = 0, id = 0;
            if (!yCaps || HidP_GetUsageValue(HidP_Input, HID_USAGE_PAGE_GENERIC, link, HID_USAGE_GENERIC_X, &x, ppd,
                                             report, reportSize) != HIDP_STATUS_SUCCESS)
                continue;
            HidP_GetUsageValue(HidP_Input, HID_USAGE_PAGE_GENERIC, link, HID_USAGE_GENERIC_Y, &y, ppd, report, reportSize);
            HidP_GetUsageValue(HidP_Input, HID_USAGE_PAGE_DIGITIZER, link, HID_USAGE_DIGITIZER_CONTACT_IDENTIFIER, &id, ppd,
                               report, reportSize);
            USAGE usages[16];
            ULONG usageCount = 16;
            HidP_GetUsages(HidP_Input, HID_USAGE_PAGE_DIGITIZER, link, usages, &usageCount, ppd, report, reportSize);
            const bool tip = std::find(usages, usages + usageCount, HID_USAGE_DIGITIZER_TIP_SWITCH) != usages + usageCount;
            const float xn = normalized(x, &v), yn = normalized(y, yCaps);
            const auto it = g_rawContacts.find(id);
            if (tip && it == g_rawContacts.end()) {
                g_rawContacts[id] = {xn, yn, xn, yn, GetTickCount64()};
                // Touch is in use: bring click-through strips back, even with the pointer parked on
                // them [Review Focus 3]. This touch already has its target; the next one is ours.
                for (Strip& s : g_strips)
                    if (s.passthrough) SetPassthrough(s, false);
            } else if (tip) {
                it->second.x = xn;
                it->second.y = yn;
            } else if (it != g_rawContacts.end()) {
                const RawContact& c = it->second;
                Log("rawcontact,%lu,%.3f,%.3f,%.3f,%.3f,%llu", id, c.x0, c.y0, xn, yn, GetTickCount64() - c.startMs);
                g_rawContacts.erase(it);
            }
        }
    }
}

LRESULT CALLBACK StripProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    Strip* s = nullptr;
    for (Strip& t : g_strips)
        if (t.hwnd == hwnd) s = &t;
    if (!s) return DefWindowProcW(hwnd, msg, wp, lp);   // messages during CreateWindowEx

    switch (msg) {
    case WM_POINTERDOWN:
    case WM_POINTERUPDATE:
    case WM_POINTERUP:
    case WM_POINTERCAPTURECHANGED:
        OnPointer(*s, msg, wp);
        return 0;   // handled, so Windows doesn't turn it into mouse input
    case WM_POINTERACTIVATE: return PA_NOACTIVATE;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_MOUSEMOVE:
        // Windows also sends moves when windows change under a cursor hidden by touch; skip those.
        if (!CursorSuppressed()) SetPassthrough(*s, true);
        return 0;
    case WM_LBUTTONDOWN:
    case WM_RBUTTONDOWN:
        Log("click-on-strip,%s,mouse", EdgeName(s->edge));
        return 0;
    case WM_TIMER:
        if (wp == kQuitTimer) {
            PostQuitMessage(0);
        } else if (wp == kReturnTimer) {
            POINT cursor;
            GetCursorPos(&cursor);
            for (Strip& t : g_strips)
                if (t.passthrough && StripShouldReturn(t.rect, g_dpi, 16.0f, cursor)) SetPassthrough(t, false);
        }
        return 0;
    case WM_DISPLAYCHANGE:
    case WM_DPICHANGED:
        PlaceStrips();
        return 0;
    case WM_INPUT:
        OnRawInput(reinterpret_cast<HRAWINPUT>(lp));
        return DefWindowProcW(hwnd, msg, wp, lp);   // lets the system free the input
    case WM_ENDSESSION:
        if (wp) RestoreOnce();
        return 0;
    case WM_CLOSE:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void CALLBACK OnForeground(HWINEVENTHOOK, DWORD, HWND, LONG, LONG, DWORD, DWORD) { RaiseStrips(); }

BOOL WINAPI OnConsoleEvent(DWORD) {   // all events: Ctrl+C, Ctrl+Break, close, logoff, shutdown
    RestoreOnce();
    PostMessageW(g_strips[0].hwnd, WM_CLOSE, 0, 0);
    return TRUE;
}

}   // namespace

int wmain(int argc, wchar_t** argv) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    g_startMs = GetTickCount64();
    QueryPerformanceFrequency(&g_qpcFrequency);

    unsigned seconds = 1800;
    bool showStrips = false, keepWindowsSwipes = false, restore = false;
    for (int i = 1; i < argc; ++i) {
        const std::wstring a = argv[i];
        if (a == L"--width" && i + 1 < argc) g_widthDip = float(_wtof(argv[++i]));
        else if (a == L"--seconds" && i + 1 < argc) seconds = unsigned(_wtoi(argv[++i]));
        else if (a == L"--show-strips") showStrips = true;
        else if (a == L"--keep-windows-swipes") keepWindowsSwipes = true;
        else if (a == L"--restore") restore = true;
        else {
            fwprintf(stderr, L"unknown option: %s\n", argv[i]);
            return 2;
        }
    }

    wchar_t localAppData[MAX_PATH];
    if (!GetEnvironmentVariableW(L"LOCALAPPDATA", localAppData, MAX_PATH)) return 1;
    const auto dir = std::filesystem::path(localAppData) / L"metro11";
    std::filesystem::create_directories(dir);
    g_backup = dir / L"edge-spike-backup.txt";
    g_logFile.open(dir / L"edge-spike.log", std::ios::app | std::ios::binary);

    if (restore) {   // before the single-instance check, so it works while a killed copy left swipes off
        try {
            const bool restored = RestoreWindowsSwipes(kWispTouchKey, g_backup);
            Log("edgy,%s", restored ? "restored" : "no-backup");
            return restored ? 0 : 1;
        } catch (const std::exception& e) {
            Log("edgy,restore-failed,%s", e.what());
            return 1;
        }
    }

    CreateMutexW(nullptr, FALSE, L"Local\\metro11-edge-spike");   // held until the process ends
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        puts("already running");
        return 1;
    }

    winrt::init_apartment(winrt::apartment_type::single_threaded);
    const DispatcherQueueOptions queueOptions{sizeof queueOptions, DQTYPE_THREAD_CURRENT, DQTAT_COM_STA};
    winrt::Windows::System::DispatcherQueueController queue{nullptr};
    winrt::check_hresult(CreateDispatcherQueueController(
        queueOptions, reinterpret_cast<ABI::Windows::System::IDispatcherQueueController**>(winrt::put_abi(queue))));
    Overlay overlay;
    g_overlay = &overlay;

    WNDCLASSW wc{};
    wc.lpfnWndProc = StripProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = CreateSolidBrush(RGB(255, 0, 0));
    wc.lpszClassName = L"metro11-edge-strip";
    RegisterClassW(&wc);
    for (Strip& s : g_strips) {
        s.hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED,
                                 wc.lpszClassName, L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, wc.hInstance, nullptr);
        // Alpha 0 would let touch through as well.
        SetLayeredWindowAttributes(s.hwnd, 0, BYTE(showStrips ? 96 : 1), LWA_ALPHA);
    }
    PlaceStrips();
    SetConsoleCtrlHandler(OnConsoleEvent, TRUE);
    const RAWINPUTDEVICE digitizer{HID_USAGE_PAGE_DIGITIZER, HID_USAGE_DIGITIZER_TOUCH_SCREEN, RIDEV_INPUTSINK,
                                   g_strips[0].hwnd};
    if (!RegisterRawInputDevices(&digitizer, 1, sizeof digitizer)) Log("raw,register-failed,%lu", GetLastError());

    if (keepWindowsSwipes) {
        Log("edgy,kept");
    } else {
        try {
            TurnOffWindowsSwipes(kWispTouchKey, g_backup);
            Log("edgy,off");
        } catch (const std::exception& e) {
            Log("edgy,off-failed,%s", e.what());
            RestoreOnce();   // one value may already be 0
            return 1;
        }
    }

    SetTimer(g_strips[0].hwnd, kReturnTimer, 50, nullptr);
    SetTimer(g_strips[0].hwnd, kQuitTimer, seconds * 1000, nullptr);
    SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr, OnForeground, 0, 0,
                    WINEVENT_OUTOFCONTEXT);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    RestoreOnce();
    Log("exit");
    return 0;
}
