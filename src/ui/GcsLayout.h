#pragma once

#include "core/ControlState.h"
#include "input/SerialInput.h"
#include "input/VisionFrameReceiver.h"
#include "input/VisionProcess.h"
#include "input/VisionUdpInput.h"
#include "physics/AircraftConfig.h"
#include "physics/FlightModel.h"

struct ImFont;

namespace airframe {

enum class InputSource : int {
    Keyboard = 0,
    ArduinoSerial = 1,
    VisionUdp = 2
};

inline constexpr const char* InputSourceToString(InputSource source) noexcept {
    switch (source) {
        case InputSource::Keyboard:
            return "Keyboard";
        case InputSource::ArduinoSerial:
            return "Arduino Serial";
        case InputSource::VisionUdp:
            return "Vision UDP";
    }
    return "Keyboard";
}

struct ViewportBounds {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
};

struct GcsLayoutActions {
    bool resetRequested = false;
    bool serialConnectRequested = false;
    bool serialDisconnectRequested = false;
    bool visionCalibrateRequested = false;
    bool visionTogglePitchModeRequested = false;
    bool visionRetryTrackerRequested = false;
};

class GcsLayout {
public:
    static constexpr int kTopBarHeight = 38;

    void LoadFonts();
    void ApplyTheme(bool darkMode);
    void ApplyStyle();

    ViewportBounds GetViewportBounds(int screenWidth, int screenHeight) const noexcept;
    GcsLayoutActions Draw(ControlState& controlState,
                          const FlightState& flightState,
                          AircraftConfig& aircraftConfig,
                          ControlMode& controlMode,
                          VisionUdpConfig& visionConfig,
                          const VisionUdpTelemetry& visionTelemetry,
                          const VisionFrameView& visionFrame,
                          const VisionProcessTelemetry& visionProcess,
                          SerialInputConfig& serialConfig,
                          const SerialInputTelemetry& serialTelemetry,
                          int screenWidth,
                          int screenHeight,
                          int fps);

    bool WantsKeyboardInput() const noexcept;
    bool IsPaused() const noexcept;
    void SetPaused(bool paused) noexcept;
    bool IsSidebarOpen() const noexcept;
    bool IsHudVisible() const noexcept;
    bool IsCameraFeedVisible() const noexcept;
    bool IsDarkMode() const noexcept;
    bool IsVisionKeyboardThrottleEnabled() const noexcept;
    bool IsVisionPitchLockedToKeyboard() const noexcept;
    InputSource GetInputSource() const noexcept;
    ImFont* GetMonoFont() const noexcept;

private:
    int ComputeSidebarWidth(int screenWidth) const noexcept;

    bool paused_ = false;
    bool sidebarOpen_ = true;
    bool hudVisible_ = true;
    bool cameraFeedVisible_ = false;
    bool darkMode_ = false;
    bool visionKeyboardThrottle_ = true;
    bool visionLockPitchToKeyboard_ = false;
    InputSource inputSource_ = InputSource::Keyboard;
#ifdef _WIN32
    char serialPortBuf_[64] = "COM3";
#else
    char serialPortBuf_[64] = "/dev/ttyUSB0";
#endif
    bool serialPortInitialized_ = false;
    ImFont* uiFont_ = nullptr;
    ImFont* monoFont_ = nullptr;
};

}  // namespace airframe
