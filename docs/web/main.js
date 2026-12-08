import {
  CAMERA_MODE_ORDER,
  CameraController,
  CameraMode,
  ControlMode,
  FlightModel,
  FlightScene,
  cameraModeLabel,
  clamp,
  clampControlState,
  controlModeLabel,
  createAircraftConfig,
  createControlState,
  enforceAircraftConfigInvariants,
  resetControlState,
} from './flight.js';
import { VisionController, pitchModeLabel } from './vision.js';

const DEG2RAD = Math.PI / 180;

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
 * Decoupled keyboard backend writing normalized commands into ControlState.
 */
class KeyboardInput {
  constructor() {
    this.axisAttackRate = 6.0;
    this.axisReturnRate = 8.0;
    this.throttleRate = 0.45;
    this.pressed = new Set();
    this._onCycleCamera = null;
    this._onSelectCamera = null;
    this._onReset = null;
    this._onTogglePause = null;
  }

  attach({ onCycleCamera, onSelectCamera, onReset, onTogglePause }) {
    this._onCycleCamera = onCycleCamera;
    this._onSelectCamera = onSelectCamera;
    this._onReset = onReset;
    this._onTogglePause = onTogglePause;

    window.addEventListener('keydown', (e) => this._handleKeyDown(e));
    window.addEventListener('keyup', (e) => this._handleKeyUp(e));
    window.addEventListener('blur', () => this.pressed.clear());
    document.addEventListener('visibilitychange', () => {
      if (document.hidden) {
        this.pressed.clear();
      }
    });
  }

  _isTextFocused(target) {
    if (!target) {
      return false;
    }
    const tag = target.tagName;
    if (tag === 'INPUT') {
      return target.type !== 'range' && target.type !== 'checkbox';
    }
    return tag === 'TEXTAREA' || tag === 'SELECT';
  }

  _handleKeyDown(e) {
    if (e.ctrlKey || e.metaKey || e.altKey) {
      return;
    }
    if (this._isTextFocused(e.target)) {
      return;
    }

    if (
      e.code === 'ArrowUp' ||
      e.code === 'ArrowDown' ||
      e.code === 'Space'
    ) {
      e.preventDefault();
    }

    this.pressed.add(e.code);

    if (e.repeat) {
      return;
    }

    if (e.code === 'KeyC') {
      this._onCycleCamera?.();
    } else if (e.code === 'Digit1') {
      this._onSelectCamera?.(CameraMode.CHASE);
    } else if (e.code === 'Digit2') {
      this._onSelectCamera?.(CameraMode.COCKPIT);
    } else if (e.code === 'Digit3') {
      this._onSelectCamera?.(CameraMode.ORBIT);
    } else if (e.code === 'KeyR') {
      this._onReset?.();
    } else if (e.code === 'Space') {
      this._onTogglePause?.();
    }
  }

  _handleKeyUp(e) {
    this.pressed.delete(e.code);
  }

  _updateAxis(current, negCode, posCode, dt) {
    const neg = this.pressed.has(negCode) ? 1 : 0;
    const pos = this.pressed.has(posCode) ? 1 : 0;
    const target = pos - neg;
    const rate = target !== 0 ? this.axisAttackRate : this.axisReturnRate;
    return moveToward(current, target, rate * dt);
  }

  update(controlState, dt, acceptInput, freezeFlightControls, mask) {
    if (dt <= 0 || freezeFlightControls) {
      clampControlState(controlState);
      return;
    }

    if (!acceptInput) {
      const returnDelta = this.axisReturnRate * dt;
      if (mask.pitch) {
        controlState.pitch = moveToward(controlState.pitch, 0, returnDelta);
      }
      if (mask.roll) {
        controlState.roll = moveToward(controlState.roll, 0, returnDelta);
      }
      if (mask.yaw) {
        controlState.yaw = moveToward(controlState.yaw, 0, returnDelta);
      }
      clampControlState(controlState);
      return;
    }

    // W = nose down (-1), S = nose up (+1)
    if (mask.pitch) {
      controlState.pitch = this._updateAxis(controlState.pitch, 'KeyW', 'KeyS', dt);
    }
    if (mask.roll) {
      controlState.roll = this._updateAxis(controlState.roll, 'KeyA', 'KeyD', dt);
    }
    if (mask.yaw) {
      controlState.yaw = this._updateAxis(controlState.yaw, 'KeyQ', 'KeyE', dt);
    }
    if (mask.throttle) {
      const thrDelta =
        (this.pressed.has('ArrowUp') ? 1 : 0) -
        (this.pressed.has('ArrowDown') ? 1 : 0);
      controlState.throttle += thrDelta * this.throttleRate * dt;
    }

    clampControlState(controlState);
  }

  reset() {
    this.pressed.clear();
  }
}

/**
 * Vector aviation HUD overlay clipped to the 3D viewport (Canvas 2D).
 */
class FlightHud {
  constructor(canvas) {
    this.canvas = canvas;
    this.ctx = canvas.getContext('2d');
    this.width = 0;
    this.height = 0;
    this.dpr = 1;

    this.colWhite = 'rgba(236, 240, 244, 0.94)';
    this.colGreen = 'rgba(78, 168, 108, 0.92)';
    this.colBacking = 'rgba(24, 26, 31, 0.65)';
    this.colBoxBg = 'rgba(24, 26, 31, 0.82)';
    this.colBoxBorder = 'rgba(78, 168, 108, 0.86)';
    this.font = '13px "IBM Plex Mono", Consolas, monospace';
  }

  resize(width, height) {
    this.width = Math.max(0, Math.floor(width));
    this.height = Math.max(0, Math.floor(height));
    this.dpr = Math.min(window.devicePixelRatio || 1, 2);
    this.canvas.width = Math.max(1, Math.round(this.width * this.dpr));
    this.canvas.height = Math.max(1, Math.round(this.height * this.dpr));
  }

  clear() {
    this.ctx.setTransform(1, 0, 0, 1, 0, 0);
    this.ctx.clearRect(0, 0, this.canvas.width, this.canvas.height);
  }

  _drawLine(x1, y1, x2, y2, color, thickness = 1.35) {
    const ctx = this.ctx;
    ctx.lineWidth = thickness;
    ctx.strokeStyle = this.colBacking;
    ctx.beginPath();
    ctx.moveTo(x1 + 1, y1 + 1);
    ctx.lineTo(x2 + 1, y2 + 1);
    ctx.stroke();

    ctx.strokeStyle = color;
    ctx.beginPath();
    ctx.moveTo(x1, y1);
    ctx.lineTo(x2, y2);
    ctx.stroke();
  }

  _drawText(text, x, y, color, align = 'left', baseline = 'middle') {
    const ctx = this.ctx;
    ctx.font = this.font;
    ctx.textAlign = align;
    ctx.textBaseline = baseline;
    ctx.fillStyle = this.colBacking;
    ctx.fillText(text, x + 1, y + 1);
    ctx.fillStyle = color;
    ctx.fillText(text, x, y);
  }

  _rot(cx, cy, lx, ly, cosT, sinT) {
    return {
      x: cx + lx * cosT - ly * sinT,
      y: cy + lx * sinT + ly * cosT,
    };
  }

  draw(flightState, controlState) {
    this.clear();
    if (this.width < 320 || this.height < 220) {
      return;
    }

    const ctx = this.ctx;
    ctx.setTransform(this.dpr, 0, 0, this.dpr, 0, 0);

    const w = this.width;
    const h = this.height;
    const cx = w * 0.5;
    const cy = h * 0.5 + 10;
    const apertureRadius = clamp(Math.min(w, h) * 0.24, 88, 180);
    const tapeOffsetX = clamp(w * 0.26, 145, 270);
    const tapeHeight = clamp(h * 0.44, 150, 320);
    const stripWidth = clamp(w * 0.34, 210, 340);

    this._drawHeadingStrip(cx, 8, stripWidth, flightState.headingDeg);
    this._drawPitchLadder(cx, cy, apertureRadius, flightState.pitchDeg, flightState.rollDeg);
    this._drawAirspeedTape(cx - tapeOffsetX, cy, tapeHeight, flightState.airspeed, controlState.throttle);
    this._drawAltitudeTape(cx + tapeOffsetX, cy, tapeHeight, flightState.altitude, flightState.verticalSpeed);
  }

  _drawPitchLadder(cx, cy, apertureRadius, pitchDeg, rollDeg) {
    const ctx = this.ctx;
    const theta = -rollDeg * DEG2RAD;
    const cosT = Math.cos(theta);
    const sinT = Math.sin(theta);
    const pxPerDeg = 4.5;

    ctx.save();
    ctx.beginPath();
    ctx.rect(cx - apertureRadius, cy - apertureRadius, apertureRadius * 2, apertureRadius * 2);
    ctx.clip();

    // Artificial horizon line (0 deg) split around boresight
    const horizonY = pitchDeg * pxPerDeg;
    if (Math.abs(horizonY) <= apertureRadius + 30) {
      const outer = 112;
      const inner = 22;
      const l0 = this._rot(cx, cy, -outer, horizonY, cosT, sinT);
      const l1 = this._rot(cx, cy, -inner, horizonY, cosT, sinT);
      const r0 = this._rot(cx, cy, inner, horizonY, cosT, sinT);
      const r1 = this._rot(cx, cy, outer, horizonY, cosT, sinT);
      this._drawLine(l0.x, l0.y, l1.x, l1.y, this.colGreen, 1.5);
      this._drawLine(r0.x, r0.y, r1.x, r1.y, this.colGreen, 1.5);
    }

    // Pitch rungs at 10-degree steps
    for (let deg = -80; deg <= 80; deg += 10) {
      if (deg === 0) {
        continue;
      }
      const localY = (pitchDeg - deg) * pxPerDeg;
      if (Math.abs(localY) > apertureRadius + 24) {
        continue;
      }

      const positive = deg > 0;
      const rungInner = 24;
      const rungOuter = deg % 20 === 0 ? 62 : 52;
      const tipLen = 6;
      const tipDir = positive ? 1 : -1;
      const rungCol = positive ? this.colWhite : this.colGreen;

      for (const side of [-1, 1]) {
        const xIn = side * rungInner;
        const xOut = side * rungOuter;
        if (positive) {
          const p0 = this._rot(cx, cy, xIn, localY, cosT, sinT);
          const p1 = this._rot(cx, cy, xOut, localY, cosT, sinT);
          this._drawLine(p0.x, p0.y, p1.x, p1.y, rungCol, 1.3);
        } else {
          const xMidA = side * (rungInner + (rungOuter - rungInner) * 0.42);
          const xMidB = side * (rungInner + (rungOuter - rungInner) * 0.58);
          const a0 = this._rot(cx, cy, xIn, localY, cosT, sinT);
          const a1 = this._rot(cx, cy, xMidA, localY, cosT, sinT);
          const b0 = this._rot(cx, cy, xMidB, localY, cosT, sinT);
          const b1 = this._rot(cx, cy, xOut, localY, cosT, sinT);
          this._drawLine(a0.x, a0.y, a1.x, a1.y, rungCol, 1.3);
          this._drawLine(b0.x, b0.y, b1.x, b1.y, rungCol, 1.3);
        }

        const t0 = this._rot(cx, cy, xOut, localY, cosT, sinT);
        const t1 = this._rot(cx, cy, xOut, localY + tipDir * tipLen, cosT, sinT);
        this._drawLine(t0.x, t0.y, t1.x, t1.y, rungCol, 1.3);
      }

      const label = deg > 0 ? `+${deg}` : `${deg}`;
      const lc = this._rot(cx, cy, -(rungOuter + 18), localY, cosT, sinT);
      const rc = this._rot(cx, cy, rungOuter + 18, localY, cosT, sinT);
      this._drawText(label, lc.x, lc.y, rungCol, 'center', 'middle');
      this._drawText(label, rc.x, rc.y, rungCol, 'center', 'middle');
    }

    ctx.restore();

    // Bank scale arc above pitch ladder
    const arcRadius = clamp(apertureRadius - 6, 82, 138);
    const bankTicks = [-45, -30, -20, -10, 0, 10, 20, 30, 45];
    for (const bankDeg of bankTicks) {
      const a = bankDeg * DEG2RAD;
      const tickLen = bankDeg === 0 || Math.abs(bankDeg) === 30 ? 7 : 4.5;
      const sx = Math.sin(a);
      const cyOff = -Math.cos(a);
      this._drawLine(
        cx + sx * arcRadius,
        cy + cyOff * arcRadius,
        cx + sx * (arcRadius + tickLen),
        cy + cyOff * (arcRadius + tickLen),
        bankDeg === 0 ? this.colGreen : this.colWhite,
        1.2
      );
    }

    const clampedRoll = clamp(rollDeg, -45, 45) * DEG2RAD;
    const cosR = Math.cos(clampedRoll);
    const sinR = Math.sin(clampedRoll);
    const apex = this._rot(cx, cy, 0, -(arcRadius - 2), cosR, sinR);
    const left = this._rot(cx, cy, -4.5, -(arcRadius - 9), cosR, sinR);
    const right = this._rot(cx, cy, 4.5, -(arcRadius - 9), cosR, sinR);
    ctx.fillStyle = this.colGreen;
    ctx.beginPath();
    ctx.moveTo(apex.x, apex.y);
    ctx.lineTo(left.x, left.y);
    ctx.lineTo(right.x, right.y);
    ctx.closePath();
    ctx.fill();

    // Fixed center waterline / boresight
    this._drawLine(cx - 16, cy, cx - 6, cy, this.colWhite, 1.6);
    this._drawLine(cx - 6, cy, cx, cy + 5, this.colWhite, 1.6);
    this._drawLine(cx, cy + 5, cx + 6, cy, this.colWhite, 1.6);
    this._drawLine(cx + 6, cy, cx + 16, cy, this.colWhite, 1.6);
    ctx.fillStyle = this.colGreen;
    ctx.beginPath();
    ctx.arc(cx, cy, 1.7, 0, Math.PI * 2);
    ctx.fill();
  }

  _drawAirspeedTape(spineX, cy, tapeHeight, airspeed, throttle) {
    const ctx = this.ctx;
    const halfH = tapeHeight * 0.5;
    const topY = cy - halfH;
    const bottomY = cy + halfH;

    this._drawText('SPD m/s', spineX - 54, topY - 12, this.colGreen, 'left', 'middle');
    this._drawLine(spineX, topY, spineX, bottomY, this.colGreen, 1.3);

    ctx.save();
    ctx.beginPath();
    ctx.rect(spineX - 66, topY, 72, tapeHeight);
    ctx.clip();

    const pxPerUnit = 7.5;
    const minorStep = 2;
    const majorStep = 10;
    const spd = Math.max(0, airspeed);
    const range = halfH / pxPerUnit;
    const minTick = Math.max(0, Math.floor((spd - range) / minorStep) * minorStep);
    const maxTick = Math.ceil((spd + range) / minorStep) * minorStep;

    for (let v = minTick; v <= maxTick; v += minorStep) {
      const y = cy - (v - spd) * pxPerUnit;
      const isMajor = v % majorStep === 0;
      const tickLen = isMajor ? 10 : 5;
      this._drawLine(spineX - tickLen, y, spineX, y, isMajor ? this.colWhite : this.colGreen, 1.2);
      if (isMajor) {
        this._drawText(`${v}`, spineX - tickLen - 4, y, this.colWhite, 'right', 'middle');
      }
    }
    ctx.restore();

    // Fixed readout box
    ctx.fillStyle = this.colBoxBg;
    ctx.fillRect(spineX - 60, cy - 11, 54, 22);
    ctx.strokeStyle = this.colBoxBorder;
    ctx.lineWidth = 1;
    ctx.strokeRect(spineX - 60, cy - 11, 54, 22);
    this._drawLine(spineX - 6, cy - 4, spineX - 1, cy, this.colBoxBorder, 1.2);
    this._drawLine(spineX - 1, cy, spineX - 6, cy + 4, this.colBoxBorder, 1.2);
    this._drawText(spd.toFixed(1).padStart(4, ' '), spineX - 10, cy, this.colWhite, 'right', 'middle');

    const thrPct = Math.round(clamp(throttle, 0, 1) * 100);
    this._drawText(`THR ${String(thrPct).padStart(3, ' ')}%`, spineX - 58, bottomY + 13, this.colGreen, 'left', 'middle');
  }

  _drawAltitudeTape(spineX, cy, tapeHeight, altitude, verticalSpeed) {
    const ctx = this.ctx;
    const halfH = tapeHeight * 0.5;
    const topY = cy - halfH;
    const bottomY = cy + halfH;

    this._drawText('ALT m', spineX + 4, topY - 12, this.colGreen, 'left', 'middle');
    this._drawLine(spineX, topY, spineX, bottomY, this.colGreen, 1.3);

    ctx.save();
    ctx.beginPath();
    ctx.rect(spineX - 6, topY, 80, tapeHeight);
    ctx.clip();

    const pxPerUnit = 2.6;
    const minorStep = 5;
    const majorStep = 20;
    const alt = Math.max(0, altitude);
    const range = halfH / pxPerUnit;
    const minTick = Math.max(0, Math.floor((alt - range) / minorStep) * minorStep);
    const maxTick = Math.ceil((alt + range) / minorStep) * minorStep;

    for (let a = minTick; a <= maxTick; a += minorStep) {
      const y = cy - (a - alt) * pxPerUnit;
      const isMajor = a % majorStep === 0;
      const tickLen = isMajor ? 10 : 5;
      this._drawLine(spineX, y, spineX + tickLen, y, isMajor ? this.colWhite : this.colGreen, 1.2);
      if (isMajor) {
        this._drawText(`${a}`, spineX + tickLen + 4, y, this.colWhite, 'left', 'middle');
      }
    }
    ctx.restore();

    // Fixed readout box
    ctx.fillStyle = this.colBoxBg;
    ctx.fillRect(spineX + 6, cy - 11, 58, 22);
    ctx.strokeStyle = this.colBoxBorder;
    ctx.lineWidth = 1;
    ctx.strokeRect(spineX + 6, cy - 11, 58, 22);
    this._drawLine(spineX + 6, cy - 4, spineX + 1, cy, this.colBoxBorder, 1.2);
    this._drawLine(spineX + 1, cy, spineX + 6, cy + 4, this.colBoxBorder, 1.2);
    this._drawText(`${Math.round(alt)}`, spineX + 12, cy, this.colWhite, 'left', 'middle');

    const vsSign = verticalSpeed >= 0 ? '+' : '-';
    const vsStr = `VS ${vsSign}${Math.abs(verticalSpeed).toFixed(1)}`;
    this._drawText(vsStr, spineX + 4, bottomY + 13, this.colGreen, 'left', 'middle');
  }

  _drawHeadingStrip(cx, topY, stripWidth, headingDeg) {
    const ctx = this.ctx;
    const heading = ((headingDeg % 360) + 360) % 360;
    const halfW = stripWidth * 0.5;
    const baseLineY = topY + 34;

    ctx.fillStyle = this.colBoxBg;
    ctx.fillRect(cx - 22, topY, 44, 18);
    ctx.strokeStyle = this.colBoxBorder;
    ctx.lineWidth = 1;
    ctx.strokeRect(cx - 22, topY, 44, 18);

    const hdgInt = Math.round(heading) % 360;
    this._drawText(String(hdgInt).padStart(3, '0'), cx, topY + 9, this.colWhite, 'center', 'middle');
    this._drawLine(cx, topY + 18, cx, baseLineY + 3, this.colGreen, 1.4);

    ctx.save();
    ctx.beginPath();
    ctx.rect(cx - halfW, topY + 18, stripWidth, 24);
    ctx.clip();

    this._drawLine(cx - halfW, baseLineY, cx + halfW, baseLineY, this.colGreen, 1.2);

    const pxPerDeg = 3.2;
    for (let deg = 0; deg < 360; deg += 5) {
      let delta = deg - heading;
      while (delta < -180) {
        delta += 360;
      }
      while (delta >= 180) {
        delta -= 360;
      }
      const x = cx + delta * pxPerDeg;
      if (x < cx - halfW - 16 || x > cx + halfW + 16) {
        continue;
      }

      const isMajor = deg % 30 === 0;
      const isMedium = deg % 10 === 0;
      const tickH = isMajor ? 8 : isMedium ? 5.5 : 3.5;

      this._drawLine(x, baseLineY - tickH, x, baseLineY, isMajor ? this.colWhite : this.colGreen, 1.2);

      if (isMajor) {
        let label = String(deg / 10).padStart(2, '0');
        if (deg === 0) label = 'N';
        else if (deg === 90) label = 'E';
        else if (deg === 180) label = 'S';
        else if (deg === 270) label = 'W';
        this._drawText(label, x, baseLineY - tickH - 6, this.colWhite, 'center', 'middle');
      }
    }

    ctx.restore();
  }
}

// Formatting helpers for column-aligned monospace telemetry
function fmtSigned2(val) {
  const c = clamp(val, -1, 1);
  return (c >= 0 ? '+' : '-') + Math.abs(c).toFixed(2);
}

function fmtSpeed(mps) {
  const kt = Math.round(mps * 1.94384);
  return `${mps.toFixed(1).padStart(5, ' ')} m/s (${String(kt).padStart(3, ' ')} kt)`;
}

function fmtAlt(m) {
  return `${m.toFixed(1).padStart(5, ' ')} m`;
}

function fmtClimb(vs) {
  const s = (vs >= 0 ? '+' : '-') + Math.abs(vs).toFixed(1);
  return `${s.padStart(5, ' ')} m/s`;
}

function fmtAngleDeg(deg) {
  const s = (deg >= 0 ? '+' : '-') + Math.abs(deg).toFixed(1);
  return `${s.padStart(5, ' ')} deg`;
}

function fmtHeadingDeg(deg) {
  const wrapped = ((deg % 360) + 360) % 360;
  return `${wrapped.toFixed(1).padStart(5, '0')} deg`;
}

function fmtPct(frac) {
  return `${String(Math.round(clamp(frac, 0, 1) * 100)).padStart(3, ' ')}%`;
}

const TUNING_FORMATTERS = {
  minFlightSpeed: (v) => `${v.toFixed(1)} m/s`,
  takeoffSpeed: (v) => `${v.toFixed(1)} m/s`,
  maxSpeed: (v) => `${v.toFixed(1)} m/s`,
  pitchRate: (v) => `${v.toFixed(2)} rad/s`,
  rollRate: (v) => `${v.toFixed(2)} rad/s`,
  yawRate: (v) => `${v.toFixed(2)} rad/s`,
  turnRateFromBank: (v) => `${v.toFixed(2)}`,
  maxPitchAngleDeg: (v) => `${v.toFixed(1)} deg`,
  maxRollAngleDeg: (v) => `${v.toFixed(1)} deg`,
  attitudeStiffness: (v) => `${v.toFixed(1)}`,
};

function updateBidirectionalBar(barEl, value) {
  const c = clamp(value, -1, 1);
  const magPct = Math.abs(c) * 50;
  if (magPct < 0.1) {
    barEl.style.left = '50%';
    barEl.style.width = '0%';
  } else if (c >= 0) {
    barEl.style.left = '50%';
    barEl.style.width = `${magPct}%`;
  } else {
    barEl.style.left = `${50 - magPct}%`;
    barEl.style.width = `${magPct}%`;
  }
}

function setStatusClass(el, cls) {
  el.classList.remove('text-muted', 'text-blue', 'text-green', 'text-amber');
  if (cls) {
    el.classList.add(cls);
  }
}

function initApp() {
  const dom = {
    html: document.documentElement,
    viewportContainer: document.getElementById('viewport-container'),
    viewportCanvas: document.getElementById('viewport-canvas'),
    hudCanvas: document.getElementById('hud-canvas'),
    sidebar: document.getElementById('sidebar'),

    btnPause: document.getElementById('btn-pause'),
    simStatusBadge: document.getElementById('sim-status-badge'),
    btnReset: document.getElementById('btn-reset'),
    selectInputSource: document.getElementById('select-input-source'),
    selectFlightMode: document.getElementById('select-flight-mode'),
    camBtns: Array.from(document.querySelectorAll('.cam-btn')),
    btnHudToggle: document.getElementById('btn-hud-toggle'),
    btnCamToggle: document.getElementById('btn-cam-toggle'),
    btnThemeLight: document.getElementById('btn-theme-light'),
    btnThemeDark: document.getElementById('btn-theme-dark'),
    btnPanelToggle: document.getElementById('btn-panel-toggle'),
    btnSidebarHide: document.getElementById('btn-sidebar-hide'),

    sectionCameraFeed: document.getElementById('section-camera-feed'),
    sectionVisionConfig: document.getElementById('section-vision-config'),
    visionVideo: document.getElementById('vision-video'),
    visionCanvas: document.getElementById('vision-canvas'),
    btnVisionCalibrate: document.getElementById('btn-vision-calibrate'),
    btnVisionPitchMode: document.getElementById('btn-vision-pitch-mode'),
    valVisionTracker: document.getElementById('val-vision-tracker'),
    valVisionPitchMode: document.getElementById('val-vision-pitch-mode'),
    valVisionCalibration: document.getElementById('val-vision-calibration'),
    valVisionFps: document.getElementById('val-vision-fps'),
    visionErrorBox: document.getElementById('vision-error-box'),
    valVisionError: document.getElementById('val-vision-error'),
    btnVisionRetry: document.getElementById('btn-vision-retry'),

    valVisionHandLock: document.getElementById('val-vision-hand-lock'),
    valVisionLink: document.getElementById('val-vision-link'),
    sliderVisionDeadzone: document.getElementById('slider-vision-deadzone'),
    valVisionDeadzone: document.getElementById('val-vision-deadzone'),
    sliderVisionSmoothing: document.getElementById('slider-vision-smoothing'),
    valVisionSmoothing: document.getElementById('val-vision-smoothing'),
    chkVisionCamFeed: document.getElementById('chk-vision-cam-feed'),
    chkVisionKbThrottle: document.getElementById('chk-vision-kb-throttle'),
    chkVisionLockPitch: document.getElementById('chk-vision-lock-pitch'),

    labelCtrlPitch: document.getElementById('label-ctrl-pitch'),
    valCtrlPitch: document.getElementById('val-ctrl-pitch'),
    barCtrlPitch: document.getElementById('bar-ctrl-pitch'),
    labelCtrlRoll: document.getElementById('label-ctrl-roll'),
    valCtrlRoll: document.getElementById('val-ctrl-roll'),
    barCtrlRoll: document.getElementById('bar-ctrl-roll'),
    labelCtrlYaw: document.getElementById('label-ctrl-yaw'),
    valCtrlYaw: document.getElementById('val-ctrl-yaw'),
    barCtrlYaw: document.getElementById('bar-ctrl-yaw'),
    labelCtrlThrottle: document.getElementById('label-ctrl-throttle'),
    valCtrlThrottle: document.getElementById('val-ctrl-throttle'),
    barCtrlThrottle: document.getElementById('bar-ctrl-throttle'),
    valCtrlCamera: document.getElementById('val-ctrl-camera'),

    valTelemState: document.getElementById('val-telem-state'),
    valTelemAirspeed: document.getElementById('val-telem-airspeed'),
    valTelemAltitude: document.getElementById('val-telem-altitude'),
    valTelemVspeed: document.getElementById('val-telem-vspeed'),
    valTelemPitch: document.getElementById('val-telem-pitch'),
    valTelemRoll: document.getElementById('val-telem-roll'),
    valTelemHeading: document.getElementById('val-telem-heading'),
    valTelemThrottle: document.getElementById('val-telem-throttle'),

    valTuningMode: document.getElementById('val-tuning-mode'),
    tuningSliders: Array.from(document.querySelectorAll('.tuning-slider')),
    btnRestoreDefaults: document.getElementById('btn-restore-defaults'),

    valSysSim: document.getElementById('val-sys-sim'),
    valSysInput: document.getElementById('val-sys-input'),
    valSysMode: document.getElementById('val-sys-mode'),
    valSysTheme: document.getElementById('val-sys-theme'),
    valSysViewport: document.getElementById('val-sys-viewport'),
    valSysFps: document.getElementById('val-sys-fps'),
  };

  const controlState = createControlState();
  const flightModel = new FlightModel(createAircraftConfig(), ControlMode.RATE);
  const cameraController = new CameraController();
  const flightScene = new FlightScene(dom.viewportCanvas, flightModel.config);
  const flightHud = new FlightHud(dom.hudCanvas);
  const keyboardInput = new KeyboardInput();
  const vision = new VisionController(dom.visionVideo, dom.visionCanvas);

  cameraController.reset(flightModel.state, flightModel.config, controlState.cameraMode);

  const appState = {
    paused: false,
    darkMode: false,
    hudVisible: true,
    sidebarOpen: true,
    cameraFeedVisible: false,
    inputSource: 'keyboard',
    visionKbThrottle: true,
    visionLockPitch: false,
    viewportWidth: 0,
    viewportHeight: 0,
    fpsSmooth: 60,
  };

  function syncThemeUi() {
    const theme = appState.darkMode ? 'dark' : 'light';
    dom.html.dataset.theme = theme;
    dom.btnThemeLight.classList.toggle('active', !appState.darkMode);
    dom.btnThemeDark.classList.toggle('active', appState.darkMode);
    dom.valSysTheme.textContent = appState.darkMode ? 'Dark' : 'Light';
  }

  function syncPauseUi() {
    dom.btnPause.textContent = appState.paused ? 'Play' : 'Pause';
    dom.simStatusBadge.textContent = appState.paused ? 'PAUSED' : 'RUN';
    dom.simStatusBadge.classList.toggle('status-amber', appState.paused);
    dom.simStatusBadge.classList.toggle('status-green', !appState.paused);
    dom.valSysSim.textContent = appState.paused ? 'PAUSED' : 'RUNNING';
    setStatusClass(dom.valSysSim, appState.paused ? 'text-amber' : 'text-green');
  }

  function syncCameraUi() {
    for (const btn of dom.camBtns) {
      btn.classList.toggle('active', btn.dataset.cam === controlState.cameraMode);
    }
    dom.valCtrlCamera.textContent = cameraModeLabel(controlState.cameraMode);
  }

  function syncSidebarUi() {
    dom.sidebar.classList.toggle('collapsed', !appState.sidebarOpen);
    dom.btnPanelToggle.textContent = appState.sidebarOpen ? 'Hide Panel' : 'Show Panel';
  }

  function syncModeAndInputUi() {
    const isVision = appState.inputSource === 'vision';
    const mode = flightModel.getControlMode();
    const modeLabel = controlModeLabel(mode);

    dom.selectInputSource.value = appState.inputSource;
    dom.selectFlightMode.value = mode;

    dom.sectionVisionConfig.hidden = !isVision;
    dom.sectionCameraFeed.hidden = !appState.cameraFeedVisible;

    dom.btnCamToggle.textContent = appState.cameraFeedVisible ? 'Cam: ON' : 'Cam: OFF';
    dom.btnCamToggle.classList.toggle('active-green', appState.cameraFeedVisible);
    dom.chkVisionCamFeed.checked = appState.cameraFeedVisible;

    dom.valSysInput.textContent = isVision ? 'Vision' : 'Keyboard';
    dom.valSysMode.textContent = modeLabel;
    dom.valTuningMode.textContent = modeLabel;

    if (isVision) {
      dom.labelCtrlPitch.textContent = appState.visionLockPitch ? 'Pitch (W/S)' : 'Pitch (Vision)';
      dom.labelCtrlRoll.textContent = 'Roll (Vision)';
      dom.labelCtrlYaw.textContent = 'Yaw (Vision)';
      dom.labelCtrlThrottle.textContent = appState.visionKbThrottle
        ? 'Throttle (Up/Down)'
        : 'Throttle (Vision)';
    } else {
      dom.labelCtrlPitch.textContent = 'Pitch (W/S)';
      dom.labelCtrlRoll.textContent = 'Roll (A/D)';
      dom.labelCtrlYaw.textContent = 'Yaw (Q/E)';
      dom.labelCtrlThrottle.textContent = 'Throttle (Up/Down)';
    }
  }

  function syncTuningSlidersFromConfig() {
    for (const slider of dom.tuningSliders) {
      const key = slider.dataset.key;
      const val = flightModel.config[key];
      slider.value = String(val);
      const valEl = document.getElementById(`val-tune-${key}`);
      if (valEl && TUNING_FORMATTERS[key]) {
        valEl.textContent = TUNING_FORMATTERS[key](val);
      }
    }
  }

  function syncVisionLifecycle() {
    const shouldRun = appState.cameraFeedVisible || appState.inputSource === 'vision';
    if (shouldRun) {
      if (!vision.isRunning() && vision.status !== 'ERROR') {
        vision.start();
      }
    } else if (vision.isRunning() || vision.status !== 'STOPPED') {
      vision.stop();
    }
  }

  function setCameraFeedEnabled(enabled) {
    appState.cameraFeedVisible = enabled;
    if (enabled) {
      appState.sidebarOpen = true;
      syncSidebarUi();
    } else if (appState.inputSource === 'vision') {
      appState.inputSource = 'keyboard';
      flightModel.setControlMode(ControlMode.RATE);
    }
    syncModeAndInputUi();
    if (enabled) {
      if (!vision.isRunning()) {
        vision.start();
      }
    } else {
      vision.stop();
    }
  }

  function setInputSource(source) {
    appState.inputSource = source === 'vision' ? 'vision' : 'keyboard';
    if (appState.inputSource === 'vision') {
      flightModel.setControlMode(ControlMode.STABILIZED);
      vision.throttle = controlState.throttle;
      appState.cameraFeedVisible = true;
      appState.sidebarOpen = true;
      syncSidebarUi();
      syncModeAndInputUi();
      if (!vision.isRunning()) {
        vision.start();
      }
    } else {
      flightModel.setControlMode(ControlMode.RATE);
      appState.cameraFeedVisible = false;
      syncModeAndInputUi();
      vision.stop();
    }
  }

  function resetSimulation() {
    resetControlState(controlState);
    keyboardInput.reset();
    vision.throttle = 0;
    flightModel.reset();
    cameraController.reset(flightModel.state, flightModel.config, controlState.cameraMode);
    syncCameraUi();
  }

  function cycleCameraMode() {
    const idx = CAMERA_MODE_ORDER.indexOf(controlState.cameraMode);
    const next = CAMERA_MODE_ORDER[(idx + 1) % CAMERA_MODE_ORDER.length];
    controlState.cameraMode = next;
    syncCameraUi();
  }

  function selectCameraMode(mode) {
    if (CAMERA_MODE_ORDER.includes(mode)) {
      controlState.cameraMode = mode;
      syncCameraUi();
    }
  }

  // Blur buttons/selects after click/change so Spacebar continues to control Pause
  const blurOnInteract = (el) => el.blur();

  dom.btnPause.addEventListener('click', () => {
    appState.paused = !appState.paused;
    syncPauseUi();
    blurOnInteract(dom.btnPause);
  });

  dom.btnReset.addEventListener('click', () => {
    resetSimulation();
    blurOnInteract(dom.btnReset);
  });

  dom.selectInputSource.addEventListener('change', () => {
    setInputSource(dom.selectInputSource.value);
    blurOnInteract(dom.selectInputSource);
  });

  dom.selectFlightMode.addEventListener('change', () => {
    const mode = dom.selectFlightMode.value === ControlMode.STABILIZED
      ? ControlMode.STABILIZED
      : ControlMode.RATE;
    flightModel.setControlMode(mode);
    syncModeAndInputUi();
    blurOnInteract(dom.selectFlightMode);
  });

  for (const btn of dom.camBtns) {
    btn.addEventListener('click', () => {
      selectCameraMode(btn.dataset.cam);
      blurOnInteract(btn);
    });
  }

  dom.btnHudToggle.addEventListener('click', () => {
    appState.hudVisible = !appState.hudVisible;
    dom.btnHudToggle.textContent = appState.hudVisible ? 'HUD: ON' : 'HUD: OFF';
    dom.btnHudToggle.classList.toggle('active-green', appState.hudVisible);
    if (!appState.hudVisible) {
      flightHud.clear();
    }
    blurOnInteract(dom.btnHudToggle);
  });

  dom.btnCamToggle.addEventListener('click', () => {
    setCameraFeedEnabled(!appState.cameraFeedVisible);
    blurOnInteract(dom.btnCamToggle);
  });

  dom.chkVisionCamFeed.addEventListener('change', () => {
    setCameraFeedEnabled(dom.chkVisionCamFeed.checked);
    blurOnInteract(dom.chkVisionCamFeed);
  });

  dom.chkVisionKbThrottle.addEventListener('change', () => {
    appState.visionKbThrottle = dom.chkVisionKbThrottle.checked;
    if (!appState.visionKbThrottle) {
      vision.throttle = controlState.throttle;
    }
    syncModeAndInputUi();
    blurOnInteract(dom.chkVisionKbThrottle);
  });

  dom.chkVisionLockPitch.addEventListener('change', () => {
    appState.visionLockPitch = dom.chkVisionLockPitch.checked;
    syncModeAndInputUi();
    blurOnInteract(dom.chkVisionLockPitch);
  });

  dom.btnThemeLight.addEventListener('click', () => {
    appState.darkMode = false;
    syncThemeUi();
    blurOnInteract(dom.btnThemeLight);
  });

  dom.btnThemeDark.addEventListener('click', () => {
    appState.darkMode = true;
    syncThemeUi();
    blurOnInteract(dom.btnThemeDark);
  });

  dom.btnPanelToggle.addEventListener('click', () => {
    appState.sidebarOpen = !appState.sidebarOpen;
    syncSidebarUi();
    blurOnInteract(dom.btnPanelToggle);
  });

  dom.btnSidebarHide.addEventListener('click', () => {
    appState.sidebarOpen = false;
    syncSidebarUi();
    blurOnInteract(dom.btnSidebarHide);
  });

  dom.btnVisionCalibrate.addEventListener('click', () => {
    vision.calibrate();
    blurOnInteract(dom.btnVisionCalibrate);
  });

  dom.btnVisionPitchMode.addEventListener('click', () => {
    vision.togglePitchMode();
    blurOnInteract(dom.btnVisionPitchMode);
  });

  dom.btnVisionRetry.addEventListener('click', () => {
    vision.stop();
    vision.start();
    blurOnInteract(dom.btnVisionRetry);
  });

  dom.sliderVisionDeadzone.addEventListener('input', () => {
    const val = clamp(parseFloat(dom.sliderVisionDeadzone.value), 0, 0.30);
    vision.config.deadzone = val;
    dom.valVisionDeadzone.textContent = val.toFixed(2);
  });

  dom.sliderVisionSmoothing.addEventListener('input', () => {
    const val = clamp(parseFloat(dom.sliderVisionSmoothing.value), 0, 0.90);
    vision.config.smoothing = val;
    dom.valVisionSmoothing.textContent = val.toFixed(2);
  });

  for (const slider of dom.tuningSliders) {
    slider.addEventListener('input', () => {
      const key = slider.dataset.key;
      const val = parseFloat(slider.value);
      if (Number.isFinite(val)) {
        flightModel.config[key] = val;
        enforceAircraftConfigInvariants(flightModel.config);
        syncTuningSlidersFromConfig();
      }
    });
  }

  dom.btnRestoreDefaults.addEventListener('click', () => {
    Object.assign(flightModel.config, createAircraftConfig());
    syncTuningSlidersFromConfig();
    blurOnInteract(dom.btnRestoreDefaults);
  });

  // Interactive Orbit camera drag & zoom on the 3D viewport
  let isDraggingOrbit = false;
  let lastPointerX = 0;
  let lastPointerY = 0;

  dom.viewportCanvas.addEventListener('pointerdown', (e) => {
    if (controlState.cameraMode !== CameraMode.ORBIT) {
      return;
    }
    isDraggingOrbit = true;
    lastPointerX = e.clientX;
    lastPointerY = e.clientY;
    dom.viewportCanvas.setPointerCapture(e.pointerId);
  });

  dom.viewportCanvas.addEventListener('pointermove', (e) => {
    if (!isDraggingOrbit || controlState.cameraMode !== CameraMode.ORBIT) {
      return;
    }
    const dx = e.clientX - lastPointerX;
    const dy = e.clientY - lastPointerY;
    lastPointerX = e.clientX;
    lastPointerY = e.clientY;
    cameraController.adjustOrbit(-dx * 0.006, dy * 0.005);
  });

  const endOrbitDrag = (e) => {
    if (!isDraggingOrbit) {
      return;
    }
    isDraggingOrbit = false;
    if (dom.viewportCanvas.hasPointerCapture(e.pointerId)) {
      dom.viewportCanvas.releasePointerCapture(e.pointerId);
    }
  };
  dom.viewportCanvas.addEventListener('pointerup', endOrbitDrag);
  dom.viewportCanvas.addEventListener('pointercancel', endOrbitDrag);

  dom.viewportCanvas.addEventListener(
    'wheel',
    (e) => {
      if (controlState.cameraMode !== CameraMode.ORBIT) {
        return;
      }
      e.preventDefault();
      cameraController.adjustOrbitZoom(e.deltaY * 0.015);
    },
    { passive: false }
  );

  // Viewport resize observer
  function handleViewportResize(width, height) {
    const w = Math.max(1, Math.floor(width));
    const h = Math.max(1, Math.floor(height));
    appState.viewportWidth = w;
    appState.viewportHeight = h;
    flightScene.resize(w, h);
    flightHud.resize(w, h);
    dom.valSysViewport.textContent = `${w}x${h}`;
  }

  const resizeObserver = new ResizeObserver((entries) => {
    for (const entry of entries) {
      const { width, height } = entry.contentRect;
      handleViewportResize(width, height);
    }
  });
  resizeObserver.observe(dom.viewportContainer);
  const initialRect = dom.viewportContainer.getBoundingClientRect();
  handleViewportResize(initialRect.width, initialRect.height);

  // Keyboard backend & lifecycle cleanup
  keyboardInput.attach({
    onCycleCamera: cycleCameraMode,
    onSelectCamera: selectCameraMode,
    onReset: resetSimulation,
    onTogglePause: () => {
      appState.paused = !appState.paused;
      syncPauseUi();
    },
  });

  window.addEventListener('pagehide', () => vision.stop());

  syncThemeUi();
  syncPauseUi();
  syncCameraUi();
  syncSidebarUi();
  syncModeAndInputUi();
  syncTuningSlidersFromConfig();
  syncVisionLifecycle();

  function updateSidebarDom() {
    // Control State meters
    dom.valCtrlPitch.textContent = fmtSigned2(controlState.pitch);
    updateBidirectionalBar(dom.barCtrlPitch, controlState.pitch);

    dom.valCtrlRoll.textContent = fmtSigned2(controlState.roll);
    updateBidirectionalBar(dom.barCtrlRoll, controlState.roll);

    dom.valCtrlYaw.textContent = fmtSigned2(controlState.yaw);
    updateBidirectionalBar(dom.barCtrlYaw, controlState.yaw);

    dom.valCtrlThrottle.textContent = fmtPct(controlState.throttle);
    dom.barCtrlThrottle.style.width = `${clamp(controlState.throttle, 0, 1) * 100}%`;

    // Telemetry
    const fs = flightModel.state;
    dom.valTelemState.textContent = fs.onGround ? 'GROUNDED' : 'AIRBORNE';
    setStatusClass(dom.valTelemState, fs.onGround ? 'text-amber' : 'text-green');
    dom.valTelemAirspeed.textContent = fmtSpeed(fs.airspeed);
    dom.valTelemAltitude.textContent = fmtAlt(fs.altitude);
    dom.valTelemVspeed.textContent = fmtClimb(fs.verticalSpeed);
    dom.valTelemPitch.textContent = fmtAngleDeg(fs.pitchDeg);
    dom.valTelemRoll.textContent = fmtAngleDeg(fs.rollDeg);
    dom.valTelemHeading.textContent = fmtHeadingDeg(fs.headingDeg);
    dom.valTelemThrottle.textContent = fmtPct(controlState.throttle);
    setStatusClass(dom.valTelemThrottle, controlState.throttle > 0.01 ? 'text-green' : 'text-muted');

    // Vision panel telemetry
    if (appState.cameraFeedVisible || appState.inputSource === 'vision') {
      let trackerCls = 'text-muted';
      if (vision.status === 'TRACKING') trackerCls = 'text-green';
      else if (vision.status === 'STARTING' || vision.status === 'LOADING' || vision.status === 'ERROR' || vision.status === 'NO_HAND') {
        trackerCls = 'text-amber';
      }
      dom.valVisionTracker.textContent = vision.status;
      setStatusClass(dom.valVisionTracker, trackerCls);

      dom.valVisionPitchMode.textContent = pitchModeLabel(vision.pitchMode);
      dom.valVisionCalibration.textContent = vision.calibration.calibrated ? 'CALIBRATED' : 'UNSET';
      setStatusClass(dom.valVisionCalibration, vision.calibration.calibrated ? 'text-green' : 'text-amber');
      dom.valVisionFps.textContent = `${vision.trackingFps.toFixed(1)} FPS`;

      dom.valVisionHandLock.textContent = vision.handDetected ? 'HAND LOCKED' : 'NO HAND';
      setStatusClass(dom.valVisionHandLock, vision.handDetected ? 'text-green' : 'text-amber');

      const linkActive = appState.inputSource === 'vision' && vision.status === 'TRACKING';
      dom.valVisionLink.textContent = linkActive ? 'ACTIVE' : (appState.inputSource === 'vision' ? 'WAITING' : 'PREVIEW');
      setStatusClass(dom.valVisionLink, linkActive ? 'text-green' : 'text-amber');

      const hasErr = vision.status === 'ERROR' && Boolean(vision.lastError);
      dom.visionErrorBox.hidden = !hasErr;
      if (hasErr) {
        dom.valVisionError.textContent = vision.lastError;
      }
    }

    dom.valSysFps.textContent = `${Math.round(appState.fpsSmooth)} FPS`;
  }

  let lastTimeMs = performance.now();

  function frame(nowMs) {
    const rawDt = Math.max(0, (nowMs - lastTimeMs) / 1000);
    lastTimeMs = nowMs;
    const dt = Math.min(rawDt, 0.05);

    if (rawDt > 0.0005 && rawDt < 0.5) {
      const instFps = 1.0 / rawDt;
      appState.fpsSmooth = appState.fpsSmooth * 0.9 + instFps * 0.1;
    }

    const visionActive = appState.inputSource === 'vision';
    const kbMask = visionActive
      ? {
          pitch: appState.visionLockPitch,
          roll: false,
          yaw: false,
          throttle: appState.visionKbThrottle,
        }
      : {
          pitch: true,
          roll: true,
          yaw: true,
          throttle: true,
        };

    const visionMask = {
      pitch: !appState.visionLockPitch,
      roll: true,
      yaw: true,
      throttle: !appState.visionKbThrottle,
    };

    keyboardInput.update(controlState, dt, true, appState.paused, kbMask);
    vision.update(dt, controlState, visionActive, appState.paused, visionMask);

    if (!appState.paused) {
      flightModel.update(controlState, dt);
    }

    cameraController.update(flightModel.state, flightModel.config, controlState.cameraMode, dt);
    flightScene.render(flightModel.state, cameraController);

    if (appState.hudVisible) {
      flightHud.draw(flightModel.state, controlState);
    }

    updateSidebarDom();
    requestAnimationFrame(frame);
  }

  requestAnimationFrame(frame);
}

initApp();
