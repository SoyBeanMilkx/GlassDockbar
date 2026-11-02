#pragma once

#include "material/win32/LiveSurface.h"
#include <functional>
#include <inspectable.h>
#include <memory>
#include <optional>

namespace glass {

class MaterialSurface {
public:
    struct PositionSource {
        IInspectable* element;
        double offsetX = 0, offsetY = 0;
    };
    explicit MaterialSurface(std::function<void()> invalidate = {});
    ~MaterialSurface();
    HRESULT Apply(IInspectable* target, const material::win32::SurfacePlacement& placement,
                  const material::GlassStyle& style = {}, std::optional<PositionSource> position = {});
    HRESULT Restore();

private:
    struct State;
    std::shared_ptr<State> m_state;
    std::function<void()> m_invalidate;
};

}
