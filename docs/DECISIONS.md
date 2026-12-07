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
