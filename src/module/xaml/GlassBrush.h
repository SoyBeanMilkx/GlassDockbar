#pragma once

#include "material/GlassStyle.h"

#include <Settings.h>
#include <string>

namespace glass {

std::wstring AcrylicMarkup(const Settings &settings);
std::wstring GlassTintMarkup(const material::GlassStyle &style);

} // namespace glass
