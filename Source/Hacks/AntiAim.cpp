#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>

#include "AntiAim.h"
#include "../Helpers.h"
#include "../Memory.h"
#include <CSGO/Engine.h>
#include <CSGO/Entity.h>
#include <CSGO/EntityList.h>
#include <CSGO/LocalPlayer.h>
#include <CSGO/UserCmd.h>
#include <imgui/imgui.h>
#include "../RiceTheme.h"
#include "Misc.h"
#include <Interfaces/ClientInterfaces.h>
#include <Interfaces/EngineInterfaces.h>

bool AntiAim::run(const ClientInterfaces& clientInterfaces, const EngineInterfaces& engineInterfaces, const Memory& memory, csgo::UserCmd* cmd, bool aimAdjusted) noexcept
{
    if (!enabled)
        return false;

    // never fake the angles on a tick where a shot may go out or the aimbot already worked on them
    if (aimAdjusted || cmd->buttons & csgo::UserCmd::IN_ATTACK)
        return false;

    if (!localPlayer || !localPlayer.get().isAlive())
        return false;

    jitterToggle = !jitterToggle;

    const int pitchMode = spinbot ? PITCH_DOWN : pitch;
    if (pitchMode == PITCH_DOWN)
        cmd->viewangles.x = 89.0f;
    else if (pitchMode == PITCH_UP)
        cmd->viewangles.x = -89.0f;
    else if (pitchMode == PITCH_JITTER)
        cmd->viewangles.x = jitterToggle ? 89.0f : -89.0f;
    else
        cmd->viewangles.x = std::clamp(cmd->viewangles.x, -89.0f, 89.0f);

    const int yawMode = spinbot ? YAW_SPIN : yaw;
    const float realYaw = cmd->viewangles.y;

    switch (yawMode) {
    case YAW_BACKWARD:
        cmd->viewangles.y = realYaw + 180.0f;
        break;
    case YAW_SIDEWAYS:
        cmd->viewangles.y = realYaw + (jitterToggle ? 90.0f : -90.0f);
        break;
    case YAW_JITTER:
        cmd->viewangles.y = realYaw + (jitterToggle ? yawOffset : -yawOffset);
        break;
    case YAW_SPIN:
        spinAngle += spinSpeed;
        if (spinAngle >= 360.0f || spinAngle <= -360.0f)
            spinAngle = std::fmod(spinAngle, 360.0f);
        cmd->viewangles.y = realYaw + spinAngle;
        break;
    case YAW_AT_TARGET: {
        const auto eyePos = localPlayer.get().getEyePosition();
        float bestDist = std::numeric_limits<float>::max();
        csgo::Vector bestPos{};

        for (int i = 1; i <= engineInterfaces.getEngine().getMaxClients(); ++i) {
            const auto entity = csgo::Entity::from(retSpoofGadgets->client, clientInterfaces.getEntityList().getEntity(i));
            if (entity.getPOD() == nullptr || entity.getPOD() == localPlayer.get().getPOD() || entity.getNetworkable().isDormant() || !entity.isAlive() || !entity.isOtherEnemy(memory, localPlayer.get()))
                continue;

            const auto bonePos = entity.getBonePosition(8);
            if (!bonePos.notNull())
                continue;

            const float dist = (bonePos - eyePos).squareLength();
            if (dist < bestDist) {
                bestDist = dist;
                bestPos = bonePos;
            }
        }

        if (bestPos.notNull())
            cmd->viewangles.y = (bestPos - eyePos).toAngle().y;
        break;
    }
    case YAW_STATIC:
        cmd->viewangles.y = realYaw + yawOffset;
        break;
    }

    cmd->viewangles.normalize();

    visualFakePitch = cmd->viewangles.x;
    visualFakeYaw = cmd->viewangles.y;
    visualRealYaw = realYaw;
    visualValid = true;
    return true;
}

csgo::Vector AntiAim::getLastFakeAngles() const noexcept
{
    return csgo::Vector{ visualFakePitch, visualFakeYaw, 0.0f };
}

void AntiAim::drawVisuals(ImDrawList* drawList, const ClientInterfaces& clientInterfaces, const EngineInterfaces& engineInterfaces, const Memory& memory) noexcept
{
    if (!showDirection || !enabled || !visualValid || !drawList)
        return;
    if (!localPlayer || !localPlayer.get().isAlive() || !engineInterfaces.getEngine().isInGame())
        return;

    const auto origin = localPlayer.get().origin();
    const csgo::Vector head{ origin.x, origin.y, origin.z + 68.0f };

    const auto dirFromYaw = [](float yawDeg, float dist) noexcept {
        const float rad = yawDeg * 3.14159265f / 180.0f;
        return csgo::Vector{ std::cos(rad) * dist, std::sin(rad) * dist, 0.0f };
    };

    ImVec2 headScreen, fakeScreen, realScreen;
    if (!Helpers::worldToScreen(head, headScreen))
        return;

    const bool haveFake = Helpers::worldToScreen(head + dirFromYaw(visualFakeYaw, 42.0f), fakeScreen);
    const bool haveReal = Helpers::worldToScreen(head + dirFromYaw(visualRealYaw, 60.0f), realScreen);

    const ImU32 fakeColor = IM_COL32(245, 245, 245, 235);
    const ImU32 fakeGlow = IM_COL32(255, 255, 255, 45);
    const ImU32 realColor = IM_COL32(140, 140, 140, 200);

    // small anchor dot at the head instead of lines floating mid-air
    drawList->AddCircleFilled(headScreen, 2.5f, IM_COL32(255, 255, 255, 220), 12);
    if (haveReal) {
        drawList->AddLine(headScreen, realScreen, realColor, 1.5f);
        drawList->AddCircleFilled(realScreen, 2.5f, realColor, 10);
    }
    if (haveFake) {
        drawList->AddLine(headScreen, fakeScreen, fakeGlow, 5.0f); // soft glow under the fake yaw arrow
        drawList->AddLine(headScreen, fakeScreen, fakeColor, 2.2f);
        drawList->AddCircleFilled(fakeScreen, 3.5f, fakeColor, 12);
    }

    float diff = std::fmod(visualFakeYaw - visualRealYaw + 540.0f, 360.0f) - 180.0f;
    char buffer[64];
    std::snprintf(buffer, sizeof(buffer), "AA %+.0f", diff);
    const ImVec2 textSize = ImGui::CalcTextSize(buffer);
    drawList->AddText(ImVec2{ fakeScreen.x - textSize.x * 0.5f, fakeScreen.y + 6.0f }, fakeColor, buffer);
    drawList->AddText(ImVec2{ headScreen.x - textSize.x * 0.5f, headScreen.y - textSize.y - 6.0f }, IM_COL32(163, 163, 163, 220), "REAL");
}

void AntiAim::menuBarItem() noexcept
{
    if (ImGui::MenuItem("Anti-aim")) {
        aaWindowOpen = true;
        ImGui::SetWindowFocus("Anti-aim");
        ImGui::SetWindowPos("Anti-aim", { 100.0f, 100.0f });
    }
}

void AntiAim::tabItem(Misc& misc) noexcept
{
    if (ImGui::BeginTabItem("Anti-aim")) {
        drawGUI(true, misc);
        ImGui::EndTabItem();
    }
}

void AntiAim::drawGUI(bool contentOnly, Misc& misc) noexcept
{
    if (!contentOnly) {
        if (!aaWindowOpen)
            return;
        ImGui::SetNextWindowSize({ 720.0f, 0.0f });
        ImGui::Begin("Anti-aim", &aaWindowOpen, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    }
    rice::beginColumns();

    rice::beginGroup("Anti-aim", 0);
    rice::toggle("Enabled", &enabled);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Fake view angles so enemies see the wrong aim direction.\nShots are never faked: the real angles are kept while firing.");
    rice::row("Pitch");
    ImGui::Combo("##Pitch", &pitch, "Off\0Down\0Up\0Jitter\0");
    rice::row("Yaw");
    ImGui::Combo("##Yaw", &yaw, "Backward\0Sideways\0Jitter\0Spin\0At target\0Static\0");
    rice::row("Yaw offset");
    ImGui::SliderFloat("##Yaw offset", &yawOffset, -180.0f, 180.0f, "%.0f deg");
    ImGui::TextDisabled("Angles stay real while you hold fire.");
    rice::endGroup();

    rice::beginGroup("Spin", 0);
    rice::toggle("Spinbot", &spinbot);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Forces Pitch = Down and Yaw = Spin.");
    rice::row("Spin speed");
    ImGui::SliderFloat("##Spin speed", &spinSpeed, -90.0f, 90.0f, "%.0f deg/tick");
    ImGui::TextDisabled("Spinbot overrides pitch/yaw.");
    rice::endGroup();

    misc.drawFakeLagGUI();

    rice::beginGroup("Indicators", 1);
    rice::toggle("Show direction", &showDirection);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Draws your fake aim direction (white) and real view direction (grey) around your player.");
    rice::endGroup();

    rice::endColumns();

    if (!contentOnly)
        ImGui::End();
}
