#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <memory>
#include <span>
#include <vector>

#include "Aimbot.h"
#include "BulletMath.h"
#include "Features.h"
#include "../Config.h"
#include "../InputUtil.h"
#include "../Memory.h"
#include "Misc.h"
#include <CSGO/Engine.h>
#include <CSGO/EngineTrace.h>
#include <CSGO/Entity.h>
#include <CSGO/EntityList.h>
#include <CSGO/LocalPlayer.h>
#include <CSGO/matrix3x4.h>
#include <CSGO/ModelInfo.h>
#include <CSGO/UserCmd.h>
#include <CSGO/Vector.h>
#include <CSGO/WeaponId.h>
#include <CSGO/GlobalVars.h>
#include <CSGO/PhysicsSurfaceProps.h>
#include <CSGO/WeaponData.h>

#include <Interfaces/ClientInterfaces.h>
#include <Interfaces/OtherInterfaces.h>

csgo::Vector Aimbot::calculateRelativeAngle(const csgo::Vector& source, const csgo::Vector& destination, const csgo::Vector& viewAngles) noexcept
{
    return ((destination - source).toAngle() - viewAngles).normalize();
}

static bool traceToExit(const Memory& memory, const csgo::Trace& enterTrace, const csgo::Vector& start, const csgo::Vector& direction, csgo::Vector& end, csgo::Trace& exitTrace)
{
    using csgo::Vector;

    bool result = false;
#if IS_WIN32() && (!defined(__clang__) || !defined(_DEBUG))
    const auto traceToExitFn = memory.traceToExit;
    __asm {
        push 0
        push 0
        push 0
        push exitTrace
        mov eax, direction
        push [eax]Vector.z
        push [eax]Vector.y
        push [eax]Vector.x
        mov eax, start
        push [eax]Vector.z
        push [eax]Vector.y
        push [eax]Vector.x
        mov edx, enterTrace
        mov ecx, end
        call traceToExitFn
        add esp, 40
        mov result, al
    }
#endif
    return result;
}

static float handleBulletPenetration(const OtherInterfaces& interfaces, const Memory& memory, csgo::SurfaceData* enterSurfaceData, const csgo::Trace& enterTrace, const csgo::Vector& direction, csgo::Vector& result, float penetration, float damage) noexcept
{
    csgo::Vector end;
    csgo::Trace exitTrace;

    if (!traceToExit(memory, enterTrace, enterTrace.endpos, direction, end, exitTrace))
        return -1.0f;

    csgo::SurfaceData* exitSurfaceData = interfaces.getPhysicsSurfaceProps().getSurfaceData(exitTrace.surface.surfaceProps);
    if (!exitSurfaceData)
        return -1.0f;

    float damageModifier = 0.16f;
    float penetrationModifier = (enterSurfaceData->penetrationmodifier + exitSurfaceData->penetrationmodifier) / 2.0f;

    if (enterSurfaceData->material == 71 || enterSurfaceData->material == 89) {
        damageModifier = 0.05f;
        penetrationModifier = 3.0f;
    } else if (enterTrace.contents >> 3 & 1 || enterTrace.surface.flags >> 7 & 1) {
        penetrationModifier = 1.0f;
    }

    if (enterSurfaceData->material == exitSurfaceData->material) {
        if (exitSurfaceData->material == 85 || exitSurfaceData->material == 87)
            penetrationModifier = 3.0f;
        else if (exitSurfaceData->material == 76)
            penetrationModifier = 2.0f;
    }

    damage -= 11.25f / penetration / penetrationModifier + damage * damageModifier + (exitTrace.endpos - enterTrace.endpos).squareLength() / 24.0f / penetrationModifier;

    result = exitTrace.endpos;
    return damage;
}

// Players of the past are not where the game's traces would find them, so only the world counts. The filter is also
// asked about things that aren't entities (static props), so players are recognised by their address.
struct WorldFilter : csgo::TraceFilter {
    WorldFilter(const ClientInterfaces& clientInterfaces, int maxClients) noexcept : TraceFilter{ nullptr }
    {
        for (int i = 1; i <= maxClients && i < static_cast<int>(players.size()); ++i)
            players[i] = clientInterfaces.getEntityList().getEntity(i);
    }

    bool shouldHitEntity(csgo::EntityPOD* entity, int) override
    {
        return std::find(players.begin() + 1, players.end(), entity) == players.end();
    }

    std::array<csgo::EntityPOD*, 65> players{ };
};

static float scaleDamage(float damage, int hitgroup, const csgo::Entity& entity, const csgo::Entity& weapon, const csgo::WeaponInfo& weaponData) noexcept
{
    if (weapon.itemDefinitionIndex() == WeaponId::Taser)
        return damage;
    damage *= hitgroup == HitGroup::Head ? weaponData.headshotMultiplier : HitGroup::getDamageMultiplier(hitgroup);
    return HitGroup::isArmored(hitgroup, entity.hasHelmet()) ? bullet_math::damageThroughArmor(damage, weaponData.armorRatio, entity.armor()) : damage;
}

struct ScanResult {
    float damage = 0.0f;
    bool throughWall = false;
};

// Damage of a bullet to the point. pastHitgroup is the hitgroup at the point if the player was there in the past, or -1.
static ScanResult scanDamage(const EngineInterfaces& engineInterfaces, const OtherInterfaces& interfaces, const Memory& memory, const csgo::Entity& entity, const csgo::Entity& weapon, const csgo::WeaponInfo& weaponData, const csgo::Vector& eyePosition, const csgo::Vector& point, int pastHitgroup, const WorldFilter& worldFilter, bool allowFriendlyFire) noexcept
{
    constexpr unsigned int shotMask = 0x4600400B;
    constexpr unsigned int hitboxContents = 0x40000000;

    ScanResult result;
    float damage = static_cast<float>(weaponData.damage);
    float travelled = 0.0f;
    csgo::Vector start{ eyePosition };
    const auto direction = bullet_math::unit(point - eyePosition);

    csgo::TraceFilter filter{ localPlayer.get().getPOD() };

    for (int hitsLeft = 4; damage >= 1.0f && hitsLeft; --hitsLeft) {
        csgo::Trace trace;
        const auto segment = point - start;
        if (segment.dotProduct(direction) <= 0.0f)
            return result; // came out of the wall behind the point

        if (pastHitgroup >= 0)
            engineInterfaces.engineTrace().traceRay({ start, point }, shotMask & ~hitboxContents, worldFilter, trace);
        else
            engineInterfaces.engineTrace().traceRay({ start, point }, shotMask, filter, trace);

        travelled += trace.fraction * segment.length();
        if (travelled > weaponData.range)
            return result;
        damage *= std::pow(weaponData.rangeModifier, travelled / 500.0f);

        if (pastHitgroup >= 0 && trace.fraction == 1.0f) {
            result.damage = scaleDamage(damage, pastHitgroup, entity, weapon, weaponData);
            return result;
        }

        if (trace.fraction == 1.0f)
            return result;

        if (trace.entity == entity.getPOD() && trace.hitgroup > HitGroup::Generic && trace.hitgroup <= HitGroup::RightLeg) {
            result.damage = scaleDamage(damage, trace.hitgroup, entity, weapon, weaponData);
            return result;
        }

        if (!allowFriendlyFire && trace.entity) {
            if (const auto inTheWay = csgo::Entity::from(retSpoofGadgets->client, trace.entity); inTheWay.isPlayer() && !localPlayer.get().isOtherEnemy(memory, inTheWay))
                return result;
        }

        const auto surfaceData = interfaces.getPhysicsSurfaceProps().getSurfaceData(trace.surface.surfaceProps);
        if (!surfaceData || surfaceData->penetrationmodifier < 0.1f || weaponData.penetration <= 0.0f)
            return result;

        damage = handleBulletPenetration(interfaces, memory, surfaceData, trace, direction, start, weaponData.penetration, damage);
        result.throughWall = true;
    }
    return result;
}

namespace
{
    struct HitboxCapsule : bullet_math::BodyPart {
        int hitbox = 0;
    };

    struct Pose {
        std::array<HitboxCapsule, static_cast<std::size_t>(Hitbox::Max)> capsules;
        int count = 0;
        float simulationTime = -1.0f; // below 0: the player as they are on the screen

        [[nodiscard]] const HitboxCapsule* find(Hitbox hitbox) const noexcept
        {
            const auto end = capsules.begin() + count;
            const auto it = std::find_if(capsules.begin(), end, [hitbox](const HitboxCapsule& capsule) { return capsule.hitbox == static_cast<int>(hitbox); });
            return it != end ? &*it : nullptr;
        }
    };

    struct AimPoint {
        csgo::Vector position{ };
        int hitbox = 0;
        float radius = 0.0f; // of the hitbox around the point
    };

    struct Target {
        csgo::EntityPOD* entity = nullptr;
        int index = 0;
        AimPoint point;
        Pose pose;
        float fov = 0.0f;
        float score = 0.0f;
        float damage = 0.0f;
        float neededDamage = 0.0f;
        std::array<Pose, 3> sidePoses;
        bool sidePosesKnown = false;
        bool readyToShoot = false; // likely enough to hit already, not only once we are more accurate
    };
}

static Pose makePose(const csgo::matrix3x4* bones, csgo::StudioHitboxSet& set, float simulationTime) noexcept
{
    Pose pose;
    pose.simulationTime = simulationTime;
    for (int i = 0; i < set.numHitboxes && i < static_cast<int>(Hitbox::Max); ++i) {
        const auto box = set.getHitbox(i);
        if (!box || box->bone < 0 || box->bone >= MAXSTUDIOBONES)
            continue;
        auto& capsule = pose.capsules[pose.count++];
        capsule.start = transform(box->bbMin, bones[box->bone]);
        capsule.end = transform(box->bbMax, bones[box->bone]);
        capsule.radius = box->capsuleRadius > 0.0f ? box->capsuleRadius : 2.5f; // feet and hands may be boxes
        capsule.hitbox = i;
        capsule.hitgroup = box->group;
    }
    return pose;
}

// Hitboxes of the "Bone" setting
static std::vector<Hitbox> wantedHitboxes(int boneSetting) noexcept
{
    switch (boneSetting) {
    case 1: // best damage
        return { Hitbox::Head, Hitbox::UpperChest, Hitbox::Thorax, Hitbox::LowerChest, Hitbox::Belly, Hitbox::Pelvis, Hitbox::LeftUpperArm, Hitbox::RightUpperArm, Hitbox::LeftThigh, Hitbox::RightThigh, Hitbox::LeftCalf, Hitbox::RightCalf };
    case 2: return { Hitbox::Head };
    case 3: return { Hitbox::Neck };
    case 4: return { Hitbox::UpperChest };
    case 5: return { Hitbox::Thorax };
    case 6: return { Hitbox::Belly };
    case 7: return { Hitbox::Pelvis };
    default: return { Hitbox::Head, Hitbox::Neck, Hitbox::UpperChest, Hitbox::Thorax, Hitbox::Belly, Hitbox::Pelvis };
    }
}

static int makePoints(const HitboxCapsule& capsule, const csgo::Vector& eyePosition, int multipoint, std::array<AimPoint, 4>& points) noexcept
{
    const auto center = capsule.center();
    points[0] = { center, capsule.hitbox, capsule.radius };
    if (multipoint <= 0)
        return 1;

    const float scale = std::clamp(multipoint, 0, 95) / 100.0f;
    const float offset = capsule.radius * scale;
    const float radius = capsule.radius - offset;
    const auto side = bullet_math::unit(bullet_math::cross(center - eyePosition, { 0.0f, 0.0f, 1.0f })) * offset;
    points[1] = { center + side, capsule.hitbox, radius };
    points[2] = { center - side, capsule.hitbox, radius };
    if (capsule.hitbox != static_cast<int>(Hitbox::Head))
        return 3;
    points[3] = { (capsule.start.z > capsule.end.z ? capsule.start : capsule.end) + csgo::Vector{ 0.0f, 0.0f, offset }, capsule.hitbox, radius };
    return 4;
}

static bool keyPressed = false;

void Aimbot::updateInput(const Config& config) noexcept
{
    if (config.aimbotKeyMode == 0)
        keyPressed = config.aimbotKey.isDown();
    if (config.aimbotKeyMode == 1 && config.aimbotKey.isPressed())
        keyPressed = !keyPressed;
}

bool Aimbot::run(Misc& misc, const EngineInterfaces& engineInterfaces, const ClientInterfaces& clientInterfaces, const OtherInterfaces& interfaces, const Config& config, const Memory& memory, csgo::UserCmd* cmd) noexcept
{
    const float now = memory.globalVars->serverTime();
    if (!localPlayer || !localPlayer.get().isAlive() || localPlayer.get().nextAttack() > now || localPlayer.get().isDefusing() || localPlayer.get().waitForNoAttack())
        return false;

    const auto activeWeapon = csgo::Entity::from(retSpoofGadgets->client, localPlayer.get().getActiveWeapon());
    if (activeWeapon.getPOD() == nullptr || !activeWeapon.clip())
        return false;

    if (localPlayer.get().shotsFired() > 0 && !activeWeapon.isFullAuto())
        return false;

    auto weaponIndex = getWeaponIndex(activeWeapon.itemDefinitionIndex());
    if (!weaponIndex)
        return false;

    if (!config.aimbot[weaponIndex].enabled)
        weaponIndex = getWeaponClass(activeWeapon.itemDefinitionIndex());
    if (!config.aimbot[weaponIndex].enabled)
        weaponIndex = 0;

    const auto& cfg = config.aimbot[weaponIndex];
    if (!cfg.enabled)
        return false;

    // With silent aim the angles are only changed on ticks where the weapon can fire.
    // Between the shots the real ones go out, and anti-aim is free to fake them.
    const bool canFire = activeWeapon.nextPrimaryAttack() <= now;
    if (!canFire && (!cfg.betweenShots || cfg.silent))
        return false;

    if (!cfg.ignoreFlash && localPlayer.get().isFlashed())
        return false;

    if (config.aimbotOnKey && !keyPressed)
        return false;

    if (!(cmd->buttons & csgo::UserCmd::IN_ATTACK) && !cfg.autoShot && !cfg.aimlock)
        return false;

    const auto weaponData = activeWeapon.getWeaponData();
    const float inaccuracy = activeWeapon.getInaccuracy();
    if (!weaponData || inaccuracy > cfg.maxAimInaccuracy)
        return false;

    const bool needsScope = activeWeapon.isSniperRifle() && !localPlayer.get().isScoped();
    const bool willScope = needsScope && cfg.autoScope;
    if (needsScope && cfg.scopedOnly && !willScope)
        return false;

    const auto eyePosition = localPlayer.get().getEyePosition();
    const float spread = activeWeapon.getSpread();
    const auto aimPunch = activeWeapon.requiresRecoilControl() ? localPlayer.get().getAimPunch() : csgo::Vector{ };
    // Without silent aim the player's view follows the target. Recoil is taken off the shot only,
    // otherwise the crosshair would slide down during a spray, so the view is compared without it.
    const auto viewPunch = cfg.silent ? aimPunch : csgo::Vector{ };

    auto& backtrack = config.getFeatures().backtrack;
    const auto hitboxes = wantedHitboxes(cfg.bone);
    const bool bestDamage = cfg.bone == 1;
    const WorldFilter worldFilter{ clientInterfaces, engineInterfaces.getEngine().getMaxClients() };
    Target best;

    // the three ways the body can be turned, see resolver::Sides
    std::array<Pose, 3> sidePoses;
    const resolver::Player* resolved = nullptr; // set if the poses are known

    const auto scanPose = [&](const csgo::Entity& entity, int index, const Pose& pose) noexcept {
        std::array<float, 11> hitgroupDamage{ };
        if (resolved) {
            for (int i = 0; i < static_cast<int>(hitgroupDamage.size()); ++i)
                hitgroupDamage[i] = scaleDamage(100.0f, i, entity, activeWeapon, *weaponData);
        }

        const float health = static_cast<float>(entity.health());
        const float neededDamage = cfg.killshot ? health : (std::min)(static_cast<float>(cfg.minDamage), health);
        bool found = false;

        for (const auto hitbox : hitboxes) {
            const auto capsule = pose.find(hitbox);
            if (!capsule)
                continue;

            std::array<AimPoint, 4> points;
            const int pointCount = makePoints(*capsule, eyePosition, cfg.multipoint, points);
            for (int i = 0; i < pointCount; ++i) {
                const auto& point = points[i];
                const auto angle = calculateRelativeAngle(eyePosition, point.position, cmd->viewangles + viewPunch);
                const float fov = std::hypot(angle.x, angle.y);
                if (fov > cfg.fov || (!bestDamage && best.entity && fov >= best.fov))
                    continue;

                if (!cfg.ignoreSmoke && memory.lineGoesThroughSmoke(eyePosition, point.position, 1))
                    continue;

                const auto scan = scanDamage(engineInterfaces, interfaces, memory, entity, activeWeapon, *weaponData, eyePosition, point.position, pose.simulationTime >= 0.0f ? capsule->hitgroup : -1, worldFilter, cfg.friendlyFire);
                if (scan.damage < 1.0f || scan.damage < neededDamage || (scan.throughWall && cfg.visibleOnly))
                    continue;

                // what the bullet is worth: the health it takes, more if it kills, by how likely it is to hit
                const float chance = bullet_math::roughHitChance(point.radius, (point.position - eyePosition).length(), inaccuracy, spread);
                const bool ready = cfg.hitChance <= 0 || chance * 115.0f >= static_cast<float>(cfg.hitChance); // the guess is a little low
                const auto worth = [health](float damage) { return (std::min)(damage, health) / health * 100.0f + (damage >= health ? 100.0f : 0.0f); };
                float value = worth(scan.damage);
                if (resolved) {
                    // the point is worth less if it would only hit with the body on the side we believe in
                    const auto direction = bullet_math::unit(point.position - eyePosition);
                    const auto damageOf = [&](int hitgroup) { return hitgroup > 0 && hitgroup < static_cast<int>(hitgroupDamage.size()) ? hitgroupDamage[hitgroup] : 0.0f; };
                    value *= resolved->probability[resolver::Player::index(resolved->side)];
                    for (const int side : { -1, 0, 1 }) {
                        if (side == resolved->side)
                            continue;
                        const auto& other = sidePoses[resolver::Player::index(side)];
                        const int hitgroup = bullet_math::hitgroupOnRay(eyePosition, direction, std::span{ other.capsules }.first(other.count));
                        value += resolved->probability[resolver::Player::index(side)] * worth(scan.damage * damageOf(hitgroup) / (std::max)(damageOf(capsule->hitgroup), 1.0f));
                    }
                }
                const float score = chance * value - fov * 0.05f;
                if (bestDamage && best.entity && (ready != best.readyToShoot ? !ready : score <= best.score))
                    continue;

                best = { entity.getPOD(), index, point, pose, fov, score, scan.damage, neededDamage, sidePoses, resolved != nullptr, ready };
                found = true;
                if (!bestDamage && cfg.bone) // the other points are only for when the middle is covered
                    break;
            }
        }
        return found;
    };

    for (int i = 1; i <= engineInterfaces.getEngine().getMaxClients(); i++) {
        const auto entity = csgo::Entity::from(retSpoofGadgets->client, clientInterfaces.getEntityList().getEntity(i));
        if (entity.getPOD() == nullptr || entity.getPOD() == localPlayer.get().getPOD() || entity.getNetworkable().isDormant() || !entity.isAlive()
            || (!entity.isOtherEnemy(memory, localPlayer.get()) && !cfg.friendlyFire) || entity.gunGameImmunity() || entity.health() <= 0)
            continue;

        const auto model = entity.getRenderable().getModel();
        const auto studioModel = model ? engineInterfaces.getModelInfo().getStudioModel(model) : nullptr;
        const auto hitboxSet = studioModel ? studioModel->getHitboxSet(entity.hitboxSet()) : nullptr;
        if (!hitboxSet)
            continue;

        csgo::matrix3x4 bones[MAXSTUDIOBONES];
        if (!entity.setupBones(bones, MAXSTUDIOBONES, BONE_USED_BY_HITBOX, memory.globalVars->currenttime))
            continue;

        const auto pose = makePose(bones, *hitboxSet, -1.0f);
        resolved = misc.resolvedPlayer(i);
        if (resolved) {
            const float limit = entity.getMaxDesyncAngle();
            for (const int side : { -1, 0, 1 }) {
                if (entity.setupBonesTurned(bones, MAXSTUDIOBONES, BONE_USED_BY_HITBOX, memory.globalVars->currenttime, std::remainder(entity.eyeAngles().y + side * limit, 360.0f))) {
                    sidePoses[resolver::Player::index(side)] = makePose(bones, *hitboxSet, -1.0f);
                } else {
                    resolved = nullptr;
                    break;
                }
            }
        }

        if (scanPose(entity, i, pose))
            continue;

        resolved = nullptr; // the poses are the ones of now, not of the records

        // Not to be hit now, so try where the player was: the oldest moment the server still accepts, then the middle
        const auto records = backtrack.getRecords(i);
        if (!records || records->size() <= 3)
            continue;
        const auto engine = engineInterfaces.getEngine();
        for (const auto recordIndex : { records->size() - 1, records->size() / 2 }) {
            const auto& record = (*records)[recordIndex];
            if (backtrack.valid(engine, memory, record.simulationTime) && scanPose(entity, i, makePose(record.matrix, *hitboxSet, record.simulationTime)))
                break;
        }
    }

    static csgo::Vector lastAngles{ };
    static int lastCommand{ };

    if (!best.entity)
        return false;

    const auto anglesBefore = cmd->viewangles;
    if (lastCommand == cmd->commandNumber - 1 && lastAngles.notNull() && cfg.silent)
        cmd->viewangles = lastAngles;

    auto angle = calculateRelativeAngle(eyePosition, best.point.position, cmd->viewangles + viewPunch);
    const bool clamped = std::abs(angle.x) > misc.maxAngleDelta() || std::abs(angle.y) > misc.maxAngleDelta();
    if (clamped) {
        angle.x = std::clamp(angle.x, -misc.maxAngleDelta(), misc.maxAngleDelta());
        angle.y = std::clamp(angle.y, -misc.maxAngleDelta(), misc.maxAngleDelta());
    }

    angle /= cfg.smooth;
    cmd->viewangles += angle;
    if (!cfg.silent) {
        engineInterfaces.getEngine().setViewAngles(cmd->viewangles);
        cmd->viewangles -= aimPunch;
    }

    float hitChance = -1.0f;
    if (canFire && willScope) {
        cmd->buttons |= csgo::UserCmd::IN_ATTACK2;
    } else if (canFire && cfg.autoShot && !clamped && inaccuracy <= cfg.maxShotInaccuracy) {
        if (cfg.hitChance > 0) {
            // only hitboxes that do enough damage count
            const float perMultiplier = best.damage / (std::max)(scaleDamage(100.0f, best.pose.find(static_cast<Hitbox>(best.point.hitbox))->hitgroup, csgo::Entity::from(retSpoofGadgets->client, best.entity), activeWeapon, *weaponData), 1.0f);
            std::vector<bullet_math::Capsule> capsules;
            for (int i = 0; i < best.pose.count; ++i) {
                const auto& capsule = best.pose.capsules[i];
                if (capsule.hitbox == best.point.hitbox || scaleDamage(100.0f, capsule.hitgroup, csgo::Entity::from(retSpoofGadgets->client, best.entity), activeWeapon, *weaponData) * perMultiplier >= best.neededDamage)
                    capsules.push_back(capsule);
            }
            hitChance = bullet_math::hitChance(eyePosition, best.point.position, inaccuracy, spread, capsules);
        }
        if (hitChance < 0.0f || hitChance >= static_cast<float>(cfg.hitChance))
            cmd->buttons |= csgo::UserCmd::IN_ATTACK;
    }

    if (clamped)
        cmd->buttons &= ~csgo::UserCmd::IN_ATTACK;

    const bool stillTurning = clamped || cfg.smooth > 1.0f;
    if (cfg.silent && !cfg.aimlock && !stillTurning && !(cmd->buttons & csgo::UserCmd::IN_ATTACK)) {
        // nothing leaves the barrel on this tick, so don't show others where we would aim
        cmd->viewangles = anglesBefore;
        lastAngles = csgo::Vector{ 0.0f, 0.0f, 0.0f };
        return true;
    }

    if (best.pose.simulationTime >= 0.0f)
        cmd->tickCount = backtrack.commandTick(memory, best.pose.simulationTime);

    Misc::AimInfo info;
    info.target = best.index;
    info.point = best.point.position;
    info.resolverOffset = misc.resolverOffset(best.index);
    info.hitbox = best.point.hitbox;
    info.damage = best.damage;
    info.hitChance = hitChance;
    info.fov = best.fov;
    info.body.assign(best.pose.capsules.begin(), best.pose.capsules.begin() + best.pose.count);
    for (std::size_t i = 0; best.sidePosesKnown && i < info.sidePoses.size(); ++i)
        info.sidePoses[i].assign(best.sidePoses[i].capsules.begin(), best.sidePoses[i].capsules.begin() + best.sidePoses[i].count);
    info.weaponIndex = weaponIndex;
    misc.shotDebugAim(info);

    lastAngles = stillTurning ? cmd->viewangles : csgo::Vector{ 0.0f, 0.0f, 0.0f };
    lastCommand = cmd->commandNumber;
    return true;
}
