#pragma once

#include <algorithm>

namespace airframe {

enum class CameraMode : int {
    Chase = 0,
    Nose = 1,
    Tower = 2
};

inline constexpr const char* CameraModeToString(CameraMode mode) noexcept {
    switch (mode) {
        case CameraMode::Chase:
            return "Chase";
        case CameraMode::Nose:
            return "Nose";
        case CameraMode::Tower:
            return "Tower";
    }
    return "Chase";
}

struct ControlState {
    float pitch = 0.0f;     // [-1.0, 1.0]: -1.0 nose down, +1.0 nose up
    float roll = 0.0f;      // [-1.0, 1.0]: -1.0 left wing down, +1.0 right wing down
    float yaw = 0.0f;       // [-1.0, 1.0]: -1.0 yaw left, +1.0 yaw right
    float throttle = 0.0f;  // [0.0, 1.0]
    float flaps = 0.0f;     // [0.0, 1.0]
    CameraMode cameraMode = CameraMode::Chase;

    void Clamp() noexcept {
        pitch = std::clamp(pitch, -1.0f, 1.0f);
        roll = std::clamp(roll, -1.0f, 1.0f);
        yaw = std::clamp(yaw, -1.0f, 1.0f);
        throttle = std::clamp(throttle, 0.0f, 1.0f);
        flaps = std::clamp(flaps, 0.0f, 1.0f);
    }

    void Reset() noexcept {
        pitch = 0.0f;
        roll = 0.0f;
        yaw = 0.0f;
        throttle = 0.0f;
        flaps = 0.0f;
        cameraMode = CameraMode::Chase;
    }
};

}  // namespace airframe
