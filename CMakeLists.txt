cmake_minimum_required(VERSION 3.15)
project(PerfBooster CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(IMGUI ${CMAKE_SOURCE_DIR}/vendor/imgui)

# Keep this list in sync with SOURCES in build.bat.
add_executable(PerfBooster WIN32
    src/main.cpp
    src/app/window.cpp
    src/render/renderer.cpp
    src/monitor/monitor.cpp
    src/monitor/gpu_nvml.cpp
    src/detect/game_detect.cpp
    src/processes/process_manager.cpp
    src/services/service_manager.cpp
    src/tasks/task_manager.cpp
    src/tweaks/tweaks_state.cpp
    src/boost/proc_control.cpp
    src/boost/svc_control.cpp
    src/boost/task_control.cpp
    src/boost/mem_control.cpp
    src/boost/boost_engine.cpp
    src/boost/game_priority.cpp
    src/boost/restore_journal.cpp
    src/util/action_log.cpp
    src/profiles/profile_store.cpp
    src/ui/ui.cpp
    src/ui/ui_common.cpp
    src/ui/ui_dashboard.cpp
    src/ui/ui_game.cpp
    src/ui/ui_lists.cpp
    src/ui/ui_tweaks.cpp
    src/ui/ui_profiles.cpp
    src/ui/ui_settings.cpp
    ${IMGUI}/imgui.cpp
    ${IMGUI}/imgui_draw.cpp
    ${IMGUI}/imgui_tables.cpp
    ${IMGUI}/imgui_widgets.cpp
    ${IMGUI}/imgui_demo.cpp
    ${IMGUI}/backends/imgui_impl_win32.cpp
    ${IMGUI}/backends/imgui_impl_dx11.cpp
    app.rc
)

target_include_directories(PerfBooster PRIVATE inc ${IMGUI} ${IMGUI}/backends)
target_compile_definitions(PerfBooster PRIVATE UNICODE _UNICODE)
target_link_libraries(PerfBooster PRIVATE
    d3d11 dxgi d3dcompiler pdh iphlpapi ws2_32 psapi advapi32 powrprof winmm gdi32 dwmapi imm32 shell32 ole32 oleaut32 wbemuuid)

# MinGW: -municode makes wWinMain the entry point (matches build.bat).
if (MINGW)
    target_link_options(PerfBooster PRIVATE -municode)
endif()

# Put the executable in the source root, where build.bat puts it.
set_target_properties(PerfBooster PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR})
