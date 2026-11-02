#pragma once

#include <cmath>
#include <cstdint>

namespace glass {

struct GlassSettings {
    static constexpr std::uint32_t AutoColor = 0xFFFFFFFF;
    std::uint32_t maskColor = AutoColor;
    float maskOpacity = 0.08f;

    bool IsValid() const {
        return (maskColor == AutoColor || maskColor <= 0xFFFFFF) && std::isfinite(maskOpacity) &&
               maskOpacity >= 0 && maskOpacity <= 1;
    }
};

}
