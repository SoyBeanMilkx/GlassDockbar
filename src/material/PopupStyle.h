#pragma once
#include "GlassStyle.h"

namespace glass::material {

inline GlassStyle PopupStyle(GlassComponent component = GlassComponent::Menu) {
    GlassStyle style;
    style.component = component;
    style.blurRadius = 0;
    style.refractionHeight = 36;
    style.refractionAmount = -48;
    return style;
}

} // namespace glass::material
