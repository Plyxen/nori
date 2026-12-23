#pragma once

#include <algorithm>
#include <cmath>

// The rules by which the server turns our body, run for every command we create. With it the anti-aim knows when
// the lower body is about to follow the view. No game access in here.
struct ServerBody {
    float feetYaw = 0.0f;
    float lowerBodyYaw = 0.0f;
    float nextLowerBodyUpdate = 0.0f;
    float lastTime = 0.0f;

    // the difference between view and feet above which the lower body follows
    static constexpr float lowerBodyThreshold = 35.0f;

    [[nodiscard]] static float wrap(float angle) noexcept
    {
        const float wrapped = std::remainder(angle, 360.0f);
        return std::isfinite(wrapped) ? wrapped : 0.0f;
    }

    // Will the lower body move to the yaw of a command at this time, if it is far enough from the feet?
    [[nodiscard]] bool lowerBodyDue(float time, float speed) const noexcept
    {
        return speed <= 0.1f && time > nextLowerBodyUpdate;
    }

    void advance(float time, float eyeYaw, float speed, float maxDesync, float runFraction) noexcept
    {
        const float elapsed = std::clamp(time - lastTime, 0.0f, 0.25f);
        if (time < lastTime) // another map
            nextLowerBodyUpdate = time;
        lastTime = time;

        const float fromEyes = std::clamp(wrap(feetYaw - eyeYaw), -maxDesync, maxDesync);
        feetYaw = wrap(eyeYaw + fromEyes);

        if (speed > 0.1f) {
            turnFeet(eyeYaw, elapsed * (30.0f + 20.0f * runFraction));
            lowerBodyYaw = eyeYaw;
            nextLowerBodyUpdate = time + 0.22f;
        } else {
            turnFeet(lowerBodyYaw, elapsed * 100.0f);
            if (time > nextLowerBodyUpdate && std::abs(wrap(feetYaw - eyeYaw)) > lowerBodyThreshold) {
                lowerBodyYaw = eyeYaw;
                nextLowerBodyUpdate = time + 1.1f;
            }
        }
    }

private:
    void turnFeet(float to, float by) noexcept
    {
        feetYaw = wrap(feetYaw + std::clamp(wrap(to - feetYaw), -by, by));
    }
};
