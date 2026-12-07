#include "ui/GcsLayout.h"

#include "imgui.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace airframe {

namespace {

// Utilitarian GCS palette per AGENTS.md
constexpr ImVec4 kColorBgDark(0.094f, 0.102f, 0.122f, 1.0f);       // #181A1F
constexpr ImVec4 kColorBgPanel(0.133f, 0.145f, 0.169f, 1.0f);      // #22252B
constexpr ImVec4 kColorBgHover(0.169f, 0.184f, 0.216f, 1.0f);      // #2B2F37
constexpr ImVec4 kColorBgActive(0.204f, 0.220f, 0.255f, 1.0f);     // #343841
constexpr ImVec4 kColorBorder(0.196f, 0.212f, 0.247f, 1.0f);       // #32363F
constexpr ImVec4 kColorText(0.902f, 0.910f, 0.925f, 1.0f);         // #E6E8EC
constexpr ImVec4 kColorTextMuted(0.545f, 0.569f, 0.620f, 1.0f);    // #8B919E
constexpr ImVec4 kColorGreen(0.271f, 0.588f, 0.384f, 1.0f);        // #459662
constexpr ImVec4 kColorGreenHover(0.322f, 0.643f, 0.435f, 1.0f);   // #52A46F
constexpr ImVec4 kColorGreenActive(0.227f, 0.514f, 0.329f, 1.0f);  // #3A8354
constexpr ImVec4 kColorAmber(0.788f, 0.541f, 0.180f, 1.0f);        // #C98A2E
constexpr ImVec4 kColorBlue(0.290f, 0.482f, 0.655f, 1.0f);         // #4A7BA7
constexpr ImVec4 kColorBlueHover(0.341f, 0.533f, 0.706f, 1.0f);    // #5788B4
constexpr ImVec4 kColorBlueActive(0.247f, 0.424f, 0.584f, 1.0f);   // #3F6C95

constexpr ImU32 kColU32BgDark = IM_COL32(24, 26, 31, 255);
constexpr ImU32 kColU32Border = IM_COL32(50, 54, 63, 255);
constexpr ImU32 kColU32CenterTick = IM_COL32(139, 145, 158, 140);
constexpr ImU32 kColU32Green = IM_COL32(69, 150, 98, 255);
constexpr ImU32 kColU32Blue = IM_COL32(74, 123, 167, 255);
constexpr ImU32 kColU32Slate = IM_COL32(109, 119, 136, 255);

void DrawVerticalSeparator(float height) {
    ImGui::SameLine(0.0f, 8.0f);
    const ImVec2 cursor = ImGui::GetCursorScreenPos();
    ImGui::GetWindowDrawList()->AddLine(
        ImVec2(cursor.x, cursor.y + 2.0f),
        ImVec2(cursor.x, cursor.y + height - 2.0f),
        kColU32Border,
        1.0f);
    ImGui::Dummy(ImVec2(1.0f, height));
    ImGui::SameLine(0.0f, 8.0f);
}

void DrawBidirectionalMeter(const char* label, float value) {
    const float clamped = std::clamp(value, -1.0f, 1.0f);
    ImGui::TextUnformatted(label);
    ImGui::SameLine(ImGui::GetContentRegionAvail().x - 52.0f);
    ImGui::Text("%+0.2f", clamped);

    const float barWidth = std::max(40.0f, ImGui::GetContentRegionAvail().x);
    constexpr float kBarHeight = 10.0f;
    ImGui::Dummy(ImVec2(barWidth, kBarHeight));

    const ImVec2 pMin = ImGui::GetItemRectMin();
    const ImVec2 pMax = ImGui::GetItemRectMax();
    ImDrawList* drawList = ImGui::GetWindowDrawList();

    drawList->AddRectFilled(pMin, pMax, kColU32BgDark);

    const float innerLeft = pMin.x + 1.0f;
    const float innerRight = pMax.x - 1.0f;
    const float centerX = 0.5f * (innerLeft + innerRight);
    const float halfSpan = 0.5f * (innerRight - innerLeft);

    if (std::fabs(clamped) > 0.001f && halfSpan > 0.0f) {
        const float fillX = centerX + clamped * halfSpan;
        const float fillLeft = std::min(centerX, fillX);
        const float fillRight = std::max(centerX, fillX);
        drawList->AddRectFilled(
            ImVec2(fillLeft, pMin.y + 1.0f),
            ImVec2(fillRight, pMax.y - 1.0f),
            kColU32Blue);
    }

    drawList->AddLine(
        ImVec2(centerX, pMin.y + 1.0f),
        ImVec2(centerX, pMax.y - 1.0f),
        kColU32CenterTick,
        1.0f);
    drawList->AddRect(pMin, pMax, kColU32Border, 0.0f, 0, 1.0f);
}

void DrawUnidirectionalMeter(const char* label, float value, ImU32 fillColor) {
    const float clamped = std::clamp(value, 0.0f, 1.0f);
    const int percent = static_cast<int>(std::lround(clamped * 100.0f));
    ImGui::TextUnformatted(label);
    ImGui::SameLine(ImGui::GetContentRegionAvail().x - 42.0f);
    ImGui::Text("%3d%%", percent);

    const float barWidth = std::max(40.0f, ImGui::GetContentRegionAvail().x);
    constexpr float kBarHeight = 10.0f;
    ImGui::Dummy(ImVec2(barWidth, kBarHeight));

    const ImVec2 pMin = ImGui::GetItemRectMin();
    const ImVec2 pMax = ImGui::GetItemRectMax();
    ImDrawList* drawList = ImGui::GetWindowDrawList();

    drawList->AddRectFilled(pMin, pMax, kColU32BgDark);

    const float innerLeft = pMin.x + 1.0f;
    const float innerRight = pMax.x - 1.0f;
    const float span = innerRight - innerLeft;
    if (clamped > 0.001f && span > 0.0f) {
        drawList->AddRectFilled(
            ImVec2(innerLeft, pMin.y + 1.0f),
            ImVec2(innerLeft + span * clamped, pMax.y - 1.0f),
            fillColor);
    }

    drawList->AddRect(pMin, pMax, kColU32Border, 0.0f, 0, 1.0f);
}

void DrawKeyValueRow(const char* key, const char* value, ImVec4 valueColor = kColorText) {
    ImGui::TextColored(kColorTextMuted, "%s", key);
    const float valueWidth = ImGui::CalcTextSize(value).x;
    const float availRight = ImGui::GetWindowContentRegionMax().x;
    ImGui::SameLine(std::max(ImGui::GetCursorPosX(), availRight - valueWidth));
    ImGui::TextColored(valueColor, "%s", value);
}

bool DrawAccentButton(const char* label,
                      bool active,
                      ImVec4 base,
                      ImVec4 hover,
                      ImVec4 press,
                      float width = 0.0f) {
    if (active) {
        ImGui::PushStyleColor(ImGuiCol_Button, base);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, hover);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, press);
    }
    const bool clicked = ImGui::Button(label, ImVec2(width, 0.0f));
    if (active) {
        ImGui::PopStyleColor(3);
    }
    return clicked;
}

bool DrawTuningSlider(const char* label,
                      const char* id,
                      float* value,
                      float minVal,
                      float maxVal,
                      const char* format) {
    ImGui::TextColored(kColorTextMuted, "%s", label);
    ImGui::SetNextItemWidth(-1.0f);
    return ImGui::SliderFloat(id, value, minVal, maxVal, format);
}

void EnforceAircraftConfigInvariants(AircraftConfig& config) noexcept {
    config.minSpeed = std::max(0.0f, config.minSpeed);
    config.maxSpeed = std::max(config.maxSpeed, 20.0f);
    config.minFlightSpeed = std::clamp(config.minFlightSpeed, config.minSpeed, config.maxSpeed);
    config.takeoffSpeed = std::clamp(config.takeoffSpeed, config.minSpeed, config.maxSpeed);
    config.cruiseSpeed =
        std::clamp(0.5f * (config.minFlightSpeed + config.maxSpeed), 1.0f, config.maxSpeed);
    config.maxPitchAngleDeg = std::clamp(config.maxPitchAngleDeg, 5.0f, 80.0f);
    config.maxRollAngleDeg = std::clamp(config.maxRollAngleDeg, 5.0f, 85.0f);
    config.attitudeStiffness = std::clamp(config.attitudeStiffness, 0.5f, 20.0f);
}

}  // namespace

void GcsLayout::ApplyStyle() {
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;

    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 0.0f;
    style.ChildRounding = 0.0f;
    style.PopupRounding = 0.0f;
    style.ScrollbarRounding = 0.0f;
    style.TabRounding = 0.0f;
    style.FrameRounding = 2.0f;
    style.GrabRounding = 2.0f;

    style.WindowBorderSize = 1.0f;
    style.ChildBorderSize = 1.0f;
    style.PopupBorderSize = 1.0f;
    style.FrameBorderSize = 1.0f;
    style.TabBorderSize = 1.0f;

    style.WindowPadding = ImVec2(10.0f, 8.0f);
    style.FramePadding = ImVec2(8.0f, 4.0f);
    style.ItemSpacing = ImVec2(8.0f, 6.0f);
    style.ScrollbarSize = 12.0f;

    ImVec4* colors = style.Colors;
    colors[ImGuiCol_Text] = kColorText;
    colors[ImGuiCol_TextDisabled] = kColorTextMuted;
    colors[ImGuiCol_WindowBg] = kColorBgPanel;
    colors[ImGuiCol_ChildBg] = kColorBgPanel;
    colors[ImGuiCol_PopupBg] = kColorBgPanel;
    colors[ImGuiCol_Border] = kColorBorder;
    colors[ImGuiCol_BorderShadow] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);

    colors[ImGuiCol_FrameBg] = kColorBgDark;
    colors[ImGuiCol_FrameBgHovered] = kColorBgHover;
    colors[ImGuiCol_FrameBgActive] = kColorBgActive;

    colors[ImGuiCol_TitleBg] = kColorBgDark;
    colors[ImGuiCol_TitleBgActive] = kColorBgDark;
    colors[ImGuiCol_TitleBgCollapsed] = kColorBgDark;
    colors[ImGuiCol_MenuBarBg] = kColorBgDark;

    colors[ImGuiCol_ScrollbarBg] = kColorBgDark;
    colors[ImGuiCol_ScrollbarGrab] = kColorBorder;
    colors[ImGuiCol_ScrollbarGrabHovered] = kColorBgHover;
    colors[ImGuiCol_ScrollbarGrabActive] = kColorBgActive;

    colors[ImGuiCol_CheckMark] = kColorBlue;
    colors[ImGuiCol_SliderGrab] = kColorBlue;
    colors[ImGuiCol_SliderGrabActive] = kColorBlueActive;

    colors[ImGuiCol_Button] = kColorBgDark;
    colors[ImGuiCol_ButtonHovered] = kColorBgHover;
    colors[ImGuiCol_ButtonActive] = kColorBgActive;

    colors[ImGuiCol_Header] = kColorBgDark;
    colors[ImGuiCol_HeaderHovered] = kColorBgHover;
    colors[ImGuiCol_HeaderActive] = kColorBlue;

    colors[ImGuiCol_Separator] = kColorBorder;
    colors[ImGuiCol_SeparatorHovered] = kColorBlue;
    colors[ImGuiCol_SeparatorActive] = kColorBlueActive;

    colors[ImGuiCol_ResizeGrip] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
    colors[ImGuiCol_ResizeGripHovered] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
    colors[ImGuiCol_ResizeGripActive] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);

    colors[ImGuiCol_Tab] = kColorBgDark;
    colors[ImGuiCol_TabHovered] = kColorBgHover;
    colors[ImGuiCol_TabActive] = kColorBgPanel;
}

int GcsLayout::ComputeSidebarWidth(int screenWidth) const noexcept {
    if (!sidebarOpen_ || screenWidth <= 0) {
        return 0;
    }
    const int target = static_cast<int>(static_cast<float>(screenWidth) * 0.20f);
    return std::clamp(target, 260, 360);
}

ViewportBounds GcsLayout::GetViewportBounds(int screenWidth, int screenHeight) const noexcept {
    const int sidebarWidth = ComputeSidebarWidth(screenWidth);
    ViewportBounds bounds{};
    bounds.x = 0;
    bounds.y = kTopBarHeight;
    bounds.width = std::max(0, screenWidth - sidebarWidth);
    bounds.height = std::max(0, screenHeight - kTopBarHeight);
    return bounds;
}

GcsLayoutActions GcsLayout::Draw(ControlState& controlState,
                                 const FlightState& flightState,
                                 AircraftConfig& aircraftConfig,
                                 ControlMode& controlMode,
                                 VisionUdpConfig& visionConfig,
                                 const VisionUdpTelemetry& visionTelemetry,
                                 int screenWidth,
                                 int screenHeight,
                                 int fps) {
    GcsLayoutActions actions{};
    if (screenWidth <= 0 || screenHeight <= 0) {
        return actions;
    }

    // 1. Fixed Top Bar
    constexpr ImGuiWindowFlags kTopBarFlags =
        ImGuiWindowFlags_NoTitleBar |
        ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoCollapse |
        ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoScrollbar |
        ImGuiWindowFlags_NoScrollWithMouse |
        ImGuiWindowFlags_NoBringToFrontOnFocus;

    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(static_cast<float>(screenWidth),
                                    static_cast<float>(kTopBarHeight)),
                             ImGuiCond_Always);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, kColorBgDark);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f, 6.0f));

    if (ImGui::Begin("##TopBar", nullptr, kTopBarFlags)) {
        const float itemHeight = ImGui::GetFrameHeight();

        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("AIRFRAME GCS");

        DrawVerticalSeparator(itemHeight);

        if (ImGui::Button(paused_ ? "Play###PlayPause" : "Pause###PlayPause", ImVec2(54.0f, 0.0f))) {
            paused_ = !paused_;
        }
        ImGui::SameLine();
        ImGui::TextColored(paused_ ? kColorAmber : kColorGreen,
                           "%s",
                           paused_ ? "PAUSED" : "RUN");

        ImGui::SameLine();
        if (ImGui::Button("Reset", ImVec2(50.0f, 0.0f))) {
            actions.resetRequested = true;
        }

        DrawVerticalSeparator(itemHeight);

        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(kColorTextMuted, "Input");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(106.0f);
        if (ImGui::BeginCombo("##InputSource", InputSourceToString(inputSource_))) {
            const bool isKeyboard = (inputSource_ == InputSource::Keyboard);
            if (ImGui::Selectable("Keyboard", isKeyboard)) {
                inputSource_ = InputSource::Keyboard;
                controlMode = ControlMode::Rate;
            }
            if (isKeyboard) {
                ImGui::SetItemDefaultFocus();
            }

            const bool isVisionUdp = (inputSource_ == InputSource::VisionUdp);
            if (ImGui::Selectable("Vision UDP", isVisionUdp)) {
                inputSource_ = InputSource::VisionUdp;
                controlMode = ControlMode::Stabilized;
            }
            if (isVisionUdp) {
                ImGui::SetItemDefaultFocus();
            }

            ImGui::BeginDisabled(true);
            ImGui::Selectable("Arduino Serial (Soon)", false);
            ImGui::EndDisabled();

            ImGui::EndCombo();
        }

        DrawVerticalSeparator(itemHeight);

        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(kColorTextMuted, "Mode");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(98.0f);
        if (ImGui::BeginCombo("##ControlMode", ControlModeToString(controlMode))) {
            const bool isRate = (controlMode == ControlMode::Rate);
            if (ImGui::Selectable("Rate", isRate)) {
                controlMode = ControlMode::Rate;
            }
            if (isRate) {
                ImGui::SetItemDefaultFocus();
            }

            const bool isStabilized = (controlMode == ControlMode::Stabilized);
            if (ImGui::Selectable("Stabilized", isStabilized)) {
                controlMode = ControlMode::Stabilized;
            }
            if (isStabilized) {
                ImGui::SetItemDefaultFocus();
            }

            ImGui::EndCombo();
        }

        DrawVerticalSeparator(itemHeight);

        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(kColorTextMuted, "Camera");
        ImGui::SameLine();
        if (DrawAccentButton("1: Chase",
                             controlState.cameraMode == CameraMode::Chase,
                             kColorBlue,
                             kColorBlueHover,
                             kColorBlueActive)) {
            controlState.cameraMode = CameraMode::Chase;
        }
        ImGui::SameLine(0.0f, 4.0f);
        if (DrawAccentButton("2: Nose",
                             controlState.cameraMode == CameraMode::Nose,
                             kColorBlue,
                             kColorBlueHover,
                             kColorBlueActive)) {
            controlState.cameraMode = CameraMode::Nose;
        }
        ImGui::SameLine(0.0f, 4.0f);
        if (DrawAccentButton("3: Tower",
                             controlState.cameraMode == CameraMode::Tower,
                             kColorBlue,
                             kColorBlueHover,
                             kColorBlueActive)) {
            controlState.cameraMode = CameraMode::Tower;
        }

        DrawVerticalSeparator(itemHeight);

        if (DrawAccentButton(hudVisible_ ? "HUD: ON###HudToggle" : "HUD: OFF###HudToggle",
                             hudVisible_,
                             kColorGreen,
                             kColorGreenHover,
                             kColorGreenActive,
                             68.0f)) {
            hudVisible_ = !hudVisible_;
        }

        // Right-aligned panel toggle button
        const char* toggleLabel = sidebarOpen_ ? "Hide Panel###PanelToggle" : "Show Panel###PanelToggle";
        const char* toggleVisible = sidebarOpen_ ? "Hide Panel" : "Show Panel";
        const float toggleWidth = ImGui::CalcTextSize(toggleVisible).x + 18.0f;
        const float rightEdge = static_cast<float>(screenWidth) - 10.0f;
        const float targetX = std::max(ImGui::GetCursorPosX() + 12.0f, rightEdge - toggleWidth);
        ImGui::SameLine(targetX);
        if (ImGui::Button(toggleLabel, ImVec2(toggleWidth, 0.0f))) {
            sidebarOpen_ = !sidebarOpen_;
        }
    }
    ImGui::End();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();

    // 2. Collapsible Right-Hand Sidebar
    const int sidebarWidth = ComputeSidebarWidth(screenWidth);
    if (sidebarOpen_ && sidebarWidth > 0 && screenHeight > kTopBarHeight) {
        constexpr ImGuiWindowFlags kSidebarFlags =
            ImGuiWindowFlags_NoTitleBar |
            ImGuiWindowFlags_NoResize |
            ImGuiWindowFlags_NoMove |
            ImGuiWindowFlags_NoCollapse |
            ImGuiWindowFlags_NoSavedSettings |
            ImGuiWindowFlags_NoBringToFrontOnFocus;

        ImGui::SetNextWindowPos(
            ImVec2(static_cast<float>(screenWidth - sidebarWidth),
                   static_cast<float>(kTopBarHeight)),
            ImGuiCond_Always);
        ImGui::SetNextWindowSize(
            ImVec2(static_cast<float>(sidebarWidth),
                   static_cast<float>(screenHeight - kTopBarHeight)),
            ImGuiCond_Always);

        if (ImGui::Begin("##RightSidebar", nullptr, kSidebarFlags)) {
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted("INSPECTOR");
            const float hideWidth = 48.0f;
            ImGui::SameLine(std::max(100.0f, ImGui::GetWindowContentRegionMax().x - hideWidth));
            if (ImGui::Button("Hide", ImVec2(hideWidth, 0.0f))) {
                sidebarOpen_ = false;
            }
            ImGui::Separator();

            const bool visionActive = (inputSource_ == InputSource::VisionUdp);
            if (visionActive) {
                if (ImGui::CollapsingHeader("VISION UDP", ImGuiTreeNodeFlags_DefaultOpen)) {
                    const ImVec4 statusColor =
                        (visionTelemetry.status == VisionLinkStatus::Connected)
                            ? kColorGreen
                            : kColorAmber;
                    DrawKeyValueRow(
                        "Link Status",
                        VisionLinkStatusToString(visionTelemetry.status),
                        statusColor);

                    char endpointBuf[64];
                    std::snprintf(
                        endpointBuf,
                        sizeof(endpointBuf),
                        "%s:%u",
                        visionConfig.bindAddress.c_str(),
                        static_cast<unsigned>(visionTelemetry.port));
                    DrawKeyValueRow("Endpoint", endpointBuf);

                    char rateBuf[24];
                    std::snprintf(rateBuf, sizeof(rateBuf), "%.1f Hz", visionTelemetry.packetRateHz);
                    DrawKeyValueRow("Packet Rate", rateBuf);

                    ImGui::Spacing();
                    DrawTuningSlider(
                        "Deadzone",
                        "##VisionDeadzone",
                        &visionConfig.deadzone,
                        0.00f,
                        0.30f,
                        "%.2f");
                    DrawTuningSlider(
                        "Smoothing",
                        "##VisionSmoothing",
                        &visionConfig.smoothing,
                        0.00f,
                        0.95f,
                        "%.2f");
                    visionConfig.deadzone = std::clamp(visionConfig.deadzone, 0.0f, 0.30f);
                    visionConfig.smoothing = std::clamp(visionConfig.smoothing, 0.0f, 0.95f);

                    ImGui::Spacing();
                    ImGui::Separator();
                    ImGui::Checkbox("Keyboard Throttle", &visionKeyboardThrottle_);
                    ImGui::Checkbox("Lock Pitch to Keyboard", &visionLockPitchToKeyboard_);
                    ImGui::Spacing();
                }
            }

            if (ImGui::CollapsingHeader("CONTROL STATE", ImGuiTreeNodeFlags_DefaultOpen)) {
                const bool pitchFromKeyboard = !visionActive || visionLockPitchToKeyboard_;
                const bool throttleFromKeyboard = !visionActive || visionKeyboardThrottle_;
                DrawBidirectionalMeter(
                    pitchFromKeyboard ? "Pitch (W/S)" : "Pitch (UDP)",
                    controlState.pitch);
                ImGui::Spacing();
                DrawBidirectionalMeter(visionActive ? "Roll (UDP)" : "Roll (A/D)", controlState.roll);
                ImGui::Spacing();
                DrawBidirectionalMeter(visionActive ? "Yaw (UDP)" : "Yaw (Q/E)", controlState.yaw);
                ImGui::Spacing();
                DrawUnidirectionalMeter(
                    throttleFromKeyboard ? "Throttle (Up/Dn, Shift/Ctrl)" : "Throttle (UDP)",
                    controlState.throttle,
                    kColU32Green);
                ImGui::Spacing();
                DrawUnidirectionalMeter("Flaps", controlState.flaps, kColU32Slate);
                ImGui::Spacing();
                DrawKeyValueRow(
                    "Camera (1/2/3)",
                    CameraModeToString(controlState.cameraMode),
                    kColorBlue);
                ImGui::Spacing();
            }

            if (ImGui::CollapsingHeader("TELEMETRY", ImGuiTreeNodeFlags_DefaultOpen)) {
                DrawKeyValueRow(
                    "Flight State",
                    flightState.onGround ? "GROUNDED" : "AIRBORNE",
                    flightState.onGround ? kColorAmber : kColorGreen);

                char buf[48];
                std::snprintf(
                    buf,
                    sizeof(buf),
                    "%.1f m/s (%.0f kt)",
                    flightState.airspeed,
                    flightState.airspeed * 1.94384f);
                DrawKeyValueRow("Airspeed", buf);

                std::snprintf(buf, sizeof(buf), "%.1f m", flightState.altitude);
                DrawKeyValueRow("Altitude", buf);

                std::snprintf(buf, sizeof(buf), "%+.1f m/s", flightState.verticalSpeed);
                DrawKeyValueRow("Climb Rate", buf);

                std::snprintf(buf, sizeof(buf), "%+.1f deg", flightState.pitchDeg);
                DrawKeyValueRow("Pitch", buf);

                std::snprintf(buf, sizeof(buf), "%+.1f deg", flightState.rollDeg);
                DrawKeyValueRow("Roll", buf);

                std::snprintf(buf, sizeof(buf), "%05.1f deg", flightState.headingDeg);
                DrawKeyValueRow("Heading", buf);

                std::snprintf(
                    buf,
                    sizeof(buf),
                    "%3d%%",
                    static_cast<int>(std::lround(std::clamp(controlState.throttle, 0.0f, 1.0f) * 100.0f)));
                DrawKeyValueRow(
                    "Throttle",
                    buf,
                    (controlState.throttle > 0.01f) ? kColorGreen : kColorTextMuted);
                ImGui::Spacing();
            }

            if (ImGui::CollapsingHeader("PHYSICS TUNING")) {
                DrawKeyValueRow("Physics Mode", "Kinematic");
                DrawKeyValueRow(
                    "Control Mode",
                    ControlModeToString(controlMode),
                    kColorBlue);
                ImGui::Spacing();

                bool changed = false;
                changed |= DrawTuningSlider(
                    "Min Flight Speed",
                    "##MinFlightSpeed",
                    &aircraftConfig.minFlightSpeed,
                    4.0f,
                    35.0f,
                    "%.1f m/s");
                changed |= DrawTuningSlider(
                    "Takeoff Speed",
                    "##TakeoffSpeed",
                    &aircraftConfig.takeoffSpeed,
                    5.0f,
                    40.0f,
                    "%.1f m/s");
                changed |= DrawTuningSlider(
                    "Max Speed",
                    "##MaxSpeed",
                    &aircraftConfig.maxSpeed,
                    20.0f,
                    120.0f,
                    "%.1f m/s");
                changed |= DrawTuningSlider(
                    "Acceleration",
                    "##Acceleration",
                    &aircraftConfig.acceleration,
                    2.0f,
                    40.0f,
                    "%.1f m/s^2");
                changed |= DrawTuningSlider(
                    "Deceleration",
                    "##Deceleration",
                    &aircraftConfig.deceleration,
                    2.0f,
                    30.0f,
                    "%.1f m/s^2");
                changed |= DrawTuningSlider(
                    "Pitch Rate",
                    "##PitchRate",
                    &aircraftConfig.pitchRate,
                    0.30f,
                    3.50f,
                    "%.2f rad/s");
                changed |= DrawTuningSlider(
                    "Roll Rate",
                    "##RollRate",
                    &aircraftConfig.rollRate,
                    0.50f,
                    5.00f,
                    "%.2f rad/s");
                changed |= DrawTuningSlider(
                    "Yaw Rate",
                    "##YawRate",
                    &aircraftConfig.yawRate,
                    0.20f,
                    2.50f,
                    "%.2f rad/s");
                changed |= DrawTuningSlider(
                    "Bank Turn Gain",
                    "##BankTurnGain",
                    &aircraftConfig.turnRateFromBank,
                    0.00f,
                    3.00f,
                    "%.2f");
                changed |= DrawTuningSlider(
                    "Max Pitch Angle",
                    "##MaxPitchAngle",
                    &aircraftConfig.maxPitchAngleDeg,
                    10.0f,
                    65.0f,
                    "%.1f deg");
                changed |= DrawTuningSlider(
                    "Max Roll Angle",
                    "##MaxRollAngle",
                    &aircraftConfig.maxRollAngleDeg,
                    15.0f,
                    80.0f,
                    "%.1f deg");
                changed |= DrawTuningSlider(
                    "Attitude Stiffness",
                    "##AttitudeStiffness",
                    &aircraftConfig.attitudeStiffness,
                    1.5f,
                    12.0f,
                    "%.1f");

                if (changed) {
                    EnforceAircraftConfigInvariants(aircraftConfig);
                }

                ImGui::Spacing();
                if (ImGui::Button("Restore Defaults", ImVec2(-1.0f, 0.0f))) {
                    aircraftConfig = AircraftConfig{};
                }
                ImGui::Spacing();
            }

            if (ImGui::CollapsingHeader("SYSTEM", ImGuiTreeNodeFlags_DefaultOpen)) {
                DrawKeyValueRow(
                    "Simulation",
                    paused_ ? "PAUSED" : "RUNNING",
                    paused_ ? kColorAmber : kColorGreen);
                DrawKeyValueRow("Input Source", InputSourceToString(inputSource_));
                DrawKeyValueRow("Control Mode", ControlModeToString(controlMode));

                const ViewportBounds vp = GetViewportBounds(screenWidth, screenHeight);
                char vpBuf[32];
                std::snprintf(vpBuf, sizeof(vpBuf), "%dx%d", vp.width, vp.height);
                DrawKeyValueRow("Viewport", vpBuf);

                char fpsBuf[24];
                std::snprintf(fpsBuf, sizeof(fpsBuf), "%d FPS", fps);
                DrawKeyValueRow("Frame Rate", fpsBuf);
            }
        }
        ImGui::End();
    }

    return actions;
}

bool GcsLayout::WantsKeyboardInput() const noexcept {
    return ImGui::GetIO().WantCaptureKeyboard;
}

bool GcsLayout::IsPaused() const noexcept {
    return paused_;
}

void GcsLayout::SetPaused(bool paused) noexcept {
    paused_ = paused;
}

bool GcsLayout::IsSidebarOpen() const noexcept {
    return sidebarOpen_;
}

bool GcsLayout::IsHudVisible() const noexcept {
    return hudVisible_;
}

bool GcsLayout::IsVisionKeyboardThrottleEnabled() const noexcept {
    return visionKeyboardThrottle_;
}

bool GcsLayout::IsVisionPitchLockedToKeyboard() const noexcept {
    return visionLockPitchToKeyboard_;
}

InputSource GcsLayout::GetInputSource() const noexcept {
    return inputSource_;
}

}  // namespace airframe
