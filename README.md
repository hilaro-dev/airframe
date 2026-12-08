## About Airframe (Web Edition)

**Airframe** is a 3D UAV flight simulator built with a Ground Control Station (GCS) interface. While the native desktop version is written in C++ (Raylib + Dear ImGui) and supports a physical Arduino UNO hardware controller, this **GitHub Pages Web Edition** runs directly in your browser using **Three.js** and **MediaPipe Tasks Vision**—supporting **Keyboard** and **Webcam Hand-Tracking (Vision)** controls with zero installation required.

All webcam processing runs 100% locally in your browser; no video data is ever sent to a server.

---

### Quick Start

1. **Choose a Control Mode:** Use the **Input Source** dropdown in the top bar to switch between **Keyboard** and **Vision**.
2. **Choose a Flight Mode:**
   - **Stabilized:** Automatically levels the aircraft when you release controls (recommended for beginners and Vision mode).
   - **Rate:** Direct angular-rate control for manual aerobatics.
3. **Adjust the View:** Switch between **Chase**, **Cockpit (FPV)**, and **Orbit** cameras using the top bar or by pressing `C`. You can also toggle between **Light** and **Dark** themes in the top bar.

---

### Keyboard Controls

| Key | Action |
| :--- | :--- |
| `W` / `S` | Pitch (Nose Down / Nose Up) |
| `A` / `D` | Roll (Bank Left / Bank Right) |
| `Q` / `E` | Yaw (Turn Left / Turn Right) |
| `Up Arrow` / `Down Arrow` | Increase / Decrease Throttle |
| `C` | Cycle Camera View (Chase / FPV / Orbit) |
| `R` | Reset Aircraft Position & Orientation |
| `Space` | Pause / Resume Simulation |

---

### How to Use Vision (Hand-Tracking) Mode

1. **Switch to Vision:** Select **Vision** from the **Input Source** dropdown in the top bar (or enable the **Camera Feed** toggle).
2. **Allow Webcam Access:** Click **Allow** when your browser asks for camera permission. Your live mirrored feed will appear in the right sidebar with hand landmarks overlaid.
3. **Calibrate Neutral:** Hold one hand comfortably in front of the camera in your resting position and click **Calibrate Neutral** in the right sidebar. This sets your current hand pose as level flight (`0°` pitch and roll).
4. **Fly with Your Hand:**
   - **Roll:** Tilt your hand left or right to bank the aircraft.
   - **Pitch:** Tilt your hand forward/backward—or click **Toggle Pitch Mode** in the sidebar to switch between **Tilt** and **Hand Height** pitch control.
   - **Throttle:** Use the **`Up Arrow`** and **`Down Arrow`** keys on your keyboard to speed up or slow down while steering with your hand.
5. **Turn Off the Camera:** Switch **Input Source** back to **Keyboard** and turn off **Camera Feed** to immediately stop the webcam stream.
