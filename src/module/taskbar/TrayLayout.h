#pragma once

#include "module/elements/ElementRegistry.h"
#include "module/elements/PropertyStore.h"
#include "module/xaml/ContentScale.h"
#include "module/xaml/GridLayout.h"
#include "module/xaml/PropertyObserver.h"
#include "module/xaml/SizeObserver.h"
#include <unordered_map>

namespace glass {

struct TrayMetrics {
    double height = 46;
    double clock = 20;
    double iconWidth = 26;
    double iconPadding = 2;
    double verticalPadding = 4;
    double horizontalPadding = 0;
    double footerGap = 4;
};

class TrayLayout {
public:
    TrayLayout(ElementRegistry& elements, std::function<void()> invalidate);
    ~TrayLayout();
    HRESULT Bind(const Element& root);
    bool Supported() const {
        return m_panel != Panel::Native;
    }
    HRESULT Apply(const Element& root, const TrayMetrics& metrics);
    void OnChanged(ElementChange change, const Element& element);
    HRESULT Restore();
    bool Contains(ElementId id) const {
        return m_properties.Contains(id) || m_scales.contains(id);
    }

private:
    enum class Panel { Native, Grid, Stack };
    struct Observation {
        SizeObserver size;
        PropertyObserver visibility;
    };
    HRESULT Arrange(const Element& root, const TrayMetrics& metrics);
    HRESULT ScaleContent(const Element& element, double height);
    ElementRegistry& m_elements;
    std::function<void()> m_invalidate;
    Panel m_panel = Panel::Native;
    GridLayout m_grid;
    PropertyStore m_properties;
    PropertyValue m_visibility;
    std::unordered_map<ElementId, std::unique_ptr<Observation>> m_observers;
    std::unordered_map<ElementId, std::unique_ptr<ContentScale>> m_scales;
    std::vector<std::unique_ptr<ContentScale>> m_retiredScales;
};

}
