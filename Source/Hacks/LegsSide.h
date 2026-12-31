#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

// Reads from the leg animation on which side of the view an enemy's feet are turned while they move.
// No game access in here, and nothing is allocated.
//
// The server plays the leg animation (layer 6) at a speed that makes the feet fit the ground: how far the player moved,
// divided by how far one cycle of the animation carries them. That distance depends on the direction they move in,
// measured from where the feet point (move_yaw). So from the cycle the animation advanced by and the way they went we
// get the distance per cycle, and from that the direction of the feet. The speed cancels out, so it also works while
// they speed up or brake.
//
// Several feet yaws explain one packet, so a list of guesses is kept. Each guess says how the commands they held back
// were turned: to which side, and how far. For every guess the server's feet and move_yaw are played along tick by tick
// and its advance of the cycle is compared with the real one. The misfit adds up over the packets, old packets count less.
//
// Everything about the server is read from server.dll. Checked with 26 stretches of real matches: 62 % of them fit (misfit()
// up to 1), with a random direction instead of the real one only 35 %. Whether the side is right has to be counted, see
// player_profiles::legsWeight().
namespace legs
{

struct Packet {
    float simulationTime = 0.0f;
    int commands = 1;          // how many commands came with it
    float tickInterval = 1.0f / 64.0f;
    float eyeYaw = 0.0f;
    float velocityYaw = 0.0f;  // the direction of the way since the packet before
    float speed = 0.0f;        // that way without the height, divided by the time: the average, not the speed at the end. See setWay()
    float maxSpeed = 260.0f;   // of their weapon, as scoped as they are
    float duckAmount = 0.0f;
    bool onGround = true;
    int sequence = 0;          // of layer 6
    float rate = 0.0f;         // of layer 6, as sent
    float weight = 0.0f;
    float cycle = 0.0f;
    float strafeWeight = 0.0f; // the weight of layer 7. At 1 the server lets move_yaw follow at once
};

// Fills in speed and velocityYaw from where they are now and where they were in the packet before. commands and
// tickInterval have to be set already. With nothing to compare (first packet) pass the same place twice.
inline void setWay(Packet& packet, float x, float y, float lastX, float lastY) noexcept
{
    const float dx = x - lastX, dy = y - lastY;
    const float way = std::sqrt(dx * dx + dy * dy);
    const float time = static_cast<float>(packet.commands) * packet.tickInterval;
    packet.speed = time > 0.0f ? way / time : 0.0f;
    if (way > 0.0f)
        packet.velocityYaw = std::atan2(dy, dx) * 57.29578f;
}

struct Result {
    int side = 0;              // +1: the feet are turned left of the view (their yaw is higher), -1: right, 0: closer to no offset
    float certainty = 0.0f;    // 0.5 to 0.95. Too high as long as the model isn't checked in the game
    float feetOffset = 0.0f;   // feet yaw minus eye yaw in the best guess
    bool followsView = false;  // the best guess changes the side together with the view
};

// How far one cycle carries the player (forward, left), by move_yaw -180, -135, ... 180. From animset_t.mdl, the same
// for both teams and for the move, move_knife, move_grenade and move_c4 sequences.
struct Stride {
    float x, y;
};

inline constexpr std::array<Stride, 9> crouchStrides{ { { 204.7396f, 0.0f }, { 128.9468f, 128.9468f }, { 0.0f, 166.9138f }, { -124.0128f, 104.0591f }, { -161.8872f, 0.0f },
    { -124.0128f, -104.0591f }, { 0.0f, -164.1329f }, { 119.5545f, -119.5545f }, { 204.7396f, 0.0f } } };
inline constexpr std::array<Stride, 9> walkStrides{ { { 298.9493f, 0.0f }, { 200.4072f, 200.4071f }, { 0.0f, 264.6226f }, { -186.9185f, 186.9185f }, { -258.2658f, 0.0f },
    { -201.2655f, -201.2655f }, { 0.0f, -285.6447f }, { 240.3676f, -216.4279f }, { 298.9493f, 0.0f } } };
inline constexpr std::array<Stride, 9> runStrides{ { { 409.7937f, 0.0f }, { 267.3973f, 267.3973f }, { 0.0f, 375.1263f }, { -263.6443f, 263.6443f }, { -355.0965f, 0.0f },
    { -261.9735f, -261.9735f }, { 0.0f, -378.0891f }, { 263.3613f, -263.3613f }, { 409.7937f, 0.0f } } };

inline constexpr float maxDesync = 58.0f;
inline constexpr float runSpeed = 260.0f;        // the animation doesn't know more
inline constexpr float walkToRunSpeed = 135.2f;  // above it the legs change to the run, below to the walk, within half a second
inline constexpr float walkShare = 0.52f, crouchShare = 0.34f; // of the weapon's speed
inline constexpr float animationAcceleration = 2000.0f; // the animation's velocity follows the real one by at most this much per second

// for angles that are at most one turn off
[[nodiscard]] constexpr float wrap(float angle) noexcept
{
    return angle > 180.0f ? angle - 360.0f : angle < -180.0f ? angle + 360.0f : angle;
}

[[nodiscard]] inline float wrapAny(float angle) noexcept
{
    const float wrapped = std::remainder(angle, 360.0f);
    return std::isfinite(wrapped) ? wrapped : 0.0f;
}

// The strides the server mixes for one tick: the run by walkToRun, the walk by the rest, both less the more they duck
struct Strides {
    std::array<Stride, 9> keys;

    Strides() = default;

    constexpr Strides(float walkToRun, float duck) noexcept : keys{ }
    {
        const float crouch = std::clamp(duck, 0.0f, 1.0f);
        const float walk = std::clamp((1.0f - walkToRun) * (1.0f - duck), 0.0f, 1.0f);
        const float run = std::clamp(walkToRun * (1.0f - duck), 0.0f, 1.0f);
        // the server blends one after the other: crouch into nothing, the walk into that, the run into that
        const float runPart = run, walkPart = (1.0f - run) * walk, crouchPart = (1.0f - run) * (1.0f - walk) * crouch;
        for (std::size_t i = 0; i < keys.size(); ++i) {
            keys[i].x = crouchPart * crouchStrides[i].x + walkPart * walkStrides[i].x + runPart * runStrides[i].x;
            keys[i].y = crouchPart * crouchStrides[i].y + walkPart * walkStrides[i].y + runPart * runStrides[i].y;
        }
    }

    // units per cycle with this move_yaw (-180 to 180)
    [[nodiscard]] float length(float moveYaw) const noexcept
    {
        // not a number (a server can send anything) must not become an index
        const float place = std::isfinite(moveYaw) ? std::clamp((moveYaw + 180.0f) * (1.0f / 45.0f), 0.0f, 7.9999f) : 0.0f;
        const auto first = static_cast<std::size_t>(place);
        const float part = place - static_cast<float>(first);
        const float x = keys[first].x + (keys[first + 1].x - keys[first].x) * part;
        const float y = keys[first].y + (keys[first + 1].y - keys[first].y) * part;
        return std::sqrt(x * x + y * y);
    }
};

// The part of the server's animation state that everybody can follow from outside
struct Gait {
    float walkToRun = 0.0f;
    bool towardsWalk = true;

    void start(float speed) noexcept
    {
        towardsWalk = speed <= walkToRunSpeed;
        walkToRun = towardsWalk ? 0.0f : 1.0f;
    }

    void advance(float speed, float tickInterval) noexcept
    {
        if (walkToRun > 0.0f && walkToRun < 1.0f)
            walkToRun = std::clamp(walkToRun + (towardsWalk ? -2.0f : 2.0f) * tickInterval, 0.0f, 1.0f);
        if (speed > walkToRunSpeed && towardsWalk) {
            towardsWalk = false;
            walkToRun = (std::max)(walkToRun, 0.01f);
        } else if (speed < walkToRunSpeed && !towardsWalk) {
            towardsWalk = true;
            walkToRun = (std::min)(walkToRun, 0.99f);
        }
    }
};

// how far the feet may be turned from the view, as a part of maxDesync
[[nodiscard]] inline float feetRange(float speed, float maxSpeed, float walkToRun, float duck) noexcept
{
    const float ofWalk = std::clamp(speed / (maxSpeed * walkShare), 0.0f, 1.0f);
    const float ofCrouch = std::clamp(speed / (maxSpeed * crouchShare), 0.0f, 1.0f);
    float range = 1.0f + ofWalk * (-0.2f - 0.3f * walkToRun);
    if (duck > 0.0f)
        range += duck * ofCrouch * (0.5f - range);
    return range;
}

// the weight of the legs when move_yaw is where it should be
[[nodiscard]] inline float fullWeight(float speed, float maxSpeed, float duck) noexcept
{
    const float ofWalk = std::clamp(speed / (maxSpeed * walkShare), 0.0f, 1.0f);
    const float ofCrouch = std::clamp(speed / (maxSpeed * crouchShare), 0.0f, 1.0f);
    return ofWalk + (ofCrouch - ofWalk) * std::clamp(duck, 0.0f, 1.0f);
}

// how much of the way to the new direction move_yaw goes in one tick
[[nodiscard]] inline float moveYawShare(float speed, float maxSpeed, float duck) noexcept
{
    const float ofWalk = std::clamp(speed / (maxSpeed * walkShare), 0.0f, 1.0f);
    const float ofCrouch = std::clamp(speed / (maxSpeed * crouchShare), 0.0f, 1.0f);
    return std::pow(ofWalk + (ofCrouch - ofWalk) * duck, 2.47394f) + 0.1f;
}

// One tick of the server for the feet and for move_yaw. backwards: velocity yaw + 180. share 1: move_yaw follows at once.
inline void serverTick(float& feetYaw, float& moveYaw, float eyeYaw, float backwards, float range, float turn, float share) noexcept
{
    float away = wrap(eyeYaw - feetYaw);
    if (away > range)
        feetYaw = wrap(eyeYaw - range);
    else if (away < -range)
        feetYaw = wrap(eyeYaw + range);
    away = wrap(eyeYaw - feetYaw);
    feetYaw = std::abs(away) <= turn ? eyeYaw : wrap(feetYaw + (away > 0.0f ? turn : -turn));
    const float ideal = wrap(backwards - feetYaw);
    moveYaw = wrap(moveYaw + wrap(ideal - moveYaw) * share);
}

class Player {
public:
    static constexpr int maxCommands = 16;
    static constexpr float slowest = 12.0f;     // units per second. Below it the cycle moves too little to read
    static constexpr float longestGap = 0.35f;  // seconds between two packets
    static constexpr float gaitTime = 0.5f;     // seconds the change between walk and run takes
    static constexpr float duckTime = 0.2f;     // seconds the animation needs to follow a full change of the duck amount

    // for a new round or another player in the slot
    void reset() noexcept
    {
        forget();
        seen = false;
        stoodStill = false;
    }

    // the last answer, nothing if the legs don't tell at the moment
    [[nodiscard]] const std::optional<Result>& result() const noexcept { return latest; }

    // For the log: how badly the best guess explains the last packets, per packet. Around 1 or less if the model is
    // right, no answer above 4. Negative: no packet counted yet. Tells whether the model fits the game, also without an answer.
    [[nodiscard]] float misfit() const noexcept { return known && scored > 0.0f ? fit : -1.0f; }

    // Call once for every new packet of the player, at the time it arrives.
    const std::optional<Result>& add(const Packet& packet) noexcept
    {
        latest.reset();
        const bool usable = packet.maxSpeed > 1.0f && packet.commands >= 1 && packet.commands <= maxCommands && packet.tickInterval > 0.0f
            && std::isfinite(packet.simulationTime) && std::isfinite(packet.speed) && std::isfinite(packet.duckAmount) && std::isfinite(packet.maxSpeed);

        // The change between walk and run goes on in the air and while they stand, so it is followed through every
        // packet. After a gap it is only known again once a whole change would be over.
        const float seenBefore = seenAt, sinceSeen = packet.simulationTime - seenAt;
        const bool gap = !usable || !seen || sinceSeen <= 0.0f || sinceSeen > longestGap;
        seen = usable;
        seenAt = packet.simulationTime;
        if (gap) {
            gait.start(packet.speed);
            gaitSince = packet.simulationTime;
            gaitKnown = false;
            known = false;
        } else if (!gaitKnown && gait.towardsWalk != gaitWay) {
            gaitSince = seenBefore; // they changed between walk and run in the packet before, so the whole change is still to come
        } else if (seenBefore - gaitSince >= gaitTime) { // a change in this packet is only seen with the next one
            gaitKnown = true;
        }
        gaitWay = gait.towardsWalk;
        // The server's animation follows the duck amount with a delay (6 per second), so after a change it is unknown for a moment
        if (gap || std::abs(packet.duckAmount - lastDuck) >= 0.01f)
            duckChangedAt = packet.simulationTime;
        lastDuck = packet.duckAmount;
        const bool duckKnown = packet.simulationTime - duckChangedAt >= duckTime;

        const bool moving = usable && packet.onGround && packet.speed >= 0.5f && packet.sequence > 1;
        if (!moving) {
            if (!gap) {
                for (int i = 0; i < packet.commands; ++i)
                    gait.advance(packet.speed, packet.tickInterval);
            }
            // Standing with the legs faded out: the server starts move_yaw anew with their next step
            stoodStill = packet.onGround && packet.speed < 0.5f && packet.weight <= 0.0f;
            stoodAt = packet.simulationTime;
            stoodYaw = wrapAny(packet.eyeYaw);
            setAnimation(packet);
            forget();
            return latest;
        }

        const float elapsed = packet.simulationTime - last.simulationTime;
        const bool anew = !known || elapsed <= 0.0f || elapsed > longestGap || packet.sequence != last.sequence;
        const bool fromStanding = anew && stoodStill && packet.simulationTime > stoodAt && packet.simulationTime - stoodAt <= longestGap;
        stoodStill = false;
        const int commands = packet.commands;
        const float tick = packet.tickInterval;
        const float backwards = wrapAny(packet.velocityYaw + 180.0f);
        const float eyeYaw = wrapAny(packet.eyeYaw);

        if (anew) {
            known = true;
            scored = 0.0f;
            contradictions = 0;
            viewWentLeft = true;
            changeBefore = 0.0f;
            hardLeft = 0;
            if (gap || !fromStanding)
                setAnimation(packet);
            // After standing the server sets move_yaw to the new direction in the first tick. Otherwise it is somewhere
            // else at first, and what is left of that gets less by its share in every tick.
            unsure = fromStanding ? 0.0f : 1.0f;
            const float range = fromStanding ? maxDesync : maxDesync * feetRange(packet.speed, packet.maxSpeed, gait.walkToRun, packet.duckAmount);
            const float from = fromStanding ? stoodYaw : eyeYaw;
            for (int g = 0; g < guessCount; ++g) {
                guesses[g].feetYaw = wrap(from + static_cast<float>(sideOf(g)) * range);
                guesses[g].moveYaw = wrap(backwards - guesses[g].feetYaw);
                guesses[g].misfit = 0.0f;
            }
            if (!fromStanding) {
                last = packet;
                return latest; // the feet in the guesses are the ones after this packet already
            }
        } else if (const float turned = wrapAny(packet.eyeYaw - last.eyeYaw); std::abs(turned) > 5.0f) {
            viewWentLeft = turned > 0.0f;
        }

        // The speed in every tick. The average is known. How it changes within the packet is taken from the packet before.
        const float change = anew ? 2.0f * packet.speed / static_cast<float>(commands + 1) : (packet.speed - last.speed) / (0.5f * static_cast<float>(commands + last.commands));
        // Then the speed of the last tick is only right while it changes evenly.
        const bool lastSpeedKnown = !anew && std::abs(change - changeBefore) * static_cast<float>(commands) < evenSpeed * packet.speed;
        const float wayTurned = anew ? 0.0f : std::abs(wrapAny(packet.velocityYaw - last.velocityYaw));
        const bool sameWay = !anew && wayTurned < 8.0f;
        const bool sameDuck = !anew && std::abs(packet.duckAmount - last.duckAmount) < 0.01f;
        changeBefore = change;
        // When they turn round, move_yaw has half a turn to go, and which way round it goes is a toss-up. Almost standing,
        // the direction of each tick is not known either. So move_yaw counts as unknown again until it has caught up.
        if (!anew && (wayTurned > sharpTurn || packet.speed < slowest))
            unsure = 1.0f;

        // what is the same for all guesses
        std::array<Tick, maxCommands> ticks;
        std::array<Strides, maxCommands> strides;
        float lastMix = -1.0f;
        int mixes = 0;
        bool hard = false;
        float lastSpeed = 0.0f;
        const float wayYaw = wrapAny(packet.velocityYaw) * 0.01745329f; // not a number becomes 0 there
        const float wayX = std::cos(wayYaw), wayY = std::sin(wayYaw);
        for (int i = 0; i < commands; ++i) {
            auto& t = ticks[i];
            // The animation works with a velocity that follows the real one, but not faster than it may. In a hard stop
            // it is behind, and then the speeds of the single ticks are not known well enough.
            const float real = (std::max)(packet.speed + change * (static_cast<float>(i) - 0.5f * static_cast<float>(commands - 1)), 0.0f);
            const float offX = wayX * real - animationX, offY = wayY * real - animationY;
            const float off = std::sqrt(offX * offX + offY * offY), most = animationAcceleration * tick;
            if (off > most * hardShare)
                hard = true;
            const float part = off > most ? most / off : 1.0f;
            animationX += offX * part;
            animationY += offY * part;
            const float speed = (std::min)(std::sqrt(animationX * animationX + animationY * animationY), runSpeed);
            t.backwards = speed > 0.0f ? wrapAny(std::atan2(animationY, animationX) * 57.29578f + 180.0f) : backwards;
            lastSpeed = speed;
            // the feet are set first, with the gait of the tick before
            t.range = maxDesync * feetRange(speed, packet.maxSpeed, gait.walkToRun, packet.duckAmount);
            t.turn = tick * (30.0f + 20.0f * gait.walkToRun);
            t.share = (anew && i == 0) || packet.strafeWeight >= 0.999f ? 1.0f : moveYawShare(speed, packet.maxSpeed, packet.duckAmount);
            unsure *= (std::max)(1.0f - t.share, 0.0f);
            gait.advance(speed, tick);
            if (gait.walkToRun != lastMix) {
                strides[mixes++] = Strides{ gait.walkToRun, packet.duckAmount };
                lastMix = gait.walkToRun;
            }
            t.strides = mixes - 1;
            t.gain = tick * (1.0f - 0.15f * gait.walkToRun) * speed;
        }
        // a guess counts for the side its feet are closer to: all the way to the left, to the right, or not turned
        const float sideFrom = 0.5f * ticks[commands - 1].range;

        float advance = packet.cycle - last.cycle;
        advance -= std::floor(advance);
        const float sentPart = packet.rate;
        if (hard)
            hardLeft = 2; // this packet and the next one
        const bool calm = hardLeft == 0;
        if (hardLeft > 0)
            --hardLeft;
        // The server lowers the weight of the legs while move_yaw is away from the direction they move in. Far below
        // what the speed alone gives, move_yaw is not where any guess has it (or they just landed).
        const bool settled = packet.weight >= settledShare * fullWeight(lastSpeed, packet.maxSpeed, packet.duckAmount) - 0.006f;
        const bool score = calm && settled && !anew && gaitKnown && duckKnown && unsure < sureEnough && sameWay && sameDuck && advance < 0.5f && packet.speed >= slowest && last.speed >= slowest && packet.rate > 0.0f && packet.weight > 0.0f;

        std::array<float, guessCount> misfitNow{ };
        std::array<signed char, guessCount> sides{ };
        for (int g = 0; g < guessCount; ++g) {
            auto& guess = guesses[g];
            const float held = wrap(eyeYaw + static_cast<float>(sideOf(g)) * turnOf(g));
            float heldPart = 0.0f, lastPart = 0.0f;
            for (int i = 0; i < commands; ++i) {
                const auto& t = ticks[i];
                serverTick(guess.feetYaw, guess.moveYaw, i + 1 < commands ? held : eyeYaw, t.backwards, t.range, t.turn, t.share);
                lastPart = t.gain / (std::max)(strides[t.strides].length(guess.moveYaw), 1.0f);
                if (i + 1 < commands)
                    heldPart += lastPart;
            }
            const float offset = wrap(guess.feetYaw - eyeYaw);
            sides[g] = offset > sideFrom ? 1 : offset < -sideFrom ? -1 : 0;
            if (!score)
                continue;

            float misfit;
            if (lastSpeedKnown && calm && lastPart > 0.0f) {
                // so the sent rate counts on its own and tells where the feet ended
                const float rateOff = (sentPart - lastPart) / (lastPart * rateError);
                misfit = rateOff * rateOff;
                if (commands > 1)
                    misfit += squaredError(advance - sentPart, heldPart);
            } else {
                misfit = squaredError(advance, heldPart + lastPart);
            }
            misfitNow[g] = (std::min)(misfit, worstMisfit);
        }

        if (score) {
            // Do the last packets say something else than all of them together? Then they changed, and the old ones don't count.
            const auto now = best(sides, [&](int g) { return misfitNow[g]; });
            const auto before = best(sides, [&](int g) { return guesses[g].misfit; });
            const bool against = scored > 0.0f && now.gap >= needed && before.gap >= needed && now.side != before.side;
            contradictions = against ? contradictions + 1 : 0;
            const float keep = contradictions >= 2 ? 0.0f : remembered;
            if (keep == 0.0f)
                contradictions = 0;
            for (int g = 0; g < guessCount; ++g)
                guesses[g].misfit = guesses[g].misfit * keep + misfitNow[g];
            scored = scored * keep + 1.0f;
        }

        last = packet;
        if (scored <= 0.0f)
            return latest;
        if (packet.speed < slowest) {
            fit = guesses[best(sides, [&](int g) { return guesses[g].misfit; }).guess].misfit / scored;
            return latest;
        }

        const auto choice = best(sides, [&](int g) { return guesses[g].misfit; });
        fit = guesses[choice.guess].misfit / scored;
        if (guesses[choice.guess].misfit > worstFit * scored || choice.gap < needed)
            return latest; // nothing explains the legs, or two sides do

        const int family = choice.guess / turnCount;
        latest = Result{ choice.side, (std::min)(1.0f - 0.5f * std::exp(-0.25f * choice.gap), 0.95f), wrap(guesses[choice.guess].feetYaw - eyeYaw), family == 2 || family == 3 };
        return latest;
    }

private:
    void forget() noexcept
    {
        known = false;
        scored = 0.0f;
        latest.reset();
    }

    // without anything to follow it from, the animation's velocity is taken as the real one
    void setAnimation(const Packet& packet) noexcept
    {
        const float speed = std::isfinite(packet.speed) ? (std::max)(packet.speed, 0.0f) : 0.0f;
        const float yaw = wrapAny(packet.velocityYaw) * 0.01745329f;
        animationX = std::cos(yaw) * speed;
        animationY = std::sin(yaw) * speed;
    }

    static constexpr int turnCount = 32;                 // how far the held commands are turned: 0, 30, 35, ... 180 degrees
    static constexpr int guessCount = turnCount * 4 + 1; // to the left, to the right, with the view, against the view, and feet that were never turned
    static constexpr float remembered = 0.85f;           // of the misfit after one more packet
    static constexpr float needed = 6.0f;                // how much worse the second best side has to be
    static constexpr float worstFit = 4.0f;              // misfit per packet of a guess that still counts as an explanation
    static constexpr float worstMisfit = 60.0f;          // of one packet
    static constexpr float evenSpeed = 0.003f;           // how much the change of speed may change, as a part of the speed
    static constexpr float rateError = 0.015f;           // of the rate, as a part of it. Wide on purpose: a table that is 1% off must not decide
    static constexpr float cycleStep = 1.6e-5f;          // the cycle is sent in steps of 1/32768
    static constexpr float cycleError = 0.015f;          // of the advance, as a part of it
    static constexpr float sureEnough = 0.03f;           // how much of the unknown first move_yaw may be left for a packet to count (5 degrees after a turn round)
    static constexpr float sharpTurn = 60.0f;            // degrees the way turns from one packet to the next
    static constexpr float hardShare = 0.8f;             // of the most the animation's velocity may change in a tick
    static constexpr float settledShare = 0.5f;          // of the full weight of the legs: below it move_yaw is more than 40 degrees off

    struct Guess {
        float feetYaw = 0.0f, moveYaw = 0.0f, misfit = 0.0f;
    };

    struct Tick {
        float range = 0.0f, turn = 0.0f, share = 0.0f, gain = 0.0f, backwards = 0.0f;
        int strides = 0;
    };

    struct Choice {
        int guess = 0, side = 0;
        float gap = 0.0f; // to the best guess with another side
    };

    [[nodiscard]] static float squaredError(float seen, float expected) noexcept
    {
        const float off = seen - expected;
        return off * off / (cycleStep * cycleStep + cycleError * cycleError * expected * expected);
    }

    [[nodiscard]] static constexpr float turnOf(int guess) noexcept
    {
        const int turn = guess % turnCount;
        return guess >= turnCount * 4 || turn == 0 ? 0.0f : 25.0f + 5.0f * static_cast<float>(turn);
    }

    // The side of the held commands in this guess for the packet at hand. With a turn of 0 it is only where the feet start.
    [[nodiscard]] int sideOf(int guess) const noexcept
    {
        switch (guess / turnCount) {
        case 0: return 1;
        case 1: return -1;
        case 2: return viewWentLeft ? 1 : -1;
        case 3: return viewWentLeft ? -1 : 1;
        default: return 0;
        }
    }

    // The side of a guess is where its feet are now, not where the held commands looked: far turns end on the other side.
    template <typename Misfit>
    [[nodiscard]] static Choice best(const std::array<signed char, guessCount>& sides, Misfit misfit) noexcept
    {
        std::array<float, 3> least{ 1e30f, 1e30f, 1e30f };
        std::array<int, 3> which{ };
        for (int g = 0; g < guessCount; ++g) {
            const auto side = static_cast<std::size_t>(sides[g] + 1);
            if (const float m = misfit(g); m < least[side]) {
                least[side] = m;
                which[side] = g;
            }
        }
        const auto side = static_cast<std::size_t>(std::min_element(least.begin(), least.end()) - least.begin());
        const float second = (std::min)(least[(side + 1) % 3], least[(side + 2) % 3]);
        return { which[side], static_cast<int>(side) - 1, second - least[side] };
    }

    std::array<Guess, guessCount> guesses{ };
    Packet last{ };
    Gait gait{ };
    std::optional<Result> latest;
    float scored = 0.0f;       // packets that count, old ones less
    float fit = 0.0f;          // see misfit()
    float unsure = 1.0f;       // how much of the unknown first move_yaw is still in the server's one
    float changeBefore = 0.0f; // of the speed per tick, in the packet before
    float stoodAt = -1e6f, stoodYaw = 0.0f; // the last packet in which they stood, and their view then
    float seenAt = 0.0f, gaitSince = 0.0f;  // the last packet of any kind, and since when the gait is followed without a gap
    float lastDuck = 0.0f, duckChangedAt = 0.0f;
    float animationX = 0.0f, animationY = 0.0f; // the velocity the server's animation works with
    int hardLeft = 0;                           // packets that don't count after a hard change of speed
    bool seen = false, gaitKnown = false;
    bool gaitWay = true; // gait.towardsWalk before the last packet
    int contradictions = 0;
    bool known = false;
    bool stoodStill = false;
    bool viewWentLeft = true;
};

}
