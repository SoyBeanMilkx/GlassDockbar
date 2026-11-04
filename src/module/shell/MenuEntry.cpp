#include "ContextMenus.h"
#include "material/Appearance.h"
#include "utils/GlassMessage.h"
#include "utils/Logging.h"
#include <MenuProtocol.h>

extern "C" __declspec(dllexport) LRESULT CALLBACK MenuHook(int code, WPARAM wParam, LPARAM lParam) {
    if (code == HC_ACTION) {
        auto* call = reinterpret_cast<CWPSTRUCT*>(lParam);
        glass::CornerSettings corners;
        if (call->message == glass::CornerMessage() && glass::ReadCornerPayload(call->lParam, corners))
            glass::material::ConfigureCorners(corners);
        glass::GlassSettings settings;
        if (call->message == glass::menu::ControlMessage() &&
            glass::ReadGlassCommand(call->wParam, call->lParam, 1, settings)) {
            HMODULE module = nullptr;
            GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                               reinterpret_cast<LPCWSTR>(&MenuHook), &module);
            try {
                glass::material::ConfigureComponentGlass(glass::GlassComponent::Menu, settings);
                glass::Log(L"Desktop context menus attached",
                           glass::menu::Configure(call->hwnd, module, true));
            } catch (...) {
                glass::Log(L"Context menu attachment failed", E_FAIL);
            }
        }
    }
    return CallNextHookEx(nullptr, code, wParam, lParam);
}

BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, void*) {
    if (reason == DLL_PROCESS_ATTACH)
        DisableThreadLibraryCalls(module);
    return TRUE;
}
