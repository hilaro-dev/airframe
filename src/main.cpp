#include "core/ControlState.h"
#include "input/KeyboardInput.h"
#include "input/SerialInput.h"
#include "input/VisionFrameReceiver.h"
#include "input/VisionProcess.h"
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

constexpr Color kLightClearColor{234, 236, 239, 255};  // #EAECEF
constexpr Color kDarkClearColor{28, 28, 30, 255};     // #1C1C1E

}  // namespace

int main() {
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_MSAA_4X_HINT);
    InitWindow(1280, 720, "Airframe GCS");
    SetWindowMinSize(1240, 560);
    SetExitKey(KEY_NULL);
    SetTargetFPS(60);

    airframe::ControlState controlState{};
    airframe::KeyboardInput keyboardInput{};
    airframe::SerialInput serialInput{};
    airframe::VisionUdpInput visionUdpInput{};
    airframe::VisionFrameReceiver visionFrameReceiver{};
    airframe::VisionProcess visionProcess{};
    airframe::FlightModel flightModel{
        airframe::AircraftConfig{},
        airframe::FlightPhysicsMode::SimplifiedKinematic
    };
    airframe::CameraController cameraController{};
    airframe::WorldRenderer worldRenderer{};
    airframe::FlightHud flightHud{};
    airframe::GcsLayout gcsLayout{};

    rlImGuiBeginInitImGui();
    gcsLayout.LoadFonts();
    gcsLayout.ApplyTheme(false);
    rlImGuiEndInitImGui();

    visionUdpInput.Initialize();
    visionFrameReceiver.Initialize();
    worldRenderer.Initialize();
    cameraController.Reset(
        flightModel.GetState(),
        flightModel.GetConfig(),
        controlState.cameraMode);

    RenderTexture2D viewportTarget{};
    int viewportWidth = 0;
    int viewportHeight = 0;
    airframe::InputSource previousInputSource = gcsLayout.GetInputSource();
    bool previousVisionKbThrottle = gcsLayout.IsVisionKeyboardThrottleEnabled();
    bool previousWantVisionTracker = false;

    while (!WindowShouldClose()) {
        const float rawDt = GetFrameTime();
        const float dt = std::min(rawDt, 0.05f);
        const int screenWidth = GetScreenWidth();
        const int screenHeight = GetScreenHeight();

        const airframe::InputSource activeInputSource = gcsLayout.GetInputSource();
        const bool visionActive = (activeInputSource == airframe::InputSource::VisionUdp);
        const bool serialActive = (activeInputSource == airframe::InputSource::ArduinoSerial);
        const bool visionKbThrottle = gcsLayout.IsVisionKeyboardThrottleEnabled();
        const bool visionLockPitch = gcsLayout.IsVisionPitchLockedToKeyboard();

        if (activeInputSource != previousInputSource) {
            if (visionActive && !visionKbThrottle) {
                visionUdpInput.SyncThrottle(controlState.throttle);
            } else if (serialActive) {
                serialInput.SyncThrottle(controlState.throttle);
            }
            previousInputSource = activeInputSource;
        }
        if (visionActive && previousVisionKbThrottle && !visionKbThrottle) {
            visionUdpInput.SyncThrottle(controlState.throttle);
        }
        previousVisionKbThrottle = visionKbThrottle;

        airframe::KeyboardWriteMask kbMask{};
        airframe::VisionWriteMask visionMask{};
        if (visionActive) {
            kbMask.pitch = visionLockPitch;
            kbMask.roll = false;
            kbMask.yaw = false;
            kbMask.throttle = visionKbThrottle;
            kbMask.cameraMode = true;

            visionMask.pitch = !visionLockPitch;
            visionMask.roll = true;
            visionMask.yaw = true;
            visionMask.throttle = !visionKbThrottle;
        } else if (serialActive) {
            kbMask.pitch = false;
            kbMask.roll = false;
            kbMask.yaw = false;
            kbMask.throttle = false;
            kbMask.cameraMode = true;
        }

        // Decoupled pipeline: InputBackend(s) -> ControlState -> FlightModel -> WorldRenderer
        keyboardInput.Update(
            controlState,
            dt,
            !gcsLayout.WantsKeyboardInput(),
            gcsLayout.IsPaused(),
            kbMask);

        serialInput.Update(
            controlState,
            dt,
            serialActive,
            gcsLayout.IsPaused());

        visionUdpInput.Update(
            controlState,
            dt,
            visionActive,
            gcsLayout.IsPaused(),
            visionMask);

        const bool decodeCameraFeed =
            gcsLayout.IsCameraFeedVisible() && gcsLayout.IsSidebarOpen();
        visionFrameReceiver.Update(dt, decodeCameraFeed);

        const airframe::VisionUdpTelemetry visionTelemetry = visionUdpInput.GetTelemetry();
        const airframe::VisionFrameView visionFrameView = visionFrameReceiver.GetView();
        const bool wantVisionTracker = visionActive || gcsLayout.IsCameraFeedVisible();
        const bool hasVisionActivity =
            visionFrameView.hasLiveFrame ||
            visionFrameView.hasRecentPackets ||
            (visionTelemetry.status == airframe::VisionLinkStatus::Connected);

        if (wantVisionTracker && !previousWantVisionTracker) {
            if (!visionProcess.IsRunning() && !hasVisionActivity) {
                visionProcess.Start();
            }
        } else if (!wantVisionTracker && previousWantVisionTracker) {
            visionProcess.Stop();
        }
        previousWantVisionTracker = wantVisionTracker;
        visionProcess.Update(dt, hasVisionActivity);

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
        ClearBackground(gcsLayout.IsDarkMode() ? kDarkClearColor : kLightClearColor);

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
            flightHud.Draw(
                viewport,
                flightModel.GetState(),
                controlState,
                gcsLayout.GetMonoFont());
        }
        airframe::ControlMode controlMode = flightModel.GetControlMode();
        const airframe::GcsLayoutActions actions = gcsLayout.Draw(
            controlState,
            flightModel.GetState(),
            flightModel.GetMutableConfig(),
            controlMode,
            visionUdpInput.GetMutableConfig(),
            visionTelemetry,
            visionFrameView,
            visionProcess.GetTelemetry(),
            serialInput.GetMutableConfig(),
            serialInput.GetTelemetry(),
            screenWidth,
            screenHeight,
            GetFPS());
        flightModel.SetControlMode(controlMode);
        rlImGuiEnd();

        EndDrawing();

        if (actions.serialConnectRequested) {
            serialInput.Connect();
        }
        if (actions.serialDisconnectRequested) {
            serialInput.Disconnect();
        }
        if (actions.visionCalibrateRequested) {
            visionFrameReceiver.SendCalibrate();
        }
        if (actions.visionTogglePitchModeRequested) {
            visionFrameReceiver.SendToggleMode();
        }
        if (actions.visionRetryTrackerRequested) {
            visionProcess.Start();
        }

        if (actions.resetRequested) {
            controlState.Reset();
            keyboardInput.Reset();
            serialInput.Reset();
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

    serialInput.Disconnect();
    visionProcess.Stop();
    visionFrameReceiver.Shutdown();
    visionUdpInput.Shutdown();
    worldRenderer.Shutdown();
    rlImGuiShutdown();
    CloseWindow();
    return 0;
}
