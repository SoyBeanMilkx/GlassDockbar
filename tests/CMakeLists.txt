add_executable(CaptureRecovery CaptureRecovery.cpp)
target_link_libraries(CaptureRecovery PRIVATE glass_capture_service)
add_test(NAME capture.recovery COMMAND CaptureRecovery)

add_executable(ControllerRecovery ControllerRecovery.cpp ../src/app/ControllerStop.cpp)
target_link_libraries(ControllerRecovery PRIVATE project_options)
add_test(NAME controller.recovery COMMAND ControllerRecovery)

add_executable(PanelReadiness PanelReadiness.cpp)
target_link_libraries(PanelReadiness PRIVATE glass_taskbar glass_diag_service)
add_test(NAME panel.readiness COMMAND PanelReadiness)

add_executable(TaskbarAutoHide TaskbarAutoHide.cpp)
target_link_libraries(TaskbarAutoHide PRIVATE glass_taskbar)
add_test(NAME taskbar.autohide COMMAND TaskbarAutoHide)

set_tests_properties(capture.recovery controller.recovery panel.readiness taskbar.autohide PROPERTIES TIMEOUT 35)
