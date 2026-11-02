#pragma once

#include <d3d11.h>
#include <wrl/client.h>

namespace glass::material::d3d11 {

template <class T> using ComPtr = Microsoft::WRL::ComPtr<T>;

class Texture {
public:
    HRESULT Resize(ID3D11Device* device, UINT width, UINT height);
    HRESULT Reserve(ID3D11Device* device, UINT width, UINT height);
    ID3D11Texture2D* Resource() const {
        return m_texture.Get();
    }
    ID3D11ShaderResourceView* View() const {
        return m_view.Get();
    }
    ID3D11RenderTargetView* Target() const {
        return m_target.Get();
    }
    UINT Width() const {
        return m_width;
    }
    UINT Height() const {
        return m_height;
    }

private:
    ComPtr<ID3D11Texture2D> m_texture;
    ComPtr<ID3D11ShaderResourceView> m_view;
    ComPtr<ID3D11RenderTargetView> m_target;
    UINT m_width = 0;
    UINT m_height = 0;
};

}
