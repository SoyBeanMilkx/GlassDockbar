#include "MenuBrush.h"
#include <cstring>

namespace glass::menu {
MenuBrush::MenuBrush(HWND dispatcher, HWND popup, UINT message)
    : m_dispatcher(dispatcher), m_popup(popup), m_message(message) {}

HRESULT MenuBrush::Initialize(ID3D11Device* device) {
    m_device = device;
    device->GetImmediateContext(m_context.GetAddressOf());
    return S_OK;
}

HRESULT MenuBrush::Resize(UINT width, UINT height) {
    if (width == m_width && height == m_height)
        return S_OK;
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = width;
    desc.Height = height;
    desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.Usage = D3D11_USAGE_STAGING;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
    HRESULT hr = m_device->CreateTexture2D(&desc, nullptr, texture.GetAddressOf());
    if (FAILED(hr))
        return hr;
    auto dib = std::make_unique_for_overwrite<BYTE[]>(sizeof(BITMAPINFOHEADER) + size_t(width) * height * 4);
    BITMAPINFOHEADER header{};
    header.biSize = sizeof(header);
    header.biWidth = static_cast<LONG>(width);
    header.biHeight = -static_cast<LONG>(height);
    header.biPlanes = 1;
    header.biBitCount = 32;
    std::memcpy(dib.get(), &header, sizeof(header));
    m_dib = std::move(dib);
    m_readback = std::move(texture);
    m_width = width;
    m_height = height;
    return S_OK;
}

HRESULT MenuBrush::Submit(ID3D11Texture2D* texture, UINT width, UINT height) {
    HRESULT hr = Resize(width, height);
    if (FAILED(hr))
        return hr;
    D3D11_BOX area{0, 0, 0, width, height, 1};
    m_context->CopySubresourceRegion(m_readback.Get(), 0, 0, 0, 0, texture, 0, &area);
    D3D11_MAPPED_SUBRESOURCE mapped{};
    hr = m_context->Map(m_readback.Get(), 0, D3D11_MAP_READ, 0, &mapped);
    if (FAILED(hr))
        return hr;
    auto pixels = m_dib.get() + sizeof(BITMAPINFOHEADER);
    for (UINT y = 0; y < height; ++y)
        std::memcpy(pixels + size_t(y) * width * 4,
                    static_cast<BYTE*>(mapped.pData) + size_t(y) * mapped.RowPitch, width * 4);
    m_context->Unmap(m_readback.Get(), 0);
    Brush next(CreateDIBPatternBrushPt(m_dib.get(), DIB_RGB_COLORS));
    if (!next)
        return E_OUTOFMEMORY;
    std::lock_guard lock(m_mutex);
    if (!m_pending && !PostMessageW(m_dispatcher, m_message, reinterpret_cast<WPARAM>(m_popup), 0))
        return HRESULT_FROM_WIN32(GetLastError());
    m_pending = std::move(next);
    return S_OK;
}

Brush MenuBrush::Take() {
    std::lock_guard lock(m_mutex);
    return std::move(m_pending);
}
}
