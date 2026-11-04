#pragma once

#include <CornerSettings.h>
#include <GlassSettings.h>
#include <vector>
#include <windows.h>

namespace glass {
std::vector<HWND> ExplorerWindows();
HRESULT WatchExplorer(HMODULE module, HOOKPROC hook, HANDLE stop, const GlassSettings& glass,
                      const CornerSettings& corners);
}
