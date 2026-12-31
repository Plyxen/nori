#pragma once

#include <optional>

#include <CSGO/Vector.h>
#include <Config.h>
#include "../Memory.h"
#include "BodyCover.h"
#include "HonestChance.h"

namespace csgo
{
    struct EntityPOD;
    struct UserCmd;
    struct Vector;
}

class ClientInterfaces;
class EngineInterfaces;
class OtherInterfaces;

class Aimbot {
public:
    // players can't shoot yet at the start of a round
    [[nodiscard]] static bool freezePeriod(const Memory& memory) noexcept;
    static csgo::Vector calculateRelativeAngle(const csgo::Vector& source, const csgo::Vector& destination, const csgo::Vector& viewAngles) noexcept;
    // returns whether there is a target, even if it is not the time to shoot at it yet
    bool run(Misc& misc, const EngineInterfaces& engineInterfaces, const ClientInterfaces& clientInterfaces, const OtherInterfaces& interfaces, const Config& config, const Memory& memory, csgo::UserCmd*) noexcept;

    // Our own body as it is for others if they see us look there, with the body turned this far from the view at most. Only while the game draws a frame. False if the game can't tell.
    [[nodiscard]] static bool ownPoses(const EngineInterfaces& engineInterfaces, const Memory& memory, float pitch, float yaw, float turned, body_cover::Poses& poses) noexcept;

    // The side of us (1 left, -1 right when we look at the enemy) where a wall stops their bullets to our head, or 0
    [[nodiscard]] static int coveredSide(const EngineInterfaces& engineInterfaces, const ClientInterfaces& clientInterfaces, const OtherInterfaces& interfaces, const Memory& memory, csgo::EntityPOD* enemy, const csgo::Vector& peekWay) noexcept;

    void updateInput(const Config& config) noexcept;

    // Nobody can be hit yet, but somebody will be if we go on like this. Set by run().
    [[nodiscard]] bool enemyAboutToShow() const noexcept { return aboutToShow; }

    // A shot is held back until the head shows up. Standing still would keep it covered.
    [[nodiscard]] bool waitingForHead() const noexcept { return holdingBack; }

    // Where to stand to hit an old position of an enemy who can't see that place any more. Set by run() while the key
    // for it is held.
    [[nodiscard]] const std::optional<csgo::Vector>& backtrackSpot() const noexcept { return oldPositionSpot; }

    // For the log: the time run() took to find that place, and whether something had to wait for the next command
    [[nodiscard]] float spotSearchTime() const noexcept { return searchMs; }
    [[nodiscard]] bool ranOutOfTime() const noexcept { return leftForLater; }
    [[nodiscard]] bool leftOutSomebodyAtCorner() const noexcept { return leftOutAtCorner; }

    // What we could do to an enemy when they were last looked at, for the log of a death. The damage is the one without
    // the "Min damage" setting, below 0 if it wasn't worked out.
    struct LastLook {
        float time = 0.0f; // realtime, 0: never
        float wall = 0.0f; // see scan_order::Candidate
        float needed = 0.0f;
        bool hittable = false;
        bool finished = false; // all walls that were due
        float damageTime = 0.0f;
        float headDamage = 0.0f;
        float bodyDamage = 0.0f;
    };
    [[nodiscard]] static LastLook lastLookAt(int player) noexcept;

private:
    bool aboutToShow = false;
    bool holdingBack = false;
    std::optional<csgo::Vector> oldPositionSpot;
    struct {
        csgo::Vector position{ };
        int index = 0;
        float time = 0.0f;
    } lastSpot;
    struct {
        int index = 0;
        float time = 0.0f;
    } peekedPlayer; // the one we last had a place for
    float searchMs = 0.0f;
    bool leftForLater = false;
    bool leftOutAtCorner = false;

    // a shot at the body held back for one at the head
    float waitingSince = 0.0f;
    float lastWaited = 0.0f;
    honest_chance::ShortWait bodyWait; // ... and one at the head for the body
};
