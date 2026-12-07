#include "input/KeyboardInput.h"

#include "raylib.h"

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

float UpdateAxis(float current,
                 bool negativePressed,
                 bool positivePressed,
                 float dt,
                 const KeyboardInputConfig& config) noexcept {
    const float target =
        (positivePressed ? 1.0f : 0.0f) - (negativePressed ? 1.0f : 0.0f);
    const float rate = (target != 0.0f) ? config.axisAttackRate : config.axisReturnRate;
    return MoveToward(current, target, rate * dt);
}

}  // namespace

KeyboardInput::KeyboardInput(KeyboardInputConfig config) noexcept : config_(config) {}

void KeyboardInput::Update(ControlState& state,
                           float dt,
                           bool acceptInput,
                           bool freezeFlightControls,
                           KeyboardWriteMask mask) noexcept {
    if (acceptInput && mask.cameraMode) {
        // Edge-triggered camera mode selection stays active even when simulation is paused
        if (IsKeyPressed(KEY_ONE)) {
            state.cameraMode = CameraMode::Chase;
        } else if (IsKeyPressed(KEY_TWO)) {
            state.cameraMode = CameraMode::Nose;
        } else if (IsKeyPressed(KEY_THREE)) {
            state.cameraMode = CameraMode::Tower;
        }
    }

    if (dt <= 0.0f || freezeFlightControls) {
        state.Clamp();
        return;
    }

    if (!acceptInput) {
        const float returnDelta = config_.axisReturnRate * dt;
        if (mask.pitch) {
            state.pitch = MoveToward(state.pitch, 0.0f, returnDelta);
        }
        if (mask.roll) {
            state.roll = MoveToward(state.roll, 0.0f, returnDelta);
        }
        if (mask.yaw) {
            state.yaw = MoveToward(state.yaw, 0.0f, returnDelta);
        }
        state.Clamp();
        return;
    }

    // W = nose down (-1), S = nose up (+1)
    if (mask.pitch) {
        state.pitch = UpdateAxis(state.pitch, IsKeyDown(KEY_W), IsKeyDown(KEY_S), dt, config_);
    }

    // A = roll left (-1), D = roll right (+1)
    if (mask.roll) {
        state.roll = UpdateAxis(state.roll, IsKeyDown(KEY_A), IsKeyDown(KEY_D), dt, config_);
    }

    // Q = yaw left (-1), E = yaw right (+1)
    if (mask.yaw) {
        state.yaw = UpdateAxis(state.yaw, IsKeyDown(KEY_Q), IsKeyDown(KEY_E), dt, config_);
    }

    // Potentiometer-style throttle: holds position when neither increase nor decrease is held
    if (mask.throttle) {
        const bool throttleUp =
            IsKeyDown(KEY_UP) || IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
        const bool throttleDown =
            IsKeyDown(KEY_DOWN) || IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
        const float throttleDelta =
            (throttleUp ? 1.0f : 0.0f) - (throttleDown ? 1.0f : 0.0f);
        state.throttle += throttleDelta * config_.throttleRate * dt;
    }

    state.Clamp();
}

void KeyboardInput::Reset() noexcept {
    // Stateless today; reserved for clearing future key-filter state.
}

}  // namespace airframe
