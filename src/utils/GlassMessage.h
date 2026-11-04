#pragma once

#include <CornerSettings.h>
#include <GlassSettings.h>
#include <bit>
#include <windows.h>

namespace glass {

inline UINT CornerMessage() {
    return RegisterWindowMessageW(L"GlassDockbar.Corners.v1");
}
inline LPARAM CornerPayload(const CornerSettings& settings) {
    return std::bit_cast<LPARAM>(settings);
}
inline bool ReadCornerPayload(LPARAM payload, CornerSettings& settings) {
    settings = std::bit_cast<CornerSettings>(payload);
    return settings.IsValid();
}

inline LPARAM GlassPayload(const GlassSettings& settings) {
    static_assert(sizeof(LPARAM) == sizeof(std::uint64_t));
    if (!settings.IsValid())
        return -1;
    // 24-bit RGB + automatic-color flag + 7-bit blur radius + unchanged float opacity.
    auto color = settings.maskColor == GlassSettings::AutoColor ? 0x1000000u : settings.maskColor;
    auto opacity = static_cast<std::uint64_t>(std::bit_cast<std::uint32_t>(settings.maskOpacity));
    return std::bit_cast<LPARAM>(((opacity << 32) | (settings.blurRadius << 25) | color) + 1);
}

inline bool ReadGlassPayload(LPARAM payload, GlassSettings& settings) {
    settings = {};
    if (payload) {
        // Zero keeps legacy enable messages on the default appearance.
        auto value = std::bit_cast<std::uint64_t>(payload) - 1;
        auto color = static_cast<std::uint32_t>(value) & 0x1FFFFFF;
        if (color > 0x1000000)
            return false;
        settings.maskColor = color == 0x1000000 ? GlassSettings::AutoColor : color;
        settings.blurRadius = (value >> 25) & 0x7F;
        settings.maskOpacity = std::bit_cast<float>(static_cast<std::uint32_t>(value >> 32));
    }
    return settings.IsValid();
}

// Carry material tuning beside the command; neither message word contains a process-local pointer.
inline WPARAM GlassCommand(WPARAM command, const GlassSettings& settings) {
    static_assert(sizeof(WPARAM) == sizeof(std::uint64_t));
    return command | (static_cast<WPARAM>(std::bit_cast<std::uint32_t>(settings.tuning)) << 8);
}
inline bool ReadGlassCommand(WPARAM command, LPARAM payload, WPARAM expected, GlassSettings& settings) {
    if ((command & 0xFF) != expected || (command >> 40) || !ReadGlassPayload(payload, settings))
        return false;
    settings.tuning = std::bit_cast<GlassTuning>(static_cast<std::uint32_t>(command >> 8));
    return settings.IsValid();
}

}
