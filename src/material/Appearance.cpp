#include "Appearance.h"
#include <atomic>
#include <mutex>

namespace glass::material {
namespace {
SurfaceSettings appearance;
std::mutex appearanceMutex;
std::atomic<CornerSettings> corners{CornerSettings{}};
static_assert(decltype(corners)::is_always_lock_free);
}

bool ConfigureGlass(const SurfaceSettings& settings) {
    if (!settings.IsValid())
        return false;
    std::lock_guard lock(appearanceMutex);
    appearance = settings;
    return true;
}

bool ConfigureComponentGlass(GlassComponent component, const GlassSettings& settings) {
    if (component >= GlassComponent::Count || !settings.IsValid())
        return false;
    std::lock_guard lock(appearanceMutex);
    appearance[component] = settings;
    return true;
}

bool ConfigureCorners(const CornerSettings& settings) {
    if (!settings.IsValid())
        return false;
    corners.store(settings, std::memory_order_relaxed);
    return true;
}

double CornerRadius(SurfaceCorner surface) {
    return corners.load(std::memory_order_relaxed)[surface];
}

GlassStyle ResolveGlassStyle(GlassStyle style) {
    std::lock_guard lock(appearanceMutex);
    return ResolveGlassStyle(style, appearance[style.component]);
}

}
