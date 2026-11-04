#pragma once

#include <array>
#include <cmath>
#include <cstdint>

namespace glass {

enum class GlassComponent : unsigned {
    Dock,
    Tray,
    Start,
    QuickSettings,
    Notification,
    Explorer,
    Menu,
    Count
};

struct GlassTuning {
    // Percentages of the component's material preset; 100 preserves its original appearance.
    std::uint8_t refraction = 100, edgeWidth = 100, dispersion = 100, lighting = 100;
    bool IsValid() const {
        return refraction <= 200 && edgeWidth >= 1 && edgeWidth <= 200 && dispersion <= 200 &&
               lighting <= 200;
    }
    bool operator==(const GlassTuning&) const = default;
};
static_assert(sizeof(GlassTuning) == 4);

struct GlassSettings {
    static constexpr std::uint32_t AutoColor = 0xFFFFFFFF;
    static constexpr std::uint32_t MaxBlurRadius = 32;
    std::uint32_t maskColor = AutoColor;
    float maskOpacity = 0.08f;
    std::uint32_t blurRadius = 0; // Additional background blur in whole DIPs; zero keeps each preset.
    GlassTuning tuning{};

    bool IsValid() const {
        return (maskColor == AutoColor || maskColor <= 0xFFFFFF) && std::isfinite(maskOpacity) &&
               maskOpacity >= 0 && maskOpacity <= 1 && blurRadius <= MaxBlurRadius && tuning.IsValid();
    }
    bool operator==(const GlassSettings&) const = default;
};

struct SurfaceSettings {
    static constexpr std::array Keys{L"Dock",         L"Tray",     L"Start", L"QuickSettings",
                                     L"Notification", L"Explorer", L"Menu"};
    std::array<GlassSettings, static_cast<unsigned>(GlassComponent::Count)> values{};
    SurfaceSettings() = default;
    explicit SurfaceSettings(const GlassSettings& settings) {
        values.fill(settings);
    }
    GlassSettings& operator[](GlassComponent component) {
        return values[static_cast<unsigned>(component)];
    }
    const GlassSettings& operator[](GlassComponent component) const {
        return values[static_cast<unsigned>(component)];
    }
    bool IsValid() const {
        for (const auto& value : values)
            if (!value.IsValid())
                return false;
        return true;
    }
    bool operator==(const SurfaceSettings&) const = default;
};

}
