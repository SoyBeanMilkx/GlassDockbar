// MinGW aliases boolean and BYTE, duplicating an unused WinRT generic specialization.
#define ____FIReference_1_boolean_INTERFACE_DEFINED__
#include "WindowCapture.h"
#include "diag/Span.h"
#include "utils/ComTimeout.h"
#include "utils/Handle.h"
#include <atomic>
#include <bit>
#include <dwmapi.h>
#include <dxgi.h>
#include <roapi.h>
#include <windows.graphics.capture.h>
#include <windows.graphics.capture.interop.h>
#include <winstring.h>

namespace glass::material::capture {
using namespace d3d11;
namespace api = ABI::Windows::Graphics::Capture;
namespace direct = ABI::Windows::Graphics::DirectX::Direct3D11;
using Arrived =
    __FITypedEventHandler_2_Windows__CGraphics__CCapture__CDirect3D11CaptureFramePool_IInspectable;

template <class T> HRESULT Factory(const wchar_t* name, REFIID id, ComPtr<T>& value) {
    HSTRING text = nullptr;
    HRESULT hr = WindowsCreateString(name, static_cast<UINT>(wcslen(name)), &text);
    if (SUCCEEDED(hr)) {
        hr = RoGetActivationFactory(text, id, reinterpret_cast<void**>(value.GetAddressOf()));
    }
    WindowsDeleteString(text);
    return hr;
}

HRESULT Close(IUnknown* object) {
    ComPtr<ABI::Windows::Foundation::IClosable> closable;
    if (!object)
        return S_OK;
    HRESULT result = object->QueryInterface(IID_PPV_ARGS(closable.GetAddressOf()));
    return FAILED(result) ? result : closable->Close();
}

struct AccessOperation : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE put_Completed(IUnknown* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Completed(IUnknown** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetResults(int* value) = 0;
};
struct Access : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE RequestAccessAsync(int kind, AccessOperation** value) = 0;
};
struct AsyncInfo : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_Id(UINT* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Status(int* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_ErrorCode(HRESULT* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE Cancel() = 0;
    virtual HRESULT STDMETHODCALLTYPE Close() = 0;
};
struct DxgiAccess : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetInterface(REFIID id, void** value) = 0;
};

struct SessionTiming : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_MinUpdateInterval(ABI::Windows::Foundation::TimeSpan* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_MinUpdateInterval(ABI::Windows::Foundation::TimeSpan value) = 0;
};

HRESULT MatchDisplayRate(api::IGraphicsCaptureSession* session) {
    constexpr IID timingId = {0x67c0ea62, 0x1f85, 0x5061, {0x92, 0x5a, 0x23, 0x9b, 0xe0, 0xac, 0x09, 0xcb}};
    ComPtr<SessionTiming> timing;
    HRESULT hr = session->QueryInterface(timingId, reinterpret_cast<void**>(timing.GetAddressOf()));
    if (hr == E_NOINTERFACE)
        return S_OK;
    return FAILED(hr) ? hr : timing->put_MinUpdateInterval({0});
}

class FrameSignal final : public Arrived {
public:
    explicit FrameSignal(HANDLE event) {
        HANDLE duplicate = nullptr;
        if (DuplicateHandle(GetCurrentProcess(), event, GetCurrentProcess(), &duplicate, EVENT_MODIFY_STATE,
                            FALSE, 0)) {
            m_event.Reset(duplicate);
        }
    }
    bool Valid() const {
        return static_cast<bool>(m_event);
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** value) override {
        if (!value) {
            return E_POINTER;
        }
        *value = nullptr;
        if (id != IID_IUnknown && id != IID_IAgileObject && id != __uuidof(Arrived)) {
            return E_NOINTERFACE;
        }
        *value = static_cast<Arrived*>(this);
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override {
        return ++m_refs;
    }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG count = --m_refs;
        if (!count) {
            delete this;
        }
        return count;
    }
    HRESULT STDMETHODCALLTYPE Invoke(api::IDirect3D11CaptureFramePool*, IInspectable*) override {
        SetEvent(m_event.Get());
        return S_OK;
    }

private:
    std::atomic<ULONG> m_refs{1};
    Handle m_event;
};
} // namespace glass::material::capture

namespace glass::material::win32 {
using namespace d3d11;
using namespace capture;

HRESULT RequestBorderlessCapture(HANDLE stop) {
    constexpr IID accessId = {0x743ed370, 0x06ec, 0x5040, {0xa5, 0x8a, 0x90, 0x1f, 0x0f, 0x75, 0x70, 0x95}};
    constexpr IID infoId = {0x00000036, 0, 0, {0xc0, 0, 0, 0, 0, 0, 0, 0x46}};
    ComPtr<Access> access;
    HRESULT hr = Factory(L"Windows.Graphics.Capture.GraphicsCaptureAccess", accessId, access);
    ComPtr<AccessOperation> operation;
    if (SUCCEEDED(hr)) {
        hr = access->RequestAccessAsync(0, operation.GetAddressOf());
    }
    ComPtr<AsyncInfo> info;
    if (SUCCEEDED(hr)) {
        hr = operation->QueryInterface(infoId, reinterpret_cast<void**>(info.GetAddressOf()));
    }
    int status = 0;
    ULONGLONG deadline = GetTickCount64() + 30000;
    while (SUCCEEDED(hr)) {
        hr = info->get_Status(&status);
        if (FAILED(hr) || status != 0) {
            break;
        }
        if (WaitForSingleObject(stop, 20) == WAIT_OBJECT_0 || GetTickCount64() >= deadline) {
            info->Cancel();
            hr = HRESULT_FROM_WIN32(ERROR_CANCELLED);
            break;
        }
    }
    int result = -1;
    if (SUCCEEDED(hr)) {
        hr = operation->GetResults(&result);
        if (SUCCEEDED(hr) && result != 4) {
            hr = E_ACCESSDENIED;
        }
    }
    if (info) {
        info->Close();
    }
    return hr;
}

struct WindowCapture::State {
    HWND window = nullptr;
    DWORD process = 0;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<direct::IDirect3DDevice> wrapped;
    ComPtr<api::IGraphicsCaptureItem> item;
    ComPtr<api::IDirect3D11CaptureFramePool> pool;
    ComPtr<api::IGraphicsCaptureSession> session;
    ComPtr<api::IDirect3D11CaptureFrame> frame;
    ComPtr<ID3D11Texture2D> texture;
    ABI::Windows::Graphics::SizeInt32 size{};
    EventRegistrationToken token{};
    bool subscribed = false;
    RECT copied{};
    RECT sourceBounds{};
    Texture crop;

    ~State() {
        ComTimeout timeout(2000);
        if (FAILED(timeout.Status()))
            Log(L"Cannot enable capture cleanup cancellation", timeout.Status());
        if (subscribed) {
            pool->remove_FrameArrived(token);
        }
        texture.Reset();
        Close(frame.Get());
        frame.Reset();
        if (context)
            context->Flush();
        {
            diag::Span close("capture", "session.close", process);
            close.End(Close(session.Get()));
            session.Reset();
        }
        {
            diag::Span close("capture", "pool.close", process);
            close.End(Close(pool.Get()));
            pool.Reset();
        }
        item.Reset();
        wrapped.Reset();
    }
};

WindowCapture::WindowCapture() = default;
WindowCapture::~WindowCapture() = default;

HRESULT WindowCapture::Start(ID3D11Device* device, HWND window, HANDLE changed, bool matchDisplayRate) {
    m_state.reset();
    auto next = std::make_unique<State>();
    next->window = window;
    GetWindowThreadProcessId(window, &next->process);
    next->device = device;
    device->GetImmediateContext(next->context.GetAddressOf());
    ComPtr<IDXGIDevice> dxgi;
    HRESULT hr = device->QueryInterface(IID_PPV_ARGS(dxgi.GetAddressOf()));
    using Wrap = HRESULT(WINAPI*)(IDXGIDevice*, IInspectable**);
    auto wrap = std::bit_cast<Wrap>(
        GetProcAddress(GetModuleHandleW(L"d3d11.dll"), "CreateDirect3D11DeviceFromDXGIDevice"));
    if (!wrap) {
        return E_NOTIMPL;
    }
    ComPtr<IInspectable> wrapped;
    if (SUCCEEDED(hr)) {
        hr = wrap(dxgi.Get(), wrapped.GetAddressOf());
    }
    if (SUCCEEDED(hr)) {
        hr = wrapped.As(&next->wrapped);
    }
    ComPtr<IGraphicsCaptureItemInterop> factory;
    if (SUCCEEDED(hr)) {
        hr = Factory(L"Windows.Graphics.Capture.GraphicsCaptureItem", __uuidof(IGraphicsCaptureItemInterop),
                     factory);
    }
    if (SUCCEEDED(hr)) {
        hr = factory->CreateForWindow(window, __uuidof(api::IGraphicsCaptureItem),
                                      reinterpret_cast<void**>(next->item.GetAddressOf()));
    }
    if (SUCCEEDED(hr)) {
        hr = next->item->get_Size(&next->size);
    }
    ComPtr<api::IDirect3D11CaptureFramePoolStatics2> pools;
    if (SUCCEEDED(hr)) {
        hr = Factory(L"Windows.Graphics.Capture.Direct3D11CaptureFramePool",
                     __uuidof(api::IDirect3D11CaptureFramePoolStatics2), pools);
    }
    constexpr auto format = static_cast<ABI::Windows::Graphics::DirectX::DirectXPixelFormat>(87);
    if (SUCCEEDED(hr)) {
        hr = pools->CreateFreeThreaded(next->wrapped.Get(), format, 2, next->size, next->pool.GetAddressOf());
    }
    if (SUCCEEDED(hr)) {
        hr = next->pool->CreateCaptureSession(next->item.Get(), next->session.GetAddressOf());
    }
    ComPtr<api::IGraphicsCaptureSession2> cursor;
    ComPtr<api::IGraphicsCaptureSession3> border;
    if (SUCCEEDED(hr)) {
        hr = next->session.As(&cursor);
    }
    if (SUCCEEDED(hr)) {
        hr = cursor->put_IsCursorCaptureEnabled(FALSE);
    }
    if (SUCCEEDED(hr)) {
        hr = next->session.As(&border);
    }
    if (SUCCEEDED(hr)) {
        hr = border->put_IsBorderRequired(FALSE);
    }
    if (SUCCEEDED(hr) && matchDisplayRate)
        hr = MatchDisplayRate(next->session.Get());
    ComPtr<FrameSignal> handler;
    handler.Attach(new FrameSignal(changed));
    if (SUCCEEDED(hr) && !handler->Valid()) {
        hr = E_OUTOFMEMORY;
    }
    if (SUCCEEDED(hr)) {
        hr = next->pool->add_FrameArrived(handler.Get(), &next->token);
        next->subscribed = SUCCEEDED(hr);
    }
    if (SUCCEEDED(hr)) {
        hr = next->session->StartCapture();
    }
    if (SUCCEEDED(hr)) {
        m_state = std::move(next);
    }
    return hr;
}

HRESULT WindowCapture::Update(const RECT& region, bool& changed) {
    changed = false;
    if (!m_state) {
        return E_UNEXPECTED;
    }
    auto& s = *m_state;
    DWORD process = 0;
    GetWindowThreadProcessId(s.window, &process);
    if (process != s.process || !IsWindowVisible(s.window) || IsIconic(s.window)) {
        return HRESULT_FROM_WIN32(ERROR_INVALID_WINDOW_HANDLE);
    }
    ComPtr<api::IDirect3D11CaptureFrame> frame;
    HRESULT hr = S_OK;
    for (unsigned i = 0; i < 2; ++i) {
        ComPtr<api::IDirect3D11CaptureFrame> next;
        hr = s.pool->TryGetNextFrame(next.GetAddressOf());
        if (FAILED(hr))
            return hr;
        if (!next)
            break;
        Close(frame.Get());
        frame = std::move(next);
    }
    if (frame) {
        Close(s.frame.Get());
        s.frame = frame;
        s.texture.Reset();
        ComPtr<direct::IDirect3DSurface> surface;
        hr = frame->get_Surface(surface.GetAddressOf());
        constexpr IID dxgiId = {0xa9b3d012, 0x3df2, 0x4ee3, {0xb8, 0xd1, 0x86, 0x95, 0xf4, 0x57, 0xd3, 0xc1}};
        ComPtr<DxgiAccess> access;
        if (SUCCEEDED(hr)) {
            hr = surface->QueryInterface(dxgiId, reinterpret_cast<void**>(access.GetAddressOf()));
        }
        if (SUCCEEDED(hr)) {
            hr = access->GetInterface(IID_PPV_ARGS(s.texture.GetAddressOf()));
        }
        ABI::Windows::Graphics::SizeInt32 size{};
        if (SUCCEEDED(hr)) {
            hr = frame->get_ContentSize(&size);
        }
        if (SUCCEEDED(hr) && (size.Width != s.size.Width || size.Height != s.size.Height)) {
            s.texture.Reset();
            Close(s.frame.Get());
            s.frame.Reset();
            s.size = size;
            hr = s.pool->Recreate(s.wrapped.Get(),
                                  static_cast<ABI::Windows::Graphics::DirectX::DirectXPixelFormat>(87), 2,
                                  size);
            return FAILED(hr) ? hr : S_FALSE;
        }
        if (FAILED(hr)) {
            return hr;
        }
    }
    if (!s.texture) {
        return S_FALSE;
    }
    RECT bounds{};
    hr = DwmGetWindowAttribute(s.window, DWMWA_EXTENDED_FRAME_BOUNDS, &bounds, sizeof(bounds));
    if (FAILED(hr) && !GetWindowRect(s.window, &bounds)) {
        return HRESULT_FROM_WIN32(GetLastError());
    }
    if (bounds.right - bounds.left != s.size.Width || bounds.bottom - bounds.top != s.size.Height) {
        return S_FALSE;
    }
    RECT clip{};
    if (!IntersectRect(&clip, &bounds, &region)) {
        return S_FALSE;
    }
    if (frame || !EqualRect(&clip, &s.copied) || !EqualRect(&bounds, &s.sourceBounds)) {
        hr = s.crop.Reserve(s.device.Get(), clip.right - clip.left, clip.bottom - clip.top);
        if (FAILED(hr)) {
            return hr;
        }
        D3D11_BOX box{
            static_cast<UINT>(clip.left - bounds.left),  static_cast<UINT>(clip.top - bounds.top),    0,
            static_cast<UINT>(clip.right - bounds.left), static_cast<UINT>(clip.bottom - bounds.top), 1};
        s.context->CopySubresourceRegion(s.crop.Resource(), 0, 0, 0, 0, s.texture.Get(), 0, &box);
        s.copied = clip;
        s.sourceBounds = bounds;
        changed = true;
    }
    return S_OK;
}

ID3D11ShaderResourceView* WindowCapture::View() const {
    return m_state ? m_state->crop.View() : nullptr;
}

bool WindowCapture::Current() const {
    if (!m_state || !m_state->crop.View())
        return false;
    auto& s = *m_state;
    DWORD process = 0, cloaked = 0;
    GetWindowThreadProcessId(s.window, &process);
    if (process != s.process || !IsWindowVisible(s.window) || IsIconic(s.window))
        return false;
    DwmGetWindowAttribute(s.window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked));
    RECT bounds{};
    if (cloaked ||
        (FAILED(DwmGetWindowAttribute(s.window, DWMWA_EXTENDED_FRAME_BOUNDS, &bounds, sizeof(bounds))) &&
         !GetWindowRect(s.window, &bounds)))
        return false;
    return EqualRect(&bounds, &s.sourceBounds);
}

RECT WindowCapture::Bounds() const {
    return m_state ? m_state->copied : RECT{};
}

SIZE WindowCapture::TextureSize() const {
    return m_state ? SIZE{static_cast<LONG>(m_state->crop.Width()), static_cast<LONG>(m_state->crop.Height())}
                   : SIZE{};
}

} // namespace glass::material::win32
