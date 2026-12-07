#include "ui/GcsLayout.h"

#include "imgui.h"
#include "raylib.h"
#include "rlImGui.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

namespace airframe {

namespace {

constexpr float kUiFontSize = 15.5f;
constexpr float kMonoFontSize = 14.5f;

struct ThemePalette {
    ImVec4 topBarBg{};
    ImVec4 panelBg{};
    ImVec4 headerBg{};
    ImVec4 headerHover{};
    ImVec4 headerActive{};
    ImVec4 frameBg{};
    ImVec4 frameHover{};
    ImVec4 frameActive{};
    ImVec4 border{};
    ImVec4 text{};
    ImVec4 textMuted{};
    ImVec4 activeBtnText{};
    ImVec4 accentBlue{};
    ImVec4 accentBlueHover{};
    ImVec4 accentBlueActive{};
    ImVec4 accentGreen{};
    ImVec4 accentGreenHover{};
    ImVec4 accentGreenActive{};
    ImVec4 accentAmber{};

    ImU32 u32TrackBg = 0;
    ImU32 u32Border = 0;
    ImU32 u32CenterTick = 0;
    ImU32 u32Blue = 0;
    ImU32 u32Green = 0;
    ImU32 u32Slate = 0;
};

ThemePalette MakeLightPalette() noexcept {
    ThemePalette p{};
    p.topBarBg = ImVec4(0.957f, 0.961f, 0.969f, 1.0f);          // #F4F5F7
    p.panelBg = ImVec4(0.918f, 0.925f, 0.937f, 1.0f);           // #EAECEF
    p.headerBg = ImVec4(0.875f, 0.890f, 0.918f, 1.0f);          // #DFE3EA
    p.headerHover = ImVec4(0.827f, 0.847f, 0.886f, 1.0f);       // #D3D8E2
    p.headerActive = ImVec4(0.780f, 0.804f, 0.851f, 1.0f);      // #C7CDD9
    p.frameBg = ImVec4(1.000f, 1.000f, 1.000f, 1.0f);           // #FFFFFF
    p.frameHover = ImVec4(0.894f, 0.906f, 0.929f, 1.0f);        // #E4E7ED
    p.frameActive = ImVec4(0.831f, 0.851f, 0.886f, 1.0f);       // #D4D9E2
    p.border = ImVec4(0.816f, 0.831f, 0.863f, 1.0f);            // #D0D4DC
    p.text = ImVec4(0.110f, 0.118f, 0.129f, 1.0f);              // #1C1E21
    p.textMuted = ImVec4(0.361f, 0.384f, 0.431f, 1.0f);         // #5C626E
    p.activeBtnText = ImVec4(1.000f, 1.000f, 1.000f, 1.0f);     // #FFFFFF
    p.accentBlue = ImVec4(0.169f, 0.357f, 0.518f, 1.0f);        // #2B5B84
    p.accentBlueHover = ImVec4(0.212f, 0.424f, 0.608f, 1.0f);   // #366C9B
    p.accentBlueActive = ImVec4(0.133f, 0.294f, 0.427f, 1.0f);  // #224B6D
    p.accentGreen = ImVec4(0.118f, 0.494f, 0.204f, 1.0f);       // #1E7E34
    p.accentGreenHover = ImVec4(0.145f, 0.569f, 0.243f, 1.0f);  // #25913E
    p.accentGreenActive = ImVec4(0.098f, 0.412f, 0.169f, 1.0f); // #19692B
    p.accentAmber = ImVec4(0.718f, 0.431f, 0.000f, 1.0f);       // #B76E00

    p.u32TrackBg = IM_COL32(255, 255, 255, 255);
    p.u32Border = IM_COL32(208, 212, 220, 255);
    p.u32CenterTick = IM_COL32(139, 146, 158, 200);
    p.u32Blue = IM_COL32(43, 91, 132, 255);
    p.u32Green = IM_COL32(30, 126, 52, 255);
    p.u32Slate = IM_COL32(108, 115, 127, 255);
    return p;
}

ThemePalette MakeDarkPalette() noexcept {
    ThemePalette p{};
    p.topBarBg = ImVec4(0.110f, 0.110f, 0.118f, 1.0f);          // #1C1C1E
    p.panelBg = ImVec4(0.145f, 0.145f, 0.157f, 1.0f);           // #252528
    p.headerBg = ImVec4(0.110f, 0.110f, 0.118f, 1.0f);          // #1C1C1E
    p.headerHover = ImVec4(0.184f, 0.184f, 0.200f, 1.0f);       // #2F2F33
    p.headerActive = ImVec4(0.224f, 0.224f, 0.243f, 1.0f);      // #39393E
    p.frameBg = ImVec4(0.110f, 0.110f, 0.118f, 1.0f);           // #1C1C1E
    p.frameHover = ImVec4(0.184f, 0.184f, 0.200f, 1.0f);        // #2F2F33
    p.frameActive = ImVec4(0.224f, 0.224f, 0.243f, 1.0f);       // #39393E
    p.border = ImVec4(0.196f, 0.196f, 0.212f, 1.0f);            // #323236
    p.text = ImVec4(0.910f, 0.914f, 0.925f, 1.0f);              // #E8E9EC
    p.textMuted = ImVec4(0.604f, 0.616f, 0.643f, 1.0f);         // #9A9DA4
    p.activeBtnText = ImVec4(1.000f, 1.000f, 1.000f, 1.0f);     // #FFFFFF
    p.accentBlue = ImVec4(0.290f, 0.482f, 0.655f, 1.0f);        // #4A7BA7
    p.accentBlueHover = ImVec4(0.341f, 0.533f, 0.706f, 1.0f);   // #5788B4
    p.accentBlueActive = ImVec4(0.247f, 0.424f, 0.584f, 1.0f);  // #3F6C95
    p.accentGreen = ImVec4(0.271f, 0.588f, 0.384f, 1.0f);       // #459662
    p.accentGreenHover = ImVec4(0.322f, 0.643f, 0.435f, 1.0f);  // #52A46F
    p.accentGreenActive = ImVec4(0.227f, 0.514f, 0.329f, 1.0f); // #3A8354
    p.accentAmber = ImVec4(0.788f, 0.541f, 0.180f, 1.0f);       // #C98A2E

    p.u32TrackBg = IM_COL32(28, 28, 30, 255);
    p.u32Border = IM_COL32(50, 50, 54, 255);
    p.u32CenterTick = IM_COL32(154, 157, 164, 150);
    p.u32Blue = IM_COL32(74, 123, 167, 255);
    p.u32Green = IM_COL32(69, 150, 98, 255);
    p.u32Slate = IM_COL32(120, 123, 130, 255);
    return p;
}

const ThemePalette& ActivePalette(bool darkMode) noexcept {
    static const ThemePalette kLight = MakeLightPalette();
    static const ThemePalette kDark = MakeDarkPalette();
    return darkMode ? kDark : kLight;
}

std::string FindFirstExistingFont(const std::vector<std::filesystem::path>& candidates) {
    std::error_code ec;
    for (const std::filesystem::path& path : candidates) {
        if (!path.empty() && std::filesystem::is_regular_file(path, ec)) {
            return path.u8string();
        }
    }
    return {};
}

void AppendAssetFontRoots(std::vector<std::filesystem::path>& out,
                          const std::filesystem::path& baseDir) {
    std::filesystem::path dir = baseDir.lexically_normal();
    if (!dir.has_filename() && dir.has_parent_path()) {
        dir = dir.parent_path();
    }
    out.push_back(dir / "assets" / "fonts");
    if (dir.has_parent_path()) {
        const std::filesystem::path parent = dir.parent_path();
        out.push_back(parent / "assets" / "fonts");
        if (parent.has_parent_path()) {
            out.push_back(parent.parent_path() / "assets" / "fonts");
        }
    }
}

void DrawVerticalSeparator(float height, ImU32 borderCol) {
    ImGui::SameLine(0.0f, 6.0f);
    const ImVec2 cursor = ImGui::GetCursorScreenPos();
    ImGui::GetWindowDrawList()->AddLine(
        ImVec2(cursor.x, cursor.y + 2.0f),
        ImVec2(cursor.x, cursor.y + height - 2.0f),
        borderCol,
        1.0f);
    ImGui::Dummy(ImVec2(1.0f, height));
    ImGui::SameLine(0.0f, 6.0f);
}

void DrawBidirectionalMeter(const char* label,
                            float value,
                            const ThemePalette& palette,
                            ImFont* monoFont) {
    const float clamped = std::clamp(value, -1.0f, 1.0f);
    ImGui::TextUnformatted(label);

    char valBuf[16];
    std::snprintf(valBuf, sizeof(valBuf), "%+0.2f", clamped);
    if (monoFont != nullptr) {
        ImGui::PushFont(monoFont, kMonoFontSize);
    }
    const float valW = ImGui::CalcTextSize(valBuf).x;
    ImGui::SameLine(std::max(ImGui::GetCursorPosX(), ImGui::GetWindowContentRegionMax().x - valW));
    ImGui::TextUnformatted(valBuf);
    if (monoFont != nullptr) {
        ImGui::PopFont();
    }

    const float barWidth = std::max(40.0f, ImGui::GetContentRegionAvail().x);
    constexpr float kBarHeight = 10.0f;
    ImGui::Dummy(ImVec2(barWidth, kBarHeight));

    const ImVec2 pMin = ImGui::GetItemRectMin();
    const ImVec2 pMax = ImGui::GetItemRectMax();
    ImDrawList* drawList = ImGui::GetWindowDrawList();

    drawList->AddRectFilled(pMin, pMax, palette.u32TrackBg);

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
            palette.u32Blue);
    }

    drawList->AddLine(
        ImVec2(centerX, pMin.y + 1.0f),
        ImVec2(centerX, pMax.y - 1.0f),
        palette.u32CenterTick,
        1.0f);
    drawList->AddRect(pMin, pMax, palette.u32Border, 0.0f, 0, 1.0f);
}

void DrawUnidirectionalMeter(const char* label,
                             float value,
                             ImU32 fillColor,
                             const ThemePalette& palette,
                             ImFont* monoFont) {
    const float clamped = std::clamp(value, 0.0f, 1.0f);
    const int percent = static_cast<int>(std::lround(clamped * 100.0f));
    ImGui::TextUnformatted(label);

    char valBuf[16];
    std::snprintf(valBuf, sizeof(valBuf), "%3d%%", percent);
    if (monoFont != nullptr) {
        ImGui::PushFont(monoFont, kMonoFontSize);
    }
    const float valW = ImGui::CalcTextSize(valBuf).x;
    ImGui::SameLine(std::max(ImGui::GetCursorPosX(), ImGui::GetWindowContentRegionMax().x - valW));
    ImGui::TextUnformatted(valBuf);
    if (monoFont != nullptr) {
        ImGui::PopFont();
    }

    const float barWidth = std::max(40.0f, ImGui::GetContentRegionAvail().x);
    constexpr float kBarHeight = 10.0f;
    ImGui::Dummy(ImVec2(barWidth, kBarHeight));

    const ImVec2 pMin = ImGui::GetItemRectMin();
    const ImVec2 pMax = ImGui::GetItemRectMax();
    ImDrawList* drawList = ImGui::GetWindowDrawList();

    drawList->AddRectFilled(pMin, pMax, palette.u32TrackBg);

    const float innerLeft = pMin.x + 1.0f;
    const float innerRight = pMax.x - 1.0f;
    const float span = innerRight - innerLeft;
    if (clamped > 0.001f && span > 0.0f) {
        drawList->AddRectFilled(
            ImVec2(innerLeft, pMin.y + 1.0f),
            ImVec2(innerLeft + span * clamped, pMax.y - 1.0f),
            fillColor);
    }

    drawList->AddRect(pMin, pMax, palette.u32Border, 0.0f, 0, 1.0f);
}

void DrawKeyValueRow(const char* key,
                     const char* value,
                     const ThemePalette& palette,
                     ImVec4 valueColor,
                     ImFont* monoFont = nullptr) {
    ImGui::TextColored(palette.textMuted, "%s", key);

    if (monoFont != nullptr) {
        ImGui::PushFont(monoFont, kMonoFontSize);
    }
    const float valueWidth = ImGui::CalcTextSize(value).x;
    const float availRight = ImGui::GetWindowContentRegionMax().x;
    ImGui::SameLine(std::max(ImGui::GetCursorPosX(), availRight - valueWidth));
    ImGui::TextColored(valueColor, "%s", value);
    if (monoFont != nullptr) {
        ImGui::PopFont();
    }
}

bool DrawAccentButton(const char* label,
                      bool active,
                      ImVec4 base,
                      ImVec4 hover,
                      ImVec4 press,
                      ImVec4 activeText,
                      float width = 0.0f) {
    if (active) {
        ImGui::PushStyleColor(ImGuiCol_Button, base);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, hover);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, press);
        ImGui::PushStyleColor(ImGuiCol_Text, activeText);
    }
    const bool clicked = ImGui::Button(label, ImVec2(width, 0.0f));
    if (active) {
        ImGui::PopStyleColor(4);
    }
    return clicked;
}

bool DrawTuningSlider(const char* label,
                      const char* id,
                      float* value,
                      float minVal,
                      float maxVal,
                      const char* format,
                      const ThemePalette& palette) {
    ImGui::TextColored(palette.textMuted, "%s", label);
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

void DrawVisionTrackerStatus(const char* scopeId,
                             const VisionProcessTelemetry& visionProcess,
                             const ThemePalette& palette,
                             bool& retryRequested) {
    ImGui::PushID(scopeId);
    ImVec4 stateColor = palette.textMuted;
    switch (visionProcess.state) {
        case VisionProcessState::Running:
            stateColor = palette.accentGreen;
            break;
        case VisionProcessState::Starting:
        case VisionProcessState::Error:
            stateColor = palette.accentAmber;
            break;
        case VisionProcessState::Stopped:
            stateColor = palette.textMuted;
            break;
    }

    DrawKeyValueRow(
        "Tracker",
        VisionProcessStateToString(visionProcess.state),
        palette,
        stateColor);

    if (!visionProcess.lastLaunchError.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, palette.accentAmber);
        ImGui::TextWrapped("%s", visionProcess.lastLaunchError.c_str());
        ImGui::PopStyleColor();
        if (ImGui::Button("Retry Tracker", ImVec2(-1.0f, 0.0f))) {
            retryRequested = true;
        }
    }
    ImGui::PopID();
}

}  // namespace

void GcsLayout::LoadFonts() {
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;

    std::vector<std::filesystem::path> assetDirs;
    const char* appDirRaw = GetApplicationDirectory();
    if (appDirRaw != nullptr && appDirRaw[0] != '\0') {
        AppendAssetFontRoots(assetDirs, std::filesystem::path(appDirRaw));
    }
    std::error_code ec;
    const std::filesystem::path cwd = std::filesystem::current_path(ec);
    if (!ec) {
        AppendAssetFontRoots(assetDirs, cwd);
    }

    std::vector<std::filesystem::path> uiCandidates;
    std::vector<std::filesystem::path> monoCandidates;
    for (const std::filesystem::path& dir : assetDirs) {
        uiCandidates.push_back(dir / "IBMPlexSans-Regular.ttf");
        monoCandidates.push_back(dir / "IBMPlexMono-Regular.ttf");
    }

#ifdef _WIN32
    uiCandidates.push_back("C:/Windows/Fonts/segoeui.ttf");
    uiCandidates.push_back("C:/Windows/Fonts/arial.ttf");
    monoCandidates.push_back("C:/Windows/Fonts/consola.ttf");
#else
    uiCandidates.push_back("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf");
    uiCandidates.push_back("/usr/share/fonts/TTF/DejaVuSans.ttf");
    uiCandidates.push_back("/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf");
    uiCandidates.push_back("/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf");
    monoCandidates.push_back("/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf");
    monoCandidates.push_back("/usr/share/fonts/TTF/DejaVuSansMono.ttf");
    monoCandidates.push_back("/usr/share/fonts/truetype/liberation/LiberationMono-Regular.ttf");
    monoCandidates.push_back("/usr/share/fonts/truetype/noto/NotoSansMono-Regular.ttf");
#endif

    ImFontConfig fontCfg;
    fontCfg.OversampleH = 3;
    fontCfg.OversampleV = 2;
    fontCfg.PixelSnapH = true;

    const std::string uiPath = FindFirstExistingFont(uiCandidates);
    if (!uiPath.empty()) {
        uiFont_ = io.Fonts->AddFontFromFileTTF(uiPath.c_str(), kUiFontSize, &fontCfg);
    }

    const std::string monoPath = FindFirstExistingFont(monoCandidates);
    if (!monoPath.empty()) {
        monoFont_ = io.Fonts->AddFontFromFileTTF(monoPath.c_str(), kMonoFontSize, &fontCfg);
    }

    if (uiFont_ != nullptr) {
        io.FontDefault = uiFont_;
    }
    if (monoFont_ == nullptr) {
        monoFont_ = uiFont_;
    }
}

void GcsLayout::ApplyTheme(bool darkMode) {
    darkMode_ = darkMode;
    ImGui::GetIO().IniFilename = nullptr;

    const ThemePalette& p = ActivePalette(darkMode_);
    ImGuiStyle& style = ImGui::GetStyle();

    style.WindowRounding = 0.0f;
    style.ChildRounding = 2.0f;
    style.PopupRounding = 3.0f;
    style.ScrollbarRounding = 2.0f;
    style.TabRounding = 2.0f;
    style.FrameRounding = 3.0f;
    style.GrabRounding = 2.0f;

    style.WindowBorderSize = 1.0f;
    style.ChildBorderSize = 1.0f;
    style.PopupBorderSize = 1.0f;
    style.FrameBorderSize = 1.0f;
    style.TabBorderSize = 1.0f;

    style.WindowPadding = ImVec2(12.0f, 10.0f);
    style.FramePadding = ImVec2(8.0f, 4.0f);
    style.ItemSpacing = ImVec2(8.0f, 6.0f);
    style.ScrollbarSize = 12.0f;

    ImVec4* colors = style.Colors;
    colors[ImGuiCol_Text] = p.text;
    colors[ImGuiCol_TextDisabled] = p.textMuted;
    colors[ImGuiCol_WindowBg] = p.panelBg;
    colors[ImGuiCol_ChildBg] = p.panelBg;
    colors[ImGuiCol_PopupBg] = p.frameBg;
    colors[ImGuiCol_Border] = p.border;
    colors[ImGuiCol_BorderShadow] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);

    colors[ImGuiCol_FrameBg] = p.frameBg;
    colors[ImGuiCol_FrameBgHovered] = p.frameHover;
    colors[ImGuiCol_FrameBgActive] = p.frameActive;

    colors[ImGuiCol_TitleBg] = p.topBarBg;
    colors[ImGuiCol_TitleBgActive] = p.topBarBg;
    colors[ImGuiCol_TitleBgCollapsed] = p.topBarBg;
    colors[ImGuiCol_MenuBarBg] = p.topBarBg;

    colors[ImGuiCol_ScrollbarBg] = p.panelBg;
    colors[ImGuiCol_ScrollbarGrab] = p.border;
    colors[ImGuiCol_ScrollbarGrabHovered] = p.frameHover;
    colors[ImGuiCol_ScrollbarGrabActive] = p.frameActive;

    colors[ImGuiCol_CheckMark] = p.accentBlue;
    colors[ImGuiCol_SliderGrab] = p.accentBlue;
    colors[ImGuiCol_SliderGrabActive] = p.accentBlueActive;

    colors[ImGuiCol_Button] = p.frameBg;
    colors[ImGuiCol_ButtonHovered] = p.frameHover;
    colors[ImGuiCol_ButtonActive] = p.frameActive;

    colors[ImGuiCol_Header] = p.headerBg;
    colors[ImGuiCol_HeaderHovered] = p.headerHover;
    colors[ImGuiCol_HeaderActive] = p.headerActive;

    colors[ImGuiCol_Separator] = p.border;
    colors[ImGuiCol_SeparatorHovered] = p.accentBlue;
    colors[ImGuiCol_SeparatorActive] = p.accentBlueActive;

    colors[ImGuiCol_ResizeGrip] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
    colors[ImGuiCol_ResizeGripHovered] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
    colors[ImGuiCol_ResizeGripActive] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);

    colors[ImGuiCol_Tab] = p.topBarBg;
    colors[ImGuiCol_TabHovered] = p.frameHover;
    colors[ImGuiCol_TabActive] = p.panelBg;

    colors[ImGuiCol_TextSelectedBg] =
        ImVec4(p.accentBlue.x, p.accentBlue.y, p.accentBlue.z, 0.25f);
}

void GcsLayout::ApplyStyle() {
    ApplyTheme(darkMode_);
}

int GcsLayout::ComputeSidebarWidth(int screenWidth) const noexcept {
    if (!sidebarOpen_ || screenWidth <= 0) {
        return 0;
    }
    const int target = static_cast<int>(static_cast<float>(screenWidth) * 0.20f);
    return std::clamp(target, 270, 360);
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
                                 const VisionFrameView& visionFrame,
                                 const VisionProcessTelemetry& visionProcess,
                                 SerialInputConfig& serialConfig,
                                 const SerialInputTelemetry& serialTelemetry,
                                 int screenWidth,
                                 int screenHeight,
                                 int fps) {
    GcsLayoutActions actions{};
    if (screenWidth <= 0 || screenHeight <= 0) {
        return actions;
    }

    if (!serialPortInitialized_) {
        std::snprintf(serialPortBuf_, sizeof(serialPortBuf_), "%s", serialConfig.portName.c_str());
        serialPortInitialized_ = true;
    }

    const ThemePalette& p = ActivePalette(darkMode_);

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
    ImGui::PushStyleColor(ImGuiCol_WindowBg, p.topBarBg);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f, 6.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6.0f, 4.0f));

    if (ImGui::Begin("##TopBar", nullptr, kTopBarFlags)) {
        const float itemHeight = ImGui::GetFrameHeight();

        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("AIRFRAME GCS");

        DrawVerticalSeparator(itemHeight, p.u32Border);

        if (ImGui::Button(paused_ ? "Play###PlayPause" : "Pause###PlayPause", ImVec2(54.0f, 0.0f))) {
            paused_ = !paused_;
        }
        ImGui::SameLine();
        ImGui::TextColored(paused_ ? p.accentAmber : p.accentGreen,
                           "%s",
                           paused_ ? "PAUSED" : "RUN");

        ImGui::SameLine();
        if (ImGui::Button("Reset", ImVec2(50.0f, 0.0f))) {
            actions.resetRequested = true;
        }

        DrawVerticalSeparator(itemHeight, p.u32Border);

        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(p.textMuted, "Input");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(122.0f);
        if (ImGui::BeginCombo("##InputSource", InputSourceToString(inputSource_))) {
            const bool isKeyboard = (inputSource_ == InputSource::Keyboard);
            if (ImGui::Selectable("Keyboard", isKeyboard)) {
                inputSource_ = InputSource::Keyboard;
                controlMode = ControlMode::Rate;
            }
            if (isKeyboard) {
                ImGui::SetItemDefaultFocus();
            }

            const bool isArduinoSerial = (inputSource_ == InputSource::ArduinoSerial);
            if (ImGui::Selectable("Arduino Serial", isArduinoSerial)) {
                inputSource_ = InputSource::ArduinoSerial;
                controlMode = ControlMode::Rate;
            }
            if (isArduinoSerial) {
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

            ImGui::EndCombo();
        }

        DrawVerticalSeparator(itemHeight, p.u32Border);

        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(p.textMuted, "Mode");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(92.0f);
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

        DrawVerticalSeparator(itemHeight, p.u32Border);

        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(p.textMuted, "Camera");
        ImGui::SameLine();
        if (DrawAccentButton("1: Chase",
                             controlState.cameraMode == CameraMode::Chase,
                             p.accentBlue,
                             p.accentBlueHover,
                             p.accentBlueActive,
                             p.activeBtnText)) {
            controlState.cameraMode = CameraMode::Chase;
        }
        ImGui::SameLine(0.0f, 3.0f);
        if (DrawAccentButton("2: Nose",
                             controlState.cameraMode == CameraMode::Nose,
                             p.accentBlue,
                             p.accentBlueHover,
                             p.accentBlueActive,
                             p.activeBtnText)) {
            controlState.cameraMode = CameraMode::Nose;
        }
        ImGui::SameLine(0.0f, 3.0f);
        if (DrawAccentButton("3: Tower",
                             controlState.cameraMode == CameraMode::Tower,
                             p.accentBlue,
                             p.accentBlueHover,
                             p.accentBlueActive,
                             p.activeBtnText)) {
            controlState.cameraMode = CameraMode::Tower;
        }

        DrawVerticalSeparator(itemHeight, p.u32Border);

        if (DrawAccentButton(hudVisible_ ? "HUD: ON###HudToggle" : "HUD: OFF###HudToggle",
                             hudVisible_,
                             p.accentGreen,
                             p.accentGreenHover,
                             p.accentGreenActive,
                             p.activeBtnText,
                             66.0f)) {
            hudVisible_ = !hudVisible_;
        }

        ImGui::SameLine(0.0f, 4.0f);
        if (DrawAccentButton(cameraFeedVisible_ ? "Cam: ON###CameraFeedToggle" : "Cam: OFF###CameraFeedToggle",
                             cameraFeedVisible_,
                             p.accentGreen,
                             p.accentGreenHover,
                             p.accentGreenActive,
                             p.activeBtnText,
                             72.0f)) {
            cameraFeedVisible_ = !cameraFeedVisible_;
            if (cameraFeedVisible_) {
                sidebarOpen_ = true;
            }
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Toggle embedded Camera Feed (UDP :%u)",
                              static_cast<unsigned>(visionFrame.videoPort));
        }

        DrawVerticalSeparator(itemHeight, p.u32Border);

        // Light | Dark theme selector
        if (DrawAccentButton("Light###ThemeLight",
                             !darkMode_,
                             p.accentBlue,
                             p.accentBlueHover,
                             p.accentBlueActive,
                             p.activeBtnText)) {
            if (darkMode_) {
                ApplyTheme(false);
            }
        }
        ImGui::SameLine(0.0f, 2.0f);
        if (DrawAccentButton("Dark###ThemeDark",
                             darkMode_,
                             p.accentBlue,
                             p.accentBlueHover,
                             p.accentBlueActive,
                             p.activeBtnText)) {
            if (!darkMode_) {
                ApplyTheme(true);
            }
        }

        // Right-aligned panel toggle button
        const char* toggleLabel = sidebarOpen_ ? "Hide Panel###PanelToggle" : "Show Panel###PanelToggle";
        const char* toggleVisible = sidebarOpen_ ? "Hide Panel" : "Show Panel";
        const float toggleWidth = ImGui::CalcTextSize(toggleVisible).x + 18.0f;
        const float rightEdge = static_cast<float>(screenWidth) - 10.0f;
        const float targetX = std::max(ImGui::GetCursorPosX() + 10.0f, rightEdge - toggleWidth);
        ImGui::SameLine(targetX);
        if (ImGui::Button(toggleLabel, ImVec2(toggleWidth, 0.0f))) {
            sidebarOpen_ = !sidebarOpen_;
        }
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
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
            const float hideWidth = 52.0f;
            ImGui::SameLine(std::max(100.0f, ImGui::GetWindowContentRegionMax().x - hideWidth));
            if (ImGui::Button("Hide", ImVec2(hideWidth, 0.0f))) {
                sidebarOpen_ = false;
            }
            ImGui::Separator();

            if (cameraFeedVisible_) {
                if (ImGui::CollapsingHeader("CAMERA FEED", ImGuiTreeNodeFlags_DefaultOpen)) {
                    const float availWidth = std::max(120.0f, ImGui::GetContentRegionAvail().x);
                    const int feedW = static_cast<int>(std::floor(availWidth));
                    const int feedH = std::max(
                        68,
                        static_cast<int>(std::lround(static_cast<float>(feedW) * 9.0f / 16.0f)));

                    if (visionFrame.hasLiveFrame &&
                        visionFrame.texture != nullptr &&
                        visionFrame.texture->id != 0) {
                        rlImGuiImageSize(visionFrame.texture, feedW, feedH);
                        ImGui::GetWindowDrawList()->AddRect(
                            ImGui::GetItemRectMin(),
                            ImGui::GetItemRectMax(),
                            p.u32Border,
                            0.0f,
                            0,
                            1.0f);
                    } else {
                        ImGui::Dummy(ImVec2(static_cast<float>(feedW), static_cast<float>(feedH)));
                        const ImVec2 pMin = ImGui::GetItemRectMin();
                        const ImVec2 pMax = ImGui::GetItemRectMax();
                        ImDrawList* drawList = ImGui::GetWindowDrawList();
                        drawList->AddRectFilled(pMin, pMax, p.u32TrackBg);
                        drawList->AddRect(pMin, pMax, p.u32Border, 0.0f, 0, 1.0f);

                        char msgBuf[96];
                        ImVec4 msgColor = p.textMuted;
                        if (visionFrame.bindError) {
                            std::snprintf(
                                msgBuf,
                                sizeof(msgBuf),
                                "UDP bind error on :%u",
                                static_cast<unsigned>(visionFrame.videoPort));
                            msgColor = p.accentAmber;
                        } else {
                            std::snprintf(
                                msgBuf,
                                sizeof(msgBuf),
                                "Waiting for camera stream on :%u...",
                                static_cast<unsigned>(visionFrame.videoPort));
                        }

                        const float wrapWidth = std::max(40.0f, static_cast<float>(feedW) - 24.0f);
                        const ImVec2 textSize = ImGui::CalcTextSize(msgBuf, nullptr, false, wrapWidth);
                        const ImVec2 textPos(
                            pMin.x + std::max(8.0f, 0.5f * (static_cast<float>(feedW) - textSize.x)),
                            pMin.y + std::max(8.0f, 0.5f * (static_cast<float>(feedH) - textSize.y)));
                        drawList->PushClipRect(pMin, pMax, true);
                        drawList->AddText(
                            ImGui::GetFont(),
                            ImGui::GetFontSize(),
                            textPos,
                            ImGui::ColorConvertFloat4ToU32(msgColor),
                            msgBuf,
                            nullptr,
                            wrapWidth);
                        drawList->PopClipRect();
                    }

                    ImGui::Spacing();
                    const float spacingX = ImGui::GetStyle().ItemSpacing.x;
                    if (availWidth >= 306.0f) {
                        const float btnW = 0.5f * (availWidth - spacingX);
                        if (ImGui::Button("Calibrate Neutral###CamCalibrate", ImVec2(btnW, 0.0f))) {
                            actions.visionCalibrateRequested = true;
                        }
                        ImGui::SameLine(0.0f, spacingX);
                        if (ImGui::Button("Toggle Pitch Mode###CamToggleMode", ImVec2(btnW, 0.0f))) {
                            actions.visionTogglePitchModeRequested = true;
                        }
                    } else {
                        if (ImGui::Button("Calibrate Neutral###CamCalibrate", ImVec2(-1.0f, 0.0f))) {
                            actions.visionCalibrateRequested = true;
                        }
                        if (ImGui::Button("Toggle Pitch Mode###CamToggleMode", ImVec2(-1.0f, 0.0f))) {
                            actions.visionTogglePitchModeRequested = true;
                        }
                    }

                    char streamBuf[32];
                    ImVec4 streamColor = p.textMuted;
                    if (visionFrame.hasLiveFrame) {
                        std::snprintf(
                            streamBuf,
                            sizeof(streamBuf),
                            "LIVE %.0f FPS",
                            visionFrame.frameRateHz);
                        streamColor = p.accentGreen;
                    } else if (visionFrame.bindError) {
                        std::snprintf(streamBuf, sizeof(streamBuf), "BIND ERROR");
                        streamColor = p.accentAmber;
                    } else {
                        std::snprintf(
                            streamBuf,
                            sizeof(streamBuf),
                            "WAITING :%u",
                            static_cast<unsigned>(visionFrame.videoPort));
                    }
                    DrawKeyValueRow("Stream", streamBuf, p, streamColor, monoFont_);
                    DrawVisionTrackerStatus(
                        "CamTracker",
                        visionProcess,
                        p,
                        actions.visionRetryTrackerRequested);
                    ImGui::Spacing();
                }
            }

            const bool visionActive = (inputSource_ == InputSource::VisionUdp);
            const bool serialActive = (inputSource_ == InputSource::ArduinoSerial);

            if (serialActive) {
                if (ImGui::CollapsingHeader("ARDUINO SERIAL", ImGuiTreeNodeFlags_DefaultOpen)) {
                    const bool serialConnected =
                        (serialTelemetry.status == SerialLinkStatus::Connected);
                    const ImVec4 statusColor = serialConnected ? p.accentGreen : p.accentAmber;
                    DrawKeyValueRow(
                        "Link Status",
                        SerialLinkStatusToString(serialTelemetry.status),
                        p,
                        statusColor);

                    char rateBuf[24];
                    std::snprintf(rateBuf, sizeof(rateBuf), "%.1f Hz", serialTelemetry.packetRateHz);
                    DrawKeyValueRow("Packet Rate", rateBuf, p, p.text, monoFont_);

                    char baudBuf[24];
                    std::snprintf(baudBuf, sizeof(baudBuf), "%u", static_cast<unsigned>(serialConfig.baudRate));
                    DrawKeyValueRow("Baud Rate", baudBuf, p, p.text, monoFont_);

                    ImGui::Spacing();
                    ImGui::TextColored(p.textMuted, "Serial Port");
                    ImGui::SetNextItemWidth(-1.0f);
                    ImGui::BeginDisabled(serialTelemetry.portOpen);
                    if (monoFont_ != nullptr) {
                        ImGui::PushFont(monoFont_, kMonoFontSize);
                    }
                    const bool enterPressed = ImGui::InputText(
                        "##SerialPort",
                        serialPortBuf_,
                        sizeof(serialPortBuf_),
                        ImGuiInputTextFlags_EnterReturnsTrue);
                    if (monoFont_ != nullptr) {
                        ImGui::PopFont();
                    }
                    ImGui::EndDisabled();
                    serialConfig.portName = serialPortBuf_;
                    if (enterPressed && !serialTelemetry.portOpen) {
                        actions.serialConnectRequested = true;
                    }

                    ImGui::Spacing();
                    if (!serialTelemetry.portOpen) {
                        if (DrawAccentButton("Connect###SerialToggle",
                                             true,
                                             p.accentBlue,
                                             p.accentBlueHover,
                                             p.accentBlueActive,
                                             p.activeBtnText,
                                             -1.0f)) {
                            actions.serialConnectRequested = true;
                        }
                    } else {
                        if (ImGui::Button("Disconnect###SerialToggle", ImVec2(-1.0f, 0.0f))) {
                            actions.serialDisconnectRequested = true;
                        }
                    }

                    ImGui::Spacing();
                    ImGui::Separator();
                    ImGui::Spacing();

                    ImGui::TextColored(p.textMuted, "Last Raw Line");
                    if (monoFont_ != nullptr) {
                        ImGui::PushFont(monoFont_, kMonoFontSize);
                    }
                    if (!serialTelemetry.lastRawLine.empty()) {
                        ImGui::PushStyleColor(ImGuiCol_Text, p.text);
                        ImGui::TextWrapped("%s", serialTelemetry.lastRawLine.c_str());
                        ImGui::PopStyleColor();
                    } else {
                        ImGui::PushStyleColor(ImGuiCol_Text, p.textMuted);
                        ImGui::TextWrapped("(none)");
                        ImGui::PopStyleColor();
                    }
                    if (monoFont_ != nullptr) {
                        ImGui::PopFont();
                    }

                    ImGui::Spacing();
                    ImGui::TextColored(p.textMuted, "Last Error");
                    if (!serialTelemetry.lastError.empty()) {
                        ImGui::PushStyleColor(ImGuiCol_Text, p.accentAmber);
                        ImGui::TextWrapped("%s", serialTelemetry.lastError.c_str());
                        ImGui::PopStyleColor();
                    } else {
                        ImGui::PushStyleColor(ImGuiCol_Text, p.textMuted);
                        ImGui::TextWrapped("None");
                        ImGui::PopStyleColor();
                    }

                    if (serialTelemetry.portOpen && !serialConnected && serialTelemetry.lastError.empty()) {
                        ImGui::Spacing();
                        ImGui::PushStyleColor(ImGuiCol_Text, p.textMuted);
                        ImGui::TextWrapped("Port open; waiting for 50 Hz packets...");
                        ImGui::PopStyleColor();
                    }
                    ImGui::Spacing();
                }
            }

            if (visionActive) {
                if (ImGui::CollapsingHeader("VISION UDP", ImGuiTreeNodeFlags_DefaultOpen)) {
                    const ImVec4 statusColor =
                        (visionTelemetry.status == VisionLinkStatus::Connected)
                            ? p.accentGreen
                            : p.accentAmber;
                    DrawKeyValueRow(
                        "Link Status",
                        VisionLinkStatusToString(visionTelemetry.status),
                        p,
                        statusColor);

                    char endpointBuf[64];
                    std::snprintf(
                        endpointBuf,
                        sizeof(endpointBuf),
                        "%s:%u",
                        visionConfig.bindAddress.c_str(),
                        static_cast<unsigned>(visionTelemetry.port));
                    DrawKeyValueRow("Endpoint", endpointBuf, p, p.text, monoFont_);

                    char rateBuf[24];
                    std::snprintf(rateBuf, sizeof(rateBuf), "%.1f Hz", visionTelemetry.packetRateHz);
                    DrawKeyValueRow("Packet Rate", rateBuf, p, p.text, monoFont_);
                    DrawVisionTrackerStatus(
                        "VisionTracker",
                        visionProcess,
                        p,
                        actions.visionRetryTrackerRequested);

                    ImGui::Spacing();
                    DrawTuningSlider(
                        "Deadzone",
                        "##VisionDeadzone",
                        &visionConfig.deadzone,
                        0.00f,
                        0.30f,
                        "%.2f",
                        p);
                    DrawTuningSlider(
                        "Smoothing",
                        "##VisionSmoothing",
                        &visionConfig.smoothing,
                        0.00f,
                        0.95f,
                        "%.2f",
                        p);
                    visionConfig.deadzone = std::clamp(visionConfig.deadzone, 0.0f, 0.30f);
                    visionConfig.smoothing = std::clamp(visionConfig.smoothing, 0.0f, 0.95f);

                    ImGui::Spacing();
                    ImGui::Separator();
                    ImGui::Checkbox("Camera Feed", &cameraFeedVisible_);
                    ImGui::Checkbox("Keyboard Throttle", &visionKeyboardThrottle_);
                    ImGui::Checkbox("Lock Pitch to Keyboard", &visionLockPitchToKeyboard_);
                    ImGui::Spacing();
                }
            }

            if (ImGui::CollapsingHeader("CONTROL STATE", ImGuiTreeNodeFlags_DefaultOpen)) {
                const char* pitchLabel = "Pitch (W/S)";
                const char* rollLabel = "Roll (A/D)";
                const char* yawLabel = "Yaw (Q/E)";
                const char* throttleLabel = "Throttle (Up/Dn, Shift/Ctrl)";
                const char* cameraLabel = "Camera (1/2/3)";

                if (serialActive) {
                    pitchLabel = "Pitch (Serial)";
                    rollLabel = "Roll (Serial)";
                    yawLabel = "Yaw (Serial)";
                    throttleLabel = "Throttle (Serial)";
                    cameraLabel = "Camera (Btn / 1-3)";
                } else if (visionActive) {
                    pitchLabel = visionLockPitchToKeyboard_ ? "Pitch (W/S)" : "Pitch (UDP)";
                    rollLabel = "Roll (UDP)";
                    yawLabel = "Yaw (UDP)";
                    throttleLabel = visionKeyboardThrottle_
                        ? "Throttle (Up/Dn, Shift/Ctrl)"
                        : "Throttle (UDP)";
                }

                DrawBidirectionalMeter(
                    pitchLabel,
                    controlState.pitch,
                    p,
                    monoFont_);
                ImGui::Spacing();
                DrawBidirectionalMeter(
                    rollLabel,
                    controlState.roll,
                    p,
                    monoFont_);
                ImGui::Spacing();
                DrawBidirectionalMeter(
                    yawLabel,
                    controlState.yaw,
                    p,
                    monoFont_);
                ImGui::Spacing();
                DrawUnidirectionalMeter(
                    throttleLabel,
                    controlState.throttle,
                    p.u32Green,
                    p,
                    monoFont_);
                ImGui::Spacing();
                DrawUnidirectionalMeter(
                    "Flaps",
                    controlState.flaps,
                    p.u32Slate,
                    p,
                    monoFont_);
                ImGui::Spacing();
                DrawKeyValueRow(
                    cameraLabel,
                    CameraModeToString(controlState.cameraMode),
                    p,
                    p.accentBlue);
                ImGui::Spacing();
            }

            if (ImGui::CollapsingHeader("TELEMETRY", ImGuiTreeNodeFlags_DefaultOpen)) {
                DrawKeyValueRow(
                    "Flight State",
                    flightState.onGround ? "GROUNDED" : "AIRBORNE",
                    p,
                    flightState.onGround ? p.accentAmber : p.accentGreen);

                char buf[48];
                std::snprintf(
                    buf,
                    sizeof(buf),
                    "%.1f m/s (%.0f kt)",
                    flightState.airspeed,
                    flightState.airspeed * 1.94384f);
                DrawKeyValueRow("Airspeed", buf, p, p.text, monoFont_);

                std::snprintf(buf, sizeof(buf), "%.1f m", flightState.altitude);
                DrawKeyValueRow("Altitude", buf, p, p.text, monoFont_);

                std::snprintf(buf, sizeof(buf), "%+.1f m/s", flightState.verticalSpeed);
                DrawKeyValueRow("Climb Rate", buf, p, p.text, monoFont_);

                std::snprintf(buf, sizeof(buf), "%+.1f deg", flightState.pitchDeg);
                DrawKeyValueRow("Pitch", buf, p, p.text, monoFont_);

                std::snprintf(buf, sizeof(buf), "%+.1f deg", flightState.rollDeg);
                DrawKeyValueRow("Roll", buf, p, p.text, monoFont_);

                std::snprintf(buf, sizeof(buf), "%05.1f deg", flightState.headingDeg);
                DrawKeyValueRow("Heading", buf, p, p.text, monoFont_);

                std::snprintf(
                    buf,
                    sizeof(buf),
                    "%3d%%",
                    static_cast<int>(std::lround(std::clamp(controlState.throttle, 0.0f, 1.0f) * 100.0f)));
                DrawKeyValueRow(
                    "Throttle",
                    buf,
                    p,
                    (controlState.throttle > 0.01f) ? p.accentGreen : p.textMuted,
                    monoFont_);
                ImGui::Spacing();
            }

            if (ImGui::CollapsingHeader("PHYSICS TUNING")) {
                DrawKeyValueRow("Physics Mode", "Kinematic", p, p.text);
                DrawKeyValueRow(
                    "Control Mode",
                    ControlModeToString(controlMode),
                    p,
                    p.accentBlue);
                ImGui::Spacing();

                bool changed = false;
                changed |= DrawTuningSlider(
                    "Min Flight Speed",
                    "##MinFlightSpeed",
                    &aircraftConfig.minFlightSpeed,
                    4.0f,
                    35.0f,
                    "%.1f m/s",
                    p);
                changed |= DrawTuningSlider(
                    "Takeoff Speed",
                    "##TakeoffSpeed",
                    &aircraftConfig.takeoffSpeed,
                    5.0f,
                    40.0f,
                    "%.1f m/s",
                    p);
                changed |= DrawTuningSlider(
                    "Max Speed",
                    "##MaxSpeed",
                    &aircraftConfig.maxSpeed,
                    20.0f,
                    120.0f,
                    "%.1f m/s",
                    p);
                changed |= DrawTuningSlider(
                    "Acceleration",
                    "##Acceleration",
                    &aircraftConfig.acceleration,
                    2.0f,
                    40.0f,
                    "%.1f m/s^2",
                    p);
                changed |= DrawTuningSlider(
                    "Deceleration",
                    "##Deceleration",
                    &aircraftConfig.deceleration,
                    2.0f,
                    30.0f,
                    "%.1f m/s^2",
                    p);
                changed |= DrawTuningSlider(
                    "Pitch Rate",
                    "##PitchRate",
                    &aircraftConfig.pitchRate,
                    0.30f,
                    3.50f,
                    "%.2f rad/s",
                    p);
                changed |= DrawTuningSlider(
                    "Roll Rate",
                    "##RollRate",
                    &aircraftConfig.rollRate,
                    0.50f,
                    5.00f,
                    "%.2f rad/s",
                    p);
                changed |= DrawTuningSlider(
                    "Yaw Rate",
                    "##YawRate",
                    &aircraftConfig.yawRate,
                    0.20f,
                    2.50f,
                    "%.2f rad/s",
                    p);
                changed |= DrawTuningSlider(
                    "Bank Turn Gain",
                    "##BankTurnGain",
                    &aircraftConfig.turnRateFromBank,
                    0.00f,
                    3.00f,
                    "%.2f",
                    p);
                changed |= DrawTuningSlider(
                    "Max Pitch Angle",
                    "##MaxPitchAngle",
                    &aircraftConfig.maxPitchAngleDeg,
                    10.0f,
                    65.0f,
                    "%.1f deg",
                    p);
                changed |= DrawTuningSlider(
                    "Max Roll Angle",
                    "##MaxRollAngle",
                    &aircraftConfig.maxRollAngleDeg,
                    15.0f,
                    80.0f,
                    "%.1f deg",
                    p);
                changed |= DrawTuningSlider(
                    "Attitude Stiffness",
                    "##AttitudeStiffness",
                    &aircraftConfig.attitudeStiffness,
                    1.5f,
                    12.0f,
                    "%.1f",
                    p);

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
                    p,
                    paused_ ? p.accentAmber : p.accentGreen);
                DrawKeyValueRow("Input Source", InputSourceToString(inputSource_), p, p.text);
                DrawKeyValueRow("Control Mode", ControlModeToString(controlMode), p, p.text);
                DrawKeyValueRow("Theme", darkMode_ ? "Dark" : "Light", p, p.text);

                const ViewportBounds vp = GetViewportBounds(screenWidth, screenHeight);
                char vpBuf[32];
                std::snprintf(vpBuf, sizeof(vpBuf), "%dx%d", vp.width, vp.height);
                DrawKeyValueRow("Viewport", vpBuf, p, p.text, monoFont_);

                char fpsBuf[24];
                std::snprintf(fpsBuf, sizeof(fpsBuf), "%d FPS", fps);
                DrawKeyValueRow("Frame Rate", fpsBuf, p, p.text, monoFont_);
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

bool GcsLayout::IsCameraFeedVisible() const noexcept {
    return cameraFeedVisible_;
}

bool GcsLayout::IsDarkMode() const noexcept {
    return darkMode_;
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

ImFont* GcsLayout::GetMonoFont() const noexcept {
    return monoFont_;
}

}  // namespace airframe
