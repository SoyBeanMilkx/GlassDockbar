#pragma once
#include "material/d3d11/GlassRenderer.h"
#include <array>

namespace glass::gui::preview {

struct PreviewRegion {
    RECT bounds{};
    float radius = 0;
    material::GlassStyle style;
    material::BlurRegion blurRegion;
    bool operator==(const PreviewRegion& other) const {
        return EqualRect(&bounds, &other.bounds) && radius == other.radius && style == other.style &&
               blurRegion == other.blurRegion;
    }
};

// Renders the local sample image with the same material shader used by the desktop effects.
// GPU work and readback occur only when the background, geometry or material changes.
class PreviewMaterial {
public:
    HRESULT Render(HDC background, int width, int height, const std::array<PreviewRegion, 4>& regions);
    void Draw(HDC target, size_t index, float opacity) const;
    unsigned RenderPasses() const {
        return m_passes;
    }
    void InvalidateBackground() {
        m_backgroundDirty = true;
        m_requestedWidth = 0;
    }

private:
    struct Bitmap {
        HDC dc = nullptr;
        HBITMAP bitmap = nullptr;
        HGDIOBJ original = nullptr;
        DWORD* pixels = nullptr;
        int width = 0, height = 0;
        Bitmap() = default;
        Bitmap(const Bitmap&) = delete;
        Bitmap& operator=(const Bitmap&) = delete;
        ~Bitmap();
        HRESULT Resize(int w, int h);
    };
    struct Layer {
        material::d3d11::Texture output;
        material::d3d11::ComPtr<ID3D11Texture2D> readback;
        Bitmap image;
        PreviewRegion region;
        bool valid = false;
    };
    void ResetDevice();
    HRESULT Initialize();
    HRESULT RenderLayer(Layer& layer, const PreviewRegion& region);
    material::d3d11::ComPtr<ID3D11Device> m_device;
    material::d3d11::ComPtr<ID3D11DeviceContext> m_context;
    material::d3d11::GlassRenderer m_renderer;
    material::d3d11::Texture m_source;
    Bitmap m_background;
    std::array<Layer, 4> m_layers;
    std::array<PreviewRegion, 4> m_requested{};
    std::uint64_t m_revision = 0;
    unsigned m_passes = 0;
    HRESULT m_status = E_PENDING;
    int m_requestedWidth = 0, m_requestedHeight = 0;
    bool m_backgroundDirty = true;
};
} // namespace glass::gui::preview
