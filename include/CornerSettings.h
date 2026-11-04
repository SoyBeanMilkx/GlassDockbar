#pragma once
#include <array>
#include <cstdint>

namespace glass {
enum class SurfaceCorner : unsigned { Tray, Start, QuickSettings, Notification, Explorer, Menu, Count };
struct CornerSettings {
    std::array<std::uint8_t, 8> values{8, 8, 8, 8, 8, 8, 0, 0};
    static constexpr std::array Keys{L"Tray",         L"Start",    L"QuickSettings",
                                     L"Notification", L"Explorer", L"Menu"};
    std::uint8_t& operator[](SurfaceCorner surface) {
        return values[static_cast<unsigned>(surface)];
    }
    std::uint8_t operator[](SurfaceCorner surface) const {
        return values[static_cast<unsigned>(surface)];
    }
    bool IsValid() const {
        for (unsigned i = 0; i < Keys.size(); ++i)
            if (values[i] > 48)
                return false;
        auto frame = (*this)[SurfaceCorner::Explorer];
        return (frame == 0 || frame == 4 || frame == 8) && values[6] == 0 && values[7] == 0;
    }
    bool operator==(const CornerSettings&) const = default;
};
static_assert(sizeof(CornerSettings) == 8);
}
