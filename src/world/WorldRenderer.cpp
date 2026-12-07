#include "world/WorldRenderer.h"

#include "raymath.h"
#include "rlgl.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace airframe {

namespace {

constexpr Color kHorizonFogColor{201, 214, 224, 255};    // #C9D6E0
constexpr Color kTerrainBaseColor{130, 144, 116, 255};   // Matte daylight grass/earth
constexpr Color kGridMinorColor{116, 130, 104, 255};
constexpr Color kGridMajorColor{98, 112, 90, 255};

constexpr float kFogStartDist = 280.0f;
constexpr float kFogEndDist = 1350.0f;

constexpr const char* kFogVertexShader = R"(#version 330
in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec4 vertexColor;

out vec2 fragTexCoord;
out vec4 fragColor;
out float fragDepth;

uniform mat4 mvp;

void main() {
    fragTexCoord = vertexTexCoord;
    fragColor = vertexColor;
    vec4 clipPos = mvp * vec4(vertexPosition, 1.0);
    fragDepth = clipPos.w;
    gl_Position = clipPos;
}
)";

constexpr const char* kFogFragmentShader = R"(#version 330
in vec2 fragTexCoord;
in vec4 fragColor;
in float fragDepth;

out vec4 finalColor;

uniform sampler2D texture0;
uniform vec4 colDiffuse;
uniform vec3 fogColor;
uniform float fogStart;
uniform float fogEnd;

void main() {
    vec4 texelColor = texture(texture0, fragTexCoord);
    vec4 baseColor = texelColor * colDiffuse * fragColor;
    float fogFactor = clamp((fragDepth - fogStart) / max(fogEnd - fogStart, 1.0), 0.0, 1.0);
    fogFactor = fogFactor * fogFactor * (3.0 - 2.0 * fogFactor);
    finalColor = vec4(mix(baseColor.rgb, fogColor, fogFactor), baseColor.a);
}
)";

Color ScaleColor(Color base, float factor) noexcept {
    const auto clampByte = [](float v) -> unsigned char {
        return static_cast<unsigned char>(std::clamp(v, 0.0f, 255.0f));
    };
    return Color{
        clampByte(static_cast<float>(base.r) * factor),
        clampByte(static_cast<float>(base.g) * factor),
        clampByte(static_cast<float>(base.b) * factor),
        base.a
    };
}

void DrawFacetedHill(const HillLandmark& hill) {
    const int sides = std::max(5, hill.sides);
    const Vector3 apex{
        hill.center.x,
        hill.center.y + hill.height,
        hill.center.z
    };
    const Vector3 sunDir = Vector3Normalize(Vector3{0.55f, 0.68f, -0.48f});

    // Each side triangle takes 3 vertices
    rlCheckRenderBatchLimit(sides * 3);
    rlBegin(RL_TRIANGLES);

    for (int i = 0; i < sides; ++i) {
        const float angle0 =
            hill.rotationRad + (2.0f * PI * static_cast<float>(i)) / static_cast<float>(sides);
        const float angle1 =
            hill.rotationRad + (2.0f * PI * static_cast<float>(i + 1)) / static_cast<float>(sides);

        const Vector3 p0{
            hill.center.x + std::cos(angle0) * hill.radius,
            hill.center.y - 0.5f,
            hill.center.z + std::sin(angle0) * hill.radius
        };
        const Vector3 p1{
            hill.center.x + std::cos(angle1) * hill.radius,
            hill.center.y - 0.5f,
            hill.center.z + std::sin(angle1) * hill.radius
        };

        const Vector3 edgeA = Vector3Subtract(p1, apex);
        const Vector3 edgeB = Vector3Subtract(p0, apex);
        const Vector3 faceNormal = Vector3Normalize(Vector3CrossProduct(edgeA, edgeB));
        const float sunDot = std::max(0.0f, Vector3DotProduct(faceNormal, sunDir));
        const float shade = 0.68f + 0.36f * sunDot;
        const Color c = ScaleColor(hill.baseColor, shade);

        // Counter-clockwise winding when viewed from outside: apex -> p1 -> p0
        rlColor4ub(c.r, c.g, c.b, c.a);
        rlVertex3f(apex.x, apex.y, apex.z);
        rlVertex3f(p1.x, p1.y, p1.z);
        rlVertex3f(p0.x, p0.y, p0.z);
    }

    rlEnd();
}

}  // namespace

void WorldRenderer::Initialize() {
    rlSetClipPlanes(0.1, 4500.0);

    fogShader_ = LoadShaderFromMemory(kFogVertexShader, kFogFragmentShader);
    if (fogShader_.id != 0) {
        fogColorLoc_ = GetShaderLocation(fogShader_, "fogColor");
        fogStartLoc_ = GetShaderLocation(fogShader_, "fogStart");
        fogEndLoc_ = GetShaderLocation(fogShader_, "fogEnd");

        const float fogColorRgb[3] = {
            static_cast<float>(kHorizonFogColor.r) / 255.0f,
            static_cast<float>(kHorizonFogColor.g) / 255.0f,
            static_cast<float>(kHorizonFogColor.b) / 255.0f
        };
        if (fogColorLoc_ >= 0) {
            SetShaderValue(fogShader_, fogColorLoc_, fogColorRgb, SHADER_UNIFORM_VEC3);
        }
        if (fogStartLoc_ >= 0) {
            SetShaderValue(fogShader_, fogStartLoc_, &kFogStartDist, SHADER_UNIFORM_FLOAT);
        }
        if (fogEndLoc_ >= 0) {
            SetShaderValue(fogShader_, fogEndLoc_, &kFogEndDist, SHADER_UNIFORM_FLOAT);
        }
    }

    BuildTerrainLandmarks();
}

void WorldRenderer::Shutdown() {
    if (fogShader_.id != 0) {
        UnloadShader(fogShader_);
        fogShader_ = Shader{};
    }
    hills_.clear();
}

void WorldRenderer::BuildTerrainLandmarks() {
    hills_.clear();

    const std::array<Color, 4> hillPalette = {
        Color{112, 128, 100, 255},
        Color{104, 120, 96, 255},
        Color{122, 132, 108, 255},
        Color{118, 122, 114, 255}
    };

    // Place deterministic rings of low-poly hills around the airfield outside the runway box
    constexpr int kTotalHills = 42;
    for (int i = 0; i < kTotalHills; ++i) {
        const float fi = static_cast<float>(i);
        const float angle = fi * 0.43f + 0.25f;
        const float ringDist = 290.0f + std::fmod(fi * 97.0f, 760.0f);
        const float x = std::cos(angle) * ringDist;
        const float z = std::sin(angle) * ringDist;

        // Keep clear of the runway approach/departure corridor
        if (std::fabs(x) < 120.0f && std::fabs(z) < 260.0f) {
            continue;
        }

        HillLandmark hill{};
        hill.center = Vector3{x, 0.0f, z};
        hill.radius = 65.0f + std::fmod(fi * 31.0f, 125.0f);
        hill.height = 18.0f + (ringDist * 0.055f) + std::fmod(fi * 17.0f, 38.0f);
        hill.sides = 6 + (i % 3);
        hill.rotationRad = fi * 0.71f;
        hill.baseColor = hillPalette[static_cast<size_t>(i) % hillPalette.size()];
        hills_.push_back(hill);
    }
}

void WorldRenderer::Render(const Camera3D& camera,
                           const FlightState& flightState,
                           const AircraftConfig& config,
                           Vector3 towerPosition) const {
    ClearBackground(kHorizonFogColor);

    BeginMode3D(camera);

    DrawSkyDome(camera.position);

    const bool useFog = (fogShader_.id != 0);
    if (useFog) {
        BeginShaderMode(fogShader_);
    }

    DrawGroundAndGrid(flightState.position);
    DrawRunwayAndAirfield(towerPosition);
    DrawHills();
    DrawAircraftShadow(flightState, config);
    DrawAircraft(flightState, config);

    if (useFog) {
        EndShaderMode();
    }

    EndMode3D();
}

void WorldRenderer::DrawSkyDome(Vector3 cameraPos) const {
    struct SkyBand {
        float elevDeg;
        Color color;
    };

    const std::array<SkyBand, 7> bands = {{
        {-90.0f, Color{176, 188, 184, 255}},
        {-8.0f,  Color{188, 199, 198, 255}},
        {0.0f,   kHorizonFogColor},
        {8.0f,   Color{174, 200, 224, 255}},
        {24.0f,  Color{132, 174, 212, 255}},
        {52.0f,  Color{92, 140, 188, 255}},
        {90.0f,  Color{68, 114, 166, 255}}
    }};

    constexpr float kDomeRadius = 2100.0f;
    constexpr int kAzimuthSegments = 24;

    rlDisableDepthMask();
    rlDisableBackfaceCulling();

    for (size_t b = 0; b + 1 < bands.size(); ++b) {
        const float elev0 = bands[b].elevDeg * DEG2RAD;
        const float elev1 = bands[b + 1].elevDeg * DEG2RAD;
        const Color c0 = bands[b].color;
        const Color c1 = bands[b + 1].color;

        const float y0 = std::sin(elev0) * kDomeRadius;
        const float r0 = std::cos(elev0) * kDomeRadius;
        const float y1 = std::sin(elev1) * kDomeRadius;
        const float r1 = std::cos(elev1) * kDomeRadius;

        rlCheckRenderBatchLimit(kAzimuthSegments * 6);
        rlBegin(RL_TRIANGLES);
        for (int s = 0; s < kAzimuthSegments; ++s) {
            const float a0 = (2.0f * PI * static_cast<float>(s)) / static_cast<float>(kAzimuthSegments);
            const float a1 = (2.0f * PI * static_cast<float>(s + 1)) / static_cast<float>(kAzimuthSegments);

            const float ca0 = std::cos(a0);
            const float sa0 = std::sin(a0);
            const float ca1 = std::cos(a1);
            const float sa1 = std::sin(a1);

            const Vector3 p00{cameraPos.x + ca0 * r0, cameraPos.y + y0, cameraPos.z + sa0 * r0};
            const Vector3 p10{cameraPos.x + ca1 * r0, cameraPos.y + y0, cameraPos.z + sa1 * r0};
            const Vector3 p01{cameraPos.x + ca0 * r1, cameraPos.y + y1, cameraPos.z + sa0 * r1};
            const Vector3 p11{cameraPos.x + ca1 * r1, cameraPos.y + y1, cameraPos.z + sa1 * r1};

            rlColor4ub(c0.r, c0.g, c0.b, c0.a);
            rlVertex3f(p00.x, p00.y, p00.z);
            rlVertex3f(p10.x, p10.y, p10.z);
            rlColor4ub(c1.r, c1.g, c1.b, c1.a);
            rlVertex3f(p11.x, p11.y, p11.z);

            rlColor4ub(c0.r, c0.g, c0.b, c0.a);
            rlVertex3f(p00.x, p00.y, p00.z);
            rlColor4ub(c1.r, c1.g, c1.b, c1.a);
            rlVertex3f(p11.x, p11.y, p11.z);
            rlVertex3f(p01.x, p01.y, p01.z);
        }
        rlEnd();
    }

    // Subtle directional sun disc for sky orientation
    const Vector3 sunDir = Vector3Normalize(Vector3{0.55f, 0.56f, -0.62f});
    const Vector3 sunPos = Vector3Add(cameraPos, Vector3Scale(sunDir, 1900.0f));
    DrawSphere(sunPos, 48.0f, Color{248, 244, 232, 255});

    rlEnableBackfaceCulling();
    rlEnableDepthMask();
}

void WorldRenderer::DrawGroundAndGrid(Vector3 focusPos) const {
    const float snapX = std::floor(focusPos.x / 50.0f) * 50.0f;
    const float snapZ = std::floor(focusPos.z / 50.0f) * 50.0f;

    // Ground plane follows snapped focus position so terrain extends to horizon fog everywhere
    DrawPlane(Vector3{snapX, 0.0f, snapZ}, Vector2{3400.0f, 3400.0f}, kTerrainBaseColor);

    // Subtle world-locked ground reference grid for speed and altitude perception
    constexpr int kHalfSteps = 32;  // +/- 800m at 25m spacing
    constexpr float kSpacing = 25.0f;
    constexpr float kHalfSpan = static_cast<float>(kHalfSteps) * kSpacing;
    constexpr float kGridY = 0.025f;

    for (int i = -kHalfSteps; i <= kHalfSteps; ++i) {
        const float offset = static_cast<float>(i) * kSpacing;
        const float worldX = snapX + offset;
        const float worldZ = snapZ + offset;

        const bool majorX = (static_cast<int>(std::lround(worldX)) % 100) == 0;
        const bool majorZ = (static_cast<int>(std::lround(worldZ)) % 100) == 0;

        DrawLine3D(
            Vector3{snapX - kHalfSpan, kGridY, worldZ},
            Vector3{snapX + kHalfSpan, kGridY, worldZ},
            majorZ ? kGridMajorColor : kGridMinorColor);

        DrawLine3D(
            Vector3{worldX, kGridY, snapZ - kHalfSpan},
            Vector3{worldX, kGridY, snapZ + kHalfSpan},
            majorX ? kGridMajorColor : kGridMinorColor);
    }
}

void WorldRenderer::DrawRunwayAndAirfield(Vector3 towerPosition) const {
    constexpr Color kShoulderColor{104, 108, 114, 255};
    constexpr Color kAsphaltColor{56, 60, 68, 255};
    constexpr Color kMarkingColor{224, 228, 234, 255};
    constexpr Color kStructureBody{168, 174, 182, 255};
    constexpr Color kStructureTrim{72, 78, 88, 255};

    // Runway shoulder & main asphalt strip (260m x 22m along Z)
    DrawPlane(Vector3{0.0f, 0.035f, 0.0f}, Vector2{28.0f, 272.0f}, kShoulderColor);
    DrawPlane(Vector3{0.0f, 0.045f, 0.0f}, Vector2{22.0f, 260.0f}, kAsphaltColor);

    // Side edge stripes
    DrawPlane(Vector3{-10.2f, 0.055f, 0.0f}, Vector2{0.45f, 254.0f}, kMarkingColor);
    DrawPlane(Vector3{10.2f, 0.055f, 0.0f}, Vector2{0.45f, 254.0f}, kMarkingColor);

    // Threshold piano-key bars at both ends (z = +/-123)
    for (float endZ : {-123.0f, 123.0f}) {
        for (int k = -3; k <= 3; ++k) {
            if (k == 0) {
                continue;
            }
            const float xPos = static_cast<float>(k) * 2.5f;
            DrawPlane(Vector3{xPos, 0.055f, endZ}, Vector2{0.9f, 7.5f}, kMarkingColor);
        }
    }

    // Aiming point blocks
    for (float aimZ : {-88.0f, 88.0f}) {
        DrawPlane(Vector3{-4.8f, 0.055f, aimZ}, Vector2{2.2f, 11.0f}, kMarkingColor);
        DrawPlane(Vector3{4.8f, 0.055f, aimZ}, Vector2{2.2f, 11.0f}, kMarkingColor);
    }

    // Dashed centerline
    for (int z = -105; z <= 105; z += 14) {
        DrawPlane(
            Vector3{0.0f, 0.055f, static_cast<float>(z)},
            Vector2{0.55f, 7.0f},
            kMarkingColor);
    }

    // Taxiway & concrete apron east of runway
    DrawPlane(Vector3{20.0f, 0.042f, 58.0f}, Vector2{20.0f, 8.0f}, kShoulderColor);
    DrawPlane(Vector3{35.0f, 0.045f, 64.0f}, Vector2{24.0f, 34.0f}, kShoulderColor);

    // Small greybox hangar
    DrawCube(Vector3{41.0f, 3.5f, 66.0f}, 14.0f, 7.0f, 18.0f, kStructureBody);
    DrawCubeWires(Vector3{41.0f, 3.5f, 66.0f}, 14.0f, 7.0f, 18.0f, kStructureTrim);
    DrawCube(Vector3{41.0f, 7.25f, 66.0f}, 14.6f, 0.6f, 18.6f, kStructureTrim);

    // Control Tower below towerPosition (camera sits cleanly at towerPosition)
    const float towerCabCenterY = std::max(6.0f, towerPosition.y - 1.6f);
    const float shaftHeight = std::max(4.0f, towerCabCenterY - 1.1f);
    DrawCube(
        Vector3{towerPosition.x, shaftHeight * 0.5f, towerPosition.z},
        3.2f,
        shaftHeight,
        3.2f,
        kStructureBody);
    DrawCubeWires(
        Vector3{towerPosition.x, shaftHeight * 0.5f, towerPosition.z},
        3.2f,
        shaftHeight,
        3.2f,
        kStructureTrim);

    // Observation cab
    DrawCube(
        Vector3{towerPosition.x, towerCabCenterY, towerPosition.z},
        5.0f,
        2.1f,
        5.0f,
        Color{66, 86, 102, 255});
    DrawCube(
        Vector3{towerPosition.x, towerCabCenterY + 1.25f, towerPosition.z},
        5.6f,
        0.4f,
        5.6f,
        kStructureTrim);
}

void WorldRenderer::DrawHills() const {
    for (const HillLandmark& hill : hills_) {
        DrawFacetedHill(hill);
    }
}

void WorldRenderer::DrawAircraftShadow(const FlightState& flightState,
                                       const AircraftConfig& config) const {
    const float alt = std::max(0.0f, flightState.altitude);
    if (alt > 160.0f) {
        return;
    }

    const float scale = 1.0f + alt * 0.012f;
    const unsigned char alpha = static_cast<unsigned char>(
        std::clamp(115.0f * (1.0f - alt / 160.0f), 0.0f, 115.0f));
    const Color shadowColor{28, 32, 38, alpha};

    const Vector3 forward = flightState.Forward();
    const float headingRad = std::atan2(-forward.x, -forward.z);

    rlPushMatrix();
    rlTranslatef(flightState.position.x, 0.07f, flightState.position.z);
    rlRotatef(headingRad * RAD2DEG, 0.0f, 1.0f, 0.0f);
    DrawCube(
        Vector3{0.0f, 0.0f, 0.0f},
        config.wingspan * 0.85f * scale,
        0.02f,
        config.fuselageLength * 0.20f * scale,
        shadowColor);
    DrawCube(
        Vector3{0.0f, 0.0f, config.fuselageLength * 0.12f * scale},
        config.fuselageLength * 0.14f * scale,
        0.02f,
        config.fuselageLength * 0.90f * scale,
        shadowColor);
    rlPopMatrix();
}

void WorldRenderer::DrawAircraft(const FlightState& flightState,
                                 const AircraftConfig& config) const {
    const float L = config.fuselageLength;
    const float W = config.wingspan;
    const float G = config.groundClearanceY;

    constexpr Color kFuselageColor{186, 192, 200, 255};
    constexpr Color kFuselageUnderside{116, 123, 134, 255};
    constexpr Color kWingColor{206, 211, 218, 255};
    constexpr Color kControlSurfaceColor{88, 96, 108, 255};
    constexpr Color kCanopyColor{46, 52, 62, 255};
    constexpr Color kTailAmber{201, 138, 46, 255};
    constexpr Color kPortTipColor{170, 68, 68, 255};
    constexpr Color kStarboardTipColor{69, 150, 98, 255};
    constexpr Color kGearColor{44, 48, 56, 255};

    const Matrix rotMat = QuaternionToMatrix(flightState.orientation);
    const float16 rotArr = MatrixToFloatV(rotMat);

    rlPushMatrix();
    rlTranslatef(flightState.position.x, flightState.position.y, flightState.position.z);
    rlMultMatrixf(rotArr.v);

    // Main fuselage body & dark belly strip
    DrawCube(Vector3{0.0f, 0.0f, 0.0f}, L * 0.13f, L * 0.12f, L * 0.54f, kFuselageColor);
    DrawCube(Vector3{0.0f, -L * 0.048f, 0.0f}, L * 0.11f, L * 0.03f, L * 0.50f, kFuselageUnderside);

    // Upper sensor fairing / canopy
    DrawCube(Vector3{0.0f, L * 0.075f, -L * 0.06f}, L * 0.095f, L * 0.06f, L * 0.24f, kCanopyColor);

    // Tapered nose cone & tail boom
    DrawCylinderEx(
        Vector3{0.0f, 0.0f, -L * 0.27f},
        Vector3{0.0f, 0.0f, -L * 0.48f},
        L * 0.068f,
        L * 0.030f,
        12,
        kFuselageColor);
    DrawCylinderEx(
        Vector3{0.0f, L * 0.01f, L * 0.25f},
        Vector3{0.0f, L * 0.03f, L * 0.56f},
        L * 0.050f,
        L * 0.026f,
        10,
        kFuselageUnderside);

    // High-mounted main wing + aileron strips + port/starboard wingtip markers
    DrawCube(Vector3{0.0f, L * 0.055f, -L * 0.02f}, W, L * 0.026f, L * 0.19f, kWingColor);
    DrawCube(
        Vector3{0.0f, L * 0.052f, L * 0.088f},
        W * 0.86f,
        L * 0.018f,
        L * 0.040f,
        kControlSurfaceColor);
    DrawCube(
        Vector3{-W * 0.49f, L * 0.058f, -L * 0.02f},
        W * 0.035f,
        L * 0.032f,
        L * 0.19f,
        kPortTipColor);
    DrawCube(
        Vector3{W * 0.49f, L * 0.058f, -L * 0.02f},
        W * 0.035f,
        L * 0.032f,
        L * 0.19f,
        kStarboardTipColor);

    // Horizontal stabilizer
    DrawCube(
        Vector3{0.0f, L * 0.04f, L * 0.50f},
        W * 0.34f,
        L * 0.020f,
        L * 0.11f,
        kWingColor);

    // Vertical tail fin + amber visibility stripe
    DrawCube(
        Vector3{0.0f, L * 0.15f, L * 0.48f},
        L * 0.022f,
        L * 0.21f,
        L * 0.13f,
        kFuselageColor);
    DrawCube(
        Vector3{0.0f, L * 0.245f, L * 0.49f},
        L * 0.026f,
        L * 0.035f,
        L * 0.11f,
        kTailAmber);

    // Simple fixed tricycle landing gear reaching -G
    const float wheelRadius = std::min(0.11f, G * 0.18f);
    const float strutBottomY = -G + wheelRadius;
    DrawCylinderEx(
        Vector3{0.0f, -L * 0.05f, -L * 0.25f},
        Vector3{0.0f, strutBottomY, -L * 0.28f},
        0.025f,
        0.022f,
        6,
        kControlSurfaceColor);
    DrawSphere(Vector3{0.0f, strutBottomY, -L * 0.28f}, wheelRadius, kGearColor);

    for (float side : {-1.0f, 1.0f}) {
        const float gearX = side * W * 0.11f;
        DrawCylinderEx(
            Vector3{side * L * 0.04f, -L * 0.05f, L * 0.07f},
            Vector3{gearX, strutBottomY, L * 0.09f},
            0.025f,
            0.022f,
            6,
            kControlSurfaceColor);
        DrawSphere(Vector3{gearX, strutBottomY, L * 0.09f}, wheelRadius, kGearColor);
    }

    // Spinner & spinning 2-blade propeller scaled from propAngleDeg
    DrawCylinderEx(
        Vector3{0.0f, 0.0f, -L * 0.48f},
        Vector3{0.0f, 0.0f, -L * 0.54f},
        L * 0.032f,
        0.004f,
        10,
        kCanopyColor);

    rlPushMatrix();
    rlTranslatef(0.0f, 0.0f, -L * 0.505f);
    rlRotatef(flightState.propAngleDeg, 0.0f, 0.0f, 1.0f);

    const float propSpan = W * 0.20f;
    DrawCube(Vector3{0.0f, 0.0f, 0.0f}, propSpan, L * 0.020f, L * 0.010f, kGearColor);
    DrawCube(Vector3{-propSpan * 0.45f, 0.0f, 0.0f}, propSpan * 0.09f, L * 0.022f, L * 0.012f, kTailAmber);
    DrawCube(Vector3{propSpan * 0.45f, 0.0f, 0.0f}, propSpan * 0.09f, L * 0.022f, L * 0.012f, kTailAmber);
    rlPopMatrix();

    // Subtle prop blur disc
    DrawCylinderEx(
        Vector3{0.0f, 0.0f, -L * 0.508f},
        Vector3{0.0f, 0.0f, -L * 0.502f},
        propSpan * 0.5f,
        propSpan * 0.5f,
        16,
        Color{224, 230, 238, 42});

    rlPopMatrix();
}

}  // namespace airframe
