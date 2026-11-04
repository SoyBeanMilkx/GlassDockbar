#pragma once
#include "PopupStyle.h"

namespace glass::material {
inline GlassStyle DockStyle() {
    GlassStyle style;
    style.regionBlurRadius = 18;
    return style;
}

inline GlassStyle ExplorerStyle(bool dark = false) {
    GlassStyle style;
    style.component = GlassComponent::Explorer;
    style.blurRadius = 12;
    style.tint = dark ? std::array<float, 4>{0.08f, 0.09f, 0.12f, 0.08f}
                      : std::array<float, 4>{0.93f, 0.96f, 1.0f, 0.08f};
    style.refractionHeight = 64;
    style.refractionAmount = -64;
    style.innerShadow = 0.18f;
    style.rimGlow = 0;
    style.specular = 0;
    style.specularPower = 8;
    return style;
}

inline GlassStyle ShellStyle(GlassComponent component = GlassComponent::QuickSettings) {
    auto style = PopupStyle(component);
    style.blurRadius = 8;
    return style;
}
}
