#include "PreviewScene.h"
#include "PreviewCatalog.h"
#include "material/Appearance.h"
#include "material/SurfaceStyle.h"
#include <DockGeometry.h>
#include <cmath>

namespace glass::gui::preview {
PreviewScene MakePreviewScene(const PreviewSettings& settings, int width, int height, float dpi,
                              double availableWidth) {
    PreviewScene scene;
    auto rect = [dpi](float x, float y, float w, float h) {
        auto pixel = [dpi](float value) { return static_cast<LONG>(std::lround(value * dpi)); };
        return RECT{pixel(x), pixel(y), pixel(x + w), pixel(y + h)};
    };
    auto region = [&](int index, float x, float y, float w, float h, float radius, material::GlassStyle style,
                      float scale) {
        auto& target = scene.surfaces[index];
        target.bounds = rect(x, y, w, h);
        target.radius = std::min({radius, w / 2, h / 2}) * dpi;
        target.style = material::ResolveGlassStyle(style, settings.materials[style.component]);
        scale *= dpi;
        target.style.blurRadius = std::min(128.f, target.style.blurRadius * scale);
        target.style.regionBlurRadius = std::min(128.f, target.style.regionBlurRadius * scale);
        target.style.refractionHeight *= scale;
        target.style.refractionAmount *= scale;
    };
    auto panel = [&](int index, GlassComponent component, PreviewWidget widget, float x, float y, float w,
                     float h, float scale) {
        auto style = component == GlassComponent::Explorer ? material::ExplorerStyle()
                     : component == GlassComponent::Start  ? material::ShellStyle(component)
                                                           : material::PopupStyle(component);
        float radius = settings.corners[Component(component).corner];
        region(index, x, y, w, h, radius * scale, style, scale);
        scene.widgets[index] = widget;
    };
    bool detail = settings.mode == PreviewMode::Component && settings.component != GlassComponent::Dock;
    bool overview = settings.mode == PreviewMode::Overview && !settings.layout;
    Settings dimensions;
    dimensions.width = settings.width;
    dimensions.height = settings.height;
    dimensions.bottomDistance = settings.bottom;
    dimensions.adaptiveContent = settings.adaptiveContent;
    auto geometry = ResolveDockGeometry(dimensions, PreviewAppWidth + DockSectionGap + PreviewTrayWidth,
                                        PreviewContentHeight, availableWidth, DockSectionGap);
    scene.contentScale = static_cast<float>(geometry.contentScale);
    float scale = std::min(PreviewScale(width, availableWidth),
                           (height - 20.f) / (Settings::MaxHeight + Settings::MaxBottomDistance));
    if (!settings.layout &&
        (settings.mode == PreviewMode::Fallback || (settings.mode == PreviewMode::Component && !detail)))
        scale = std::min({.85f, (width - 48.f) / float(geometry.width),
                          (height - 32.f) / float(geometry.height + geometry.bottomDistance)});
    scene.scale = std::max(.01f, scale);
    scale = scene.scale;
    float dockHeight = float(geometry.height), dockWidth = geometry.width * scale;
    float x = (width - dockWidth) / 2, y = height - (geometry.height + geometry.bottomDistance) * scale;
    scene.showDock = !detail;
    if (scene.showDock) {
        region(0, x, y, dockWidth, dockHeight * scale,
               std::min<float>(settings.corner, dockHeight / 2) * scale, material::DockStyle(), scale);
        float start = (geometry.contentLeft + PreviewAppWidth * scene.contentScale + DockSectionGap) * scale;
        float feather = 24 * scale;
        scene.surfaces[0].blurRegion = {start * dpi, -feather * dpi, (dockWidth - start + feather) * dpi,
                                        (dockHeight * scale + 2 * feather) * dpi, feather * dpi};
        float contentTop = y + geometry.contentTop * scale;
        scene.icons =
            rect(x + geometry.contentLeft * scale, contentTop, PreviewAppWidth * scale * scene.contentScale,
                 PreviewContentHeight * scale * scene.contentScale);
        scene.tray = rect(x + start, contentTop, PreviewTrayWidth * scale * scene.contentScale,
                          PreviewContentHeight * scale * scene.contentScale);
    }
    if (overview && y >= 56) {
        float available = width - 88, explorer = available * .45f, menu = available * .25f;
        float h = std::max(16.f, std::min(116.f, y - 40));
        panel(1, GlassComponent::Explorer, PreviewWidget::Explorer, 20, 20, explorer, h, h / 464);
        panel(2, GlassComponent::Menu, PreviewWidget::Menu, 44 + explorer, 20, menu, h, h / 290);
        panel(3, GlassComponent::QuickSettings, PreviewWidget::QuickSettings, 68 + explorer + menu, 20,
              available - explorer - menu, h, h / 387);
    } else if (detail) {
        auto component = settings.component;
        if (component == GlassComponent::Notification) {
            float s = std::min((height - 32.f) / 440, (width - 40.f) / 320);
            float left = width - 20 - 320 * s;
            panel(1, component, PreviewWidget::Notification, left, 16, 320 * s, 168 * s, s);
            panel(2, component, PreviewWidget::Calendar, left, 16 + 180 * s, 320 * s, 260 * s, s);
        } else if (component == GlassComponent::Menu) {
            float s = std::min((height - 32.f) / 240, (width - 48.f) / 488);
            float left = (width - 488 * s) / 2, top = (height - 240 * s) / 2;
            panel(1, component, PreviewWidget::Menu, left, top, 272 * s, 240 * s, s);
            panel(2, component, PreviewWidget::Menu, left + 280 * s, top + 30 * s, 208 * s, 152 * s, s);
        } else {
            const auto& info = Component(component);
            float s = std::min((width - 48.f) / info.width, (height - 32.f) / info.height);
            float w = info.width * s, h = info.height * s;
            panel(1, component, info.widget, (width - w) / 2, (height - h) / 2, w, h, s);
        }
    } else if (settings.mode == PreviewMode::Window) {
        float bottom = settings.dock && settings.maximize == window::MaximizeMode::AboveDock
                           ? y - settings.windowGap * scale
                           : float(height);
        scene.window = rect(0, 0, width, std::max(16.f, bottom));
        scene.windowInFront = settings.dock && settings.maximize == window::MaximizeMode::CoverDock;
    } else if (settings.mode == PreviewMode::Fallback) {
        auto& style = scene.surfaces[0].style;
        style.blurRadius = style.regionBlurRadius = 24 * scale * dpi;
        style.refractionAmount = style.dispersion = style.innerShadow = style.rimGlow = style.specular = 0;
        style.saturation = 1;
        style.tint = {((settings.tintColor >> 16) & 255) / 255.f, ((settings.tintColor >> 8) & 255) / 255.f,
                      (settings.tintColor & 255) / 255.f, float(settings.tintOpacity)};
    }
    return scene;
}
} // namespace glass::gui::preview
