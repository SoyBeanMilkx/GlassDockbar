#pragma once

#include <windows.h>
#include <xamlom.h>

namespace glass::explorer {
void ConnectXaml(HMODULE module);
void DisconnectXaml();
void UpdateXamlBackground(bool enabled);
void ClearXamlBackground();
void InspectXamlBackground();
IVisualTreeServiceCallback2* CreateXamlWatcher(IVisualTreeService2* tree);
}
