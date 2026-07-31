@echo off
:: Builds Performance Booster with g++ (MinGW-w64 via MSYS2).
:: ImGui is already vendored under vendor\imgui\ (copied from windows-overlay).
:: Install the toolchain once: https://www.msys2.org  then in MSYS2:
::   pacman -S mingw-w64-x86_64-toolchain
:: Add to PATH: C:\msys64\mingw64\bin
setlocal

where g++ >nul 2>&1
if %ERRORLEVEL% NEQ 0 (
    echo g++ not found. Install MSYS2 and run:
    echo   pacman -S mingw-w64-x86_64-toolchain
    echo Then add C:\msys64\mingw64\bin to your PATH.
    exit /b 1
)

if not exist build mkdir build

:: Embed the application manifest (requests Administrator, per project design).
windres app.rc -O coff -o build\app_res.o
if %ERRORLEVEL% NEQ 0 ( echo windres FAILED. & exit /b 1 )

set SOURCES=^
    src\main.cpp ^
    src\app\window.cpp ^
    src\render\renderer.cpp ^
    src\monitor\monitor.cpp ^
    src\monitor\gpu_nvml.cpp ^
    src\detect\game_detect.cpp ^
    src\processes\process_manager.cpp ^
    src\services\service_manager.cpp ^
    src\tasks\task_manager.cpp ^
    src\boost\task_control.cpp ^
    src\tweaks\tweaks_state.cpp ^
    src\boost\proc_control.cpp ^
    src\boost\svc_control.cpp ^
    src\boost\mem_control.cpp ^
    src\boost\boost_engine.cpp ^
    src\boost\game_priority.cpp ^
    src\boost\restore_journal.cpp ^
    src\util\action_log.cpp ^
    src\profiles\profile_store.cpp ^
    src\ui\ui.cpp ^
    src\ui\ui_common.cpp ^
    src\ui\ui_dashboard.cpp ^
    src\ui\ui_game.cpp ^
    src\ui\ui_lists.cpp ^
    src\ui\ui_tweaks.cpp ^
    src\ui\ui_profiles.cpp ^
    src\ui\ui_settings.cpp ^
    vendor\imgui\imgui.cpp ^
    vendor\imgui\imgui_draw.cpp ^
    vendor\imgui\imgui_tables.cpp ^
    vendor\imgui\imgui_widgets.cpp ^
    vendor\imgui\imgui_demo.cpp ^
    vendor\imgui\backends\imgui_impl_win32.cpp ^
    vendor\imgui\backends\imgui_impl_dx11.cpp

g++ -std=c++17 -O2 -Wall ^
    -mwindows -municode ^
    -DUNICODE -D_UNICODE ^
    -I inc -I vendor\imgui -I vendor\imgui\backends ^
    %SOURCES% build\app_res.o ^
    -o PerfBooster.exe ^
    -ld3d11 -ldxgi -ld3dcompiler -lpdh -liphlpapi -lws2_32 -lpsapi -ladvapi32 -lpowrprof -lwinmm -lgdi32 -ldwmapi -limm32 -lshell32 -lole32 -loleaut32 -lwbemuuid

:: Propagate the compiler's exit code so CI (and callers) see a failed build.
if %ERRORLEVEL% NEQ 0 (
    echo.
    echo Build FAILED.
    endlocal
    exit /b 1
)

echo.
echo Build succeeded: PerfBooster.exe
echo Note: launching prompts for Administrator (UAC^).
endlocal
exit /b 0
