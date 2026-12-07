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
