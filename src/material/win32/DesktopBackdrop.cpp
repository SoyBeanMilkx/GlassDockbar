#include "DesktopBackdrop.h"
#include "BackdropPixelShader.h"
#include "BackdropVertexShader.h"
#include "SurfaceHost.h"
#include "utils/AppContainer.h"
#include "utils/ComTimeout.h"
#include <algorithm>
#include <dwmapi.h>
#include <optional>
#include <unordered_set>

namespace glass::material::win32 {
using namespace d3d11;
namespace {

// RO_E_CLOSED is absent from the MinGW headers.
constexpr HRESULT CaptureClosed = static_cast<HRESULT>(0x80000013L);

struct WindowList {
    HWND host;
    RECT region;
    std::vector<HWND> windows;
    bool behind = false;
    bool desktop = false;
    HRESULT result = S_OK;
};

BOOL CALLBACK Collect(HWND window, LPARAM value) noexcept {
    auto& list = *reinterpret_cast<WindowList*>(value);
    if (window == list.host) {
        list.behind = true;
        return TRUE;
    }
    if (!list.behind || !IsWindowVisible(window) || IsIconic(window)) {
        return TRUE;
    }
    HWND materialHost = static_cast<HWND>(GetPropW(window, MaterialHostProperty));
    if (materialHost == list.host)
        return TRUE;
    DWORD cloaked = 0;
    DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked));
    if (cloaked) {
        return TRUE;
    }
    wchar_t type[128]{};
    GetClassNameW(window, type, std::size(type));
    if (!wcscmp(type, L"Shell_TrayWnd") || !wcscmp(type, L"Shell_SecondaryTrayWnd")) {
        return TRUE;
    }
    RECT bounds{}, clip{};
    HWND footprint = materialHost ? materialHost : window;
    if (FAILED(DwmGetWindowAttribute(footprint, DWMWA_EXTENDED_FRAME_BOUNDS, &bounds, sizeof(bounds))) &&
        !GetWindowRect(footprint, &bounds)) {
        return TRUE;
    }
    if (!IntersectRect(&clip, &bounds, &list.region)) {
        return TRUE;
    }
    if (list.windows.size() >= 16) {
        list.result = HRESULT_FROM_WIN32(ERROR_NOT_ENOUGH_MEMORY);
        return FALSE;
    }
    try {
        list.windows.push_back(window);
        list.desktop |= !wcscmp(type, L"Progman") || !wcscmp(type, L"WorkerW");
    } catch (...) {
        list.result = E_OUTOFMEMORY;
        return FALSE;
    }
    return TRUE;
}

} // namespace

DesktopBackdrop::~DesktopBackdrop() {
    if (!m_captures.empty()) {
        ComTimeout timeout(2000);
        m_captures.clear();
    }
}

HRESULT DesktopBackdrop::Initialize(ID3D11Device* device, HANDLE stop) {
    std::wstring container;
    HRESULT identity = AppContainerSid(GetCurrentProcessId(), container);
    if (FAILED(identity))
        return identity;
    if (!container.empty()) {
        m_remote = std::make_unique<RemoteBackdrop>();
        return m_remote->Initialize(device, stop);
    }
    m_device = device;
    device->GetImmediateContext(m_context.GetAddressOf());
    using namespace shaders;
    HRESULT hr = device->CreateVertexShader(BackdropVertexShader, sizeof(BackdropVertexShader), nullptr,
                                            m_vertex.GetAddressOf());
    if (SUCCEEDED(hr)) {
        hr = device->CreatePixelShader(BackdropPixelShader, sizeof(BackdropPixelShader), nullptr,
                                       m_pixel.GetAddressOf());
    }
    D3D11_BLEND_DESC blend{};
    auto& target = blend.RenderTarget[0];
    target.BlendEnable = TRUE;
    target.SrcBlend = target.SrcBlendAlpha = D3D11_BLEND_ONE;
    target.DestBlend = target.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    target.BlendOp = target.BlendOpAlpha = D3D11_BLEND_OP_ADD;
    target.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    if (SUCCEEDED(hr)) {
        hr = device->CreateBlendState(&blend, m_blend.GetAddressOf());
    }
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
    D3D11_BUFFER_DESC crop{};
    crop.ByteWidth = 4 * sizeof(float);
    crop.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    return FAILED(hr) ? hr : device->CreateBuffer(&crop, nullptr, m_crop.GetAddressOf());
}

HRESULT DesktopBackdrop::RefreshSources(HWND host, const RECT& region, bool& dirty) {
    WindowList list{host, region, {}, true, false, S_OK};
    std::unordered_set<HWND> visited;
    // EnumWindows omits CoreWindow hosts; walk only the actual windows below this host.
    for (HWND window = GetWindow(host, GW_HWNDNEXT); window; window = GetWindow(window, GW_HWNDNEXT)) {
        if (visited.size() >= 4096 || !visited.insert(window).second) {
            list.result = HRESULT_FROM_WIN32(ERROR_RETRY);
            break;
        }
        if (!Collect(window, reinterpret_cast<LPARAM>(&list)))
            break;
    }
    if (FAILED(list.result) || !list.behind || !list.desktop) {
        return FAILED(list.result) ? list.result : HRESULT_FROM_WIN32(ERROR_NOT_READY);
    }
    dirty |= list.windows != m_order;
    m_order = std::move(list.windows);
    std::optional<ComTimeout> cleanup;
    std::erase_if(m_captures, [&](const auto& entry) {
        bool remove = std::find(m_order.begin(), m_order.end(), entry.first) == m_order.end();
        if (remove && !cleanup)
            cleanup.emplace(2000);
        return remove;
    });
    return S_OK;
}

HRESULT DesktopBackdrop::Update(HWND host, const RECT& region, HANDLE changed, bool& updated,
                                bool sceneChanged, bool matchDisplayRate) {
    if (m_remote)
        return m_remote->Update(host, region, changed, updated, sceneChanged, matchDisplayRate);
    updated = false;
    if (matchDisplayRate != m_matchDisplayRate) {
        Suspend();
        m_matchDisplayRate = matchDisplayRate;
    }
    bool dirty = !m_ready || host != m_host || !EqualRect(&region, &m_region);
    for (unsigned attempt = 0;; ++attempt) {
        if (sceneChanged || dirty) {
            HRESULT hr = RefreshSources(host, region, dirty);
            if (FAILED(hr)) {
                m_ready = false;
                return hr;
            }
        }
        bool pending = false, vanished = false;
        for (HWND window : m_order) {
            auto& capture = m_captures[window];
            HRESULT hr = S_OK;
            if (!capture) {
                capture = std::make_unique<WindowCapture>();
                hr = capture->Start(m_device.Get(), window, changed, matchDisplayRate);
            }
            bool fresh = false;
            if (SUCCEEDED(hr))
                hr = capture->Update(region, fresh);
            if (FAILED(hr)) {
                capture.reset();
                m_ready = false;
                if (hr != HRESULT_FROM_WIN32(ERROR_INVALID_WINDOW_HANDLE) && hr != CaptureClosed)
                    return hr;
                vanished = true;
                break;
            }
            pending |= hr == S_FALSE;
            dirty |= fresh;
        }
        if (!pending && !vanished)
            vanished = std::any_of(m_order.begin(), m_order.end(),
                                   [&](HWND window) { return !m_captures.at(window)->Current(); });
        if (vanished) {
            // Revalidate all sources after capture, before publishing a mixed scene.
            m_ready = false;
            if (attempt)
                return S_FALSE;
            dirty = true;
            continue;
        }
        if (pending) {
            m_ready = false;
            return S_FALSE;
        }
        break;
    }
    if (!dirty) {
        return S_OK;
    }
    UINT width = region.right - region.left, height = region.bottom - region.top;
    bool resized = width != m_scene.Width() || height != m_scene.Height();
    HRESULT hr = m_scene.Resize(m_device.Get(), width, height);
    if (FAILED(hr)) {
        return hr;
    }
    m_allocations += resized;
    float clear[]{0, 0, 0, 1};
    m_context->ClearRenderTargetView(m_scene.Target(), clear);
    auto* target = m_scene.Target();
    m_context->OMSetRenderTargets(1, &target, nullptr);
    m_context->OMSetBlendState(m_blend.Get(), nullptr, 0xffffffff);
    m_context->OMSetDepthStencilState(nullptr, 0);
    m_context->RSSetState(m_rasterizer.Get());
    m_context->IASetInputLayout(nullptr);
    m_context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    m_context->VSSetShader(m_vertex.Get(), nullptr, 0);
    m_context->GSSetShader(nullptr, nullptr, 0);
    m_context->PSSetShader(m_pixel.Get(), nullptr, 0);
    m_context->PSSetSamplers(0, 1, m_sampler.GetAddressOf());
    m_context->PSSetConstantBuffers(0, 1, m_crop.GetAddressOf());
    for (auto it = m_order.rbegin(); it != m_order.rend(); ++it) {
        auto& capture = m_captures.at(*it);
        RECT bounds = capture->Bounds();
        SIZE size = capture->TextureSize();
        float crop[]{static_cast<float>(bounds.right - bounds.left) / size.cx,
                     static_cast<float>(bounds.bottom - bounds.top) / size.cy, 0.5f / size.cx,
                     0.5f / size.cy};
        m_context->UpdateSubresource(m_crop.Get(), 0, nullptr, crop, 0, 0);
        D3D11_VIEWPORT viewport{static_cast<float>(bounds.left - region.left),
                                static_cast<float>(bounds.top - region.top),
                                static_cast<float>(bounds.right - bounds.left),
                                static_cast<float>(bounds.bottom - bounds.top),
                                0,
                                1};
        m_context->RSSetViewports(1, &viewport);
        auto* view = capture->View();
        m_context->PSSetShaderResources(0, 1, &view);
        m_context->Draw(3, 0);
    }
    ID3D11ShaderResourceView* empty = nullptr;
    m_context->PSSetShaderResources(0, 1, &empty);
    m_context->OMSetRenderTargets(0, nullptr, nullptr);
    m_region = region;
    m_host = host;
    ++m_revision;
    m_ready = true;
    updated = true;
    return m_device->GetDeviceRemovedReason();
}

BackdropFrame DesktopBackdrop::Frame() const {
    if (m_remote)
        return m_remote->Frame();
    return {m_scene.View(), m_revision, static_cast<float>(m_region.left), static_cast<float>(m_region.top)};
}

void DesktopBackdrop::Suspend() {
    if (m_remote) {
        m_remote->Suspend();
        return;
    }
    ComTimeout timeout(2000);
    m_captures.clear();
    m_order.clear();
    m_scene = {};
    m_region = {};
    m_host = nullptr;
    m_ready = false;
}

} // namespace glass::material::win32
