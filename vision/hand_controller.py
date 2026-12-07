"""One-handed webcam UAV flight controller using MediaPipe Hands over localhost UDP."""

from __future__ import annotations

import argparse
from dataclasses import dataclass
import math
import socket
import sys
import time
from typing import Any, Sequence


def clamp(value: float, low: float, high: float) -> float:
    return max(low, min(high, value))


@dataclass
class ControllerConfig:
    host: str = "127.0.0.1"
    port: int = 5005
    camera_index: int = 0
    roll_max_deg: float = 45.0
    pitch_max_deg: float = 40.0
    throttle_top_y: float = 0.20
    throttle_bottom_y: float = 0.82
    ema_alpha: float = 0.35


@dataclass
class CalibrationState:
    calibrated: bool = False
    neutral_pitch_deg: float = 0.0
    neutral_roll_deg: float = 0.0


@dataclass
class ControlSample:
    pitch: float = 0.0
    roll: float = 0.0
    yaw: float = 0.0
    throttle: float = 0.0
    raw_pitch_deg: float = 0.0
    raw_roll_deg: float = 0.0
    hand_detected: bool = False


def compute_palm_orientation_deg(world_landmarks: Sequence[Any]) -> tuple[float, float]:
    """Return (pitch_deg, roll_deg) from MediaPipe 3D world landmarks.

    MediaPipe world coordinates have +X right, +Y down, and +Z away from camera.
    Roll is computed across the knuckles (#5 Index MCP -> #17 Pinky MCP).
    Pitch is computed along the palm centerline (#0 Wrist -> #9 Middle MCP).
    """
    if len(world_landmarks) < 18:
        raise ValueError("Expected 21 MediaPipe hand landmarks")

    wrist = world_landmarks[0]
    index_mcp = world_landmarks[5]
    middle_mcp = world_landmarks[9]
    pinky_mcp = world_landmarks[17]

    # Roll vector across knuckles: orient left-to-right so left and right hands share sign.
    kx = float(pinky_mcp.x) - float(index_mcp.x)
    ky = float(pinky_mcp.y) - float(index_mcp.y)
    kz = float(pinky_mcp.z) - float(index_mcp.z)
    if kx < 0.0:
        kx, ky, kz = -kx, -ky, -kz

    roll_horiz = max(math.hypot(kx, kz), 1e-6)
    roll_deg = math.degrees(math.atan2(ky, roll_horiz))

    # Pitch vector from wrist to middle MCP: +Y is down, so upward tilt is -py.
    px = float(middle_mcp.x) - float(wrist.x)
    py = float(middle_mcp.y) - float(wrist.y)
    pz = float(middle_mcp.z) - float(wrist.z)
    pitch_horiz = max(math.hypot(px, pz), 1e-6)
    pitch_deg = math.degrees(math.atan2(-py, pitch_horiz))

    return pitch_deg, roll_deg


def map_wrist_throttle(wrist_y: float, top_y: float, bottom_y: float) -> float:
    """Map normalized 2D wrist Y (0=top, 1=bottom) linearly into [0.0, 1.0]."""
    span = max(bottom_y - top_y, 1e-6)
    normalized = (bottom_y - float(wrist_y)) / span
    return clamp(normalized, 0.0, 1.0)


def format_udp_packet(pitch: float, roll: float, yaw: float, throttle: float) -> bytes:
    """Format normalized controls as UTF-8 'pitch,roll,yaw,throttle'."""
    p = clamp(pitch, -1.0, 1.0)
    r = clamp(roll, -1.0, 1.0)
    y = clamp(yaw, -1.0, 1.0)
    t = clamp(throttle, 0.0, 1.0)
    return f"{p:.4f},{r:.4f},{y:.4f},{t:.4f}".encode("utf-8")


class HandControlProcessor:
    """Converts 3D/2D hand landmarks into smoothed, calibrated UAV controls."""

    def __init__(self, config: ControllerConfig | None = None) -> None:
        self.config = config if config is not None else ControllerConfig()
        self.calibration = CalibrationState()
        self._last_raw_pitch_deg = 0.0
        self._last_raw_roll_deg = 0.0
        self._last_hand_detected = False
        self._has_smoothed = False
        self._pitch = 0.0
        self._roll = 0.0
        self._throttle = 0.0

    def calibrate(self) -> bool:
        """Capture current palm pitch and roll as neutral 0.0, 0.0 reference."""
        if not self._last_hand_detected:
            return False
        self.calibration.neutral_pitch_deg = self._last_raw_pitch_deg
        self.calibration.neutral_roll_deg = self._last_raw_roll_deg
        self.calibration.calibrated = True
        return True

    def update_from_landmarks(
        self,
        world_landmarks: Sequence[Any],
        image_landmarks: Sequence[Any],
    ) -> ControlSample:
        raw_pitch_deg, raw_roll_deg = compute_palm_orientation_deg(world_landmarks)
        self._last_raw_pitch_deg = raw_pitch_deg
        self._last_raw_roll_deg = raw_roll_deg
        self._last_hand_detected = True

        rel_pitch_deg = raw_pitch_deg - self.calibration.neutral_pitch_deg
        rel_roll_deg = raw_roll_deg - self.calibration.neutral_roll_deg

        target_pitch = clamp(rel_pitch_deg / max(self.config.pitch_max_deg, 1.0), -1.0, 1.0)
        target_roll = clamp(rel_roll_deg / max(self.config.roll_max_deg, 1.0), -1.0, 1.0)
        target_throttle = map_wrist_throttle(
            float(image_landmarks[0].y),
            self.config.throttle_top_y,
            self.config.throttle_bottom_y,
        )

        alpha = clamp(self.config.ema_alpha, 0.01, 1.0)
        if not self._has_smoothed:
            self._pitch = target_pitch
            self._roll = target_roll
            self._throttle = target_throttle
            self._has_smoothed = True
        else:
            self._pitch += (target_pitch - self._pitch) * alpha
            self._roll += (target_roll - self._roll) * alpha
            self._throttle += (target_throttle - self._throttle) * alpha

        return ControlSample(
            pitch=clamp(self._pitch, -1.0, 1.0),
            roll=clamp(self._roll, -1.0, 1.0),
            yaw=0.0,
            throttle=clamp(self._throttle, 0.0, 1.0),
            raw_pitch_deg=raw_pitch_deg,
            raw_roll_deg=raw_roll_deg,
            hand_detected=True,
        )

    def update_no_hand(self) -> ControlSample:
        self._last_hand_detected = False
        self._pitch *= 0.85
        self._roll *= 0.85
        if abs(self._pitch) < 1e-3:
            self._pitch = 0.0
        if abs(self._roll) < 1e-3:
            self._roll = 0.0

        return ControlSample(
            pitch=self._pitch,
            roll=self._roll,
            yaw=0.0,
            throttle=self._throttle,
            raw_pitch_deg=self._last_raw_pitch_deg,
            raw_roll_deg=self._last_raw_roll_deg,
            hand_detected=False,
        )


class UdpControlSender:
    """Thin UTF-8 UDP sender targeting Airframe's VisionUdpInput endpoint."""

    def __init__(self, host: str, port: int) -> None:
        self.host = host
        self.port = port
        self._socket = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)

    def send(self, sample: ControlSample) -> int:
        payload = format_udp_packet(
            sample.pitch,
            sample.roll,
            sample.yaw,
            sample.throttle,
        )
        return self._socket.sendto(payload, (self.host, self.port))

    def close(self) -> None:
        self._socket.close()


def _load_vision_dependencies() -> tuple[Any, Any]:
    try:
        import cv2
        import mediapipe as mp
        import numpy as _np  # noqa: F401
    except ImportError as exc:
        raise RuntimeError(
            "Missing Python vision dependencies. Run: pip install -r vision/requirements.txt"
        ) from exc

    if not hasattr(mp, "solutions") or not hasattr(mp.solutions, "hands"):
        raise RuntimeError(
            "Installed mediapipe package lacks mp.solutions.hands; "
            "install mediapipe==0.10.21 via vision/requirements.txt."
        )
    return cv2, mp


def _draw_horizontal_meter(
    cv2: Any,
    frame: Any,
    x: int,
    y: int,
    width: int,
    height: int,
    value: float,
    label: str,
    fill_color: tuple[int, int, int],
    border_color: tuple[int, int, int],
    bg_color: tuple[int, int, int],
    text_color: tuple[int, int, int],
    tick_color: tuple[int, int, int],
) -> None:
    cv2.putText(
        frame,
        f"{label}: {value:+.2f}",
        (x, y - 6),
        cv2.FONT_HERSHEY_SIMPLEX,
        0.44,
        text_color,
        1,
        cv2.LINE_AA,
    )
    cv2.rectangle(frame, (x, y), (x + width, y + height), bg_color, -1)

    center_x = x + width // 2
    half_w = max(1, (width - 2) // 2)
    fill_x = center_x + int(round(clamp(value, -1.0, 1.0) * half_w))
    left_x = min(center_x, fill_x)
    right_x = max(center_x, fill_x)
    if right_x > left_x:
        cv2.rectangle(frame, (left_x, y + 1), (right_x, y + height - 1), fill_color, -1)

    cv2.line(frame, (center_x, y + 1), (center_x, y + height - 1), tick_color, 1)
    cv2.rectangle(frame, (x, y), (x + width, y + height), border_color, 1)


def draw_debug_overlay(
    cv2: Any,
    mp_hands: Any,
    frame: Any,
    image_landmarks: Sequence[Any] | None,
    sample: ControlSample,
    calibration: CalibrationState,
    config: ControllerConfig,
    fps: float,
) -> None:
    """Render utilitarian matte GCS debug HUD over mirrored webcam feed."""
    # BGR palette matching AGENTS.md (#181A1F, #22252B, #32363F, aviation green/amber/blue)
    col_bg_dark = (31, 26, 24)
    col_bg_panel = (43, 37, 34)
    col_border = (63, 54, 50)
    col_text = (236, 232, 230)
    col_muted = (158, 145, 139)
    col_green = (98, 150, 69)
    col_amber = (46, 138, 201)
    col_blue = (167, 123, 74)
    col_skeleton = (126, 118, 108)

    h, w = frame.shape[:2]
    top_h = 36
    bottom_h = 72

    # 1. Right-side active throttle zone guide & vertical bar
    zone_top = int(clamp(config.throttle_top_y, 0.05, 0.90) * h)
    zone_bot = int(clamp(config.throttle_bottom_y, 0.10, 0.95) * h)
    zone_top = max(top_h + 10, zone_top)
    zone_bot = min(h - bottom_h - 10, max(zone_top + 24, zone_bot))
    bar_w = 14
    bar_x = w - 34

    cv2.rectangle(frame, (bar_x, zone_top), (bar_x + bar_w, zone_bot), col_bg_dark, -1)
    fill_h = int(round(clamp(sample.throttle, 0.0, 1.0) * (zone_bot - zone_top - 2)))
    if fill_h > 0:
        cv2.rectangle(
            frame,
            (bar_x + 1, zone_bot - 1 - fill_h),
            (bar_x + bar_w - 1, zone_bot - 1),
            col_green,
            -1,
        )
    cv2.rectangle(frame, (bar_x, zone_top), (bar_x + bar_w, zone_bot), col_border, 1)
    cv2.line(frame, (bar_x - 8, zone_top), (bar_x, zone_top), col_muted, 1)
    cv2.line(frame, (bar_x - 8, zone_bot), (bar_x, zone_bot), col_muted, 1)
    cv2.putText(
        frame,
        "THR",
        (bar_x - 6, zone_top - 6),
        cv2.FONT_HERSHEY_SIMPLEX,
        0.38,
        col_muted,
        1,
        cv2.LINE_AA,
    )

    # 2. Hand landmarks & primary pitch/roll vectors
    if image_landmarks is not None and len(image_landmarks) >= 21:
        points = [
            (
                int(clamp(float(lm.x), 0.0, 1.0) * (w - 1)),
                int(clamp(float(lm.y), 0.0, 1.0) * (h - 1)),
            )
            for lm in image_landmarks
        ]
        for start_idx, end_idx in mp_hands.HAND_CONNECTIONS:
            cv2.line(frame, points[start_idx], points[end_idx], col_skeleton, 1, cv2.LINE_AA)

        # Highlight pitch centerline (#0 -> #9) and roll knuckle axis (#5 -> #17)
        cv2.line(frame, points[0], points[9], col_blue, 2, cv2.LINE_AA)
        cv2.line(frame, points[5], points[17], col_green, 2, cv2.LINE_AA)

        for pt in points:
            cv2.circle(frame, pt, 2, col_text, -1, cv2.LINE_AA)

        # Wrist Y throttle marker aligned horizontally with throttle bar
        wrist_y = int(clamp(points[0][1], zone_top, zone_bot))
        cv2.line(frame, (bar_x - 10, wrist_y), (bar_x - 2, wrist_y), col_text, 2)

    # 3. Top matte status bar
    cv2.rectangle(frame, (0, 0), (w, top_h), col_bg_dark, -1)
    cv2.line(frame, (0, top_h), (w, top_h), col_border, 1)

    cv2.putText(
        frame,
        "AIRFRAME VISION",
        (12, 23),
        cv2.FONT_HERSHEY_SIMPLEX,
        0.50,
        col_text,
        1,
        cv2.LINE_AA,
    )

    track_text = "HAND LOCKED" if sample.hand_detected else "NO HAND (TX PAUSED)"
    track_col = col_green if sample.hand_detected else col_amber
    cv2.putText(
        frame,
        track_text,
        (170, 23),
        cv2.FONT_HERSHEY_SIMPLEX,
        0.44,
        track_col,
        1,
        cv2.LINE_AA,
    )

    cal_text = "CALIBRATED" if calibration.calibrated else "UNCALIBRATED"
    cal_col = col_green if calibration.calibrated else col_amber
    cv2.putText(
        frame,
        cal_text,
        (355, 23),
        cv2.FONT_HERSHEY_SIMPLEX,
        0.44,
        cal_col,
        1,
        cv2.LINE_AA,
    )

    right_info = f"UDP {config.host}:{config.port} | {fps:4.1f} FPS"
    cv2.putText(
        frame,
        right_info,
        (max(460, w - 225), 23),
        cv2.FONT_HERSHEY_SIMPLEX,
        0.42,
        col_muted,
        1,
        cv2.LINE_AA,
    )

    # 4. Bottom matte telemetry & hotkey bar
    top_y = h - bottom_h
    cv2.rectangle(frame, (0, top_y), (w, h), col_bg_dark, -1)
    cv2.line(frame, (0, top_y), (w, top_y), col_border, 1)

    meter_w = max(110, min(170, (w - 230) // 2))
    _draw_horizontal_meter(
        cv2,
        frame,
        14,
        top_y + 24,
        meter_w,
        12,
        sample.pitch,
        "PITCH",
        col_blue,
        col_border,
        col_bg_panel,
        col_text,
        col_muted,
    )
    _draw_horizontal_meter(
        cv2,
        frame,
        28 + meter_w,
        top_y + 24,
        meter_w,
        12,
        sample.roll,
        "ROLL",
        col_blue,
        col_border,
        col_bg_panel,
        col_text,
        col_muted,
    )

    thr_x = 46 + meter_w * 2
    thr_pct = int(round(sample.throttle * 100.0))
    cv2.putText(
        frame,
        f"THROTTLE: {thr_pct:3d}%  YAW: {sample.yaw:+.2f}",
        (thr_x, top_y + 33),
        cv2.FONT_HERSHEY_SIMPLEX,
        0.44,
        col_text,
        1,
        cv2.LINE_AA,
    )

    cv2.putText(
        frame,
        "C: Calibrate Neutral   |   Q / ESC: Quit",
        (14, h - 11),
        cv2.FONT_HERSHEY_SIMPLEX,
        0.42,
        col_muted,
        1,
        cv2.LINE_AA,
    )


def parse_args(argv: Sequence[str] | None = None) -> ControllerConfig:
    parser = argparse.ArgumentParser(
        description="Stream one-handed MediaPipe palm orientation over localhost UDP."
    )
    parser.add_argument("--host", default="127.0.0.1", help="Target UDP host (default: 127.0.0.1)")
    parser.add_argument("--port", type=int, default=5005, help="Target UDP port (default: 5005)")
    parser.add_argument("--camera", type=int, default=0, help="OpenCV webcam index (default: 0)")
    parser.add_argument(
        "--alpha",
        type=float,
        default=0.35,
        help="Exponential smoothing factor in (0, 1] (default: 0.35)",
    )
    args = parser.parse_args(argv)
    return ControllerConfig(
        host=args.host,
        port=args.port,
        camera_index=args.camera,
        ema_alpha=clamp(args.alpha, 0.01, 1.0),
    )


def run_controller(config: ControllerConfig) -> int:
    cv2, mp = _load_vision_dependencies()
    mp_hands = mp.solutions.hands

    cap = cv2.VideoCapture(config.camera_index)
    if not cap.isOpened():
        print(f"Error: Unable to open webcam index {config.camera_index}", file=sys.stderr)
        return 1

    processor = HandControlProcessor(config)
    sender = UdpControlSender(config.host, config.port)
    hands = mp_hands.Hands(
        static_image_mode=False,
        max_num_hands=1,
        model_complexity=1,
        min_detection_confidence=0.6,
        min_tracking_confidence=0.6,
    )

    window_name = "Airframe Vision Controller"
    prev_time = time.perf_counter()
    fps = 0.0

    try:
        while True:
            ok, raw_frame = cap.read()
            if not ok:
                print("Warning: Failed to grab webcam frame; retrying...", file=sys.stderr)
                time.sleep(0.02)
                continue

            frame = cv2.flip(raw_frame, 1)
            rgb_frame = cv2.cvtColor(frame, cv2.COLOR_BGR2RGB)
            rgb_frame.flags.writeable = False
            results = hands.process(rgb_frame)
            rgb_frame.flags.writeable = True

            image_landmarks = None
            if results.multi_hand_world_landmarks and results.multi_hand_landmarks:
                world_landmarks = results.multi_hand_world_landmarks[0].landmark
                image_landmarks = results.multi_hand_landmarks[0].landmark
                sample = processor.update_from_landmarks(world_landmarks, image_landmarks)
                sender.send(sample)
            else:
                sample = processor.update_no_hand()

            now = time.perf_counter()
            dt = max(now - prev_time, 1e-4)
            prev_time = now
            inst_fps = 1.0 / dt
            fps = inst_fps if fps == 0.0 else (fps * 0.85 + inst_fps * 0.15)

            draw_debug_overlay(
                cv2,
                mp_hands,
                frame,
                image_landmarks,
                sample,
                processor.calibration,
                config,
                fps,
            )
            cv2.imshow(window_name, frame)

            key = cv2.waitKey(1) & 0xFF
            if key in (ord("q"), ord("Q"), 27):
                break
            if key in (ord("c"), ord("C")):
                processor.calibrate()
    finally:
        hands.close()
        cap.release()
        sender.close()
        cv2.destroyAllWindows()

    return 0


def main(argv: Sequence[str] | None = None) -> int:
    config = parse_args(argv)
    try:
        return run_controller(config)
    except RuntimeError as exc:
        print(f"Error: {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
