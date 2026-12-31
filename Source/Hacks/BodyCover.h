#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "BulletMath.h"

// When an enemy is below us, our back can be in front of our head: a bullet at the head hits the back first, then it is
// no headshot any more, and most weapons don't kill with that. This finds the way to stand in which it is so. The parts of our body come from the game's
// own animation, so it knows how we really stand. No game access in here.
namespace body_cover
{

// Our body with a view of 0 degrees, seen from our feet
struct Pose {
    std::array<bullet_math::BodyPart, 19> parts{ };
    int count = 0;

    [[nodiscard]] std::span<const bullet_math::BodyPart> all() const noexcept { return { parts.data(), static_cast<std::size_t>(count) }; }
    [[nodiscard]] const bullet_math::BodyPart* head() const noexcept
    {
        const auto end = parts.begin() + count;
        const auto it = std::find_if(parts.begin(), end, [](const auto& part) { return part.hitgroup == 1; });
        return it != end ? &*it : nullptr;
    }
};

// The places our body can be in, as seen from the view: turned to the right, not turned, to the left
using Poses = std::array<Pose, 3>;

[[nodiscard]] inline csgo::Vector turned(const csgo::Vector& v, float yaw) noexcept
{
    const float angle = yaw * 0.0174532925f;
    const float cosine = std::cos(angle), sine = std::sin(angle);
    return { v.x * cosine - v.y * sine, v.x * sine + v.y * cosine, v.z };
}

// Are these poses of somebody who looks along x with the body turned to both sides? If the game turned the head to our
// real view, they are not. Not exact, because nobody holds a weapon in the middle.
[[nodiscard]] inline bool plausible(const Poses& poses) noexcept
{
    const auto right = poses[0].head(), middle = poses[1].head(), left = poses[2].head();
    if (!right || !middle || !left)
        return false;
    const auto r = right->center(), m = middle->center(), l = left->center();
    constexpr float tolerance = 5.0f;
    return m.x > 0.0f && std::abs(m.y) <= tolerance && std::abs(r.x - l.x) <= tolerance && std::abs(r.y + l.y) <= tolerance;
}

// How much of our head a bullet from there can hit, from 0 to 1. viewYaw: where others see us look, eye: seen from our
// feet, error: how far the rest of the body may be from where we think it is
[[nodiscard]] inline float headShown(const Pose& pose, float viewYaw, const csgo::Vector& eye, float error = 0.0f) noexcept
{
    const auto head = pose.head();
    if (!head)
        return 1.0f;

    // turning the shooter around us is the same as turning us
    const auto from = turned(eye, -viewYaw);

    const auto toHead = head->center() - from;
    if (toHead.length() < 20.0f)
        return 1.0f;
    const auto forward = bullet_math::unit(toHead);
    const bullet_math::Sideways sideways{ forward };
    const float reach = head->radius + (head->end - head->start).length() * 0.5f;

    constexpr int points = 24;
    int onHead = 0, free = 0;
    for (int i = 0; i < points; ++i) { // evenly over a circle around the head
        const float distance = reach * std::sqrt((static_cast<float>(i) + 0.5f) / points), turn = static_cast<float>(i) * 2.3999632f;
        const auto direction = bullet_math::unit(toHead + sideways.right * (distance * std::cos(turn)) + sideways.up * (distance * std::sin(turn)));
        const float toTheHead = bullet_math::rayCapsuleDistance(from, direction, *head);
        if (toTheHead < 0.0f)
            continue;
        ++onHead;
        const auto all = pose.all();
        free += std::none_of(all.begin(), all.end(), [&](bullet_math::BodyPart part) {
            constexpr int neck = 8; // through the neck into the head is still a headshot
            if (part.hitgroup == head->hitgroup || part.hitgroup == neck || part.radius <= error)
                return false;
            part.radius -= error;
            const float distance = bullet_math::rayCapsuleDistance(from, direction, part);
            return distance >= 0.0f && distance < toTheHead;
        }) ? 1 : 0;
    }
    return onHead ? static_cast<float>(free) / static_cast<float>(onHead) : 1.0f;
}

// Where the shooter's eyes may be when the bullet comes: they and we move on, and nobody knows it exactly
[[nodiscard]] inline std::array<csgo::Vector, 5> eyesAround(const csgo::Vector& eye, const csgo::Vector& theirSpeedToOurs) noexcept
{
    constexpr float beside = 25.0f, lower = 18.0f, soon = 0.1f; // units, units if they duck, seconds
    const float distance = (std::max)(eye.length2D(), 1.0f);
    const csgo::Vector side{ -eye.y / distance * beside, eye.x / distance * beside, 0.0f };
    return { eye, eye + theirSpeedToOurs * soon, eye + side, eye - side, eye - csgo::Vector{ 0.0f, 0.0f, lower } };
}

struct Choice {
    float view = 0.0f;                    // from the direction away from the enemy, in degrees
    std::array<bool, 3> covered{ };       // in which places of the body, see Poses
    float shown = 1.0f;                   // how much of the head is still to be hit at worst

    [[nodiscard]] int places() const noexcept { return static_cast<int>(std::count(covered.begin(), covered.end(), true)); }
};

// A body in the way has to help a lot, because for it the view has to stay the same in every packet
inline constexpr float wellCovered = 0.2f;
inline constexpr float stillCovered = 0.35f; // once we stand like that
inline constexpr float worthIt = 0.3f;       // that much less than without it
inline constexpr int fewestPlaces = 2;       // with only one place for the body everything about us would stand still

// away: the yaw from the enemy to us. now: what was chosen before. usual: how much of the head is shown without all this.
[[nodiscard]] inline std::optional<Choice> find(const Poses& poses, float away, std::span<const csgo::Vector> eyes, const std::optional<Choice>& now, float usual) noexcept
{
    const auto look = [&](float view, float limit) {
        Choice choice{ .view = view };
        for (std::size_t place = 0; place < poses.size(); ++place) {
            float shown = 0.0f;
            for (const auto& eye : eyes) {
                shown = (std::max)(shown, headShown(poses[place], away + view, eye, bullet_math::positionError));
                if (shown > limit)
                    break;
            }
            choice.covered[place] = shown <= limit;
            choice.shown = (std::min)(choice.shown, shown);
        }
        return choice;
    };

    if (now) {
        if (const auto same = look(now->view, stillCovered); same.places() >= fewestPlaces && usual - same.shown >= worthIt * 0.5f)
            return same;
    }

    std::optional<Choice> best;
    for (const float view : { 0.0f, -25.0f, 25.0f, -50.0f, 50.0f, -80.0f, 80.0f }) {
        const auto choice = look(view, wellCovered);
        if (choice.places() < fewestPlaces || usual - choice.shown < worthIt)
            continue;
        // more places for the body are harder to hit where they are not covered
        if (!best || choice.places() > best->places() || (choice.places() == best->places() && choice.shown < best->shown - 0.05f))
            best = choice;
    }
    return best;
}

// Does a bullet at the body kill as well? Then hiding the head is no help, and being hard to hit is better. A bullet does
// the damage of the worst part on its way, and from below that is the stomach.
[[nodiscard]] inline bool bodyShotKills(float damage, float weaponArmorRatio, int health, int armor) noexcept
{
    return bullet_math::damageThroughArmor(damage * 1.25f, weaponArmorRatio, armor) >= static_cast<float>(health);
}

}
