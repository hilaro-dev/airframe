# AGENTS.md

Strict project rules that MUST be followed on every future prompt in this repository.

---

## 1. Visual & UI Style Rules

- **Aesthetic**: Utilitarian desktop Ground Control Station (GCS) inspired by QGroundControl, Blender's viewport layout, and Google Earth Flight Simulator.
- **Palette**:
  - Background / surface tones: Matte dark charcoal/slate grays (`#181A1F`, `#22252B`)
  - Borders: Crisp 1px borders (`#32363F`)
  - Text: Off-white text
  - Accents: Muted functional accents (aviation green for active states, amber for warnings, muted blue for selections)
- **Strictly Forbidden**:
  - Purple-blue gradients
  - Neon colors
  - Glow effects
  - Floating or hovering glassmorphic cards
  - Rounded bubbly SaaS styling
  - Emojis in UI text
- **Layout**:
  - Fixed slim top menu bar
  - Collapsible side panel for telemetry and settings
  - Main 3D viewport taking up ~80% of the screen

---

## 2. Architecture Rules

- **Tech Stack**: C++, Raylib, Dear ImGui (via `rlImGui`), and CMake.
- **Input Decoupling**:
  - All input sources (Keyboard initially, Arduino Serial and Python/OpenCV UDP later) MUST write into a single normalized `ControlState` struct containing:
    - `pitch`
    - `roll`
    - `yaw`
    - `throttle`
    - `flaps`
    - `cameraMode`
  - The flight engine and renderer MUST NEVER read keyboard or hardware inputs directly.
- **Modularity**:
  - Keep all flight math isolated in a `FlightModel` class (starting with Simplified Kinematic physics, designed so an Aerodynamic mode can be added later).
  - Never hardcode aircraft tuning constants inside rendering code; store them in a dedicated config struct.

---

## 3. Documentation Rules

- Maintain three files in `docs/`:
  - `docs/TECH_STACK.md`: Libraries, versions, and build setup.
  - `docs/DECISIONS.md`: Architectural choices.
  - `docs/OBSTACLES.md`: Bugs encountered and how they were fixed.
- Update `docs/TECH_STACK.md` whenever a new library or major module is added.
