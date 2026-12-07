#pragma once

#include "core/ControlState.h"
#include "physics/AircraftConfig.h"
#include "physics/FlightModel.h"

#include "raylib.h"

namespace airframe {

struct CameraControllerConfig {
    float chaseDistance = 9.5f;
    float chaseHeight = 2.8f;
    float chaseLookAhead = 6.0f;
    float chasePosStiffness = 7.5f;
    float chaseTargetStiffness = 12.0f;
    float chaseUpStiffness = 6.0f;

    float chaseFov = 54.0f;
    float noseFov = 68.0f;
    float towerBaseFov = 48.0f;
    float towerMinFov = 22.0f;

    Vector3 towerCameraPosition{34.0f, 16.5f, 40.0f};
};

class CameraController {
public:
    explicit CameraController(CameraControllerConfig config = {}) noexcept;

    void Reset(const FlightState& flightState,
               const AircraftConfig& aircraftConfig,
               CameraMode mode) noexcept;

    void Update(const FlightState& flightState,
                const AircraftConfig& aircraftConfig,
                CameraMode mode,
                float dt) noexcept;

    const Camera3D& GetCamera() const noexcept;
    Vector3 GetTowerPosition() const noexcept;

private:
    CameraControllerConfig config_;
    Camera3D camera_{};
    CameraMode activeMode_ = CameraMode::Chase;
    bool initialized_ = false;
};

}  // namespace airframe
