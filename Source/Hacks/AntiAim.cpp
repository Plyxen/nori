#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>

#include "Aimbot.h"
#include "AntiAim.h"
#include "FakeLag.h"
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

// The yaw to somebody with a knife who can stab us soon. The knife does the most damage from behind, and with our back to
// everybody they are always there.
std::optional<float> AntiAim::yawToKnife(const ClientInterfaces& clientInterfaces, const EngineInterfaces& engineInterfaces, const Memory& memory) noexcept
{
    const auto player = localPlayer.get();
    float closest = 200.0f; // units. The knife reaches about 65, and with it in the hand they run 250 in a second
    std::optional<float> yaw;

    for (int i = 1; i <= engineInterfaces.getEngine().getMaxClients(); ++i) {
        const auto entity = csgo::Entity::from(retSpoofGadgets->client, clientInterfaces.getEntityList().getEntity(i));
        if (entity.getPOD() == nullptr || entity.getPOD() == player.getPOD() || entity.getNetworkable().isDormant() || !entity.isAlive() || !entity.isOtherEnemy(memory, player))
            continue;
        const auto way = entity.getAbsOrigin() - player.getAbsOrigin();
        if (way.length() >= closest)
            continue;
        const auto weapon = csgo::Entity::from(retSpoofGadgets->client, entity.getActiveWeapon());
        if (weapon.getPOD() == nullptr || weapon.getWeaponType() != WeaponType::Knife || !entity.isVisible(engineInterfaces.engineTrace(), entity.getAbsOrigin() + csgo::Vector{ 0.0f, 0.0f, 45.0f }))
            continue;
        closest = way.length();
        yaw = way.toAngle().y;
    }
    return yaw;
}

void AntiAim::updatePoses(const EngineInterfaces& engineInterfaces, const Memory& memory, bool measure, bool fakeShown) noexcept
{
    const float now = memory.globalVars->realtime;
    if (!enabled || spinbot || pitch != PITCH_DOWN || !(bodyInFront || measure) || !localPlayer || !localPlayer.get().isAlive()) {
        posesAt = -1.0f;
        return;
    }
    if (constexpr float every = 0.03f; posesAt >= 0.0f && now >= posesAt && now - posesAt < every)
        return;
    const float turned = desync ? localPlayer.get().getMaxDesyncAngle() * std::clamp(desyncAmount, 0.0f, 100.0f) / 100.0f : 0.0f;
    posesAt = Aimbot::ownPoses(engineInterfaces, memory, 89.0f, visualValid ? visualFakeYaw : 0.0f, turned, poses) ? now : -1.0f;
    posesOfFake = fakeShown;
}

std::string AntiAim::newPoseText()
{
    if (posesAt < 0.0f || !localPlayer || !localPlayer.get().isAlive() || !localPlayer.get().isOnGround())
        return { };
    const auto player = localPlayer.get();
    const float speed = player.velocity().length2D(), duck = player.duckAmount();
    const int state = duck > 0.95f ? 2 : duck > 0.0f ? -1 : speed < 5.0f ? 0 : speed > 150.0f ? 1 : -1;
    if (state < 0 || std::exchange(posesWritten[static_cast<std::size_t>(state + (posesOfFake ? 3 : 0))], true))
        return { };

    static constexpr const char* names[]{ "standing", "running", "ducking" };
    std::string text = std::string{ "Our own pose while " } + names[state] + (posesOfFake ? ", fake angles shown" : ", own view") + (body_cover::plausible(poses) ? "" : ", NOT PLAUSIBLE, not used") + ", looking down along x (hitgroup, start, end, radius of each part)";
    for (std::size_t place = 0; place < poses.size(); ++place) {
        text += place == 0 ? " | body right:" : place == 1 ? " | middle:" : " | left:";
        for (const auto& part : poses[place].all()) {
            char buffer[96];
            std::snprintf(buffer, sizeof(buffer), " %d(%.1f %.1f %.1f, %.1f %.1f %.1f, %.1f)", part.hitgroup, part.start.x, part.start.y, part.start.z, part.end.x, part.end.y, part.end.z, part.radius);
            text += buffer;
        }
    }
    return text;
}

AntiAim::Shooter AntiAim::shooterFrom(csgo::EntityPOD* enemy) noexcept
{
    const auto entity = csgo::Entity::from(retSpoofGadgets->client, enemy);
    const auto feet = localPlayer.get().getAbsOrigin();
    return { entity.getEyePosition() - feet, (feet - entity.getAbsOrigin()).toAngle().y };
}

// usualYaw, otherYaw: where others see us look without this, the view may jump between the two
void AntiAim::hideBehindBody(csgo::EntityPOD* enemy, float usualYaw, float otherYaw) noexcept
{
    const auto player = localPlayer.get();
    const auto entity = csgo::Entity::from(retSpoofGadgets->client, enemy);
    // While we run, the legs in our own view run another way than on the server, and the upper body leans with them
    constexpr float slow = 40.0f;
    if (!desync || posesAt < 0.0f || std::abs(realTime - posesAt) > 0.2f || player.velocity().length2D() > slow || !body_cover::plausible(poses)) {
        behindBody.reset();
        return;
    }
    const auto weapon = csgo::Entity::from(retSpoofGadgets->client, entity.getActiveWeapon());
    if (const auto data = weapon.getPOD() != nullptr && weapon.isGun() ? weapon.getWeaponData() : nullptr;
        data && body_cover::bodyShotKills(static_cast<float>(data->damage), data->armorRatio, player.health(), player.armor())) {
        behindBody.reset();
        return;
    }

    const auto shooter = shooterFrom(enemy);
    const auto eyes = body_cover::eyesAround(shooter.eyes, entity.velocity() - player.velocity());
    float usual = 0.0f;
    int count = 0;
    for (const float view : { usualYaw, otherYaw }) {
        for (const auto& pose : poses) {
            usual += body_cover::headShown(pose, view, shooter.eyes);
            ++count;
        }
    }
    behindBody = body_cover::find(poses, shooter.away, eyes, behindBody, usual / static_cast<float>(count));
    if (behindBody)
        behindBodyYaw = shooter.away + behindBody->view;
}

// Somebody who missed tries the other side next, and somebody who hit stays on this one. Either way it is better
// to be on the other side for the next bullet. But not every time: a resolver that learns finds that out within a few shots.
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
            sideSwitched = sideSwitched != (std::uniform_real_distribution<float>{ }(random) < 2.0f / 3.0f);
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
    if (cover.get() != 0)
        return serverBody.middle(fakeYaw); // turned to a side, the head would come halfway back from the wall

    const float amount = limit * std::clamp(desyncAmount, 0.0f, 100.0f) / 100.0f;
    if (behindBody) { // any place in which the head is covered, another one in every packet
        if (newPacket || !behindBody->covered[static_cast<std::size_t>(coveredPlace + 1)]) {
            int left = std::uniform_int_distribution<int>{ 0, (std::max)(behindBody->places() - 1, 0) }(random);
            for (std::size_t i = 0; i < behindBody->covered.size(); ++i) {
                if (behindBody->covered[i] && left-- == 0)
                    coveredPlace = static_cast<int>(i) - 1;
            }
        }
        return coveredPlace ? ServerBody::Place{ static_cast<float>(coveredPlace), amount } : serverBody.middle(fakeYaw);
    }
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

bool AntiAim::run(const ClientInterfaces& clientInterfaces, const EngineInterfaces& engineInterfaces, const OtherInterfaces& interfaces, const Memory& memory, csgo::UserCmd* cmd, bool aimAdjusted, bool cockingRevolver, const std::optional<csgo::Vector>& peekWay, bool& sendPacket) noexcept
{
    anglesFaked = false;
    lastShooter.reset();
    realTime = memory.globalVars->realtime;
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

    const bool toTheWall = freestanding || peekWay; // in a peek also without the option
    const bool targetWanted = atTargets || yawMode == YAW_AT_TARGET || toTheWall || posesAt >= 0.0f || (desync && desyncSide == SIDE_AUTO);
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

    if (target)
        lastShooter = shooterFrom(target);

    if (!toTheWall || !target || manualYaw != MANUAL_NONE)
        cover.forget();
    else if ((startOfPacket || !sendPacket) && cover.checkDue(lastTarget, time)) // the last command of a packet is too late to turn the body
        cover.checked(lastTarget, Aimbot::coveredSide(engineInterfaces, clientInterfaces, interfaces, memory, target, peekWay.value_or(csgo::Vector{ })), time);

    bool byBody = false;
    if (manualYaw != MANUAL_NONE) {
        fakeYaw = viewYaw + (manualYaw == MANUAL_LEFT ? 90.0f : manualYaw == MANUAL_RIGHT ? -90.0f : 180.0f);
    } else if (const auto toKnife = avoidBackstab ? yawToKnife(clientInterfaces, engineInterfaces, memory) : std::nullopt) {
        cover.forget();
        fakeYaw = *toKnife;
    } else if (cover.get() != 0) {
        const float toEnemy = (csgo::Entity::from(retSpoofGadgets->client, target).getAbsOrigin() - player.getAbsOrigin()).toAngle().y;
        fakeYaw = toEnemy + static_cast<float>(cover.get()) * 90.0f;
    } else if (bodyInFront && (target || !startOfPacket) && pitchMode == PITCH_DOWN && !spinbot) {
        if (startOfPacket) // the view has to be the same in the whole packet, or the body goes somewhere else
            hideBehindBody(target, fakeYaw, yawMode == YAW_STATIC ? fakeYaw : 2.0f * (baseYaw + 180.0f) - fakeYaw);
        byBody = behindBody.has_value();
        if (byBody)
            fakeYaw = behindBodyYaw;
    }
    if (!byBody)
        behindBody.reset();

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
        const bool outOfStep = serverBody.outOfStep(time, fakeYaw - side * awayFromBody, tolerance) && serverBody.outOfStep(time, fakeYaw + (desyncSide == SIDE_JITTER || desyncSide == SIDE_RANDOM || behindBody ? side : -side) * awayFromBody, tolerance);
        const bool lowerBodyFar = std::abs(ServerBody::wrap(serverBody.seenLowerBodyYaw - fakeYaw)) > tolerance;
        const bool moveLowerBody = lowerBodyUpdate && breakLowerBodyYaw && fake_lag::timeForLowerBody(heldBack, lowerBodyJustMoved) && (!outOfStep || (!lowerBodyFar && serverBody.stuck(time)));

        const bool bodyTooFar = (desyncSide == SIDE_RANDOM || cover.get() != 0 || behindBody) && !moveLowerBody && serverBody.tooFarFrom(body, fakeYaw, limit);

        // With a view that jumps this far the body can be too far away. Then every packet gets the second command, or a
        // longer one would tell that the body is in the middle.
        const bool secondCommand = bodyTooFar || (desyncSide == SIDE_RANDOM && heldBack == 0 && 2.0f * std::abs(yawJitter) + limit > 180.0f - limit - 2.0f);

        // after the lower body was turned the other way, the body needs another command to come back
        if (netChannel && heldBack < (moveLowerBody || lowerBodyJustMoved || anotherCommand ? fake_lag::most : 6) && (heldBack == 0 || moveLowerBody || lowerBodyJustMoved || secondCommand || anotherCommand))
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
    }
    visualValid = true;
    anglesFaked = true;
    return true;
}

void AntiAim::commandCreated(const Memory& memory, const csgo::UserCmd* cmd, bool sendPacket) noexcept
{
    // On a ladder or with a grenade everybody sees where we really look. For a single shot the picture stays as it is.
    const float now = memory.globalVars->realtime;
    if (anglesFaked)
        lastFaked = now;
    else if (std::abs(now - lastFaked) > 0.25f) {
        visualValid = false;
        visualBodyYaw.reset();
    }

    if (!localPlayer || !localPlayer.get().isAlive())
        return;

    const auto player = localPlayer.get();
    const auto animState = player.getAnimstate();
    serverBody.advance(memory.globalVars->serverTime(), cmd->viewangles.y, player.velocity().length2D(), player.getMaxDesyncAngle(), animState ? animState->stopToFullRunningFraction : 0.0f);
    if (sendPacket && anglesFaked)
        visualBodyYaw = serverBody.feetYaw;
    if (sendPacket) {
        const float turned = ServerBody::wrap(serverBody.feetYaw - cmd->viewangles.y);
        float shown = -1.0f;
        if (anglesFaked && lastShooter && posesAt >= 0.0f) {
            const float farthest = player.getMaxDesyncAngle();
            shown = body_cover::headShown(poses[turned > farthest * 0.5f ? 2 : turned < farthest * -0.5f ? 0 : 1], cmd->viewangles.y, lastShooter->eyes);
        }
        looks[looksSize++ % looks.size()] = { memory.globalVars->realtime, anglesFaked, cmd->viewangles.y, turned, player.getAbsOrigin(), player.getEyePosition(),
            player.velocity().length2D(), player.getMaxDesyncAngle(), player.duckAmount(), !player.isOnGround(), anglesFaked && cover.get() != 0, anglesFaked && behindBody.has_value(), shown };
    }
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
    // of several held keys the one pressed last counts
    int held = MANUAL_NONE;
    const auto look = [&](const KeyBind& key, ManualYaw direction) noexcept {
        if (!key.isSet() || !key.isDown())
            return;
        if (key.isPressed())
            lastManualKey = direction;
        if (held == MANUAL_NONE || lastManualKey == direction)
            held = direction;
    };
    look(leftKey, MANUAL_LEFT);
    look(rightKey, MANUAL_RIGHT);
    look(backKey, MANUAL_BACK);
    manualYaw = held;

    // another config may have no key to turn it off again
    inverted = inverted && invertKey.isSet();

    if (invertKey.isSet() && invertKey.isPressed())
        inverted = !inverted;
}

void AntiAim::drawManualYaw(ImDrawList* drawList) const noexcept
{
    if (!enabled || manualYaw == MANUAL_NONE || !localPlayer || !localPlayer.get().isAlive())
        return;

    const auto center = ImGui::GetIO().DisplaySize / 2.0f;
    const ImVec2 way = manualYaw == MANUAL_LEFT ? ImVec2{ -1.0f, 0.0f } : manualYaw == MANUAL_RIGHT ? ImVec2{ 1.0f, 0.0f } : ImVec2{ 0.0f, 1.0f };
    const ImVec2 side{ -way.y, way.x };
    const auto arrow = [&](float size, ImU32 color) noexcept {
        const auto middle = center + way * 52.0f;
        drawList->AddTriangleFilled(middle + way * size, middle - way * (size * 0.6f) + side * (size * 0.9f), middle - way * (size * 0.6f) - side * (size * 0.9f), color);
    };
    arrow(15.0f, IM_COL32(0, 0, 0, 170));
    arrow(11.0f, IM_COL32(224, 165, 184, 255));
}

csgo::Vector AntiAim::getLastFakeAngles() const noexcept
{
    return csgo::Vector{ visualFakePitch, visualFakeYaw, 0.0f };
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
    rice::toggle("Freestanding", &freestanding);
    rice::toggle("Avoid backstab", &avoidBackstab);
    rice::toggle("Body in front of head", &bodyInFront);
    ImGui::TextDisabled("Angles are real on the ticks you shoot.");
    rice::endGroup();

    rice::beginGroup("Desync", 1);
    rice::toggle("Desync", &desync);
    if (desync) {
        rice::row("Side");
        ImGui::Combo("##Side", &desyncSide, "Left\0Right\0Jitter\0Auto\0Random\0");
        rice::row("Amount");
        ImGui::SliderFloat("##Amount", &desyncAmount, 0.0f, 100.0f, "%.0f%%");
        rice::toggle("Break lower body yaw", &breakLowerBodyYaw);
        rice::toggle("Switch side when shot at", &switchWhenShotAt);
    }
    ImGui::hotkeyRow("Invert side", invertKey);
    rice::endGroup();

    rice::beginGroup("Manual yaw", 1);
    ImGui::hotkeyRow("Left", leftKey);
    ImGui::hotkeyRow("Right", rightKey);
    ImGui::hotkeyRow("Back", backKey);
    ImGui::TextDisabled("Only while the key is held.");
    rice::endGroup();

    rice::beginGroup("Spin", 0);
    rice::toggle("Spinbot", &spinbot);
    rice::row("Spin speed");
    ImGui::SliderFloat("##Spin speed", &spinSpeed, -90.0f, 90.0f, "%.0f deg/tick");
    ImGui::TextDisabled("Spinbot overrides pitch/yaw.");
    rice::endGroup();

    misc.drawFakeLagGUI();

    rice::endColumns();

    if (!contentOnly)
        ImGui::End();
}
