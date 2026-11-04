#pragma once

#define IDR_DOCK_MODULE 301
#define IDR_EXPLORER_MODULE 302
#define IDR_MENU_MODULE 303
#define IDR_MINHOOK_LICENSE 304
#define IDR_MATERIAL_COLORS_LICENSE 305

#ifdef __cplusplus
#include <ExplorerProtocol.h>
namespace glass {

inline constexpr wchar_t DockModuleName[] = L"glassDockbar.dll";
inline constexpr auto& ExplorerModuleName = explorer::ModuleName;
inline constexpr wchar_t MenuModuleName[] = L"glassMenu.dll";

struct BundledModule {
    const wchar_t* name;
    int resource;
};
inline constexpr BundledModule BundledModules[] = {
    {DockModuleName, IDR_DOCK_MODULE},
    {ExplorerModuleName, IDR_EXPLORER_MODULE},
    {MenuModuleName, IDR_MENU_MODULE},
};

}
#endif
