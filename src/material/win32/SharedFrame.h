#pragma once
#include "material/d3d11/BackdropFrame.h"
#include <dxgi1_2.h>

namespace glass::material::win32 {

class SharedFrame {
public:
    SharedFrame() = default;
    SharedFrame(const SharedFrame&) = delete;
    SharedFrame& operator=(const SharedFrame&) = delete;
    ~SharedFrame();
    void Reset();
    bool Ready() const {
        return m_remote != nullptr;
    }
    HRESULT Copy(HANDLE process, ID3D11Device* device, ID3D11DeviceContext* context,
                 const d3d11::BackdropFrame& frame, std::uint64_t& handle);

private:
    HRESULT Allocate(HANDLE process, ID3D11Device* device, D3D11_TEXTURE2D_DESC desc);
    HANDLE m_process = nullptr, m_remote = nullptr;
    d3d11::ComPtr<ID3D11Texture2D> m_texture;
    d3d11::ComPtr<IDXGIKeyedMutex> m_mutex;
};
}
