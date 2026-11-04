#pragma once
#include "GlassPreview.h"
#include "PreviewWidgets.h"
#include <array>
#include <algorithm>
#include <stdexcept>

namespace glass::gui::preview {
struct ComponentInfo {
    GlassComponent component;
    const wchar_t* name;
    SurfaceCorner corner;
    PreviewWidget widget;
    float width, height;
};
inline constexpr ComponentInfo Components[]{
    {GlassComponent::Dock, L"任务栏 Dock", SurfaceCorner::Count, PreviewWidget::None, 0, 0},
    {GlassComponent::Tray, L"托盘", SurfaceCorner::Tray, PreviewWidget::Tray, 216, 192},
    {GlassComponent::Start, L"开始菜单 / 搜索", SurfaceCorner::Start, PreviewWidget::Start, 440, 360},
    {GlassComponent::QuickSettings, L"快捷设置", SurfaceCorner::QuickSettings, PreviewWidget::QuickSettings,
     360, 280},
    {GlassComponent::Notification, L"通知 / 日历", SurfaceCorner::Notification, PreviewWidget::Notification,
     320, 440},
    {GlassComponent::Explorer, L"文件窗口", SurfaceCorner::Explorer, PreviewWidget::Explorer, 640, 400},
    {GlassComponent::Menu, L"右键菜单", SurfaceCorner::Menu, PreviewWidget::Menu, 488, 240},
};
inline const ComponentInfo& Component(GlassComponent component) {
    auto found = std::find_if(std::begin(Components), std::end(Components),
                              [component](const auto& item) { return item.component == component; });
    if (found == std::end(Components))
        throw std::invalid_argument("Unknown preview component");
    return *found;
}
struct PreviewTarget {
    const wchar_t* name;
    PreviewMode mode;
    GlassComponent component = GlassComponent::Dock;
};
inline const auto Targets = [] {
    std::array<PreviewTarget, std::size(Components) + 3> targets{};
    unsigned index = 0;
    targets[index++] = {L"效果概览", PreviewMode::Overview};
    for (const auto& component : Components)
        targets[index++] = {component.name, PreviewMode::Component, component.component};
    targets[index++] = {L"最大化窗口", PreviewMode::Window};
    targets[index] = {L"Dock 回退配色", PreviewMode::Fallback};
    return targets;
}();
inline int TargetIndex(PreviewMode mode, GlassComponent component = GlassComponent::Dock) {
    auto found = std::find_if(Targets.begin(), Targets.end(), [=](const auto& target) {
        return target.mode == mode && (mode != PreviewMode::Component || target.component == component);
    });
    return found == Targets.end() ? 0 : static_cast<int>(found - Targets.begin());
}
} // namespace glass::gui::preview
