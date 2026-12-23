#pragma once

#include <algorithm>
#include <cmath>
#include <optional>

#include <CSGO/Vector.h>

// Grenade rules taken from the game: throw direction and speed from its own grenade preview code,
// bounces from the way it moves projectiles.
namespace GrenadeMath
{
    constexpr float maxThrowSpeed = 750.0f * 0.9f;
    constexpr float playerVelocityShare = 1.25f;
    constexpr float gravityScale = 0.4f;
    constexpr float heFuseTime = 1.5f;
    constexpr float molotovFuseTime = 2.0f;
    constexpr float molotovMinGroundNormal = 0.8660254f; // cos(30 degrees)

    [[nodiscard]] constexpr float throwSpeed(float strength) noexcept
    {
        return maxThrowSpeed * (std::clamp(strength, 0.0f, 1.0f) * 0.7f + 0.3f);
    }

    // the game throws up to 10 degrees above the view
    [[nodiscard]] inline float viewToThrowPitch(float pitch) noexcept
    {
        return pitch - (90.0f - std::abs(pitch)) / 9.0f;
    }

    [[nodiscard]] constexpr float throwToViewPitch(float pitch) noexcept
    {
        return pitch >= -10.0f ? (pitch + 10.0f) * 0.9f : (pitch + 10.0f) * 1.125f;
    }

    // View angles that make a grenade thrown while moving leave in the direction it would when standing still.
    // Vertical speed is left alone, so jump throws keep their extra height.
    [[nodiscard]] inline std::optional<csgo::Vector> superTossAngles(const csgo::Vector& viewAngles, const csgo::Vector& playerVelocity, float strength) noexcept
    {
        const auto wanted = csgo::Vector::fromAngle({ viewToThrowPitch(viewAngles.x), viewAngles.y, 0.0f });
        const auto carried = csgo::Vector{ playerVelocity.x, playerVelocity.y, 0.0f } * playerVelocityShare;
        const float speed = throwSpeed(strength);

        const float along = wanted.dotProduct(carried);
        const float discriminant = along * along - carried.squareLength() + speed * speed;
        if (discriminant <= 0.0f)
            return std::nullopt; // moving too fast for this throw strength
        const float resultSpeed = along + std::sqrt(discriminant);
        if (resultSpeed <= 0.0f)
            return std::nullopt;

        const auto angles = (wanted * resultSpeed - carried).toAngle();
        return csgo::Vector{ std::clamp(throwToViewPitch(angles.x), -89.0f, 89.0f), angles.y, 0.0f };
    }

    struct Hit {
        float fraction = 1.0f;
        csgo::Vector normal{ 0.0f, 0.0f, 0.0f };
    };

    struct Landing {
        csgo::Vector position;
        float time; // seconds from now
    };

    // trace(from, to) -> Hit
    template <typename TraceFunction>
    [[nodiscard]] Landing simulate(csgo::Vector position, csgo::Vector velocity, float fuse, float tickInterval, float gravity, bool molotov, TraceFunction&& trace) noexcept
    {
        if (tickInterval <= 0.0f)
            return { position, 0.0f };

        float time = 0.0f;
        for (; time < fuse; time += tickInterval) {
            const float newVerticalSpeed = velocity.z - gravity * gravityScale * tickInterval;
            const csgo::Vector move{ velocity.x * tickInterval, velocity.y * tickInterval, (velocity.z + newVerticalSpeed) * 0.5f * tickInterval };
            velocity.z = newVerticalSpeed;

            const Hit hit = trace(position, position + move);
            position += move * hit.fraction;
            if (hit.fraction >= 1.0f)
                continue;

            if (molotov && hit.normal.z >= molotovMinGroundNormal)
                break;

            velocity -= hit.normal * (2.0f * velocity.dotProduct(hit.normal));
            velocity = velocity * 0.45f;

            if (hit.normal.z > 0.7f) {
                if (velocity.squareLength() < 20.0f * 20.0f) {
                    time = fuse; // lies still until it goes off
                    break;
                }
            }

            const auto rest = velocity * ((1.0f - hit.fraction) * tickInterval);
            position += rest * trace(position, position + rest).fraction;
        }
        return { position, (std::min)(time, fuse) };
    }
}
