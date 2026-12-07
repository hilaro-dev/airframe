#pragma once

#include "core/ControlState.h"

namespace airframe {

struct KeyboardInputConfig {
    float axisAttackRate = 6.0f;
    float axisReturnRate = 8.0f;
    float throttleRate = 0.45f;
};

struct KeyboardWriteMask {
    bool pitch = true;
    bool roll = true;
    bool yaw = true;
    bool throttle = true;
    bool cameraMode = true;
};

class KeyboardInput {
public:
    explicit KeyboardInput(KeyboardInputConfig config = {}) noexcept;

    void Update(ControlState& state,
                float dt,
                bool acceptInput = true,
                bool freezeFlightControls = false,
                KeyboardWriteMask mask = {}) noexcept;
    void Reset() noexcept;

private:
    KeyboardInputConfig config_;
};

}  // namespace airframe
