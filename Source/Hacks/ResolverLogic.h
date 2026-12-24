#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

// Decides on which side of the view an enemy's body really is. No game access in here.
//
// An enemy can only turn the body away from the yaw everyone sees by holding commands back, so players whose
// simulation time moves by one tick per update are left alone. For the rest there are three possible bodies:
// the full offset to either side, or none. Each has a probability, and the result of every shot is compared
// with what should have happened if the body was there.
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
    int hiddenSide = 0;      // side on which the head is harder to see for us, 0 if there is no difference
};

// How well something fits to each of the three bodies: right of the view, no offset, left of the view
using Sides = std::array<float, 3>;

// What the server said about a bullet, next to the hitgroup it should have hit in one of the poses.
// 0 stands for no hit at all.
[[nodiscard]] inline float likelihood(int expectedHitgroup, int hitgroup) noexcept
{
    constexpr int chest = 2, stomach = 3;
    const auto isTorso = [](int group) { return group == chest || group == stomach; };

    if (expectedHitgroup == hitgroup)
        return 0.85f;
    if (isTorso(expectedHitgroup) && isTorso(hitgroup))
        return 0.5f;
    return 0.12f; // not impossible, our hitboxes are never exactly where the server's are
}

struct Player {
    float simulationTime = 0.0f;
    std::uint32_t heldBack = 0; // one bit per update, set if commands were held back
    int updates = 0;
    int side = 0;               // the answer: 1 left of the view, -1 right, 0 no offset
    bool active = false;
    Sides probability{ 1.0f / 3.0f, 1.0f / 3.0f, 1.0f / 3.0f };
    bool shotsSeen = false;     // before the first shot the probabilities are only a guess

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
            active = false;
            side = 0;
            return;
        }

        heldBack = heldBack << 1 | (elapsed > input.tickInterval * 1.5f ? 1u : 0u);
        updates = (std::min)(updates + 1, 32);

        int held = 0;
        for (auto bits = heldBack; bits; bits &= bits - 1)
            ++held;
        // Anti-aim holds a command back in every packet. Lost packets and slow computers look the same, but not all the time.
        active = updates >= 8 && held * 3 >= updates * 2;
        if (!active) {
            side = 0;
            return;
        }

        if (!shotsSeen)
            probability = firstGuess(input);
        choose();
    }

    // fits: how well the result of a shot fits to each side
    void shotResult(const Sides& fits) noexcept
    {
        // Nothing can be learned from a shot that would have ended the same way anywhere
        if (!active || *std::max_element(fits.begin(), fits.end()) - *std::min_element(fits.begin(), fits.end()) < 0.01f)
            return;

        shotsSeen = true;
        float sum = 0.0f;
        for (std::size_t i = 0; i < probability.size(); ++i) {
            // they may have changed the side since, so older shots count less and less
            constexpr float forget = 0.12f;
            probability[i] = (probability[i] * (1.0f - forget) + forget / 3.0f) * fits[i];
            sum += probability[i];
        }
        for (auto& p : probability)
            p /= sum;
        choose();
    }

    // The game's own animation is right for players who don't turn the body away
    [[nodiscard]] bool leaveAlone(float eyeYaw, float lowerBodyYaw) const noexcept
    {
        return !active || (side == 0 && std::abs(angleDelta(lowerBodyYaw, eyeYaw)) <= 35.0f);
    }

    [[nodiscard]] static constexpr std::size_t index(int side) noexcept { return static_cast<std::size_t>(side + 1); }

private:
    [[nodiscard]] static Sides firstGuess(const Input& input) noexcept
    {
        // Somebody who doesn't stare at the floor or the sky most likely has no anti-aim
        if (std::abs(input.eyePitch) < 60.0f)
            return { 0.2f, 0.6f, 0.2f };

        const auto towards = [](int side, float probability) {
            Sides result{ (1.0f - probability) * 0.6f, (1.0f - probability) * 0.4f, (1.0f - probability) * 0.6f };
            result[index(side)] = probability;
            return result;
        };

        // the lower body is turned away from the real one to mislead
        if (const float bodyDelta = angleDelta(input.lowerBodyYaw, input.eyeYaw); input.speed <= 0.1f && std::abs(bodyDelta) > 35.0f)
            return towards(bodyDelta > 0.0f ? -1 : 1, 0.55f);
        if (input.hiddenSide)
            return towards(input.hiddenSide, 0.45f);
        return { 0.38f, 0.24f, 0.38f };
    }

    void choose() noexcept
    {
        // stay with the current side unless another one is clearly better
        for (const int other : { -1, 0, 1 }) {
            if (probability[index(other)] > probability[index(side)] + 0.03f)
                side = other;
        }
    }
};

}
