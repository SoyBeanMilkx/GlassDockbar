#include "DrawingSurface.h"

namespace glass::winui {
namespace interop {
constexpr IID CompositorInteropId{
    0xfab19398, 0x6d19, 0x4d8a, {0xb7, 0x52, 0x8f, 0x09, 0x6c, 0x39, 0x60, 0x69}};
constexpr IID DrawingInteropId{0x2d6355c2, 0xad57, 0x4eae, {0x92, 0xe4, 0x4c, 0x3e, 0xff, 0x65, 0xd5, 0x78}};
constexpr IID SurfaceId{0x9ec612c3, 0xa5d2, 0x4f97, {0x9d, 0xf3, 0x6b, 0x49, 0xce, 0x73, 0x62, 0x15}};
struct GraphicsDevice : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE CreateDrawingSurface(abi::Size, INT32, INT32, IInspectable**) = 0;
};
struct CompositorInterop : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE CreateGraphicsDevice(IUnknown*, GraphicsDevice**) = 0;
};
struct DrawingInterop : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE BeginDraw(const RECT*, REFIID, void**, POINT*) = 0;
    virtual HRESULT STDMETHODCALLTYPE EndDraw() = 0;
    virtual HRESULT STDMETHODCALLTYPE Resize(SIZE) = 0;
};
}
using namespace interop;
struct DrawingSurface::State {
    ComPtr<abi::ICompositor> compositor;
    ComPtr<GraphicsDevice> graphics;
    ComPtr<IInspectable> surface;
    ComPtr<DrawingInterop> drawing;
    ComPtr<ID3D11DeviceContext> context;
    UINT width = 0, height = 0;
};

DrawingSurface::DrawingSurface(abi::ICompositor* compositor) : m_state(std::make_unique<State>()) {
    m_state->compositor = compositor;
}
DrawingSurface::~DrawingSurface() = default;

HRESULT DrawingSurface::Initialize(ID3D11Device* device) {
    ComPtr<CompositorInterop> interop;
    HRESULT hr = Query(m_state->compositor.Get(), CompositorInteropId, interop);
    if (SUCCEEDED(hr))
        hr = interop->CreateGraphicsDevice(device, m_state->graphics.GetAddressOf());
    ComPtr<IInspectable> drawing;
    if (SUCCEEDED(hr))
        hr = m_state->graphics->CreateDrawingSurface({1, 1}, DXGI_FORMAT_B8G8R8A8_UNORM, 1,
                                                     drawing.GetAddressOf());
    if (SUCCEEDED(hr))
        hr = Query(drawing.Get(), DrawingInteropId, m_state->drawing);
    if (SUCCEEDED(hr))
        hr = Query(drawing.Get(), SurfaceId, m_state->surface);
    if (SUCCEEDED(hr))
        device->GetImmediateContext(m_state->context.GetAddressOf());
    return hr;
}

HRESULT DrawingSurface::Submit(ID3D11Texture2D* texture, UINT width, UINT height) {
    auto& state = *m_state;
    HRESULT hr = S_OK;
    if (width != state.width || height != state.height) {
        hr = state.drawing->Resize({static_cast<LONG>(width), static_cast<LONG>(height)});
        if (FAILED(hr))
            return hr;
        state.width = width;
        state.height = height;
    }
    ComPtr<ID3D11Texture2D> target;
    POINT offset{};
    hr = state.drawing->BeginDraw(nullptr, IID_PPV_ARGS(target.GetAddressOf()), &offset);
    if (FAILED(hr))
        return hr;
    D3D11_BOX region{0, 0, 0, width, height, 1};
    state.context->OMSetRenderTargets(0, nullptr, nullptr);
    state.context->CopySubresourceRegion(target.Get(), 0, offset.x, offset.y, 0, texture, 0, &region);
    state.context->Flush();
    return state.drawing->EndDraw();
}

IInspectable* DrawingSurface::Surface() const {
    return m_state->surface.Get();
}
}
