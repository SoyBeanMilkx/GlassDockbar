#include "DockLayout.h"
#include "module/xaml/GlassBrush.h"
#include <algorithm>

namespace glass {

std::vector<StyleRule> DockStyles(ElementRole role, const Settings& settings) {
    switch (role) {
    case ElementRole::Frame:
        return {{L"FrameworkElement.Width", L"Auto"}, {L"FrameworkElement.HorizontalAlignment", L"Center"}};
    case ElementRole::Root:
        return {};
    case ElementRole::Background:
        return {{L"Shape.Fill", AcrylicMarkup(settings), true},
                {L"Rectangle.RadiusX", std::to_wstring(settings.cornerRadius)},
                {L"Rectangle.RadiusY", std::to_wstring(settings.cornerRadius)}};
    case ElementRole::Stroke:
    case ElementRole::Hidden:
        return {{L"UIElement.Visibility", L"Collapsed"}};
    case ElementRole::WeatherHover:
        return {{L"FrameworkElement.Height", std::to_wstring(std::min(36.0, 48 - 2 * settings.bottomGap))},
                {L"FrameworkElement.VerticalAlignment", L"Center"}};
    default:
        return {};
    }
}

}
