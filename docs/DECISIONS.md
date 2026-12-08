# Architectural Decisions

This document records significant architectural and design choices for the project.

---

## Entry Template

```markdown
### ADR-XXX: <Title>
- **Date:** YYYY-MM-DD
- **Status:** Proposed | Accepted | Superseded
- **Context:** What problem or requirement prompted this decision?
- **Decision:** What was chosen and how is it structured?
- **Consequences:** Trade-offs, constraints, and follow-up implications.
```

---

## Baseline Decisions

### ADR-001: Core Tech Stack
- **Date:** 2026-12-07
- **Status:** Accepted
- **Context:** The application requires a responsive desktop 3D flight viewport paired with dense, utilitarian instrumentation and configuration panels.
- **Decision:** Use C++ with CMake as the build system, Raylib for windowing and 3D rendering, and Dear ImGui (integrated via `rlImGui`) for the desktop GCS interface.
- **Consequences:** Fast native iteration and direct control over rendering and UI styling, while requiring explicit CMake dependency setup for Raylib, Dear ImGui, and `rlImGui`.

### ADR-002: Normalized `ControlState` Input Decoupling
- **Date:** 2026-12-07
- **Status:** Accepted
- **Context:** The simulator starts with keyboard input and will later integrate hardware controls via Arduino Serial and vision/tracking controls via Python/OpenCV UDP.
- **Decision:** All input backends MUST write into a single normalized `ControlState` struct (`pitch`, `roll`, `yaw`, `throttle`, `flaps`, `cameraMode`). The flight engine and renderer must never read keyboard or hardware inputs directly.
- **Consequences:** Input providers can be swapped or combined without modifying physics or rendering code.

### ADR-003: Isolated `FlightModel` Architecture and Dedicated Aircraft Config Struct
- **Date:** 2026-12-07
- **Status:** Accepted
- **Context:** Flight physics will begin with Simplified Kinematic behavior and later expand to support an Aerodynamic mode without entangling physics tuning with rendering code.
- **Decision:** Isolate all flight math inside a `FlightModel` class structured to support future physics modes, and store all aircraft tuning constants in a dedicated config struct rather than inside rendering code.
- **Consequences:** Clean separation of concerns between simulation state, tuning data, and visual presentation.

### ADR-004: Utilitarian Desktop GCS Visual and Layout Standard
- **Date:** 2026-12-07
- **Status:** Accepted
- **Context:** The interface must read and function like an engineering Ground Control Station rather than a consumer web dashboard.
- **Decision:** Enforce a QGroundControl / Blender / Google Earth Flight Simulator inspired layout (fixed slim top menu bar, collapsible telemetry/settings side panel, ~80% 3D viewport) using matte dark charcoal/slate grays (`#181A1F`, `#22252B`), crisp 1px borders (`#32363F`), off-white text, and muted functional accents (aviation green, amber, muted blue). Prohibit gradients, neon colors, glow effects, glassmorphism, bubbly rounded styling, and UI emojis.
- **Consequences:** Consistent, low-distraction visual hierarchy across all Dear ImGui panels and overlays.

### ADR-005: Right-Handed Y-Up Quaternion Kinematics and View-Depth Horizon Fog
- **Date:** 2026-12-07
- **Status:** Accepted
- **Context:** The simulator needs gimbal-lock-free 3D orientation, clear altitude/distance depth cues over an extended airfield, and deterministic alignment between physics orientation and rendering transforms.
- **Decision:** Use Raylib's Right-Handed Y-Up coordinate system (`+Y` up, `-Z` aircraft forward, `+X` aircraft right) with quaternion state in `FlightModel` (right-multiplying body-local pitch/roll/yaw increments and left-multiplying world `+Y` coordinated bank turns, rendered directly via `QuaternionToMatrix` + `MatrixToFloatV`). Set clip planes to `(0.1, 4500.0)` via `rlSetClipPlanes` and apply an inline GLSL 330 view-depth (`clipPos.w`) horizon fog shader across terrain, airfield, hills, and aircraft after drawing the sky gradient dome.
- **Consequences:** Smooth full-attitude rotation without Euler singularities, clean horizon blending between world geometry and sky dome, and consistent transforms across `FlightModel`, `CameraController`, and `WorldRenderer`.

### ADR-006: Vector Aviation HUD Overlay, Live Physics Tuning, and Pause/Reset Semantics
- **Date:** 2026-12-07
- **Status:** Accepted
- **Context:** Pilots and engineers need a minimal Google Earth Flight Simulator-style HUD readable over both bright daylight sky and dark runway geometry, plus live runtime tuning of `AircraftConfig` and reliable Pause/Reset behavior.
- **Decision:** Render `FlightHud` using `ImDrawList` inside a transparent, click-through ImGui overlay clipped strictly to `ViewportBounds` (drawn before `GcsLayout` so menus and sidebar stay on top), using crisp off-white and muted aviation green strokes with a 1px dark matte backing offset (`#181A1F`) and no neon or glow. Map screen-space pitch/roll with `theta = -rollDeg * DEG2RAD` and `localY = (pitchDeg - deg) * pxPerDeg` for standard moving-horizon behavior. Separate state lifetimes across controls: `Pause` freezes `FlightModel::Update` and flight control axes (`pitch`, `roll`, `yaw`, `throttle`) while keeping camera switching active; top-bar `Reset` resets `ControlState`, `FlightModel`, and `CameraController` to the runway while preserving live-tuned `AircraftConfig` values (with explicit invariant clamping); and `Restore Defaults` resets `AircraftConfig` itself.
- **Consequences:** Crisp daylight HUD legibility compliant with `AGENTS.md`, deterministic Pause/Reset behavior without losing tuning experiments, and runtime safety against invalid `min/max` speed slider combinations.

### ADR-007: Localhost UDP IPC Between Python Vision Process and C++ Simulator
- **Date:** 2026-12-07
- **Status:** Accepted
- **Context:** An external Python/OpenCV computer-vision process must stream real-time normalized flight commands (`pitch`, `roll`, `yaw`, `throttle`) into the C++ GCS without blocking the 60 FPS render/physics loop or introducing heavy cross-language bindings or external networking libraries.
- **Decision:** Use a connectionless, non-blocking localhost UDP socket (`127.0.0.1:5005`) implemented natively via Winsock2 (`ws2_32`) on Windows and POSIX BSD sockets on Linux (`src/input/VisionUdpInput.*`), exchanging compact ASCII CSV datagrams (`pitch,roll,yaw,throttle`). On every frame, drain all queued datagrams to retain only the newest sample, apply a configurable deadzone and frame-rate-independent exponential smoothing LERP, and enforce a `> 0.5s` timeout failsafe that marks the link `DISCONNECTED`, centers pitch/roll/yaw smoothly to `0.0`, and holds the last throttle.
- **Consequences:** Zero head-of-line blocking or stale-packet backlog (unlike TCP), clean process and crash isolation between Python CV dependencies and the C++ simulator (unlike embedded Python/pybind11), zero external networking library dependencies in CMake, and safe recovery if the Python sender pauses or crashes mid-flight.

### ADR-008: Dual Rate and Stabilized Control Modes with Per-Axis Hybrid Input Overrides
- **Date:** 2026-12-07
- **Status:** Accepted
- **Context:** Keyboard taps suit angular-rate integration (`Rate`), whereas continuous physical tilt controllers (`Vision UDP`) require direct attitude tracking (`Stabilized`) with auto-leveling and optional per-axis keyboard assistance to eliminate single-hand pitch/throttle cross-coupling.
- **Decision:** Add `ControlMode` (`Rate`, `Stabilized`) to `AircraftConfig` and `FlightModel`. In `Stabilized` mode, construct an intrinsic heading-pitch-roll target quaternion (`qHeading * qPitch * qRoll`) from `maxPitchAngleDeg` and `maxRollAngleDeg`, advance world heading by coordinated bank-turn + rudder increments first (`qTurn * orientation`), and track the attitude target via frame-rate-independent damped `QuaternionSlerp`. Auto-select `Stabilized` on `Vision UDP` and `Rate` on `Keyboard` in `GcsLayout` while keeping a manual `Mode` selector. Implement hybrid overrides (`Keyboard Throttle` and `Lock Pitch to Keyboard`) using explicit `KeyboardWriteMask` and `VisionWriteMask` structs composed in `main.cpp`.
- **Consequences:** Full attitude stabilization without Euler gimbal lock, seamless transition between Rate and Stabilized flying, and clean multi-source `ControlState` composition without breaking input decoupling.

### ADR-009: Dual Matte Light/Dark CAD Theme System and Sans/Mono TrueType Typography
- **Date:** 2026-12-07
- **Status:** Accepted
- **Context:** Dear ImGui's built-in 13px bitmap font and single dark-only styling read like a debug overlay rather than a native desktop engineering/CAD application, and variable-width fonts cause horizontal digit jitter in rapidly updating telemetry values.
- **Decision:** Bundle open-source `IBM Plex Sans` (`15.5px` UI default) and `IBM Plex Mono` (`14.5px` numeric telemetry & HUD callouts) TrueType fonts in `assets/fonts/` (copied alongside the binary via CMake `POST_BUILD`) with cross-platform OS fallbacks (`Segoe UI`/`Consolas` on Windows, `DejaVu Sans`/`DejaVu Sans Mono` on Linux). Initialize via `rlImGuiBeginInitImGui()` -> `GcsLayout::LoadFonts()` -> `GcsLayout::ApplyTheme(false)` -> `rlImGuiEndInitImGui()` (matching `rlImGui` `Raylib_5_5` + Dear ImGui `v1.92.7` dynamic texture backend) and Dear ImGui 1.92's two-argument `ImGui::PushFont(monoFont, size)`. Default to Matte Light Mode (`#F4F5F7` / `#EAECEF` / `#FFFFFF`, `#D0D4DC` 1px borders, `#1C1E21` text, `#2B5B84` / `#1E7E34` / `#B76E00` muted accents) with a live top-bar `Light | Dark` switch to neutral Matte Dark Mode (`#1C1C1E` / `#252528` / `#323236`), keeping `FlightHud` high-contrast vector strokes independent of UI theme.
- **Consequences:** Crisp desktop CAD typography, stable column-aligned telemetry digits, effortless theme switching in bright or dim environments, and zero external runtime font dependencies when `assets/` is present or absent.

### ADR-010: Hardware-in-the-Loop (HIL) Arduino UNO Serial Protocol and Cross-Platform Serial Backend
- **Date:** 2026-12-07
- **Status:** Accepted
- **Context:** Airframe requires a real-time physical hardware controller path using an Arduino UNO R3 over USB Serial without introducing third-party serial libraries into CMake, stalling the 60 FPS Raylib render loop, or leaking `<windows.h>` symbols into shared engine headers.
- **Decision:** Standardize on an LF-terminated 50 Hz ASCII CSV protocol (`pitch,roll,yaw,throttle,camToggle\n`) at `115200` baud 8N1 between `arduino/airframe_controller/airframe_controller.ino` and a native C++ backend (`src/input/SerialInput.h/.cpp`). Implement `SerialInput` using OS APIs directly (`CreateFileA`/`DCB`/`COMMTIMEOUTS` with `\\.\` port normalization on Windows; `open`/`termios`/`poll` on POSIX) inside a dedicated `std::thread` guarded by `std::mutex`, accumulating `camToggle == 1` events so single-packet camera pulses are never dropped between frames. Enforce a `> 0.5s` packet timeout failsafe that marks `SerialLinkStatus::Disconnected` and smoothly centers pitch, roll, and yaw to `0.0` while holding throttle. Auto-select `ControlMode::Rate` when choosing `"Arduino Serial"` in `GcsLayout` (matching discrete pushbutton flight axes) while leaving manual switching to `Stabilized` available, and expose port selection, `Connect`/`Disconnect`, status, and live Hz telemetry in the inspector sidebar.
- **Consequences:** Zero external serial library dependencies in CMake, clean header isolation from Win32/POSIX system headers, deterministic edge-triggered camera cycling across 50 Hz serial vs. 60 Hz UI cadence, and safe automatic centering if USB serial packets stop mid-flight.

### ADR-011: Embedded Vision Camera Preview via JPEG-over-Localhost-UDP and Remote Command Channel
- **Date:** 2026-12-08
- **Status:** Accepted
- **Context:** Pilots running `vision/hand_controller.py` need live landmark and hand-pose visual feedback directly inside Airframe GCS without keeping a separate `cv2.imshow` window open (`--no-window`), plus in-app buttons to trigger neutral calibration and pitch-mode switching. Integrating the webcam feed directly in C++ via OpenCV was evaluated as an alternative to streaming frames from Python.
- **Decision:** Keep all webcam capture, MediaPipe Hands inference, and overlay drawing inside Python (`vision/hand_controller.py`), resize the annotated preview frame to `320x180`, JPEG-encode at quality `70` (enforcing a strict `< 60 KB` per-datagram cap and dropping oversized frames), and stream each frame as a single UDP datagram to `127.0.0.1:5006`. In C++ (`src/input/VisionFrameReceiver.h/.cpp`), drain queued datagrams on a non-blocking Winsock2/POSIX socket so only the newest packet is kept, decode it on the main thread via Raylib's `LoadImageFromMemory(".jpg", ...)` (enabled in CMake via `SUPPORT_FILEFORMAT_JPG=1`), upload or reuse a GPU `Texture2D` via `UpdateTexture` / `LoadTextureFromImage`, render it at 16:9 inside the docked `CAMERA FEED` inspector panel via `rlImGuiImageSize`, and display a matte waiting placeholder if no frames arrive for `> 1.0s`. Add a paired non-blocking UDP command channel (`127.0.0.1:5007`) so `Calibrate Neutral` and `Toggle Pitch Mode` buttons in `GcsLayout` send `"CALIBRATE"` and `"TOGGLE_MODE"` back to `hand_controller.py`.
- **Rationale (JPEG-over-Localhost-UDP vs. Linking OpenCV into C++):**
  1. **Zero Heavy C++ Dependencies or ABI/DLL Burden:** Linking OpenCV into the CMake build would pull in large native C++ binaries/DLLs, platform package headaches, and MSVC/Linux ABI constraints, whereas Raylib 5.5 already bundles `stb_image` JPEG decoding once `SUPPORT_FILEFORMAT_JPG=1` is defined.
  2. **Single-Owner Webcam Device Access:** Python (`mediapipe` + `cv2.VideoCapture`) already holds exclusive OS access to the webcam device; opening the camera inside C++ would conflict on Windows/V4L2 or require duplicating MediaPipe inference.
  3. **Process & Crash Isolation:** Separating Python CV packages cleanly from the C++ simulator prevents Python/MediaPipe crashes or driver quirks from bringing down the flight viewport, while `--no-window` keeps single-window GCS ergonomics intact.
  4. **Minimal Complexity & Zero Frame Queue Bloat:** A single `320x180` quality-70 JPEG typically occupies ~8-20 KB, easily fitting inside one localhost UDP datagram (`< 60 KB`) without multi-packet chunking/reassembly logic, and draining all pending datagrams before decoding ensures latency never builds up if render cadence varies.
- **Consequences:** Single-datagram UDP transport assumes localhost delivery without MTU fragmentation (~60 KB limit) and relies on Raylib's main-thread GL texture upload, trading a small per-frame `320x180` JPEG decode CPU cost (only active while the Camera Feed panel is enabled and visible) for zero extra C++ build dependencies and full process decoupling.

### ADR-012: Automatic Background Lifecycle Management for the Python Vision Tracker
- **Date:** 2026-12-08
- **Status:** Accepted
- **Context:** Manually starting `vision/hand_controller.py` from a separate terminal slows down testing and breaks single-click Explorer launches of `airframe.exe`. At the same time, leaving the tracker open silently in the background would leak a console window or keep the webcam locked after disabling Vision or closing Airframe.
- **Decision:** Copy `vision/hand_controller.py` next to the binary via CMake `POST_BUILD` (`$<TARGET_FILE_DIR:airframe>/vision/hand_controller.py`) and add `VisionProcess` (`src/input/VisionProcess.h/.cpp`). On Windows, locate the script relative to the executable (`GetModuleFileNameA`, with repo parent and `cwd` fallbacks), launch `"python \"<script>\" --no-window"` (falling back to `"py"`) silently via `CreateProcessA` with `CREATE_NO_WINDOW | CREATE_SUSPENDED` and `bInheritHandles = FALSE`, and bind the child into a `JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE` Job Object before resuming so both `py.exe` wrapper processes and child `python.exe` interpreters terminate cleanly on `Stop()` or parent exit. On Linux, launch `python3` (fallback `python`) in its own session (`setsid`, `/dev/null` stdio) and terminate the process group via `SIGTERM` followed by `SIGKILL` timeout escalation. Wire edge-triggered auto-start/auto-stop in `main.cpp` tied to `(visionActive || cameraFeedVisible)`, and surface `Starting...`, `Running`, `LastLaunchError`, and `Retry Tracker` inside `GcsLayout`.
- **Rationale:** Avoiding redirected stdout/stderr pipes prevents MediaPipe/TFLite startup logs from filling OS pipe buffers and deadlocking the headless child process, while Job Object / process-group cleanup guarantees immediate webcam release across Windows `py.exe` launchers and Linux terminals. Edge-triggered auto-start avoids 60 Hz respawn loops if Python or webcam dependencies are missing.
- **Consequences:** Launching from Explorer requires only Python + `vision/requirements.txt` available on `PATH` (or via Windows `py`), with zero extra CMake dependencies and immediate automatic cleanup when switching back to Keyboard/Serial or exiting Airframe.

### ADR-013: Standalone Zero-Build Web Port under `docs/` for GitHub Pages
- **Date:** 2026-12-08
- **Status:** Accepted
- **Context:** Airframe needs a browser-hosted version deployable directly from the repository's `/docs` folder on GitHub Pages without adding Node/npm build tooling, bundlers, or touching the C++/CMake desktop codebase.
- **Decision:** Add a self-contained ES module web implementation under `docs/index.html` and `docs/web/` (`style.css`, `flight.js`, `vision.js`, `main.js`) using an `<script type="importmap">` pointing to pinned jsDelivr CDN ESM builds of `three` (`0.174.0`) and `@mediapipe/tasks-vision` (`0.10.21`), with relative `./web/` asset paths compatible with GitHub Pages project subpaths. Port Airframe's decoupled `ControlState`, `AircraftConfig`, quaternion `FlightModel` (`Rate` and `Stabilized` modes), 3-view `CameraController` (`Chase`, `Cockpit`, `Orbit`), daylight Three.js airfield/UAV scene, Canvas 2D vector `FlightHud`, and Matte Light/Dark CAD/GCS layout. Run `HandLandmarker` inference client-side on the user's webcam via `getUserMedia`, drawing mirrored landmark overlays onto a 16:9 sidebar canvas (`Calibrate Neutral`, `Toggle Pitch Mode`) and explicitly stopping all `MediaStream` tracks whenever Camera Feed / Vision is turned off or the page closes.
- **Consequences:** Zero build pipeline or npm dependencies, instant static deployment via GitHub Pages `/docs`, complete isolation from the C++/CMake desktop sources, and client-side webcam tracking requiring HTTPS (or `localhost` during local testing) and CDN availability.
