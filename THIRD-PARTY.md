# Third-party software

Performance Booster bundles the following third-party source, whose licenses
are reproduced with it in the repository.

## Dear ImGui

- Version: 1.92.9 (WIP)
- Upstream: https://github.com/ocornut/imgui
- License: MIT — see [`vendor/imgui/LICENSE.txt`](vendor/imgui/LICENSE.txt)
- Copyright (c) 2014-2026 Omar Cornut

Vendored in full under `vendor/imgui/`, including the `imgui_impl_win32` and
`imgui_impl_dx11` backends. The MIT license permits redistribution in source
and binary form, so the released `PerfBooster.exe` carries it too.

## Dynamically loaded, not bundled

- **NVML** (`nvml.dll`) — part of the NVIDIA display driver, loaded at runtime
  via `LoadLibrary`. No NVIDIA SDK is required to build, and the app runs
  normally on machines without it (the GPU card simply reports unavailable).
- **ntdll** (`NtSuspendProcess` / `NtResumeProcess`) — resolved at runtime from
  the Windows-provided `ntdll.dll`.

All other dependencies are Windows system libraries linked from the platform
SDK shipped with MinGW-w64.
