#include "core/ControlState.h"
#include "input/KeyboardInput.h"
#include "input/VisionUdpInput.h"
#include "physics/AircraftConfig.h"
#include "physics/FlightModel.h"
#include "ui/FlightHud.h"
#include "ui/GcsLayout.h"
#include "world/CameraController.h"
#include "world/WorldRenderer.h"

#include "raylib.h"
#include "rlImGui.h"

#include <algorithm>

namespace {

constexpr Color kViewportBgColor{24, 26, 31, 255};  // #181A1F

}  // namespace

int main() {
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_MSAA_4X_HINT);
    InitWindow(1280, 720, "Airframe GCS");
    SetWindowMinSize(900, 540);
    SetExitKey(KEY_NULL);
    SetTargetFPS(60);

    rlImGuiSetup(true);

    airframe::ControlState controlState{};
    airframe::KeyboardInput keyboardInput{};
    airframe::VisionUdpInput visionUdpInput{};
    airframe::FlightModel flightModel{
        airframe::AircraftConfig{},
        airframe::FlightPhysicsMode::SimplifiedKinematic
    };
    airframe::CameraController cameraController{};
    airframe::WorldRenderer worldRenderer{};
    airframe::FlightHud flightHud{};
    airframe::GcsLayout gcsLayout{};

    gcsLayout.ApplyStyle();
    visionUdpInput.Initialize();
    worldRenderer.Initialize();
    cameraController.Reset(
        flightModel.GetState(),
        flightModel.GetConfig(),
        controlState.cameraMode);

    RenderTexture2D viewportTarget{};
    int viewportWidth = 0;
    int viewportHeight = 0;
    airframe::InputSource previousInputSource = gcsLayout.GetInputSource();

    while (!WindowShouldClose()) {
        const float rawDt = GetFrameTime();
        const float dt = std::min(rawDt, 0.05f);
        const int screenWidth = GetScreenWidth();
        const int screenHeight = GetScreenHeight();

        const airframe::InputSource activeInputSource = gcsLayout.GetInputSource();
        if (activeInputSource != previousInputSource) {
            if (activeInputSource == airframe::InputSource::VisionUdp) {
                visionUdpInput.SyncThrottle(controlState.throttle);
            }
            previousInputSource = activeInputSource;
        }

        const bool visionActive = (activeInputSource == airframe::InputSource::VisionUdp);

        // Decoupled pipeline: InputBackend -> ControlState -> FlightModel -> WorldRenderer
        keyboardInput.Update(
            controlState,
            dt,
            !gcsLayout.WantsKeyboardInput(),
            gcsLayout.IsPaused() || visionActive);

        visionUdpInput.Update(
            controlState,
            dt,
            visionActive,
            gcsLayout.IsPaused());

        if (!gcsLayout.IsPaused()) {
            flightModel.Update(controlState, dt);
        }

        cameraController.Update(
            flightModel.GetState(),
            flightModel.GetConfig(),
            controlState.cameraMode,
            dt);

        const airframe::ViewportBounds viewport =
            gcsLayout.GetViewportBounds(screenWidth, screenHeight);

        if (viewport.width > 0 && viewport.height > 0 &&
            (viewport.width != viewportWidth || viewport.height != viewportHeight)) {
            if (viewportTarget.id != 0) {
                UnloadRenderTexture(viewportTarget);
            }
            viewportTarget = LoadRenderTexture(viewport.width, viewport.height);
            viewportWidth = viewport.width;
            viewportHeight = viewport.height;
        }

        if (viewportTarget.id != 0 && viewport.width > 0 && viewport.height > 0) {
            BeginTextureMode(viewportTarget);
            worldRenderer.Render(
                cameraController.GetCamera(),
                flightModel.GetState(),
                flightModel.GetConfig(),
                cameraController.GetTowerPosition());
            EndTextureMode();
        }

        BeginDrawing();
        ClearBackground(kViewportBgColor);

        if (viewportTarget.id != 0 && viewport.width > 0 && viewport.height > 0) {
            const Rectangle source{
                0.0f,
                0.0f,
                static_cast<float>(viewportTarget.texture.width),
                -static_cast<float>(viewportTarget.texture.height)
            };
            const Vector2 position{
                static_cast<float>(viewport.x),
                static_cast<float>(viewport.y)
            };
            DrawTextureRec(viewportTarget.texture, source, position, WHITE);
        }

        rlImGuiBegin();
        if (gcsLayout.IsHudVisible()) {
            flightHud.Draw(viewport, flightModel.GetState(), controlState);
        }
        const airframe::GcsLayoutActions actions = gcsLayout.Draw(
            controlState,
            flightModel.GetState(),
            flightModel.GetMutableConfig(),
            visionUdpInput.GetMutableConfig(),
            visionUdpInput.GetTelemetry(),
            screenWidth,
            screenHeight,
            GetFPS());
        rlImGuiEnd();

        EndDrawing();

        if (actions.resetRequested) {
            controlState.Reset();
            keyboardInput.Reset();
            visionUdpInput.Reset();
            flightModel.Reset();
            cameraController.Reset(
                flightModel.GetState(),
                flightModel.GetConfig(),
                controlState.cameraMode);
        }
    }

    if (viewportTarget.id != 0) {
        UnloadRenderTexture(viewportTarget);
    }

    visionUdpInput.Shutdown();
    worldRenderer.Shutdown();
    rlImGuiShutdown();
    CloseWindow();
    return 0;
}
