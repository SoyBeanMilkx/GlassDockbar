#include "SwapChain.h"
#include <cmath>

namespace glass::material::d3d11 {
namespace {
UINT Capacity(UINT required, UINT current) {
    UINT step = required <= 128 ? 64 : 256;
    return required > current || required * 2 < current ? (required + step - 1) / step * step : current;
}
}

HRESULT SwapChain::Initialize(ID3D11Device* device) {
    if (!device || m_swap)
        return E_INVALIDARG;
    m_device = device;
    device->GetImmediateContext(m_context.GetAddressOf());
    ComPtr<IDXGIDevice> dxgi;
    ComPtr<IDXGIAdapter> adapter;
    ComPtr<IDXGIFactory2> factory;
    HRESULT hr = device->QueryInterface(IID_PPV_ARGS(dxgi.GetAddressOf()));
    if (SUCCEEDED(hr))
        hr = dxgi->GetAdapter(adapter.GetAddressOf());
    if (SUCCEEDED(hr))
        hr = adapter->GetParent(IID_PPV_ARGS(factory.GetAddressOf()));
    DXGI_SWAP_CHAIN_DESC1 desc{};
    desc.Width = desc.Height = 1;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = 2;
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
    desc.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
    desc.Flags = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;
    ComPtr<IDXGISwapChain1> swap;
    if (SUCCEEDED(hr))
        hr = factory->CreateSwapChainForComposition(device, &desc, nullptr, swap.GetAddressOf());
    if (SUCCEEDED(hr))
        hr = swap.As(&m_swap);
    if (SUCCEEDED(hr))
        hr = m_swap->SetMaximumFrameLatency(1);
    if (SUCCEEDED(hr)) {
        m_ready.Reset(m_swap->GetFrameLatencyWaitableObject());
        if (!m_ready)
            hr = E_FAIL;
    }
    return hr;
}

HRESULT SwapChain::Resize(UINT width, UINT height) {
    if (!m_swap || !width || !height || width > 16384 || height > 16384)
        return E_INVALIDARG;
    UINT capacityWidth = Capacity(width, m_capacityWidth);
    UINT capacityHeight = Capacity(height, m_capacityHeight);
    HRESULT hr = S_OK;
    if (capacityWidth != m_capacityWidth || capacityHeight != m_capacityHeight) {
        m_context->OMSetRenderTargets(0, nullptr, nullptr);
        m_target.Reset();
        hr = m_swap->ResizeBuffers(2, capacityWidth, capacityHeight, DXGI_FORMAT_B8G8R8A8_UNORM,
                                   DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT);
        if (FAILED(hr))
            return hr;
        m_capacityWidth = capacityWidth;
        m_capacityHeight = capacityHeight;
        m_width = m_height = 0;
        ++m_allocations;
    }
    if (!m_target) {
        ComPtr<ID3D11Texture2D> buffer;
        hr = m_swap->GetBuffer(0, IID_PPV_ARGS(buffer.GetAddressOf()));
        if (SUCCEEDED(hr))
            hr = m_device->CreateRenderTargetView(buffer.Get(), nullptr, m_target.GetAddressOf());
    }
    if (SUCCEEDED(hr) && (width != m_width || height != m_height)) {
        hr = m_swap->SetSourceSize(width, height);
        // SourceSize stretches to buffer capacity; cancel that scaling in the same present.
        DXGI_MATRIX_3X2_F transform{static_cast<float>(width) / m_capacityWidth,   0, 0,
                                    static_cast<float>(height) / m_capacityHeight, 0, 0};
        if (SUCCEEDED(hr))
            hr = m_swap->SetMatrixTransform(&transform);
        if (SUCCEEDED(hr)) {
            m_width = width;
            m_height = height;
        }
    }
    return hr;
}

HRESULT SwapChain::Present(float x, float y) {
    if (!m_swap || !m_width || !m_height)
        return E_UNEXPECTED;
    if (!std::isfinite(x) || !std::isfinite(y))
        return E_INVALIDARG;
    DXGI_MATRIX_3X2_F transform{static_cast<float>(m_width) / m_capacityWidth,   0, 0,
                                static_cast<float>(m_height) / m_capacityHeight, x, y};
    HRESULT hr = m_swap->SetMatrixTransform(&transform);
    return FAILED(hr) ? hr : m_swap->Present(0, 0);
}

}
