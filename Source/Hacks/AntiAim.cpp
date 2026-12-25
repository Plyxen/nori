#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>

#include "Aimbot.h"
#include "AntiAim.h"
#include "../Helpers.h"
#include "../Memory.h"
#include <CSGO/Engine.h>
#include <CSGO/EngineTrace.h>
#include <CSGO/Entity.h>
#include <CSGO/EntityList.h>
#include <CSGO/GlobalVars.h>
#include <CSGO/LocalPlayer.h>
#include <CSGO/NetworkChannel.h>
#include <CSGO/UserCmd.h>
#include <CSGO/WeaponData.h>
#include <CSGO/WeaponId.h>
#include <imgui/imgui.h>
#include "../imguiCustom.h"
#include "../RiceTheme.h"
#include "Misc.h"
#include <Interfaces/ClientInterfaces.h>
#include <Interfaces/EngineInterfaces.h>

static csgo::Vector yawDirection(float yaw) noexcept
{
    return csgo::Vector::fromAngle({ 0.0f, yaw, 0.0f });
}

// the enemy closest to the crosshair. With two of them about as close, it stays with the same one, as every change
// turns our whole body.
csgo::EntityPOD* AntiAim::findTarget(const ClientInterfaces& clientInterfaces, const EngineInterfaces& engineInterfaces, const Memory& memory, const csgo::Vector& viewAngles) noexcept
{
    const auto eyePosition = localPlayer.get().getEyePosition();
    float bestFov = std::numeric_limits<float>::max();
    csgo::EntityPOD* target = nullptr;
    int index = 0;

    for (int i = 1; i <= engineInterfaces.getEngine().getMaxClients(); ++i) {
        const auto entity = csgo::Entity::from(retSpoofGadgets->client, clientInterfaces.getEntityList().getEntity(i));
        if (entity.getPOD() == nullptr || entity.getPOD() == localPlayer.get().getPOD() || entity.getNetworkable().isDormant() || !entity.isAlive() || !entity.isOtherEnemy(memory, localPlayer.get()))
            continue;

        const auto angle = Aimbot::calculateRelativeAngle(eyePosition, entity.getAbsOrigin(), { 0.0f, viewAngles.y, 0.0f });
        constexpr float stay = 5.0f; // degrees
        if (const float fov = std::abs(angle.y) - (i == lastTarget ? stay : 0.0f); fov < bestFov) {
            bestFov = fov;
            target = entity.getPOD();
            index = i;
        }
    }
    lastTarget = index;
    return target;
}

// Can the target see the head if the body faces this way?
static bool headExposed(const csgo::EngineTrace& engineTrace, const csgo::Entity& target, float bodyYaw, float distance) noexcept
{
    const auto head = localPlayer.get().getEyePosition() + yawDirection(bodyYaw) * distance;
    csgo::Trace trace;
    engineTrace.traceRay({ target.getAbsOrigin() + csgo::Vector{ 0.0f, 0.0f, 64.0f }, head }, 0x4600400B, target.getPOD(), trace);
    return trace.fraction >= 0.97f || trace.entity == localPlayer.get().getPOD();
}

// Somebody who missed tries the other side next, and somebody who hit stays on this one. Either way it is better
// to be on the other side for the next bullet.
void AntiAim::watchShots(const ClientInterfaces& clientInterfaces, const EngineInterfaces& engineInterfaces, const Memory& memory) noexcept
{
    const auto player = localPlayer.get();
    const auto body = player.getAbsOrigin() + csgo::Vector{ 0.0f, 0.0f, 45.0f };

    for (int i = 1; i <= engineInterfaces.getEngine().getMaxClients() && i < static_cast<int>(seenWeapons.size()); ++i) {
        const auto entity = csgo::Entity::from(retSpoofGadgets->client, clientInterfaces.getEntityList().getEntity(i));
        if (entity.getPOD() == nullptr || entity.getPOD() == player.getPOD() || entity.getNetworkable().isDormant() || !entity.isAlive() || !entity.isOtherEnemy(memory, player)) {
            seenWeapons[i] = { };
            continue;
        }

        const auto weapon = csgo::Entity::from(retSpoofGadgets->client, entity.getActiveWeapon());
        if (weapon.getPOD() == nullptr || !weapon.isGun()) {
            seenWeapons[i] = { };
            continue;
        }

        const SeenWeapon before = seenWeapons[i];
        seenWeapons[i] = { weapon.getPOD(), weapon.lastShotTime() };
        if (before.weapon != weapon.getPOD() || seenWeapons[i].lastShotTime <= before.lastShotTime)
            continue;

        // did the bullet come close?
        const auto toBody = body - entity.getEyePosition();
        const auto direction = csgo::Vector::fromAngle(entity.eyeAngles());
        const float along = toBody.dotProduct(direction);
        if (along > 0.0f && (toBody - direction * along).length() < 60.0f)
            sideSwitched = !sideSwitched;
    }
}

int AntiAim::chooseSide(const EngineInterfaces& engineInterfaces, csgo::EntityPOD* target, float fakeYaw) noexcept
{
    int side = 1;
    switch (desyncSide) {
    case SIDE_RIGHT:
        side = -1;
        break;
    case SIDE_JITTER:
        side = jitterToggle ? 1 : -1;
        break;
    case SIDE_AUTO:
        if (target) {
            const auto enemy = csgo::Entity::from(retSpoofGadgets->client, target);
            const bool leftExposed = headExposed(engineInterfaces.engineTrace(), enemy, fakeYaw + 60.0f, 25.0f);
            const bool rightExposed = headExposed(engineInterfaces.engineTrace(), enemy, fakeYaw - 60.0f, 25.0f);
            if (leftExposed != rightExposed) {
                autoSide = leftExposed ? -1 : 1;
                return inverted ? -autoSide : autoSide; // no switching out of the cover
            }
        }
        side = autoSide;
        break;
    }
    return inverted != (switchWhenShotAt && sideSwitched) ? -side : side;
}

ServerBody::Place AntiAim::chooseBody(const EngineInterfaces& engineInterfaces, csgo::EntityPOD* target, float fakeYaw, float limit) noexcept
{
    const float amount = limit * std::clamp(desyncAmount, 0.0f, 100.0f) / 100.0f;
    if (desyncSide != SIDE_RANDOM)
        return { static_cast<float>(chooseSide(engineInterfaces, target, fakeYaw)), amount };

    if (newPacket) // others only see where the body is at the end of a packet
        randomBody = serverBody.randomPlace(std::uniform_real_distribution<float>{ }(random), fakeYaw, limit, amount);
    if (randomBody.amount > 0.0f)
        randomBody.amount = amount; // the limit changes with the speed
    return randomBody;
}

// The angles have to be the real ones on a tick where something may leave the player's hands
static bool needsRealAngles(const Memory& memory, const csgo::UserCmd* cmd, bool cockingRevolver) noexcept
{
    if (cmd->buttons & csgo::UserCmd::IN_USE)
        return true;

    const auto player = localPlayer.get();
    if (player.moveType() == MoveType::LADDER || player.moveType() == MoveType::NOCLIP)
        return true;

    if (cockingRevolver && !(cmd->buttons & csgo::UserCmd::IN_ATTACK2))
        return false; // the button is down, but nothing is fired yet

    if (!(cmd->buttons & (csgo::UserCmd::IN_ATTACK | csgo::UserCmd::IN_ATTACK2)))
        return false;

    const auto weapon = csgo::Entity::from(retSpoofGadgets->client, player.getActiveWeapon());
    if (weapon.getPOD() == nullptr)
        return true;

    switch (weapon.getWeaponType()) {
    case WeaponType::Pistol:
    case WeaponType::SubMachinegun:
    case WeaponType::Rifle:
    case WeaponType::Shotgun:
    case WeaponType::SniperRifle:
    case WeaponType::Machinegun:
        break;
    default:
        return true;
    }

    if (weapon.itemDefinitionIndex() == WeaponId::Revolver || weapon.burstShotsRemaining() > 0)
        return true; // fires on a later tick
    if (!(cmd->buttons & csgo::UserCmd::IN_ATTACK))
        return weapon.itemDefinitionIndex() == WeaponId::Taser;

    if (player.shotsFired() > 0 && !weapon.isFullAuto())
        return false; // the button is still down from the last shot

    // between two shots of a spray the angles can be fake; one tick of reserve, the prediction may be off
    const float soon = memory.globalVars->serverTime() + memory.globalVars->intervalPerTick * 1.5f;
    return weapon.nextPrimaryAttack() <= soon && player.nextAttack() <= soon;
}

bool AntiAim::run(const ClientInterfaces& clientInterfaces, const EngineInterfaces& engineInterfaces, const Memory& memory, csgo::UserCmd* cmd, bool aimAdjusted, bool cockingRevolver, bool& sendPacket) noexcept
{
    anglesFaked = false;
    if (!localPlayer || !localPlayer.get().isAlive())
        return false;

    const auto player = localPlayer.get();
    const float time = memory.globalVars->serverTime();
    const float tickInterval = memory.globalVars->intervalPerTick;
    const float speed = player.velocity().length2D();
    serverBody.lowerBodySeen(player.lby(), player.simulationTime(), speed, tickInterval);
    const bool lowerBodyUpdate = serverBody.lowerBodyDue(time, speed, tickInterval);
    const bool startOfPacket = commandWasSent;
    commandWasSent = sendPacket;

    if (!enabled || aimAdjusted || needsRealAngles(memory, cmd, cockingRevolver)) {
        lowerBodyJustMoved = anotherCommand = false;
        return false;
    }

    if (desync && switchWhenShotAt)
        watchShots(clientInterfaces, engineInterfaces, memory);

    newPacket = startOfPacket;
    if (startOfPacket) // others only see the angles of the last command in a packet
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
    const float viewYaw = cmd->viewangles.y;

    const bool targetWanted = atTargets || yawMode == YAW_AT_TARGET || freestanding || (desync && desyncSide == SIDE_AUTO);
    const auto target = targetWanted ? findTarget(clientInterfaces, engineInterfaces, memory, cmd->viewangles) : nullptr;

    // where the front would be without anti-aim
    float baseYaw = viewYaw;
    if (target && (atTargets || yawMode == YAW_AT_TARGET))
        baseYaw = (csgo::Entity::from(retSpoofGadgets->client, target).getAbsOrigin() - player.getAbsOrigin()).toAngle().y;

    float fakeYaw = baseYaw + 180.0f;
    switch (yawMode) {
    case YAW_SIDEWAYS:
        fakeYaw = baseYaw + (jitterToggle ? 90.0f : -90.0f);
        break;
    case YAW_JITTER:
        fakeYaw = baseYaw + (jitterToggle ? yawOffset : -yawOffset);
        break;
    case YAW_SPIN:
        // only the last command of a packet is seen, and the desync needs the same yaw for all of them
        spinCommands++;
        if (startOfPacket)
            spinAngle = std::fmod(spinAngle + spinSpeed * static_cast<float>(std::exchange(spinCommands, 0)), 360.0f);
        fakeYaw = baseYaw + spinAngle;
        break;
    case YAW_STATIC:
        fakeYaw = baseYaw + yawOffset;
        break;
    default: // backward
        fakeYaw += jitterToggle ? yawJitter : -yawJitter;
        break;
    }

    if (manualYaw != MANUAL_NONE) {
        fakeYaw = viewYaw + (manualYaw == MANUAL_LEFT ? 90.0f : manualYaw == MANUAL_RIGHT ? -90.0f : 180.0f);
    } else if (freestanding && target) {
        // turn the head behind the cover, if only one side has some
        const auto enemy = csgo::Entity::from(retSpoofGadgets->client, target);
        const float toEnemy = (enemy.getAbsOrigin() - player.getAbsOrigin()).toAngle().y;
        const bool leftExposed = headExposed(engineInterfaces.engineTrace(), enemy, toEnemy + 90.0f, 25.0f);
        const bool rightExposed = headExposed(engineInterfaces.engineTrace(), enemy, toEnemy - 90.0f, 25.0f);
        if (leftExposed != rightExposed)
            fakeYaw = toEnemy + (leftExposed ? -90.0f : 90.0f);
    }

    float commandYaw = fakeYaw;
    float bodyYaw = fakeYaw;

    if (desync) {
        // The server animates every command, but only the last one of a packet is shown to others. A held back
        // command turned far to one side drags the body along, and the sent one then leaves it at the edge.
        const float limit = player.getMaxDesyncAngle();
        const auto body = chooseBody(engineInterfaces, target, fakeYaw, limit);
        const float side = body.side;
        const float amount = body.amount;
        bodyYaw = fakeYaw + body.offset();

        const auto netChannel = engineInterfaces.getEngine().getNetworkChannel();
        const int heldBack = netChannel ? netChannel->chokedPackets : 0;

        // While the server's timer isn't where we think it is, only commands that are safe at any time are sent.
        const float tolerance = 40.0f + std::abs(yawJitter);
        const float awayFromBody = breakLowerBodyYaw ? 2.0f * limit : 0.0f;
        const bool outOfStep = serverBody.outOfStep(time, fakeYaw - side * awayFromBody, tolerance) && serverBody.outOfStep(time, fakeYaw + (desyncSide == SIDE_JITTER || desyncSide == SIDE_RANDOM ? side : -side) * awayFromBody, tolerance);
        const bool lowerBodyFar = std::abs(ServerBody::wrap(serverBody.seenLowerBodyYaw - fakeYaw)) > tolerance;
        const bool moveLowerBody = lowerBodyUpdate && breakLowerBodyYaw && (!outOfStep || (!lowerBodyFar && serverBody.stuck(time)));

        const bool bodyTooFar = desyncSide == SIDE_RANDOM && !moveLowerBody && serverBody.tooFarFrom(body, fakeYaw, limit);

        // With a view that jumps this far the body can be too far away. Then every packet gets the second command, or a
        // longer one would tell that the body is in the middle.
        const bool secondCommand = bodyTooFar || (desyncSide == SIDE_RANDOM && heldBack == 0 && 2.0f * std::abs(yawJitter) + limit > 180.0f - limit - 2.0f);

        // after the lower body was turned the other way, the body needs another command to come back
        if (netChannel && heldBack < 6 && (heldBack == 0 || moveLowerBody || lowerBodyJustMoved || secondCommand || anotherCommand))
            sendPacket = false;

        const bool bodyTurned = ServerBody::wrap(serverBody.feetYaw - fakeYaw) * side >= amount * 0.7f;

        if (!sendPacket) {
            if (moveLowerBody)
                commandYaw = fakeYaw - side * 2.0f * limit;
            else if (bodyTooFar)
                commandYaw = ServerBody::closerYaw(body, fakeYaw, limit);
            else if ((lowerBodyUpdate || (outOfStep && lowerBodyFar)) && bodyTurned) // don't let the lower body give the side away, but be far enough for it to move
                commandYaw = fakeYaw + side * (std::min)(amount - ServerBody::lowerBodyThreshold - 5.0f, 0.0f);
            else
                commandYaw = ServerBody::draggingYaw(body, fakeYaw, limit);
        }
        lowerBodyJustMoved = !sendPacket && moveLowerBody;
        anotherCommand = !sendPacket && secondCommand;
        commandWasSent = sendPacket;
    }

    cmd->viewangles.y = commandYaw;
    cmd->viewangles.normalize();

    if (sendPacket || !visualValid) {
        visualFakePitch = cmd->viewangles.x;
        visualFakeYaw = std::remainder(fakeYaw, 360.0f);
        visualRealYaw = std::remainder(desync ? bodyYaw : viewYaw, 360.0f);
    }
    visualValid = true;
    anglesFaked = true;
    return true;
}

void AntiAim::commandCreated(const Memory& memory, const csgo::UserCmd* cmd, bool sendPacket) noexcept
{
    if (!localPlayer || !localPlayer.get().isAlive())
        return;

    const auto player = localPlayer.get();
    const auto animState = player.getAnimstate();
    serverBody.advance(memory.globalVars->serverTime(), cmd->viewangles.y, player.velocity().length2D(), player.getMaxDesyncAngle(), animState ? animState->stopToFullRunningFraction : 0.0f);
    if (sendPacket)
        looks[looksSize++ % looks.size()] = { memory.globalVars->realtime, anglesFaked, cmd->viewangles.y, ServerBody::wrap(serverBody.feetYaw - cmd->viewangles.y), player.getAbsOrigin(), player.getEyePosition() };
}

std::vector<AntiAim::Look> AntiAim::looksBetween(float from, float to) const
{
    std::vector<Look> result;
    for (std::size_t i = 0; i < looks.size(); ++i) {
        const auto& look = looks[(looksSize + looks.size() - 1 - i) % looks.size()];
        if (look.time >= 0.0f && look.time >= from && look.time <= to)
            result.push_back(look);
    }
    return result;
}

const char* AntiAim::keysInUse() const noexcept
{
    if (!enabled)
        return "";
    switch (manualYaw) {
    case MANUAL_LEFT: return inverted ? "left key, inverted" : "left key";
    case MANUAL_RIGHT: return inverted ? "right key, inverted" : "right key";
    case MANUAL_BACK: return inverted ? "back key, inverted" : "back key";
    default: return inverted ? "inverted" : "";
    }
}

void AntiAim::updateInput() noexcept
{
    const auto toggleManual = [this](const KeyBind& key, ManualYaw direction) noexcept {
        if (key.isSet() && key.isPressed())
            manualYaw = manualYaw == direction ? MANUAL_NONE : direction;
    };
    toggleManual(leftKey, MANUAL_LEFT);
    toggleManual(rightKey, MANUAL_RIGHT);
    toggleManual(backKey, MANUAL_BACK);

    // another config may have no key to turn it off again
    if ((manualYaw == MANUAL_LEFT && !leftKey.isSet()) || (manualYaw == MANUAL_RIGHT && !rightKey.isSet()) || (manualYaw == MANUAL_BACK && !backKey.isSet()))
        manualYaw = MANUAL_NONE;
    inverted = inverted && invertKey.isSet();

    if (invertKey.isSet() && invertKey.isPressed())
        inverted = !inverted;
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
    std::snprintf(buffer, sizeof(buffer), "aa %+.0f", diff);
    const ImVec2 textSize = ImGui::CalcTextSize(buffer);
    drawList->AddText(ImVec2{ fakeScreen.x - textSize.x * 0.5f, fakeScreen.y + 6.0f }, fakeColor, buffer);
    drawList->AddText(ImVec2{ headScreen.x - textSize.x * 0.5f, headScreen.y - textSize.y - 6.0f }, IM_COL32(163, 163, 163, 220), desync ? "body" : "real");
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
    if (yaw == YAW_BACKWARD || yaw == YAW_AT_TARGET) {
        rice::row("Yaw jitter");
        ImGui::SliderFloat("##Yaw jitter", &yawJitter, 0.0f, 90.0f, "%.0f deg");
    }
    rice::toggle("At targets", &atTargets);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Measures the yaw from the enemy closest to your crosshair instead of from your view.");
    rice::toggle("Freestanding", &freestanding);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Turns sideways when that hides your head behind a wall.");
    ImGui::TextDisabled("Angles are real on the ticks you shoot.");
    rice::endGroup();

    rice::beginGroup("Desync", 1);
    rice::toggle("Desync", &desync);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Turns your body away from the yaw others see, up to 58 degrees.\nHolds back every other command to do it.");
    if (desync) {
        rice::row("Side");
        ImGui::Combo("##Side", &desyncSide, "Left\0Right\0Jitter\0Auto\0Random\0");
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Auto: the side where a wall hides your head.\nRandom: somewhere else in every packet, so no resolver can learn it.");
        rice::row("Amount");
        ImGui::SliderFloat("##Amount", &desyncAmount, 0.0f, 100.0f, "%.0f%%");
        rice::toggle("Break lower body yaw", &breakLowerBodyYaw);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("While you stand still, turns the lower body to the other side, so the enemy's game shows you the wrong way round.");
        rice::toggle("Switch side when shot at", &switchWhenShotAt);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Changes the side after every bullet that comes close to you.");
    }
    ImGui::hotkeyRow("Invert side", invertKey);
    rice::endGroup();

    rice::beginGroup("Manual yaw", 1);
    ImGui::hotkeyRow("Left", leftKey);
    ImGui::hotkeyRow("Right", rightKey);
    ImGui::hotkeyRow("Back", backKey);
    ImGui::TextDisabled("Press again to go back to the yaw mode.");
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
