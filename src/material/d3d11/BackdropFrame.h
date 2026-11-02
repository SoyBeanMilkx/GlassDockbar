#pragma once

#include "Texture.h"
#include <cstdint>

namespace glass::material::d3d11 {

// Input is an opaque, sRGB-encoded BGRA8 texture, without the material or its foreground.
struct BackdropFrame {
    ComPtr<ID3D11ShaderResourceView> view;
    std::uint64_t revision = 0;
    float originX = 0;
    float originY = 0;
};

}
