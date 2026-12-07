# AGENTS.md

Strict project rules that MUST be followed on every future prompt in this repository.

---

## 1. Visual & UI Style Rules

- **Aesthetic**: Utilitarian native desktop engineering, CAD, and Ground Control Station (GCS) aesthetic inspired by native CAD tools, QGroundControl, Blender's viewport layout, and Google Earth Flight Simulator.
- **Themes & Palette (Dual Light / Dark)**:
  - **Matte Light Mode (Default)**:
    - Surfaces: Soft neutral off-white and cool light gray (`#F4F5F7` top bar, `#EAECEF` sidebar/panels)
    - Inputs / frames: `#FFFFFF` with crisp 1px borders (`#D0D4DC`)
    - Text: Deep charcoal (`#1C1E21`) primary text and muted gray (`#5C626E`) secondary text
    - Functional accents: Muted steel blue (`#2B5B84`) for selections, muted forest green (`#1E7E34`) for active/connected states, and muted amber (`#B76E00`) for waiting/warning states
  - **Matte Dark Mode**:
    - Neutral matte charcoal grays (`#1C1C1E`, `#252528`, `#323236`) with crisp 1px borders and zero blue-purple tint
    - Text: Off-white (`#E8E9EC`) primary text and muted gray (`#9A9DA4`) secondary text
    - Functional accents: Muted steel blue (`#4A7BA7`), aviation green (`#459662`), and muted amber (`#C98A2E`)
- **Typography**:
  - Use a clean TrueType sans-serif font (`IBM Plex Sans`, OS fallback `Segoe UI` / `DejaVu Sans`) at ~15-16px for menus, labels, and UI controls.
  - Use a clean TrueType monospace font (`IBM Plex Mono`, OS fallback `Consolas` / `DejaVu Sans Mono`) at ~14-15px for live numeric telemetry and HUD readouts so digits stay column-aligned without horizontal jitter.
- **Strictly Forbidden**:
  - Purple-blue gradients
  - Neon colors
  - Glow effects
  - Floating or hovering glassmorphic cards
  - Rounded bubbly SaaS styling
  - Emojis in UI text
- **Layout**:
  - Fixed slim top menu bar with runtime Light/Dark theme switch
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

---

## 4. Build & Verification Rule

- After making any C++ or CMake changes, ALWAYS run the build command (`cmake --build build --config Release`, or `cmake -B build` first if `CMakeLists.txt` was modified) in the terminal before finishing your response.
- If the build fails, fix the compiler or linker errors and rebuild until it exits cleanly with 0 errors.
- Do not launch the GUI executable automatically; only verify compilation.
