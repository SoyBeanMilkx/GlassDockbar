#include "PreviewMaterial.h"
#include <algorithm>
#include <cstring>

namespace glass::gui::preview {
using namespace material::d3d11;

PreviewMaterial::Bitmap::~Bitmap() {
    if (dc)
        SelectObject(dc, original);
    if (bitmap)
        DeleteObject(bitmap);
    if (dc)
        DeleteDC(dc);
}

HRESULT PreviewMaterial::Bitmap::Resize(int w, int h) {
    if (w == width && h == height && bitmap)
        return S_OK;
    if (w <= 0 || h <= 0 || w > 4096 || h > 4096)
        return E_INVALIDARG;
    if (!dc)
        dc = CreateCompatibleDC(nullptr);
    if (!dc)
        return E_OUTOFMEMORY;
    BITMAPINFO info{};
    info.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    void* data = nullptr;
    HBITMAP next = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &data, nullptr, 0);
    if (!next)
        return E_OUTOFMEMORY;
    auto previous = SelectObject(dc, next);
    if (bitmap)
        DeleteObject(bitmap);
    else
        original = previous;
    bitmap = next;
    pixels = static_cast<DWORD*>(data);
    width = w;
    height = h;
    return S_OK;
}

void PreviewMaterial::ResetDevice() {
    m_renderer.Reset();
    m_source = {};
    for (auto& layer : m_layers) {
        layer.output = {};
        layer.readback.Reset();
        layer.valid = false;
    }
    m_context.Reset();
    m_device.Reset();
    m_revision = 0;
}

HRESULT PreviewMaterial::Initialize() {
    if (m_device) {
        if (SUCCEEDED(m_device->GetDeviceRemovedReason()))
            return S_OK;
        ResetDevice();
    }
    constexpr D3D_FEATURE_LEVEL levels[]{D3D_FEATURE_LEVEL_11_0};
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr,
                                   D3D11_CREATE_DEVICE_BGRA_SUPPORT, levels, 1, D3D11_SDK_VERSION,
                                   m_device.GetAddressOf(), nullptr, m_context.GetAddressOf());
    if (SUCCEEDED(hr))
        hr = m_renderer.Initialize(m_device.Get());
    if (FAILED(hr))
        ResetDevice();
    return hr;
}

HRESULT PreviewMaterial::RenderLayer(Layer& layer, const PreviewRegion& region) {
    layer.valid = false;
    int width = region.bounds.right - region.bounds.left, height = region.bounds.bottom - region.bounds.top;
    HRESULT hr = layer.image.Resize(width, height);
    if (FAILED(hr))
        return hr;
    if (layer.output.Width() != static_cast<UINT>(width) ||
        layer.output.Height() != static_cast<UINT>(height)) {
        hr = layer.output.Resize(m_device.Get(), width, height);
        layer.readback.Reset();
    }
    if (SUCCEEDED(hr) && !layer.readback) {
        D3D11_TEXTURE2D_DESC desc{};
        layer.output.Resource()->GetDesc(&desc);
        desc.Usage = D3D11_USAGE_STAGING;
        desc.BindFlags = 0;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        desc.MiscFlags = 0;
        hr = m_device->CreateTexture2D(&desc, nullptr, layer.readback.GetAddressOf());
    }
    material::GlassSurface surface{static_cast<float>(region.bounds.left),
                                   static_cast<float>(region.bounds.top),
                                   static_cast<float>(width),
                                   static_cast<float>(height),
                                   {region.radius, region.radius, region.radius, region.radius}};
    surface.blurRegion = region.blurRegion;
    if (SUCCEEDED(hr))
        hr = m_renderer.Render({m_source.View(), m_revision}, surface, region.style, layer.output.Target(),
                               width, height);
    if (FAILED(hr))
        return hr;
    m_context->CopyResource(layer.readback.Get(), layer.output.Resource());
    D3D11_MAPPED_SUBRESOURCE mapped{};
    hr = m_context->Map(layer.readback.Get(), 0, D3D11_MAP_READ, 0, &mapped);
    if (FAILED(hr))
        return hr;
    GdiFlush();
    for (int y = 0; y < height; ++y)
        std::memcpy(layer.image.pixels + y * width,
                    static_cast<const BYTE*>(mapped.pData) + y * mapped.RowPitch, width * 4);
    m_context->Unmap(layer.readback.Get(), 0);
    layer.region = region;
    layer.valid = true;
    ++m_passes;
    return S_OK;
}

HRESULT PreviewMaterial::Render(HDC background, int width, int height,
                                const std::array<PreviewRegion, 4>& regions) {
    bool resized = width != m_background.width || height != m_background.height;
    if (width == m_requestedWidth && height == m_requestedHeight && regions == m_requested)
        return m_status;
    m_requestedWidth = width;
    m_requestedHeight = height;
    m_requested = regions;
    m_status = Initialize();
    if (FAILED(m_status))
        return m_status;
    if (resized || m_backgroundDirty || !m_revision || m_source.Width() != static_cast<UINT>(width) ||
        m_source.Height() != static_cast<UINT>(height)) {
        m_status = m_background.Resize(width, height);
        if (SUCCEEDED(m_status))
            m_status = m_source.Resize(m_device.Get(), width, height);
        if (FAILED(m_status))
            return m_status;
        BitBlt(m_background.dc, 0, 0, width, height, background, 0, 0, SRCCOPY);
        GdiFlush();
        for (int index = 0; index < width * height; ++index)
            m_background.pixels[index] |= 0xff000000;
        m_context->UpdateSubresource(m_source.Resource(), 0, nullptr, m_background.pixels, width * 4, 0);
        ++m_revision;
        m_backgroundDirty = false;
        for (auto& layer : m_layers)
            layer.valid = false;
    }
    for (size_t index = 0; index < regions.size(); ++index) {
        auto& layer = m_layers[index];
        if (IsRectEmpty(&regions[index].bounds)) {
            layer.valid = false;
            continue;
        }
        if (!layer.valid || !(layer.region == regions[index]))
            m_status = RenderLayer(layer, regions[index]);
        if (FAILED(m_status))
            return m_status;
    }
    return m_status;
}

void PreviewMaterial::Draw(HDC target, size_t index, float opacity) const {
    if (FAILED(m_status) || opacity <= 0)
        return;
    const auto& layer = m_layers[index];
    if (!layer.valid)
        return;
    const auto& image = layer.image;
    BLENDFUNCTION blend{AC_SRC_OVER, 0, static_cast<BYTE>(std::clamp(opacity, 0.f, 1.f) * 255), AC_SRC_ALPHA};
    const auto& bounds = layer.region.bounds;
    AlphaBlend(target, bounds.left, bounds.top, bounds.right - bounds.left, bounds.bottom - bounds.top,
               image.dc, 0, 0, image.width, image.height, blend);
}
} // namespace glass::gui::preview
