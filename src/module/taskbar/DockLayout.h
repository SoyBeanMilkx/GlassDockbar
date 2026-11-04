#pragma once

#include <DockGeometry.h>
#include <string>
#include <vector>

namespace glass {

enum class ElementRole { None, Frame, Root, Background, Stroke, Hidden, WeatherHover };

struct StyleRule {
    std::wstring property;
    std::wstring value;
    bool objectValue = false;
};

std::vector<StyleRule> DockStyles(ElementRole role, const Settings& settings);

}
