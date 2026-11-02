#pragma once

#include "material/d3d11/Texture.h"
#include <memory>

namespace glass::material::win32 {

HRESULT RequestBorderlessCapture(HANDLE stop);

class WindowCapture {
public:
    WindowCapture();
    ~WindowCapture();
    WindowCapture(const WindowCapture&) = delete;
    WindowCapture& operator=(const WindowCapture&) = delete;
    HRESULT Start(ID3D11Device* device, HWND window, HANDLE changed, bool matchDisplayRate = false);
    HRESULT Update(const RECT& region, bool& changed);
    bool Current() const;
    ID3D11ShaderResourceView* View() const;
    RECT Bounds() const;
    SIZE TextureSize() const;

private:
    struct State;
    std::unique_ptr<State> m_state;
};

} // namespace glass::material::win32
