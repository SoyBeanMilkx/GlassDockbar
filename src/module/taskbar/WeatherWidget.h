#pragma once

#include "module/elements/ElementRegistry.h"
#include "module/elements/PropertyStore.h"
#include "module/xaml/ClickObserver.h"
#include "module/xaml/PanelChild.h"
#include "module/xaml/PropertyObserver.h"
#include <unordered_map>

namespace glass {

class WeatherWidget {
public:
    WeatherWidget(ElementRegistry& elements, std::function<void()> invalidate);
    ~WeatherWidget();
    HRESULT Apply(const Element& frame, const Element& trayRoot, double height);
    void OnChanged(ElementChange change, const Element& element);
    HRESULT Restore();
    bool Active() const {
        return m_button.Object() != nullptr;
    }
    bool Contains(ElementId id) const {
        return m_properties.Contains(id);
    }

private:
    HRESULT Create(const Element& parent, double height);
    HRESULT Observe();
    HRESULT Refresh();
    std::wstring Text(const Element& element) const;
    void OnProperty(const Element& element);
    ElementRegistry& m_elements;
    std::function<void()> m_invalidate;
    Element m_source;
    ElementId m_preferred = 0;
    PanelChild m_button;
    ClickObserver m_click;
    PropertyStore m_properties;
    ComPtr<IInspectable> m_glyph;
    ComPtr<IInspectable> m_text;
    PropertyValue m_textProperty;
    PropertyValue m_visibilityProperty;
    std::unordered_map<ElementId, std::unique_ptr<PropertyObserver>> m_observers;
    std::wstring m_temperature;
    std::wstring m_description;
};

}
