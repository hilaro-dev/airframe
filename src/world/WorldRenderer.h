#pragma once

#include "physics/AircraftConfig.h"
#include "physics/FlightModel.h"

#include "raylib.h"

#include <vector>

namespace airframe {

struct HillLandmark {
    Vector3 center{0.0f, 0.0f, 0.0f};
    float radius = 80.0f;
    float height = 35.0f;
    int sides = 7;
    float rotationRad = 0.0f;
    Color baseColor{116, 132, 104, 255};
};

class WorldRenderer {
public:
    void Initialize();
    void Shutdown();

    void Render(const Camera3D& camera,
                const FlightState& flightState,
                const AircraftConfig& config,
                Vector3 towerPosition) const;

private:
    void BuildTerrainLandmarks();
    void DrawSkyDome(Vector3 cameraPos) const;
    void DrawGroundAndGrid(Vector3 focusPos) const;
    void DrawRunwayAndAirfield(Vector3 towerPosition) const;
    void DrawHills() const;
    void DrawAircraftShadow(const FlightState& flightState,
                            const AircraftConfig& config) const;
    void DrawAircraft(const FlightState& flightState,
                      const AircraftConfig& config) const;

    Shader fogShader_{};
    int fogColorLoc_ = -1;
    int fogStartLoc_ = -1;
    int fogEndLoc_ = -1;
    std::vector<HillLandmark> hills_;
};

}  // namespace airframe
