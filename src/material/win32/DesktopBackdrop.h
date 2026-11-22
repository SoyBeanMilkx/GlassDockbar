#pragma once

#include "RemoteBackdrop.h"
#include "WindowCapture.h"
#include "material/d3d11/BackdropFrame.h"
#include <unordered_map>
#include <vector>

namespace glass::material::win32 {

class DesktopBackdrop {
public:
    ~DesktopBackdrop();
    HRESULT Initialize(ID3D11Device* device, HANDLE stop = nullptr);
    HRESULT Update(HWND host, const RECT& region, HANDLE changed, bool& updated, bool sceneChanged = true,
                   bool matchDisplayRate = false);
    void Suspend();
    d3d11::BackdropFrame Frame() const;
    bool IsRemote() const {
        return m_remote != nullptr;
    }
    unsigned CaptureCount() const {
        return m_remote ? m_remote->CaptureCount() : static_cast<unsigned>(m_captures.size());
    }
    std::uint64_t Allocations() const {
        return m_remote ? m_remote->Allocations() : m_allocations;
    }

private:
    std::unique_ptr<RemoteBackdrop> m_remote;
    HRESULT RefreshSources(HWND host, const RECT& region, bool& dirty);
    d3d11::ComPtr<ID3D11Device> m_device;
    d3d11::ComPtr<ID3D11DeviceContext> m_context;
    d3d11::ComPtr<ID3D11VertexShader> m_vertex;
    d3d11::ComPtr<ID3D11PixelShader> m_pixel;
    d3d11::ComPtr<ID3D11BlendState> m_blend;
    d3d11::ComPtr<ID3D11SamplerState> m_sampler;
    d3d11::ComPtr<ID3D11RasterizerState> m_rasterizer;
    d3d11::ComPtr<ID3D11Buffer> m_crop;
    std::unordered_map<HWND, std::unique_ptr<WindowCapture>> m_captures;
    std::vector<HWND> m_order;
    d3d11::Texture m_scene;
    RECT m_region{};
    HWND m_host = nullptr;
    std::uint64_t m_revision = 0;
    std::uint64_t m_allocations = 0;
    bool m_ready = false;
    bool m_matchDisplayRate = false;
};

} // namespace glass::material::win32
