# Tech Stack

> **Maintenance Rule:** Per `AGENTS.md`, update this document whenever a new library, dependency, or major module is added.

## Core Libraries & Tooling

| Component | Version | Purpose / Notes |
| --- | --- | --- |
| C++ | C++17 (`CMAKE_CXX_STANDARD 17`, extensions OFF) | Primary implementation language |
| Raylib | `5.5` (`raysan5/raylib` tag `5.5`) | Windowing, keyboard polling backend (`KeyboardInput`), and 3D viewport rendering |
| Dear ImGui | `v1.92.7` (`ocornut/imgui` tag `v1.92.7`) | Immediate-mode desktop GCS UI (top bar, inspector sidebar, meters) |
| rlImGui | `Raylib_5_5` (`raylib-extras/rlImGui` tag `Raylib_5_5`) | Raylib integration backend for Dear ImGui (compiled with `NO_FONT_AWESOME`) |
| CMake | `>= 3.20` (verified on `4.4.0-rc2`) | Cross-platform build configuration and `FetchContent` dependency management |
| Python | `3.9` - `3.12` (verified on `3.12.10`) | Runtime for external webcam hand-tracking UDP controller (`vision/`) |
| OpenCV (`opencv-python`) | `4.11.0.86` | Webcam capture, frame mirroring, and matte debug HUD (`vision/hand_controller.py`) |
| MediaPipe (`mediapipe`) | `0.10.21` | `mp.solutions.hands` 3D world landmark & 2D landmark inference (`max_num_hands=1`) |
| NumPy (`numpy`) | `>=1.26.4,<2.0.0` | Numerical array backing required by OpenCV and MediaPipe `0.10.21` |

## Input Sources / External Integrations

| Source | Status | Purpose / Notes |
| --- | --- | --- |
| Keyboard | Implemented (`src/input/KeyboardInput.*`) | Maps W/S, A/D, Q/E, Up/Down or Shift/Ctrl, and 1/2/3 into `ControlState` |
| Arduino Serial | Planned (Later) | Reads physical controller hardware over serial into `ControlState` |
| Python/OpenCV UDP | Implemented (`vision/hand_controller.py` -> `src/input/VisionUdpInput.*`) | Streams UTF-8 `pitch,roll,yaw,throttle` over localhost UDP (`127.0.0.1:5005`) into non-blocking Winsock2/POSIX receiver |

## Build Setup

### Prerequisites
- CMake `>= 3.20`
- Git (required by CMake `FetchContent` to clone pinned dependency tags)
- **Windows**: Visual Studio 2022 (MSVC C++17 toolchain) or MinGW-w64 GCC/Clang
- **Linux**: GCC/Clang with C++17 support and X11/OpenGL development packages (e.g., on Debian/Ubuntu: `build-essential cmake git libgl1-mesa-dev libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev`)

### Configure & Build Commands

**Windows (MSVC Multi-Config Generator):**
```powershell
cmake -B build
cmake --build build --config Debug
.\build\Debug\airframe.exe
```

**Linux / Single-Config Generators:**
```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/airframe
```

### Target Platforms
- Windows (Primary development environment, verified with Visual Studio 2022 + CMake)
- Linux (Supported via cross-platform CMake `FetchContent` and Raylib X11/OpenGL backend)

## Major Modules

| Module | Responsibility | Status |
| --- | --- | --- |
| `ControlState` (`src/core/ControlState.h`) | Normalized control input container (`pitch`, `roll`, `yaw`, `throttle`, `flaps`, `cameraMode`) | Implemented |
| `KeyboardInput` (`src/input/KeyboardInput.h/.cpp`) | Smooth axis slew/return, potentiometer throttle, and camera mode key mapping into `ControlState` | Implemented |
| `VisionUdpInput` (`src/input/VisionUdpInput.h/.cpp`) | Non-blocking Winsock2/POSIX localhost UDP receiver (`127.0.0.1:5005`), deadzone, exponential smoothing, and timeout failsafe into `ControlState` | Implemented |
| `Vision Hand Controller` (`vision/hand_controller.py`) | Toy Plane Mode MediaPipe Hands 2D knuckle roll, scale-normalized Nose-Tilt Pitch (default) + Height Pitch (`M` toggle), multi-mode `C` calibration, EMA smoothing, and UTF-8 UDP sender | Implemented |
| `AircraftConfig` (`src/physics/AircraftConfig.h`) | Dedicated aircraft tuning, geometry, and `FlightPhysicsMode` parameters decoupled from rendering | Implemented |
| `FlightModel` (`src/physics/FlightModel.h/.cpp`) | Quaternion-based Simplified Kinematic flight physics (ground collision clamp, runway reset, telemetry) | Implemented |
| `CameraController` (`src/world/CameraController.h/.cpp`) | 3-mode camera system (spring-damped Chase, Nose/HUD, tracking Tower) | Implemented |
| `WorldRenderer` (`src/world/WorldRenderer.h/.cpp`) | Greybox fixed-wing UAV, marked runway, daylight sky dome, low-poly hills, reference grid, and GLSL 330 horizon fog | Implemented |
| `FlightHud` (`src/ui/FlightHud.h/.cpp`) | Vector 2D aviation HUD overlay clipped to 3D viewport (pitch ladder, airspeed/altitude tapes, heading strip) | Implemented |
| `GcsLayout` / Viewport (`src/ui/GcsLayout.h/.cpp`, `src/main.cpp`) | Raylib 3D viewport (~80% screen) with `rlImGui` fixed top bar (HUD toggle, Pause/Reset) and collapsible sidebar (telemetry + live `PHYSICS TUNING`) | Implemented |
