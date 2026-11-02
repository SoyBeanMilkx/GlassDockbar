#include "Texture.h"
#include <utility>

namespace glass::material::d3d11 {

HRESULT Texture::Reserve(ID3D11Device* device, UINT width, UINT height) {
    if (!width || !height || width > 16384 || height > 16384) {
        return E_INVALIDARG;
    }
    auto capacity = [](UINT required, UINT current) {
        return required > current || required * 2 < current ? (required + 127) / 128 * 128 : current;
    };
    return Resize(device, capacity(width, m_width), capacity(height, m_height));
}

HRESULT Texture::Resize(ID3D11Device* device, UINT width, UINT height) {
    if (!device || !width || !height || width > 16384 || height > 16384) {
        return E_INVALIDARG;
    }
    ComPtr<ID3D11Device> owner;
    if (m_texture) {
        m_texture->GetDevice(owner.GetAddressOf());
    }
    if (owner.Get() == device && m_width == width && m_height == height) {
        return S_OK;
    }
    Texture next;
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = width;
    desc.Height = height;
    desc.MipLevels = desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
    HRESULT hr = device->CreateTexture2D(&desc, nullptr, next.m_texture.GetAddressOf());
    if (SUCCEEDED(hr)) {
        hr = device->CreateShaderResourceView(next.m_texture.Get(), nullptr, next.m_view.GetAddressOf());
    }
    if (SUCCEEDED(hr)) {
        hr = device->CreateRenderTargetView(next.m_texture.Get(), nullptr, next.m_target.GetAddressOf());
    }
    if (SUCCEEDED(hr)) {
        next.m_width = width;
        next.m_height = height;
        *this = std::move(next);
    }
    return hr;
}

}
