#pragma once

#include "raylib.h"

namespace airframe {

enum class FlightPhysicsMode : int {
    SimplifiedKinematic = 0,
    Aerodynamic = 1
};

enum class ControlMode : int {
    Rate = 0,
    Stabilized = 1
};

inline constexpr const char* ControlModeToString(ControlMode mode) noexcept {
    switch (mode) {
        case ControlMode::Rate:
            return "Rate";
        case ControlMode::Stabilized:
            return "Stabilized";
    }
    return "Rate";
}

struct AircraftConfig {
    // Speed envelope (m/s)
    float minSpeed = 0.0f;
    float minFlightSpeed = 11.0f;
    float takeoffSpeed = 14.0f;
    float cruiseSpeed = 28.0f;
    float maxSpeed = 52.0f;

    // Longitudinal response (m/s^2)
    float acceleration = 14.0f;
    float deceleration = 10.0f;

    // Angular authority (rad/s, used in Rate mode)
    float pitchRate = 1.35f;
    float rollRate = 2.10f;
    float yawRate = 0.85f;
    float turnRateFromBank = 1.15f;

    // Attitude envelope & response (used in Stabilized mode)
    float maxPitchAngleDeg = 35.0f;
    float maxRollAngleDeg = 60.0f;
    float attitudeStiffness = 5.5f;

    // Ground & spawn geometry (m)
    float groundClearanceY = 0.65f;
    Vector3 runwaySpawnPosition{0.0f, 0.65f, 110.0f};

    // Airframe dimensions shared with renderer (m)
    float wingspan = 4.6f;
    float fuselageLength = 3.2f;

    // Propulsion visualization (RPM)
    float propIdleRpm = 240.0f;
    float propMaxRpm = 2400.0f;
};

}  // namespace airframe
