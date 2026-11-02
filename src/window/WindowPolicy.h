#pragma once

#include <optional>
#include <windows.h>

namespace glass::window {

enum class MaximizeMode { CoverDock, OverlayDock, AboveDock };
enum class WindowRole { Application, Desktop, Transient };
enum class LayerPlacement { Native, Topmost, Behind };

struct LayerTarget {
    LayerPlacement placement = LayerPlacement::Native;
    HWND window = nullptr;
    DWORD thread = 0;
    bool operator==(const LayerTarget&) const = default;
};

WindowRole ClassifyWindow(HWND window);
bool IsFullscreen(HWND window, const RECT& monitor);
LayerTarget ResolveDockLayer(HWND foreground, HMONITOR monitor, MaximizeMode mode);

class WindowLayer {
public:
    HRESULT Apply(HWND window, const LayerTarget& target);

private:
    HWND m_window = nullptr;
    std::optional<LayerTarget> m_target;
};

}
