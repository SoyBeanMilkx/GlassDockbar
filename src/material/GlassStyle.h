#pragma once

#include <GlassSettings.h>
#include <array>
#include <cmath>

namespace glass::material {

struct GlassStyle {
    GlassComponent component = GlassComponent::Dock;
    float blurRadius = 1;
    float regionBlurRadius = 0;
    float refractionHeight = 18;
    float refractionAmount = -28;
    float depth = 0.3f;
    float dispersion = 0.35f;
    float contrast = 0;
    float whitePoint = 0;
    float saturation = 1.1f;
    std::array<float, 4> tint{0.85f, 0.9f, 1, 0.08f};
    float innerShadow = 0.12f;
    float rimGlow = 0.2f;
    float specular = 0.35f;
    float specularPower = 28;
    std::array<float, 2> lightDirection{-0.7071f, -0.7071f};
    bool operator==(const GlassStyle&) const = default;

    bool IsValid() const {
        auto within = [](float value, float low, float high) {
            return std::isfinite(value) && value >= low && value <= high;
        };
        for (float value : tint) {
            if (!within(value, 0, 1)) {
                return false;
            }
        }
        return component < GlassComponent::Count && within(blurRadius, 0, 128) &&
               within(regionBlurRadius, 0, 128) && within(refractionHeight, 0.01f, 256) &&
               within(refractionAmount, -256, 256) && within(depth, 0, 2) && within(dispersion, 0, 2) &&
               within(contrast, -1, 1) && within(whitePoint, -1, 1) && within(saturation, 0, 3) &&
               within(innerShadow, 0, 1) && within(rimGlow, 0, 1) && within(specular, 0, 1) &&
               within(specularPower, 1, 128) && within(lightDirection[0], -1, 1) &&
               within(lightDirection[1], -1, 1);
    }
};

}
