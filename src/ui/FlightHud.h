#pragma once

#include "core/ControlState.h"
#include "physics/FlightModel.h"
#include "ui/GcsLayout.h"

namespace airframe {

class FlightHud {
public:
    void Draw(const ViewportBounds& viewport,
              const FlightState& flightState,
              const ControlState& controlState) const;
};

}  // namespace airframe
