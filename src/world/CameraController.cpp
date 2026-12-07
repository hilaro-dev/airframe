#include "world/CameraController.h"

#include "raymath.h"

#include <algorithm>
#include <cmath>

namespace airframe {

namespace {

float ExponentialLerpAlpha(float stiffness, float dt) noexcept {
    if (dt <= 0.0f) {
        return 0.0f;
    }
    return 1.0f - std::exp(-stiffness * dt);
}

}  // namespace

CameraController::CameraController(CameraControllerConfig config) noexcept
    : config_(config) {
    camera_.up = Vector3{0.0f, 1.0f, 0.0f};
    camera_.fovy = config_.chaseFov;
    camera_.projection = CAMERA_PERSPECTIVE;
}

void CameraController::Reset(const FlightState& flightState,
                             const AircraftConfig& aircraftConfig,
                             CameraMode mode) noexcept {
    activeMode_ = mode;
    initialized_ = false;
    Update(flightState, aircraftConfig, mode, 0.0f);
}

void CameraController::Update(const FlightState& flightState,
                              const AircraftConfig& aircraftConfig,
                              CameraMode mode,
                              float dt) noexcept {
    const bool snap = (!initialized_) || (mode != activeMode_);
    activeMode_ = mode;
    initialized_ = true;

    const Vector3 forward = flightState.Forward();
    const Vector3 aircraftUp = flightState.Up();
    const Vector3 pos = flightState.position;

    camera_.projection = CAMERA_PERSPECTIVE;

    switch (mode) {
        case CameraMode::Chase: {
            const Vector3 worldUp{0.0f, 1.0f, 0.0f};
            const Vector3 desiredPosRaw = Vector3Add(
                Vector3Subtract(pos, Vector3Scale(forward, config_.chaseDistance)),
                Vector3Scale(worldUp, config_.chaseHeight));
            const Vector3 desiredPos{
                desiredPosRaw.x,
                std::max(1.0f, desiredPosRaw.y),
                desiredPosRaw.z
            };
            const Vector3 desiredTarget = Vector3Add(
                pos,
                Vector3Add(Vector3Scale(forward, config_.chaseLookAhead),
                           Vector3{0.0f, 0.35f, 0.0f}));
            const Vector3 desiredUp = (aircraftUp.y > -0.2f)
                ? Vector3Normalize(Vector3Lerp(worldUp, aircraftUp, 0.25f))
                : worldUp;

            if (snap) {
                camera_.position = desiredPos;
                camera_.target = desiredTarget;
                camera_.up = desiredUp;
                camera_.fovy = config_.chaseFov;
            } else {
                const float posAlpha = ExponentialLerpAlpha(config_.chasePosStiffness, dt);
                const float targetAlpha = ExponentialLerpAlpha(config_.chaseTargetStiffness, dt);
                const float upAlpha = ExponentialLerpAlpha(config_.chaseUpStiffness, dt);

                camera_.position = Vector3Lerp(camera_.position, desiredPos, posAlpha);
                camera_.position.y = std::max(1.0f, camera_.position.y);
                camera_.target = Vector3Lerp(camera_.target, desiredTarget, targetAlpha);
                camera_.up = Vector3Normalize(Vector3Lerp(camera_.up, desiredUp, upAlpha));
                camera_.fovy += (config_.chaseFov - camera_.fovy) * posAlpha;
            }
            break;
        }

        case CameraMode::Nose: {
            const float noseOffset = aircraftConfig.fuselageLength * 0.56f;
            camera_.position = Vector3Add(
                pos,
                Vector3Add(Vector3Scale(forward, noseOffset),
                           Vector3Scale(aircraftUp, 0.22f)));
            camera_.target = Vector3Add(camera_.position, Vector3Scale(forward, 60.0f));
            camera_.up = aircraftUp;
            camera_.fovy = config_.noseFov;
            break;
        }

        case CameraMode::Tower: {
            camera_.position = config_.towerCameraPosition;
            camera_.target = pos;
            camera_.up = Vector3{0.0f, 1.0f, 0.0f};

            const float dist = Vector3Distance(camera_.position, pos);
            const float targetFov = std::clamp(
                config_.towerBaseFov * (85.0f / std::max(dist, 85.0f)),
                config_.towerMinFov,
                config_.towerBaseFov);

            if (snap) {
                camera_.fovy = targetFov;
            } else {
                const float fovAlpha = ExponentialLerpAlpha(6.0f, dt);
                camera_.fovy += (targetFov - camera_.fovy) * fovAlpha;
            }
            break;
        }
    }
}

const Camera3D& CameraController::GetCamera() const noexcept {
    return camera_;
}

Vector3 CameraController::GetTowerPosition() const noexcept {
    return config_.towerCameraPosition;
}

}  // namespace airframe
