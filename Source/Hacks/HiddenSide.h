#pragma once

#include <cmath>
#include <initializer_list>

// On which side a wall hides an enemy's head from us. Anti-aim that looks for cover (freestanding) turns the body so
// that the head is on that side, above all while they peek. No game access in here.
namespace hidden_side
{

struct Cover {
    int side = 0;          // of their view: 1 left, -1 right, 0 if the walls say nothing
    float distance = 0.0f; // how far beside them the walls differ
};

// yawToUs: from them to us. blocked(offset): is there a wall between us and a place that far beside their head? Above 0
// is to the left for somebody who looks at us.
template <typename Blocked>
[[nodiscard]] Cover find(float eyeYaw, float yawToUs, Blocked blocked)
{
    // Turned sideways to us, both sides put the head at the same place as we see it
    const float facing = std::cos((eyeYaw - yawToUs) * 0.01745329f);
    if (!(std::abs(facing) >= 0.4f)) // also for NaN
        return { };

    // The closest difference counts. Right behind a corner both sides are blocked at first, and the open one is further out.
    for (const float distance : { 25.0f, 45.0f, 70.0f }) {
        const bool left = blocked(distance);
        const bool right = blocked(-distance);
        if (left != right)
            return { left == (facing > 0.0f) ? 1 : -1, distance }; // with the back to us their left is on the other side
    }
    return { };
}

}
