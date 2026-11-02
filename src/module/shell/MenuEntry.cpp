#include "ContextMenus.h"
#include "material/Appearance.h"
#include "module/winui/Diagnostics.h"
#include "utils/Logging.h"
#include "utils/GlassMessage.h"
#include <MenuProtocol.h>

extern "C" __declspec(dllexport) LRESULT CALLBACK MenuHook(int code, WPARAM wParam, LPARAM lParam) {
    if (code == HC_ACTION) {
        auto* call = reinterpret_cast<CWPSTRUCT*>(lParam);
        glass::GlassSettings settings;
        if (call->message == glass::menu::ControlMessage() && call->wParam == 1 &&
            glass::ReadGlassPayload(call->lParam, settings)) {
            HMODULE module = nullptr;
            GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                               reinterpret_cast<LPCWSTR>(&MenuHook), &module);
            try {
                glass::material::ConfigureGlass(settings);
                glass::Log(L"Desktop context menus attached",
                           glass::menu::Configure(call->hwnd, module, true));
            } catch (...) {
                glass::Log(L"Context menu attachment failed", E_FAIL);
            }
        }
    }
    return CallNextHookEx(nullptr, code, wParam, lParam);
}

extern "C" __declspec(dllexport) HRESULT WINAPI DllGetClassObject(REFCLSID clsid, REFIID id, void** value) {
    return glass::winui::ClassObject(clsid, id, value);
}
extern "C" __declspec(dllexport) HRESULT WINAPI DllCanUnloadNow() {
    return S_FALSE;
}
BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, void*) {
    if (reason == DLL_PROCESS_ATTACH)
        DisableThreadLibraryCalls(module);
    return TRUE;
}
