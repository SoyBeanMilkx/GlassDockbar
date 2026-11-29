#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace glass::material {

// Region coordinates are relative to the surface, with a feathered boundary.
struct BlurRegion {
    float x = 0, y = 0, width = 0, height = 0, feather = 12;
    bool operator==(const BlurRegion&) const = default;

    bool IsValid() const {
        return std::isfinite(x) && std::isfinite(y) && std::isfinite(width) && std::isfinite(height) &&
               std::isfinite(feather) && width >= 0 && height >= 0 && feather > 0;
    }
};

// All coordinates and optical lengths supplied to the renderer are physical pixels.
struct GlassSurface {
    float x = 0;
    float y = 0;
    float width = 1;
    float height = 1;
    std::array<float, 4> radii{18, 18, 18, 18};
    BlurRegion blurRegion{};
    float edgeInset = 0;
    float edgeSoftness = 1;
    bool opaque = false;

    bool IsValid() const {
        if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(width) || !std::isfinite(height) ||
            width <= 0 || height <= 0) {
            return false;
        }
        for (float radius : radii) {
            if (!std::isfinite(radius) || radius < 0) {
                return false;
            }
        }
        return blurRegion.IsValid() && std::isfinite(edgeInset) && edgeInset >= 0 &&
               edgeInset * 2 < std::min(width, height) && std::isfinite(edgeSoftness) && edgeSoftness >= 1 &&
               edgeSoftness <= 4;
    }
};

}
