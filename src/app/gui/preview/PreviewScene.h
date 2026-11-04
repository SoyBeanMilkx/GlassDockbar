#pragma once
#include "GlassPreview.h"
#include "PreviewMaterial.h"
#include "PreviewWidgets.h"
#include <algorithm>

namespace glass::gui::preview {
// The Dock is a uniformly scaled desktop sample; every DIP and optical length uses this scale.
inline constexpr float PreviewDockScale = .75f;
inline constexpr int PreviewIconCount = 12;
inline constexpr float PreviewAppWidth = PreviewIconCount * 44, PreviewTrayWidth = 144,
                       PreviewContentHeight = 48;
inline float PreviewScale(int width, double screenWidth) {
    return std::min(PreviewDockScale, static_cast<float>(width / screenWidth));
}
struct PreviewScene {
    std::array<PreviewRegion, 4> surfaces{};
    std::array<PreviewWidget, 4> widgets{};
    RECT icons{}, tray{}, window{};
    bool showDock = true, windowInFront = false;
    float scale = PreviewDockScale;
    float contentScale = 1;
};
PreviewScene MakePreviewScene(const PreviewSettings& settings, int width, int height, float dpiScale,
                              double availableWidth = 4096);
} // namespace glass::gui::preview
