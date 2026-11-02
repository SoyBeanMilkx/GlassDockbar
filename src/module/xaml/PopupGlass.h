#pragma once
#include "MaterialSurface.h"
#include "PanelChild.h"
#include "SizeObserver.h"
#include "material/PopupStyle.h"
#include "module/elements/PropertyStore.h"
#include <optional>

namespace glass {

class PopupGlass {
public:
    PopupGlass(Element grid, std::function<void()> invalidate);
    ~PopupGlass();
    HRESULT Apply(HWND host, HWND island, double radius, std::optional<ElementBounds> sample = {},
                  const material::GlassStyle& style = material::PopupStyle());
    HRESULT Restore();
    void Retire(const Element& element) {
        m_properties.Retire(element);
    }

private:
    Element m_grid;
    std::function<void()> m_invalidate;
    PropertyStore m_properties;
    PanelChild m_surface;
    MaterialSurface m_material;
    SizeObserver m_size;
    bool m_observing = false;
    bool m_failed = false;
    bool m_liquid = false;
};

} // namespace glass
