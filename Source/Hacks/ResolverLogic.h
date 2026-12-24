#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

// Decides on which side of the view an enemy's body really is. No game access in here.
//
// An enemy can only turn the body away from the yaw everyone sees by holding commands back, so players whose
// simulation time moves by one tick per update are left alone. For the rest there are three possible bodies:
// the full offset to either side, or none.
namespace resolver
{

[[nodiscard]] inline float angleDelta(float to, float from) noexcept
{
    const float delta = std::remainder(to - from, 360.0f);
    return std::isfinite(delta) ? delta : 0.0f;
}

struct Input {
    float simulationTime = 0.0f;
    float tickInterval = 1.0f / 64.0f;
    float eyeYaw = 0.0f;
    float eyePitch = 0.0f;
    float lowerBodyYaw = 0.0f;
    float speed = 0.0f;
    int animatedSide = 0;    // side whose animation fits the one the server sent
    bool animationKnown = false;
    int hiddenSide = 0;      // side on which the head is harder to see for us, 0 if there is no difference
};

struct Player {
    float simulationTime = 0.0f;
    std::uint32_t heldBack = 0; // one bit per update, set if commands were held back
    int updates = 0;
    int animationVotes = 0;     // below 0: right, above 0: left
    int guess = 1;
    int tries = 0;              // how far through the three bodies the misses got us
    int side = 0;               // the answer: 1 left of the view, -1 right, 0 no offset
    bool active = false;
    bool normalView = false;    // they look at something like a player without anti-aim does

    void update(const Input& input) noexcept
    {
        const float elapsed = input.simulationTime - simulationTime;
        if (elapsed == 0.0f)
            return;
        const bool continuous = elapsed > 0.0f && elapsed < 0.5f;
        simulationTime = input.simulationTime;
        if (!continuous) { // out of sight, or a new round
            heldBack = 0;
            updates = 0;
            animationVotes = 0;
            active = false;
            side = 0;
            return;
        }

        heldBack = heldBack << 1 | (elapsed > input.tickInterval * 1.5f ? 1u : 0u);
        updates = (std::min)(updates + 1, 32);

        int held = 0;
        for (auto bits = heldBack; bits; bits &= bits - 1)
            ++held;
        // a lost packet looks the same as a held back command, so one or two of them mean nothing
        active = updates >= 8 && held * 3 >= updates;
        if (!active) {
            side = 0;
            return;
        }

        if (input.animationKnown)
            animationVotes = std::clamp(animationVotes + (input.animatedSide > 0 ? 1 : input.animatedSide < 0 ? -1 : animationVotes > 0 ? -1 : animationVotes < 0 ? 1 : 0), -8, 8);

        const float bodyDelta = angleDelta(input.lowerBodyYaw, input.eyeYaw);
        if (std::abs(animationVotes) >= 3)
            guess = animationVotes > 0 ? 1 : -1;
        else if (input.speed <= 0.1f && std::abs(bodyDelta) > 35.0f)
            guess = bodyDelta > 0.0f ? -1 : 1; // the lower body is turned away from the real one to mislead
        else if (input.hiddenSide)
            guess = input.hiddenSide;

        // Slow computers and lost packets hold commands back as well. Somebody who doesn't stare at the floor or
        // the sky most likely has no anti-aim, so the body offsets only come after a miss.
        normalView = std::abs(input.eyePitch) < 60.0f && !provenSide;
        side = sideAfterMisses(guess, tries, normalView);
    }

    // assumed: the side at the time of the shot
    void missed(int assumed) noexcept
    {
        // They can't turn the body away, so something else was wrong. Or an earlier miss changed the side already.
        if (!active || assumed != side)
            return;
        ++tries;
        side = sideAfterMisses(guess, tries, normalView);
    }

    void hit(int assumed) noexcept
    {
        if (!active)
            return;
        // keep what worked, a later miss continues from there
        side = assumed;
        if (side) {
            guess = side;
            tries = 0;
            provenSide = true;
        }
        animationVotes = side * 8;
    }

    // The game's own animation is right for them, as far as we know.
    [[nodiscard]] bool leaveAlone() const noexcept
    {
        return !active || (normalView && side == 0);
    }

    [[nodiscard]] static constexpr int sideAfterMisses(int guess, int misses, bool noOffsetFirst) noexcept
    {
        if (noOffsetFirst)
            misses += 2;
        switch (misses % 3) {
        case 1: return -guess;
        case 2: return 0;
        default: return guess;
        }
    }

private:
    bool provenSide = false;    // a shot at a turned body hit once, so they do have anti-aim
};

}
