#include "GlassRenderer.h"
#include "BlurShader.h"
#include "DownsampleShader.h"
#include "FullscreenShader.h"
#include "GlassShader.h"
#include <algorithm>

namespace glass::material::d3d11 {
namespace {

struct Parameters {
    std::array<float, 4> bounds{}, radii{}, refraction{}, filter{}, tint{}, lighting{}, light{}, source{},
        blur{}, blurBounds{}, blurMask{}, edge{};
};
static_assert(sizeof(Parameters) == 12 * 16);

}

HRESULT GlassRenderer::Initialize(ID3D11Device* device) {
    if (!device || device->GetFeatureLevel() < D3D_FEATURE_LEVEL_11_0) {
        return E_INVALIDARG;
    }
    Reset();
    m_device = device;
    device->GetImmediateContext(m_context.GetAddressOf());
    using namespace shaders;
    HRESULT hr = device->CreateVertexShader(FullscreenShader, sizeof(FullscreenShader), nullptr,
                                            m_vertex.GetAddressOf());
    if (SUCCEEDED(hr))
        hr = device->CreatePixelShader(GlassShader, sizeof(GlassShader), nullptr, m_glass.GetAddressOf());
    if (SUCCEEDED(hr))
        hr = device->CreatePixelShader(DownsampleShader, sizeof(DownsampleShader), nullptr,
                                       m_downsample.GetAddressOf());
    if (SUCCEEDED(hr))
        hr = device->CreatePixelShader(BlurShader, sizeof(BlurShader), nullptr, m_blur.GetAddressOf());
    D3D11_SAMPLER_DESC sampler{};
    sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampler.MaxLOD = D3D11_FLOAT32_MAX;
    if (SUCCEEDED(hr)) {
        hr = device->CreateSamplerState(&sampler, m_sampler.GetAddressOf());
    }
    D3D11_RASTERIZER_DESC raster{};
    raster.FillMode = D3D11_FILL_SOLID;
    raster.CullMode = D3D11_CULL_NONE;
    raster.DepthClipEnable = TRUE;
    if (SUCCEEDED(hr)) {
        hr = device->CreateRasterizerState(&raster, m_rasterizer.GetAddressOf());
    }
    D3D11_BUFFER_DESC buffer{};
    buffer.ByteWidth = sizeof(Parameters);
    buffer.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    if (SUCCEEDED(hr)) {
        hr = device->CreateBuffer(&buffer, nullptr, m_constants.GetAddressOf());
    }
    if (FAILED(hr)) {
        Reset();
        m_error = "Failed to initialize GPU material resources";
    }
    return hr;
}

void GlassRenderer::Draw(ID3D11PixelShader* shader, ID3D11RenderTargetView* target, UINT width, UINT height,
                         ID3D11ShaderResourceView* source, ID3D11ShaderResourceView* region,
                         ID3D11ShaderResourceView* original) {
    D3D11_VIEWPORT viewport{0, 0, static_cast<float>(width), static_cast<float>(height), 0, 1};
    m_context->RSSetViewports(1, &viewport);
    m_context->RSSetState(m_rasterizer.Get());
    m_context->OMSetBlendState(nullptr, nullptr, 0xffffffff);
    m_context->OMSetDepthStencilState(nullptr, 0);
    m_context->OMSetRenderTargets(1, &target, nullptr);
    m_context->IASetInputLayout(nullptr);
    m_context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    m_context->VSSetShader(m_vertex.Get(), nullptr, 0);
    m_context->GSSetShader(nullptr, nullptr, 0);
    m_context->HSSetShader(nullptr, nullptr, 0);
    m_context->DSSetShader(nullptr, nullptr, 0);
    m_context->PSSetShader(shader, nullptr, 0);
    m_context->PSSetSamplers(0, 1, m_sampler.GetAddressOf());
    m_context->PSSetConstantBuffers(0, 1, m_constants.GetAddressOf());
    ID3D11ShaderResourceView* sources[]{source, region, original};
    m_context->PSSetShaderResources(0, std::size(sources), sources);
    m_context->Draw(3, 0);
    std::fill(std::begin(sources), std::end(sources), nullptr);
    m_context->PSSetShaderResources(0, std::size(sources), sources);
    m_context->OMSetRenderTargets(0, nullptr, nullptr);
}

HRESULT GlassRenderer::Prepare(const BackdropFrame& frame, float radius, BlurCache& cache) {
    if (cache.source == frame.view && cache.revision == frame.revision && cache.radius == radius) {
        return S_OK;
    }
    ComPtr<ID3D11Device> owner;
    frame.view->GetDevice(owner.GetAddressOf());
    if (owner != m_device) {
        return E_INVALIDARG;
    }
    D3D11_SHADER_RESOURCE_VIEW_DESC view{};
    frame.view->GetDesc(&view);
    if (view.ViewDimension != D3D11_SRV_DIMENSION_TEXTURE2D || view.Format != DXGI_FORMAT_B8G8R8A8_UNORM ||
        view.Texture2D.MostDetailedMip != 0) {
        return E_INVALIDARG;
    }
    ComPtr<ID3D11Resource> resource;
    ComPtr<ID3D11Texture2D> texture;
    frame.view->GetResource(resource.GetAddressOf());
    HRESULT hr = resource.As(&texture);
    if (FAILED(hr)) {
        return hr;
    }
    D3D11_TEXTURE2D_DESC desc{};
    texture->GetDesc(&desc);
    if (desc.SampleDesc.Count != 1 || desc.ArraySize != 1) {
        return E_INVALIDARG;
    }
    if (radius > 0.01f) {
        UINT width = std::max(1u, (desc.Width + 1) / 2);
        UINT height = std::max(1u, (desc.Height + 1) / 2);
        hr = cache.texture.Resize(m_device.Get(), width, height);
        if (SUCCEEDED(hr)) {
            hr = m_scratch.Resize(m_device.Get(), width, height);
        }
        if (FAILED(hr)) {
            return hr;
        }
        Parameters parameters;
        parameters.source = {static_cast<float>(desc.Width), static_cast<float>(desc.Height), 0, 0};
        m_context->UpdateSubresource(m_constants.Get(), 0, nullptr, &parameters, 0, 0);
        Draw(m_downsample.Get(), cache.texture.Target(), width, height, frame.view.Get());
        parameters.source = {static_cast<float>(width), static_cast<float>(height), 0, 0};
        parameters.blur = {1, 0, radius, 0};
        m_context->UpdateSubresource(m_constants.Get(), 0, nullptr, &parameters, 0, 0);
        Draw(m_blur.Get(), m_scratch.Target(), width, height, cache.texture.View());
        parameters.blur = {0, 1, radius, 0};
        m_context->UpdateSubresource(m_constants.Get(), 0, nullptr, &parameters, 0, 0);
        Draw(m_blur.Get(), cache.texture.Target(), width, height, m_scratch.View());
        m_blurPasses += 3;
    }
    cache.source = frame.view;
    cache.revision = frame.revision;
    cache.radius = radius;
    m_width = desc.Width;
    m_height = desc.Height;
    return m_device->GetDeviceRemovedReason();
}

HRESULT GlassRenderer::Render(const BackdropFrame& frame, const GlassSurface& surface,
                              const GlassStyle& style, ID3D11RenderTargetView* output, UINT width,
                              UINT height) {
    if (!m_device || !frame.view || !output || !width || !height || width > 16384 || height > 16384 ||
        !surface.IsValid() || !style.IsValid() || !std::isfinite(frame.originX) ||
        !std::isfinite(frame.originY)) {
        return E_INVALIDARG;
    }
    ComPtr<ID3D11Device> owner;
    output->GetDevice(owner.GetAddressOf());
    if (owner != m_device) {
        return E_INVALIDARG;
    }
    ComPtr<ID3D11Resource> inputResource, outputResource;
    frame.view->GetResource(inputResource.GetAddressOf());
    output->GetResource(outputResource.GetAddressOf());
    if (inputResource == outputResource) {
        return E_INVALIDARG;
    }
    D3D11_RENDER_TARGET_VIEW_DESC view{};
    output->GetDesc(&view);
    ComPtr<ID3D11Texture2D> targetTexture;
    if (view.ViewDimension != D3D11_RTV_DIMENSION_TEXTURE2D || view.Format != DXGI_FORMAT_B8G8R8A8_UNORM ||
        view.Texture2D.MipSlice != 0 || FAILED(outputResource.As(&targetTexture))) {
        return E_INVALIDARG;
    }
    D3D11_TEXTURE2D_DESC targetDesc{};
    targetTexture->GetDesc(&targetDesc);
    if (targetDesc.Width < width || targetDesc.Height < height || targetDesc.SampleDesc.Count != 1) {
        return E_INVALIDARG;
    }
    bool regional =
        style.regionBlurRadius > 0.01f && surface.blurRegion.width > 0 && surface.blurRegion.height > 0;
    HRESULT hr = Prepare(frame, style.blurRadius, m_baseBlur);
    if (SUCCEEDED(hr) && regional) {
        hr = Prepare(frame, style.regionBlurRadius, m_regionBlur);
    }
    if (FAILED(hr)) {
        return hr;
    }
    Parameters p;
    p.bounds = {surface.x, surface.y, surface.width, surface.height};
    p.radii = surface.radii;
    p.edge = {surface.edgeInset, surface.edgeSoftness, surface.opaque ? 1.f : 0.f, 0};
    p.refraction = {style.refractionHeight, style.refractionAmount, style.depth, style.dispersion};
    p.filter = {style.contrast, style.whitePoint, style.saturation, 1};
    p.tint = style.tint;
    p.lighting = {style.innerShadow, style.rimGlow, style.specular, 0};
    p.light = {style.lightDirection[0], style.lightDirection[1], 0, style.specularPower};
    p.source = {static_cast<float>(m_width), static_cast<float>(m_height), frame.originX, frame.originY};
    const auto& region = surface.blurRegion;
    p.blurBounds = {region.x, region.y, region.width, region.height};
    p.blurMask = {region.feather, regional ? 1.0f : 0.0f, 0, 0};
    m_context->UpdateSubresource(m_constants.Get(), 0, nullptr, &p, 0, 0);
    Draw(m_glass.Get(), output, width, height,
         style.blurRadius > 0.01f ? m_baseBlur.texture.View() : frame.view.Get(),
         regional ? m_regionBlur.texture.View() : nullptr, surface.opaque ? frame.view.Get() : nullptr);
    return m_device->GetDeviceRemovedReason();
}

void GlassRenderer::DiscardCache() {
    m_baseBlur = {};
    m_regionBlur = {};
    m_scratch = {};
    m_width = m_height = 0;
}

void GlassRenderer::Reset() {
    if (m_context) {
        m_context->ClearState();
    }
    DiscardCache();
    m_constants.Reset();
    m_rasterizer.Reset();
    m_sampler.Reset();
    m_blur.Reset();
    m_downsample.Reset();
    m_glass.Reset();
    m_vertex.Reset();
    m_context.Reset();
    m_device.Reset();
    m_blurPasses = 0;
    m_error.clear();
}

}
