#pragma once

#include "GlassStyle.h"
#include <CornerSettings.h>
#include <GlassSettings.h>

namespace glass::material {

bool ConfigureGlass(const SurfaceSettings& settings);
bool ConfigureComponentGlass(GlassComponent component, const GlassSettings& settings);
bool ConfigureCorners(const CornerSettings& settings);
double CornerRadius(SurfaceCorner surface);
GlassStyle ResolveGlassStyle(GlassStyle style);
inline GlassStyle ResolveGlassStyle(GlassStyle style, const GlassSettings& settings) {
    if (settings.maskColor != GlassSettings::AutoColor) {
        style.tint[0] = ((settings.maskColor >> 16) & 0xFF) / 255.0f;
        style.tint[1] = ((settings.maskColor >> 8) & 0xFF) / 255.0f;
        style.tint[2] = (settings.maskColor & 0xFF) / 255.0f;
    }
    style.tint[3] = settings.maskOpacity;
    style.blurRadius += settings.blurRadius;
    if (style.regionBlurRadius > 0)
        style.regionBlurRadius += settings.blurRadius;
    style.refractionAmount *= settings.tuning.refraction / 100.f;
    style.refractionHeight *= settings.tuning.edgeWidth / 100.f;
    style.dispersion *= settings.tuning.dispersion / 100.f;
    style.innerShadow *= settings.tuning.lighting / 100.f;
    style.rimGlow *= settings.tuning.lighting / 100.f;
    style.specular *= settings.tuning.lighting / 100.f;
    return style;
}

}
