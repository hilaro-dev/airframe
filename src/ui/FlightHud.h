#pragma once

#include "core/ControlState.h"
#include "physics/FlightModel.h"
#include "ui/GcsLayout.h"

struct ImFont;

namespace airframe {

class FlightHud {
public:
    void Draw(const ViewportBounds& viewport,
              const FlightState& flightState,
              const ControlState& controlState,
              ImFont* monoFont = nullptr) const;
};

}  // namespace airframe
