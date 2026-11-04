#pragma once

#include "WindowPolicy.h"
#include <memory>
#include <windows.h>

namespace glass::window {

struct DesktopOptions {
    bool operator==(const DesktopOptions&) const = default;
    MaximizeMode mode = MaximizeMode::AboveDock;
    double gap = 8;
};

RECT MaximizeArea(const RECT& monitor, const RECT& work, const RECT& dock, const DesktopOptions& options,
                  UINT dpi);
bool ShouldCoverDock(HWND foreground, HMONITOR monitor, MaximizeMode mode);

class DesktopLayout {
public:
    DesktopLayout();
    ~DesktopLayout();
    DesktopLayout(const DesktopLayout&) = delete;
    DesktopLayout& operator=(const DesktopLayout&) = delete;
    HRESULT Start(const DesktopOptions& options);
    HRESULT Stop();

private:
    struct State;
    std::unique_ptr<State> m_state;
};

} // namespace glass::window
