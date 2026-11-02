#include "XamlBackground.h"
#include "module/winui/Diagnostics.h"
#include <ExplorerProtocol.h>

namespace glass::explorer {
void ConnectXaml(HMODULE module) {
    winui::Connect(module, TapClsid, CreateXamlWatcher);
}
void DisconnectXaml() {
    ClearXamlBackground();
    winui::Disconnect();
}
}
extern "C" __declspec(dllexport) HRESULT WINAPI DllGetClassObject(REFCLSID clsid, REFIID id, void** value) {
    return glass::winui::ClassObject(clsid, id, value);
}
extern "C" __declspec(dllexport) HRESULT WINAPI DllCanUnloadNow() {
    return S_FALSE;
}
