#pragma once

#include "Texture.h"
#include "utils/Handle.h"
#include <cstdint>
#include <dxgi1_3.h>

namespace glass::material::d3d11 {

class SwapChain {
public:
    HRESULT Initialize(ID3D11Device* device);
    HRESULT Resize(UINT width, UINT height);
    HRESULT Present(float x = 0, float y = 0);
    IDXGISwapChain2* Get() const {
        return m_swap.Get();
    }
    ID3D11RenderTargetView* Target() const {
        return m_target.Get();
    }
    HANDLE ReadyEvent() const {
        return m_ready.Get();
    }
    std::uint64_t Allocations() const {
        return m_allocations;
    }

private:
    ComPtr<ID3D11Device> m_device;
    ComPtr<ID3D11DeviceContext> m_context;
    ComPtr<IDXGISwapChain2> m_swap;
    ComPtr<ID3D11RenderTargetView> m_target;
    Handle m_ready;
    UINT m_capacityWidth = 1, m_capacityHeight = 1;
    UINT m_width = 0, m_height = 0;
    std::uint64_t m_allocations = 0;
};

}
