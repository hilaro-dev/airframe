#pragma once

#include "core/ControlState.h"
#include "physics/AircraftConfig.h"

#include "raylib.h"

namespace airframe {

struct FlightState {
    Vector3 position{0.0f, 0.0f, 0.0f};
    Vector3 velocity{0.0f, 0.0f, 0.0f};
    Quaternion orientation{0.0f, 0.0f, 0.0f, 1.0f};

    float airspeed = 0.0f;
    float verticalSpeed = 0.0f;
    float altitude = 0.0f;
    float pitchDeg = 0.0f;
    float rollDeg = 0.0f;
    float headingDeg = 0.0f;
    float propAngleDeg = 0.0f;
    bool onGround = true;

    Vector3 Forward() const noexcept;
    Vector3 Right() const noexcept;
    Vector3 Up() const noexcept;
};

class FlightModel {
public:
    explicit FlightModel(
        AircraftConfig config = {},
        FlightPhysicsMode mode = FlightPhysicsMode::SimplifiedKinematic,
        ControlMode controlMode = ControlMode::Rate) noexcept;

    void Reset() noexcept;
    void Update(const ControlState& control, float dt) noexcept;

    const FlightState& GetState() const noexcept;
    const AircraftConfig& GetConfig() const noexcept;
    AircraftConfig& GetMutableConfig() noexcept;

    FlightPhysicsMode GetMode() const noexcept;
    void SetMode(FlightPhysicsMode mode) noexcept;

    ControlMode GetControlMode() const noexcept;
    void SetControlMode(ControlMode mode) noexcept;

private:
    void UpdateSimplifiedKinematic(const ControlState& control, float dt) noexcept;
    void RefreshDerivedTelemetry() noexcept;

    AircraftConfig config_;
    FlightPhysicsMode mode_;
    ControlMode controlMode_;
    FlightState state_;
};

}  // namespace airframe
