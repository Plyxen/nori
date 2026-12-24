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

    // Most rays are nowhere near, this sorts them out quickly: the capsule fits into a sphere around its middle
    const auto toMiddle = between - segment * 0.5f;
    const float alongRay = toMiddle.dotProduct(direction);
    if (toMiddle.dotProduct(toMiddle) - alongRay * alongRay > 2.0f * (a * 0.25f + capsule.radius * capsule.radius) + 0.01f)
        return -1.0f;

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

// Players are never exactly where we see them
inline constexpr float positionError = 2.0f;

// Weapons only get inaccurate above about a third of the full speed
[[nodiscard]] inline float accurateSpeed(float maxSpeed) noexcept
{
    return maxSpeed * 0.33f;
}

struct Braking {
    float distance = 0.0f;
    float time = 0.0f;
};

// How far a player slides and how long it takes until they are slow enough, if they push against the movement
[[nodiscard]] inline Braking braking(float speed, float wantedSpeed, float tickInterval) noexcept
{
    constexpr float acceleration = 5.5f, friction = 5.2f, stopSpeed = 80.0f, push = 200.0f; // the server's defaults, the push is measured
    Braking result;
    for (int i = 0; i < 64 && speed > wantedSpeed; ++i) {
        speed -= ((speed > stopSpeed ? speed : stopSpeed) * friction + acceleration * push) * tickInterval;
        result.distance += (speed > 0.0f ? speed : 0.0f) * tickInterval;
        result.time += tickInterval;
    }
    return result;
}

// How long a small step takes from standing until we are slow enough again to shoot
[[nodiscard]] inline float timeToStep(float distance) noexcept
{
    constexpr float acceleration = 700.0f; // a bit less than while speeding up, as the last part is for slowing down
    return distance > 0.0f ? 2.0f * std::sqrt(distance / (2.0f * acceleration)) : 0.0f;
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

// Two directions at a right angle to forward
struct Sideways {
    explicit Sideways(const csgo::Vector& forward) noexcept
    {
        right = unit(cross(forward, { 0.0f, 0.0f, 1.0f }));
        if (!right.notNull()) // straight up or down
            right = { 0.0f, -1.0f, 0.0f };
        up = cross(right, forward);
    }

    csgo::Vector right{ };
    csgo::Vector up{ };
};

// How many bullets hit which hitgroup first, from 0 to 1. Index 0 are the ones that pass by.
using HitgroupChances = std::array<float, 11>;

// More samples are more exact, up to spreadSampleCount
template <typename Parts>
[[nodiscard]] HitgroupChances hitgroupChances(const csgo::Vector& eye, const csgo::Vector& target, float inaccuracy, float spread, const Parts& parts, int sampleCount) noexcept
{
    const auto forward = unit(target - eye);
    const Sideways sideways{ forward };

    HitgroupChances chances{ };
    for (int i = 0; i < sampleCount; ++i) {
        const auto& sample = spreadSamples()[i];
        const float x = sample.inaccuracyX * inaccuracy + sample.spreadX * spread;
        const float y = sample.inaccuracyY * inaccuracy + sample.spreadY * spread;
        const int hitgroup = hitgroupOnRay(eye, unit(forward + sideways.right * x + sideways.up * y), parts);
        if (hitgroup >= 0 && hitgroup < static_cast<int>(chances.size()))
            chances[hitgroup] += 1.0f / sampleCount;
    }
    return chances;
}

struct ExposedPoint {
    csgo::Vector position{ };
    float margin = 0.0f; // the distance to the next place that isn't exposed, 0 if nothing is exposed
};

// The middle of what can be seen of a body part, other parts of the body may cover it
template <typename Parts>
[[nodiscard]] ExposedPoint mostExposedPoint(const csgo::Vector& eye, const BodyPart& wanted, const Parts& parts) noexcept
{
    constexpr int size = 11;
    const auto center = wanted.center();
    const auto forward = unit(center - eye);
    const Sideways sideways{ forward };
    const auto half = (wanted.end - wanted.start) * 0.5f;
    const float width = std::abs(half.dotProduct(sideways.right)) + wanted.radius;
    const float height = std::abs(half.dotProduct(sideways.up)) + wanted.radius;

    const auto offset = [](int cell, float extent) { return ((cell + 0.5f) / size * 2.0f - 1.0f) * extent; };
    std::array<std::array<bool, size>, size> exposed{ };
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x)
            exposed[y][x] = hitgroupOnRay(eye, unit(center + sideways.right * offset(x, width) + sideways.up * offset(y, height) - eye), parts) == wanted.hitgroup;
    }

    float best = 0.0f;
    int bestX = 0, bestY = 0;
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            if (!exposed[y][x])
                continue;
            // everything outside of the grid counts as not exposed
            float nearest = (std::min)({ width - std::abs(offset(x, width)), height - std::abs(offset(y, height)) });
            nearest *= nearest;
            for (int otherY = 0; otherY < size; ++otherY) {
                for (int otherX = 0; otherX < size; ++otherX) {
                    if (exposed[otherY][otherX])
                        continue;
                    const float dx = (otherX - x) * 2.0f * width / size, dy = (otherY - y) * 2.0f * height / size;
                    nearest = (std::min)(nearest, dx * dx + dy * dy);
                }
            }
            if (nearest > best) {
                best = nearest;
                bestX = x;
                bestY = y;
            }
        }
    }
    if (best <= 0.0f)
        return { };

    const auto direction = unit(center + sideways.right * offset(bestX, width) + sideways.up * offset(bestY, height) - eye);
    const float distance = rayCapsuleDistance(eye, direction, wanted);
    if (distance < 0.0f) // another part with the same hitgroup
        return { };
    return { eye + direction * (distance + 1.0f), std::sqrt(best) };
}

}
