#pragma once
#include "theme/SettingsTheme.h"
#include "window/WindowPolicy.h"
#include <CornerSettings.h>
#include <GlassSettings.h>

namespace glass::gui::preview {
enum class PreviewMode { Overview, Component, Window, Fallback };
struct PreviewSettings {
    CornerSettings corners;
    SurfaceSettings materials;
    GlassComponent component = GlassComponent::Dock;
    PreviewMode mode = PreviewMode::Overview;
    window::MaximizeMode maximize = window::MaximizeMode::AboveDock;
    bool dock = true, shell = true, explorer = true, menus = true, layout = false;
    bool adaptiveContent = false;
    double corner = 18, bottom = 12, width = 0, height = 60;
    double windowGap = 8, tintOpacity = .35;
    std::uint32_t tintColor = 0x202028;
    bool operator==(const PreviewSettings&) const = default;
};
void AttachGlassPreview(HWND window, const SettingsTheme& theme);
void UpdateGlassPreview(HWND window, const PreviewSettings& settings);
void RefreshGlassPreview(HWND window);
struct PreviewStats {
    HRESULT result;
    unsigned renderPasses;
};
PreviewStats GlassPreviewStats(HWND window);

} // namespace glass::gui::preview
