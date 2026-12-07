# Airframe Vision Hand Controller

One-handed webcam controller in **Toy Plane Mode** using MediaPipe Hands (`max_num_hands=1`) to stream normalized `pitch,roll,yaw,throttle` commands to Airframe GCS over localhost UDP (`127.0.0.1:5005`).

## Setup

Use Python 3.9 to 3.12 (MediaPipe `0.10.21` provides prebuilt wheels and retains `mp.solutions.hands` with `numpy<2` compatibility):

```powershell
python -m venv .venv
.\.venv\Scripts\Activate.ps1
pip install -r vision/requirements.txt
```

On Linux/macOS:

```bash
python3 -m venv .venv
source .venv/bin/activate
pip install -r vision/requirements.txt
```

## Run

1. Launch Airframe GCS (`.\build\Debug\airframe.exe` or `./build/airframe`).
2. In the top bar **Input** dropdown, select **Vision UDP** (auto-selects **Stabilized** control mode, with **Keyboard Throttle** enabled by default).
3. Start the vision controller (either with its OpenCV debug window or headless inside Airframe GCS):

```powershell
python vision/hand_controller.py
python vision/hand_controller.py --no-window
```

4. In Airframe GCS, toggle **Cam: ON/OFF** in the top bar (or **Camera Feed** under **VISION UDP**) to view the embedded `320x180` JPEG preview (`127.0.0.1:5006`) and click **Calibrate Neutral** or **Toggle Pitch Mode** (sent over UDP `127.0.0.1:5007`).

Optional flags: `--host 127.0.0.1`, `--port 5005`, `--video-port 5006`, `--command-port 5007`, `--jpeg-quality 70`, `--no-window`, `--camera 0`, `--pitch-mode nose-tilt|height`, `--alpha 0.35`, `--throttle 0.5`.

## Toy Plane Mode Controls & Hotkeys

Hold your hand flat in front of the webcam like a toy airplane (fingers pointing toward the camera):

- **Roll**: Tilt your hand left/right across the knuckles (`#5 -> #17`, `+/- 45 deg` in 2D image space -> `-1.0` to `+1.0`).
- **Pitch - Nose-Tilt (Default)**: Tilt your fingertips (`#8/#12/#16`) up/down relative to your wrist (`#0`), normalized by 2D palm width (`#5 -> #17`) and calibrated neutral offset.
- **Pitch - Height (Toggle with `M`)**: Raise your hand above the horizontal **NEUTRAL PITCH** line to pitch up (`+1.0`) or lower below it to pitch down (`-1.0`).
- **Yaw**: Fixed at `0.0` (aircraft banks to turn).
- **Throttle**: Sends a fixed `0.5` default over UDP while Airframe uses keyboard throttle (`Up/Down` or `Shift/Ctrl`) by default.
- **`C`**: Calibrate neutral offsets for Roll, Nose-Tilt Pitch, and Height Pitch simultaneously.
- **`M`**: Toggle between `PITCH: NOSE-TILT` and `PITCH: HEIGHT`.
- **`Q` / `ESC`**: Quit the vision controller.
