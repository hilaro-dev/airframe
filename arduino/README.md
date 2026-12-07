# Airframe Arduino UNO R3 Flight Controller

Hardware flight controller sketch (`arduino/airframe_controller/airframe_controller.ino`) for the **Arduino UNO R3**, streaming normalized flight controls over USB Serial (`115200` baud, 8N1) at 50 Hz.

## Pinout

### Flight Control Buttons (`INPUT_PULLUP`, wired between pin and `GND`, active `LOW`)

| Pin | Color | Function | Output Axis / Action |
| --- | --- | --- | --- |
| `D7` | Green | Roll Left (`A`) | `roll = -1.00` |
| `D6` | Red | Pitch Nose Down (`W`) | `pitch = -1.00` |
| `D5` | Yellow | Roll Right (`D`) | `roll = +1.00` |
| `D4` | Blue | Pitch Nose Up (`S`) | `pitch = +1.00` |
| `D3` | Black | Camera Toggle | `camToggle = 1` for 1 packet (50 ms debounce) |

Note: Pitch polarity (`W = -1.00`, `S = +1.00`) matches Airframe's `ControlState` and keyboard convention.

### Throttle Potentiometer

| Pin | Connection | Range |
| --- | --- | --- |
| `A0` | Potentiometer wiper (outer legs to `5V` and `GND`) | Smoothed `throttle` (`0.00` to `1.00`) |

### Throttle LED Bar Graph (`0%` to `100%`)

Wire each pin through a current-limiting resistor (e.g., 220-330 ohm) to the LED anode and `GND`:

| Pin | Bar Position |
| --- | --- |
| `D13` | LED 1 (lowest throttle threshold) |
| `D12` | LED 2 |
| `D11` | LED 3 |
| `D10` | LED 4 |
| `D9` | LED 5 |
| `D8` | LED 6 (100% / near full throttle) |

## Serial Protocol

Every 20 ms (`50 Hz`), the UNO emits one LF-terminated ASCII CSV line at `115200` baud:

```text
pitch,roll,yaw,throttle,camToggle\n
```

Example:

```text
1.00,-1.00,0.00,0.64,0\n
```

- `pitch`: `-1.00`, `0.00`, or `1.00`
- `roll`: `-1.00`, `0.00`, or `1.00`
- `yaw`: fixed `0.00`
- `throttle`: `0.00` to `1.00` (exponentially smoothed ADC reading)
- `camToggle`: `1` on the first packet after a debounced press of `D3`, then `0`

## Upload & Connecting to Airframe

1. Open `arduino/airframe_controller/airframe_controller.ino` in the Arduino IDE.
2. Select **Board: Arduino Uno** and your UNO's serial port (e.g., `COM3` or `/dev/ttyACM0`).
3. Click **Upload**.
4. You can briefly inspect packets in the Arduino IDE Serial Monitor set to `115200` baud (`Newline` line ending).
5. **IMPORTANT:** Close the Arduino IDE Serial Monitor (and Serial Plotter) before connecting Airframe. Only one application can hold the serial port open at a time, and leaving Serial Monitor open will block Airframe from opening the port.
