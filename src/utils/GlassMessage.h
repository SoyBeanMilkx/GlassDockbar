#pragma once

#include <GlassSettings.h>
#include <bit>
#include <windows.h>

namespace glass {

inline LPARAM GlassPayload(const GlassSettings& settings) {
    static_assert(sizeof(LPARAM) == sizeof(std::uint64_t));
    auto opacity = static_cast<std::uint64_t>(std::bit_cast<std::uint32_t>(settings.maskOpacity));
    return std::bit_cast<LPARAM>(((opacity << 32) | settings.maskColor) + 1);
}

inline bool ReadGlassPayload(LPARAM payload, GlassSettings& settings) {
    settings = {};
    if (payload) {
        // Zero keeps legacy enable messages on the default appearance.
        auto value = std::bit_cast<std::uint64_t>(payload) - 1;
        settings.maskColor = static_cast<std::uint32_t>(value);
        settings.maskOpacity = std::bit_cast<float>(static_cast<std::uint32_t>(value >> 32));
    }
    return settings.IsValid();
}

}
