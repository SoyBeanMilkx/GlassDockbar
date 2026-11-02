#pragma once
#include "GlassStyle.h"

namespace glass::material {

inline GlassStyle PopupStyle() {
    GlassStyle style;
    style.blurRadius = 0;
    style.refractionHeight = 36;
    style.refractionAmount = -48;
    return style;
}

} // namespace glass::material
