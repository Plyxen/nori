#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#include <CSGO/Vector.h>

// Damage and spread rules of the game, without any game access
namespace bullet_math
{

struct Capsule {
    csgo::Vector start{ };
    csgo::Vector end{ };
    float radius = 0.0f;

    [[nodiscard]] csgo::Vector center() const noexcept { return (start + end) * 0.5f; }
};

// weaponArmorRatio is the value from the weapon's data (e.g. 1.55 for the AK-47)
[[nodiscard]] inline float damageThroughArmor(float damage, float weaponArmorRatio, int armor) noexcept
{
    if (armor <= 0)
        return damage;
    const float toHealth = damage * weaponArmorRatio * 0.5f;
    const float toArmor = (damage - toHealth) * 0.5f;
    if (toArmor > static_cast<float>(armor))
        return damage - static_cast<float>(armor) * 2.0f; // the armor breaks
    return toHealth;
}

[[nodiscard]] inline csgo::Vector cross(const csgo::Vector& a, const csgo::Vector& b) noexcept
{
    return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };
}

[[nodiscard]] inline csgo::Vector unit(const csgo::Vector& v) noexcept
{
    const float length = v.length();
    return length > 0.0001f ? v * (1.0f / length) : csgo::Vector{ 0.0f, 0.0f, 0.0f };
}

// The part of a player a hitbox belongs to
struct BodyPart : Capsule {
    int hitgroup = 0;
};

// The distance at which the ray enters the capsule, below 0 if it passes by.
// direction has to be a unit vector; the ray has no end
[[nodiscard]] inline float rayCapsuleDistance(const csgo::Vector& origin, const csgo::Vector& direction, const Capsule& capsule) noexcept
{
    // closest points of the ray and the capsule's segment
    const auto segment = capsule.end - capsule.start;
    const auto between = origin - capsule.start;
    const float a = segment.dotProduct(segment);
    const float b = segment.dotProduct(direction);
    const float c = segment.dotProduct(between);
    const float d = direction.dotProduct(between);
    const float denominator = a - b * b;

    float onSegment = 0.0f;
    if (a > 0.0001f)
        onSegment = denominator > 0.0001f ? std::clamp((c - b * d) / denominator, 0.0f, 1.0f) : 0.5f;
    float onRay = (std::max)(b * onSegment - d, 0.0f);
    if (a > 0.0001f)
        onSegment = std::clamp((b * onRay + c) / a, 0.0f, 1.0f);
    onRay = (std::max)(b * onSegment - d, 0.0f);

    const auto difference = (origin + direction * onRay) - (capsule.start + segment * onSegment);
    const float depth = capsule.radius * capsule.radius - difference.squareLength();
    return depth >= 0.0f ? (std::max)(onRay - std::sqrt(depth), 0.0f) : -1.0f;
}

[[nodiscard]] inline bool rayHitsCapsule(const csgo::Vector& origin, const csgo::Vector& direction, const Capsule& capsule) noexcept
{
    return rayCapsuleDistance(origin, direction, capsule) >= 0.0f;
}

// The hitgroup a bullet along the ray hits first, 0 if it passes by
template <typename Range>
[[nodiscard]] inline int hitgroupOnRay(const csgo::Vector& origin, const csgo::Vector& direction, const Range& parts) noexcept
{
    int hitgroup = 0;
    float nearest = 0.0f;
    for (const auto& part : parts) {
        if (const float distance = rayCapsuleDistance(origin, direction, part); distance >= 0.0f && (!hitgroup || distance < nearest)) {
            hitgroup = part.hitgroup;
            nearest = distance;
        }
    }
    return hitgroup;
}

// Offsets of a bullet from the aim direction, spread evenly over what the game can roll: it picks a random
// distance and a random angle for the inaccuracy, and another pair for the spread.
struct SpreadSample {
    float inaccuracyX, inaccuracyY, spreadX, spreadY;
};

inline constexpr int spreadSampleCount = 128;

[[nodiscard]] inline const std::array<SpreadSample, spreadSampleCount>& spreadSamples() noexcept
{
    static const auto samples = [] {
        const auto radicalInverse = [](int index, int base) {
            float result = 0.0f, digit = 1.0f / base;
            for (; index > 0; index /= base, digit /= base)
                result += digit * (index % base);
            return result;
        };
        constexpr float twoPi = 6.2831853f;
        std::array<SpreadSample, spreadSampleCount> result{ };
        for (int i = 0; i < spreadSampleCount; ++i) {
            const float inaccuracy = radicalInverse(i + 1, 2), inaccuracyAngle = radicalInverse(i + 1, 3) * twoPi;
            const float spread = radicalInverse(i + 1, 5), spreadAngle = radicalInverse(i + 1, 7) * twoPi;
            result[i] = { std::cos(inaccuracyAngle) * inaccuracy, std::sin(inaccuracyAngle) * inaccuracy, std::cos(spreadAngle) * spread, std::sin(spreadAngle) * spread };
        }
        return result;
    }();
    return samples;
}

// How many percent of the bullets fired at the target hit one of the capsules
template <typename Capsules>
[[nodiscard]] float hitChance(const csgo::Vector& eye, const csgo::Vector& target, float inaccuracy, float spread, const Capsules& capsules) noexcept
{
    const auto forward = unit(target - eye);
    auto right = unit(cross(forward, { 0.0f, 0.0f, 1.0f }));
    if (!right.notNull()) // straight up or down
        right = { 0.0f, -1.0f, 0.0f };
    const auto up = cross(right, forward);

    int hits = 0;
    for (const auto& sample : spreadSamples()) {
        const float x = sample.inaccuracyX * inaccuracy + sample.spreadX * spread;
        const float y = sample.inaccuracyY * inaccuracy + sample.spreadY * spread;
        const auto direction = unit(forward + right * x + up * y);
        hits += std::any_of(std::begin(capsules), std::end(capsules), [&](const Capsule& capsule) { return rayHitsCapsule(eye, direction, capsule); });
    }
    return hits * 100.0f / spreadSampleCount;
}

// A quick guess of the same for a circle of the given radius, from 0 to 1. The distance of a bullet from the
// middle is spread evenly between 0 and the inaccuracy.
[[nodiscard]] inline float roughHitChance(float radius, float distance, float inaccuracy, float spread) noexcept
{
    const float cone = (inaccuracy + spread * 0.5f) * distance;
    return cone <= radius ? 1.0f : radius / cone;
}

}
