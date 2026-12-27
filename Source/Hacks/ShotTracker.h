#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <deque>
#include <optional>
#include <string>
#include <vector>

#include <CSGO/Vector.h>

#include "BulletMath.h"
#include "ResolverLogic.h"

// Matches the server's answers (bullet impacts, damage) to the shots the aimbot fired.
// The impact of a bullet that hits arrives before the damage, so a shot only counts as a miss a moment later.
namespace shot_tracker
{

struct Shot {
    int target = 0;
    int replay = 0; // see ShotReplay
    float fireTime = 0.0f;
    float latency = 0.0f; // how long the answer should take
    csgo::Vector eyePosition{ };
    csgo::Vector aimPoint{ };
    float aimError = 0.0f; // how far beside the aim point the crosshair was, in units
    float resolverOffset = 0.0f;
    bool record = false; // at an old position of the player
    bool clockTurnedBack = false; // they had turned their clock back, see ServerClock
    std::optional<int> recordSide; // the side the body was assumed on back then, if we still know it
    std::optional<resolver::Signs> signs; // what could be seen of them when we fired, not for an old position
    int resolverSide = 0;                 // where the resolver had the body then
    std::string details;
    std::vector<bullet_math::Capsule> body; // the target's hitboxes as we saw them, the head is the first one
    std::array<std::vector<bullet_math::BodyPart>, 3> sidePoses; // the target with the body turned to each side, may be empty

    float impactTime = -1.0f;
    float missDistance = 0.0f;   // how far the bullet's line passes from the aim point
    float impactDistance = 0.0f; // how far the bullet got
    bool throughHead = false;    // the bullet's line passes through the head
    bool throughBody = false;    // ... or another hitbox
    bool hit = false;
    int timesHurt = 0;           // it can go through several players
    std::array<bullet_math::HitgroupChances, 3> expectedHitgroups{ }; // of the bullet in sidePoses

    [[nodiscard]] float aimDistance() const noexcept { return (aimPoint - eyePosition).length(); }

    // The bullet hit a part of the player that wasn't in its way, as far as we could see.
    [[nodiscard]] bool hitUnexpectedPart(bool head) const noexcept
    {
        if (body.empty() || (!throughHead && !throughBody))
            return false;
        return head ? !throughHead : !throughBody;
    }

    // How well the result of the shot fits to each side of the resolver. hitgroup: 0 if it missed
    [[nodiscard]] resolver::Sides resolverFits(int hitgroup) const noexcept
    {
        resolver::Sides result{ 0.5f, 0.5f, 0.5f };
        // We can't be sure where the server had somebody with their clock turned back, so neither a hit nor a miss says
        // anything about the side
        if (clockTurnedBack || (record && !recordSide))
            return result;
        if (!sidePoses[0].empty()) {
            for (std::size_t i = 0; i < result.size(); ++i)
                result[i] = resolver::likelihood(expectedHitgroups[i], hitgroup);
        } else if (throughHead || throughBody) {
            // nothing to compare with, but it either went as expected or not
            const bool asExpected = hitgroup != 0 && !hitUnexpectedPart(hitgroup == 1);
            auto& assumed = result[resolver::Player::index(record ? *recordSide : resolverOffset > 0.0f ? 1 : resolverOffset < 0.0f ? -1 : 0)];
            if (!asExpected)
                assumed = 0.15f;
            else if (hitgroup == 1) // the chest and stomach are nearly in the same place for every side
                assumed = 0.85f;
        }
        return result;
    }
};

enum class MissReason {
    AimNotOnTarget,
    Blocked,
    Spread,
    Resolver,       // the bullet went through the aim point, but the player wasn't there
    ClockTurnedBack // the same, but their clock was turned back, so that says nothing about the resolver
};

[[nodiscard]] inline float distanceToLine(const csgo::Vector& start, const csgo::Vector& through, const csgo::Vector& point) noexcept
{
    auto direction = through - start;
    const float length = direction.length();
    const auto toPoint = point - start;
    if (length < 0.001f)
        return toPoint.length();
    direction /= length;
    return (toPoint - direction * (std::max)(toPoint.dotProduct(direction), 0.0f)).length();
}

[[nodiscard]] inline MissReason missReason(const Shot& shot) noexcept
{
    constexpr float onPoint = 5.0f;    // about the radius of a head
    const bool onTarget = shot.body.empty() ? shot.missDistance <= onPoint : (shot.throughHead || shot.throughBody);
    constexpr float bodyWidth = 16.0f;

    if (shot.aimError > onPoint)
        return MissReason::AimNotOnTarget;
    if (shot.impactDistance + bodyWidth < shot.aimDistance() && shot.missDistance <= bodyWidth)
        return MissReason::Blocked;
    if (!onTarget)
        return MissReason::Spread;
    return shot.clockTurnedBack ? MissReason::ClockTurnedBack : MissReason::Resolver;
}

class ShotTracker {
public:
    void fired(Shot shot)
    {
        if (shots.size() >= 16)
            shots.pop_front();
        shots.push_back(std::move(shot));
    }

    // returns the shot that made it
    const Shot* impact(const csgo::Vector& position, float time) noexcept
    {
        // events of one bullet arrive together, a later one belongs to the next shot
        const auto shot = answered(time);
        if (shot == shots.end())
            return nullptr;

        const float miss = distanceToLine(shot->eyePosition, position, shot->aimPoint);
        const float distance = (position - shot->eyePosition).length();
        shot->missDistance = shot->impactTime < 0.0f ? miss : (std::min)(shot->missDistance, miss); // shotguns have many pellets
        shot->impactDistance = (std::max)(shot->impactDistance, distance);
        shot->impactTime = time;

        const auto direction = bullet_math::unit(position - shot->eyePosition);
        for (std::size_t i = 0; i < shot->sidePoses.size(); ++i)
            shot->expectedHitgroups[i] = bullet_math::hitgroupChances(shot->eyePosition, shot->eyePosition + direction, bullet_math::positionError / (std::max)(shot->aimDistance(), 1.0f), 0.0f, shot->sidePoses[i], bullet_math::spreadSampleCount);
        for (std::size_t i = 0; i < shot->body.size(); ++i) {
            if (bullet_math::rayHitsCapsule(shot->eyePosition, direction, shot->body[i]))
                (i == 0 ? shot->throughHead : shot->throughBody) = true;
        }
        return &*shot;
    }

    // returns the shot that did the damage
    const Shot* hurt(float time) noexcept
    {
        const auto shot = answered(time);
        if (shot == shots.end())
            return nullptr;
        shot->impactTime = time;
        shot->hit = true;
        ++shot->timesHurt;
        return &*shot;
    }

    void targetDied(int target)
    {
        shots.erase(std::remove_if(shots.begin(), shots.end(), [target](const Shot& s) { return s.target == target && !s.hit; }), shots.end());
    }

    // call until it returns nothing
    [[nodiscard]] std::optional<Shot> nextMiss(float time)
    {
        while (!shots.empty()) {
            const auto& shot = shots.front();
            const bool answered = shot.impactTime >= 0.0f;
            if (time >= shot.fireTime && time - (answered ? shot.impactTime : shot.fireTime) < (answered ? 0.1f : 1.0f)) // less than between two scout shots, or its answer goes to the wrong one
                break;
            const bool missed = answered && !shot.hit && time >= shot.fireTime;
            auto finished = std::move(shots.front());
            shots.pop_front();
            if (missed)
                return finished;
        }
        return std::nullopt;
    }

    void clear() noexcept { shots.clear(); }

private:
    // The shot this answer is for. Sometimes the server doesn't run a shot we predicted. With an automatic weapon the next
    // ones are fired before that is noticed, so the oldest one without an answer would be the wrong one for all of them.
    [[nodiscard]] std::deque<Shot>::iterator answered(float time) noexcept
    {
        if (const auto shot = std::find_if(shots.begin(), shots.end(), [time](const Shot& s) { return s.impactTime == time; }); shot != shots.end())
            return shot;

        // An answer is never early, but often late: a held back command, a lost packet. So it belongs to the newest shot
        // whose answer can be here already. How much later than the ping they usually come is learned from single shots.
        constexpr float margin = 0.024f; // seconds
        const auto late = [time](const Shot& shot) { return time - shot.fireTime - shot.latency; };
        auto best = shots.end();
        if (shots.size() == 1 && shots.front().impactTime < 0.0f) {
            if (const float delay = late(shots.front()); delay > -0.04f && delay < 0.15f) // else it was another bullet or a lag spike
                usualDelay += (delay - usualDelay) * 0.25f;
            return shots.begin();
        }
        for (auto shot = shots.begin(); shot != shots.end(); ++shot) {
            if (shot->impactTime < 0.0f && (best == shots.end() || late(*shot) >= usualDelay - margin))
                best = shot;
        }
        if (best == shots.end())
            return best;
        // the answers come in the order of the shots, so there won't be one for those before it any more
        const auto number = best - shots.begin();
        auto kept = number;
        for (auto i = number; i-- > 0;) {
            if (shots[static_cast<std::size_t>(i)].impactTime < 0.0f) {
                shots.erase(shots.begin() + i);
                --kept;
            }
        }
        return shots.begin() + kept;
    }

    std::deque<Shot> shots;
    float usualDelay = 0.0f; // of the answers, on top of the ping
};

}
