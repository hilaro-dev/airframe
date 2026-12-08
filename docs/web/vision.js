import { clamp } from './flight.js';

export const PitchMode = Object.freeze({
  NOSE_TILT: 'nose-tilt',
  HEIGHT: 'height',
});

export function pitchModeLabel(mode) {
  return mode === PitchMode.HEIGHT ? 'HEIGHT' : 'NOSE-TILT';
}

const NOSE_PITCH_DOWN_RANGE = 0.6;
const NOSE_PITCH_UP_RANGE = 1.35;
const MIN_PALM_WIDTH = 0.05;
const ROLL_MAX_DEG = 45.0;
const HEIGHT_PITCH_HALF_SPAN_Y = 0.25;
const DEFAULT_THROTTLE = 0.5;
const FAILSAFE_RETURN_RATE = 4.0;

const WASM_PATH = 'https://cdn.jsdelivr.net/npm/@mediapipe/tasks-vision@0.10.21/wasm';
const MODEL_PATH =
  'https://storage.googleapis.com/mediapipe-models/hand_landmarker/hand_landmarker/float16/latest/hand_landmarker.task';

const HAND_CONNECTIONS = [
  [0, 1], [1, 2], [2, 3], [3, 4],
  [0, 5], [5, 6], [6, 7], [7, 8],
  [5, 9], [9, 10], [10, 11], [11, 12],
  [9, 13], [13, 14], [14, 15], [15, 16],
  [13, 17], [17, 18], [18, 19], [19, 20],
  [0, 17],
];

export function applyDeadzone(value, deadzone) {
  const clamped = clamp(value, -1.0, 1.0);
  const dz = clamp(deadzone, 0.0, 0.95);
  if (dz <= 0.0) {
    return clamped;
  }
  const mag = Math.abs(clamped);
  if (mag <= dz) {
    return 0.0;
  }
  const rescaled = (mag - dz) / Math.max(1.0 - dz, 1e-6);
  return clamped >= 0.0 ? rescaled : -rescaled;
}

export function computeKnuckleRollDeg(landmarks, aspectRatio = 1.0) {
  const indexMcp = landmarks[5];
  const pinkyMcp = landmarks[17];
  let dx = (pinkyMcp.x - indexMcp.x) * Math.max(aspectRatio, 1e-4);
  let dy = pinkyMcp.y - indexMcp.y;
  if (dx < 0.0) {
    dx = -dx;
    dy = -dy;
  }
  return (Math.atan2(dy, Math.max(dx, 1e-6)) * 180) / Math.PI;
}

export function computeAvgCentralFingertips(landmarks) {
  return {
    x: (landmarks[8].x + landmarks[12].x + landmarks[16].x) / 3.0,
    y: (landmarks[8].y + landmarks[12].y + landmarks[16].y) / 3.0,
  };
}

export function computePalmWidth2D(landmarks, minWidth = MIN_PALM_WIDTH) {
  const dx = landmarks[17].x - landmarks[5].x;
  const dy = landmarks[17].y - landmarks[5].y;
  return Math.max(Math.hypot(dx, dy), Math.max(minWidth, 1e-4));
}

export function computeNoseTiltPitchRaw(landmarks, minWidth = MIN_PALM_WIDTH) {
  const avgTips = computeAvgCentralFingertips(landmarks);
  const palmWidth = computePalmWidth2D(landmarks, minWidth);
  return (landmarks[0].y - avgTips.y) / palmWidth;
}

export function mapNoseTiltToPitch(rawNosePitch, neutralNosePitch, deadzone) {
  const delta = rawNosePitch - neutralNosePitch;
  let scaled = 0.0;
  if (delta > 0.0) {
    scaled = delta / NOSE_PITCH_UP_RANGE;
  } else if (delta < 0.0) {
    scaled = delta / NOSE_PITCH_DOWN_RANGE;
  }
  return applyDeadzone(clamp(scaled, -1.0, 1.0), deadzone);
}

export function computePalmCenterY(landmarks) {
  return 0.5 * (landmarks[0].y + landmarks[9].y);
}

export function mapHeightToPitch(palmY, neutralY, halfSpanY, deadzone) {
  const span = Math.max(halfSpanY, 1e-4);
  return applyDeadzone(clamp((neutralY - palmY) / span, -1.0, 1.0), deadzone);
}

function moveToward(current, target, maxDelta) {
  if (maxDelta <= 0) {
    return current;
  }
  const diff = target - current;
  if (Math.abs(diff) <= maxDelta) {
    return target;
  }
  return current + (diff > 0 ? maxDelta : -maxDelta);
}

/**
 * Browser MediaPipe Tasks Vision HandLandmarker controller (Toy Plane Mode).
 */
export class VisionController {
  constructor(videoEl, canvasEl) {
    this.videoEl = videoEl;
    this.canvasEl = canvasEl;
    this.ctx = canvasEl.getContext('2d');

    this.config = {
      deadzone: 0.08,
      smoothing: 0.55,
      defaultThrottle: DEFAULT_THROTTLE,
    };

    this.pitchMode = PitchMode.NOSE_TILT;
    this.calibration = {
      calibrated: false,
      neutralRollDeg: 0.0,
      neutralNosePitch: 0.0,
      neutralPitchY: 0.50,
    };

    this.status = 'STOPPED';
    this.lastError = '';
    this.handDetected = false;
    this.trackingFps = 0.0;

    this.targetPitch = 0.0;
    this.targetRoll = 0.0;
    this.pitch = 0.0;
    this.roll = 0.0;
    this.yaw = 0.0;
    this.throttle = DEFAULT_THROTTLE;

    this._lastRawRollDeg = 0.0;
    this._lastRawNosePitch = 0.0;
    this._lastPalmY = 0.50;
    this._lastMirroredLandmarks = null;

    this._stream = null;
    this._landmarker = null;
    this._landmarkerPromise = null;
    this._running = false;
    this._starting = false;
    this._sessionToken = 0;
    this._lastVideoTime = -1;
    this._lastDetectTimestampMs = 0;
    this._lastFrameTimeMs = 0;

    this._drawPlaceholder('Camera feed off');
  }

  isRunning() {
    return this._running || this._starting;
  }

  async _ensureLandmarker() {
    if (this._landmarker) {
      return this._landmarker;
    }
    if (this._landmarkerPromise) {
      return this._landmarkerPromise;
    }

    this._landmarkerPromise = (async () => {
      const visionPkg = await import('@mediapipe/tasks-vision');
      const { FilesetResolver, HandLandmarker } = visionPkg;
      const fileset = await FilesetResolver.forVisionTasks(WASM_PATH);

      try {
        this._landmarker = await HandLandmarker.createFromOptions(fileset, {
          baseOptions: {
            modelAssetPath: MODEL_PATH,
            delegate: 'GPU',
          },
          runningMode: 'VIDEO',
          numHands: 1,
          minHandDetectionConfidence: 0.6,
          minHandPresenceConfidence: 0.5,
          minTrackingConfidence: 0.5,
        });
      } catch (_gpuErr) {
        this._landmarker = await HandLandmarker.createFromOptions(fileset, {
          baseOptions: {
            modelAssetPath: MODEL_PATH,
            delegate: 'CPU',
          },
          runningMode: 'VIDEO',
          numHands: 1,
          minHandDetectionConfidence: 0.6,
          minHandPresenceConfidence: 0.5,
          minTrackingConfidence: 0.5,
        });
      }
      return this._landmarker;
    })();

    try {
      return await this._landmarkerPromise;
    } catch (err) {
      this._landmarkerPromise = null;
      throw err;
    }
  }

  async start() {
    if (this._running || this._starting) {
      return true;
    }

    if (!navigator.mediaDevices || !navigator.mediaDevices.getUserMedia) {
      this.status = 'ERROR';
      this.lastError = 'Webcam API unavailable (requires HTTPS or localhost).';
      this._drawPlaceholder('Webcam unavailable (HTTPS/localhost required)', true);
      return false;
    }

    this._sessionToken += 1;
    const token = this._sessionToken;
    this._starting = true;
    this.lastError = '';
    this.status = 'STARTING';
    this._drawPlaceholder('Requesting webcam access...');

    try {
      const stream = await navigator.mediaDevices.getUserMedia({
        video: {
          width: { ideal: 640 },
          height: { ideal: 360 },
          facingMode: 'user',
        },
        audio: false,
      });

      if (token !== this._sessionToken) {
        for (const track of stream.getTracks()) {
          track.stop();
        }
        return false;
      }

      this._stream = stream;
      this.videoEl.srcObject = stream;
      await this.videoEl.play();

      if (token !== this._sessionToken) {
        this.stop();
        return false;
      }

      this.status = 'LOADING';
      this._drawPlaceholder('Loading MediaPipe HandLandmarker...');
      await this._ensureLandmarker();

      if (token !== this._sessionToken) {
        this.stop();
        return false;
      }

      this._starting = false;
      this._running = true;
      this._lastVideoTime = -1;
      this._lastFrameTimeMs = 0;
      this.status = 'NO_HAND';
      return true;
    } catch (err) {
      if (token !== this._sessionToken) {
        return false;
      }
      this._stopStreamOnly();
      this._starting = false;
      this._running = false;
      this.status = 'ERROR';
      this.lastError = err && err.message ? err.message : 'Failed to initialize webcam hand tracking.';
      this._drawPlaceholder(this.lastError, true);
      return false;
    }
  }

  _stopStreamOnly() {
    if (this._stream) {
      for (const track of this._stream.getTracks()) {
        track.stop();
      }
      this._stream = null;
    }
    if (this.videoEl) {
      this.videoEl.pause();
      this.videoEl.srcObject = null;
    }
  }

  stop() {
    this._sessionToken += 1;
    this._starting = false;
    this._running = false;
    this._stopStreamOnly();

    this.handDetected = false;
    this.trackingFps = 0.0;
    this.targetPitch = 0.0;
    this.targetRoll = 0.0;
    this.pitch = 0.0;
    this.roll = 0.0;
    this.yaw = 0.0;
    this._lastMirroredLandmarks = null;
    this.lastError = '';
    this.status = 'STOPPED';
    this._drawPlaceholder('Camera feed off');
  }

  calibrate() {
    if (!this.handDetected) {
      return false;
    }
    this.calibration.neutralRollDeg = this._lastRawRollDeg;
    this.calibration.neutralNosePitch = this._lastRawNosePitch;
    this.calibration.neutralPitchY = clamp(this._lastPalmY, 0.05, 0.95);
    this.calibration.calibrated = true;
    return true;
  }

  togglePitchMode() {
    this.pitchMode =
      this.pitchMode === PitchMode.NOSE_TILT ? PitchMode.HEIGHT : PitchMode.NOSE_TILT;
    return this.pitchMode;
  }

  update(dt, controlState, writeToControlState, freezeFlightControls, mask) {
    if (this._running && this._landmarker && this.videoEl.readyState >= 2 && this.videoEl.videoWidth > 0) {
      if (this.videoEl.currentTime !== this._lastVideoTime) {
        this._lastVideoTime = this.videoEl.currentTime;
        const nowMs = performance.now();
        const detectTs = Math.max(this._lastDetectTimestampMs + 1, Math.round(nowMs));
        this._lastDetectTimestampMs = detectTs;

        if (this._lastFrameTimeMs > 0 && nowMs > this._lastFrameTimeMs) {
          const instFps = 1000.0 / (nowMs - this._lastFrameTimeMs);
          this.trackingFps = this.trackingFps > 0 ? this.trackingFps * 0.8 + instFps * 0.2 : instFps;
        }
        this._lastFrameTimeMs = nowMs;

        const result = this._landmarker.detectForVideo(this.videoEl, detectTs);
        const rawHands = result && result.landmarks ? result.landmarks : [];

        if (rawHands.length > 0 && rawHands[0].length >= 21) {
          const mirrored = rawHands[0].map((lm) => ({
            x: 1.0 - lm.x,
            y: lm.y,
            z: lm.z,
          }));
          this._processLandmarks(mirrored);
        } else {
          this.handDetected = false;
          this.status = 'NO_HAND';
          this._lastMirroredLandmarks = null;
          this.targetPitch = 0.0;
          this.targetRoll = 0.0;
        }
      }

      this._drawLiveFrame();
    }

    if (dt > 0 && this._running) {
      if (this.handDetected) {
        const s = clamp(this.config.smoothing, 0.0, 0.90);
        const alpha = s <= 0.001 ? 1.0 : 1.0 - Math.exp(-(1.0 - s) * 30.0 * dt);
        this.pitch += (this.targetPitch - this.pitch) * alpha;
        this.roll += (this.targetRoll - this.roll) * alpha;
      } else {
        const returnStep = FAILSAFE_RETURN_RATE * dt;
        this.pitch = moveToward(this.pitch, 0.0, returnStep);
        this.roll = moveToward(this.roll, 0.0, returnStep);
      }
      this.pitch = clamp(this.pitch, -1.0, 1.0);
      this.roll = clamp(this.roll, -1.0, 1.0);
    }

    if (writeToControlState && !freezeFlightControls) {
      if (mask.pitch) {
        controlState.pitch = this.pitch;
      }
      if (mask.roll) {
        controlState.roll = this.roll;
      }
      if (mask.yaw) {
        controlState.yaw = this.yaw;
      }
      if (mask.throttle) {
        controlState.throttle = this.throttle;
      }
    }
  }

  _processLandmarks(mirrored) {
    const aspectRatio =
      this.videoEl.videoHeight > 0
        ? this.videoEl.videoWidth / this.videoEl.videoHeight
        : 16 / 9;

    const rawRollDeg = computeKnuckleRollDeg(mirrored, aspectRatio);
    const rawNosePitch = computeNoseTiltPitchRaw(mirrored, MIN_PALM_WIDTH);
    const palmY = computePalmCenterY(mirrored);

    this._lastRawRollDeg = rawRollDeg;
    this._lastRawNosePitch = rawNosePitch;
    this._lastPalmY = palmY;
    this._lastMirroredLandmarks = mirrored;
    this.handDetected = true;
    this.status = 'TRACKING';

    const relRollDeg = rawRollDeg - this.calibration.neutralRollDeg;
    this.targetRoll = applyDeadzone(
      clamp(relRollDeg / ROLL_MAX_DEG, -1.0, 1.0),
      this.config.deadzone
    );

    if (this.pitchMode === PitchMode.NOSE_TILT) {
      this.targetPitch = mapNoseTiltToPitch(
        rawNosePitch,
        this.calibration.neutralNosePitch,
        this.config.deadzone
      );
    } else {
      this.targetPitch = mapHeightToPitch(
        palmY,
        this.calibration.neutralPitchY,
        HEIGHT_PITCH_HALF_SPAN_Y,
        this.config.deadzone
      );
    }
  }

  _drawPlaceholder(message, isError = false) {
    const ctx = this.ctx;
    const w = this.canvasEl.width;
    const h = this.canvasEl.height;

    ctx.fillStyle = '#181A1F';
    ctx.fillRect(0, 0, w, h);

    ctx.strokeStyle = '#323236';
    ctx.lineWidth = 1;
    ctx.strokeRect(0.5, 0.5, w - 1, h - 1);

    ctx.fillStyle = isError ? '#C98A2E' : '#9A9DA4';
    ctx.font = '13px "IBM Plex Sans", "Segoe UI", sans-serif';
    ctx.textAlign = 'center';
    ctx.textBaseline = 'middle';

    const maxWidth = w - 36;
    const words = String(message).split(' ');
    const lines = [];
    let current = '';
    for (const word of words) {
      const candidate = current ? `${current} ${word}` : word;
      if (ctx.measureText(candidate).width <= maxWidth) {
        current = candidate;
      } else {
        if (current) {
          lines.push(current);
        }
        current = word;
      }
    }
    if (current) {
      lines.push(current);
    }

    const lineHeight = 18;
    const startY = h * 0.5 - ((lines.length - 1) * lineHeight) * 0.5;
    for (let i = 0; i < lines.length; i += 1) {
      ctx.fillText(lines[i], w * 0.5, startY + i * lineHeight);
    }
  }

  _drawLiveFrame() {
    const ctx = this.ctx;
    const w = this.canvasEl.width;
    const h = this.canvasEl.height;

    ctx.save();
    ctx.translate(w, 0);
    ctx.scale(-1, 1);
    ctx.drawImage(this.videoEl, 0, 0, w, h);
    ctx.restore();

    const topBarH = 24;
    const botBarH = 26;

    // Height-mode neutral pitch guide line
    if (this.pitchMode === PitchMode.HEIGHT) {
      const neutralY = clamp(
        Math.round(this.calibration.neutralPitchY * h),
        topBarH + 10,
        h - botBarH - 10
      );
      ctx.save();
      ctx.strokeStyle = this.calibration.calibrated ? '#459662' : '#C98A2E';
      ctx.lineWidth = 1.2;
      ctx.setLineDash([8, 6]);
      ctx.beginPath();
      ctx.moveTo(10, neutralY);
      ctx.lineTo(w - 10, neutralY);
      ctx.stroke();
      ctx.restore();

      ctx.fillStyle = this.calibration.calibrated ? '#459662' : '#C98A2E';
      ctx.font = '10px "IBM Plex Mono", Consolas, monospace';
      ctx.textAlign = 'left';
      ctx.textBaseline = 'bottom';
      ctx.fillText('NEUTRAL PITCH', 12, Math.max(topBarH + 12, neutralY - 3));
    }

    // Hand skeleton & active pitch/roll guides
    const lms = this._lastMirroredLandmarks;
    if (lms && lms.length >= 21) {
      const pts = lms.map((lm) => ({
        x: clamp(lm.x, 0, 1) * w,
        y: clamp(lm.y, 0, 1) * h,
      }));

      ctx.strokeStyle = 'rgba(200, 206, 214, 0.72)';
      ctx.lineWidth = 1.2;
      ctx.beginPath();
      for (const [a, b] of HAND_CONNECTIONS) {
        ctx.moveTo(pts[a].x, pts[a].y);
        ctx.lineTo(pts[b].x, pts[b].y);
      }
      ctx.stroke();

      // Knuckle roll axis (#5 -> #17)
      ctx.strokeStyle = '#459662';
      ctx.lineWidth = 2.2;
      ctx.beginPath();
      ctx.moveTo(pts[5].x, pts[5].y);
      ctx.lineTo(pts[17].x, pts[17].y);
      ctx.stroke();

      // Pitch vector guide
      ctx.strokeStyle = '#4A7BA7';
      ctx.lineWidth = 2.2;
      if (this.pitchMode === PitchMode.NOSE_TILT) {
        const avgTips = computeAvgCentralFingertips(lms);
        const tx = clamp(avgTips.x, 0, 1) * w;
        const ty = clamp(avgTips.y, 0, 1) * h;
        ctx.beginPath();
        ctx.moveTo(pts[0].x, pts[0].y);
        ctx.lineTo(tx, ty);
        ctx.stroke();

        ctx.fillStyle = '#4A7BA7';
        ctx.beginPath();
        ctx.arc(tx, ty, 3.5, 0, Math.PI * 2);
        ctx.fill();
      } else {
        const neutralY = clamp(
          Math.round(this.calibration.neutralPitchY * h),
          topBarH + 10,
          h - botBarH - 10
        );
        const cx = 0.5 * (pts[0].x + pts[9].x);
        const cy = clamp(0.5 * (pts[0].y + pts[9].y), topBarH + 4, h - botBarH - 4);
        ctx.beginPath();
        ctx.moveTo(cx, neutralY);
        ctx.lineTo(cx, cy);
        ctx.stroke();

        ctx.fillStyle = '#4A7BA7';
        ctx.beginPath();
        ctx.arc(cx, cy, 3.5, 0, Math.PI * 2);
        ctx.fill();
      }

      ctx.fillStyle = '#E8E9EC';
      for (const pt of pts) {
        ctx.beginPath();
        ctx.arc(pt.x, pt.y, 2.1, 0, Math.PI * 2);
        ctx.fill();
      }
    }

    // Matte top status strip
    ctx.fillStyle = 'rgba(24, 26, 31, 0.84)';
    ctx.fillRect(0, 0, w, topBarH);
    ctx.fillRect(0, h - botBarH, w, botBarH);

    ctx.font = '11px "IBM Plex Mono", Consolas, monospace';
    ctx.textBaseline = 'middle';

    ctx.fillStyle = '#E8E9EC';
    ctx.textAlign = 'left';
    ctx.fillText(`PITCH: ${pitchModeLabel(this.pitchMode)}`, 8, topBarH * 0.5);

    ctx.fillStyle = this.calibration.calibrated ? '#459662' : '#C98A2E';
    ctx.textAlign = 'right';
    ctx.fillText(this.calibration.calibrated ? 'CALIBRATED' : 'UNSET', w - 8, topBarH * 0.5);

    // Matte bottom strip
    ctx.fillStyle = this.handDetected ? '#459662' : '#C98A2E';
    ctx.textAlign = 'left';
    ctx.fillText(this.handDetected ? 'HAND LOCKED' : 'NO HAND', 8, h - botBarH * 0.5);

    const fmt = (v) => (v >= 0 ? `+${v.toFixed(2)}` : v.toFixed(2));
    ctx.fillStyle = '#E8E9EC';
    ctx.textAlign = 'right';
    ctx.fillText(`P ${fmt(this.pitch)}  R ${fmt(this.roll)}`, w - 8, h - botBarH * 0.5);
  }
}
