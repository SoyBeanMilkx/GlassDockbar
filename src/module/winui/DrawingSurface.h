#pragma once
#include "Element.h"
#include "material/win32/LiveSurface.h"

namespace glass::winui {
class DrawingSurface final : public material::win32::LiveSurface::Output {
public:
    explicit DrawingSurface(abi::ICompositor* compositor);
    ~DrawingSurface();
    HRESULT Initialize(ID3D11Device* device) override;
    HRESULT Submit(ID3D11Texture2D* texture, UINT width, UINT height) override;
    IInspectable* Surface() const;

private:
    struct State;
    std::unique_ptr<State> m_state;
};
}
