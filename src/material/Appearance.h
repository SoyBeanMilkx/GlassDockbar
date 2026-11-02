#pragma once

#include "GlassStyle.h"
#include <GlassSettings.h>

namespace glass::material {

bool ConfigureGlass(const GlassSettings& settings);
GlassStyle ResolveGlassStyle(GlassStyle style);

}
