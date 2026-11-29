#pragma once

#include "BackdropFrame.h"
#include "material/GlassStyle.h"
#include "material/GlassSurface.h"
#include <string>

namespace glass::material::d3d11 {

// Owns its context state; use a dedicated device, or serialize with the owning render thread.
class GlassRenderer {
public:
    GlassRenderer() = default;
    ~GlassRenderer() {
        Reset();
    }
    GlassRenderer(const GlassRenderer&) = delete;
    GlassRenderer& operator=(const GlassRenderer&) = delete;
    HRESULT Initialize(ID3D11Device* device);
    HRESULT Render(const BackdropFrame& frame, const GlassSurface& surface, const GlassStyle& style,
                   ID3D11RenderTargetView* output, UINT width, UINT height);
    void Reset();
    void DiscardCache();
    const std::string& Error() const {
        return m_error;
    }
    unsigned BlurPasses() const {
        return m_blurPasses;
    }

private:
    struct BlurCache {
        Texture texture;
        ComPtr<ID3D11ShaderResourceView> source;
        std::uint64_t revision = 0;
        float radius = -1;
    };
    HRESULT Prepare(const BackdropFrame& frame, float radius, BlurCache& cache);
    void Draw(ID3D11PixelShader* shader, ID3D11RenderTargetView* target, UINT width, UINT height,
              ID3D11ShaderResourceView* source, ID3D11ShaderResourceView* region = nullptr,
              ID3D11ShaderResourceView* original = nullptr);
    ComPtr<ID3D11Device> m_device;
    ComPtr<ID3D11DeviceContext> m_context;
    ComPtr<ID3D11VertexShader> m_vertex;
    ComPtr<ID3D11PixelShader> m_glass;
    ComPtr<ID3D11PixelShader> m_downsample;
    ComPtr<ID3D11PixelShader> m_blur;
    ComPtr<ID3D11SamplerState> m_sampler;
    ComPtr<ID3D11RasterizerState> m_rasterizer;
    ComPtr<ID3D11Buffer> m_constants;
    BlurCache m_baseBlur;
    BlurCache m_regionBlur;
    Texture m_scratch;
    UINT m_width = 0;
    UINT m_height = 0;
    unsigned m_blurPasses = 0;
    std::string m_error;
};

}
