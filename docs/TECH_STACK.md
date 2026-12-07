# Tech Stack

> **Maintenance Rule:** Per `AGENTS.md`, update this document whenever a new library, dependency, or major module is added.

## Core Libraries & Tooling

| Component | Version | Purpose / Notes |
| --- | --- | --- |
| C++ | C++17 (`CMAKE_CXX_STANDARD 17`, extensions OFF) | Primary implementation language |
| Raylib | `5.5` (`raysan5/raylib` tag `5.5`) | Windowing, keyboard polling backend (`KeyboardInput`), 3D viewport rendering, and memory JPEG decoding (`SUPPORT_FILEFORMAT_JPG=1` for `LoadImageFromMemory`) |
| Dear ImGui | `v1.92.7` (`ocornut/imgui` tag `v1.92.7`) | Immediate-mode desktop GCS UI (top bar, inspector sidebar, meters) |
| rlImGui | `Raylib_5_5` (`raylib-extras/rlImGui` tag `Raylib_5_5`) | Raylib integration backend for Dear ImGui (compiled with `NO_FONT_AWESOME`) |
| CMake | `>= 3.20` (verified on `4.4.0-rc2`) | Cross-platform build configuration, `FetchContent`, and `assets/` post-build copy |
| Typography (`assets/fonts/`) | `IBM Plex Sans` (`IBMPlexSans-Regular.ttf`), `IBM Plex Mono` (`IBMPlexMono-Regular.ttf`) | Bundled SIL OFL TrueType UI sans-serif (15.5px) and aligned telemetry monospace (14.5px), with OS fallbacks (`Segoe UI`/`Consolas` on Windows, `DejaVu Sans`/`DejaVu Sans Mono` on Linux) |
| Python | `3.9` - `3.12` (verified on `3.12.10`) | Runtime for external webcam hand-tracking UDP controller (`vision/`) |
| OpenCV (`opencv-python`) | `4.11.0.86` | Webcam capture, frame mirroring, matte debug HUD, `320x180` JPEG preview encoding, and optional headless `--no-window` mode (`vision/hand_controller.py`) |
| MediaPipe (`mediapipe`) | `0.10.21` | `mp.solutions.hands` 3D world landmark & 2D landmark inference (`max_num_hands=1`) |
| NumPy (`numpy`) | `>=1.26.4,<2.0.0` | Numerical array backing required by OpenCV and MediaPipe `0.10.21` |
| Arduino AVR (`arduino:avr`) | `1.8.8` (Arduino UNO R3) | Microcontroller toolchain and firmware target for hardware USB Serial controller (`arduino/airframe_controller/`) |
| Native Serial I/O & Threading | Win32 (`CreateFileA`/`DCB`/`COMMTIMEOUTS`), POSIX (`termios`/`poll`), C++17 `std::thread` (`Threads::Threads`) | Non-blocking cross-platform `115200` baud 8N1 USB Serial reader (`src/input/SerialInput.*`) |

## Input Sources / External Integrations

| Source | Status | Purpose / Notes |
| --- | --- | --- |
| Keyboard | Implemented (`src/input/KeyboardInput.*`) | Maps W/S, A/D, Q/E, Up/Down or Shift/Ctrl, and 1/2/3 into `ControlState` |
| Arduino Serial | Implemented (`arduino/airframe_controller/` -> `src/input/SerialInput.*`) | UNO R3 sketch streams `pitch,roll,yaw,throttle,camToggle\n` at `115200` baud (50 Hz) into cross-platform background serial reader |
| Python/OpenCV UDP | Implemented (`vision/hand_controller.py` -> `src/input/VisionUdpInput.*`, `VisionFrameReceiver.*`) | Streams UTF-8 `pitch,roll,yaw,throttle` on `:5005`, `320x180` JPEG preview frames on `:5006`, and receives `CALIBRATE` / `TOGGLE_MODE` commands on `:5007` (with `--no-window` headless flag) |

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
cmake --build build --config Release
.\build\Release\airframe.exe
```
> **Note:** On Windows, non-Debug configurations (`Release`) target the Windows GUI subsystem (`WIN32_EXECUTABLE` with `/ENTRY:mainCRTStartup`) so double-clicking `airframe.exe` opens without a console terminal behind the simulator, while `Debug` keeps the console subsystem for diagnostic logs. Every build automatically copies `assets/` and `vision/hand_controller.py` next to the output executable (`POST_BUILD`).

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
| `SerialInput` (`src/input/SerialInput.h/.cpp`) | Cross-platform Win32/POSIX `115200` baud background serial reader parsing 50 Hz CSV + camera toggle with 0.5 s timeout failsafe into `ControlState` | Implemented |
| `VisionUdpInput` (`src/input/VisionUdpInput.h/.cpp`) | Non-blocking Winsock2/POSIX localhost UDP receiver (`127.0.0.1:5005`), deadzone, exponential smoothing, and timeout failsafe into `ControlState` | Implemented |
| `VisionFrameReceiver` (`src/input/VisionFrameReceiver.h/.cpp`) | Non-blocking Winsock2/POSIX JPEG preview receiver (`127.0.0.1:5006`) decoding into Raylib `Texture2D` on the main thread, plus UDP command sender (`CALIBRATE` / `TOGGLE_MODE` on `:5007`) | Implemented |
| `VisionProcess` (`src/input/VisionProcess.h/.cpp`) | Cross-platform background child process launcher/stopper (`CreateProcessA` + Job Object on Windows, `fork`/`execvp` on Linux) auto-managing `vision/hand_controller.py --no-window` | Implemented |
| `Vision Hand Controller` (`vision/hand_controller.py`) | Toy Plane Mode MediaPipe Hands 2D knuckle roll, scale-normalized Nose-Tilt Pitch (default) + Height Pitch (`M` toggle), multi-mode `C` calibration, EMA smoothing, UTF-8 UDP sender (`:5005`), `320x180` JPEG streamer (`:5006`), remote command listener (`:5007`), and `--no-window` mode | Implemented |
| `Arduino Flight Controller` (`arduino/airframe_controller/airframe_controller.ino`) | Arduino UNO R3 hardware controller reading W/S/A/D buttons, debounced camera toggle (`D3`), smoothed `A0` potentiometer throttle, 6-LED bar graph (`D13`-`D8`), and streaming 50 Hz CSV at `115200` baud | Implemented |
| `AircraftConfig` (`src/physics/AircraftConfig.h`) | Dedicated aircraft tuning, geometry, and `FlightPhysicsMode` parameters decoupled from rendering | Implemented |
| `FlightModel` (`src/physics/FlightModel.h/.cpp`) | Quaternion-based Simplified Kinematic flight physics (ground collision clamp, runway reset, telemetry) | Implemented |
| `CameraController` (`src/world/CameraController.h/.cpp`) | 3-mode camera system (spring-damped Chase, Nose/HUD, tracking Tower) | Implemented |
| `WorldRenderer` (`src/world/WorldRenderer.h/.cpp`) | Greybox fixed-wing UAV, marked runway, daylight sky dome, low-poly hills, reference grid, and GLSL 330 horizon fog | Implemented |
| `FlightHud` (`src/ui/FlightHud.h/.cpp`) | Vector 2D aviation HUD overlay clipped to 3D viewport with monospace callouts (pitch ladder, airspeed/altitude tapes, heading strip) | Implemented |
| `GcsLayout` / Viewport (`src/ui/GcsLayout.h/.cpp`, `src/main.cpp`) | Raylib 3D viewport (~80% screen) with `rlImGui` fixed top bar (Light/Dark theme switch, HUD toggle, Camera Feed toggle, Pause/Reset), TrueType Sans/Mono typography, and collapsible sidebar with embedded `CAMERA FEED` preview & controls | Implemented |
