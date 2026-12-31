#pragma once

#include <algorithm>
#include <cmath>
#include <initializer_list>

// On which side of us a wall protects our head from an enemy. Most cheats shoot through walls, so what counts is how
// much damage would get through and not whether they can see the head. No game access in here.
namespace head_cover
{

// Less than this part of our health is worth being hit for
inline constexpr float harmless = 0.3f;

// How far to the side of where they are now they may be next: about 0.2 seconds of running
inline constexpr float stepOut = 50.0f;

// damage(offset): what a bullet of theirs would do to a head that far beside our eyes, above 0 is to our left when we
// look at them. Returns 1 for the left side, -1 for the right one and 0 if no side is better.
// steppedOut(offset): the same, but the most from the places they can step out to. Not a number if that isn't known.
// deepInside: the answer if the wall protects us as far as we look on both sides
template <typename Damage, typename SteppedOut>
[[nodiscard]] int find(float health, Damage damage, SteppedOut steppedOut, int deepInside)
{
    // Turned sideways the head is about this far from the middle. The other distances are for when we are behind a wall
    // on both sides: the one that is open further out is where we would come out, or where they come from.
    for (const float distance : { 14.0f, 30.0f, 55.0f }) {
        const float left = (std::min)(damage(distance), health);
        const float right = (std::min)(damage(-distance), health);
        const float limit = health * harmless;
        if (right < limit && left - right >= limit)
            return -1;
        if (left < limit && right - left >= limit)
            return 1;
        if ((std::max)(left, right) >= limit)
            return 0; // there is no protection where the head would be, so what is further out doesn't matter
        if (distance > 14.0f)
            continue;
        // Safe from here on both sides, so the side counts that stays safe when they come around the corner
        const float leftLater = steppedOut(distance), rightLater = steppedOut(-distance);
        if (std::isnan(leftLater) || std::isnan(rightLater))
            continue;
        if (rightLater < limit && (std::min)(leftLater, health) - rightLater >= limit)
            return -1;
        if (leftLater < limit && (std::min)(rightLater, health) - leftLater >= limit)
            return 1;
    }
    return deepInside;
}

template <typename Damage>
[[nodiscard]] int find(float health, Damage damage, int deepInside = 0)
{
    return find(health, damage, [](float) { return NAN; }, deepInside);
}

// The side to turn to in cover, away from the way out of a peek. sideways: how much of that way goes to our left when we
// look at the enemy, from -1 to 1
[[nodiscard]] constexpr int awayFrom(float sideways) noexcept { return sideways >= 0.3f ? -1 : sideways <= -0.3f ? 1 : 0; }

// The direction in which a peek leaves the cover. It is kept until the key is let go: back at the start nothing shows it
// for a moment, and without it the head would turn away and back once per peek.
class PeekWay {
public:
    static constexpr float changeAfter = 0.15f;

    // x, y: with length 1. sure: from where we stand and not from a guess where we will go, which can jump from side to side
    void add(float newX, float newY, bool sure, float time) noexcept
    {
        const bool opposite = newX * x + newY * y < 0.0f;
        if (opposite && !sure && !(oppositeSince >= 0.0f && time >= oppositeSince && time - oppositeSince >= changeAfter)) {
            if (oppositeSince < 0.0f || time < oppositeSince)
                oppositeSince = time;
            return;
        }
        x = newX;
        y = newY;
        oppositeSince = -1.0f;
    }

    float x = 0.0f; // both 0 while it isn't known
    float y = 0.0f;

private:
    float oppositeSince = -1.0f;
};

// Keeps the side for a moment, or the body would turn back and forth at the end of a wall
class Side {
public:
    static constexpr float keepFor = 0.15f;
    static constexpr float checkEvery = 0.03f; // looking for walls takes time

    [[nodiscard]] bool checkDue(int target, float time) const noexcept
    {
        return target != lastTarget || !(time >= lastCheck && time - lastCheck < checkEvery);
    }

    void checked(int target, int found, float time) noexcept
    {
        if (found != 0) {
            side = found;
            lastFound = time;
        } else if (target != lastTarget || !(time >= lastFound && time - lastFound < keepFor)) {
            side = 0;
        }
        lastTarget = target;
        lastCheck = time;
    }

    void forget() noexcept { *this = { }; }
    [[nodiscard]] int get() const noexcept { return side; }

private:
    int side = 0;
    int lastTarget = 0;
    float lastFound = 0.0f;
    float lastCheck = 0.0f;
};

}
