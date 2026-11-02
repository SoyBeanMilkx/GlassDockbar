#include "material/win32/CaptureService.h"
#include "material/win32/DesktopBackdrop.h"
#include "material/win32/RemoteBackdrop.h"
#include "material/win32/SurfaceVisibility.h"
#include "material/win32/WindowSurface.h"
#include "utils/Handle.h"
#include "utils/MinHook.h"
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <d3d11_4.h>
#include <dwmapi.h>
#include <dxgi1_4.h>
#include <psapi.h>
#include <roapi.h>
#include <stdexcept>
#include <thread>

using namespace glass;
using namespace glass::material::win32;
using material::d3d11::ComPtr;

namespace {

void Check(HRESULT result, const char* message) {
    if (FAILED(result)) {
        std::fprintf(stderr, "%s: 0x%08lx\n", message, static_cast<unsigned long>(result));
        throw std::runtime_error(message);
    }
}

void Require(bool condition, const char* message) {
    if (!condition)
        throw std::runtime_error(message);
}

void Pump(unsigned milliseconds) {
    auto end = GetTickCount64() + milliseconds;
    do {
        MSG message{};
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        MsgWaitForMultipleObjects(0, nullptr, FALSE, 10, QS_ALLINPUT);
    } while (GetTickCount64() < end);
}

template <class Predicate> void Await(Predicate ready, const char* message) {
    auto end = GetTickCount64() + 5000;
    while (!ready()) {
        Require(GetTickCount64() < end, message);
        Pump(10);
    }
}

class Window {
public:
    explicit Window(int width, int height, COLORREF color = RGB(255, 255, 255)) {
        WNDCLASSW type{};
        type.lpfnWndProc = WindowProc;
        type.hInstance = GetModuleHandleW(nullptr);
        type.lpszClassName = L"GlassCaptureChecks";
        type.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
        RegisterClassW(&type);
        m_window = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, type.lpszClassName,
                                   L"Glass capture checks", WS_POPUP, 80, 80, width, height, nullptr, nullptr,
                                   type.hInstance, reinterpret_cast<void*>(static_cast<ULONG_PTR>(color)));
        Require(m_window != nullptr, "Create capture fixture");
        ShowWindow(m_window, SW_SHOWNOACTIVATE);
        UpdateWindow(m_window);
    }
    ~Window() {
        Close();
    }
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;
    void Close() {
        if (m_window)
            DestroyWindow(m_window);
        m_window = nullptr;
    }
    HWND Get() const {
        return m_window;
    }
    RECT Bounds() const {
        RECT bounds{};
        GetWindowRect(m_window, &bounds);
        return bounds;
    }

private:
    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
        if (message == WM_NCCREATE)
            SetWindowLongPtrW(
                window, GWLP_USERDATA,
                reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams));
        if (message == WM_PAINT) {
            PAINTSTRUCT paint{};
            HDC dc = BeginPaint(window, &paint);
            HBRUSH brush = CreateSolidBrush(static_cast<COLORREF>(GetWindowLongPtrW(window, GWLP_USERDATA)));
            FillRect(dc, &paint.rcPaint, brush);
            DeleteObject(brush);
            EndPaint(window, &paint);
            return 0;
        }
        return DefWindowProcW(window, message, wParam, lParam);
    }
    HWND m_window = nullptr;
};

unsigned CenterPixel(ID3D11Device* device, const material::d3d11::BackdropFrame& frame) {
    ComPtr<ID3D11Resource> source;
    ComPtr<ID3D11Texture2D> texture, readback;
    frame.view->GetResource(source.GetAddressOf());
    Check(source.As(&texture), "Resolve background texture");
    D3D11_TEXTURE2D_DESC desc{};
    texture->GetDesc(&desc);
    UINT x = desc.Width / 2, y = desc.Height / 2;
    desc.Width = desc.Height = 1;
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    Check(device->CreateTexture2D(&desc, nullptr, readback.GetAddressOf()), "Create pixel readback");
    ComPtr<ID3D11DeviceContext> context;
    device->GetImmediateContext(context.GetAddressOf());
    D3D11_BOX box{x, y, 0, x + 1, y + 1, 1};
    context->CopySubresourceRegion(readback.Get(), 0, 0, 0, 0, texture.Get(), 0, &box);
    D3D11_MAPPED_SUBRESOURCE mapped{};
    Check(context->Map(readback.Get(), 0, D3D11_MAP_READ, 0, &mapped), "Read background pixel");
    unsigned pixel = *static_cast<unsigned*>(mapped.pData) & 0xffffff;
    context->Unmap(readback.Get(), 0);
    return pixel;
}

HWND closingSource = nullptr, nextSource = nullptr;
using GetAttribute = HRESULT(WINAPI*)(HWND, DWORD, PVOID, DWORD);
GetAttribute originalAttribute = nullptr;
bool closeDuringCapture = false;
HWND slowSource = nullptr;
std::atomic<DWORD> queryDelay{0};

HRESULT WINAPI CaptureAttribute(HWND window, DWORD attribute, PVOID value, DWORD size) {
    if (window == slowSource && attribute == DWMWA_EXTENDED_FRAME_BOUNDS)
        Sleep(queryDelay.load());
    if (closeDuringCapture && window == nextSource && attribute == DWMWA_EXTENDED_FRAME_BOUNDS) {
        closeDuringCapture = false;
        ShowWindow(closingSource, SW_HIDE);
    }
    return originalAttribute(window, attribute, value, size);
}

struct AttributeHook {
    AttributeHook() {
        Require(MH_Initialize() == MH_OK, "Initialize local capture fixture");
        if (MH_CreateHookApi(L"dwmapi.dll", "DwmGetWindowAttribute",
                             reinterpret_cast<void*>(&CaptureAttribute),
                             reinterpret_cast<void**>(&originalAttribute)) != MH_OK ||
            MH_EnableHook(MH_ALL_HOOKS) != MH_OK) {
            MH_Uninitialize();
            throw std::runtime_error("Intercept local capture queries");
        }
    }
    ~AttributeHook() {
        MH_DisableHook(MH_ALL_HOOKS);
        MH_Uninitialize();
    }
};

void CheckSceneCommit(ID3D11Device* device, HANDLE changed) {
    Window application(1280, 800, RGB(0, 0, 255)), popup(900, 600, RGB(255, 0, 0)), host(600, 400);
    SetWindowPos(application.Get(), HWND_TOP, 80, 80, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
    SetWindowPos(popup.Get(), HWND_TOP, 80, 80, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
    SetWindowPos(host.Get(), HWND_TOP, 120, 120, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
    DesktopBackdrop backdrop;
    Check(backdrop.Initialize(device), "Initialize scene commit check");
    RECT area = host.Bounds();
    auto ready = [&] {
        bool fresh = false;
        HRESULT hr = backdrop.Update(host.Get(), area, changed, fresh, false);
        Check(hr, "Update scene commit check");
        return hr == S_OK;
    };
    Await(ready, "Wait for initial background");
    Require(CenterPixel(device, backdrop.Frame()) == 0xff0000,
            "Visible lower popup participates in background");
    AttributeHook hook;
    closingSource = popup.Get();
    nextSource = application.Get();
    closeDuringCapture = true;
    bool fresh = false;
    HRESULT result = backdrop.Update(host.Get(), area, changed, fresh, false);
    Require(!closeDuringCapture && !IsWindowVisible(popup.Get()),
            "Close the popup after its pixels were collected");
    Check(result, "Closing a source is not a material failure");
    if (result == S_FALSE)
        Await(ready, "Resolve scene after source closure");
    unsigned pixel = CenterPixel(device, backdrop.Frame());
    std::printf("SCENE closed-during-capture pixel=%06x expected=0000ff\n", pixel);
    Require(pixel == 0x0000ff, "Do not publish closed popup pixels with the new scene");
    SetWindowLongPtrW(popup.Get(), GWLP_USERDATA, RGB(0, 255, 0));
    ShowWindow(popup.Get(), SW_SHOWNOACTIVATE);
    SetWindowPos(popup.Get(), host.Get(), 80, 80, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
    InvalidateRect(popup.Get(), nullptr, FALSE);
    UpdateWindow(popup.Get());
    Check(backdrop.Update(host.Get(), area, changed, fresh, true), "Refresh reopened source");
    Await(ready, "Acquire reopened source");
    Require(CenterPixel(device, backdrop.Frame()) == 0x00ff00,
            "Reopened popup participates with new pixels instead of its previous capture");
    std::puts("PASS: visible lower windows are captured; closed sources cannot survive scene commit");
}

void CheckRemote(ID3D11Device* device, HANDLE stop, HANDLE changed) {
    Window source(1280, 800, RGB(0, 0, 255)), host(600, 400);
    SetWindowPos(source.Get(), HWND_TOP, 80, 80, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
    SetWindowPos(host.Get(), HWND_TOP, 120, 120, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
    CaptureService service;
    Check(service.Start(GetCurrentProcessId(), {}), "Start capture service fixture");
    RemoteBackdrop panels[2];
    for (auto& panel : panels)
        Check(panel.Initialize(device, stop), "Connect independent panel channel");
    RECT area = host.Bounds();
    auto sample = [&](RemoteBackdrop& panel, unsigned expected) {
        Await(
            [&] {
                bool fresh = false;
                HRESULT hr = panel.Update(host.Get(), area, changed, fresh, true, true);
                Check(hr, "Update shared GPU background");
                return hr == S_OK && CenterPixel(device, panel.Frame()) == expected;
            },
            "Wait for current source pixels across the GPU channel");
    };
    for (auto& panel : panels)
        sample(panel, 0x0000ff);
    for (unsigned cycle = 0; cycle < 10; ++cycle) {
        bool green = cycle % 2 == 0;
        SetWindowLongPtrW(source.Get(), GWLP_USERDATA, green ? RGB(0, 255, 0) : RGB(0, 0, 255));
        InvalidateRect(source.Get(), nullptr, FALSE);
        UpdateWindow(source.Get());
        area.right = area.left + (green ? 360 : 420);
        for (auto& panel : panels) {
            panel.Suspend();
            Require(!panel.Frame().view && !panel.CaptureCount(),
                    "Suspend releases remote captures and textures");
            sample(panel, green ? 0x00ff00 : 0x0000ff);
            auto frame = panel.Frame();
            Require(frame.originX == area.left && frame.originY == area.top,
                    "Shared frame retains screen origin");
        }
    }
    bool updated = false;
    Require(panels[0].Update(nullptr, area, changed, updated, true, true) == E_INVALIDARG,
            "Service rejects a host outside the authenticated client");
    sample(panels[0], 0x0000ff);
    auto begin = GetTickCount64();
    service.Stop();
    Require(GetTickCount64() - begin < 2000, "Service shutdown cancels idle channel waits");
    Require(FAILED(panels[0].Update(host.Get(), area, changed, updated, true, true)),
            "Disconnected service reports failure instead of stale output");
    std::puts(
        "PASS: two GPU channels, pixel changes, resizing, suspend/resume, host validation and shutdown");
}

struct Memory {
    SIZE_T privateBytes = 0;
    UINT64 gpuBytes = 0;
    DWORD handles = 0;
};

Memory Sample(IDXGIAdapter3* adapter, const char* stage, unsigned cycle = 0) {
    PROCESS_MEMORY_COUNTERS_EX counters{};
    Require(GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters),
                                 sizeof(counters)),
            "Read process memory");
    DXGI_QUERY_VIDEO_MEMORY_INFO video{};
    Check(adapter->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &video), "Read GPU usage");
    Memory result{counters.PrivateUsage, video.CurrentUsage, 0};
    Require(GetProcessHandleCount(GetCurrentProcess(), &result.handles), "Read process handles");
    std::printf("MEM %s %u private=%.2f MiB gpu=%.2f MiB handles=%lu\n", stage, cycle,
                result.privateBytes / 1048576.0, result.gpuBytes / 1048576.0,
                static_cast<unsigned long>(result.handles));
    std::fflush(stdout);
    return result;
}

void CheckCapture(ID3D11Device* device, IDXGIAdapter3* adapter, HANDLE changed, unsigned cycles) {
    Window source(1280, 800);
    RECT area{80, 80, 336, 208};
    for (unsigned cycle = 0; cycle < cycles; ++cycle) {
        {
            WindowCapture capture;
            Check(capture.Start(device, source.Get(), changed), "Start window capture");
            Await(
                [&] {
                    bool fresh = false;
                    HRESULT hr = capture.Update(area, fresh);
                    Check(hr, "Read window capture");
                    return hr == S_OK && fresh;
                },
                "Wait for captured frame");
            if (!cycle)
                Sample(adapter, "capture-active");
        }
        Pump(100);
        Sample(adapter, "capture-stopped", cycle + 1);
    }
}

void CheckSources(ID3D11Device* device, IDXGIAdapter3* adapter, HANDLE changed, bool probe) {
    Window source(1280, 800), host(600, 400);
    SetWindowPos(host.Get(), HWND_TOP, 120, 120, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
    RECT area = host.Bounds();
    DesktopBackdrop backdrop;
    Check(backdrop.Initialize(device), "Initialize background compositor");
    auto ready = [&] {
        bool fresh = false;
        HRESULT hr = backdrop.Update(host.Get(), area, changed, fresh, false);
        Check(hr, "Update background compositor");
        return hr == S_OK;
    };
    Await(ready, "Wait for background compositor");
    auto count = backdrop.CaptureCount();
    Sample(adapter, "backdrop-active");
    ShowWindow(source.Get(), SW_HIDE);
    bool fresh = false;
    HRESULT hr = backdrop.Update(host.Get(), area, changed, fresh, false);
    std::printf("SOURCE hidden result=0x%08lx captures=%u->%u\n", static_cast<unsigned long>(hr), count,
                backdrop.CaptureCount());
    if (!probe)
        Check(hr, "Hidden source is a scene change, not a material failure");
    Await(ready, "Recover after source disappears");
    ShowWindow(source.Get(), SW_SHOWNOACTIVATE);
    SetWindowPos(source.Get(), host.Get(), 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    Check(backdrop.Update(host.Get(), area, changed, fresh), "Discover restored source");
    Await(ready, "Capture restored source");
    source.Close();
    hr = backdrop.Update(host.Get(), area, changed, fresh, false);
    std::printf("SOURCE destroyed result=0x%08lx\n", static_cast<unsigned long>(hr));
    if (!probe)
        Check(hr, "Destroyed source is a scene change, not a material failure");
    Await(ready, "Recover after source destruction");
    backdrop.Suspend();
    std::printf("SUSPEND captures=%u retainedScene=%d\n", backdrop.CaptureCount(),
                backdrop.Frame().view ? 1 : 0);
    if (!probe)
        Require(!backdrop.CaptureCount() && !backdrop.Frame().view, "Release suspended background");
    Sample(adapter, "backdrop-suspended");
}

void CheckDevices(IDXGIAdapter3* adapter, unsigned cycles) {
    for (unsigned cycle = 0; cycle < cycles; ++cycle) {
        HRESULT result = S_OK;
        std::thread worker([&] {
            ComPtr<ID3D11Device> device;
            ComPtr<ID3D11DeviceContext> context;
            result = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr,
                                       D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION,
                                       device.GetAddressOf(), nullptr, context.GetAddressOf());
            if (context) {
                context->ClearState();
                context->Flush();
            }
        });
        worker.join();
        Check(result, "Create isolated control device");
        Pump(30);
        Sample(adapter, "device-stopped", cycle + 1);
    }
}

void CheckSurfaces(IDXGIAdapter3* adapter, unsigned cycles) {
    Window source(1280, 800), host(600, 400);
    SetWindowPos(host.Get(), HWND_TOPMOST, 120, 120, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
    SurfacePlacement placement{host.Get(), 0, 0, 600, 400, 18, {}, {}};
    Memory warm{}, last{};
    for (unsigned cycle = 0; cycle < cycles; ++cycle) {
        WindowSurface surface;
        Check(surface.Start(placement, {}, [] {}), "Start live surface");
        surface.Show(true);
        Await(
            [&] {
                Check(surface.Status(), "Live surface status");
                return surface.Stats().frames != 0;
            },
            "Wait for live surface frame");
        if (!cycle) {
            Sample(adapter, "surface-active");
            ShowWindow(host.Get(), SW_HIDE);
            Check(surface.Update(placement, {}), "Hide surface");
            Await([&] { return surface.Stats().captures == 0; }, "Suspend capture sessions");
            Pump(150);
            Sample(adapter, "surface-suspended");
            ShowWindow(host.Get(), SW_SHOWNOACTIVATE);
            auto frames = surface.Stats().frames;
            Check(surface.Update(placement, {}), "Resume surface");
            Await([&] { return surface.Stats().frames > frames; }, "Resume rendered output");
        }
        surface.Stop();
        Pump(150);
        last = Sample(adapter, "surface-stopped", cycle + 1);
        if (cycle == 4)
            warm = last;
    }
    std::printf("GROWTH after warmup private=%.2f MiB gpu=%.2f MiB handles=%ld\n",
                (static_cast<double>(last.privateBytes) - warm.privateBytes) / 1048576.0,
                (static_cast<double>(last.gpuBytes) - warm.gpuBytes) / 1048576.0,
                static_cast<long>(last.handles) - warm.handles);
}

void CheckContinuity() {
    Window source(900, 600), host(600, 400);
    SetWindowLongPtrW(host.Get(), GWL_EXSTYLE, GetWindowLongPtrW(host.Get(), GWL_EXSTYLE) | WS_EX_LAYERED);
    Require(SetLayeredWindowAttributes(host.Get(), 0, 1, LWA_ALPHA), "Expose the fixture material to DWM");
    SetWindowPos(host.Get(), HWND_TOPMOST, 120, 120, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
    SurfacePlacement placement{host.Get(), 0, 0, 600, 400, 18, {}, {}};
    std::atomic<bool> started{false};
    std::atomic<unsigned> fallbacks{0}, errors{0};
    WindowSurface surface;
    Check(surface.Start(placement, {},
                        [&] {
                            HRESULT status = surface.Status();
                            if (started) {
                                if (status == S_FALSE)
                                    ++fallbacks;
                                if (FAILED(status)) {
                                    std::printf("CONTINUITY error=0x%08lx\n", static_cast<unsigned long>(status));
                                    ++errors;
                                }
                            }
                        }),
          "Start material continuity check");
    surface.Show(true);
    Await([&] { return surface.Status() == S_OK; }, "Wait for initial glass frame");
    started = true;
    auto frames = surface.Stats().frames;
    auto pending = surface.Stats().pendingUpdates;
    for (unsigned cycle = 0; cycle < 20; ++cycle) {
        SetWindowPos(source.Get(), host.Get(), 80, 80, 900 + cycle % 2 * 80, 600,
                     SWP_NOACTIVATE | SWP_NOOWNERZORDER);
        Pump(70);
        Window popup(200, 100);
        SetWindowPos(popup.Get(), host.Get(), 200, 160, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
        Pump(70);
    }
    std::printf("CONTINUITY final status=0x%08lx updates=%llu frames=%llu pending=%llu\n",
                static_cast<unsigned long>(surface.Status()),
                static_cast<unsigned long long>(surface.Stats().updates),
                static_cast<unsigned long long>(surface.Stats().frames),
                static_cast<unsigned long long>(surface.Stats().pendingUpdates));
    Await([&] { return surface.Status() == S_OK && surface.Stats().frames > frames; },
          "Recover fresh frames after background changes");
    std::printf("CONTINUITY fallbacks=%u errors=%u pending=%llu frames=%llu->%llu\n", fallbacks.load(),
                errors.load(), static_cast<unsigned long long>(surface.Stats().pendingUpdates - pending),
                static_cast<unsigned long long>(frames),
                static_cast<unsigned long long>(surface.Stats().frames));
    Require(fallbacks == 0, "Waiting for a new background frame must not hide presented glass");
    Require(errors == 0, "Background changes must not fail the material");
    Require(surface.Stats().pendingUpdates > pending, "Exercise actual pending background captures");
    started = false;
    ShowWindow(host.Get(), SW_HIDE);
    Check(surface.Update(placement, {}), "Hide continuity fixture");
    Await([&] { return surface.Status() == S_FALSE && surface.Stats().captures == 0; },
          "Hidden host still suspends and releases capture sessions");
    ShowWindow(host.Get(), SW_SHOWNOACTIVATE);
    Check(surface.Update(placement, {}), "Resume continuity fixture");
    Await([&] { return surface.Status() == S_OK; }, "Resume visible glass");
    surface.Stop();
    std::puts("PASS: background changes preserve glass; host hide and resume still work");
}

void CheckReveal() {
    Window source(900, 600, RGB(180, 30, 20)), host(600, 64);
    SetWindowLongPtrW(host.Get(), GWL_EXSTYLE, GetWindowLongPtrW(host.Get(), GWL_EXSTYLE) | WS_EX_LAYERED);
    Require(SetLayeredWindowAttributes(host.Get(), 0, 1, LWA_ALPHA), "Expose reveal fixture to DWM");
    // Keep policy checks outside application bounds so unrelated windows cannot cover the fixture.
    SetWindowPos(source.Get(), HWND_TOPMOST, 40000, 40000, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
    SetWindowPos(host.Get(), source.Get(), 40040, 40080, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
    SurfaceVisibility visibility;
    auto bounds = host.Bounds();
    Require(visibility.Covered(host.Get(), bounds, true), "Opaque source covers the material");
    RECT partial = bounds;
    partial.right += 1000;
    Require(!visibility.Covered(host.Get(), partial, true), "Partial coverage keeps rendering");
    auto style = GetWindowLongPtrW(source.Get(), GWL_EXSTYLE);
    SetWindowLongPtrW(source.Get(), GWL_EXSTYLE, style | WS_EX_LAYERED);
    SetLayeredWindowAttributes(source.Get(), 0, 128, LWA_ALPHA);
    Require(!visibility.Covered(host.Get(), bounds, true), "Translucent sources keep rendering");
    SetWindowLongPtrW(source.Get(), GWL_EXSTYLE, style);
    Require(SetWindowRgn(source.Get(), CreateRectRgn(0, 0, 100, 100), TRUE), "Shape source window");
    Require(!visibility.Covered(host.Get(), bounds, true), "Window region holes do not hide material");
    SetWindowRgn(source.Get(), nullptr, TRUE);
    SetWindowPos(source.Get(), HWND_TOPMOST, 80, 80, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
    SetWindowPos(host.Get(), source.Get(), 120, 160, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
    UpdateWindow(source.Get());
    LiveSurface surface;
    Check(surface.Start({host.Get(), 0, 0, 600, 64, 18}, {}, [](HRESULT) {}), "Start covered surface");
    Pump(300);
    Require(surface.Status() == S_FALSE && !surface.Stats().captures && !surface.Stats().frames,
            "Covered host must not present its lower wallpaper scene");
    for (unsigned cycle = 0; cycle < 5; ++cycle) {
        SetWindowPos(host.Get(), HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        Await([&] { return surface.Status() == S_OK; }, "Revealed surface acquires its new background");
        SetWindowPos(host.Get(), source.Get(), 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        Await([&] { return surface.Status() == S_FALSE && !surface.Stats().captures; },
              "Cover invalidates presentation and releases captures");
        auto frames = surface.Stats().frames;
        Pump(100);
        Require(surface.Stats().frames == frames,
                "Covered surface does not render wallpaper in the background");
    }
    std::puts("PASS: covered start, five reveal/cover cycles and no covered background rendering");
}

void CheckMotion() {
    Window source(900, 600), host(600, 400);
    slowSource = source.Get();
    AttributeHook hook;
    SetWindowPos(host.Get(), HWND_TOPMOST, 120, 120, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
    SurfacePlacement placement{host.Get(), 80, 80, 300, 160, 18};
    WindowSurface surface;
    Check(surface.Start(placement, {}, [] {}), "Start moving surface");
    surface.Show(true);
    Await([&] { return surface.Status() == S_OK; }, "Warm moving surface");
    auto before = surface.Stats();
    queryDelay = 12;
    auto begin = GetTickCount64();
    while (GetTickCount64() - begin < 800) {
        placement.y = 80 + 20 * std::sin((GetTickCount64() - begin) / 100.0);
        Check(surface.Update(placement, {}), "Update animation during capture");
        Pump(1);
    }
    queryDelay = 0;
    auto after = surface.Stats();
    surface.Stop();
    slowSource = nullptr;
    std::printf("MOTION frames=%llu geometry=%llu pending=%llu\n",
                static_cast<unsigned long long>(after.frames - before.frames),
                static_cast<unsigned long long>(after.geometryUpdates - before.geometryUpdates),
                static_cast<unsigned long long>(after.pendingUpdates - before.pendingUpdates));
    Require(after.geometryUpdates - before.geometryUpdates >= 30, "Exercise continuous geometry updates");
    Require(after.frames - before.frames >= 10, "Capture latency must not starve animation rendering");
}

void CheckCadence(ID3D11Device* device, HANDLE changed) {
    Window source(640, 360);
    for (bool match : {false, true}) {
        WindowCapture capture;
        Check(capture.Start(device, source.Get(), changed, match), "Start capture cadence check");
        RECT area = source.Bounds();
        Await(
            [&] {
                bool fresh = false;
                HRESULT hr = capture.Update(area, fresh);
                Check(hr, "Warm capture cadence check");
                return hr == S_OK;
            },
            "Wait for cadence source");
        unsigned paints = 0, frames = 0;
        auto begin = GetTickCount64();
        while (GetTickCount64() - begin < 1000) {
            SetWindowLongPtrW(source.Get(), GWLP_USERDATA, RGB(++paints % 255, 80, 160));
            InvalidateRect(source.Get(), nullptr, FALSE);
            UpdateWindow(source.Get());
            Check(DwmFlush(), "Advance the fixture with desktop composition");
            bool fresh = false;
            Check(capture.Update(area, fresh), "Acquire animated source");
            frames += fresh;
        }
        std::printf("CADENCE display=%d paints=%u frames=%u duration=%llu\n", match, paints, frames,
                    static_cast<unsigned long long>(GetTickCount64() - begin));
        Require(frames > 0, "Animated source must deliver changing content");
    }
}

} // namespace

int main(int argc, char** argv) {
    if (FAILED(RoInitialize(RO_INIT_MULTITHREADED)))
        return 1;
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    int result = 0;
    try {
        const char* mode = argc > 1 ? argv[1] : "--verify";
        Require(!std::strcmp(mode, "--verify") || !std::strcmp(mode, "--probe") ||
                    !std::strcmp(mode, "--devices") || !std::strcmp(mode, "--capture") ||
                    !std::strcmp(mode, "--continuity") || !std::strcmp(mode, "--scene") ||
                    !std::strcmp(mode, "--motion") || !std::strcmp(mode, "--cadence") ||
                    !std::strcmp(mode, "--remote") || !std::strcmp(mode, "--reveal"),
                "Expected --verify, --probe, --devices, --capture, --continuity, --scene, --motion, "
                "--cadence, --remote or --reveal");
        unsigned cycles = argc > 2 ? static_cast<unsigned>(std::strtoul(argv[2], nullptr, 10)) : 20;
        Require(cycles >= 5 && cycles <= 200, "Cycle count must be between 5 and 200");
        Handle stop(CreateEventW(nullptr, TRUE, FALSE, nullptr));
        Handle changed(CreateEventW(nullptr, FALSE, FALSE, nullptr));
        Require(stop && changed, "Create capture events");
        if (std::strcmp(mode, "--devices"))
            Check(RequestBorderlessCapture(stop.Get()), "Existing borderless capture access");
        ComPtr<ID3D11Device> device;
        ComPtr<ID3D11DeviceContext> context;
        Check(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                                nullptr, 0, D3D11_SDK_VERSION, device.GetAddressOf(), nullptr,
                                context.GetAddressOf()),
              "Create GPU device");
        ComPtr<ID3D11Multithread> multithread;
        Check(context.As(&multithread), "Get context protection");
        multithread->SetMultithreadProtected(TRUE);
        ComPtr<IDXGIDevice> dxgi;
        ComPtr<IDXGIAdapter> base;
        ComPtr<IDXGIAdapter3> adapter;
        Check(device.As(&dxgi), "Get DXGI device");
        Check(dxgi->GetAdapter(base.GetAddressOf()), "Get GPU adapter");
        Check(base.As(&adapter), "Get GPU memory counters");
        Sample(adapter.Get(), "device-only");
        if (!std::strcmp(mode, "--reveal")) {
            CheckReveal();
        } else if (!std::strcmp(mode, "--remote")) {
            CheckRemote(device.Get(), stop.Get(), changed.Get());
        } else if (!std::strcmp(mode, "--cadence")) {
            CheckCadence(device.Get(), changed.Get());
        } else if (!std::strcmp(mode, "--motion")) {
            CheckMotion();
        } else if (!std::strcmp(mode, "--scene")) {
            CheckSceneCommit(device.Get(), changed.Get());
        } else if (!std::strcmp(mode, "--continuity")) {
            CheckContinuity();
        } else if (!std::strcmp(mode, "--devices")) {
            CheckDevices(adapter.Get(), cycles);
        } else if (!std::strcmp(mode, "--capture")) {
            CheckCapture(device.Get(), adapter.Get(), changed.Get(), cycles);
        } else {
            CheckCapture(device.Get(), adapter.Get(), changed.Get(), 20);
            CheckSources(device.Get(), adapter.Get(), changed.Get(), !std::strcmp(mode, "--probe"));
            context->ClearState();
            context->Flush();
            if (std::strcmp(mode, "--probe"))
                CheckContinuity();
            CheckSurfaces(adapter.Get(), cycles);
        }
        Sample(adapter.Get(), "finished");
        if (!std::strcmp(mode, "--scene") || !std::strcmp(mode, "--motion") ||
            !std::strcmp(mode, "--cadence") || !std::strcmp(mode, "--reveal"))
            std::printf("PASS: %s\n", mode);
        else
            std::printf("PASS: %s (%u cycles)\n", mode, cycles);
    } catch (const std::exception& error) {
        std::fprintf(stderr, "FAIL: %s\n", error.what());
        result = 1;
    }
    RoUninitialize();
    return result;
}
