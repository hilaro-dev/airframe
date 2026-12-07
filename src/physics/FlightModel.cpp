#include "physics/FlightModel.h"

#include "raymath.h"

#include <algorithm>
#include <cmath>

namespace airframe {

namespace {

float MoveToward(float current, float target, float maxDelta) noexcept {
    if (maxDelta <= 0.0f) {
        return current;
    }
    const float diff = target - current;
    if (std::fabs(diff) <= maxDelta) {
        return target;
    }
    return current + ((diff > 0.0f) ? maxDelta : -maxDelta);
}

}  // namespace

Vector3 FlightState::Forward() const noexcept {
    return Vector3RotateByQuaternion(Vector3{0.0f, 0.0f, -1.0f}, orientation);
}

Vector3 FlightState::Right() const noexcept {
    return Vector3RotateByQuaternion(Vector3{1.0f, 0.0f, 0.0f}, orientation);
}

Vector3 FlightState::Up() const noexcept {
    return Vector3RotateByQuaternion(Vector3{0.0f, 1.0f, 0.0f}, orientation);
}

FlightModel::FlightModel(AircraftConfig config,
                         FlightPhysicsMode mode,
                         ControlMode controlMode) noexcept
    : config_(config), mode_(mode), controlMode_(controlMode) {
    Reset();
}

void FlightModel::Reset() noexcept {
    state_.position = config_.runwaySpawnPosition;
    state_.position.y = std::max(state_.position.y, config_.groundClearanceY);
    state_.velocity = Vector3{0.0f, 0.0f, 0.0f};
    state_.orientation = QuaternionIdentity();
    state_.airspeed = config_.minSpeed;
    state_.propAngleDeg = 0.0f;
    state_.onGround = true;
    RefreshDerivedTelemetry();
}

void FlightModel::Update(const ControlState& control, float dt) noexcept {
    if (dt <= 0.0f) {
        return;
    }

    switch (mode_) {
        case FlightPhysicsMode::SimplifiedKinematic:
        case FlightPhysicsMode::Aerodynamic:
            // Aerodynamic mode will plug in here in a future step; fall back cleanly for now.
            UpdateSimplifiedKinematic(control, dt);
            break;
    }
}

void FlightModel::UpdateSimplifiedKinematic(const ControlState& control, float dt) noexcept {
    const float clampedThrottle = std::clamp(control.throttle, 0.0f, 1.0f);
    const float clampedPitch = std::clamp(control.pitch, -1.0f, 1.0f);
    const float clampedRoll = std::clamp(control.roll, -1.0f, 1.0f);
    const float clampedYaw = std::clamp(control.yaw, -1.0f, 1.0f);

    // Sanitize runtime-tuned speed bounds so std::clamp invariants always hold
    const float safeMinSpeed = std::max(0.0f, config_.minSpeed);
    const float safeMaxSpeed = std::max(safeMinSpeed, config_.maxSpeed);
    const float safeMinFlight = std::clamp(config_.minFlightSpeed, safeMinSpeed, safeMaxSpeed);
    const float safeTakeoff = std::clamp(config_.takeoffSpeed, safeMinSpeed, safeMaxSpeed);
    const float safeCruise = std::clamp(config_.cruiseSpeed, std::max(1.0f, safeMinFlight), std::max(1.0f, safeMaxSpeed));

    // Propeller rotation scales linearly with throttle (1 RPM = 6 deg/s)
    const float rpm =
        config_.propIdleRpm + clampedThrottle * (config_.propMaxRpm - config_.propIdleRpm);
    state_.propAngleDeg = std::fmod(state_.propAngleDeg + rpm * 6.0f * dt, 360.0f);

    // Forward airspeed response
    const float throttleSpeed =
        safeMinSpeed + clampedThrottle * (safeMaxSpeed - safeMinSpeed);
    const float targetSpeed =
        state_.onGround ? throttleSpeed : std::max(safeMinFlight, throttleSpeed);
    const float accelRate =
        (targetSpeed >= state_.airspeed) ? std::max(0.0f, config_.acceleration)
                                         : std::max(0.0f, config_.deceleration);
    state_.airspeed = MoveToward(state_.airspeed, targetSpeed, accelRate * dt);
    state_.airspeed = std::clamp(state_.airspeed, safeMinSpeed, safeMaxSpeed);

    // Attitude integration using quaternions (right-multiply for body-local axes)
    Vector3 forward = state_.Forward();
    Vector3 right = state_.Right();

    if (state_.onGround) {
        const float steerAuthority =
            std::clamp(state_.airspeed / std::max(safeTakeoff, 1.0f), 0.0f, 1.0f);
        const float yawAngle = -clampedYaw * config_.yawRate * 0.70f * steerAuthority * dt;
        const Quaternion qSteer =
            QuaternionFromAxisAngle(Vector3{0.0f, 1.0f, 0.0f}, yawAngle);
        const Quaternion steeredQ = QuaternionMultiply(qSteer, state_.orientation);

        // Allow pitch-up rotation off the runway once above takeoff speed
        if (state_.airspeed >= safeTakeoff && clampedPitch > 0.0f) {
            if (controlMode_ == ControlMode::Stabilized) {
                const float horizLen = std::hypot(forward.x, forward.z);
                const float baseHeading =
                    (horizLen > 1e-4f) ? std::atan2(-forward.x / horizLen, -forward.z / horizLen) : 0.0f;
                const float targetPitchRad =
                    clampedPitch * std::clamp(config_.maxPitchAngleDeg, 5.0f, 80.0f) * DEG2RAD;
                const Quaternion qTarget = QuaternionNormalize(QuaternionMultiply(
                    QuaternionFromAxisAngle(Vector3{0.0f, 1.0f, 0.0f}, baseHeading + yawAngle),
                    QuaternionFromAxisAngle(Vector3{1.0f, 0.0f, 0.0f}, targetPitchRad)));
                const float alpha =
                    1.0f - std::exp(-std::max(0.5f, config_.attitudeStiffness) * dt);
                state_.orientation = QuaternionSlerp(steeredQ, qTarget, alpha);
            } else {
                const Quaternion qRotate = QuaternionFromAxisAngle(
                    Vector3{1.0f, 0.0f, 0.0f},
                    clampedPitch * config_.pitchRate * dt);
                state_.orientation = QuaternionMultiply(steeredQ, qRotate);
            }
        } else {
            state_.orientation = steeredQ;
        }
    } else {
        const float controlAuthority =
            std::clamp(state_.airspeed / std::max(safeMinFlight, 1.0f), 0.25f, 1.0f);

        // Coordinated heading turn induced by wing bank (world +Y left-multiplication)
        const float horizFactor =
            std::sqrt(std::max(0.0f, 1.0f - forward.y * forward.y));
        const float bankFactor = std::clamp(-right.y, -1.0f, 1.0f) * horizFactor;
        const float speedTurnFactor =
            std::clamp(state_.airspeed / std::max(safeCruise, 1.0f), 0.0f, 1.25f);
        const float bankTurn = -bankFactor * config_.turnRateFromBank * speedTurnFactor * dt;

        if (controlMode_ == ControlMode::Stabilized) {
            const float rudderTurn = -clampedYaw * config_.yawRate * controlAuthority * dt;
            const float headingDelta = bankTurn + rudderTurn;

            const Quaternion qTurn =
                QuaternionFromAxisAngle(Vector3{0.0f, 1.0f, 0.0f}, headingDelta);
            const Quaternion turnedQ = QuaternionMultiply(qTurn, state_.orientation);

            const float horizLen = std::hypot(forward.x, forward.z);
            float headingYaw = 0.0f;
            if (horizLen > 1e-4f) {
                headingYaw = std::atan2(-forward.x / horizLen, -forward.z / horizLen);
            }

            const float targetPitchRad =
                clampedPitch * std::clamp(config_.maxPitchAngleDeg, 5.0f, 80.0f) * DEG2RAD;
            const float targetRollRad =
                clampedRoll * std::clamp(config_.maxRollAngleDeg, 5.0f, 85.0f) * DEG2RAD;

            const Quaternion qHeading =
                QuaternionFromAxisAngle(Vector3{0.0f, 1.0f, 0.0f}, headingYaw + headingDelta);
            const Quaternion qPitch =
                QuaternionFromAxisAngle(Vector3{1.0f, 0.0f, 0.0f}, targetPitchRad);
            const Quaternion qRoll =
                QuaternionFromAxisAngle(Vector3{0.0f, 0.0f, -1.0f}, targetRollRad);
            const Quaternion qTarget = QuaternionNormalize(
                QuaternionMultiply(QuaternionMultiply(qHeading, qPitch), qRoll));

            const float alpha =
                1.0f - std::exp(-std::max(0.5f, config_.attitudeStiffness) * controlAuthority * dt);
            state_.orientation = QuaternionSlerp(turnedQ, qTarget, alpha);
        } else {
            const Quaternion qYaw = QuaternionFromAxisAngle(
                Vector3{0.0f, 1.0f, 0.0f},
                -clampedYaw * config_.yawRate * controlAuthority * dt);
            const Quaternion qPitch = QuaternionFromAxisAngle(
                Vector3{1.0f, 0.0f, 0.0f},
                clampedPitch * config_.pitchRate * controlAuthority * dt);
            const Quaternion qRoll = QuaternionFromAxisAngle(
                Vector3{0.0f, 0.0f, -1.0f},
                clampedRoll * config_.rollRate * controlAuthority * dt);

            state_.orientation = QuaternionMultiply(state_.orientation, qYaw);
            state_.orientation = QuaternionMultiply(state_.orientation, qPitch);
            state_.orientation = QuaternionMultiply(state_.orientation, qRoll);

            const Quaternion qTurn =
                QuaternionFromAxisAngle(Vector3{0.0f, 1.0f, 0.0f}, bankTurn);
            state_.orientation = QuaternionMultiply(qTurn, state_.orientation);
        }
    }

    state_.orientation = QuaternionNormalize(state_.orientation);

    // Recompute basis after rotation and advance world position
    forward = state_.Forward();
    right = state_.Right();
    state_.velocity = Vector3Scale(forward, state_.airspeed);
    state_.position = Vector3Add(state_.position, Vector3Scale(state_.velocity, dt));

    // Prevent wings, fuselage, and landing gear from clipping below ground plane (y = 0)
    const float wingDrop = std::fabs(right.y) * (0.5f * config_.wingspan);
    const float noseTailDrop = std::fabs(forward.y) * (0.5f * config_.fuselageLength);
    const float minCenterY =
        std::max({config_.groundClearanceY, wingDrop + 0.15f, noseTailDrop + 0.15f});

    if (state_.position.y <= minCenterY) {
        state_.position.y = minCenterY;
        if (state_.velocity.y < 0.0f) {
            state_.velocity.y = 0.0f;
        }

        if (forward.y <= 0.02f) {
            state_.onGround = true;

            const float horizLen = std::hypot(forward.x, forward.z);
            float headingYaw = 0.0f;
            if (horizLen > 1e-4f) {
                headingYaw = std::atan2(-forward.x / horizLen, -forward.z / horizLen);
            }
            const Quaternion levelHeading =
                QuaternionFromAxisAngle(Vector3{0.0f, 1.0f, 0.0f}, headingYaw);
            state_.orientation = QuaternionNormalize(
                QuaternionSlerp(state_.orientation, levelHeading, std::clamp(8.0f * dt, 0.0f, 1.0f)));
        }
    } else if (state_.position.y > config_.groundClearanceY + 0.12f) {
        state_.onGround = false;
    }

    RefreshDerivedTelemetry();
}

void FlightModel::RefreshDerivedTelemetry() noexcept {
    const Vector3 forward = state_.Forward();
    const Vector3 right = state_.Right();
    const Vector3 up = state_.Up();

    state_.altitude = std::max(0.0f, state_.position.y - config_.groundClearanceY);
    state_.verticalSpeed = state_.velocity.y;
    state_.pitchDeg = std::asin(std::clamp(forward.y, -1.0f, 1.0f)) * RAD2DEG;
    state_.rollDeg = std::atan2(-right.y, up.y) * RAD2DEG;

    const float rawHeading = std::atan2(forward.x, -forward.z) * RAD2DEG;
    state_.headingDeg = std::fmod(rawHeading + 360.0f, 360.0f);
}

const FlightState& FlightModel::GetState() const noexcept {
    return state_;
}

const AircraftConfig& FlightModel::GetConfig() const noexcept {
    return config_;
}

AircraftConfig& FlightModel::GetMutableConfig() noexcept {
    return config_;
}

FlightPhysicsMode FlightModel::GetMode() const noexcept {
    return mode_;
}

void FlightModel::SetMode(FlightPhysicsMode mode) noexcept {
    mode_ = mode;
}

ControlMode FlightModel::GetControlMode() const noexcept {
    return controlMode_;
}

void FlightModel::SetControlMode(ControlMode mode) noexcept {
    controlMode_ = mode;
}

}  // namespace airframe
