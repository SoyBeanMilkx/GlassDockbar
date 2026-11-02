#pragma once

#include <cmath>
#include <cstdint>

namespace glass {

struct Settings {
    double cornerRadius = 18;
    double bottomGap = 2;
    double padding = 12;
    double tintOpacity = 0.35;
    double lift = 10;
    std::uint32_t tintColor = 0x202028;

    bool IsValid() const {
        return std::isfinite(cornerRadius) && cornerRadius >= 0 && cornerRadius <= 48 &&
               std::isfinite(bottomGap) && bottomGap >= 0 && bottomGap <= 16 && std::isfinite(padding) &&
               padding >= 0 && padding <= 32 && std::isfinite(tintOpacity) && tintOpacity >= 0 &&
               tintOpacity <= 1 && std::isfinite(lift) && lift >= 0 && lift <= 48 && tintColor <= 0xFFFFFF;
    }
};

}
