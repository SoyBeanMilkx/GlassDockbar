#pragma once
#include "CaptureChannel.h"
#include "material/d3d11/BackdropFrame.h"
#include "utils/Handle.h"

namespace glass::material::win32 {

class RemoteBackdrop {
public:
    HRESULT Initialize(ID3D11Device* device, HANDLE stop);
    HRESULT Update(HWND host, const RECT& region, HANDLE wake, bool& updated, bool sceneChanged,
                   bool matchDisplayRate);
    void Suspend();
    d3d11::BackdropFrame Frame() const {
        return {m_frame.View(), m_state.revision, m_state.originX, m_state.originY};
    }
    unsigned CaptureCount() const {
        return m_state.captures;
    }
    std::uint64_t Allocations() const {
        return m_state.allocations;
    }

private:
    HRESULT Connect();
    void Disconnect();
    HRESULT ReadFrame();
    HRESULT Exchange(CaptureRequest request);
    LUID m_adapter{};
    Handle m_pipe;
    HANDLE m_stop = nullptr;
    d3d11::ComPtr<ID3D11Device> m_device;
    d3d11::ComPtr<ID3D11DeviceContext> m_context;
    d3d11::ComPtr<ID3D11Texture2D> m_shared;
    d3d11::Texture m_frame;
    CaptureResponse m_state;
};

}
