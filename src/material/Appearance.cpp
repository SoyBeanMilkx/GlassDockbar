#include "Appearance.h"
#include <atomic>

namespace glass::material {
namespace {
std::atomic<GlassSettings> appearance{GlassSettings{}};
static_assert(decltype(appearance)::is_always_lock_free);
}

bool ConfigureGlass(const GlassSettings& settings) {
    if (!settings.IsValid())
        return false;
    appearance.store(settings, std::memory_order_relaxed);
    return true;
}

GlassStyle ResolveGlassStyle(GlassStyle style) {
    auto settings = appearance.load(std::memory_order_relaxed);
    if (settings.maskColor != GlassSettings::AutoColor) {
        style.tint[0] = ((settings.maskColor >> 16) & 0xFF) / 255.0f;
        style.tint[1] = ((settings.maskColor >> 8) & 0xFF) / 255.0f;
        style.tint[2] = (settings.maskColor & 0xFF) / 255.0f;
    }
    style.tint[3] = settings.maskOpacity;
    return style;
}

}
