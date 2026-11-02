#pragma once
#include "Element.h"
#include <memory>

namespace glass::winui {
class SurfaceFrame {
public:
    SurfaceFrame();
    ~SurfaceFrame();
    enum class Role { Material, Outline };
    HRESULT Apply(IInspectable* element, Role role = Role::Material);
    void Restore();

private:
    struct State;
    std::unique_ptr<State> m_state;
};
}
