import * as THREE from 'three';

const DEG2RAD = Math.PI / 180;
const RAD2DEG = 180 / Math.PI;

export const CameraMode = Object.freeze({
  CHASE: 'chase',
  COCKPIT: 'cockpit',
  ORBIT: 'orbit',
});

export const CAMERA_MODE_ORDER = [
  CameraMode.CHASE,
  CameraMode.COCKPIT,
  CameraMode.ORBIT,
];

export function cameraModeLabel(mode) {
  switch (mode) {
    case CameraMode.CHASE:
      return 'Chase';
    case CameraMode.COCKPIT:
      return 'Cockpit';
    case CameraMode.ORBIT:
      return 'Orbit';
    default:
      return 'Chase';
  }
}

export const ControlMode = Object.freeze({
  RATE: 'rate',
  STABILIZED: 'stabilized',
});

export function controlModeLabel(mode) {
  return mode === ControlMode.STABILIZED ? 'Stabilized' : 'Rate';
}

export function clamp(val, min, max) {
  return Math.max(min, Math.min(max, val));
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

function expLerpAlpha(stiffness, dt) {
  if (dt <= 0) {
    return 0;
  }
  return 1 - Math.exp(-stiffness * dt);
}

/**
 * Create a decoupled ControlState matching src/core/ControlState.h.
 */
export function createControlState() {
  return {
    pitch: 0,
    roll: 0,
    yaw: 0,
    throttle: 0,
    flaps: 0,
    cameraMode: CameraMode.CHASE,
  };
}

export function clampControlState(control) {
  control.pitch = clamp(control.pitch, -1, 1);
  control.roll = clamp(control.roll, -1, 1);
  control.yaw = clamp(control.yaw, -1, 1);
  control.throttle = clamp(control.throttle, 0, 1);
  control.flaps = clamp(control.flaps, 0, 1);
}

export function resetControlState(control) {
  control.pitch = 0;
  control.roll = 0;
  control.yaw = 0;
  control.throttle = 0;
  control.flaps = 0;
  control.cameraMode = CameraMode.CHASE;
}

/**
 * Create default AircraftConfig matching src/physics/AircraftConfig.h.
 */
export function createAircraftConfig() {
  return {
    minSpeed: 0.0,
    minFlightSpeed: 11.0,
    takeoffSpeed: 14.0,
    cruiseSpeed: 28.0,
    maxSpeed: 52.0,
    acceleration: 14.0,
    deceleration: 10.0,
    pitchRate: 1.35,
    rollRate: 2.10,
    yawRate: 0.85,
    turnRateFromBank: 1.15,
    maxPitchAngleDeg: 35.0,
    maxRollAngleDeg: 60.0,
    attitudeStiffness: 5.5,
    groundClearanceY: 0.65,
    runwaySpawnPosition: { x: 0.0, y: 0.65, z: 110.0 },
    wingspan: 4.6,
    fuselageLength: 3.2,
    propIdleRpm: 240.0,
    propMaxRpm: 2400.0,
  };
}

export function enforceAircraftConfigInvariants(config) {
  config.minSpeed = Math.max(0.0, config.minSpeed);
  config.maxSpeed = Math.max(config.maxSpeed, 20.0);
  config.minFlightSpeed = clamp(config.minFlightSpeed, config.minSpeed, config.maxSpeed);
  config.takeoffSpeed = clamp(config.takeoffSpeed, config.minSpeed, config.maxSpeed);
  config.cruiseSpeed = clamp(0.5 * (config.minFlightSpeed + config.maxSpeed), 1.0, config.maxSpeed);
  config.maxPitchAngleDeg = clamp(config.maxPitchAngleDeg, 5.0, 80.0);
  config.maxRollAngleDeg = clamp(config.maxRollAngleDeg, 5.0, 85.0);
  config.attitudeStiffness = clamp(config.attitudeStiffness, 0.5, 20.0);
}

const AXIS_X = new THREE.Vector3(1, 0, 0);
const AXIS_Y = new THREE.Vector3(0, 1, 0);
const AXIS_NEG_Z = new THREE.Vector3(0, 0, -1);

/**
 * Isolated quaternion-based Simplified Kinematic flight model.
 * Consumes normalized ControlState without reading input devices directly.
 */
export class FlightModel {
  constructor(config = createAircraftConfig(), controlMode = ControlMode.RATE) {
    this.config = config;
    this.controlMode = controlMode;
    this.state = {
      position: new THREE.Vector3(),
      velocity: new THREE.Vector3(),
      orientation: new THREE.Quaternion(),
      forward: new THREE.Vector3(0, 0, -1),
      right: new THREE.Vector3(1, 0, 0),
      up: new THREE.Vector3(0, 1, 0),
      airspeed: 0,
      verticalSpeed: 0,
      altitude: 0,
      pitchDeg: 0,
      rollDeg: 0,
      headingDeg: 0,
      propAngleDeg: 0,
      onGround: true,
    };

    this._qScratchA = new THREE.Quaternion();
    this._qScratchB = new THREE.Quaternion();
    this._qScratchC = new THREE.Quaternion();
    this._qTarget = new THREE.Quaternion();
    this._vForward = new THREE.Vector3();
    this._vRight = new THREE.Vector3();

    this.reset();
  }

  reset() {
    const spawn = this.config.runwaySpawnPosition;
    this.state.position.set(spawn.x, Math.max(spawn.y, this.config.groundClearanceY), spawn.z);
    this.state.velocity.set(0, 0, 0);
    this.state.orientation.identity();
    this.state.airspeed = this.config.minSpeed;
    this.state.propAngleDeg = 0;
    this.state.onGround = true;
    this._refreshDerivedTelemetry();
  }

  setControlMode(mode) {
    this.controlMode = mode;
  }

  getControlMode() {
    return this.controlMode;
  }

  update(control, dt) {
    if (dt <= 0) {
      return;
    }

    const cfg = this.config;
    const clampedThrottle = clamp(control.throttle, 0, 1);
    const clampedPitch = clamp(control.pitch, -1, 1);
    const clampedRoll = clamp(control.roll, -1, 1);
    const clampedYaw = clamp(control.yaw, -1, 1);

    const safeMinSpeed = Math.max(0, cfg.minSpeed);
    const safeMaxSpeed = Math.max(safeMinSpeed, cfg.maxSpeed);
    const safeMinFlight = clamp(cfg.minFlightSpeed, safeMinSpeed, safeMaxSpeed);
    const safeTakeoff = clamp(cfg.takeoffSpeed, safeMinSpeed, safeMaxSpeed);
    const safeCruise = clamp(cfg.cruiseSpeed, Math.max(1, safeMinFlight), Math.max(1, safeMaxSpeed));

    const rpm = cfg.propIdleRpm + clampedThrottle * (cfg.propMaxRpm - cfg.propIdleRpm);
    this.state.propAngleDeg = (this.state.propAngleDeg + rpm * 6.0 * dt) % 360.0;

    const throttleSpeed = safeMinSpeed + clampedThrottle * (safeMaxSpeed - safeMinSpeed);
    const targetSpeed = this.state.onGround ? throttleSpeed : Math.max(safeMinFlight, throttleSpeed);
    const accelRate = targetSpeed >= this.state.airspeed
      ? Math.max(0, cfg.acceleration)
      : Math.max(0, cfg.deceleration);
    this.state.airspeed = clamp(
      moveToward(this.state.airspeed, targetSpeed, accelRate * dt),
      safeMinSpeed,
      safeMaxSpeed
    );

    this._vForward.set(0, 0, -1).applyQuaternion(this.state.orientation);
    this._vRight.set(1, 0, 0).applyQuaternion(this.state.orientation);

    if (this.state.onGround) {
      const steerAuthority = clamp(this.state.airspeed / Math.max(safeTakeoff, 1), 0, 1);
      const yawAngle = -clampedYaw * cfg.yawRate * 0.70 * steerAuthority * dt;
      this._qScratchA.setFromAxisAngle(AXIS_Y, yawAngle);
      this.state.orientation.premultiply(this._qScratchA);

      if (this.state.airspeed >= safeTakeoff && clampedPitch > 0) {
        if (this.controlMode === ControlMode.STABILIZED) {
          const horizLen = Math.hypot(this._vForward.x, this._vForward.z);
          const baseHeading = horizLen > 1e-4
            ? Math.atan2(-this._vForward.x / horizLen, -this._vForward.z / horizLen)
            : 0;
          const targetPitchRad = clampedPitch * clamp(cfg.maxPitchAngleDeg, 5, 80) * DEG2RAD;
          this._qScratchA.setFromAxisAngle(AXIS_Y, baseHeading + yawAngle);
          this._qScratchB.setFromAxisAngle(AXIS_X, targetPitchRad);
          this._qTarget.copy(this._qScratchA).multiply(this._qScratchB).normalize();
          const alpha = 1 - Math.exp(-Math.max(0.5, cfg.attitudeStiffness) * dt);
          this.state.orientation.slerp(this._qTarget, alpha);
        } else {
          this._qScratchA.setFromAxisAngle(AXIS_X, clampedPitch * cfg.pitchRate * dt);
          this.state.orientation.multiply(this._qScratchA);
        }
      }
    } else {
      const controlAuthority = clamp(this.state.airspeed / Math.max(safeMinFlight, 1), 0.25, 1.0);
      const horizFactor = Math.sqrt(Math.max(0, 1 - this._vForward.y * this._vForward.y));
      const bankFactor = clamp(-this._vRight.y, -1, 1) * horizFactor;
      const speedTurnFactor = clamp(this.state.airspeed / Math.max(safeCruise, 1), 0, 1.25);
      const bankTurn = -bankFactor * cfg.turnRateFromBank * speedTurnFactor * dt;

      if (this.controlMode === ControlMode.STABILIZED) {
        const rudderTurn = -clampedYaw * cfg.yawRate * controlAuthority * dt;
        const headingDelta = bankTurn + rudderTurn;

        this._qScratchA.setFromAxisAngle(AXIS_Y, headingDelta);
        this.state.orientation.premultiply(this._qScratchA);

        const horizLen = Math.hypot(this._vForward.x, this._vForward.z);
        const headingYaw = horizLen > 1e-4
          ? Math.atan2(-this._vForward.x / horizLen, -this._vForward.z / horizLen)
          : 0;

        const targetPitchRad = clampedPitch * clamp(cfg.maxPitchAngleDeg, 5, 80) * DEG2RAD;
        const targetRollRad = clampedRoll * clamp(cfg.maxRollAngleDeg, 5, 85) * DEG2RAD;

        this._qScratchA.setFromAxisAngle(AXIS_Y, headingYaw + headingDelta);
        this._qScratchB.setFromAxisAngle(AXIS_X, targetPitchRad);
        this._qScratchC.setFromAxisAngle(AXIS_NEG_Z, targetRollRad);
        this._qTarget
          .copy(this._qScratchA)
          .multiply(this._qScratchB)
          .multiply(this._qScratchC)
          .normalize();

        const alpha = 1 - Math.exp(-Math.max(0.5, cfg.attitudeStiffness) * controlAuthority * dt);
        this.state.orientation.slerp(this._qTarget, alpha);
      } else {
        this._qScratchA.setFromAxisAngle(AXIS_Y, -clampedYaw * cfg.yawRate * controlAuthority * dt);
        this._qScratchB.setFromAxisAngle(AXIS_X, clampedPitch * cfg.pitchRate * controlAuthority * dt);
        this._qScratchC.setFromAxisAngle(AXIS_NEG_Z, clampedRoll * cfg.rollRate * controlAuthority * dt);

        this.state.orientation
          .multiply(this._qScratchA)
          .multiply(this._qScratchB)
          .multiply(this._qScratchC);

        this._qScratchA.setFromAxisAngle(AXIS_Y, bankTurn);
        this.state.orientation.premultiply(this._qScratchA);
      }
    }

    this.state.orientation.normalize();

    this._vForward.set(0, 0, -1).applyQuaternion(this.state.orientation);
    this._vRight.set(1, 0, 0).applyQuaternion(this.state.orientation);

    this.state.velocity.copy(this._vForward).multiplyScalar(this.state.airspeed);
    this.state.position.addScaledVector(this.state.velocity, dt);

    const wingDrop = Math.abs(this._vRight.y) * (0.5 * cfg.wingspan);
    const noseTailDrop = Math.abs(this._vForward.y) * (0.5 * cfg.fuselageLength);
    const minCenterY = Math.max(cfg.groundClearanceY, wingDrop + 0.15, noseTailDrop + 0.15);

    if (this.state.position.y <= minCenterY) {
      this.state.position.y = minCenterY;
      if (this.state.velocity.y < 0) {
        this.state.velocity.y = 0;
      }

      if (this._vForward.y <= 0.02) {
        this.state.onGround = true;
        const horizLen = Math.hypot(this._vForward.x, this._vForward.z);
        const headingYaw = horizLen > 1e-4
          ? Math.atan2(-this._vForward.x / horizLen, -this._vForward.z / horizLen)
          : 0;
        this._qTarget.setFromAxisAngle(AXIS_Y, headingYaw);
        this.state.orientation.slerp(this._qTarget, clamp(8.0 * dt, 0, 1)).normalize();
      }
    } else if (this.state.position.y > cfg.groundClearanceY + 0.12) {
      this.state.onGround = false;
    }

    this._refreshDerivedTelemetry();
  }

  _refreshDerivedTelemetry() {
    const s = this.state;
    s.forward.set(0, 0, -1).applyQuaternion(s.orientation).normalize();
    s.right.set(1, 0, 0).applyQuaternion(s.orientation).normalize();
    s.up.set(0, 1, 0).applyQuaternion(s.orientation).normalize();

    s.altitude = Math.max(0, s.position.y - this.config.groundClearanceY);
    s.verticalSpeed = s.velocity.y;
    s.pitchDeg = Math.asin(clamp(s.forward.y, -1, 1)) * RAD2DEG;
    s.rollDeg = Math.atan2(-s.right.y, s.up.y) * RAD2DEG;

    const rawHeading = Math.atan2(s.forward.x, -s.forward.z) * RAD2DEG;
    s.headingDeg = ((rawHeading % 360) + 360) % 360;
  }
}

/**
 * 3-mode camera controller: Chase, Cockpit (FPV), and interactive Orbit.
 */
export class CameraController {
  constructor() {
    this.config = {
      chaseDistance: 9.5,
      chaseHeight: 2.8,
      chaseLookAhead: 6.0,
      chasePosStiffness: 7.5,
      chaseTargetStiffness: 12.0,
      chaseUpStiffness: 6.0,
      chaseFov: 54.0,
      cockpitFov: 68.0,
      orbitFov: 50.0,
    };

    this.position = new THREE.Vector3(0, 3.5, 119.5);
    this.target = new THREE.Vector3(0, 1, 104);
    this.up = new THREE.Vector3(0, 1, 0);
    this.fov = this.config.chaseFov;

    this.orbitAzimuth = 0.62;
    this.orbitElevation = 0.26;
    this.orbitDistance = 13.5;

    this._activeMode = CameraMode.CHASE;
    this._initialized = false;

    this._desiredPos = new THREE.Vector3();
    this._desiredTarget = new THREE.Vector3();
    this._desiredUp = new THREE.Vector3();
    this._worldUp = new THREE.Vector3(0, 1, 0);
  }

  reset(flightState, aircraftConfig, mode) {
    this._activeMode = mode;
    this._initialized = false;
    this.orbitAzimuth = 0.62;
    this.orbitElevation = 0.26;
    this.orbitDistance = 13.5;
    this.update(flightState, aircraftConfig, mode, 0);
  }

  adjustOrbit(dAzimuth, dElevation) {
    this.orbitAzimuth += dAzimuth;
    this.orbitElevation = clamp(this.orbitElevation + dElevation, 0.04, 1.45);
  }

  adjustOrbitZoom(dDistance) {
    this.orbitDistance = clamp(this.orbitDistance + dDistance, 5.5, 45.0);
  }

  update(flightState, aircraftConfig, mode, dt) {
    const snap = !this._initialized || mode !== this._activeMode;
    this._activeMode = mode;
    this._initialized = true;

    const forward = flightState.forward;
    const aircraftUp = flightState.up;
    const pos = flightState.position;

    if (mode === CameraMode.CHASE) {
      this._desiredPos
        .copy(pos)
        .addScaledVector(forward, -this.config.chaseDistance)
        .addScaledVector(this._worldUp, this.config.chaseHeight);
      this._desiredPos.y = Math.max(1.0, this._desiredPos.y);

      this._desiredTarget
        .copy(pos)
        .addScaledVector(forward, this.config.chaseLookAhead);
      this._desiredTarget.y += 0.35;

      if (aircraftUp.y > -0.2) {
        this._desiredUp.copy(this._worldUp).lerp(aircraftUp, 0.25).normalize();
      } else {
        this._desiredUp.copy(this._worldUp);
      }

      if (snap) {
        this.position.copy(this._desiredPos);
        this.target.copy(this._desiredTarget);
        this.up.copy(this._desiredUp);
        this.fov = this.config.chaseFov;
      } else {
        const posAlpha = expLerpAlpha(this.config.chasePosStiffness, dt);
        const targetAlpha = expLerpAlpha(this.config.chaseTargetStiffness, dt);
        const upAlpha = expLerpAlpha(this.config.chaseUpStiffness, dt);

        this.position.lerp(this._desiredPos, posAlpha);
        this.position.y = Math.max(1.0, this.position.y);
        this.target.lerp(this._desiredTarget, targetAlpha);
        this.up.lerp(this._desiredUp, upAlpha).normalize();
        this.fov += (this.config.chaseFov - this.fov) * posAlpha;
      }
      return;
    }

    if (mode === CameraMode.COCKPIT) {
      const noseOffset = aircraftConfig.fuselageLength * 0.57;
      this.position
        .copy(pos)
        .addScaledVector(forward, noseOffset)
        .addScaledVector(aircraftUp, 0.22);
      this.target.copy(this.position).addScaledVector(forward, 60.0);
      this.up.copy(aircraftUp);
      this.fov = this.config.cockpitFov;
      return;
    }

    // Orbit mode: free camera orbiting around the moving aircraft
    const cosEl = Math.cos(this.orbitElevation);
    const sinEl = Math.sin(this.orbitElevation);
    const offsetX = Math.sin(this.orbitAzimuth) * cosEl * this.orbitDistance;
    const offsetY = sinEl * this.orbitDistance;
    const offsetZ = Math.cos(this.orbitAzimuth) * cosEl * this.orbitDistance;

    this._desiredPos.set(
      pos.x + offsetX,
      Math.max(1.0, pos.y + offsetY),
      pos.z + offsetZ
    );
    this._desiredTarget.set(pos.x, pos.y + 0.25, pos.z);

    if (snap) {
      this.position.copy(this._desiredPos);
      this.target.copy(this._desiredTarget);
      this.up.copy(this._worldUp);
      this.fov = this.config.orbitFov;
    } else {
      const alpha = expLerpAlpha(14.0, dt);
      this.position.lerp(this._desiredPos, alpha);
      this.position.y = Math.max(1.0, this.position.y);
      this.target.lerp(this._desiredTarget, alpha);
      this.up.copy(this._worldUp);
      this.fov += (this.config.orbitFov - this.fov) * alpha;
    }
  }
}

function createCylinderBetween(start, end, radiusStart, radiusEnd, segments, material) {
  const dir = new THREE.Vector3().subVectors(end, start);
  const len = dir.length();
  const geo = new THREE.CylinderGeometry(radiusEnd, radiusStart, Math.max(len, 1e-4), segments);
  const mesh = new THREE.Mesh(geo, material);
  mesh.position.copy(start).add(end).multiplyScalar(0.5);

  const up = new THREE.Vector3(0, 1, 0);
  const unitDir = dir.normalize();
  const dot = up.dot(unitDir);
  if (dot < -0.99999) {
    mesh.quaternion.setFromAxisAngle(new THREE.Vector3(1, 0, 0), Math.PI);
  } else {
    mesh.quaternion.setFromUnitVectors(up, unitDir);
  }
  return mesh;
}

function createBox(w, h, d, material, x = 0, y = 0, z = 0) {
  const mesh = new THREE.Mesh(new THREE.BoxGeometry(w, h, d), material);
  mesh.position.set(x, y, z);
  return mesh;
}

function createGroundStrip(w, d, y, material, x = 0, z = 0) {
  const mesh = new THREE.Mesh(new THREE.PlaneGeometry(w, d), material);
  mesh.rotation.x = -Math.PI / 2;
  mesh.position.set(x, y, z);
  return mesh;
}

/**
 * Three.js daylight 3D flight scene matching src/world/WorldRenderer.cpp.
 */
export class FlightScene {
  constructor(canvas, aircraftConfig) {
    this.canvas = canvas;
    this.aircraftConfig = aircraftConfig;

    this.renderer = new THREE.WebGLRenderer({
      canvas,
      antialias: true,
      powerPreference: 'high-performance',
    });
    this.renderer.setPixelRatio(Math.min(window.devicePixelRatio || 1, 2));
    this.renderer.outputColorSpace = THREE.SRGBColorSpace;

    this.scene = new THREE.Scene();
    const horizonHex = 0xC9D6E0;
    this.scene.background = new THREE.Color(horizonHex);
    this.scene.fog = new THREE.Fog(horizonHex, 280, 1350);

    this.camera = new THREE.PerspectiveCamera(54, 16 / 9, 0.1, 4500);

    const hemiLight = new THREE.HemisphereLight(0xDCE8F4, 0x7B8870, 0.95);
    this.scene.add(hemiLight);

    const sunLight = new THREE.DirectionalLight(0xFFF9EE, 1.05);
    sunLight.position.set(55, 68, -48);
    this.scene.add(sunLight);

    this.skyGroup = this._buildSkyDome();
    this.scene.add(this.skyGroup);

    const { groundPlane, gridGroup } = this._buildGroundAndGrid();
    this.groundPlane = groundPlane;
    this.gridGroup = gridGroup;
    this.scene.add(this.groundPlane);
    this.scene.add(this.gridGroup);

    this.airfieldGroup = this._buildRunwayAndAirfield();
    this.scene.add(this.airfieldGroup);

    this.hillsGroup = this._buildHills();
    this.scene.add(this.hillsGroup);

    const { aircraftGroup, propGroup } = this._buildAircraft(aircraftConfig);
    this.aircraftGroup = aircraftGroup;
    this.propGroup = propGroup;
    this.scene.add(this.aircraftGroup);

    this.shadowGroup = this._buildAircraftShadow(aircraftConfig);
    this.scene.add(this.shadowGroup);
  }

  _buildSkyDome() {
    const group = new THREE.Group();
    const bands = [
      { elevDeg: -90, hex: 0xB0BCB8 },
      { elevDeg: -8, hex: 0xBCC7C6 },
      { elevDeg: 0, hex: 0xC9D6E0 },
      { elevDeg: 8, hex: 0xAEC8E0 },
      { elevDeg: 24, hex: 0x84AED4 },
      { elevDeg: 52, hex: 0x5C8CBC },
      { elevDeg: 90, hex: 0x4472A6 },
    ];

    const domeRadius = 2100;
    const azimuthSegments = 24;
    const positions = [];
    const colors = [];
    const indices = [];

    for (let b = 0; b < bands.length; b += 1) {
      const elev = bands[b].elevDeg * DEG2RAD;
      const y = Math.sin(elev) * domeRadius;
      const r = Math.cos(elev) * domeRadius;
      const col = new THREE.Color(bands[b].hex);

      for (let s = 0; s <= azimuthSegments; s += 1) {
        const a = (2 * Math.PI * s) / azimuthSegments;
        positions.push(Math.cos(a) * r, y, Math.sin(a) * r);
        colors.push(col.r, col.g, col.b);
      }
    }

    const rowStride = azimuthSegments + 1;
    for (let b = 0; b < bands.length - 1; b += 1) {
      for (let s = 0; s < azimuthSegments; s += 1) {
        const i00 = b * rowStride + s;
        const i10 = i00 + 1;
        const i01 = (b + 1) * rowStride + s;
        const i11 = i01 + 1;
        indices.push(i00, i11, i10, i00, i01, i11);
      }
    }

    const domeGeo = new THREE.BufferGeometry();
    domeGeo.setAttribute('position', new THREE.Float32BufferAttribute(positions, 3));
    domeGeo.setAttribute('color', new THREE.Float32BufferAttribute(colors, 3));
    domeGeo.setIndex(indices);

    const domeMat = new THREE.MeshBasicMaterial({
      vertexColors: true,
      side: THREE.DoubleSide,
      depthWrite: false,
      fog: false,
    });
    group.add(new THREE.Mesh(domeGeo, domeMat));

    const sunDir = new THREE.Vector3(0.55, 0.56, -0.62).normalize();
    const sunDisc = new THREE.Mesh(
      new THREE.SphereGeometry(48, 16, 12),
      new THREE.MeshBasicMaterial({ color: 0xF8F4E8, fog: false })
    );
    sunDisc.position.copy(sunDir).multiplyScalar(1900);
    group.add(sunDisc);

    return group;
  }

  _buildGroundAndGrid() {
    const groundPlane = new THREE.Mesh(
      new THREE.PlaneGeometry(3600, 3600),
      new THREE.MeshLambertMaterial({ color: 0x829074 })
    );
    groundPlane.rotation.x = -Math.PI / 2;

    const gridGroup = new THREE.Group();
    const halfSteps = 32;
    const spacing = 25;
    const halfSpan = halfSteps * spacing;
    const y = 0.025;

    const minorPts = [];
    const majorPts = [];

    for (let i = -halfSteps; i <= halfSteps; i += 1) {
      const offset = i * spacing;
      const isMajor = Math.round(offset) % 100 === 0;
      const target = isMajor ? majorPts : minorPts;
      target.push(-halfSpan, y, offset, halfSpan, y, offset);
      target.push(offset, y, -halfSpan, offset, y, halfSpan);
    }

    const minorGeo = new THREE.BufferGeometry();
    minorGeo.setAttribute('position', new THREE.Float32BufferAttribute(minorPts, 3));
    gridGroup.add(new THREE.LineSegments(minorGeo, new THREE.LineBasicMaterial({ color: 0x748268 })));

    const majorGeo = new THREE.BufferGeometry();
    majorGeo.setAttribute('position', new THREE.Float32BufferAttribute(majorPts, 3));
    gridGroup.add(new THREE.LineSegments(majorGeo, new THREE.LineBasicMaterial({ color: 0x62705A })));

    return { groundPlane, gridGroup };
  }

  _buildRunwayAndAirfield() {
    const group = new THREE.Group();
    const shoulderMat = new THREE.MeshLambertMaterial({ color: 0x686C72 });
    const asphaltMat = new THREE.MeshLambertMaterial({ color: 0x383C44 });
    const markingMat = new THREE.MeshLambertMaterial({ color: 0xE0E4EA });
    const bodyMat = new THREE.MeshLambertMaterial({ color: 0xA8AEB6 });
    const trimMat = new THREE.MeshLambertMaterial({ color: 0x484E58 });
    const cabMat = new THREE.MeshLambertMaterial({ color: 0x425666 });
    const wireMat = new THREE.LineBasicMaterial({ color: 0x484E58 });

    // Runway shoulder & main asphalt strip
    group.add(createGroundStrip(28, 272, 0.035, shoulderMat));
    group.add(createGroundStrip(22, 260, 0.050, asphaltMat));

    // Side edge stripes
    group.add(createGroundStrip(0.45, 254, 0.065, markingMat, -10.2, 0));
    group.add(createGroundStrip(0.45, 254, 0.065, markingMat, 10.2, 0));

    // Threshold piano-key bars
    for (const endZ of [-123, 123]) {
      for (let k = -3; k <= 3; k += 1) {
        if (k === 0) {
          continue;
        }
        group.add(createGroundStrip(0.9, 7.5, 0.065, markingMat, k * 2.5, endZ));
      }
    }

    // Aiming point blocks
    for (const aimZ of [-88, 88]) {
      group.add(createGroundStrip(2.2, 11, 0.065, markingMat, -4.8, aimZ));
      group.add(createGroundStrip(2.2, 11, 0.065, markingMat, 4.8, aimZ));
    }

    // Dashed centerline
    for (let z = -105; z <= 105; z += 14) {
      group.add(createGroundStrip(0.55, 7.0, 0.065, markingMat, 0, z));
    }

    // Taxiway & concrete apron east of runway
    group.add(createGroundStrip(20, 8, 0.042, shoulderMat, 20, 58));
    group.add(createGroundStrip(24, 34, 0.046, shoulderMat, 35, 64));

    // Hangar + wireframe trim + roof cap
    const hangar = createBox(14, 7, 18, bodyMat, 41, 3.5, 66);
    group.add(hangar);
    const hangarEdges = new THREE.LineSegments(new THREE.EdgesGeometry(hangar.geometry), wireMat);
    hangarEdges.position.copy(hangar.position);
    group.add(hangarEdges);
    group.add(createBox(14.6, 0.6, 18.6, trimMat, 41, 7.25, 66));

    // Control tower matching CameraController::towerCameraPosition {34, 16.5, 40}
    const towerX = 34;
    const towerY = 16.5;
    const towerZ = 40;
    const cabCenterY = Math.max(6.0, towerY - 1.6);
    const shaftHeight = Math.max(4.0, cabCenterY - 1.1);

    const shaft = createBox(3.2, shaftHeight, 3.2, bodyMat, towerX, shaftHeight * 0.5, towerZ);
    group.add(shaft);
    const shaftEdges = new THREE.LineSegments(new THREE.EdgesGeometry(shaft.geometry), wireMat);
    shaftEdges.position.copy(shaft.position);
    group.add(shaftEdges);

    group.add(createBox(5.0, 2.1, 5.0, cabMat, towerX, cabCenterY, towerZ));
    group.add(createBox(5.6, 0.4, 5.6, trimMat, towerX, cabCenterY + 1.25, towerZ));

    return group;
  }

  _buildHills() {
    const group = new THREE.Group();
    const palette = [
      new THREE.MeshLambertMaterial({ color: 0x708064, flatShading: true }),
      new THREE.MeshLambertMaterial({ color: 0x687860, flatShading: true }),
      new THREE.MeshLambertMaterial({ color: 0x7A846C, flatShading: true }),
      new THREE.MeshLambertMaterial({ color: 0x767A72, flatShading: true }),
    ];

    const totalHills = 42;
    for (let i = 0; i < totalHills; i += 1) {
      const angle = i * 0.43 + 0.25;
      const ringDist = 290 + ((i * 97) % 760);
      const x = Math.cos(angle) * ringDist;
      const z = Math.sin(angle) * ringDist;

      if (Math.abs(x) < 120 && Math.abs(z) < 260) {
        continue;
      }

      const radius = 65 + ((i * 31) % 125);
      const height = 18 + ringDist * 0.055 + ((i * 17) % 38);
      const sides = 6 + (i % 3);

      const cone = new THREE.Mesh(
        new THREE.ConeGeometry(radius, height, sides),
        palette[i % palette.length]
      );
      cone.position.set(x, height * 0.5 - 0.5, z);
      cone.rotation.y = i * 0.71;
      group.add(cone);
    }

    return group;
  }

  _buildAircraft(config) {
    const L = config.fuselageLength;
    const W = config.wingspan;
    const G = config.groundClearanceY;

    const fuselageMat = new THREE.MeshLambertMaterial({ color: 0xBAC0C8 });
    const undersideMat = new THREE.MeshLambertMaterial({ color: 0x747B86 });
    const wingMat = new THREE.MeshLambertMaterial({ color: 0xCED3DA });
    const ctrlMat = new THREE.MeshLambertMaterial({ color: 0x58606C });
    const canopyMat = new THREE.MeshLambertMaterial({ color: 0x2E343E });
    const tailAmberMat = new THREE.MeshLambertMaterial({ color: 0xC98A2E });
    const portTipMat = new THREE.MeshLambertMaterial({ color: 0xAA4444 });
    const starboardTipMat = new THREE.MeshLambertMaterial({ color: 0x459662 });
    const gearMat = new THREE.MeshLambertMaterial({ color: 0x2C3038 });
    const blurMat = new THREE.MeshBasicMaterial({
      color: 0xE0E6EE,
      transparent: true,
      opacity: 0.16,
      depthWrite: false,
    });

    const aircraftGroup = new THREE.Group();

    // Main fuselage & belly strip
    aircraftGroup.add(createBox(L * 0.13, L * 0.12, L * 0.54, fuselageMat, 0, 0, 0));
    aircraftGroup.add(createBox(L * 0.11, L * 0.03, L * 0.50, undersideMat, 0, -L * 0.048, 0));

    // Upper sensor fairing / canopy
    aircraftGroup.add(createBox(L * 0.095, L * 0.06, L * 0.24, canopyMat, 0, L * 0.075, -L * 0.06));

    // Tapered nose cone & tail boom
    aircraftGroup.add(createCylinderBetween(
      new THREE.Vector3(0, 0, -L * 0.27),
      new THREE.Vector3(0, 0, -L * 0.48),
      L * 0.068,
      L * 0.030,
      12,
      fuselageMat
    ));
    aircraftGroup.add(createCylinderBetween(
      new THREE.Vector3(0, L * 0.01, L * 0.25),
      new THREE.Vector3(0, L * 0.03, L * 0.56),
      L * 0.050,
      L * 0.026,
      10,
      undersideMat
    ));

    // High-mounted main wing, aileron strip, port/starboard wingtips
    aircraftGroup.add(createBox(W, L * 0.026, L * 0.19, wingMat, 0, L * 0.055, -L * 0.02));
    aircraftGroup.add(createBox(W * 0.86, L * 0.018, L * 0.040, ctrlMat, 0, L * 0.052, L * 0.088));
    aircraftGroup.add(createBox(W * 0.035, L * 0.032, L * 0.19, portTipMat, -W * 0.49, L * 0.058, -L * 0.02));
    aircraftGroup.add(createBox(W * 0.035, L * 0.032, L * 0.19, starboardTipMat, W * 0.49, L * 0.058, -L * 0.02));

    // Horizontal stabilizer & vertical fin with amber visibility stripe
    aircraftGroup.add(createBox(W * 0.34, L * 0.020, L * 0.11, wingMat, 0, L * 0.04, L * 0.50));
    aircraftGroup.add(createBox(L * 0.022, L * 0.21, L * 0.13, fuselageMat, 0, L * 0.15, L * 0.48));
    aircraftGroup.add(createBox(L * 0.026, L * 0.035, L * 0.11, tailAmberMat, 0, L * 0.245, L * 0.49));

    // Fixed tricycle landing gear
    const wheelRadius = Math.min(0.11, G * 0.18);
    const strutBottomY = -G + wheelRadius;

    aircraftGroup.add(createCylinderBetween(
      new THREE.Vector3(0, -L * 0.05, -L * 0.25),
      new THREE.Vector3(0, strutBottomY, -L * 0.28),
      0.025,
      0.022,
      6,
      ctrlMat
    ));
    const noseWheel = new THREE.Mesh(new THREE.SphereGeometry(wheelRadius, 8, 8), gearMat);
    noseWheel.position.set(0, strutBottomY, -L * 0.28);
    aircraftGroup.add(noseWheel);

    for (const side of [-1, 1]) {
      const gearX = side * W * 0.11;
      aircraftGroup.add(createCylinderBetween(
        new THREE.Vector3(side * L * 0.04, -L * 0.05, L * 0.07),
        new THREE.Vector3(gearX, strutBottomY, L * 0.09),
        0.025,
        0.022,
        6,
        ctrlMat
      ));
      const wheel = new THREE.Mesh(new THREE.SphereGeometry(wheelRadius, 8, 8), gearMat);
      wheel.position.set(gearX, strutBottomY, L * 0.09);
      aircraftGroup.add(wheel);
    }

    // Nose spinner
    aircraftGroup.add(createCylinderBetween(
      new THREE.Vector3(0, 0, -L * 0.48),
      new THREE.Vector3(0, 0, -L * 0.54),
      L * 0.032,
      0.004,
      10,
      canopyMat
    ));

    // Rotating propeller group + subtle prop blur disc
    const propGroup = new THREE.Group();
    propGroup.position.set(0, 0, -L * 0.505);
    const propSpan = W * 0.20;
    propGroup.add(createBox(propSpan, L * 0.020, L * 0.010, gearMat));
    propGroup.add(createBox(propSpan * 0.09, L * 0.022, L * 0.012, tailAmberMat, -propSpan * 0.45, 0, 0));
    propGroup.add(createBox(propSpan * 0.09, L * 0.022, L * 0.012, tailAmberMat, propSpan * 0.45, 0, 0));
    aircraftGroup.add(propGroup);

    aircraftGroup.add(createCylinderBetween(
      new THREE.Vector3(0, 0, -L * 0.508),
      new THREE.Vector3(0, 0, -L * 0.502),
      propSpan * 0.5,
      propSpan * 0.5,
      16,
      blurMat
    ));

    return { aircraftGroup, propGroup };
  }

  _buildAircraftShadow(config) {
    const group = new THREE.Group();
    this.shadowMaterial = new THREE.MeshBasicMaterial({
      color: 0x1C2026,
      transparent: true,
      opacity: 0.45,
      depthWrite: false,
    });

    const wingShadow = createGroundStrip(config.wingspan * 0.85, config.fuselageLength * 0.20, 0, this.shadowMaterial);
    const fuseShadow = createGroundStrip(
      config.fuselageLength * 0.14,
      config.fuselageLength * 0.90,
      0,
      this.shadowMaterial,
      0,
      config.fuselageLength * 0.12
    );
    group.add(wingShadow, fuseShadow);
    group.position.y = 0.08;
    return group;
  }

  resize(width, height) {
    if (width <= 0 || height <= 0) {
      return;
    }
    this.renderer.setSize(width, height, false);
    this.camera.aspect = width / height;
    this.camera.updateProjectionMatrix();
  }

  render(flightState, cameraController) {
    this.aircraftGroup.position.copy(flightState.position);
    this.aircraftGroup.quaternion.copy(flightState.orientation);
    this.propGroup.rotation.z = flightState.propAngleDeg * DEG2RAD;

    const alt = Math.max(0, flightState.altitude);
    if (alt > 160) {
      this.shadowGroup.visible = false;
    } else {
      this.shadowGroup.visible = true;
      const scale = 1.0 + alt * 0.012;
      this.shadowGroup.position.set(flightState.position.x, 0.08, flightState.position.z);
      this.shadowGroup.rotation.y = Math.atan2(-flightState.forward.x, -flightState.forward.z);
      this.shadowGroup.scale.set(scale, 1, scale);
      this.shadowMaterial.opacity = clamp(0.45 * (1.0 - alt / 160.0), 0, 0.45);
    }

    const snapGroundX = Math.floor(flightState.position.x / 50) * 50;
    const snapGroundZ = Math.floor(flightState.position.z / 50) * 50;
    this.groundPlane.position.set(snapGroundX, 0, snapGroundZ);

    const snapGridX = Math.floor(flightState.position.x / 100) * 100;
    const snapGridZ = Math.floor(flightState.position.z / 100) * 100;
    this.gridGroup.position.set(snapGridX, 0, snapGridZ);

    this.camera.position.copy(cameraController.position);
    this.camera.up.copy(cameraController.up);
    this.camera.lookAt(cameraController.target);
    if (Math.abs(this.camera.fov - cameraController.fov) > 1e-3) {
      this.camera.fov = cameraController.fov;
      this.camera.updateProjectionMatrix();
    }

    this.skyGroup.position.copy(this.camera.position);
    this.renderer.render(this.scene, this.camera);
  }
}
