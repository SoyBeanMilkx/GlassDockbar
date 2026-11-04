#pragma once
#include <cstdint>
#include <span>
#include <windows.h>

namespace glass::gui {
namespace palette {
inline constexpr COLORREF Background = RGB(246, 251, 244), Sidebar = RGB(240, 245, 238);
inline constexpr COLORREF Card = RGB(255, 255, 255), Field = RGB(240, 245, 238);
inline constexpr COLORREF Dialog = RGB(234, 239, 232);
inline constexpr COLORREF Text = RGB(23, 29, 25), Muted = RGB(64, 73, 66);
inline constexpr COLORREF Border = RGB(192, 201, 192), Outline = RGB(112, 121, 114);
inline constexpr COLORREF Accent = RGB(39, 106, 73), OnAccent = RGB(255, 255, 255);
inline constexpr COLORREF Selected = RGB(208, 232, 215), OnSelected = RGB(55, 75, 62);
inline constexpr COLORREF Hover = RGB(228, 234, 227), Track = RGB(223, 228, 221);
inline constexpr COLORREF Success = Accent, Danger = RGB(186, 26, 26);
inline constexpr COLORREF Disabled = RGB(161, 167, 161), DisabledContainer = RGB(219, 224, 218);
}

struct ThemePalette {
    static constexpr std::uint32_t DefaultSeed = 0xff176b46;
    std::uint32_t seed = DefaultSeed;
    COLORREF Background = palette::Background, Sidebar = palette::Sidebar;
    COLORREF Card = palette::Card, Field = palette::Field, Dialog = palette::Dialog;
    COLORREF Text = palette::Text, Muted = palette::Muted;
    COLORREF Border = palette::Border, Outline = palette::Outline;
    COLORREF Accent = palette::Accent, OnAccent = palette::OnAccent;
    COLORREF Selected = palette::Selected, OnSelected = palette::OnSelected;
    COLORREF Hover = palette::Hover, Track = palette::Track;
    COLORREF Success = palette::Success, Danger = palette::Danger;
    COLORREF Disabled = palette::Disabled, DisabledContainer = palette::DisabledContainer;
    bool operator==(const ThemePalette&) const = default;
    static ThemePalette FromSeed(std::uint32_t seed);
    static ThemePalette FromPixels(std::span<const std::uint32_t> pixels);
};
}
