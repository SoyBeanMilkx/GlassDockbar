#pragma once
#include "material/win32/LiveSurface.h"
#include <mutex>
#include <type_traits>
#include <wrl/client.h>

namespace glass::menu {
struct DeleteBrush {
    void operator()(HBRUSH brush) const {
        DeleteObject(brush);
    }
};
using Brush = std::unique_ptr<std::remove_pointer_t<HBRUSH>, DeleteBrush>;

class MenuBrush final : public material::win32::LiveSurface::Output {
public:
    MenuBrush(HWND dispatcher, HWND popup, UINT message);
    HRESULT Initialize(ID3D11Device* device) override;
    HRESULT Submit(ID3D11Texture2D* texture, UINT width, UINT height) override;
    Brush Take();

private:
    HRESULT Resize(UINT width, UINT height);
    HWND m_dispatcher, m_popup;
    UINT m_message;
    Microsoft::WRL::ComPtr<ID3D11Device> m_device;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> m_context;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> m_readback;
    std::unique_ptr<BYTE[]> m_dib;
    UINT m_width = 0, m_height = 0;
    std::mutex m_mutex;
    Brush m_pending;
};
}
