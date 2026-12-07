#include "ui/FlightHud.h"

#include "imgui.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace airframe {

namespace {

constexpr float kDegToRad = 0.01745329251994329577f;

constexpr ImU32 kColHudWhite = IM_COL32(236, 240, 244, 240);
constexpr ImU32 kColHudGreen = IM_COL32(78, 168, 108, 235);
constexpr ImU32 kColHudBacking = IM_COL32(24, 26, 31, 165);
constexpr ImU32 kColHudBoxBg = IM_COL32(24, 26, 31, 210);
constexpr ImU32 kColHudBoxBorder = IM_COL32(78, 168, 108, 220);

void DrawVectorLine(ImDrawList* drawList,
                    ImVec2 a,
                    ImVec2 b,
                    ImU32 color,
                    float thickness = 1.35f) {
    drawList->AddLine(
        ImVec2(a.x + 1.0f, a.y + 1.0f),
        ImVec2(b.x + 1.0f, b.y + 1.0f),
        kColHudBacking,
        thickness);
    drawList->AddLine(a, b, color, thickness);
}

void DrawHudText(ImDrawList* drawList, ImVec2 pos, ImU32 color, const char* text) {
    drawList->AddText(ImVec2(pos.x + 1.0f, pos.y + 1.0f), kColHudBacking, text);
    drawList->AddText(pos, color, text);
}

ImVec2 RotateAround(float cx, float cy, float lx, float ly, float cosT, float sinT) noexcept {
    return ImVec2(cx + lx * cosT - ly * sinT, cy + lx * sinT + ly * cosT);
}

float WrapHeading360(float deg) noexcept {
    float wrapped = std::fmod(deg, 360.0f);
    if (wrapped < 0.0f) {
        wrapped += 360.0f;
    }
    return wrapped;
}

void DrawPitchLadder(ImDrawList* drawList,
                     float cx,
                     float cy,
                     float apertureRadius,
                     float pitchDeg,
                     float rollDeg) {
    const ImVec2 clipMin(cx - apertureRadius, cy - apertureRadius);
    const ImVec2 clipMax(cx + apertureRadius, cy + apertureRadius);
    drawList->PushClipRect(clipMin, clipMax, true);

    const float theta = -rollDeg * kDegToRad;
    const float cosT = std::cos(theta);
    const float sinT = std::sin(theta);

    constexpr float kPxPerDeg = 4.5f;

    // Artificial horizon line (0 deg) split around center boresight
    {
        const float localY = pitchDeg * kPxPerDeg;
        if (std::fabs(localY) <= apertureRadius + 30.0f) {
            constexpr float kHorizonOuter = 112.0f;
            constexpr float kHorizonInner = 22.0f;

            const ImVec2 l0 = RotateAround(cx, cy, -kHorizonOuter, localY, cosT, sinT);
            const ImVec2 l1 = RotateAround(cx, cy, -kHorizonInner, localY, cosT, sinT);
            const ImVec2 r0 = RotateAround(cx, cy, kHorizonInner, localY, cosT, sinT);
            const ImVec2 r1 = RotateAround(cx, cy, kHorizonOuter, localY, cosT, sinT);

            DrawVectorLine(drawList, l0, l1, kColHudGreen, 1.5f);
            DrawVectorLine(drawList, r0, r1, kColHudGreen, 1.5f);
        }
    }

    // Pitch rungs at 10-degree steps from -80 to +80
    for (int deg = -80; deg <= 80; deg += 10) {
        if (deg == 0) {
            continue;
        }
        const float localY = (pitchDeg - static_cast<float>(deg)) * kPxPerDeg;
        if (std::fabs(localY) > apertureRadius + 24.0f) {
            continue;
        }

        const bool positive = (deg > 0);
        const float rungInner = 24.0f;
        const float rungOuter = (deg % 20 == 0) ? 62.0f : 52.0f;
        const float tipLen = 6.0f;
        const float tipDir = positive ? 1.0f : -1.0f;  // Tips point toward horizon
        const ImU32 rungColor = positive ? kColHudWhite : kColHudGreen;

        for (float side : {-1.0f, 1.0f}) {
            const float xIn = side * rungInner;
            const float xOut = side * rungOuter;

            if (positive) {
                const ImVec2 p0 = RotateAround(cx, cy, xIn, localY, cosT, sinT);
                const ImVec2 p1 = RotateAround(cx, cy, xOut, localY, cosT, sinT);
                DrawVectorLine(drawList, p0, p1, rungColor, 1.3f);
            } else {
                const float xMidA = side * (rungInner + (rungOuter - rungInner) * 0.42f);
                const float xMidB = side * (rungInner + (rungOuter - rungInner) * 0.58f);
                DrawVectorLine(
                    drawList,
                    RotateAround(cx, cy, xIn, localY, cosT, sinT),
                    RotateAround(cx, cy, xMidA, localY, cosT, sinT),
                    rungColor,
                    1.3f);
                DrawVectorLine(
                    drawList,
                    RotateAround(cx, cy, xMidB, localY, cosT, sinT),
                    RotateAround(cx, cy, xOut, localY, cosT, sinT),
                    rungColor,
                    1.3f);
            }

            const ImVec2 tip0 = RotateAround(cx, cy, xOut, localY, cosT, sinT);
            const ImVec2 tip1 = RotateAround(cx, cy, xOut, localY + tipDir * tipLen, cosT, sinT);
            DrawVectorLine(drawList, tip0, tip1, rungColor, 1.3f);
        }

        char labelBuf[16];
        std::snprintf(labelBuf, sizeof(labelBuf), "%+d", deg);
        const ImVec2 textSize = ImGui::CalcTextSize(labelBuf);
        const ImVec2 leftCenter = RotateAround(cx, cy, -(rungOuter + 16.0f), localY, cosT, sinT);
        const ImVec2 rightCenter = RotateAround(cx, cy, (rungOuter + 16.0f), localY, cosT, sinT);

        DrawHudText(
            drawList,
            ImVec2(leftCenter.x - textSize.x * 0.5f, leftCenter.y - textSize.y * 0.5f),
            rungColor,
            labelBuf);
        DrawHudText(
            drawList,
            ImVec2(rightCenter.x - textSize.x * 0.5f, rightCenter.y - textSize.y * 0.5f),
            rungColor,
            labelBuf);
    }

    drawList->PopClipRect();

    // Compact bank scale arc above ladder
    const float arcRadius = std::clamp(apertureRadius - 6.0f, 82.0f, 138.0f);
    constexpr int kBankTicks[] = {-45, -30, -20, -10, 0, 10, 20, 30, 45};
    for (int bankDeg : kBankTicks) {
        const float a = static_cast<float>(bankDeg) * kDegToRad;
        const float tickLen = (bankDeg == 0 || std::abs(bankDeg) == 30) ? 7.0f : 4.5f;
        const float sx = std::sin(a);
        const float cyOff = -std::cos(a);
        const ImVec2 pInner(cx + sx * arcRadius, cy + cyOff * arcRadius);
        const ImVec2 pOuter(cx + sx * (arcRadius + tickLen), cy + cyOff * (arcRadius + tickLen));
        DrawVectorLine(
            drawList,
            pInner,
            pOuter,
            (bankDeg == 0) ? kColHudGreen : kColHudWhite,
            1.2f);
    }

    // Moving roll pointer triangle along bank arc
    const float clampedRoll = std::clamp(rollDeg, -45.0f, 45.0f) * kDegToRad;
    const ImVec2 rollApex = RotateAround(cx, cy, 0.0f, -(arcRadius - 2.0f), std::cos(clampedRoll), std::sin(clampedRoll));
    const ImVec2 rollLeft = RotateAround(cx, cy, -4.5f, -(arcRadius - 9.0f), std::cos(clampedRoll), std::sin(clampedRoll));
    const ImVec2 rollRight = RotateAround(cx, cy, 4.5f, -(arcRadius - 9.0f), std::cos(clampedRoll), std::sin(clampedRoll));
    drawList->AddTriangleFilled(rollApex, rollLeft, rollRight, kColHudGreen);

    // Fixed center aircraft waterline / boresight symbol
    DrawVectorLine(drawList, ImVec2(cx - 16.0f, cy), ImVec2(cx - 6.0f, cy), kColHudWhite, 1.6f);
    DrawVectorLine(drawList, ImVec2(cx - 6.0f, cy), ImVec2(cx, cy + 5.0f), kColHudWhite, 1.6f);
    DrawVectorLine(drawList, ImVec2(cx, cy + 5.0f), ImVec2(cx + 6.0f, cy), kColHudWhite, 1.6f);
    DrawVectorLine(drawList, ImVec2(cx + 6.0f, cy), ImVec2(cx + 16.0f, cy), kColHudWhite, 1.6f);
    drawList->AddCircleFilled(ImVec2(cx, cy), 1.6f, kColHudGreen);
}

void DrawAirspeedTape(ImDrawList* drawList,
                      float spineX,
                      float cy,
                      float tapeHeight,
                      float airspeed,
                      float throttle) {
    const float halfH = tapeHeight * 0.5f;
    const float topY = cy - halfH;
    const float bottomY = cy + halfH;

    DrawHudText(drawList, ImVec2(spineX - 52.0f, topY - 18.0f), kColHudGreen, "SPD m/s");
    DrawVectorLine(drawList, ImVec2(spineX, topY), ImVec2(spineX, bottomY), kColHudGreen, 1.3f);

    drawList->PushClipRect(
        ImVec2(spineX - 66.0f, topY),
        ImVec2(spineX + 6.0f, bottomY),
        true);

    constexpr float kPxPerUnit = 7.5f;
    constexpr int kMinorStep = 2;
    constexpr int kMajorStep = 10;

    const float clampedSpeed = std::max(0.0f, airspeed);
    const float visibleRange = halfH / kPxPerUnit;
    const int minTick = std::max(0, static_cast<int>(std::floor((clampedSpeed - visibleRange) / kMinorStep)) * kMinorStep);
    const int maxTick = static_cast<int>(std::ceil((clampedSpeed + visibleRange) / kMinorStep)) * kMinorStep;

    for (int v = minTick; v <= maxTick; v += kMinorStep) {
        const float y = cy - (static_cast<float>(v) - clampedSpeed) * kPxPerUnit;
        const bool isMajor = (v % kMajorStep) == 0;
        const float tickLen = isMajor ? 10.0f : 5.0f;

        DrawVectorLine(
            drawList,
            ImVec2(spineX - tickLen, y),
            ImVec2(spineX, y),
            isMajor ? kColHudWhite : kColHudGreen,
            1.2f);

        if (isMajor) {
            char buf[16];
            std::snprintf(buf, sizeof(buf), "%d", v);
            const ImVec2 ts = ImGui::CalcTextSize(buf);
            DrawHudText(
                drawList,
                ImVec2(spineX - tickLen - 4.0f - ts.x, y - ts.y * 0.5f),
                kColHudWhite,
                buf);
        }
    }

    drawList->PopClipRect();

    // Fixed readout callout box with pointer chevron
    const ImVec2 boxMin(spineX - 60.0f, cy - 11.0f);
    const ImVec2 boxMax(spineX - 6.0f, cy + 11.0f);
    drawList->AddRectFilled(boxMin, boxMax, kColHudBoxBg);
    drawList->AddRect(boxMin, boxMax, kColHudBoxBorder, 0.0f, 0, 1.0f);
    DrawVectorLine(drawList, ImVec2(boxMax.x, cy - 4.0f), ImVec2(spineX - 1.0f, cy), kColHudBoxBorder, 1.2f);
    DrawVectorLine(drawList, ImVec2(spineX - 1.0f, cy), ImVec2(boxMax.x, cy + 4.0f), kColHudBoxBorder, 1.2f);

    char spdBuf[16];
    std::snprintf(spdBuf, sizeof(spdBuf), "%4.1f", clampedSpeed);
    const ImVec2 spdSize = ImGui::CalcTextSize(spdBuf);
    DrawHudText(
        drawList,
        ImVec2(boxMax.x - 5.0f - spdSize.x, cy - spdSize.y * 0.5f),
        kColHudWhite,
        spdBuf);

    char thrBuf[24];
    std::snprintf(thrBuf, sizeof(thrBuf), "THR %3d%%", static_cast<int>(std::lround(std::clamp(throttle, 0.0f, 1.0f) * 100.0f)));
    DrawHudText(drawList, ImVec2(spineX - 58.0f, bottomY + 6.0f), kColHudGreen, thrBuf);
}

void DrawAltitudeTape(ImDrawList* drawList,
                      float spineX,
                      float cy,
                      float tapeHeight,
                      float altitude,
                      float verticalSpeed) {
    const float halfH = tapeHeight * 0.5f;
    const float topY = cy - halfH;
    const float bottomY = cy + halfH;

    DrawHudText(drawList, ImVec2(spineX + 4.0f, topY - 18.0f), kColHudGreen, "ALT m");
    DrawVectorLine(drawList, ImVec2(spineX, topY), ImVec2(spineX, bottomY), kColHudGreen, 1.3f);

    drawList->PushClipRect(
        ImVec2(spineX - 6.0f, topY),
        ImVec2(spineX + 74.0f, bottomY),
        true);

    constexpr float kPxPerUnit = 2.6f;
    constexpr int kMinorStep = 5;
    constexpr int kMajorStep = 20;

    const float clampedAlt = std::max(0.0f, altitude);
    const float visibleRange = halfH / kPxPerUnit;
    const int minTick = std::max(0, static_cast<int>(std::floor((clampedAlt - visibleRange) / kMinorStep)) * kMinorStep);
    const int maxTick = static_cast<int>(std::ceil((clampedAlt + visibleRange) / kMinorStep)) * kMinorStep;

    for (int alt = minTick; alt <= maxTick; alt += kMinorStep) {
        const float y = cy - (static_cast<float>(alt) - clampedAlt) * kPxPerUnit;
        const bool isMajor = (alt % kMajorStep) == 0;
        const float tickLen = isMajor ? 10.0f : 5.0f;

        DrawVectorLine(
            drawList,
            ImVec2(spineX, y),
            ImVec2(spineX + tickLen, y),
            isMajor ? kColHudWhite : kColHudGreen,
            1.2f);

        if (isMajor) {
            char buf[16];
            std::snprintf(buf, sizeof(buf), "%d", alt);
            const ImVec2 ts = ImGui::CalcTextSize(buf);
            DrawHudText(
                drawList,
                ImVec2(spineX + tickLen + 4.0f, y - ts.y * 0.5f),
                kColHudWhite,
                buf);
        }
    }

    drawList->PopClipRect();

    // Fixed readout callout box with pointer chevron
    const ImVec2 boxMin(spineX + 6.0f, cy - 11.0f);
    const ImVec2 boxMax(spineX + 64.0f, cy + 11.0f);
    drawList->AddRectFilled(boxMin, boxMax, kColHudBoxBg);
    drawList->AddRect(boxMin, boxMax, kColHudBoxBorder, 0.0f, 0, 1.0f);
    DrawVectorLine(drawList, ImVec2(boxMin.x, cy - 4.0f), ImVec2(spineX + 1.0f, cy), kColHudBoxBorder, 1.2f);
    DrawVectorLine(drawList, ImVec2(spineX + 1.0f, cy), ImVec2(boxMin.x, cy + 4.0f), kColHudBoxBorder, 1.2f);

    char altBuf[16];
    std::snprintf(altBuf, sizeof(altBuf), "%.0f", clampedAlt);
    const ImVec2 altSize = ImGui::CalcTextSize(altBuf);
    DrawHudText(
        drawList,
        ImVec2(boxMin.x + 6.0f, cy - altSize.y * 0.5f),
        kColHudWhite,
        altBuf);

    char vsBuf[24];
    std::snprintf(vsBuf, sizeof(vsBuf), "VS %+.1f", verticalSpeed);
    DrawHudText(drawList, ImVec2(spineX + 4.0f, bottomY + 6.0f), kColHudGreen, vsBuf);
}

void DrawHeadingStrip(ImDrawList* drawList,
                      float cx,
                      float topY,
                      float stripWidth,
                      float headingDeg) {
    const float heading = WrapHeading360(headingDeg);
    const float halfW = stripWidth * 0.5f;
    const float baseLineY = topY + 34.0f;

    // Digital heading box above lubber mark
    const ImVec2 boxMin(cx - 22.0f, topY);
    const ImVec2 boxMax(cx + 22.0f, topY + 18.0f);
    drawList->AddRectFilled(boxMin, boxMax, kColHudBoxBg);
    drawList->AddRect(boxMin, boxMax, kColHudBoxBorder, 0.0f, 0, 1.0f);

    const int hdgInt = static_cast<int>(std::lround(heading)) % 360;
    char hdgBuf[12];
    std::snprintf(hdgBuf, sizeof(hdgBuf), "%03d", hdgInt);
    const ImVec2 hdgSize = ImGui::CalcTextSize(hdgBuf);
    DrawHudText(
        drawList,
        ImVec2(cx - hdgSize.x * 0.5f, boxMin.y + (18.0f - hdgSize.y) * 0.5f),
        kColHudWhite,
        hdgBuf);

    // Center lubber tick
    DrawVectorLine(drawList, ImVec2(cx, boxMax.y), ImVec2(cx, baseLineY + 3.0f), kColHudGreen, 1.4f);

    drawList->PushClipRect(
        ImVec2(cx - halfW, topY + 18.0f),
        ImVec2(cx + halfW, baseLineY + 6.0f),
        true);

    DrawVectorLine(
        drawList,
        ImVec2(cx - halfW, baseLineY),
        ImVec2(cx + halfW, baseLineY),
        kColHudGreen,
        1.2f);

    constexpr float kPxPerDeg = 3.2f;
    for (int deg = 0; deg < 360; deg += 5) {
        float delta = static_cast<float>(deg) - heading;
        while (delta < -180.0f) {
            delta += 360.0f;
        }
        while (delta >= 180.0f) {
            delta -= 360.0f;
        }

        const float x = cx + delta * kPxPerDeg;
        if (x < cx - halfW - 16.0f || x > cx + halfW + 16.0f) {
            continue;
        }

        const bool isMajor = (deg % 30) == 0;
        const bool isMedium = (deg % 10) == 0;
        const float tickH = isMajor ? 8.0f : (isMedium ? 5.5f : 3.5f);

        DrawVectorLine(
            drawList,
            ImVec2(x, baseLineY - tickH),
            ImVec2(x, baseLineY),
            isMajor ? kColHudWhite : kColHudGreen,
            1.2f);

        if (isMajor) {
            char labelBuf[8];
            if (deg == 0) {
                std::snprintf(labelBuf, sizeof(labelBuf), "N");
            } else if (deg == 90) {
                std::snprintf(labelBuf, sizeof(labelBuf), "E");
            } else if (deg == 180) {
                std::snprintf(labelBuf, sizeof(labelBuf), "S");
            } else if (deg == 270) {
                std::snprintf(labelBuf, sizeof(labelBuf), "W");
            } else {
                std::snprintf(labelBuf, sizeof(labelBuf), "%02d", deg / 10);
            }

            const ImVec2 ls = ImGui::CalcTextSize(labelBuf);
            DrawHudText(
                drawList,
                ImVec2(x - ls.x * 0.5f, baseLineY - tickH - ls.y - 1.0f),
                kColHudWhite,
                labelBuf);
        }
    }

    drawList->PopClipRect();
}

}  // namespace

void FlightHud::Draw(const ViewportBounds& viewport,
                     const FlightState& flightState,
                     const ControlState& controlState,
                     ImFont* monoFont) const {
    if (viewport.width < 320 || viewport.height < 220) {
        return;
    }

    constexpr ImGuiWindowFlags kHudOverlayFlags =
        ImGuiWindowFlags_NoDecoration |
        ImGuiWindowFlags_NoBackground |
        ImGuiWindowFlags_NoInputs |
        ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoBringToFrontOnFocus |
        ImGuiWindowFlags_NoFocusOnAppearing;

    const float vpX = static_cast<float>(viewport.x);
    const float vpY = static_cast<float>(viewport.y);
    const float vpW = static_cast<float>(viewport.width);
    const float vpH = static_cast<float>(viewport.height);

    ImGui::SetNextWindowPos(ImVec2(vpX, vpY), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(vpW, vpH), ImGuiCond_Always);

    if (monoFont != nullptr) {
        ImGui::PushFont(monoFont, 13.5f);
    }

    if (ImGui::Begin("##FlightHudOverlay", nullptr, kHudOverlayFlags)) {
        ImDrawList* drawList = ImGui::GetWindowDrawList();

        const float cx = vpX + vpW * 0.5f;
        const float cy = vpY + vpH * 0.5f + 10.0f;
        const float apertureRadius = std::clamp(std::min(vpW, vpH) * 0.24f, 88.0f, 180.0f);
        const float tapeOffsetX = std::clamp(vpW * 0.26f, 145.0f, 270.0f);
        const float tapeHeight = std::clamp(vpH * 0.44f, 150.0f, 320.0f);
        const float stripWidth = std::clamp(vpW * 0.34f, 210.0f, 340.0f);

        DrawHeadingStrip(drawList, cx, vpY + 8.0f, stripWidth, flightState.headingDeg);
        DrawPitchLadder(
            drawList,
            cx,
            cy,
            apertureRadius,
            flightState.pitchDeg,
            flightState.rollDeg);
        DrawAirspeedTape(
            drawList,
            cx - tapeOffsetX,
            cy,
            tapeHeight,
            flightState.airspeed,
            controlState.throttle);
        DrawAltitudeTape(
            drawList,
            cx + tapeOffsetX,
            cy,
            tapeHeight,
            flightState.altitude,
            flightState.verticalSpeed);
    }
    ImGui::End();

    if (monoFont != nullptr) {
        ImGui::PopFont();
    }
}

}  // namespace airframe
