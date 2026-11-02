#include "GlassBrush.h"
#include "material/Appearance.h"
#include <cstdio>

namespace glass {

std::wstring GlassTintMarkup(const material::GlassStyle &style) {
    auto resolved = material::ResolveGlassStyle(style);
    auto channel = [&](unsigned index) {
        return static_cast<unsigned>(std::lround(resolved.tint[index] * 255));
    };
    wchar_t color[10]{};
    std::swprintf(color, std::size(color), L"#%02X%02X%02X%02X", channel(3), channel(0), channel(1),
                  channel(2));
    return L"<SolidColorBrush Color=\"" + std::wstring(color) + L"\"/>";
}

std::wstring AcrylicMarkup(const Settings &settings) {
    wchar_t color[8]{};
    std::swprintf(color, std::size(color), L"#%06X", settings.tintColor);
    return L"<AcrylicBrush BackgroundSource=\"Backdrop\" TintColor=\"" + std::wstring(color) +
           L"\" TintOpacity=\"" + std::to_wstring(settings.tintOpacity) + L"\" FallbackColor=\"" + color +
           L"\"/>";
}

} // namespace glass
