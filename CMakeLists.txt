cmake_minimum_required(VERSION 3.24)
project(GlassDockbar VERSION 0.1.0 LANGUAGES C CXX)

if(NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "GlassDockbar requires 64-bit Windows")
endif()
enable_language(RC)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(project_options INTERFACE)
target_include_directories(project_options INTERFACE include src)
target_compile_definitions(project_options INTERFACE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0A00)
if(MSVC)
    target_compile_options(project_options INTERFACE /W4 /utf-8 /permissive-)
else()
    target_compile_options(project_options INTERFACE -Wall -Wextra -Wpedantic)
    target_link_options(project_options INTERFACE -static-libgcc -static-libstdc++ -static)
endif()
if(MINGW AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    target_compile_options(project_options INTERFACE -mcrtdll=ucrt)
    target_link_options(project_options INTERFACE -mcrtdll=ucrt)
endif()

add_library(minhook STATIC
    src/utils/minhook/buffer.c
    src/utils/minhook/hook.c
    src/utils/minhook/trampoline.c
    src/utils/minhook/hde/hde64.c
)
target_include_directories(minhook PUBLIC src/utils)
if(MINGW AND CMAKE_C_COMPILER_ID STREQUAL "GNU")
    target_compile_options(minhook PRIVATE -mcrtdll=ucrt)
endif()

add_library(glass_utils STATIC
    src/utils/FileHash.cpp
    src/utils/AppContainer.cpp
    src/utils/Logging.cpp
    src/utils/Pipe.cpp
    src/window/PopupAnchor.cpp
)
target_link_libraries(glass_utils PUBLIC project_options PRIVATE advapi32)

add_executable(CompileShader CompileShader.cpp)
target_link_libraries(CompileShader PRIVATE project_options d3dcompiler)
if(MINGW)
    target_link_options(CompileShader PRIVATE -municode)
endif()
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated")
function(compile_shader source entry profile name)
    set(output "${CMAKE_CURRENT_BINARY_DIR}/generated/${name}.h")
    add_custom_command(OUTPUT "${output}"
        COMMAND CompileShader "${CMAKE_CURRENT_SOURCE_DIR}/src/material/shaders/${source}"
            ${entry} ${profile} ${name} "${output}"
        DEPENDS CompileShader "src/material/shaders/${source}" src/material/shaders/GlassMath.hlsli
        VERBATIM)
    set(GLASS_SHADERS ${GLASS_SHADERS} "${output}" PARENT_SCOPE)
endfunction()
compile_shader(Glass.hlsl Fullscreen vs_5_0 FullscreenShader)
compile_shader(Glass.hlsl Glass ps_5_0 GlassShader)
compile_shader(Glass.hlsl Downsample ps_5_0 DownsampleShader)
compile_shader(Glass.hlsl Blur ps_5_0 BlurShader)
compile_shader(Backdrop.hlsl VS vs_5_0 BackdropVertexShader)
compile_shader(Backdrop.hlsl PS ps_5_0 BackdropPixelShader)
add_custom_target(glass_shaders DEPENDS ${GLASS_SHADERS})
configure_file(src/material/shaders/LICENSE.txt LiquidGlass.LICENSE.txt COPYONLY)
add_library(glass_material STATIC
    src/material/Appearance.cpp
    src/material/d3d11/Texture.cpp
    src/material/d3d11/SwapChain.cpp
    src/material/d3d11/GlassRenderer.cpp
)
target_include_directories(glass_material PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
add_dependencies(glass_material glass_shaders)
target_link_libraries(glass_material PUBLIC project_options d3d11 PRIVATE dxgi)

add_library(glass_desktop STATIC
    src/material/win32/WindowCapture.cpp
    src/material/win32/CaptureChannel.cpp
    src/material/win32/RemoteBackdrop.cpp
    src/material/win32/DesktopBackdrop.cpp
    src/material/win32/LiveSurface.cpp
    src/material/win32/SurfaceVisibility.cpp
    src/material/win32/WindowSurface.cpp
)
target_include_directories(glass_desktop PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
add_dependencies(glass_desktop glass_shaders)
target_link_libraries(glass_desktop PUBLIC glass_material glass_utils PRIVATE dxgi dwmapi runtimeobject gdi32 dcomp)

add_library(GlassMenuHook SHARED
    src/module/shell/MenuEntry.cpp
    src/module/shell/ContextMenus.cpp
    src/module/winui/Diagnostics.cpp
    src/module/winui/Element.cpp
    src/module/winui/MaterialSurface.cpp
    src/module/winui/SurfaceFrame.cpp
    src/module/winui/BackdropOverride.cpp
    src/module/winui/DrawingSurface.cpp
    src/module/winui/CompositionBrush.cpp
    src/module/winui/PresentationGate.cpp
)
set_target_properties(GlassMenuHook PROPERTIES PREFIX "" OUTPUT_NAME "GlassMenu.Hook")
target_link_libraries(GlassMenuHook PRIVATE glass_desktop comctl32 ole32 oleaut32 uuid runtimeobject)

add_library(GlassExplorerHook SHARED
    src/window/WindowFrame.cpp
    src/module/explorer/Entry.cpp
    src/module/explorer/ExplorerWindow.cpp
    src/module/explorer/UiMetrics.cpp
    src/module/explorer/AlphaText.cpp
    src/module/explorer/ScrollBarPaint.cpp
    src/module/explorer/NativeBackground.cpp
    src/module/explorer/NativeIsland.cpp
    src/module/explorer/XamlBackground.cpp
    src/module/explorer/XamlStyleRules.cpp
    src/module/explorer/XamlConnection.cpp
    src/module/winui/Diagnostics.cpp
    src/module/hooks/HookManager.cpp
)
set_target_properties(GlassExplorerHook PROPERTIES PREFIX "" OUTPUT_NAME "GlassExplorer.Hook")
target_link_libraries(GlassExplorerHook PRIVATE glass_desktop glass_utils minhook comctl32 ole32 oleaut32 uuid uxtheme)
add_library(glass_explorer_service STATIC src/app/ExplorerService.cpp src/app/ExplorerMonitor.cpp
    src/app/ModuleFile.cpp)
target_link_libraries(glass_explorer_service PUBLIC glass_utils)
add_executable(GlassExplorer src/app/ExplorerMain.cpp src/AppSettings.cpp)
target_link_libraries(GlassExplorer PRIVATE glass_explorer_service)
add_dependencies(GlassExplorer GlassExplorerHook)
if(MINGW)
    target_link_options(GlassExplorer PRIVATE -municode)
endif()

add_executable(GlassPreview WIN32 EXCLUDE_FROM_ALL src/preview/main.cpp)
target_link_libraries(GlassPreview PRIVATE glass_material d3dcompiler dxgi)
if(MINGW)
    target_link_options(GlassPreview PRIVATE -municode)
endif()

add_executable(GlassDockbar WIN32
    src/main.cpp
    src/app/gui/SettingsWindow.cpp
    src/app/gui/EffectController.cpp
    src/app/gui/Settings.rc
    src/app/ExplorerSession.cpp
    src/app/ModuleLoader.cpp
    src/AppSettings.cpp
    src/app/ShellMonitor.cpp
    src/app/ShellLifecycle.cpp
    src/app/MenuSession.cpp
    src/material/win32/CaptureService.cpp
)
add_library(glass_window STATIC
    src/window/DesktopLayout.cpp
    src/window/WindowPolicy.cpp
    src/window/MaximizedLayout.cpp
)
target_link_libraries(glass_window PUBLIC glass_utils PRIVATE dwmapi)
target_include_directories(GlassDockbar PRIVATE src/app/gui)
target_link_libraries(GlassDockbar PRIVATE glass_window glass_desktop glass_explorer_service ole32 uuid
    comctl32 comdlg32 shell32)
if(MSVC)
    target_sources(GlassDockbar PRIVATE src/app/gui/Settings.manifest)
else()
    set_source_files_properties(src/app/gui/Settings.rc PROPERTIES COMPILE_DEFINITIONS GLASS_EMBED_MANIFEST)
endif()
add_executable(GlassDesktopChecks EXCLUDE_FROM_ALL src/preview/DesktopChecks.cpp)
target_link_libraries(GlassDesktopChecks PRIVATE glass_window dwmapi)
add_executable(GlassDesktopTrace EXCLUDE_FROM_ALL src/preview/DesktopTrace.cpp)
target_link_libraries(GlassDesktopTrace PRIVATE glass_window)
if(MINGW)
    target_link_options(GlassDockbar PRIVATE -municode)
endif()

add_library(glass_taskbar STATIC
    src/module/xaml/DiagnosticsSession.cpp
    src/module/xaml/DiagnosticsGuard.cpp
    src/module/xaml/DiagnosticsLifetime.cpp
    src/module/xaml/VisualTreeWatcher.cpp
    src/module/xaml/UiDispatcher.cpp
    src/module/xaml/XamlValue.cpp
    src/module/xaml/GridLayout.cpp
    src/module/xaml/SizeObserver.cpp
    src/module/xaml/PositionObserver.cpp
    src/module/xaml/ContentScale.cpp
    src/module/xaml/PanelChild.cpp
    src/module/xaml/PropertyObserver.cpp
    src/module/xaml/ClickObserver.cpp
    src/module/xaml/Automation.cpp
    src/module/xaml/CompositionVisual.cpp
    src/module/xaml/MaterialSurface.cpp
    src/module/xaml/PopupGlass.cpp
    src/module/xaml/XamlHost.cpp
    src/module/xaml/WebViewStyle.cpp
    src/module/shell/QuickSettings.cpp
    src/module/shell/NotificationCenter.cpp
    src/module/shell/StartMenu.cpp
    src/module/shell/SearchPanel.cpp
    src/module/elements/Element.cpp
    src/module/elements/ElementRegistry.cpp
    src/module/elements/PropertyStore.cpp
    src/module/elements/ElementTree.cpp
    src/module/taskbar/TaskbarInstance.cpp
    src/module/taskbar/DockLayout.cpp
    src/module/taskbar/DockGroup.cpp
    src/module/taskbar/DockSurface.cpp
    src/module/taskbar/OverflowSurface.cpp
    src/module/taskbar/TaskbarPosition.cpp
    src/module/taskbar/TrayLayout.cpp
    src/module/taskbar/WeatherWidget.cpp
    src/module/xaml/GlassBrush.cpp
    src/module/hooks/HookManager.cpp
)
target_link_libraries(glass_taskbar PUBLIC glass_utils glass_desktop minhook ole32 oleaut32 runtimeobject uuid comctl32 dwmapi)

add_executable(GlassPositionChecks EXCLUDE_FROM_ALL src/preview/PositionChecks.cpp)
target_link_libraries(GlassPositionChecks PRIVATE glass_taskbar)

add_library(GlassDockbarHook SHARED
    src/module/DllMain.cpp
    src/module/Module.cpp
    src/module/Exports.def
    src/module/xaml/DiagnosticsTap.cpp
)
set_target_properties(GlassDockbarHook PROPERTIES PREFIX "" OUTPUT_NAME "GlassDockbar.Hook")
target_link_libraries(GlassDockbarHook PRIVATE glass_taskbar)

add_executable(GlassChecks EXCLUDE_FROM_ALL src/preview/Checks.cpp src/preview/AppearanceChecks.cpp
    src/AppSettings.cpp)

add_executable(GlassHostChecks EXCLUDE_FROM_ALL
    src/preview/HostChecks.cpp src/app/ModuleLoader.cpp)
target_link_libraries(GlassHostChecks PRIVATE glass_explorer_service ole32)

add_executable(GlassGuiChecks EXCLUDE_FROM_ALL src/preview/GuiChecks.cpp
    src/app/gui/EffectController.cpp src/app/ExplorerSession.cpp)
target_link_libraries(GlassGuiChecks PRIVATE glass_utils)
target_include_directories(GlassChecks PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated" src/preview)
target_link_libraries(GlassChecks PRIVATE glass_taskbar)
if(MSVC)
    target_sources(GlassChecks PRIVATE src/preview/Checks.manifest)
else()
    target_sources(GlassChecks PRIVATE src/preview/Checks.rc)
endif()
add_executable(GlassCaptureChecks EXCLUDE_FROM_ALL
    src/preview/CaptureChecks.cpp
    src/material/win32/CaptureService.cpp
)
target_link_libraries(GlassCaptureChecks PRIVATE glass_desktop minhook psapi)
add_dependencies(GlassDockbar GlassDockbarHook GlassExplorerHook GlassMenuHook)

set(embedded_modules_rc "${CMAKE_CURRENT_BINARY_DIR}/generated/EmbeddedModules-$<CONFIG>.rc")
file(GENERATE OUTPUT "${embedded_modules_rc}.in" CONTENT
"#include <windows.h>
#include \"app/BundleResources.h\"
IDR_DOCK_MODULE RCDATA \"$<TARGET_FILE:GlassDockbarHook>\"
IDR_EXPLORER_MODULE RCDATA \"$<TARGET_FILE:GlassExplorerHook>\"
IDR_MENU_MODULE RCDATA \"$<TARGET_FILE:GlassMenuHook>\"
IDR_MINHOOK_LICENSE RCDATA \"${CMAKE_CURRENT_SOURCE_DIR}/src/utils/minhook/LICENSE.txt\"
IDR_GLASS_LICENSE RCDATA \"${CMAKE_CURRENT_SOURCE_DIR}/src/material/shaders/LICENSE.txt\"
")
add_custom_command(OUTPUT "${embedded_modules_rc}"
    COMMAND "${CMAKE_COMMAND}" -E copy "${embedded_modules_rc}.in" "${embedded_modules_rc}"
    DEPENDS "${embedded_modules_rc}.in" GlassDockbarHook GlassExplorerHook GlassMenuHook
        src/app/BundleResources.h src/utils/minhook/LICENSE.txt src/material/shaders/LICENSE.txt
    VERBATIM)
target_sources(GlassDockbar PRIVATE "${embedded_modules_rc}")
add_custom_command(TARGET GlassDockbar POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:GlassDockbar>/dist"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:GlassDockbar>"
        "$<TARGET_FILE_DIR:GlassDockbar>/dist/GlassDockbar.exe"
    VERBATIM)
install(TARGETS GlassDockbar RUNTIME DESTINATION .)
add_custom_target(GlassPackageChecks
    COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File
        "${CMAKE_CURRENT_SOURCE_DIR}/src/preview/PackageChecks.ps1"
        -BuildDirectory "$<TARGET_FILE_DIR:GlassDockbar>"
    DEPENDS GlassDockbar
    USES_TERMINAL
    VERBATIM)
configure_file(src/utils/minhook/LICENSE.txt MinHook.LICENSE.txt COPYONLY)
