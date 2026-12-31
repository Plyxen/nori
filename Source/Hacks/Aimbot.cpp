#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <initializer_list>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <tuple>
#include <utility>
#include <vector>

#include "Aimbot.h"
#include "BulletMath.h"
#include "Features.h"
#include "HeadCover.h"
#include "HeldShots.h"
#include "HonestChance.h"
#include "../Config.h"
#include "../InputUtil.h"
#include "../Memory.h"
#include "Misc.h"
#include "ScanOrder.h"
#include "WorldFilter.h"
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

bool Aimbot::freezePeriod(const Memory& memory) noexcept
{
    return *memory.gameRules && csgo::Entity::from(retSpoofGadgets->client, *memory.gameRules).freezePeriod();
}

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

// Much cheaper than a trace that also looks for players and props. False doesn't mean that the line is free.
static bool mapInTheWay(const csgo::EngineTrace& engineTrace, const csgo::Vector& from, const csgo::Vector& to) noexcept
{
    struct MapFilter : csgo::TraceFilter {
        using TraceFilter::TraceFilter;
        int getTraceType() const override { return 1; } // TRACE_WORLD_ONLY
    };
    csgo::Trace trace;
    engineTrace.traceRay({ from, to }, 0x400B, MapFilter{ nullptr }, trace);
    return trace.fraction < 1.0f;
}

static float scaleDamage(float damage, int hitgroup, const csgo::Entity& entity, const csgo::Entity& weapon, const csgo::WeaponInfo& weaponData) noexcept
{
    if (weapon.itemDefinitionIndex() == WeaponId::Taser)
        return damage;
    damage *= hitgroup == HitGroup::Head ? weaponData.headshotMultiplier : HitGroup::getDamageMultiplier(hitgroup);
    return HitGroup::isArmored(hitgroup, entity.hasHelmet()) ? bullet_math::damageThroughArmor(damage, weaponData.armorRatio, entity.armor()) : damage;
}

struct ScanResult {
    float damage = 0.0f;
    int hitgroup = 0;
    bool throughWall = false;
    bool unfinished = false; // there was a wall, and no time left for it
    bool stoppedByWorld = false; // the first thing in the way doesn't move
};

// Finding the other side of a wall takes about 0.1 ms, a free line a hundredth of that. With a few enemies behind walls
// hundreds of them per tick would bring the game to a standstill, so the walls of a tick are counted. Some take much
// longer than others, so there is a time limit as well.
struct WallBudget {
    using Clock = std::chrono::steady_clock;

    int left;
    Clock::time_point until = Clock::time_point::max();
    bool ranOut = false;

    [[nodiscard]] bool take() noexcept
    {
        if (left <= 0 || (until != Clock::time_point::max() && Clock::now() >= until)) {
            ranOut = true;
            return false;
        }
        --left;
        return true;
    }
};

struct WallScan {
    float neededDamage = 1.0f; // less is of no use, so stop as soon as it can't be reached any more
    int expectedHitgroup = HitGroup::Head; // the one at the point, or the one that takes the most damage if that isn't sure
    bool allowed = true;
    WallBudget* budget = nullptr;
};

// Damage of a bullet to the point. pastHitgroup is the hitgroup at the point if the player was there in the past, or -1.
static ScanResult scanDamage(const EngineInterfaces& engineInterfaces, const OtherInterfaces& interfaces, const Memory& memory, const csgo::Entity& entity, const csgo::Entity& weapon, const csgo::WeaponInfo& weaponData, const csgo::Vector& eyePosition, const csgo::Vector& point, int pastHitgroup, const WorldFilter& worldFilter, bool allowFriendlyFire, const WallScan& walls) noexcept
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
            result.hitgroup = pastHitgroup;
            return result;
        }

        if (trace.fraction == 1.0f)
            return result;

        if (trace.entity == entity.getPOD() && trace.hitgroup > HitGroup::Generic && trace.hitgroup <= HitGroup::RightLeg) {
            result.damage = scaleDamage(damage, trace.hitgroup, entity, weapon, weaponData);
            result.hitgroup = trace.hitgroup;
            return result;
        }

        if (!allowFriendlyFire && trace.entity) {
            if (const auto inTheWay = csgo::Entity::from(retSpoofGadgets->client, trace.entity); inTheWay.isPlayer() && !localPlayer.get().isOtherEnemy(memory, inTheWay))
                return result;
        }

        const auto surfaceData = interfaces.getPhysicsSurfaceProps().getSurfaceData(trace.surface.surfaceProps);
        if (!surfaceData || surfaceData->penetrationmodifier < 0.1f || weaponData.penetration <= 0.0f)
            return result;

        if (!result.throughWall)
            result.stoppedByWorld = trace.entity == worldFilter.world;
        result.throughWall = true;
        // the least a wall takes away, see handleBulletPenetration
        const float mostLeft = damage * (surfaceData->material == 71 || surfaceData->material == 89 ? 0.95f : 0.84f);
        if (!walls.allowed || scaleDamage(mostLeft, walls.expectedHitgroup, entity, weapon, weaponData) < walls.neededDamage)
            return result;
        if (walls.budget && !walls.budget->take()) {
            result.unfinished = true;
            return result;
        }

        damage = handleBulletPenetration(interfaces, memory, surfaceData, trace, direction, start, weaponData.penetration, damage);
    }
    return result;
}

int Aimbot::coveredSide(const EngineInterfaces& engineInterfaces, const ClientInterfaces& clientInterfaces, const OtherInterfaces& interfaces, const Memory& memory, csgo::EntityPOD* enemy, const csgo::Vector& peekWay) noexcept
{
    const auto player = localPlayer.get();
    const auto shooter = csgo::Entity::from(retSpoofGadgets->client, enemy);
    const auto from = shooter.getEyePosition();
    const auto eyes = player.getEyePosition();
    const auto toTheLeft = csgo::Vector::fromAngle({ 0.0f, (from - eyes).toAngle().y + 90.0f, 0.0f });
    const float health = static_cast<float>((std::max)(player.health(), 1));

    const auto weapon = csgo::Entity::from(retSpoofGadgets->client, shooter.getActiveWeapon());
    const auto weaponData = weapon.getPOD() != nullptr && weapon.isGun() ? weapon.getWeaponData() : nullptr;
    const WorldFilter worldFilter{ clientInterfaces, engineInterfaces.getEngine().getMaxClients() };
    // at 128 tick the search for a place to peek from can take most of the tick already. Without an answer the side stays for a moment.
    const auto now = WallBudget::Clock::now();
    const auto time = std::chrono::microseconds{ static_cast<int>(memory.globalVars->intervalPerTick * 125000.0f) };
    WallBudget budget{ .left = 12, .until = now + time };
    // Where they would step out to gets its own share, or there would be nothing left for the rest
    WallBudget stepBudget{ .left = 8, .until = now + time / 2 };

    const auto damageFrom = [&](const csgo::Vector& place, float offset, WallBudget& walls) noexcept {
        const auto head = eyes + toTheLeft * offset;
        if (!weaponData) { // a knife or a grenade now, so all that counts is whether they can see it
            csgo::Trace trace;
            engineInterfaces.engineTrace().traceRay({ place, head }, 0x4600400B, worldFilter, trace);
            return trace.fraction < 1.0f ? 0.0f : health;
        }
        const auto scan = scanDamage(engineInterfaces, interfaces, memory, player, weapon, *weaponData, place, head, HitGroup::Head, worldFilter, true, { .neededDamage = health * head_cover::harmless, .budget = &walls });
        return scan.unfinished ? health : scan.damage; // not looked at to the end is not safe
    };

    // the places next to them they can get to, only looked for if they are needed
    std::array<csgo::Vector, 2> places;
    int placeCount = -1;
    const auto steppedOut = [&](float offset) noexcept {
        if (placeCount < 0) {
            placeCount = 0;
            for (const float way : { head_cover::stepOut, -head_cover::stepOut }) {
                constexpr float halfWidth = 16.0f; // of a player, a wall stops them that much earlier
                csgo::Trace trace;
                engineInterfaces.engineTrace().traceRay({ from, from + toTheLeft * (way + std::copysign(halfWidth, way)) }, 0x201400B, worldFilter, trace);
                const float free = trace.fraction * (head_cover::stepOut + halfWidth) - halfWidth;
                if (free >= halfWidth) // less is almost where they are
                    places[placeCount++] = from + toTheLeft * std::copysign(free, way);
            }
        }
        float most = placeCount > 0 ? 0.0f : NAN;
        for (int i = 0; i < placeCount && most < health; ++i)
            most = (std::max)(most, damageFrom(places[i], offset, stepBudget));
        return stepBudget.ranOut ? NAN : most;
    };

    const int side = head_cover::find(health, [&](float offset) noexcept { return damageFrom(from, offset, budget); }, steppedOut,
        head_cover::awayFrom(peekWay.x * toTheLeft.x + peekWay.y * toTheLeft.y));
    return budget.ranOut ? 0 : side; // maybe only the side that was looked at first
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
        float exactTime = -1.0f;      // ... but exactly in the update with this simulation time, see resolver::Player::exactUpdate()

        // The hitboxes the game has for them are somewhere else
        [[nodiscard]] bool differsFromScreen() const noexcept { return simulationTime >= 0.0f || exactTime >= 0.0f; }

        [[nodiscard]] std::span<const HitboxCapsule> parts() const noexcept { return { capsules.data(), static_cast<std::size_t>(count) }; }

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
    };

    struct Target {
        csgo::EntityPOD* entity = nullptr;
        int index = 0;
        AimPoint point;
        Pose pose;
        float fov = 0.0f;
        float score = 0.0f;
        float damage = 0.0f;
        int hitgroup = 0; // the one the damage is for
        float neededDamage = 0.0f;
        std::array<Pose, 3> sidePoses;
        bool sidePosesKnown = false;
        honest_chance::Ready ready = honest_chance::Ready::No; // likely enough to hit already, not only once we are more accurate
        float overall = 0.0f; // the chance to hit over all sides their body can be on
        bool lookedUp = false; // the pose is from the moment they looked at somebody to shoot
        float lookedUpPitch = 0.0f;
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

struct LastShot {
    float ago = 1000.0f; // seconds
    float cycletime = 0.0f;
};

static LastShot lastShotOf(const csgo::Entity& player, float now) noexcept
{
    const auto weapon = csgo::Entity::from(retSpoofGadgets->client, player.getActiveWeapon());
    const auto data = weapon.getPOD() != nullptr && weapon.isGun() ? weapon.getWeaponData() : nullptr;
    if (!data || weapon.lastShotTime() > now)
        return { };
    return { now - weapon.lastShotTime(), data->cycletime };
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

using AimPoints = std::array<AimPoint, 4>;

// A player who didn't move had the same pose before
static bool samePose(const Pose& first, const Pose& second) noexcept
{
    if (first.count != second.count)
        return false;
    for (int i = 0; i < first.count; ++i) {
        if ((first.capsules[i].start - second.capsules[i].start).length() > 0.5f || (first.capsules[i].end - second.capsules[i].end).length() > 0.5f)
            return false;
    }
    return true;
}

static int makePoints(const HitboxCapsule& capsule, const Pose& pose, const csgo::Vector& eyePosition, int multipoint, AimPoints& points) noexcept
{
    const auto center = capsule.center();
    const bool isHead = capsule.hitbox == static_cast<int>(Hitbox::Head);
    int count = 0;

    // The own shoulders or back may cover the head of somebody who looks down
    if (isHead && bullet_math::hitgroupOnRay(eyePosition, bullet_math::unit(center - eyePosition), pose.parts()) != capsule.hitgroup) {
        if (const auto exposed = bullet_math::mostExposedPoint(eyePosition, capsule, pose.parts()); exposed.margin > 0.0f)
            points[count++] = { exposed.position, capsule.hitbox };
    }
    points[count++] = { center, capsule.hitbox };
    if (multipoint <= 0 || (isHead && count == 2))
        return count;

    const float offset = capsule.radius * std::clamp(multipoint, 0, 95) / 100.0f;
    const auto side = bullet_math::unit(bullet_math::cross(center - eyePosition, { 0.0f, 0.0f, 1.0f })) * offset;
    points[count++] = { center + side, capsule.hitbox };
    points[count++] = { center - side, capsule.hitbox };
    if (isHead)
        points[count++] = { (capsule.start.z > capsule.end.z ? capsule.start : capsule.end) + csgo::Vector{ 0.0f, 0.0f, offset }, capsule.hitbox };
    return count;
}

// Where bullets didn't get through a wall. As long as nobody moves much it stays that way.
struct BlockedPoint {
    csgo::Vector eyes{ }, point{ };
    float time = 0.0f; // 0: never. All zeros, so that the table takes no space in the DLL.
    float neededDamage = 0.0f;
    bool byWorld = false;

    // nothing has moved since the line was last looked at, so it can be left out for a few ticks
    [[nodiscard]] bool sameLine(const csgo::Vector& eyesNow, const csgo::Vector& pointNow, float needed, float now) const noexcept
    {
        const float age = now - time;
        return byWorld && time > 0.0f && age >= 0.0f && age < 0.06f && needed >= neededDamage && (eyesNow - eyes).length() < 0.25f && (pointNow - point).length() < 0.25f;
    }

    [[nodiscard]] bool stillBlocked(const csgo::Vector& eyesNow, const csgo::Vector& pointNow, float needed, float now, bool important) const noexcept
    {
        const float age = now - time;
        if (time <= 0.0f || age < 0.0f || needed < neededDamage)
            return false;
        const float moved = (std::max)((eyesNow - eyes).length(), (pointNow - point).length());
        return moved < 0.5f ? age < 0.5f : !important && moved < 8.0f && age < 0.06f;
    }
};

using BlockedPoints = std::array<std::array<std::array<BlockedPoint, std::tuple_size_v<AimPoints>>, static_cast<std::size_t>(Hitbox::Max)>, 4>; // pose, hitbox, point
static std::array<BlockedPoints, 65> blockedPoints;
static std::array<std::array<float, 4>, 65> lastHittable; // time, by player and pose

static std::array<Aimbot::LastLook, 65> lastLooks;

Aimbot::LastLook Aimbot::lastLookAt(int player) noexcept
{
    return player > 0 && player < static_cast<int>(lastLooks.size()) ? lastLooks[player] : LastLook{ };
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
    aboutToShow = false;
    holdingBack = false;
    oldPositionSpot.reset();
    searchMs = 0.0f;
    leftForLater = false;
    leftOutAtCorner = false;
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

    // For the shot log: why nothing is fired although somebody can be seen. Only if it is the aimbot's turn to shoot.
    const bool logHeldBack = misc.eventLogEnabled() && canFire && cfg.autoShot && (!config.aimbotOnKey || keyPressed) && !freezePeriod(memory);
    const auto inSight = [&](const csgo::Entity& entity) noexcept {
        const auto eyes = localPlayer.get().getEyePosition();
        const auto head = entity.getEyePosition();
        return !mapInTheWay(engineInterfaces.engineTrace(), eyes, head) || !mapInTheWay(engineInterfaces.engineTrace(), eyes, head - csgo::Vector{ 0.0f, 0.0f, 18.0f });
    };
    const auto heldBackFromAll = [&](held_shots::Reason reason, float value = -1.0f, float needed = -1.0f) noexcept {
        for (int i = 1; logHeldBack && i <= engineInterfaces.getEngine().getMaxClients(); ++i) {
            const auto entity = csgo::Entity::from(retSpoofGadgets->client, clientInterfaces.getEntityList().getEntity(i));
            if (entity.getPOD() != nullptr && entity.getPOD() != localPlayer.get().getPOD() && !entity.getNetworkable().isDormant() && entity.isAlive() && entity.isOtherEnemy(memory, localPlayer.get()) && !entity.gunGameImmunity() && inSight(entity))
                misc.heldBack({ i, reason, value, needed });
        }
    };

    if (!cfg.ignoreFlash && localPlayer.get().isFlashed()) {
        heldBackFromAll(held_shots::Reason::Flashed);
        return false;
    }

    if (config.aimbotOnKey && !keyPressed)
        return false;

    if (!(cmd->buttons & csgo::UserCmd::IN_ATTACK) && !cfg.autoShot && !cfg.aimlock)
        return false;

    const auto weaponData = activeWeapon.getWeaponData();
    const float inaccuracy = activeWeapon.getInaccuracy();
    if (!weaponData || inaccuracy > cfg.maxAimInaccuracy) {
        heldBackFromAll(held_shots::Reason::Inaccuracy, inaccuracy, cfg.maxAimInaccuracy);
        return false;
    }

    const bool needsScope = activeWeapon.isSniperRifle() && !localPlayer.get().isScoped();
    // After a scoped shot the game zooms in again by itself when the next bullet is ready. Pressing the button in the
    // same moment zooms out instead, and then the scope can't be used for 0.3 seconds.
    const bool scopeReturns = needsScope && localPlayer.get().resumeZoom() && now - activeWeapon.nextPrimaryAttack() < 0.2f;
    const bool willScope = needsScope && cfg.autoScope && !scopeReturns;
    if (needsScope && cfg.scopedOnly && !willScope) {
        heldBackFromAll(held_shots::Reason::Scope);
        return false;
    }

    const auto eyePosition = localPlayer.get().getEyePosition();
    const float spread = activeWeapon.getSpread();
    // for weapons without recoil too, as getting hit also moves the aim
    const auto aimPunch = localPlayer.get().getAimPunch();
    // Without silent aim the player's view follows the target. Recoil is taken off the shot only,
    // otherwise the crosshair would slide down during a spray, so the view is compared without it.
    const auto viewPunch = cfg.silent ? aimPunch : csgo::Vector{ };

    auto& backtrack = config.getFeatures().backtrack;
    const bool bodyOnly = config.bodyAimKey.isDown();
    const bool overrideDamage = cfg.damageOverride > 0 && config.damageOverrideKey.isDown();
    // Out in the open for a moment most hits are better than none, the head still counts the most. See Misc::backtrackPeekHeld
    // Weaker ones than this only show them where we are, and then the weapon isn't ready.
    constexpr float leastPeekDamage = 20.0f;
    const bool lessDamage = misc.backtrackPeekHeld() && !cfg.killshot;
    const auto leastDamage = [&](float health) noexcept {
        if (overrideDamage)
            return (std::min)(static_cast<float>(cfg.damageOverride), health);
        if (cfg.killshot)
            return health;
        const float least = (std::min)(static_cast<float>(cfg.minDamage), health);
        return lessDamage ? (std::min)(leastPeekDamage, least) : least;
    };
    auto hitboxes = wantedHitboxes(cfg.bone);
    if (bodyOnly) {
        std::erase_if(hitboxes, [](Hitbox hitbox) { return hitbox == Hitbox::Head || hitbox == Hitbox::Neck; });
        if (hitboxes.empty())
            hitboxes = { Hitbox::UpperChest, Hitbox::Thorax, Hitbox::LowerChest, Hitbox::Belly, Hitbox::Pelvis };
    }
    const bool bestDamage = cfg.bone == 1 || bodyOnly;
    // Below 1 if their head most likely isn't where any of our bodies has it
    const auto trustInHead = [&](const csgo::Entity& entity, int index) noexcept {
        return cfg.bodyFirst && misc.resolvedPlayer(index) ? resolver::headTrust(lastShotOf(entity, memory.globalVars->serverTime()).ago) : 1.0f;
    };
    const WorldFilter worldFilter{ clientInterfaces, engineInterfaces.getEngine().getMaxClients() };
    Target best;
    Target bestToWaitFor; // can only be hit once their clock has caught up, see ServerClock

    // the three ways the body can be turned, see resolver::Sides
    std::array<Pose, 3> sidePoses;
    const resolver::Player* resolved = nullptr; // set if the poses are known
    const auto makeSidePoses = [&](const csgo::Entity& entity, int index, csgo::StudioHitboxSet& hitboxSet) noexcept {
        resolved = misc.resolvedPlayer(index);
        if (!resolved)
            return;
        csgo::matrix3x4 bones[MAXSTUDIOBONES];
        const float limit = entity.getMaxDesyncAngle();
        const auto exact = resolved->exactUpdate();
        // the server doesn't go back to an update that is too old, see below
        const auto origin = exact && backtrack.validOnScreen(engineInterfaces.getEngine(), memory, exact->simulationTime) ? backtrack.originAt(index, exact->simulationTime) : std::nullopt;
        const float viewYaw = origin ? exact->eyeYaw : entity.eyeAngles().y;
        for (const int side : { -1, 0, 1 }) {
            const auto turnedPose = [&](float eyeYaw) noexcept -> std::optional<Pose> {
                if (!entity.setupBonesTurned(bones, MAXSTUDIOBONES, BONE_USED_BY_HITBOX, memory.globalVars->currenttime, resolved->bodyYaw(side, viewYaw, limit), viewYaw, eyeYaw))
                    return std::nullopt;
                if (origin) {
                    for (auto& bone : bones)
                        bone.move(*origin - entity.getAbsOrigin());
                }
                auto pose = makePose(bones, hitboxSet, -1.0f);
                if (origin)
                    pose.exactTime = exact->simulationTime;
                return pose;
            };
            auto turned = turnedPose(viewYaw);
            // The server turns their body back to that update, but the head follows where they look when the shot arrives.
            // That can be either side of the jitter. If the two heads are close together, aim between them.
            if (turned && origin && exact->otherYaw != viewYaw) {
                constexpr float tooFarApart = 8.0f; // units, then there is no head between them
                const auto other = turnedPose(exact->otherYaw);
                const auto head = turned->find(Hitbox::Head), otherHead = other ? other->find(Hitbox::Head) : nullptr;
                if (other && other->count == turned->count && head && otherHead && (head->center() - otherHead->center()).length() <= tooFarApart) {
                    for (int i = 0; i < turned->count; ++i) {
                        turned->capsules[i].start = (turned->capsules[i].start + other->capsules[i].start) * 0.5f;
                        turned->capsules[i].end = (turned->capsules[i].end + other->capsules[i].end) * 0.5f;
                    }
                }
            }
            if (!turned) {
                resolved = nullptr;
                return;
            }
            sidePoses[resolver::Player::index(side)] = *turned;
        }
    };

    // The commands have to go out in time, or it feels like a bad connection. While little damage is enough, few walls can be
    // left out early, and that is when it takes the longest.
    const auto partOfTick = [start = WallBudget::Clock::now(), tick = memory.globalVars->intervalPerTick](float part) noexcept {
        return start + std::chrono::microseconds{ static_cast<int>(part * tick * 1'000'000.0f) };
    };
    const auto scanUntil = partOfTick(0.4f), searchUntil = partOfTick(0.55f);
    WallBudget wallBudget{ .left = 36, .until = scanUntil }; // to find out whether somebody can be hit at all, about 0.04 ms each
    WallBudget fullScanBudget{ .left = 80, .until = scanUntil }; // for those who can be hit
    static int scanNumber = 0;
    ++scanNumber;
    if (static WeaponId lastWeapon{ }; std::exchange(lastWeapon, activeWeapon.itemDefinitionIndex()) != activeWeapon.itemDefinitionIndex()) {
        for (auto& player : blockedPoints)
            player = { };
    }

    // Of the bullets that would hit the body for enough damage, how many also get there? The rest are stopped or
    // weakened by a wall, which matters at every corner.
    const auto shareNotBlocked = [&](const csgo::Entity& entity, const csgo::Vector& point, const Pose& pose, float neededDamage, int samples) noexcept {
        const auto forward = bullet_math::unit(point - eyePosition);
        const bullet_math::Sideways sideways{ forward };
        const float distance = (point - eyePosition).length();
        const float damageThere = static_cast<float>(weaponData->damage) * std::pow(weaponData->rangeModifier, distance / 500.0f);
        const auto parts = pose.parts();
        int onBody = 0, arrived = 0;
        for (int i = 0; i < samples; ++i) {
            const auto& sample = bullet_math::spreadSamples()[i];
            const auto way = bullet_math::unit(forward + sideways.right * (sample.inaccuracyX * inaccuracy + sample.spreadX * spread) + sideways.up * (sample.inaccuracyY * inaccuracy + sample.spreadY * spread));
            const int hitgroup = bullet_math::hitgroupOnRay(eyePosition, way, parts);
            if (hitgroup <= 0 || scaleDamage(damageThere, hitgroup, entity, activeWeapon, *weaponData) < neededDamage)
                continue;
            ++onBody;
            arrived += scanDamage(engineInterfaces, interfaces, memory, entity, activeWeapon, *weaponData, eyePosition, eyePosition + way * distance, hitgroup, worldFilter, cfg.friendlyFire, { neededDamage, hitgroup }).damage >= neededDamage ? 1 : 0;
        }
        return onBody ? static_cast<float>(arrived) / static_cast<float>(onBody) : 1.0f;
    };

    // why the player being looked at can't be hit, only for the shot log
    struct {
        bool hittable = false, outsideFov = false, smoke = false;
        float mostDamage = 0.0f, neededDamage = 0.0f;
    } scanned;

    bool nowScannedFully = false; // the current position of this player, with all points and walls
    bool nowWanted = false; // an old position can be hit, so make sure first that the current one can't

    // poseNumber: 0 for now, 1 and 2 for the old positions, and this one for the moment in which they looked up to shoot
    constexpr int lookedUpPose = 3;
    const auto scanPose = [&](const csgo::Entity& entity, int index, const Pose& pose, int poseNumber) noexcept {
        bullet_math::HitgroupChances hitgroupDamage{ }; // compared to each other, 0 is a miss
        for (int i = 1; i < static_cast<int>(hitgroupDamage.size()); ++i)
            hitgroupDamage[i] = scaleDamage(100.0f, i, entity, activeWeapon, *weaponData);

        const float health = static_cast<float>(entity.health());
        const float neededDamage = leastDamage(health);
        // A kill is worth more than the health, as they can't shoot back. With a slow weapon it is worth even more:
        // until the next bullet they are gone or shoot first.
        const float killWorth = 100.0f + 80.0f * std::clamp(weaponData->cycletime, 0.0f, 1.5f);
        bool found = false;

        // Most enemies are behind walls. Free lines are looked at on every tick. Until something of a player can be hit,
        // walls are only tried on every tick for the head and the chest, and the other points take turns. After that
        // every point counts, otherwise it would shoot a leg although the head comes free through the edge of a wall.
        auto& hittableTime = lastHittable[index][poseNumber];
        const bool lookedUp = poseNumber == lookedUpPose;
        const float headTrust = lookedUp ? resolver::lookedUpTrust : trustInHead(entity, index);
        bool everyPoint = hittableTime > 0.0f && now >= hittableTime && now - hittableTime < 0.1f;
        constexpr int turns = 4;
        int pointNumber = scanNumber;

        for (std::size_t hitboxNumber = 0; hitboxNumber < hitboxes.size(); ++hitboxNumber) {
            const auto hitbox = hitboxes[hitboxNumber];
            const auto capsule = pose.find(hitbox);
            if (!capsule || (lookedUp && hitbox != Hitbox::Head)) // the body is easier to hit where it is now
                continue;
            const bool important = hitbox == Hitbox::Head || hitbox == Hitbox::UpperChest || hitboxes.size() == 1;
            bool startAgain = false;

            AimPoints points;
            const int pointCount = makePoints(*capsule, pose, eyePosition, cfg.multipoint, points);
            for (int i = 0; i < pointCount; ++i) {
                const bool turn = everyPoint || important || ++pointNumber % turns == 0;
                const auto& point = points[i];
                const auto angle = calculateRelativeAngle(eyePosition, point.position, cmd->viewangles + viewPunch);
                const float fov = std::hypot(angle.x, angle.y);
                if (fov > cfg.fov || (!bestDamage && best.entity && fov >= best.fov)) {
                    scanned.outsideFov = true;
                    continue;
                }

                auto& blocked = blockedPoints[index][poseNumber][static_cast<std::size_t>(hitbox)][i];
                const float usefulDamage = (std::max)(neededDamage, 1.0f);
                if (!everyPoint && blocked.sameLine(eyePosition, point.position, usefulDamage, now))
                    continue;
                const bool tryWalls = !cfg.visibleOnly && (everyPoint || (turn && !blocked.stillBlocked(eyePosition, point.position, usefulDamage, now, important)));
                if (!tryWalls && mapInTheWay(engineInterfaces.engineTrace(), eyePosition, point.position))
                    continue;

                if (!cfg.ignoreSmoke && memory.lineGoesThroughSmoke(eyePosition, point.position, 1)) {
                    scanned.smoke = true;
                    continue;
                }

                // another part of the body may be in front of the point
                int expectedHitgroup = capsule->hitgroup;
                if (!pose.differsFromScreen()) {
                    if (const int inFront = bullet_math::hitgroupOnRay(eyePosition, bullet_math::unit(point.position - eyePosition), pose.parts()); inFront > 0 && inFront < static_cast<int>(hitgroupDamage.size()) && hitgroupDamage[inFront] > hitgroupDamage[expectedHitgroup])
                        expectedHitgroup = inFront;
                }
                const auto scanFrom = [&](const csgo::Vector& eyes, const WallScan& walls) noexcept {
                    return scanDamage(engineInterfaces, interfaces, memory, entity, activeWeapon, *weaponData, eyes, point.position, pose.differsFromScreen() ? capsule->hitgroup : -1, worldFilter, cfg.friendlyFire, walls);
                };
                auto scan = scanFrom(eyePosition, { usefulDamage, expectedHitgroup, tryWalls, everyPoint ? &fullScanBudget : &wallBudget });
                if (tryWalls && scan.throughWall && !scan.unfinished && scan.damage < usefulDamage)
                    blocked = { eyePosition, point.position, now, usefulDamage, scan.stoppedByWorld };
                if (scan.throughWall && scan.damage >= health) {
                    // At the edge of a wall a small step decides how much of it the bullet goes through, so only count
                    // on the kill if it is one from both sides as well
                    const auto way = bullet_math::unit(point.position - eyePosition);
                    const csgo::Vector sideways{ -way.y, way.x, 0.0f };
                    for (const float step : { -2.5f, -1.0f, 1.0f, 2.5f }) {
                        if (scanFrom(eyePosition + sideways * step, { health, expectedHitgroup }).damage < health) {
                            scan.damage = (std::max)(health - 1.0f, 1.0f); // still a good hit
                            break;
                        }
                    }
                }
                if (scan.damage < 1.0f || scan.damage < neededDamage || (scan.throughWall && cfg.visibleOnly)) {
                    if (!scan.throughWall || !cfg.visibleOnly) {
                        scanned.mostDamage = (std::max)(scanned.mostDamage, scan.damage);
                        scanned.neededDamage = neededDamage;
                    }
                    continue;
                }

                hittableTime = now;
                scanned.hittable = true;
                if (poseNumber > 0 && !nowScannedFully) {
                    nowWanted = true;
                    return false;
                }
                if (!everyPoint) {
                    startAgain = true;
                    break;
                }

                // what a bullet is worth: the health it takes, more if it kills, by how likely it is to hit there
                const float damageScale = scan.damage / (std::max)(hitgroupDamage[scan.hitgroup], 1.0f);
                // with the position error the edge of a hitbox is worth less than its middle
                const float uncertainty = inaccuracy + bullet_math::positionError / (std::max)((point.position - eyePosition).length(), 1.0f);
                const auto chancesIn = [&](const Pose& bodyPose) { return bullet_math::hitgroupChances(eyePosition, point.position, uncertainty, spread, bodyPose.parts(), 32); };
                const auto worth = [&](const bullet_math::HitgroupChances& chances) {
                    float result = 0.0f;
                    for (std::size_t group = 1; group < chances.size(); ++group) {
                        const float damage = hitgroupDamage[group] * damageScale;
                        result += chances[group] * (group == static_cast<std::size_t>(HitGroup::Head) ? headTrust : 1.0f) * ((std::min)(damage, health) / health * 100.0f + (damage >= health ? killWorth : 0.0f));
                    }
                    return result;
                };

                const auto chances = chancesIn(pose);
                const auto withEnoughDamage = [&](const bullet_math::HitgroupChances& chances) { // how many bullets do the wanted damage
                    float result = 0.0f;
                    for (std::size_t group = 1; group < chances.size(); ++group)
                        result += hitgroupDamage[group] * damageScale >= neededDamage - 0.01f ? chances[group] : 0.0f;
                    return result;
                };
                const float enough = withEnoughDamage(chances);
                float overall = enough;

                float value = worth(chances);
                if (resolved) {
                    // the point is worth less if it would only hit with the body on the side we believe in
                    const auto weights = honest_chance::weights(resolved->probability);
                    const auto believed = resolver::Player::index(resolved->side);
                    value *= resolved->probability[believed];
                    overall *= weights[believed];
                    for (const int side : { -1, 0, 1 }) {
                        if (side == resolved->side)
                            continue;
                        const auto otherChances = chancesIn(sidePoses[resolver::Player::index(side)]);
                        value += resolved->probability[resolver::Player::index(side)] * worth(otherChances);
                        overall += weights[resolver::Player::index(side)] * withEnoughDamage(otherChances);
                    }
                } else if (headTrust < 1.0f && !lookedUp && hitgroupDamage[HitGroup::Head] * damageScale >= neededDamage - 0.01f) {
                    overall -= chances[HitGroup::Head] * (1.0f - headTrust); // an old position, the sides aren't known there
                }
                // A point that hits wherever their body is comes before one for which we have to be right. Not after their own
                // shot, as the head is where they looked then, and not if little damage is enough: a hand isn't better than a head.
                const bool sideMatters = headTrust < 1.0f && !lookedUp && !lessDamage && !overrideDamage;
                const auto readyWith = [&](float share) {
                    return honest_chance::ready(enough * share, (sideMatters ? overall : enough) * share, static_cast<float>(cfg.hitChance) / 100.0f);
                };
                auto ready = readyWith(1.0f);
                // Between now and the moment they looked up the score decides, as nobody has to be right about the side there
                const auto notBetter = [&](float score) {
                    if (!bestDamage || !best.entity)
                        return false;
                    const bool byScore = ready == best.ready || (lookedUp != best.lookedUp && (std::min)(ready, best.ready) != honest_chance::Ready::No);
                    return byScore ? score <= best.score : ready < best.ready;
                };
                float score = value - fov * 0.05f;
                if (notBetter(score))
                    continue;
                float share = 1.0f;
                if (canFire && ready != honest_chance::Ready::No && cfg.hitChance > 0) { // takes many traces, so only for points that are good otherwise
                    share = shareNotBlocked(entity, point.position, pose, neededDamage, 12);
                    ready = readyWith(share);
                    score = value * share - fov * 0.05f;
                    if (notBetter(score))
                        continue;
                }

                best = { entity.getPOD(), index, point, pose, fov, score, scan.damage, scan.hitgroup, neededDamage, sidePoses, resolved != nullptr, ready, overall * share, lookedUp };
                found = true;
                if (!bestDamage && cfg.bone) // the other points are only for when the middle is covered
                    break;
            }
            if (startAgain) {
                everyPoint = true;
                hitboxNumber = static_cast<std::size_t>(-1);
            }
        }
        if (poseNumber == 0)
            nowScannedFully = everyPoint;
        return found;
    };

    // Where will we be when we are slow enough to shoot? If somebody can be hit from there, it is time to slow down.
    const auto velocity = localPlayer.get().velocity();
    const float speed = velocity.length2D();
    const bool lookAhead = misc.earlyStopEnabled() && canFire && cfg.autoShot && speed > 20.0f && localPlayer.get().isOnGround();
    csgo::Vector eyeAhead{ };
    float timeAhead = 0.0f;
    if (lookAhead) {
        const float tick = memory.globalVars->intervalPerTick;
        const float limit = bullet_math::accurateSpeed(localPlayer.get().isScoped() ? weaponData->maxSpeedAlt : weaponData->maxSpeed);
        const auto stop = bullet_math::braking(speed, limit, tick);
        // two more ticks of the current speed, and keep looking a little ahead once we are slow
        const float distance = (std::max)(stop.distance + speed * tick * 2.0f, 12.0f);
        timeAhead = stop.time + tick * 2.0f;
        const auto there = eyePosition + csgo::Vector{ velocity.x, velocity.y, 0.0f } * (distance / speed);
        csgo::Trace trace;
        engineInterfaces.engineTrace().traceRay({ eyePosition, there }, 0x46004003, worldFilter, trace);
        eyeAhead = eyePosition + (there - eyePosition) * trace.fraction;
    }

    const auto hittableAhead = [&](const csgo::Entity& entity, const Pose& pose) noexcept {
        const float health = static_cast<float>(entity.health());
        const float neededDamage = leastDamage(health);
        const auto moved = entity.velocity() * timeAhead;
        for (const auto hitbox : { Hitbox::Head, Hitbox::UpperChest, Hitbox::Pelvis }) {
            const auto capsule = std::find(hitboxes.begin(), hitboxes.end(), hitbox) != hitboxes.end() ? pose.find(hitbox) : nullptr;
            if (!capsule)
                continue;
            const auto scan = scanDamage(engineInterfaces, interfaces, memory, entity, activeWeapon, *weaponData, eyeAhead, capsule->center() + moved, capsule->hitgroup, worldFilter, cfg.friendlyFire, { neededDamage, capsule->hitgroup, !cfg.visibleOnly, &wallBudget });
            if (scan.damage >= 1.0f && scan.damage >= neededDamage && !(scan.throughWall && cfg.visibleOnly))
                return true;
        }
        return false;
    };

    // The server lets us hit people where they were up to 0.2 seconds ago. If they went back behind the corner, a small
    // step out can be enough to see that place, while they don't see us.
    const auto peekFrom = canFire && cfg.autoShot && localPlayer.get().isOnGround() ? misc.backtrackPeekStart() : std::nullopt;
    float shortestStep = std::numeric_limits<float>::max();
    constexpr int spotWalls = 40;
    WallBudget spotWallBudget{ .left = spotWalls, .until = searchUntil };
    const auto findBacktrackSpot = [&](const csgo::Entity& entity, int index, const Pose& poseNow, const csgo::StudioHitboxSet& hitboxSet, const std::deque<Backtrack::Record>& records) noexcept {
        constexpr float stepSize = 2.0f, furthest = 24.0f; // further out the old position is gone before we can shoot
        const auto& trace = engineInterfaces.engineTrace();
        const auto origin = localPlayer.get().getAbsOrigin();
        const auto eyeHeight = eyePosition - origin;
        const auto way = entity.getAbsOrigin() - *peekFrom;
        const float distance = way.length2D();
        if (distance < 50.0f)
            return;
        const csgo::Vector sideways{ -way.y / distance, way.x / distance, 0.0f };

        const auto blocked = [&](const csgo::Vector& from, const csgo::Vector& to) noexcept {
            csgo::Trace result;
            trace.traceRay({ from, to }, 0x46004003, worldFilter, result);
            return result.fraction < 0.99f;
        };

        // The poses to look for a line to. Somebody who stands still has only one.
        std::array<std::optional<Pose>, 4> oldPoses;
        for (std::size_t i = 0; i < oldPoses.size(); ++i) {
            const auto& record = records[std::array{ records.size() * 2 / 3, records.size() / 2, records.size() / 3, records.size() / 6 }[i]];
            oldPoses[i] = makePose(record.matrix, const_cast<csgo::StudioHitboxSet&>(hitboxSet), record.simulationTime);
            if (samePose(poseNow, *oldPoses[i]) || std::any_of(oldPoses.begin(), oldPoses.begin() + i, [&](const auto& other) { return other && other->simulationTime == oldPoses[i]->simulationTime; }))
                oldPoses[i].reset();
        }

        const float health = static_cast<float>(entity.health());
        const float neededDamage = leastDamage(health);
        const auto theirEyes = entity.getAbsOrigin() + csgo::Vector{ 0.0f, 0.0f, 64.0f };
        const auto theirShot = lastShotOf(entity, now);
        const auto cantShoot = [&](float arrival) noexcept { return theirShot.cycletime - theirShot.ago > arrival + 0.15f; };
        const auto hiddenFrom = [&](const csgo::Vector& eyes, const csgo::Vector& eyesThere) noexcept {
            return blocked(eyes, eyesThere) && blocked(eyes, eyesThere - csgo::Vector{ 0.0f, 0.0f, 18.0f });
        };
        // The side of the head and the shoulder come around the corner before the eyes do
        const auto bodyHiddenFrom = [&](const csgo::Vector& eyes, const csgo::Vector& eyesThere, float direction) noexcept {
            const csgo::Vector down{ 0.0f, 0.0f, 1.0f };
            return blocked(eyes, eyesThere + sideways * (direction * 9.0f)) && blocked(eyes, eyesThere + sideways * (direction * 13.0f) - down * 16.0f)
                && blocked(eyes, eyesThere + sideways * (direction * 11.0f) - down * 30.0f) && hiddenFrom(eyes, eyesThere);
        };

        // The way out takes most of the time in which the old position can be hit. So while they are still out, already
        // go as far as they can't see us, and only the last bit is left to do when they turn back.
        const auto staysHidden = [&](const csgo::Vector& spot, float direction) noexcept {
            for (const float later : { 0.0f, 0.1f, 0.2f }) {
                if (!bodyHiddenFrom(theirEyes + entity.velocity() * later, spot + eyeHeight, direction))
                    return false;
            }
            return true;
        };

        // Waiting only makes sense in cover. If they can hit us here in a moment, be quick instead.
        // Only asked when there is something to hit, as this takes a while.
        const auto isCovered = [&]() noexcept {
            for (const float direction : { -1.0f, 1.0f }) {
                if (!staysHidden(*peekFrom, direction))
                    return false;
            }
            // a thin wall is no cover either, our own weapon has to do for theirs
            WallBudget coverBudget{ .left = 6 };
            for (const float later : { 0.0f, 0.1f, 0.2f }) {
                const auto chest = *peekFrom + eyeHeight - csgo::Vector{ 0.0f, 0.0f, 16.0f };
                if (scanDamage(engineInterfaces, interfaces, memory, localPlayer.get(), activeWeapon, *weaponData, theirEyes + entity.velocity() * later, chest, HitGroup::Chest, worldFilter, false, { .neededDamage = 10.0f, .expectedHitgroup = HitGroup::Chest, .budget = &coverBudget }).damage >= 10.0f || coverBudget.ranOut)
                    return false;
            }
            return true;
        };
        std::optional<bool> coveredNow;
        const auto covered = [&]() noexcept {
            if (!coveredNow)
                coveredNow = isCovered();
            return *coveredNow;
        };
        // There isn't enough time to look through the walls from every step, and the first ones would take all of it. So a
        // few steps at a time, and always the one we are going to.
        constexpr int wallTurns = 6;
        static std::array<int, 65> wallTurnOf{ };
        auto& wallTurn = wallTurnOf[index];
        const bool allWallsLeft = spotWallBudget.left == spotWalls;
        // On one side the way often leads deeper into cover, where every line ends in the wall. It must not take the walls
        // of the other side, nor of the step we are going to.
        const bool going = lastSpot.index == index && now >= lastSpot.time && now - lastSpot.time < 0.12f;
        const int wallsHere = (std::max)(spotWallBudget.left, 0), wallsForSpot = going ? wallsHere / 2 : 0;
        WallBudget goingBudget{ .left = wallsForSpot, .until = searchUntil };
        std::array<WallBudget, 2> sideBudgets;
        sideBudgets.fill({ .left = (wallsHere - wallsForSpot) / 2, .until = searchUntil });
        std::optional<csgo::Vector> waitingSpot, unsureSpot;
        float waitingStep = std::numeric_limits<float>::max();
        for (const float direction : { -1.0f, 1.0f }) {
            // the furthest place up to this step where we stay hidden, if we are hidden from the first one on
            std::optional<csgo::Vector> hiddenSpot;
            float hiddenChecked = 0.0f;
            const auto lastHidden = [&](float upTo) noexcept -> const std::optional<csgo::Vector>& {
                while (hiddenChecked < upTo) {
                    hiddenChecked += stepSize;
                    if (hiddenChecked > stepSize && !hiddenSpot)
                        continue;
                    if (const auto place = *peekFrom + sideways * (direction * hiddenChecked); staysHidden(place, direction))
                        hiddenSpot = place;
                }
                return hiddenSpot;
            };
            for (float step = stepSize; step <= furthest && step < shortestStep; step += stepSize) {
                const auto spot = *peekFrom + sideways * (direction * step);
                const auto eyesThere = spot + eyeHeight;
                if (blocked(*peekFrom + eyeHeight, eyesThere) || blocked(*peekFrom + csgo::Vector{ 0.0f, 0.0f, 20.0f }, spot + csgo::Vector{ 0.0f, 0.0f, 20.0f }))
                    break; // a wall

                // by the time we are there they have moved on
                const float arrival = bullet_math::timeToStep((spot - origin).length2D());
                const auto theirEyesThen = theirEyes + entity.velocity() * arrival;
                if (blocked(theirEyes, theirEyesThen) && entity.velocity().length2D() > 5.0f)
                    continue; // running against a wall, so we don't know where they will be
                // They shouldn't be able to see us at any moment on the way there
                const auto seenOnTheWay = [&]() noexcept {
                    for (const float part : { 0.35f, 0.7f, 1.0f }) {
                        // half of the time for speeding up, half for slowing down
                        const float walked = part < 0.5f ? 2.0f * part * part : 1.0f - 2.0f * (1.0f - part) * (1.0f - part);
                        if (!hiddenFrom(theirEyes + entity.velocity() * (arrival * part), origin + (spot - origin) * walked + eyeHeight))
                            return true;
                    }
                    // Nor while we shoot and turn around. So this waits until they are on their way back, and then hits an old position.
                    return covered() && !bodyHiddenFrom(theirEyes + entity.velocity() * (arrival + 0.1f), eyesThere, direction);
                };
                const bool goingHere = going && (lastSpot.position - spot).length2D() < 1.0f;
                auto& walls = goingHere ? goingBudget : sideBudgets[direction > 0.0f ? 1 : 0];
                const bool throughWalls = !cfg.visibleOnly && !walls.ranOut && (goingHere || (static_cast<int>(step / stepSize) + wallTurn) % wallTurns == 0);
                enum class Line { None, Unsure, Good };
                const auto lineTo = [&](const Pose& pose) noexcept {
                    auto best = Line::None;
                    for (const auto hitbox : { Hitbox::Head, Hitbox::UpperChest, Hitbox::Belly }) {
                        const auto capsule = std::find(hitboxes.begin(), hitboxes.end(), hitbox) != hitboxes.end() ? pose.find(hitbox) : nullptr;
                        if (!capsule)
                            continue;
                        const auto enoughFrom = [&](const csgo::Vector& from) noexcept {
                            const auto scan = scanDamage(engineInterfaces, interfaces, memory, entity, activeWeapon, *weaponData, from, capsule->center(), capsule->hitgroup, worldFilter, cfg.friendlyFire, { neededDamage, capsule->hitgroup, throughWalls, &walls });
                            return scan.damage >= 1.0f && scan.damage >= neededDamage && !(scan.throughWall && cfg.visibleOnly);
                        };
                        if (!enoughFrom(eyesThere))
                            continue;
                        if (enoughFrom(eyesThere - sideways * (direction * 3.0f)))
                            return Line::Good;
                        best = Line::Unsure;
                    }
                    return best;
                };

                const auto bestLine = [&]() noexcept {
                    // where they are now will be an old position as well
                    auto best = backtrack.clockTurnedBack(index) ? Line::None : lineTo(poseNow);
                    for (std::size_t i = 0; i < oldPoses.size() && best != Line::Good; ++i) {
                        if (oldPoses[i] && backtrack.valid(engineInterfaces.getEngine(), memory, oldPoses[i]->simulationTime - arrival))
                            best = (std::max)(best, lineTo(*oldPoses[i]));
                    }
                    return best;
                };
                // Without walls to look through, a line is quicker to check than whether they see us
                std::optional<Line> knownLine;
                if (!throughWalls && *(knownLine = bestLine()) == Line::None)
                    continue;
                const bool seen = !cantShoot(arrival + 0.1f) && seenOnTheWay();
                if (seen && (!covered() || !lastHidden(step) || step >= waitingStep))
                    continue;
                const auto line = knownLine ? *knownLine : bestLine();
                // Where the line just comes free of the corner, a bullet that drifts a little gets stuck in it. So go on
                // to where there is some room, and take this only if there is no such place.
                if (line == Line::Unsure && !seen && !unsureSpot)
                    unsureSpot = spot;
                if (line != Line::Good)
                    continue;
                if (seen) {
                    waitingStep = step;
                    waitingSpot = lastHidden(step);
                } else {
                    shortestStep = step;
                    oldPositionSpot = spot;
                    lastSpot = { spot, index, now };
                    break;
                }
            }
        }

        const bool ranOut = goingBudget.ranOut || sideBudgets[0].ranOut || sideBudgets[1].ranOut;
        const int wallsTaken = wallsForSpot + 2 * ((wallsHere - wallsForSpot) / 2) - goingBudget.left - sideBudgets[0].left - sideBudgets[1].left;
        spotWallBudget.left -= wallsTaken;
        spotWallBudget.ranOut |= ranOut;
        if (!ranOut || (allWallsLeft && wallsTaken > 0)) // otherwise the same steps again
            wallTurn = (wallTurn + 1) % wallTurns;

        // Don't turn around halfway because of a moment in which their movement can't be predicted
        if (!oldPositionSpot && lastSpot.index == index && now >= lastSpot.time && now - lastSpot.time < 0.12f && (cantShoot(0.0f) || hiddenFrom(theirEyes, lastSpot.position + eyeHeight)))
            oldPositionSpot = lastSpot.position;
        if (!oldPositionSpot && waitingSpot)
            oldPositionSpot = waitingSpot;
        if (!oldPositionSpot && unsureSpot)
            oldPositionSpot = unsureSpot;
    };

    const auto logNotHittable = [&](const csgo::Entity& entity, int index) noexcept {
        // it could be hit, but somebody else is the better target, or the walls weren't all looked at
        if (!logHeldBack || scanned.hittable || wallBudget.ranOut || fullScanBudget.ranOut || !inSight(entity))
            return;
        if (scanned.mostDamage >= 1.0f)
            misc.heldBack({ index, held_shots::Reason::Damage, scanned.mostDamage, scanned.neededDamage });
        else if (scanned.smoke)
            misc.heldBack({ index, held_shots::Reason::Smoke });
        else if (!scanned.outsideFov) // that is where the player looks
            misc.heldBack({ index, held_shots::Reason::NoLine });
    };

    // who comes first gets the walls of this tick
    static scan_order::Order order;
    const int maxPlayers = (std::min)(engineInterfaces.getEngine().getMaxClients(), static_cast<int>(blockedPoints.size()) - 1);

    // Somebody at the edge of a corner has to be found on this tick, not when it is their turn: they look for us as well.
    std::array<scan_order::Candidate, std::tuple_size_v<decltype(blockedPoints)>> candidates;
    int candidateCount = 0;
    for (int i = 1; i <= maxPlayers; ++i) {
        const auto entity = csgo::Entity::from(retSpoofGadgets->client, clientInterfaces.getEntityList().getEntity(i));
        if (entity.getPOD() == nullptr || entity.getPOD() == localPlayer.get().getPOD() || entity.getNetworkable().isDormant() || !entity.isAlive()
            || (!entity.isOtherEnemy(memory, localPlayer.get()) && !cfg.friendlyFire) || entity.gunGameImmunity() || entity.health() <= 0)
            continue;

        const auto head = entity.getEyePosition();
        csgo::Trace there, back;
        engineInterfaces.engineTrace().traceRay({ eyePosition, head }, 0x600400B, worldFilter, there);
        if (there.fraction < 1.0f)
            engineInterfaces.engineTrace().traceRay({ head, eyePosition }, 0x600400B, worldFilter, back);
        const bool lately = std::any_of(lastHittable[i].begin(), lastHittable[i].end(), [now](float time) { return time > 0.0f && now >= time && now - time < 0.3f; });
        candidates[candidateCount++] = { i, there.fraction < 1.0f ? (back.endpos - there.endpos).length() : 0.0f, lately };
    }
    order.begin({ candidates.data(), static_cast<std::size_t>(candidateCount) });

    for (int n = 0; n < candidateCount; ++n) {
        const int i = candidates[n].index;
        order.walls(wallBudget.ranOut || fullScanBudget.ranOut); // of the one before, there are many ways out of this loop
        order.next(candidates[n], !wallBudget.ranOut && wallBudget.left > 0 && !fullScanBudget.ranOut, !spotWallBudget.ranOut);
        const auto entity = csgo::Entity::from(retSpoofGadgets->client, clientInterfaces.getEntityList().getEntity(i));

        const auto model = entity.getRenderable().getModel();
        const auto studioModel = model ? engineInterfaces.getModelInfo().getStudioModel(model) : nullptr;
        const auto hitboxSet = studioModel ? studioModel->getHitboxSet(entity.hitboxSet()) : nullptr;
        if (!hitboxSet)
            continue;

        csgo::matrix3x4 bones[MAXSTUDIOBONES];
        if (!entity.setupBones(bones, MAXSTUDIOBONES, BONE_USED_BY_HITBOX, memory.globalVars->currenttime))
            continue;

        auto pose = makePose(bones, *hitboxSet, -1.0f);
        const auto scanNow = [&]() noexcept {
            // Always before the scan, even if nothing can be hit: it makes the game forget the bones it has for them.
            // Without that the traces meet older ones, miss the player, and an old position gets shot instead.
            makeSidePoses(entity, i, *hitboxSet);
            if (resolved && sidePoses[resolver::Player::index(resolved->side)].exactTime >= 0.0f)
                pose = sidePoses[resolver::Player::index(resolved->side)];
            const bool hittable = scanPose(entity, i, pose, 0);
            resolved = nullptr; // the poses are the ones of now, not of the records
            return hittable;
        };
        scanned = { };
        // With their clock turned back only an old position counts. The one on the screen is just to be ready for the moment
        // the server has them there again, and only if there is nobody else.
        const bool clockTurnedBack = backtrack.clockTurnedBack(i);
        if (clockTurnedBack)
            std::swap(best, bestToWaitFor);
        bool hittableNow = scanNow();
        if (clockTurnedBack) {
            std::swap(best, bestToWaitFor);
            nowScannedFully = true; // it doesn't compete with the old ones
        }
        if (misc.eventLogEnabled()) {
            auto& look = lastLooks[i];
            look.time = memory.globalVars->realtime;
            look.wall = candidates[n].wall;
            look.needed = leastDamage(static_cast<float>(entity.health()));
            look.hittable = hittableNow;
            look.finished = !wallBudget.ranOut && !fullScanBudget.ranOut;
            if (n == 0 && !hittableNow && scanNumber % 8 == 1) { // these walls come on top, so only now and then for the first one
                const auto damageAt = [&](Hitbox hitbox) noexcept {
                    const auto capsule = pose.find(hitbox);
                    return capsule ? scanDamage(engineInterfaces, interfaces, memory, entity, activeWeapon, *weaponData, eyePosition, capsule->center(), capsule->hitgroup, worldFilter, cfg.friendlyFire, { }).damage : 0.0f;
                };
                look.damageTime = look.time;
                look.headDamage = damageAt(Hitbox::Head);
                look.bodyDamage = (std::max)(damageAt(Hitbox::UpperChest), damageAt(Hitbox::Pelvis));
            }
        }
        // To shoot they had to look up for a moment. The server goes back to it for a while, and the head is easier to hit
        // there than now, so it also counts if they can be hit now.
        const auto lookedUpRecord = [&]() noexcept -> const Backtrack::Record* {
            const auto player = misc.resolvedPlayer(i);
            const auto time = player ? player->lookedUpAt() : std::nullopt;
            const auto records = time ? backtrack.getRecords(i) : nullptr;
            if (!records || pose.exactTime == *time)
                return nullptr;
            const auto record = std::find_if(records->begin(), records->end(), [&](const Backtrack::Record& r) { return r.simulationTime == *time; });
            constexpr float headUp = 30.0f; // degrees. More if the pose was made when they were on the way back already
            return record != records->end() && std::abs(record->eyePitch) < headUp && backtrack.valid(engineInterfaces.getEngine(), memory, *time) ? &*record : nullptr;
        };
        if (const auto record = lookedUpRecord()) {
            const auto oldPose = makePose(record->matrix, *hitboxSet, record->simulationTime);
            nowWanted = false;
            bool found = scanPose(entity, i, oldPose, lookedUpPose);
            if (nowWanted) {
                lastHittable[i][0] = now; // leads to the full scan
                hittableNow = scanNow() || hittableNow;
                found = scanPose(entity, i, oldPose, lookedUpPose);
            }
            if (found) {
                best.lookedUpPitch = record->eyePitch;
                continue;
            }
        }
        if (hittableNow && !clockTurnedBack)
            continue;

        if (lookAhead && !aboutToShow && !hittableNow)
            aboutToShow = hittableAhead(entity, pose);

        // Not to be hit now, so try where the player was: the oldest moment the server still accepts, then the middle.
        // With their clock turned back the last place the server has comes first, as that is where a shot at them would go.
        const auto records = backtrack.getRecords(i);
        if (!records || records->empty()) {
            if (!hittableNow)
                logNotHittable(entity, i);
            continue;
        }
        const auto engine = engineInterfaces.getEngine();
        bool found = false;
        int poseNumber = 0;
        auto oldest = records->size() - 1;
        while (oldest > 0 && !backtrack.valid(engine, memory, (*records)[oldest].simulationTime))
            --oldest;
        const auto first = clockTurnedBack ? 0 : oldest, second = clockTurnedBack ? oldest : (oldest + 1) / 2;
        for (const auto recordIndex : { first, second }) {
            const auto& record = (*records)[recordIndex];
            if (++poseNumber == 2 && recordIndex == first)
                break; // the same one again
            if (!backtrack.valid(engine, memory, record.simulationTime))
                continue;
            const auto oldPose = makePose(record.matrix, *hitboxSet, record.simulationTime);
            if (!clockTurnedBack && samePose(pose, oldPose))
                continue;
            nowWanted = false;
            found = scanPose(entity, i, oldPose, poseNumber);
            if (nowWanted) {
                lastHittable[i][0] = now; // leads to the full scan
                found = scanNow() || scanPose(entity, i, oldPose, poseNumber);
            }
            if (found)
                break;
        }
        if (!found && !hittableNow)
            logNotHittable(entity, i);
        if (!found && peekFrom) {
            // always the one we are peeking, the others as long as there is time
            const auto start = WallBudget::Clock::now();
            if (start < searchUntil || (i == peekedPlayer.index && now >= peekedPlayer.time && now - peekedPlayer.time < 0.5f)) {
                const auto before = oldPositionSpot;
                findBacktrackSpot(entity, i, pose, *hitboxSet, *records);
                if (oldPositionSpot != before)
                    peekedPlayer = { i, now };
                searchMs += std::chrono::duration<float, std::milli>(WallBudget::Clock::now() - start).count();
            } else {
                order.cutShort(candidates[n]);
            }
        }
    }
    order.walls(wallBudget.ranOut || fullScanBudget.ranOut);
    leftForLater = order.somebodyLeftOut() || wallBudget.ranOut || fullScanBudget.ranOut;
    leftOutAtCorner = order.somebodyAtCornerLeftOut();

    static csgo::Vector lastAngles{ };
    static int lastCommand{ };

    const bool waitForClock = !best.entity && bestToWaitFor.entity;
    if (waitForClock)
        best = bestToWaitFor;

    if (!best.entity) {
        if (aboutToShow && willScope)
            cmd->buttons |= csgo::UserCmd::IN_ATTACK2;
        return false;
    }

    const auto anglesBefore = cmd->viewangles;
    if (lastCommand == cmd->commandNumber - 1 && lastAngles.notNull() && cfg.silent)
        cmd->viewangles = lastAngles;

    auto angle = calculateRelativeAngle(eyePosition, best.point.position, cmd->viewangles + viewPunch);
    const bool clamped = std::abs(angle.x) > misc.maxAngleDelta() || std::abs(angle.y) > misc.maxAngleDelta();
    if (clamped) {
        angle.x = std::clamp(angle.x, -misc.maxAngleDelta(), misc.maxAngleDelta());
        angle.y = std::clamp(angle.y, -misc.maxAngleDelta(), misc.maxAngleDelta());
    }

    const float smooth = (std::max)(cfg.smooth, 1.0f);
    const float angleLeft = std::hypot(angle.x, angle.y) * (1.0f - 1.0f / smooth);
    const bool arrived = (best.point.position - eyePosition).length() * std::tan(Helpers::deg2rad((std::min)(angleLeft, 89.0f))) < 2.0f; // units beside the target
    angle /= smooth;
    cmd->viewangles += angle;
    if (!cfg.silent) {
        engineInterfaces.getEngine().setViewAngles(cmd->viewangles);
        cmd->viewangles -= aimPunch;
    }

    // Somebody who holds commands back stands on their newest update on our screen until the next one arrives, while the
    // server would already move them towards that one. So we name exactly that update, then it has them as we see them,
    // also as they shot. The server doesn't go back to an update that is too old: then the next one is due any moment.
    const float newestUpdate = csgo::Entity::from(retSpoofGadgets->client, best.entity).simulationTime();
    const float standingFor = best.pose.simulationTime < 0.0f && backtrack.packetsInTime() ? backtrack.drawnTime() - newestUpdate : -1.0f;
    const bool standsOnUpdate = standingFor >= 0.0f;
    const bool updateTooOld = standsOnUpdate && !backtrack.validOnScreen(engineInterfaces.getEngine(), memory, newestUpdate);
    const bool waitForNext = updateTooOld && standingFor < 0.3f && backtrack.valid(engineInterfaces.getEngine(), memory, backtrack.drawnTime());

    const bool jumpingAway = best.pose.simulationTime < 0.0f ? backtrack.jumpingAway(best.index, now) : backtrack.jumpsBefore(best.index, now);

    // Somebody with anti-aim turns around for a moment to shoot. Until the server has them turned back at the time it
    // goes back to for our bullet, their body isn't where it looks. With a slow weapon they can't use that time either.
    // Two ticks more, because the pose we aim at is up to a frame older than that time and still has a part of the turn.
    const float turnBackReserve = 2.0f * memory.globalVars->intervalPerTick;
    const auto turningBack = [&]() noexcept {
        if (!best.sidePosesKnown || best.pose.simulationTime >= 0.0f || standingFor >= memory.globalVars->intervalPerTick)
            return false;
        const auto resolved = misc.resolvedPlayer(best.index);
        return resolved && resolved->turningBack(best.pose.exactTime >= 0.0f ? best.pose.exactTime : backtrack.targetTime(memory) - turnBackReserve);
    };

    // Would the head be a kill and big enough at this distance? If yes, wait a moment for it before shooting at the body.
    const auto headMayShowUp = [&]() noexcept {
        const auto target = csgo::Entity::from(retSpoofGadgets->client, best.entity);
        const float health = static_cast<float>(target.health());
        const auto head = best.pose.find(Hitbox::Head);
        const float damageHere = best.damage / (std::max)(scaleDamage(100.0f, best.hitgroup, target, activeWeapon, *weaponData), 1.0f);
        if (best.pose.simulationTime >= 0.0f) // an old position is gone sooner than the head shows up
            return false;
        if (trustInHead(target, best.index) < 1.0f)
            return false;
        if (!head || best.damage >= health || scaleDamage(100.0f, HitGroup::Head, target, activeWeapon, *weaponData) * damageHere < health)
            return false;

        // slowing down and the scope need a moment, which is worth waiting for as well
        const auto player = localPlayer.get();
        const bool settling = player.isScoped() && player.isOnGround();
        const float soon = settling ? (std::min)(inaccuracy, weaponData->inaccuracyStandAlt) : inaccuracy;
        const float uncertainty = soon + bullet_math::positionError / (std::max)((head->center() - eyePosition).length(), 1.0f);
        const auto chances = bullet_math::hitgroupChances(eyePosition, head->center(), uncertainty, spread, std::span{ head, 1 }, bullet_math::spreadSampleCount);
        if (chances[HitGroup::Head] * 100.0f < static_cast<float>(cfg.hitChance))
            return false;

        if (now - lastWaited > 0.5f || now < waitingSince) // two targets in turn don't start it again
            waitingSince = now;
        lastWaited = now;
        return now - waitingSince < cfg.waitForKill / 1000.0f;
    };

    // Only the head can be hit, and only if their body is where we think. Give the rest of them a moment to show up, but not
    // out in the open in a peek of ours. Somebody who stands still won't show more.
    const auto bodyMayShowUp = [&]() noexcept {
        if (best.ready != honest_chance::Ready::IfRight || best.point.hitbox != static_cast<int>(Hitbox::Head) || best.pose.simulationTime >= 0.0f)
            return false;
        if (!cfg.bodyFirst || !bestDamage || bodyOnly || overrideDamage || lessDamage || misc.autoPeeking())
            return false;
        return csgo::Entity::from(retSpoofGadgets->client, best.entity).velocity().length2D() > 40.0f && bodyWait.wait(best.index, now);
    };

    float hitChance = -1.0f;
    held_shots::Moment held{ best.index }; // without a reason if it shoots
    if (canFire && scopeReturns && cfg.autoScope) {
        held.reason = held_shots::Reason::Scope; // nothing to do yet
    } else if (canFire && willScope) {
        cmd->buttons |= csgo::UserCmd::IN_ATTACK2;
        held.reason = held_shots::Reason::Scope;
    } else if (canFire && cfg.autoShot && !freezePeriod(memory) && !clamped && arrived && inaccuracy <= cfg.maxShotInaccuracy) {
        if (cfg.hitChance > 0) {
            // only hitgroups that take enough damage count
            const auto target = csgo::Entity::from(retSpoofGadgets->client, best.entity);
            const auto damageTo = [&](int hitgroup) { return scaleDamage(100.0f, hitgroup, target, activeWeapon, *weaponData); };
            const float damageScale = best.damage / (std::max)(damageTo(best.hitgroup), 1.0f);
            const auto chances = bullet_math::hitgroupChances(eyePosition, best.point.position, inaccuracy, spread, best.pose.parts(), bullet_math::spreadSampleCount);
            hitChance = 0.0f;
            for (int group = 1; group < static_cast<int>(chances.size()); ++group)
                hitChance += damageTo(group) * damageScale >= best.neededDamage - 0.01f ? chances[group] * 100.0f : 0.0f;
            if (hitChance >= static_cast<float>(cfg.hitChance))
                hitChance *= shareNotBlocked(target, best.point.position, best.pose, best.neededDamage, 32);
        }
        if (hitChance < 0.0f || hitChance >= static_cast<float>(cfg.hitChance)) {
            holdingBack = cfg.waitForKill > 0 && bestDamage && !bodyOnly && !overrideDamage && !lessDamage && headMayShowUp();
            if (holdingBack)
                held.reason = held_shots::Reason::Head;
            else if (turningBack())
                held.reason = held_shots::Reason::TurningBack;
            else if (waitForClock)
                held.reason = held_shots::Reason::ClockBack;
            else if (waitForNext || jumpingAway)
                held.reason = held_shots::Reason::NextUpdate;
            else if (bodyMayShowUp())
                held.reason = held_shots::Reason::Body;
            else
                cmd->buttons |= csgo::UserCmd::IN_ATTACK;
        } else {
            held = { best.index, held_shots::Reason::HitChance, hitChance, static_cast<float>(cfg.hitChance) };
        }
    } else if (clamped || !arrived) {
        held.reason = held_shots::Reason::AimMoving;
    } else if (inaccuracy > cfg.maxShotInaccuracy) {
        held = { best.index, held_shots::Reason::Inaccuracy, inaccuracy, cfg.maxShotInaccuracy };
    }

    if (clamped)
        cmd->buttons &= ~csgo::UserCmd::IN_ATTACK;
    if (logHeldBack && !(cmd->buttons & csgo::UserCmd::IN_ATTACK))
        misc.heldBack(held);

    const bool stillTurning = clamped || cfg.smooth > 1.0f;
    if (cfg.silent && !cfg.aimlock && !stillTurning && !(cmd->buttons & csgo::UserCmd::IN_ATTACK)) {
        // nothing leaves the barrel on this tick, so don't show others where we would aim
        cmd->viewangles = anglesBefore;
        lastAngles = csgo::Vector{ 0.0f, 0.0f, 0.0f };
        return true;
    }

    if (best.pose.simulationTime >= 0.0f)
        cmd->tickCount = backtrack.commandTick(memory, best.pose.simulationTime);
    else if (best.pose.exactTime >= 0.0f)
        cmd->tickCount = backtrack.commandTick(memory, best.pose.exactTime);
    else if (cmd->buttons & csgo::UserCmd::IN_ATTACK)
        cmd->tickCount = standsOnUpdate && !updateTooOld ? backtrack.commandTick(memory, newestUpdate) : backtrack.drawnTick(memory);

    Misc::AimInfo info;
    info.target = best.index;
    info.point = best.point.position;
    info.resolverOffset = misc.resolverOffset(best.index);
    info.record = best.pose.simulationTime >= 0.0f;
    info.poseTime = best.pose.simulationTime;
    info.hitbox = best.point.hitbox;
    info.damage = best.damage;
    info.hitChance = hitChance;
    info.overall = best.overall * 100.0f;
    info.lookedUp = best.lookedUp;
    info.lookedUpPitch = best.lookedUpPitch;
    info.fov = best.fov;
    info.body.assign(best.pose.capsules.begin(), best.pose.capsules.begin() + best.pose.count);
    for (std::size_t i = 0; best.sidePosesKnown && i < info.sidePoses.size(); ++i)
        info.sidePoses[i].assign(best.sidePoses[i].capsules.begin(), best.sidePoses[i].capsules.begin() + best.sidePoses[i].count);
    info.weaponIndex = weaponIndex;
    info.bodyOnly = bodyOnly;
    info.overrideDamage = overrideDamage;
    info.exactTime = best.pose.exactTime;
    info.serverTime = standsOnUpdate && !updateTooOld ? newestUpdate : backtrack.targetTime(memory);
    misc.shotDebugAim(info);

    lastAngles = stillTurning ? cmd->viewangles : csgo::Vector{ 0.0f, 0.0f, 0.0f };
    lastCommand = cmd->commandNumber;
    return true;
}

bool Aimbot::ownPoses(const EngineInterfaces& engineInterfaces, const Memory& memory, float pitch, float yaw, float turned, body_cover::Poses& poses) noexcept
{
    const auto player = localPlayer.get();
    const auto model = player.getRenderable().getModel();
    const auto studioModel = model ? engineInterfaces.getModelInfo().getStudioModel(model) : nullptr;
    const auto hitboxSet = studioModel ? studioModel->getHitboxSet(player.hitboxSet()) : nullptr;
    if (!hitboxSet)
        return false;

    csgo::matrix3x4 bones[MAXSTUDIOBONES];
    const auto feet = player.getAbsOrigin();
    bool found = true;
    for (std::size_t i = 0; i < poses.size() && found; ++i) {
        const float body = yaw + (static_cast<float>(i) - 1.0f) * turned;
        if (!player.setupBonesTurned(bones, MAXSTUDIOBONES, BONE_USED_BY_HITBOX, memory.globalVars->currenttime, body, yaw, yaw, pitch)) {
            found = false;
            break;
        }
        const auto pose = makePose(bones, *hitboxSet, -1.0f);
        auto& own = poses[i];
        static_assert(std::tuple_size_v<decltype(own.parts)> == std::tuple_size_v<decltype(pose.capsules)>);
        own.count = pose.count;
        for (int part = 0; part < pose.count; ++part) {
            own.parts[part] = pose.capsules[part];
            own.parts[part].start = body_cover::turned(own.parts[part].start - feet, -yaw);
            own.parts[part].end = body_cover::turned(own.parts[part].end - feet, -yaw);
        }
        found = own.head() && own.head()->center().length() <= 120.0f; // otherwise not a pose of ours
    }
    // The game keeps the last bones and takes them for our eyes while we duck or land, so they have to be the usual ones
    player.setupBones(bones, MAXSTUDIOBONES, BONE_USED_BY_HITBOX, memory.globalVars->currenttime);
    return found;
}
