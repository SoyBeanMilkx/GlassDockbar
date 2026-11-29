cmake_minimum_required(VERSION 3.24)
project(GlassDockbar VERSION 0.1.0 LANGUAGES C CXX)

if(NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "GlassDockbar requires 64-bit Windows")
endif()
enable_language(RC)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(GLASS_REVISION "unknown")
find_package(Git QUIET)
if(GIT_FOUND)
    execute_process(COMMAND "${GIT_EXECUTABLE}" rev-parse --short=12 HEAD
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        OUTPUT_VARIABLE revision OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    if(revision)
        set(GLASS_REVISION "${revision}")
        execute_process(COMMAND "${GIT_EXECUTABLE}" diff --quiet HEAD
            WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" RESULT_VARIABLE modified ERROR_QUIET)
        if(modified)
            string(APPEND GLASS_REVISION "-modified")
        endif()
    endif()
endif()
configure_file(src/diag/BuildInfo.h.in generated/BuildInfo.h @ONLY)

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
    # Build time must not change module identity when the code is unchanged.
    target_link_options(project_options INTERFACE "LINKER:--no-insert-timestamp")
    target_link_options(project_options INTERFACE
        "$<$<OR:$<CONFIG:Release>,$<CONFIG:MinSizeRel>>:LINKER:--strip-all>")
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
    src/utils/ComTimeout.cpp
    src/utils/Compression.cpp
    src/utils/FileHash.cpp
    src/utils/AppContainer.cpp
    src/utils/Error.cpp
    src/diag/Channel.cpp
    src/diag/Control.cpp
    src/diag/Format.cpp
    src/diag/Log.cpp
    src/diag/LogStore.cpp
    src/utils/Pipe.cpp
    src/utils/Paths.cpp
    src/window/PopupAnchor.cpp
)
target_link_libraries(glass_utils PUBLIC project_options PRIVATE advapi32 cabinet ole32)
target_include_directories(glass_utils PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")

add_library(glass_diag_service STATIC
    src/app/diag/Service.cpp
    src/app/diag/Environment.cpp
    src/app/diag/Report.cpp
)
target_link_libraries(glass_diag_service PUBLIC glass_utils PRIVATE dxgi version)
target_include_directories(glass_diag_service PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")

add_executable(PackModule PackModule.cpp)
target_link_libraries(PackModule PRIVATE glass_utils)
if(MINGW)
    target_link_options(PackModule PRIVATE -municode)
endif()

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
    src/module/menu/Entry.cpp
    src/module/menu/ContextMenus.cpp
    src/module/menu/ModernMenu.cpp
    src/module/menu/ClassicMenu.cpp
    src/module/menu/MenuBrush.cpp
    src/module/menu/ClassicPaint.cpp
    src/module/menu/ClassicPresentation.cpp
    src/module/winui/DiagnosticsClient.cpp
    src/module/winui/Element.cpp
    src/module/winui/MaterialSurface.cpp
    src/module/winui/SurfaceFrame.cpp
    src/module/winui/BackdropOverride.cpp
    src/module/winui/DrawingSurface.cpp
    src/module/winui/CompositionBrush.cpp
    src/module/winui/PresentationGate.cpp
)
set_target_properties(GlassMenuHook PROPERTIES PREFIX "" OUTPUT_NAME "glassMenu")
target_link_libraries(GlassMenuHook PRIVATE glass_desktop comctl32 ole32 oleaut32 uuid runtimeobject uxtheme)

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
set_target_properties(GlassExplorerHook PROPERTIES PREFIX "" OUTPUT_NAME "glassExplorer")
target_link_libraries(GlassExplorerHook PRIVATE glass_desktop glass_utils minhook comctl32 ole32 oleaut32 uuid uxtheme)
add_library(glass_explorer_service STATIC src/app/ExplorerService.cpp src/app/ExplorerMonitor.cpp
    src/app/ModuleFile.cpp src/app/ModuleUpdate.cpp src/app/LoadedModules.cpp src/app/ShellHosts.cpp)
target_link_libraries(glass_explorer_service PUBLIC glass_utils glass_diag_service PRIVATE rstrtmgr)
add_executable(GlassExplorer src/app/ExplorerMain.cpp src/AppSettings.cpp)
target_link_libraries(GlassExplorer PRIVATE glass_explorer_service)
add_dependencies(GlassExplorer GlassExplorerHook)
if(MINGW)
    target_link_options(GlassExplorer PRIVATE -municode)
endif()

set(material_colors_root "${CMAKE_CURRENT_SOURCE_DIR}/src/utils/material")
add_library(material_colors STATIC
    ${material_colors_root}/cpp/cam/cam.cc
    ${material_colors_root}/cpp/cam/hct.cc
    ${material_colors_root}/cpp/cam/hct_solver.cc
    ${material_colors_root}/cpp/cam/viewing_conditions.cc
    ${material_colors_root}/cpp/quantize/celebi.cc
    ${material_colors_root}/cpp/quantize/lab.cc
    ${material_colors_root}/cpp/quantize/wsmeans.cc
    ${material_colors_root}/cpp/quantize/wu.cc
    ${material_colors_root}/cpp/score/score.cc
    ${material_colors_root}/cpp/utils/utils.cc
)
target_include_directories(material_colors SYSTEM PUBLIC "${material_colors_root}")
if(MINGW)
    target_compile_options(material_colors PRIVATE -mcrtdll=ucrt)
endif()

add_library(glass_gui STATIC
    src/app/gui/AppIcon.cpp
    src/app/gui/TitleBar.cpp
    src/app/gui/settings/SettingsView.cpp
    src/app/gui/settings/SettingsPages.cpp
    src/app/gui/settings/SettingsDraft.cpp
    src/app/gui/settings/SettingsForm.cpp
    src/app/gui/theme/SettingsTheme.cpp
    src/app/gui/theme/ThemePalette.cpp
    src/app/gui/theme/WallpaperTheme.cpp
    src/app/gui/theme/TextRenderer.cpp
    src/app/gui/dialogs/ModalDialog.cpp
    src/app/gui/dialogs/ColorDialog.cpp
    src/app/gui/dialogs/LicenseDialog.cpp
    src/app/gui/controls/ColorSpectrum.cpp
    src/app/gui/controls/Label.cpp
    src/app/gui/controls/Control.cpp
    src/app/gui/controls/FrameClock.cpp
    src/app/gui/controls/SwitchButton.cpp
    src/app/gui/controls/Slider.cpp
    src/app/gui/controls/ScrollBar.cpp
    src/app/gui/controls/ActionButton.cpp
    src/app/gui/controls/LinkButton.cpp
    src/app/gui/controls/NavigationItem.cpp
    src/app/gui/controls/PageTransition.cpp
    src/app/gui/controls/ComboBox.cpp
    src/app/gui/controls/ComboPopup.cpp
    src/app/gui/controls/ScrollPanel.cpp
    src/app/gui/preview/GlassPreview.cpp
    src/app/gui/preview/PreviewMaterial.cpp
    src/app/gui/preview/PreviewBackground.cpp
    src/app/gui/preview/PreviewScene.cpp
    src/app/gui/preview/PreviewWidgets.cpp
)
target_include_directories(glass_gui PUBLIC src/app/gui)
target_link_libraries(glass_gui PUBLIC glass_material PRIVATE comctl32 gdiplus uxtheme msimg32 dwrite
    dwmapi windowscodecs ole32 uuid material_colors)
add_executable(GlassDockbar WIN32
    src/main.cpp
    src/app/gui/settings/SettingsWindow.cpp
    src/app/gui/settings/EffectController.cpp src/app/EffectProcess.cpp
    src/app/Startup.cpp
    src/app/gui/Settings.rc
    src/app/ExplorerSession.cpp
    src/app/ModuleLoader.cpp
    src/AppSettings.cpp
    src/app/ControllerStop.cpp
    src/app/ShellMonitor.cpp
    src/app/ShellLifecycle.cpp
    src/app/MenuSession.cpp
)
add_library(glass_capture_service STATIC
    src/material/win32/CaptureService.cpp
    src/material/win32/SharedFrame.cpp
)
target_link_libraries(glass_capture_service PUBLIC glass_desktop)
add_library(glass_window STATIC
    src/window/DesktopLayout.cpp
    src/window/WindowPolicy.cpp
    src/window/MaximizedLayout.cpp
)
target_link_libraries(glass_window PUBLIC glass_utils PRIVATE dwmapi)
target_include_directories(GlassDockbar PRIVATE src/app/gui)
target_link_libraries(GlassDockbar PRIVATE glass_gui glass_window glass_capture_service glass_explorer_service
    advapi32 ole32 uuid comctl32 shell32 dwmapi)
set_source_files_properties(src/app/gui/Settings.rc PROPERTIES
    OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/app/gui/assets/GlassDockbar.ico;${CMAKE_CURRENT_SOURCE_DIR}/src/utils/minhook/LICENSE.txt;${material_colors_root}/LICENSE")
if(MSVC)
    target_sources(GlassDockbar PRIVATE src/app/gui/Settings.manifest)
else()
    set_source_files_properties(src/app/gui/Settings.rc PROPERTIES COMPILE_DEFINITIONS GLASS_EMBED_MANIFEST)
endif()
if(MINGW)
    target_link_options(GlassDockbar PRIVATE -municode)
endif()

add_library(glass_taskbar STATIC
    src/module/xaml/diagnostics/DiagnosticsSession.cpp
    src/module/xaml/diagnostics/DiagnosticsGuard.cpp
    src/module/xaml/diagnostics/DiagnosticsLifetime.cpp
    src/module/xaml/diagnostics/VisualTreeWatcher.cpp
    src/module/UiSession.cpp
    src/module/EffectHost.cpp
    src/module/xaml/UiTasks.cpp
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
    src/module/xaml/PopupPlacement.cpp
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
    src/module/taskbar/TaskListWidth.cpp
    src/module/taskbar/DockSurface.cpp
    src/module/taskbar/OverflowSurface.cpp
    src/module/taskbar/TaskbarPosition.cpp
    src/module/taskbar/TrayLayout.cpp
    src/module/taskbar/WeatherWidget.cpp
    src/module/xaml/GlassBrush.cpp
    src/module/hooks/HookManager.cpp
)
target_link_libraries(glass_taskbar PUBLIC glass_utils glass_desktop minhook ole32 oleaut32 runtimeobject uuid comctl32 dwmapi)

add_library(GlassDockbarHook SHARED
    src/module/DllMain.cpp
    src/module/Module.cpp
    src/module/Exports.def
    src/module/xaml/diagnostics/DiagnosticsTap.cpp
)
set_target_properties(GlassDockbarHook PROPERTIES PREFIX "" OUTPUT_NAME "glassDockbar")
target_link_libraries(GlassDockbarHook PRIVATE glass_taskbar)

add_dependencies(GlassDockbar GlassDockbarHook GlassExplorerHook GlassMenuHook)

foreach(module IN ITEMS GlassDockbarHook GlassExplorerHook GlassMenuHook)
    set(packed "${CMAKE_CURRENT_BINARY_DIR}/generated/${module}-$<CONFIG>.packed")
    add_custom_command(OUTPUT "${packed}"
        COMMAND PackModule "$<TARGET_FILE:${module}>" "${packed}"
        DEPENDS PackModule ${module}
        VERBATIM)
    list(APPEND packed_modules "${packed}")
endforeach()

set(embedded_modules_rc "${CMAKE_CURRENT_BINARY_DIR}/generated/EmbeddedModules-$<CONFIG>.rc")
file(GENERATE OUTPUT "${embedded_modules_rc}.in" CONTENT
"#include <windows.h>
#include \"app/BundleResources.h\"
IDR_DOCK_MODULE RCDATA \"${CMAKE_CURRENT_BINARY_DIR}/generated/GlassDockbarHook-$<CONFIG>.packed\"
IDR_EXPLORER_MODULE RCDATA \"${CMAKE_CURRENT_BINARY_DIR}/generated/GlassExplorerHook-$<CONFIG>.packed\"
IDR_MENU_MODULE RCDATA \"${CMAKE_CURRENT_BINARY_DIR}/generated/GlassMenuHook-$<CONFIG>.packed\"
")
add_custom_command(OUTPUT "${embedded_modules_rc}"
    COMMAND "${CMAKE_COMMAND}" -E copy "${embedded_modules_rc}.in" "${embedded_modules_rc}"
    DEPENDS "${embedded_modules_rc}.in" ${packed_modules}
        src/app/BundleResources.h src/utils/minhook/LICENSE.txt
    VERBATIM)
target_sources(GlassDockbar PRIVATE "${embedded_modules_rc}")
add_custom_command(TARGET GlassDockbar POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:GlassDockbar>/dist"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:GlassDockbar>"
        "$<TARGET_FILE_DIR:GlassDockbar>/dist/GlassDockbar.exe"
    VERBATIM)
install(TARGETS GlassDockbar RUNTIME DESTINATION .)
configure_file(src/utils/minhook/LICENSE.txt MinHook.LICENSE.txt COPYONLY)

include("${CMAKE_CURRENT_SOURCE_DIR}/src/preview/Targets.cmake" OPTIONAL)
