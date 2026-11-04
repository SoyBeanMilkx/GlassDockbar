#include "XamlBackground.h"
#include "module/winui/Diagnostics.h"

namespace glass::explorer {
HRESULT ConnectXaml(HMODULE module) {
    return winui::Connect(module, CreateXamlWatcher);
}
void DisconnectXaml() {
    ClearXamlBackground();
    winui::Disconnect(CreateXamlWatcher);
}
}
extern "C" __declspec(dllexport) HRESULT WINAPI DllGetClassObject(REFCLSID clsid, REFIID id, void** value) {
    return glass::winui::ClassObject(clsid, id, value);
}
extern "C" __declspec(dllexport) HRESULT WINAPI DllCanUnloadNow() {
    return S_FALSE;
}
