"""One-handed webcam UAV flight controller (Toy Plane Mode) over localhost UDP."""

from __future__ import annotations

import argparse
from dataclasses import dataclass
from enum import Enum
import math
import socket
import sys
import time
from typing import Any, Sequence

# Tuning constants
NOSE_PITCH_DOWN_RANGE = 0.6
NOSE_PITCH_UP_RANGE = 1.35
PITCH_DEADZONE = 0.08
MIN_PALM_WIDTH = 0.05
ROLL_MAX_DEG = 45.0
HEIGHT_PITCH_HALF_SPAN_Y = 0.25
DEFAULT_THROTTLE = 0.5
DEFAULT_EMA_ALPHA = 0.35

# Embedded preview stream & remote command constants
PREVIEW_WIDTH = 320
PREVIEW_HEIGHT = 180
PREVIEW_JPEG_QUALITY = 70
PREVIEW_MAX_BYTES = 60000
DEFAULT_VIDEO_PORT = 5006
DEFAULT_COMMAND_PORT = 5007


class PitchMode(str, Enum):
    NOSE_TILT = "nose-tilt"
    HEIGHT = "height"

    def label(self) -> str:
        if self is PitchMode.NOSE_TILT:
            return "PITCH: NOSE-TILT"
        return "PITCH: HEIGHT"


def clamp(value: float, low: float, high: float) -> float:
    return max(low, min(high, value))


def apply_deadzone(value: float, deadzone: float) -> float:
    """Zero small deflections inside deadzone and rescale the remaining range smoothly."""
    clamped = clamp(float(value), -1.0, 1.0)
    dz = clamp(float(deadzone), 0.0, 0.95)
    if dz <= 0.0:
        return clamped
    mag = abs(clamped)
    if mag <= dz:
        return 0.0
    rescaled = (mag - dz) / max(1.0 - dz, 1e-6)
    return rescaled if clamped >= 0.0 else -rescaled


@dataclass
class ControllerConfig:
    host: str = "127.0.0.1"
    port: int = 5005
    video_port: int = DEFAULT_VIDEO_PORT
    command_port: int = DEFAULT_COMMAND_PORT
    camera_index: int = 0
    pitch_mode: PitchMode = PitchMode.NOSE_TILT
    nose_pitch_down_range: float = NOSE_PITCH_DOWN_RANGE
    nose_pitch_up_range: float = NOSE_PITCH_UP_RANGE
    pitch_deadzone: float = PITCH_DEADZONE
    min_palm_width: float = MIN_PALM_WIDTH
    roll_max_deg: float = ROLL_MAX_DEG
    pitch_half_span_y: float = HEIGHT_PITCH_HALF_SPAN_Y
    default_throttle: float = DEFAULT_THROTTLE
    ema_alpha: float = DEFAULT_EMA_ALPHA
    no_window: bool = False
    jpeg_quality: int = PREVIEW_JPEG_QUALITY


@dataclass
class CalibrationState:
    calibrated: bool = False
    neutral_roll_deg: float = 0.0
    neutral_nose_pitch: float = 0.0
    neutral_pitch_y: float = 0.50


@dataclass
class ControlSample:
    pitch: float = 0.0
    roll: float = 0.0
    yaw: float = 0.0
    throttle: float = DEFAULT_THROTTLE
    raw_roll_deg: float = 0.0
    raw_nose_pitch: float = 0.0
    palm_y: float = 0.50
    pitch_mode: PitchMode = PitchMode.NOSE_TILT
    hand_detected: bool = False


def compute_knuckle_roll_deg(
    image_landmarks: Sequence[Any],
    aspect_ratio: float = 1.0,
) -> float:
    """Return 2D knuckle roll angle in degrees from #5 (Index MCP) to #17 (Pinky MCP).

    Image coordinates have +X right and +Y down. Multiplying dx by aspect_ratio (W/H)
    keeps angles isotropic on widescreen webcams. The knuckle vector is oriented
    left-to-right so left and right hands share identical bank sign without +/-180 wrap.
    """
    if len(image_landmarks) < 18:
        raise ValueError("Expected 21 MediaPipe hand landmarks")

    index_mcp = image_landmarks[5]
    pinky_mcp = image_landmarks[17]

    dx = (float(pinky_mcp.x) - float(index_mcp.x)) * max(aspect_ratio, 1e-4)
    dy = float(pinky_mcp.y) - float(index_mcp.y)
    if dx < 0.0:
        dx, dy = -dx, -dy

    return math.degrees(math.atan2(dy, max(dx, 1e-6)))


def compute_avg_central_fingertips(image_landmarks: Sequence[Any]) -> tuple[float, float]:
    """Return average 2D (x, y) of Index Tip (#8), Middle Tip (#12), and Ring Tip (#16)."""
    if len(image_landmarks) < 17:
        raise ValueError("Expected at least 17 MediaPipe hand landmarks")
    avg_x = (
        float(image_landmarks[8].x)
        + float(image_landmarks[12].x)
        + float(image_landmarks[16].x)
    ) / 3.0
    avg_y = (
        float(image_landmarks[8].y)
        + float(image_landmarks[12].y)
        + float(image_landmarks[16].y)
    ) / 3.0
    return avg_x, avg_y


def compute_palm_width_2d(
    image_landmarks: Sequence[Any],
    min_width: float = MIN_PALM_WIDTH,
) -> float:
    """Return 2D Euclidean distance between Index MCP (#5) and Pinky MCP (#17)."""
    if len(image_landmarks) < 18:
        raise ValueError("Expected 21 MediaPipe hand landmarks")
    dx = float(image_landmarks[17].x) - float(image_landmarks[5].x)
    dy = float(image_landmarks[17].y) - float(image_landmarks[5].y)
    return max(math.hypot(dx, dy), max(min_width, 1e-4))


def compute_nose_tilt_pitch_raw(
    image_landmarks: Sequence[Any],
    min_width: float = MIN_PALM_WIDTH,
) -> float:
    """Return scale-normalized 2D nose-tilt ratio: (wrist.y - avg_tips.y) / palm_width."""
    _, avg_tips_y = compute_avg_central_fingertips(image_landmarks)
    palm_width = compute_palm_width_2d(image_landmarks, min_width)
    return (float(image_landmarks[0].y) - avg_tips_y) / palm_width


def map_nose_tilt_to_pitch(
    raw_nose_pitch: float,
    neutral_nose_pitch: float,
    up_range: float = NOSE_PITCH_UP_RANGE,
    down_range: float = NOSE_PITCH_DOWN_RANGE,
    deadzone: float = PITCH_DEADZONE,
) -> float:
    """Scale asymmetric nose-tilt ratio offset relative to neutral into [-1.0, 1.0]."""
    delta = float(raw_nose_pitch) - float(neutral_nose_pitch)
    if delta > 0.0:
        scaled = delta / max(up_range, 1e-4)
    elif delta < 0.0:
        scaled = delta / max(down_range, 1e-4)
    else:
        scaled = 0.0
    return apply_deadzone(clamp(scaled, -1.0, 1.0), deadzone)


def compute_palm_center_y(image_landmarks: Sequence[Any]) -> float:
    """Return normalized 2D vertical palm center (midpoint of Wrist #0 and Middle MCP #9)."""
    if len(image_landmarks) < 10:
        raise ValueError("Expected at least 10 MediaPipe hand landmarks")
    return 0.5 * (float(image_landmarks[0].y) + float(image_landmarks[9].y))


def map_height_to_pitch(palm_y: float, neutral_y: float, half_span_y: float) -> float:
    """Map palm vertical screen height relative to neutral_y into [-1.0, 1.0]."""
    span = max(half_span_y, 1e-4)
    return clamp((float(neutral_y) - float(palm_y)) / span, -1.0, 1.0)


def format_udp_packet(pitch: float, roll: float, yaw: float, throttle: float) -> bytes:
    """Format normalized controls as UTF-8 'pitch,roll,yaw,throttle'."""
    p = clamp(pitch, -1.0, 1.0)
    r = clamp(roll, -1.0, 1.0)
    y = clamp(yaw, -1.0, 1.0)
    t = clamp(throttle, 0.0, 1.0)
    return f"{p:.4f},{r:.4f},{y:.4f},{t:.4f}".encode("utf-8")


class HandControlProcessor:
    """Converts 2D hand landmarks into smoothed, calibrated UAV controls."""

    def __init__(self, config: ControllerConfig | None = None) -> None:
        self.config = config if config is not None else ControllerConfig()
        self.calibration = CalibrationState()
        self.pitch_mode: PitchMode = self.config.pitch_mode
        self._last_raw_roll_deg = 0.0
        self._last_raw_nose_pitch = 0.0
        self._last_palm_y = 0.50
        self._last_hand_detected = False
        self._has_smoothed = False
        self._pitch = 0.0
        self._roll = 0.0

    def toggle_pitch_mode(self) -> PitchMode:
        """Toggle between Nose-Tilt Pitch (default) and Height Pitch."""
        self.pitch_mode = (
            PitchMode.HEIGHT
            if self.pitch_mode is PitchMode.NOSE_TILT
            else PitchMode.NOSE_TILT
        )
        return self.pitch_mode

    def calibrate(self) -> bool:
        """Capture neutral offsets for Roll, Nose-Tilt Pitch, and Height Pitch."""
        if not self._last_hand_detected:
            return False
        self.calibration.neutral_roll_deg = self._last_raw_roll_deg
        self.calibration.neutral_nose_pitch = self._last_raw_nose_pitch
        self.calibration.neutral_pitch_y = clamp(self._last_palm_y, 0.05, 0.95)
        self.calibration.calibrated = True
        return True

    def update_from_landmarks(
        self,
        image_landmarks: Sequence[Any],
        aspect_ratio: float = 1.0,
    ) -> ControlSample:
        raw_roll_deg = compute_knuckle_roll_deg(image_landmarks, aspect_ratio)
        raw_nose_pitch = compute_nose_tilt_pitch_raw(
            image_landmarks,
            self.config.min_palm_width,
        )
        palm_y = compute_palm_center_y(image_landmarks)

        self._last_raw_roll_deg = raw_roll_deg
        self._last_raw_nose_pitch = raw_nose_pitch
        self._last_palm_y = palm_y
        self._last_hand_detected = True

        rel_roll_deg = raw_roll_deg - self.calibration.neutral_roll_deg
        target_roll = clamp(rel_roll_deg / max(self.config.roll_max_deg, 1.0), -1.0, 1.0)

        if self.pitch_mode is PitchMode.NOSE_TILT:
            target_pitch = map_nose_tilt_to_pitch(
                raw_nose_pitch,
                self.calibration.neutral_nose_pitch,
                self.config.nose_pitch_up_range,
                self.config.nose_pitch_down_range,
                self.config.pitch_deadzone,
            )
        else:
            target_pitch = map_height_to_pitch(
                palm_y,
                self.calibration.neutral_pitch_y,
                self.config.pitch_half_span_y,
            )

        alpha = clamp(self.config.ema_alpha, 0.01, 1.0)
        if not self._has_smoothed:
            self._pitch = target_pitch
            self._roll = target_roll
            self._has_smoothed = True
        else:
            self._pitch += (target_pitch - self._pitch) * alpha
            self._roll += (target_roll - self._roll) * alpha

        return ControlSample(
            pitch=clamp(self._pitch, -1.0, 1.0),
            roll=clamp(self._roll, -1.0, 1.0),
            yaw=0.0,
            throttle=clamp(self.config.default_throttle, 0.0, 1.0),
            raw_roll_deg=raw_roll_deg,
            raw_nose_pitch=raw_nose_pitch,
            palm_y=palm_y,
            pitch_mode=self.pitch_mode,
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
            throttle=clamp(self.config.default_throttle, 0.0, 1.0),
            raw_roll_deg=self._last_raw_roll_deg,
            raw_nose_pitch=self._last_raw_nose_pitch,
            palm_y=self._last_palm_y,
            pitch_mode=self.pitch_mode,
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


class UdpFrameSender:
    """Encodes annotated preview frames as 320x180 JPEGs and streams over localhost UDP."""

    def __init__(
        self,
        host: str,
        port: int,
        width: int = PREVIEW_WIDTH,
        height: int = PREVIEW_HEIGHT,
        quality: int = PREVIEW_JPEG_QUALITY,
        max_bytes: int = PREVIEW_MAX_BYTES,
    ) -> None:
        self.host = host
        self.port = port
        self.width = width
        self.height = height
        self.quality = quality
        self.max_bytes = max_bytes
        self.dropped_frames = 0
        self.frames_sent = 0
        self._socket: socket.socket | None = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)

    def encode_frame(self, cv2: Any, frame: Any) -> bytes | None:
        """Resize to target preview dimensions and encode as size-bounded JPEG bytes."""
        resized = cv2.resize(frame, (self.width, self.height), interpolation=cv2.INTER_AREA)
        jpeg_quality = int(clamp(float(self.quality), 10.0, 95.0))
        ok, encoded = cv2.imencode(
            ".jpg",
            resized,
            [int(cv2.IMWRITE_JPEG_QUALITY), jpeg_quality],
        )
        if not ok:
            return None
        payload = encoded.tobytes()
        if len(payload) == 0 or len(payload) > self.max_bytes:
            self.dropped_frames += 1
            return None
        return payload

    def send_frame(self, cv2: Any, frame: Any) -> bool:
        """Encode and transmit one JPEG datagram if it fits within max_bytes."""
        if self._socket is None:
            return False
        payload = self.encode_frame(cv2, frame)
        if payload is None:
            return False
        try:
            self._socket.sendto(payload, (self.host, self.port))
        except OSError:
            return False
        self.frames_sent += 1
        return True

    def close(self) -> None:
        if self._socket is not None:
            self._socket.close()
            self._socket = None


class UdpCommandListener:
    """Non-blocking localhost UDP listener for remote CALIBRATE / TOGGLE_MODE commands."""

    def __init__(self, host: str, port: int) -> None:
        self.host = host
        self.port = port
        self._socket: socket.socket | None = None
        sock: socket.socket | None = None
        try:
            sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
            sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
            sock.bind((host, port))
            sock.setblocking(False)
            self._socket = sock
        except OSError as exc:
            print(
                f"Warning: Unable to bind UDP command listener on {host}:{port}: {exc}",
                file=sys.stderr,
            )
            if sock is not None:
                sock.close()
            self._socket = None

    def poll_commands(self, max_packets: int = 32) -> list[str]:
        """Drain queued remote UDP text commands without blocking."""
        if self._socket is None:
            return []
        commands: list[str] = []
        for _ in range(max_packets):
            try:
                data, _ = self._socket.recvfrom(256)
            except BlockingIOError:
                break
            except ConnectionResetError:
                continue
            except OSError:
                break
            cmd = data.decode("utf-8", errors="ignore").strip().upper()
            if cmd:
                commands.append(cmd)
        return commands

    def close(self) -> None:
        if self._socket is not None:
            self._socket.close()
            self._socket = None


def handle_remote_command(processor: HandControlProcessor, command: str) -> str | None:
    """Apply a remote Airframe GCS control command to the HandControlProcessor."""
    cmd = command.strip().upper()
    if cmd == "CALIBRATE":
        processor.calibrate()
        return "CALIBRATE"
    if cmd == "TOGGLE_MODE":
        processor.toggle_pitch_mode()
        return "TOGGLE_MODE"
    return None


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


def _draw_dashed_horizontal_line(
    cv2: Any,
    frame: Any,
    x_start: int,
    x_end: int,
    y: int,
    color: tuple[int, int, int],
    dash_len: int = 12,
    gap_len: int = 8,
) -> None:
    x = x_start
    step = dash_len + gap_len
    while x < x_end:
        seg_end = min(x + dash_len, x_end)
        cv2.line(frame, (x, y), (seg_end, y), color, 1, cv2.LINE_AA)
        x += step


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

    neutral_y_px = int(round(clamp(calibration.neutral_pitch_y, 0.05, 0.95) * (h - 1)))
    neutral_y_px = max(top_h + 14, min(h - bottom_h - 14, neutral_y_px))

    # 1. Height-mode reference line (hidden when in NOSE-TILT mode)
    if sample.pitch_mode is PitchMode.HEIGHT:
        ref_color = col_green if calibration.calibrated else col_amber
        _draw_dashed_horizontal_line(cv2, frame, 12, w - 12, neutral_y_px, ref_color)
        cv2.putText(
            frame,
            "NEUTRAL PITCH",
            (14, max(top_h + 14, neutral_y_px - 6)),
            cv2.FONT_HERSHEY_SIMPLEX,
            0.38,
            ref_color,
            1,
            cv2.LINE_AA,
        )

        span_px = int(round(config.pitch_half_span_y * h))
        top_limit_px = max(top_h + 8, neutral_y_px - span_px)
        bot_limit_px = min(h - bottom_h - 8, neutral_y_px + span_px)
        cv2.line(frame, (w - 28, top_limit_px), (w - 12, top_limit_px), col_muted, 1)
        cv2.line(frame, (w - 28, bot_limit_px), (w - 12, bot_limit_px), col_muted, 1)
        cv2.putText(
            frame,
            "+1",
            (w - 48, top_limit_px + 4),
            cv2.FONT_HERSHEY_SIMPLEX,
            0.36,
            col_muted,
            1,
            cv2.LINE_AA,
        )
        cv2.putText(
            frame,
            "-1",
            (w - 48, bot_limit_px + 4),
            cv2.FONT_HERSHEY_SIMPLEX,
            0.36,
            col_muted,
            1,
            cv2.LINE_AA,
        )

    # 2. Hand landmarks, knuckle roll axis, and active pitch visual cue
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

        # Knuckle roll axis (#5 -> #17)
        cv2.line(frame, points[5], points[17], col_green, 2, cv2.LINE_AA)

        if sample.pitch_mode is PitchMode.NOSE_TILT:
            avg_x_norm, avg_y_norm = compute_avg_central_fingertips(image_landmarks)
            avg_tip_pt = (
                int(clamp(avg_x_norm, 0.0, 1.0) * (w - 1)),
                int(clamp(avg_y_norm, 0.0, 1.0) * (h - 1)),
            )
            wrist_pt = points[0]
            cv2.line(frame, wrist_pt, avg_tip_pt, col_blue, 2, cv2.LINE_AA)
            cv2.circle(frame, wrist_pt, 4, col_text, 1, cv2.LINE_AA)
            cv2.circle(frame, avg_tip_pt, 4, col_blue, -1, cv2.LINE_AA)
        else:
            palm_cx = (points[0][0] + points[9][0]) // 2
            palm_cy = max(top_h + 4, min(h - bottom_h - 4, (points[0][1] + points[9][1]) // 2))
            cv2.line(frame, (palm_cx, neutral_y_px), (palm_cx, palm_cy), col_blue, 2, cv2.LINE_AA)
            cv2.line(frame, (palm_cx - 6, palm_cy), (palm_cx + 6, palm_cy), col_text, 1)
            cv2.circle(frame, (palm_cx, palm_cy), 3, col_blue, -1, cv2.LINE_AA)

        for pt in points:
            cv2.circle(frame, pt, 2, col_text, -1, cv2.LINE_AA)

    # 3. Top matte status bar
    cv2.rectangle(frame, (0, 0), (w, top_h), col_bg_dark, -1)
    cv2.line(frame, (0, top_h), (w, top_h), col_border, 1)

    mode_text = sample.pitch_mode.label()
    cv2.putText(
        frame,
        mode_text,
        (12, 23),
        cv2.FONT_HERSHEY_SIMPLEX,
        0.46,
        col_text,
        1,
        cv2.LINE_AA,
    )

    cal_text = "CALIBRATED" if calibration.calibrated else "PRESS C TO CALIBRATE"
    cal_col = col_green if calibration.calibrated else col_amber
    cv2.putText(
        frame,
        cal_text,
        (188, 23),
        cv2.FONT_HERSHEY_SIMPLEX,
        0.43,
        cal_col,
        1,
        cv2.LINE_AA,
    )

    right_info = f"UDP :{config.port} | {fps:4.1f} FPS"
    (info_w, _), _ = cv2.getTextSize(right_info, cv2.FONT_HERSHEY_SIMPLEX, 0.42, 1)
    cv2.putText(
        frame,
        right_info,
        (max(390, w - info_w - 12), 23),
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

    meter_w = max(110, min(165, (w - 250) // 2))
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

    status_x = 44 + meter_w * 2
    track_text = "HAND LOCKED" if sample.hand_detected else "NO HAND (TX PAUSED)"
    track_col = col_green if sample.hand_detected else col_amber
    cv2.putText(
        frame,
        track_text,
        (status_x, top_y + 20),
        cv2.FONT_HERSHEY_SIMPLEX,
        0.42,
        track_col,
        1,
        cv2.LINE_AA,
    )

    thr_pct = int(round(sample.throttle * 100.0))
    cv2.putText(
        frame,
        f"THR: {thr_pct:3d}%  YAW: {sample.yaw:+.2f}",
        (status_x, top_y + 40),
        cv2.FONT_HERSHEY_SIMPLEX,
        0.42,
        col_text,
        1,
        cv2.LINE_AA,
    )

    cv2.putText(
        frame,
        "C: Calibrate Neutral  |  M: Toggle Pitch Mode  |  Q / ESC: Quit",
        (14, h - 11),
        cv2.FONT_HERSHEY_SIMPLEX,
        0.41,
        col_muted,
        1,
        cv2.LINE_AA,
    )


def parse_args(argv: Sequence[str] | None = None) -> ControllerConfig:
    parser = argparse.ArgumentParser(
        description="Stream Toy Plane Mode flat-hand UAV controls over localhost UDP."
    )
    parser.add_argument("--host", default="127.0.0.1", help="Target UDP host (default: 127.0.0.1)")
    parser.add_argument("--port", type=int, default=5005, help="Target UDP control port (default: 5005)")
    parser.add_argument(
        "--video-port",
        type=int,
        default=DEFAULT_VIDEO_PORT,
        help=f"Target UDP port for 320x180 JPEG preview frames (default: {DEFAULT_VIDEO_PORT})",
    )
    parser.add_argument(
        "--command-port",
        type=int,
        default=DEFAULT_COMMAND_PORT,
        help=f"Local UDP port for remote commands: CALIBRATE, TOGGLE_MODE (default: {DEFAULT_COMMAND_PORT})",
    )
    parser.add_argument(
        "--jpeg-quality",
        type=int,
        default=PREVIEW_JPEG_QUALITY,
        help=f"JPEG quality [10..95] for embedded preview frames (default: {PREVIEW_JPEG_QUALITY})",
    )
    parser.add_argument(
        "--no-window",
        action="store_true",
        default=False,
        help="Run headless without opening the external OpenCV preview window",
    )
    parser.add_argument("--camera", type=int, default=0, help="OpenCV webcam index (default: 0)")
    parser.add_argument(
        "--pitch-mode",
        choices=[m.value for m in PitchMode],
        default=PitchMode.NOSE_TILT.value,
        help="Initial pitch mode: nose-tilt (default) or height",
    )
    parser.add_argument(
        "--alpha",
        type=float,
        default=DEFAULT_EMA_ALPHA,
        help=f"Exponential smoothing factor in (0, 1] (default: {DEFAULT_EMA_ALPHA})",
    )
    parser.add_argument(
        "--throttle",
        type=float,
        default=DEFAULT_THROTTLE,
        help=f"Fixed default throttle sent in UDP packets [0..1] (default: {DEFAULT_THROTTLE})",
    )
    args = parser.parse_args(argv)
    return ControllerConfig(
        host=args.host,
        port=args.port,
        video_port=args.video_port,
        command_port=args.command_port,
        camera_index=args.camera,
        pitch_mode=PitchMode(args.pitch_mode),
        default_throttle=clamp(args.throttle, 0.0, 1.0),
        ema_alpha=clamp(args.alpha, 0.01, 1.0),
        no_window=bool(args.no_window),
        jpeg_quality=int(clamp(float(args.jpeg_quality), 10.0, 95.0)),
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
    frame_sender = UdpFrameSender(
        config.host,
        config.video_port,
        PREVIEW_WIDTH,
        PREVIEW_HEIGHT,
        config.jpeg_quality,
        PREVIEW_MAX_BYTES,
    )
    command_listener = UdpCommandListener(config.host, config.command_port)
    hands = mp_hands.Hands(
        static_image_mode=False,
        max_num_hands=1,
        model_complexity=1,
        min_detection_confidence=0.6,
        min_tracking_confidence=0.6,
    )

    window_name = "Airframe Vision Controller - Toy Plane Mode"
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
            h, w = frame.shape[:2]
            aspect_ratio = float(w) / max(float(h), 1.0)

            rgb_frame = cv2.cvtColor(frame, cv2.COLOR_BGR2RGB)
            rgb_frame.flags.writeable = False
            results = hands.process(rgb_frame)
            rgb_frame.flags.writeable = True

            image_landmarks = None
            if results.multi_hand_landmarks:
                image_landmarks = results.multi_hand_landmarks[0].landmark
                sample = processor.update_from_landmarks(image_landmarks, aspect_ratio)
                sender.send(sample)
            else:
                sample = processor.update_no_hand()

            for cmd in command_listener.poll_commands():
                action = handle_remote_command(processor, cmd)
                if action == "TOGGLE_MODE":
                    sample.pitch_mode = processor.pitch_mode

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
            frame_sender.send_frame(cv2, frame)

            if not config.no_window:
                cv2.imshow(window_name, frame)

                key = cv2.waitKey(1) & 0xFF
                if key in (ord("q"), ord("Q"), 27):
                    break
                if key in (ord("c"), ord("C")):
                    processor.calibrate()
                if key in (ord("m"), ord("M")):
                    processor.toggle_pitch_mode()
    except KeyboardInterrupt:
        pass
    finally:
        hands.close()
        cap.release()
        sender.close()
        frame_sender.close()
        command_listener.close()
        if not config.no_window:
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
