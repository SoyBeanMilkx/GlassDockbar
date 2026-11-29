#pragma once

#include "material/GlassStyle.h"
#include "material/GlassSurface.h"
#include <cstdint>
#include <d3d11.h>
#include <functional>
#include <memory>
#include <optional>
#include <unknwn.h>
#include <windows.h>

namespace glass::material::win32 {

struct ScreenPoint {
    LONG x = 0, y = 0;
    bool operator==(const ScreenPoint&) const = default;
};

struct SamplingArea {
    double x = 0, y = 0, width = 0, height = 0;
    bool operator==(const SamplingArea&) const = default;
};

struct SurfacePlacement {
    HWND window = nullptr;
    double x = 0, y = 0, width = 0, height = 0, radius = 0;
    BlurRegion blurRegion{};
    std::optional<ScreenPoint> canvasOrigin{};
    std::optional<SamplingArea> samplingArea{};
    bool matchDisplayRate = false;
    // Edge filtering uses physical pixels independently of layout DPI.
    float edgeInset = 0, edgeSoftness = 1;
    bool opaque = false;
    bool operator==(const SurfacePlacement&) const = default;
};

class LiveSurface {
public:
    class Output {
    public:
        virtual ~Output() = default;
        virtual HRESULT Initialize(ID3D11Device* device) = 0;
        virtual HRESULT Submit(ID3D11Texture2D* texture, UINT width, UINT height) = 0;
    };
    struct Statistics {
        std::uint64_t frames = 0, updates = 0, cpuMicros = 0;
        std::uint64_t firstFrameMicros = 0, submitMicros = 0, presentMicros = 0, geometryUpdates = 0;
        std::uint64_t bufferResizes = 0, backdropResizes = 0;
        std::uint64_t pendingUpdates = 0;
        unsigned captures = 0;
    };
    LiveSurface();
    ~LiveSurface();
    LiveSurface(const LiveSurface&) = delete;
    LiveSurface& operator=(const LiveSurface&) = delete;
    HRESULT Start(const SurfacePlacement& placement, const GlassStyle& style,
                  std::function<void(HRESULT)> changed, std::shared_ptr<Output> output = {});
    HRESULT Update(const SurfacePlacement& placement, const GlassStyle& style);
    IUnknown* SwapChain() const;
    HRESULT Status() const;
    Statistics Stats() const;
    void Stop();

private:
    struct State;
    std::unique_ptr<State> m_state;
};

} // namespace glass::material::win32
