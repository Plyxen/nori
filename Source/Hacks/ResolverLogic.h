#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numeric>
#include <optional>

#include "ServerClock.h"

// Decides on which side of the view an enemy's body really is. No game access in here.
//
// An enemy can only turn the body away from the yaw everyone sees by holding commands back, so players whose
// simulation time moves along with the server's clock are left alone. For the rest there are three possible bodies:
// the full offset to either side, or none. Each has a probability, and the result of every shot is compared
// with what should have happened if the body was there.
//
// Some players change the side: whenever somebody shoots at them, only when they are hit, only when they are missed,
// or together with a view that jitters from one side to the other. So there are several explanations for the results
// of our shots, see Explanation, and the ones that predicted the results better count more.
namespace resolver
{

[[nodiscard]] inline float angleDelta(float to, float from) noexcept
{
    const float delta = std::remainder(to - from, 360.0f);
    return std::isfinite(delta) ? delta : 0.0f;
}

struct Input {
    float simulationTime = 0.0f;
    int serverTick = 0;      // of the update this was read from, 0 if unknown: then one tick per call is assumed
    float tickInterval = 1.0f / 64.0f;
    float eyeYaw = 0.0f;
    float eyePitch = 0.0f;
    float lowerBodyYaw = 0.0f;
    float speed = 0.0f;
    int hiddenSide = 0;      // side on which a wall hides the head from us, 0 if there is no difference
    float hiddenDistance = 0.0f; // how far beside them that is
    float time = 0.0f;       // our clock, the same one as for the shots
    float lastShotTime = 0.0f; // of the weapon in their hands, by the clock of their simulation time. 0 without a gun
    float cycleTime = 0.0f;    // of that weapon: the time between two shots
    float maxDesync = 58.0f;
    int legsSide = 0;          // where the leg animation says the feet are while they run, see LegsSide.h. 0 if it doesn't tell
    float legsWeight = 0.0f;   // how much that counts, see withLegs()
};

// How well something fits to each of the three bodies: right of the view, no offset, left of the view
using Sides = std::array<float, 3>;

// The explanations for the results of our shots. Each one says when the body is on the other side than at first.
enum Explanation : std::size_t {
    Stays,              // never
    SwitchesWhenShotAt, // after every shot at them
    SwitchesWhenHit,    // after every hit
    SwitchesWhenMissed, // after every shot that didn't hit them: what scripts against guessing do
    FollowsView,        // while the view is on the right of where it jitters around: yaw jitter with body jitter. In the middle: see Habits::viewMiddle
    explanationCount
};

// How likely the server's answer to a bullet was, if in this pose it hits the hitgroups with these chances (0 is a miss).
[[nodiscard]] inline float likelihood(const std::array<float, 11>& chances, int hitgroup) noexcept
{
    constexpr int chest = 2, stomach = 3;
    if (hitgroup < 0 || hitgroup >= static_cast<int>(chances.size()))
        return 0.5f;

    float chance = chances[hitgroup];
    if (hitgroup == chest || hitgroup == stomach) // a small difference decides between the two
        chance += chances[hitgroup == chest ? stomach : chest] * 0.7f;
    return 0.1f + 0.8f * chance; // nothing is impossible, our hitboxes are never exactly where the server's are
}

// A miss says less about the side than a hit: in the matches of 2026-12-26 a quarter of the bullets at the middle of the
// body missed as well, and there the side hardly matters. So this part of the misses is taken for ones that would have
// missed anywhere.
[[nodiscard]] constexpr float fitOfMiss(float likelihood) noexcept
{
    constexpr float saysNothing = 0.25f;
    return saysNothing + (1.0f - saysNothing) * likelihood;
}

// What a hit chance at the head of somebody with anti-aim is worth. From real matches on 2026-12-26, positions up to 7
// ticks old: 3 heads of 31 shots, where our three bodies would give about 40 %. If they had just fired it was 6 of 12,
// they have to look at their target for that. The body was hit 23 times of 34. Few shots, so count again with more.
[[nodiscard]] constexpr float headTrust(float secondsSinceTheyShot) noexcept
{
    return secondsSinceTheyShot >= 0.0f && secondsSinceTheyShot < 0.6f ? 1.0f : 0.25f;
}

// The same for the update in which they looked up to shoot, when it is an old position already. In the matches of 2026-12-26
// and 27 the head was hit in 4 of 8 shots at such an update.
inline constexpr float lookedUpTrust = 0.6f;

// What everybody can see of somebody's anti-aim. It tells apart two configs without a single shot.
struct Look {
    float pitch = 0.0f;
    float jitter = 0.0f;      // how far the view turns from one update to the next
    float held = 0.0f;        // ticks per update
    float bodyBreak = -1.0f;  // how often the lower body is turned away while standing, -1 if they didn't stand. Comes and goes with the same config

    // Only for looks that are an average over a while: within a second the same config jitters or not, depending on
    // whether they stand, walk, jump or peek
    [[nodiscard]] bool similar(const Look& other) const noexcept
    {
        const auto close = [](float a, float b, float least) { return std::abs(a - b) <= (std::max)(least, 0.5f * (std::max)(a, b)); };
        return std::abs(pitch - other.pitch) <= 60.0f && close(jitter, other.jitter, 20.0f) && close(held, other.held, 4.0f);
    }
};

// What is worth knowing about somebody the next time we meet them
struct Habits {
    Sides sides{ 1.0f / 3.0f, 1.0f / 3.0f, 1.0f / 3.0f }; // where their body was, if they stay on a side
    float switching = 0.0f;
    int results = 0; // how many of our shots told us something
    // The rest is not in what was saved before it was learned. Below 0: not known
    float switchingWhenHit = -1.0f;
    float switchingWhenMissed = -1.0f;
    float followingView = -1.0f;
    Sides viewSides{ 1.0f / 3.0f, 1.0f / 3.0f, 1.0f / 3.0f }; // where their body was while the view was on the left, if it follows the view
    Sides viewMiddle{ 1.0f / 3.0f, 1.0f / 3.0f, 1.0f / 3.0f }; // ... in the middle, if it jitters between more than two places
};

// What could be seen of somebody before a shot. It goes into the shot log and is counted with the shot's result,
// to find out what each sign is worth. Sides as everywhere: 1 left of the view, -1 right, 0 if the sign says nothing.
struct Signs {
    int lowerBody = 0;     // where the first guess puts the body because of the lower body
    int hidden = 0;        // the side a wall hides from us
    float viewJump = 0.0f; // how far the view turned in their last update, in degrees, to the left is positive
    float hiddenDistance = 0.0f; // how far beside them the wall is
    int legs = 0;          // from the leg animation, now or a moment ago
    float legsAge = 0.0f;  // seconds since then

    // only a turn as large as jitter is a sign
    [[nodiscard]] int jumpSide() const noexcept { return viewJump >= 12.0f ? 1 : viewJump <= -12.0f ? -1 : 0; }
};

// The sides, if the legs say the body is on this one. weight: half the logarithm of how much likelier that makes this
// side compared with the other one. 0 changes nothing.
[[nodiscard]] inline Sides withLegs(Sides sides, int legsSide, float weight) noexcept
{
    if (legsSide != 1 && legsSide != -1)
        return sides;
    const float factor = std::exp(weight);
    sides[static_cast<std::size_t>(legsSide + 1)] *= factor;
    sides[static_cast<std::size_t>(1 - legsSide)] /= factor;
    return sides;
}

// The legs only tell while somebody runs, but the shots are mostly at somebody who stands or stops. Most people keep
// their body on one side while they look the same way, and it stays where it is in the world when they turn round.
class LegsMemory {
public:
    struct Answer {
        int side = 0; // 0: nothing known about this view
        float age = 0.0f;
    };

    void add(float view, int side, float time) noexcept
    {
        // a new answer for the same view takes the place of the old one, or the last few would fill everything
        Seen* place = &seen[0];
        for (auto& s : seen) {
            if (s.side && std::abs(angleDelta(view, s.view)) <= 10.0f) {
                place = &s;
                break;
            }
            if (age(s, time) > age(*place, time))
                place = &s;
        }
        *place = { view, time, side };
    }

    // The closest view counts, also for a view that jitters. Of two that are about as close it is the newer one.
    [[nodiscard]] Answer find(float view, float time) const noexcept
    {
        Answer answer;
        float closest = sameView;
        for (const auto& s : seen) {
            const float old = age(s, time);
            if (old > keepFor)
                continue;
            const float turned = std::abs(angleDelta(view, s.view));
            const bool round = turned > 90.0f;
            const float off = round ? 180.0f - turned : turned;
            if (off > sameView || !(answer.side == 0 || off < closest - 10.0f || (off < closest + 10.0f && old < answer.age)))
                continue;
            answer = { round ? -s.side : s.side, old };
            closest = off;
        }
        return answer;
    }

private:
    static constexpr float keepFor = 5.0f;   // seconds
    static constexpr float sameView = 35.0f; // degrees

    struct Seen {
        float view = 0.0f;
        float time = 0.0f;
        int side = 0;
    };

    // by the clock of their simulation time. An empty place, or one from another map, is older than everything
    [[nodiscard]] static float age(const Seen& s, float time) noexcept { return s.side && time >= s.time ? time - s.time : 1e6f; }

    std::array<Seen, 8> seen{ };
};

// What the result of a shot says about a body on this side: 1 it was there, -1 it was not, 0 nothing.
// fits: how well the result fits to each side, as for Player::shotResult()
[[nodiscard]] inline int verdict(const Sides& fits, int side) noexcept
{
    if (side != 1 && side != -1)
        return 0;
    const float there = fits[static_cast<std::size_t>(side + 1)];
    const float elsewhere = (std::max)(fits[1], fits[static_cast<std::size_t>(1 - side)]);
    if (!(there > 0.0f) || !(elsewhere > 0.0f)) // also false for NaN
        return 0;
    return there >= 2.0f * elsewhere ? 1 : elsewhere >= 2.0f * there ? -1 : 0;
}

struct Player {
    float simulationTime = 0.0f;
    std::uint32_t heldBack = 0; // one bit per update, set if commands were held back
    int updates = 0;
    int side = 0;               // the answer: 1 left of the view, -1 right, 0 no offset
    float sentEyeYaw = 0.0f;    // the view of the last update
    bool active = false;
    enum class HeldBack { No, Guessed, Measured } newest = HeldBack::No; // were commands held back in the last update?
    Sides probability{ 1.0f / 3.0f, 1.0f / 3.0f, 1.0f / 3.0f };
    Sides guess{ 1.0f, 1.0f, 1.0f };       // from how they stand
    // From what our shots did, for every explanation: where the body is while it is not on the other side
    std::array<Sides, explanationCount> evidence{ Sides{ 1.0f, 1.0f, 1.0f }, Sides{ 1.0f, 1.0f, 1.0f }, Sides{ 1.0f, 1.0f, 1.0f }, Sides{ 1.0f, 1.0f, 1.0f }, Sides{ 1.0f, 1.0f, 1.0f } };
    std::array<float, explanationCount> believed = atFirst; // how likely each explanation is
    float switching = atFirst[SwitchesWhenShotAt];          // the same as in believed, for the log
    float now = 0.0f;
    Look look;                                // of the last full stretch
    int looks = 0;                            // how many stretches there were

    // Call once for every update of the server, also if nothing came from them in it. True if we got something new from
    // them that the server can go back to.
    bool update(const Input& input) noexcept
    {
        // how far the server's clock moved since we looked the last time
        int serverTicks = 1;
        if (input.serverTick) {
            serverTicks = input.serverTick - serverTick;
            if (serverTicks == 0)
                return false; // the same update again
            serverTick = input.serverTick;
        }

        if (!clock.isNew(input.simulationTime))
            return false;
        // With their clock turned back the server doesn't store what they send, so no shot can meet it. These updates also
        // have the same times as the ones before, and would be taken for them.
        if (clock.behind()) {
            now = input.time;
            return false;
        }

        const float elapsed = input.simulationTime - simulationTime;
        const bool continuous = elapsed > 0.0f && elapsed < 0.5f && serverTicks > 0;
        const float lastEyeYaw = sentEyeYaw;
        simulationTime = input.simulationTime;
        now = input.time;
        sentEyeYaw = input.eyeYaw;
        if (!continuous) { // out of sight, or a new round: what we know about them is still the best guess
            heldBack = 0;
            newest = HeldBack::No;
            updates = 0;
            watched = { };
            shooting = false;
            lastShotTime = input.lastShotTime;
            shotUpdate = turnedBackAt = lookedUp = -1.0f;
            seen = { };
            legsNow = { };
            updateCount = viewSide = sinceJump = lastJump = 0;
            sinceSameWay = 100;
            shown = newestUpdate();
            return true;
        }

        // The update that brought a shot of theirs, and the first one after it. The time belongs to the weapon in their
        // hands: with another weapon it can go down, or up to a shot from before this update, which is none of now.
        const bool shot = input.lastShotTime > lastShotTime && input.lastShotTime > simulationTime - elapsed - input.tickInterval * 1.5f;
        lastShotTime = (std::max)(lastShotTime, input.lastShotTime);
        if (shot) {
            shotUpdate = simulationTime;
            turnedBackAt = -1.0f;
            slowShot = input.cycleTime > 0.5f;
        } else if (shotUpdate >= 0.0f && turnedBackAt < 0.0f) {
            turnedBackAt = simulationTime;
        }

        // Somebody who sends every tick moves along with the server's clock. If they moved further than the clock since
        // our last look, they were behind before: commands were held back. Our frame rate and update rate don't matter.
        bool behind = elapsed > input.tickInterval * (static_cast<float>(serverTicks) + 0.5f);
        // If we only get every second update, two ticks in two ticks can be one command each or two together.
        // Who stares at the floor or the sky most likely holds them back.
        newest = behind ? HeldBack::Measured : HeldBack::No;
        if (!behind && serverTicks > 1 && elapsed > input.tickInterval * 1.5f) {
            behind = std::abs(input.eyePitch) >= 60.0f;
            newest = HeldBack::Guessed;
        }
        if (clock.caughtUp()) { // the time since the update before the clock was turned back has nothing to do with it
            newest = HeldBack::Guessed;
        } else {
            heldBack = heldBack << 1 | (behind ? 1u : 0u);
            updates = (std::min)(updates + 1, 32);
        }

        int held = 0;
        for (auto bits = heldBack; bits; bits &= bits - 1)
            ++held;
        // Anti-aim holds a command back in every packet. Lost packets and slow computers look the same, but not all the time.
        if (updates >= 8)
            active = held * 3 >= updates * 2;
        if (!active) {
            side = usualSide = 0;
            shooting = false;
            seen = { };
            legsNow = { };
            updateCount = viewSide = sinceJump = lastJump = 0;
            sinceSameWay = 100;
            shown = newestUpdate();
            return true;
        }

        // To shoot they have to look at their target for a moment, see bodyYaw(). The sides keep their meaning:
        // right of, at or left of the view they had before.
        const bool lookingAway = std::abs(input.eyePitch) >= 60.0f;
        const bool wasShooting = shooting;
        shooting = !lookingAway && simulationTime - lookedAwayAt < 0.3f && simulationTime >= lookedAwayAt;
        if (shooting)
            lookedUp = simulationTime;
        if (!shooting) {
            // The lower body only tells while they stand, but nobody changes the side just because they start to walk
            if (const int told = sideFromLowerBody(input)) {
                toldSide = told;
                toldAt = simulationTime;
            }
            const int toldNow = simulationTime - toldAt < 5.0f && simulationTime >= toldAt ? toldSide : 0;
            // with a view that jitters, the lower body is on another side of it in every update. The walls only sometimes
            const bool jitters = viewSide != 0;
            guess = guessFrom(input, jitters ? 0 : toldNow, jitters && input.hiddenSide != hiddenBefore ? 0 : input.hiddenSide);
            hiddenBefore = input.hiddenSide;
            // the turn back from their shot is no sign
            seen = { toldNow, input.hiddenSide, wasShooting ? 0.0f : angleDelta(input.eyeYaw, lastEyeYaw), input.hiddenDistance };
            if (lookingAway) {
                lookedAwayAt = simulationTime;
                lookedAwayYaw = input.eyeYaw;
            }
        }
        if (shooting || wasShooting)
            watched = { }; // says nothing about their settings
        else if (!clock.caughtUp())
            watch(input, elapsed, lastEyeYaw);
        // While they shoot, and in the update after it, the view was somewhere else than the feet are for
        if (input.legsSide && !shooting && !wasShooting)
            legs.add(input.eyeYaw, input.legsSide, simulationTime);
        legsWeight = input.legsWeight;
        legsNow = legs.find(shooting ? lookedAwayYaw : input.eyeYaw, simulationTime);
        follow(shooting || wasShooting ? 0.0f : angleDelta(input.eyeYaw, lastEyeYaw));
        shown = recent[shownUpdate()];
        choose();
        return true;
    }

    // Call for every frame before the body is drawn. Everybody is drawn, and hit, as they were a moment ago. With a view
    // and a body that change in every update the newest one says nothing about that moment.
    // time: the time the server would go back to for a shot in this frame
    void show(float time) noexcept
    {
        shownTime = time;
        if (!active || updateCount == 0)
            return;
        auto& update = recent[shownUpdate()];
        shown = update;
        choose();
        if (!update.drawn) { // backtrack keeps the body of the first time
            update.drawn = true;
            update.drawnSide = side;
        }
    }

    // Call for every shot at them. fired: the time of the shot, noticed: when they can have reacted to it.
    // poseTime: the simulation time of the update we shot at, if it was an old position. Without it the one that is shown.
    void shotFired(float fired, float noticed, float poseTime = -1.0f) noexcept
    {
        auto& shot = shots[static_cast<std::size_t>(shotCount++) % shots.size()];
        shot = { fired, noticed, poseTime < 0.0f && updateCount > 0, shown };
        for (int i = 0; poseTime >= 0.0f && i < (std::min)(updateCount, static_cast<int>(recent.size())); ++i) {
            const auto& update = recent[static_cast<std::size_t>(updateCount - 1 - i) % recent.size()];
            if (std::abs(update.simulationTime - poseTime) < 0.004f) {
                shot.known = true;
                shot.update = update;
                break;
            }
        }
    }

    // fits: how well the result of a shot fits to each side. hit: the bullet hit them, anywhere
    void shotResult(const Sides& fits, float fireTime, bool hit) noexcept
    {
        const Shot* shot = nullptr; // the one this is about
        for (int i = 0; i < (std::min)(shotCount, static_cast<int>(shots.size())); ++i) {
            if (shots[static_cast<std::size_t>(i)].fired == fireTime)
                shot = &shots[static_cast<std::size_t>(i)];
        }
        const auto turnedThen = turnedAt(fireTime, shot && shot->known ? shot->update : Update{ });
        const bool inMiddle = shot && shot->known && shot->update.viewMiddle;
        if (hit) // they know it whatever we can learn from it
            noticedHits[static_cast<std::size_t>(hitCount++) % noticedHits.size()] = shot ? shot->noticed : fireTime + 0.1f;

        // Nothing can be learned from a shot that would have ended the same way anywhere
        if (!active || *std::max_element(fits.begin(), fits.end()) - *std::min_element(fits.begin(), fits.end()) < 0.01f)
            return;

        // They may have changed the side since, so older shots count less and less
        constexpr float forget = 0.12f;
        const auto learn = [](Sides& sides, const Sides& fit) {
            const float total = sides[0] + sides[1] + sides[2];
            for (std::size_t i = 0; i < sides.size(); ++i)
                sides[i] = (sides[i] / total * (1.0f - forget) + forget / 3.0f) * fit[i];
        };

        // Which explanation expected this? One that can't tell where it had the body in that update keeps its share:
        // the view didn't jitter then, or we don't know the update any more.
        float before = 0.0f, after = 0.0f;
        std::array<bool, explanationCount> tells{ };
        for (std::size_t i = 0; i < explanationCount; ++i) {
            tells[i] = believed[i] > 0.0f && (i != FollowsView || (shot && shot->known && shot->update.viewJitters));
            if (!tells[i])
                continue;
            const auto expected = combined(withLegs(guess, shot && shot->known ? shot->update.legs.side : 0, legsWeight), turned(sidesFor(i, inMiddle), turnedThen[i]));
            before += believed[i];
            believed[i] *= expected[0] * fits[0] + expected[1] * fits[1] + expected[2] * fits[2];
            after += believed[i];
        }
        for (std::size_t i = 0; i < explanationCount; ++i) {
            if (tells[i])
                believed[i] *= before / after;
            believed[i] += (atFirst[i] - believed[i]) * 0.05f; // people change their settings
        }
        keepInRange();

        ++results;
        for (std::size_t i = 0; i < explanationCount; ++i) {
            if (tells[i])
                learn(sidesFor(i, inMiddle), turned(fits, turnedThen[i]));
        }
        choose();
    }

    // Start with what we know from before. They may have changed their settings since, so a few shots have to be
    // enough to change our mind.
    // aboutThem: false if this is only what others do
    void expect(const Habits& habits, bool aboutThem = true) noexcept
    {
        const float trust = 0.3f * static_cast<float>(std::clamp(habits.results, 0, 8)) / 8.0f;
        // A side of theirs we are sure of survives one result against it, one we only know a little about doesn't.
        // What others do counts less, and a few of them never outweigh the lower body.
        const auto expected = [trust, aboutThem](const Sides& sides) {
            Sides result{ };
            for (std::size_t i = 0; i < sides.size(); ++i)
                result[i] = aboutThem ? std::sqrt((std::max)(sides[i], 0.01f)) : sides[i] * trust + (1.0f - trust) / 3.0f;
            return normalized(result);
        };
        // Who switches when hit or missed starts on the side they have set, like who stays. Who switches with every
        // shot is on either side when we meet them.
        for (std::size_t i = 0; i < explanationCount; ++i)
            evidence[i] = expected(i == FollowsView ? habits.viewSides : i == SwitchesWhenShotAt ? Sides{ 1.0f / 3.0f, 1.0f / 3.0f, 1.0f / 3.0f } : habits.sides);

        middle = expected(habits.viewMiddle);

        const auto known = [&](float habit, Explanation explanation) { return habit >= 0.0f ? habit * trust + atFirst[explanation] * (1.0f - trust) : atFirst[explanation]; };
        believed[SwitchesWhenShotAt] = known(habits.switching, SwitchesWhenShotAt);
        believed[SwitchesWhenHit] = known(habits.switchingWhenHit, SwitchesWhenHit);
        believed[SwitchesWhenMissed] = known(habits.switchingWhenMissed, SwitchesWhenMissed);
        believed[FollowsView] = known(habits.followingView, FollowsView);
        believed[Stays] = 0.0f;
        believed[Stays] = (std::max)(1.0f - std::accumulate(believed.begin(), believed.end(), 0.0f), 0.0f);
        keepInRange();
        resultsBefore = habits.results;
    }

    // Somebody we never met: start with what most of the others do
    void expectLikeOthers(const Habits& others) noexcept
    {
        expect(others, false);
        resultsBefore = 0; // that wasn't about them
    }

    // They use other settings now: what we learned about the old ones doesn't count any more
    void startOver(const Habits& habits) noexcept
    {
        shotCount = hitCount = results = 0;
        expect(habits);
        choose();
    }

    // from this time, without what we knew before
    [[nodiscard]] int newResults() const noexcept { return results; }

    // What we saw of them in the last update in which they didn't shoot. Only for the log and for counting.
    // The legs belong to the update that is shown: with a view that jitters the newest one has the other side.
    [[nodiscard]] Signs signs() const noexcept
    {
        auto signs = seen;
        signs.legs = shown.legs.side;
        signs.legsAge = shown.legs.age;
        return signs;
    }
    // the view that is shown is in the middle of three or more places
    [[nodiscard]] bool viewInMiddle() const noexcept { return shown.viewJitters && shown.viewMiddle; }
    // how often we shot at them since we met them or since they changed their settings
    [[nodiscard]] int shotsFired() const noexcept { return shotCount; }
    // how many results about them we started with, 0 for somebody new
    [[nodiscard]] int resultsFromBefore() const noexcept { return resultsBefore; }

    [[nodiscard]] Habits habits() const noexcept
    {
        Habits habits;
        // who switches when hit or missed starts on a side they have set, like who stays
        Sides set{ };
        for (const auto explanation : { Stays, SwitchesWhenHit, SwitchesWhenMissed }) {
            const auto sides = normalized(evidence[explanation]);
            for (std::size_t i = 0; i < set.size(); ++i)
                set[i] += sides[i] * believed[explanation];
        }
        habits.sides = normalized(set);
        habits.viewSides = normalized(evidence[FollowsView]);
        habits.viewMiddle = normalized(middle);
        habits.switching = believed[SwitchesWhenShotAt];
        habits.switchingWhenHit = believed[SwitchesWhenHit];
        habits.switchingWhenMissed = believed[SwitchesWhenMissed];
        habits.followingView = believed[FollowsView];
        habits.results = (std::min)(resultsBefore + results, 1000);
        return habits;
    }

    // Where the body is if it is on this side. To shoot they have to look at their target for a moment. The body
    // doesn't straighten for that: it stays where it was before, and only turns as far as the game's limit forces it to.
    // Between two updates the game blends the view we see, but the body belongs to the view that was sent. It can't be
    // further from the blended view than the limit either.
    [[nodiscard]] float bodyYaw(int body, float shownEyeYaw, float maxDesync) const noexcept
    {
        const float before = shown.bodyFrom + static_cast<float>(body) * maxDesync;
        const float sent = shown.eyeYaw + std::clamp(angleDelta(before, shown.eyeYaw), -maxDesync, maxDesync);
        return std::remainder(shownEyeYaw + std::clamp(angleDelta(sent, shownEyeYaw), -maxDesync, maxDesync), 360.0f);
    }

    // Somebody with anti-aim turns around for one update to shoot. For our bullet the server goes back to the time our
    // command names, and takes the pose of the newest update that is not later than it: the pitch and how the body
    // is turned are not blended between two updates (public SDK, player_lagcompensation.cpp). So until that time has
    // reached their first update after the shot, the server has them as they shot, head up, however far the screen
    // has blended back already.
    // targetTime: the time the server will go back to, that is the tick count of our command minus the interpolation.
    // A fixed time after their shot is not enough: it is fewer ticks on a slower server, and our own clock is ahead
    // of that time by the ping. Only after a shot of a slow weapon: with a fast one they shoot again while we wait.
    [[nodiscard]] bool turningBack(float targetTime) const noexcept
    {
        constexpr float longest = 0.25f; // they hold commands back for long, or the clocks don't fit
        if (shotUpdate < 0.0f || !slowShot || targetTime > shotUpdate + longest || targetTime < shotUpdate - 1.0f)
            return false;
        return turnedBackAt < 0.0f || targetTime < turnedBackAt - 0.001f;
    }

    // The update that is shown, if they turn from one update to the next. Between two updates the server blends a part of
    // the turn, so nobody knows where the body is then: somebody like that can only be hit exactly in an update.
    struct ExactUpdate {
        float simulationTime;
        float eyeYaw;
        float otherYaw; // the view on the other side around that time, the same one if there was none
    };
    [[nodiscard]] std::optional<ExactUpdate> exactUpdate() const noexcept
    {
        if (!active || updateCount == 0 || !shown.viewJitters)
            return std::nullopt;
        ExactUpdate update{ shown.simulationTime, shown.eyeYaw, shown.eyeYaw };
        const auto shooting = [](const Update& u) { return u.eyeYaw != u.bodyFrom; }; // then they look somewhere else
        int before = 0; // updates before the one shown
        for (int i = 0; !shooting(shown) && before < 3 && i < (std::min)(updateCount, static_cast<int>(recent.size())); ++i) {
            const auto& other = recent[static_cast<std::size_t>(updateCount - 1 - i) % recent.size()];
            before += other.simulationTime < shown.simulationTime ? 1 : 0;
            if (other.viewJitters && (other.viewRight != shown.viewRight || other.viewMiddle != shown.viewMiddle) && !shooting(other)) {
                update.otherYaw = other.eyeYaw;
                break;
            }
        }
        return update;
    }

    // The simulation time of the last update in which they looked up for a moment, as they have to for a shot
    [[nodiscard]] std::optional<float> lookedUpAt() const noexcept
    {
        return active && lookedUp >= 0.0f && simulationTime - lookedUp < 1.0f ? std::optional{ lookedUp } : std::nullopt;
    }

    // The side we drew the body on in this update, nothing if we don't know it any more
    [[nodiscard]] std::optional<int> drawnSide(float poseTime) const noexcept
    {
        for (int i = 0; active && i < (std::min)(updateCount, static_cast<int>(recent.size())); ++i) {
            const auto& update = recent[static_cast<std::size_t>(updateCount - 1 - i) % recent.size()];
            if (std::abs(update.simulationTime - poseTime) < 0.004f)
                return update.drawn ? std::optional{ update.drawnSide } : std::nullopt;
        }
        return std::nullopt;
    }

    // The game's own animation is right for players who don't turn the body away
    [[nodiscard]] bool leaveAlone(float eyeYaw, float lowerBodyYaw) const noexcept
    {
        return !active || (side == 0 && std::abs(angleDelta(lowerBodyYaw, eyeYaw)) <= 35.0f);
    }

    [[nodiscard]] static constexpr std::size_t index(int side) noexcept { return static_cast<std::size_t>(side + 1); }

    // How likely each explanation is before the first shot. While the view is still, FollowsView has no say and
    // the others share what is left in the same proportions.
    static constexpr std::array<float, explanationCount> atFirst{ 0.36f, 0.16f, 0.05f, 0.08f, 0.35f };

private:
    // which explanations have the body on the other side
    using Turned = std::array<bool, explanationCount>;

    struct Update {
        float simulationTime = 0.0f;
        bool viewJitters = false;
        bool viewRight = false; // of where it jitters around
        bool viewMiddle = false; // it jitters between more than two places, and this is one in the middle
        float eyeYaw = 0.0f;
        float bodyFrom = 0.0f;  // the view the side of the body is counted from: while they shoot, the one before
        LegsMemory::Answer legs;
        bool drawn = false;
        int drawnSide = 0;
    };
    struct Shot {
        float fired = 0.0f;
        float noticed = 0.0f;
        bool known = false; // the update we shot at
        Update update;
    };

    std::array<Shot, 16> shots{ };
    std::array<float, 16> noticedHits{ };
    std::array<Update, 32> recent{ };
    Update shown;            // what we see of them now, and what a shot would hit
    float shownTime = -1.0f; // below 0: always the newest update
    int updateCount = 0; // since we lost sight of them
    int viewSide = 0;    // of the last jump of the view: 1 it went left, -1 right, 0 none lately
    int sinceJump = 0;
    int lastJump = 0;    // the way the view turned the last time
    int sinceSameWay = 100; // updates since it turned the same way twice in a row
    bool viewRight = false, viewMiddle = false; // where the view is now, if it jitters
    Sides middle{ 1.0f, 1.0f, 1.0f }; // the evidence of FollowsView while the view is in the middle
    int shotCount = 0;
    int hitCount = 0;
    int results = 0;
    int resultsBefore = 0;

    ServerClock clock;
    int serverTick = 0;
    int usualSide = 0;
    float lookedAwayAt = -1.0f;
    float lookedAwayYaw = 0.0f;
    float lookedUp = -1.0f; // simulation time of the last update in which shooting was true
    bool shooting = false; // in the last update
    float lastShotTime = 0.0f;
    float shotUpdate = -1.0f;   // simulation time of the update that brought their last shot
    float turnedBackAt = -1.0f; // ... of the first update after it
    bool slowShot = false;      // that shot was from a weapon with a long time between two shots
    int toldSide = 0; // by the lower body
    float toldAt = -100.0f;
    Signs seen;
    LegsMemory legs;
    LegsMemory::Answer legsNow;
    float legsWeight = 0.0f;
    int hiddenBefore = 0; // the side of the wall in the update before

    struct Watched {
        int updates = 0;
        int standing = 0;
        int broken = 0;
        float pitch = 0.0f;
        float jitter = 0.0f;
        float time = 0.0f;
    } watched;

    void watch(const Input& input, float elapsed, float lastEyeYaw) noexcept
    {
        ++watched.updates;
        watched.pitch += angleDelta(input.eyePitch, 0.0f); // up can also come as 271
        watched.jitter += std::abs(angleDelta(input.eyeYaw, lastEyeYaw));
        watched.time += elapsed;
        if (input.speed <= 0.1f) {
            ++watched.standing;
            watched.broken += std::abs(angleDelta(input.lowerBodyYaw, input.eyeYaw)) > 35.0f ? 1 : 0;
        }
        if (watched.updates < 12 || watched.time < 1.0f)
            return;

        const auto count = static_cast<float>(watched.updates);
        look = { watched.pitch / count, watched.jitter / count, watched.time / count / input.tickInterval,
            watched.standing * 2 >= watched.updates ? static_cast<float>(watched.broken) / static_cast<float>(watched.standing) : -1.0f };
        ++looks;
        watched = { };
    }

    static constexpr float smallestJump = 12.0f; // degrees
    // jump: how far the view turned in this update
    void follow(float jump) noexcept
    {
        // Only a turn as large as jitter counts, and the view jitters all the time: after a while without a jump
        // it was something else, like a turn by hand.
        if (std::abs(jump) >= smallestJump) {
            // jitter comes back: one turn, or several the same way, is somebody looking around
            const int direction = jump > 0.0f ? 1 : -1;
            sinceSameWay = lastJump == direction ? 0 : sinceSameWay + 1;
            if (viewSide != 0 || lastJump == -direction)
                viewSide = direction;
            lastJump = direction;
            sinceJump = 0;
        } else {
            ++sinceSameWay;
            if (++sinceJump > 8)
                viewSide = lastJump = 0;
        }
        if (!shooting) // then they look somewhere else for a moment
            findPlace();
        recent[static_cast<std::size_t>(updateCount++) % recent.size()] = newestUpdate();
    }

    // Some let the view jump between three or more places, with the body on another side in each of them. Then the last jump
    // doesn't tell where the view is: it comes to the middle from both sides. A view that only goes back and forth never
    // turns the same way twice in a row, so for that one the last jump stays enough, also while they turn around.
    void findPlace() noexcept
    {
        viewRight = viewSide < 0;
        viewMiddle = false;
        if (viewSide == 0 || sinceSameWay > 12)
            return;
        constexpr int lookBack = 3; // more is wrong as soon as they turn around
        float right = 0.0f, left = 0.0f; // the places furthest to each side, from the view now
        for (int i = 0; i < (std::min)(updateCount, lookBack); ++i) {
            const auto& update = recent[static_cast<std::size_t>(updateCount - 1 - i) % recent.size()];
            if (update.eyeYaw != update.bodyFrom)
                continue; // they shot
            const float there = angleDelta(update.eyeYaw, sentEyeYaw);
            right = (std::min)(right, there);
            left = (std::max)(left, there);
        }
        if (left - right < smallestJump * 2.0f || left - right > 180.0f)
            return;
        const float place = -right / (left - right); // 0 all the way to the right, 1 to the left
        viewRight = place <= 0.3f;
        viewMiddle = place > 0.3f && place < 0.7f;
    }

    // Where an explanation has the body, before it is turned
    [[nodiscard]] Sides& sidesFor(std::size_t explanation, bool inMiddle) noexcept { return explanation == FollowsView && inMiddle ? middle : evidence[explanation]; }

    // Which explanations have the body on the other side at this time, in this update
    [[nodiscard]] Turned turnedAt(float time, const Update& update) const noexcept
    {
        const bool shotsOdd = oddNoticed(shotCount, time, true), hitsOdd = oddNoticed(hitCount, time, false);
        return { false, shotsOdd, hitsOdd, shotsOdd != hitsOdd, update.viewRight && !update.viewMiddle };
    }

    [[nodiscard]] Update newestUpdate() const noexcept { return { simulationTime, viewSide != 0, viewSide != 0 && viewRight, viewSide != 0 && viewMiddle, sentEyeYaw, shooting ? lookedAwayYaw : sentEyeYaw, legsNow }; }

    // The newest update that is not later than the time shown, as the server chooses it. Only call if there is one.
    [[nodiscard]] std::size_t shownUpdate() const noexcept
    {
        const int known = (std::min)(updateCount, static_cast<int>(recent.size()));
        for (int i = 0; shownTime >= 0.0f && i < known; ++i) {
            const auto index = static_cast<std::size_t>(updateCount - 1 - i) % recent.size();
            if (recent[index].simulationTime <= shownTime + 0.001f)
                return index;
        }
        return static_cast<std::size_t>(shownTime >= 0.0f ? updateCount - known : updateCount - 1) % recent.size();
    }

    [[nodiscard]] static Sides turned(const Sides& sides, bool turn) noexcept
    {
        return turn ? Sides{ sides[2], sides[1], sides[0] } : sides;
    }

    [[nodiscard]] static Sides normalized(Sides sides) noexcept
    {
        const float total = sides[0] + sides[1] + sides[2];
        for (auto& p : sides)
            p /= total;
        return sides;
    }

    [[nodiscard]] static Sides combined(const Sides& a, const Sides& b) noexcept
    {
        return normalized({ a[0] * b[0], a[1] * b[1], a[2] * b[2] });
    }

    // Nobody is that sure. What the ones that are too low get, the others give.
    void keepInRange() noexcept
    {
        float low = 0.0f, rest = 0.0f;
        std::array<float, explanationCount> least{ };
        for (std::size_t i = 0; i < explanationCount; ++i) {
            least[i] = (std::min)(0.05f, atFirst[i] * 0.5f);
            if (believed[i] <= least[i])
                low += least[i];
            else
                rest += believed[i];
        }
        for (std::size_t i = 0; i < explanationCount; ++i)
            believed[i] = believed[i] <= least[i] ? least[i] : believed[i] * (1.0f - low) / rest;
        switching = believed[SwitchesWhenShotAt];
    }

    // Have they noticed an odd number of our shots, or of our hits, at this time?
    [[nodiscard]] bool oddNoticed(int count, float time, bool ofShots) const noexcept
    {
        int notYet = 0;
        for (int i = 0; i < (std::min)(count, 16); ++i)
            notYet += (ofShots ? shots[static_cast<std::size_t>(i)].noticed : noticedHits[static_cast<std::size_t>(i)]) > time ? 1 : 0;
        return (count - notYet) % 2 != 0;
    }

    // While they stand, the lower body is turned away from the real one to mislead
    [[nodiscard]] static int sideFromLowerBody(const Input& input) noexcept
    {
        const float bodyDelta = angleDelta(input.lowerBodyYaw, input.eyeYaw);
        if (std::abs(input.eyePitch) < 60.0f || input.speed > 0.1f || std::abs(bodyDelta) <= 35.0f)
            return 0;
        return bodyDelta > 0.0f ? -1 : 1;
    }

    // toldSide: what the lower body told us, now or a moment ago
    [[nodiscard]] static Sides guessFrom(const Input& input, int toldSide, int hiddenSide) noexcept
    {
        // Somebody who doesn't stare at the floor or the sky most likely has no anti-aim
        if (std::abs(input.eyePitch) < 60.0f)
            return { 0.2f, 0.6f, 0.2f };

        const auto towards = [](int side, float probability) {
            Sides result{ (1.0f - probability) * 0.7f, (1.0f - probability) * 0.3f, (1.0f - probability) * 0.7f };
            result[index(side)] = probability;
            return result;
        };

        if (toldSide)
            return towards(toldSide, 0.55f);
        if (hiddenSide)
            return towards(hiddenSide, 0.5f);
        return { 0.42f, 0.16f, 0.42f };
    }

    void choose() noexcept
    {
        const auto turnedNow = turnedAt(now, shown);
        const auto first = withLegs(guess, shown.legs.side, legsWeight);
        Sides usual{ };
        for (std::size_t i = 0; i < explanationCount; ++i) {
            if (!(believed[i] > 0.0f) || (i == FollowsView && !shown.viewJitters)) // a view that stays has nothing to follow
                continue;
            const auto expected = combined(first, turned(sidesFor(i, shown.viewMiddle), turnedNow[i]));
            for (std::size_t s = 0; s < usual.size(); ++s)
                usual[s] += expected[s] * believed[i];
        }
        usual = normalized(usual);

        // stay with the current side unless another one is clearly better
        for (const int other : { -1, 0, 1 }) {
            if (usual[index(other)] > usual[index(usualSide)] + 0.03f)
                usualSide = other;
        }

        side = usualSide;
        probability = usual;
    }
};

}
