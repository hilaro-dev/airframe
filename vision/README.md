# Airframe Vision Hand Controller

One-handed webcam controller using MediaPipe Hands (`max_num_hands=1`) to stream normalized `pitch,roll,yaw,throttle` commands to Airframe GCS over localhost UDP (`127.0.0.1:5005`).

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
2. In the top bar **Input** dropdown, select **Vision UDP**.
3. Start the vision controller:

```powershell
python vision/hand_controller.py
```

Optional flags: `--host 127.0.0.1`, `--port 5005`, `--camera 0`, `--alpha 0.35`.

## Hand Controls & Hotkeys

- **Roll**: Tilt your hand left/right across the knuckles (`+/- 45 deg` -> `-1.0` to `+1.0`).
- **Pitch**: Tilt your palm forward/back relative to your calibrated neutral angle (`+/- 40 deg` -> `-1.0` to `+1.0`).
- **Yaw**: Fixed at `0.0` (aircraft banks to turn).
- **Throttle**: Move your wrist vertically within the right-hand active zone (`0%` bottom to `100%` top).
- **`C`**: Calibrate current palm pitch/roll as the neutral `(0.0, 0.0)` reference.
- **`Q` / `ESC`**: Quit the vision controller.
