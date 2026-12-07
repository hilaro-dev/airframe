# Obstacles & Troubleshooting Log

This document records bugs, build/integration issues, and runtime obstacles encountered during development along with their root causes and resolutions.

---

## Entry Template

```markdown
### OBS-XXX: <Short Title>
- **Date:** YYYY-MM-DD
- **Component:** <Module / Library / Build / Platform>
- **Symptom:** What was observed (error message, crash, unexpected behavior)?
- **Root Cause:** Why did it happen?
- **Fix / Resolution:** Exact change or workaround that resolved it.
- **Prevention / Notes:** How to avoid it in the future or related caveats.
```

---

## Log

### OBS-001: Rate Control Instability and Axis Cross-Coupling with Physical Hand-Tilt Inputs
- **Date:** 2026-12-07
- **Component:** `FlightModel` / `VisionUdpInput` / `GcsLayout`
- **Symptom:** Controlling the UAV via webcam hand tracking (`Vision UDP`) in `Rate` mode caused continuous spinning/looping whenever the pilot held a steady hand tilt, and moving the hand vertically to adjust throttle while pitching introduced unintended cross-coupling between pitch and throttle.
- **Root Cause:** In `Rate` mode, normalized `ControlState.pitch` and `ControlState.roll` integrate angular velocity (`rad/s`), which matches spring-centered keyboard taps (`W/S`, `A/D`) that return to `0.0` on release, but conflicts with physical attitude-like inputs (hand orientation or RC/tilt sticks) where holding an angle is expected to hold bank/pitch rather than spin indefinitely. Simultaneously driving pitch, roll, and wrist-Y throttle from a single hand also induces cross-axis coupling for novice or tight maneuvers.
- **Fix / Resolution:**
  1. Added `ControlMode::Rate` and `ControlMode::Stabilized` to `AircraftConfig` and `FlightModel`. In `Stabilized` mode, `ControlState.pitch` and `ControlState.roll` map directly to target pitch/bank angles (`maxPitchAngleDeg = 35 deg`, `maxRollAngleDeg = 60 deg`), tracked via damped quaternion slerp (`attitudeStiffness`) while preserving coordinated bank-induced heading turns and automatic wing leveling when returning to neutral.
  2. Added a top-bar `Mode` dropdown that auto-selects `Stabilized` when switching to `Vision UDP` and `Rate` when switching to `Keyboard`, while still allowing manual override.
  3. Added per-axis write masks (`KeyboardWriteMask`, `VisionWriteMask`) and sidebar checkboxes (`Keyboard Throttle` enabled by default, plus `Lock Pitch to Keyboard`) so pilots can use hybrid keyboard throttle/pitch alongside UDP hand roll.
- **Prevention / Notes:** Keep input backends (`KeyboardInput`, `VisionUdpInput`) decoupled via `ControlState` write masks rather than hardcoding input-source checks inside `FlightModel`.

### OBS-002: Monocular 3D Z-Depth Noise in MediaPipe Hand Pitch Estimation
- **Date:** 2026-12-07
- **Component:** `vision/hand_controller.py` (MediaPipe Hands 2D/3D Pitch Extraction)
- **Symptom:** Using MediaPipe `multi_hand_world_landmarks` 3D Z-depth along `#0 -> #9` produced noisy, jitter-prone pitch readings when pointing a flat hand toward the webcam, and pure vertical screen-height pitch required noticeable arm travel over long flights.
- **Root Cause:** Single-camera monocular depth (`z`) estimation suffers high variance under strong perspective foreshortening when fingers face directly into the lens, whereas 2D image-space landmark coordinates remain crisp and low-jitter. Unnormalized 2D vertical pixel offsets also vary with hand distance from the camera.
- **Fix / Resolution:**
  1. Switched default pitch extraction to scale-normalized 2D **Nose-Tilt Pitch**: `raw_pitch = (wrist.y - avg_tips.y) / max(palm_width, 0.05)`, where `avg_tips` averages Index Tip (`#8`), Middle Tip (`#12`), and Ring Tip (`#16`), and `palm_width` is the 2D Euclidean knuckle span (`#5 -> #17`). Subtracted the calibrated neutral offset and scaled by `NOSE_TILT_PITCH_SENSITIVITY` (`0.60`).
  2. Kept 2D knuckle roll (`#5 -> #17`) and retained Height Pitch as a toggleable mode (`M` hotkey) so either pitch style can be chosen at runtime, with `C` calibrating Roll, Nose-Tilt Pitch, and Height Pitch simultaneously.
- **Prevention / Notes:** Prefer scale-normalized 2D landmark ratios over monocular 3D Z-depth for webcam gesture axes pointing along the camera optical axis.

### OBS-003: Asymmetric Camera Perspective Scaling in 2D Nose-Tilt Pitch
- **Date:** 2026-12-07
- **Component:** `vision/hand_controller.py` (2D Nose-Tilt Pitch Scaling & Deadzone)
- **Symptom:** With symmetric Nose-Tilt pitch sensitivity (`+/- 0.60`), tilting the fingers upward saturated rapidly to `+1.0` and resting-hand posture drifted upward, whereas pitching downward felt progressive.
- **Root Cause:** From a laptop/monitor webcam elevated slightly above or aligned with a flat hand, upward finger rotation projects almost perpendicularly onto the 2D image plane (producing large positive `(wrist.y - avg_tips.y) / palm_width` deltas), whereas downward tilt foreshortens toward the lens and desk surface (producing smaller negative deltas). Minor resting finger tremor around neutral also registers as small positive ratio drift without a deadzone.
- **Fix / Resolution:**
  1. Replaced the single sensitivity constant with asymmetric pitch ranges: `NOSE_PITCH_DOWN_RANGE = 0.6` (`delta < 0`) and `NOSE_PITCH_UP_RANGE = 1.35` (`delta > 0`) for smooth, progressive pitch-up travel.
  2. Added `PITCH_DEADZONE = 0.08` applied via `apply_deadzone` after scaling, smoothly rescaling outside `[-0.08, +0.08]` so resting hands hold cleanly at `0.0`.
- **Prevention / Notes:** Tune bipolar 2D projection ratios asymmetrically when camera placement introduces directional foreshortening, and include a post-scale deadzone around neutral.

### OBS-004: Windows CH340 USB-Serial RTS/Timeout Compatibility on Arduino UNO R3
- **Date:** 2026-12-07
- **Component:** `src/input/SerialInput` / `GcsLayout`
- **Symptom:** Connecting to an Arduino UNO R3 clone using a CH340 USB-to-serial chip (`CH341SER.SYS`) on Windows failed to stream packets or hung/dropped connection silently without surfacing the Win32 error code or raw received lines.
- **Root Cause:** CH340 Windows drivers are sensitive to two Win32 serial configuration details: disabling RTS (`RTS_CONTROL_DISABLE`) can leave some CH340 boards/auto-reset circuits inactive, and setting `ReadTotalTimeoutMultiplier = MAXDWORD` with `ReadTotalTimeoutConstant > 0` behaves inconsistently across USB-UART drivers. Additionally, transient framing glitches during UNO bootloader reset can cause `ReadFile` errors unless cleared via `ClearCommError`.
- **Fix / Resolution:**
  1. Normalized Windows port names to `\\.\<port>` and configured explicit `DCB` settings (`CBR_115200`, `8N1`, `DTR_CONTROL_ENABLE`, `RTS_CONTROL_ENABLE`, no flow control) plus `EscapeCommFunction(SETDTR/SETRTS)`.
  2. Configured `COMMTIMEOUTS` with `ReadIntervalTimeout = MAXDWORD`, `ReadTotalTimeoutMultiplier = 0`, `ReadTotalTimeoutConstant = 10`, plus `PurgeComm` and `ClearCommError` recovery on non-fatal `ReadFile` errors and a `2 ms` sleep on zero-byte reads.
  3. Added `Last Error` (including exact Win32 `GetLastError()` codes) and `Last Raw Line` diagnostics to `SerialInputTelemetry` and the `ARDUINO SERIAL` sidebar section.
- **Prevention / Notes:** Always assert both `DTR_CONTROL_ENABLE` and `RTS_CONTROL_ENABLE` with `ReadTotalTimeoutMultiplier = 0` for non-overlapped Win32 serial readers targeting Arduino/CH340 adapters, and surface raw line + OS error telemetry in the GCS inspector.

### OBS-005: Raylib 5.5 Default-Disabled JPEG Decoding and Win32/Raylib Socket Header Collisions
- **Date:** 2026-12-08
- **Component:** `CMakeLists.txt` / Raylib `rtextures` / `VisionFrameReceiver`
- **Symptom:** Calling `LoadImageFromMemory(".jpg", ...)` on default Raylib 5.5 builds fails to decode JPEG payloads (`IMAGE: Data format not supported`), and mixing `<winsock2.h>` with `"raylib.h"` in the same C++ translation unit risks Win32 macro/symbol collisions (`Rectangle`, `CloseWindow`, `ShowCursor`, `DrawText`, `LoadImage`).
- **Root Cause:** Raylib 5.5 comments out `#define SUPPORT_FILEFORMAT_JPG 1` in `src/config.h` by default, causing `rtextures.c` to define `STBI_NO_JPEG` and exclude JPEG support in `stb_image`. On Windows, Winsock headers transitively include Windows declarations unless GDI/USER APIs are suppressed and included cleanly before `raylib.h`.
- **Fix / Resolution:**
  1. Defined `SUPPORT_FILEFORMAT_JPG=1` on the `raylib` CMake target (`target_compile_definitions(raylib PRIVATE SUPPORT_FILEFORMAT_JPG=1)`).
  2. Defined `WIN32_LEAN_AND_MEAN`, `NOMINMAX`, `NOGDI`, and `NOUSER` before including `<winsock2.h>` and `<ws2tcpip.h>`, and ordered platform socket headers before `"input/VisionFrameReceiver.h"` (which includes `"raylib.h"`).
  3. Bracketed `LoadImageFromMemory` with `SetTraceLogLevel(LOG_WARNING)` / `SetTraceLogLevel(LOG_INFO)` to suppress per-frame console log spam.
- **Prevention / Notes:** Keep platform socket/Win32 headers strictly isolated inside `.cpp` files (never public headers) and verify `SUPPORT_FILEFORMAT_*` flags in Raylib `config.h` whenever decoding new image formats in memory.
