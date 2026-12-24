#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>

// Decides on which side of the view an enemy's body really is. No game access in here.
//
// An enemy can only turn the body away from the yaw everyone sees by holding commands back, so players whose
// simulation time moves along with the server's clock are left alone. For the rest there are three possible bodies:
// the full offset to either side, or none. Each has a probability, and the result of every shot is compared
// with what should have happened if the body was there.
//
// Some players change the side whenever somebody shoots at them. So there are two explanations for the results of
// our shots, that they stay or that they switch, and the one that predicted the results better counts more.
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
    int hiddenSide = 0;      // side on which the head is harder to see for us, 0 if there is no difference
    float time = 0.0f;       // our clock, the same one as for the shots
    float lastShotTime = 0.0f; // of the weapon in their hands, by the clock of their simulation time. 0 without a gun
    float cycleTime = 0.0f;    // of that weapon: the time between two shots
    float maxDesync = 58.0f;
};

// How well something fits to each of the three bodies: right of the view, no offset, left of the view
using Sides = std::array<float, 3>;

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

// What everybody can see of somebody's anti-aim. It tells apart two configs without a single shot.
struct Look {
    float pitch = 0.0f;
    float jitter = 0.0f;      // how far the view turns from one update to the next
    float held = 0.0f;        // ticks per update
    float bodyBreak = -1.0f;  // how often the lower body is turned away while standing, -1 if they didn't stand. Comes and goes with the same config

    [[nodiscard]] bool similar(const Look& other) const noexcept
    {
        const auto close = [](float a, float b, float least) { return std::abs(a - b) <= (std::max)(least, 0.35f * (std::max)(a, b)); };
        return std::abs(pitch - other.pitch) <= 25.0f && close(jitter, other.jitter, 12.0f) && close(held, other.held, 2.5f);
    }
};

// What is worth knowing about somebody the next time we meet them
struct Habits {
    Sides sides{ 1.0f / 3.0f, 1.0f / 3.0f, 1.0f / 3.0f }; // where their body was, if they stay on a side
    float switching = 0.0f;
    int results = 0; // how many of our shots told us something
};

// What could be seen of somebody before a shot. It goes into the shot log and is counted with the shot's result,
// to find out what each sign is worth. Sides as everywhere: 1 left of the view, -1 right, 0 if the sign says nothing.
struct Signs {
    int lowerBody = 0;     // where the first guess puts the body because of the lower body
    int hidden = 0;        // the side a wall hides from us
    float viewJump = 0.0f; // how far the view turned in their last update, in degrees, to the left is positive

    // only a turn as large as jitter is a sign
    [[nodiscard]] int jumpSide() const noexcept { return viewJump >= 12.0f ? 1 : viewJump <= -12.0f ? -1 : 0; }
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
    Sides probability{ 1.0f / 3.0f, 1.0f / 3.0f, 1.0f / 3.0f };
    Sides guess{ 1.0f, 1.0f, 1.0f };       // from how they stand
    Sides shotEvidence{ 1.0f, 1.0f, 1.0f }; // from what our shots did, if they stay on a side
    Sides switchEvidence{ 1.0f, 1.0f, 1.0f }; // ... if they switch, for the side they had after an even number of shots
    float switching = switchingAtFirst;       // how likely it is that they switch
    float now = 0.0f;
    Look look;                                // of the last full stretch
    int looks = 0;                            // how many stretches there were

    // Call once for every update of the server, also if nothing came from them in it
    void update(const Input& input) noexcept
    {
        // how far the server's clock moved since we looked the last time
        int serverTicks = 1;
        if (input.serverTick) {
            serverTicks = input.serverTick - serverTick;
            if (serverTicks == 0)
                return; // the same update again
            serverTick = input.serverTick;
        }

        const float elapsed = input.simulationTime - simulationTime;
        if (elapsed == 0.0f)
            return;
        const bool continuous = elapsed > 0.0f && elapsed < 0.5f && serverTicks > 0;
        const float lastEyeYaw = sentEyeYaw;
        simulationTime = input.simulationTime;
        now = input.time;
        if (side != lastSide) {
            lastSide = side;
            sideSince = now;
        }
        sentEyeYaw = input.eyeYaw;
        if (!continuous) { // out of sight, or a new round: what we know about them is still the best guess
            heldBack = 0;
            updates = 0;
            watched = { };
            shooting = false;
            lastShotTime = input.lastShotTime;
            shotUpdate = turnedBackAt = -1.0f;
            seen = { };
            return;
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
        if (!behind && serverTicks > 1 && elapsed > input.tickInterval * 1.5f)
            behind = std::abs(input.eyePitch) >= 60.0f;
        heldBack = heldBack << 1 | (behind ? 1u : 0u);
        updates = (std::min)(updates + 1, 32);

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
            return;
        }

        // To shoot they have to look at their target for a moment, see bodyYaw(). The sides keep their meaning:
        // right of, at or left of the view they had before.
        const bool lookingAway = std::abs(input.eyePitch) >= 60.0f;
        const bool wasShooting = shooting;
        shooting = !lookingAway && simulationTime - lookedAwayAt < 0.3f && simulationTime >= lookedAwayAt;
        if (!shooting) {
            // The lower body only tells while they stand, but nobody changes the side just because they start to walk
            if (const int told = sideFromLowerBody(input)) {
                toldSide = told;
                toldAt = simulationTime;
            }
            const int toldNow = simulationTime - toldAt < 5.0f && simulationTime >= toldAt ? toldSide : 0;
            guess = guessFrom(input, toldNow);
            // the turn back from their shot is no sign
            seen = { toldNow, input.hiddenSide, wasShooting ? 0.0f : angleDelta(input.eyeYaw, lastEyeYaw) };
            if (lookingAway) {
                lookedAwayAt = simulationTime;
                lookedAwayYaw = input.eyeYaw;
            }
        }
        if (shooting || wasShooting)
            watched = { }; // says nothing about their settings
        else
            watch(input, elapsed, lastEyeYaw);
        choose();
    }

    // Call for every shot at them. noticed: when they can have reacted to it
    void shotFired(float noticed) noexcept
    {
        noticedShots[static_cast<std::size_t>(shotCount++) % noticedShots.size()] = noticed;
    }

    // fits: how well the result of a shot fits to each side
    void shotResult(const Sides& fits, float fireTime) noexcept
    {
        // Nothing can be learned from a shot that would have ended the same way anywhere
        if (!active || *std::max_element(fits.begin(), fits.end()) - *std::min_element(fits.begin(), fits.end()) < 0.01f)
            return;

        // They may have changed the side since, so older shots count less and less
        constexpr float forget = 0.12f;
        const auto learn = [](Sides& evidence, const Sides& fit) {
            const float total = evidence[0] + evidence[1] + evidence[2];
            for (std::size_t i = 0; i < evidence.size(); ++i)
                evidence[i] = (evidence[i] / total * (1.0f - forget) + forget / 3.0f) * fit[i];
        };
        const auto predicted = [&fits](const Sides& sides) { return sides[0] * fits[0] + sides[1] * fits[1] + sides[2] * fits[2]; };

        // which explanation expected this?
        const bool switched = oddShotsNoticed(fireTime);
        const float ifSwitching = switching * predicted(combined(guess, turned(switchEvidence, switched)));
        const float ifStaying = (1.0f - switching) * predicted(combined(guess, shotEvidence));
        switching = ifSwitching / (ifSwitching + ifStaying);
        switching = std::clamp(switching + (switchingAtFirst - switching) * 0.05f, 0.05f, 0.95f); // people change their settings

        ++results;
        learn(shotEvidence, fits);
        learn(switchEvidence, turned(fits, switched));
        choose();
    }

    // Start with what we know from before. They may have changed their settings since, so a few shots have to be
    // enough to change our mind.
    void expect(const Habits& habits, float mostTrust = 0.3f) noexcept
    {
        const float trust = mostTrust * static_cast<float>(std::clamp(habits.results, 0, 8)) / 8.0f;
        for (std::size_t i = 0; i < shotEvidence.size(); ++i)
            shotEvidence[i] = habits.sides[i] * trust + (1.0f - trust) / 3.0f;
        switching = habits.switching * trust + switchingAtFirst * (1.0f - trust);
        resultsBefore = habits.results;
    }

    // Somebody we never met: start with what most of the others do
    void expectLikeOthers(const Habits& others) noexcept
    {
        expect(others);
        resultsBefore = 0; // that wasn't about them
    }

    // They use other settings now: what we learned about the old ones doesn't count any more
    void startOver(const Habits& habits) noexcept
    {
        shotEvidence = switchEvidence = { 1.0f, 1.0f, 1.0f };
        shotCount = results = 0;
        expect(habits);
        choose();
    }

    // from this time, without what we knew before
    [[nodiscard]] int newResults() const noexcept { return results; }

    // What we saw of them in the last update in which they didn't shoot. Only for the log and for counting.
    [[nodiscard]] Signs signs() const noexcept { return seen; }
    // how often we shot at them since we met them or since they changed their settings
    [[nodiscard]] int shotsFired() const noexcept { return shotCount; }
    // how many results about them we started with, 0 for somebody new
    [[nodiscard]] int resultsFromBefore() const noexcept { return resultsBefore; }

    [[nodiscard]] Habits habits() const noexcept
    {
        Habits habits;
        const float total = shotEvidence[0] + shotEvidence[1] + shotEvidence[2];
        for (std::size_t i = 0; i < shotEvidence.size(); ++i)
            habits.sides[i] = shotEvidence[i] / total;
        habits.switching = switching;
        habits.results = (std::min)(resultsBefore + results, 1000);
        return habits;
    }

    // Where the body is if it is on this side. To shoot they have to look at their target for a moment. The body
    // doesn't straighten for that: it stays where it was before, and only turns as far as the game's limit forces it to.
    // Between two updates the game blends the view we see, but the body belongs to the view that was sent. It can't be
    // further from the blended view than the limit either.
    [[nodiscard]] float bodyYaw(int body, float shownEyeYaw, float maxDesync) const noexcept
    {
        const float before = (shooting ? lookedAwayYaw : sentEyeYaw) + static_cast<float>(body) * maxDesync;
        const float sent = sentEyeYaw + std::clamp(angleDelta(before, sentEyeYaw), -maxDesync, maxDesync);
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

    // The side we drew the body on for the last moments, nothing if we changed our mind in that time
    [[nodiscard]] std::optional<int> steadySide(float time) const noexcept
    {
        constexpr float oldestPosition = 0.3f;
        return active && side == lastSide && time - sideSince > oldestPosition ? std::optional{ side } : std::nullopt;
    }

    // The game's own animation is right for players who don't turn the body away
    [[nodiscard]] bool leaveAlone(float eyeYaw, float lowerBodyYaw) const noexcept
    {
        return !active || (side == 0 && std::abs(angleDelta(lowerBodyYaw, eyeYaw)) <= 35.0f);
    }

    [[nodiscard]] static constexpr std::size_t index(int side) noexcept { return static_cast<std::size_t>(side + 1); }

private:
    static constexpr float switchingAtFirst = 0.4f;

    std::array<float, 16> noticedShots{ };
    int shotCount = 0;
    int results = 0;
    int resultsBefore = 0;

    int lastSide = 0;
    float sideSince = 0.0f;
    int serverTick = 0;
    int usualSide = 0;
    float lookedAwayAt = -1.0f;
    float lookedAwayYaw = 0.0f;
    bool shooting = false; // in the last update
    float lastShotTime = 0.0f;
    float shotUpdate = -1.0f;   // simulation time of the update that brought their last shot
    float turnedBackAt = -1.0f; // ... of the first update after it
    bool slowShot = false;      // that shot was from a weapon with a long time between two shots
    int toldSide = 0; // by the lower body
    float toldAt = -100.0f;
    Signs seen;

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
        watched.pitch += input.eyePitch;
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

    [[nodiscard]] static Sides turned(const Sides& sides, bool turn) noexcept
    {
        return turn ? Sides{ sides[2], sides[1], sides[0] } : sides;
    }

    [[nodiscard]] static Sides combined(const Sides& a, const Sides& b) noexcept
    {
        Sides result{ a[0] * b[0], a[1] * b[1], a[2] * b[2] };
        const float total = result[0] + result[1] + result[2];
        for (auto& p : result)
            p /= total;
        return result;
    }

    // Have they noticed an odd number of our shots at this time?
    [[nodiscard]] bool oddShotsNoticed(float time) const noexcept
    {
        int notYet = 0;
        for (int i = 0; i < (std::min)(shotCount, static_cast<int>(noticedShots.size())); ++i)
            notYet += noticedShots[i] > time ? 1 : 0;
        return (shotCount - notYet) % 2 != 0;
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
    [[nodiscard]] static Sides guessFrom(const Input& input, int toldSide) noexcept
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
        if (input.hiddenSide)
            return towards(input.hiddenSide, 0.45f);
        return { 0.42f, 0.16f, 0.42f };
    }

    void choose() noexcept
    {
        const auto ifStaying = combined(guess, shotEvidence);
        const auto ifSwitching = combined(guess, turned(switchEvidence, oddShotsNoticed(now)));
        Sides usual{ };
        for (std::size_t i = 0; i < usual.size(); ++i)
            usual[i] = ifStaying[i] * (1.0f - switching) + ifSwitching[i] * switching;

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
