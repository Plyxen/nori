#pragma once

#include <algorithm>
#include <cmath>

// How far the server goes back to for a shot (CLagCompensationManager::StartLagCompensation in server.dll). If a shot asks
// for more, the server takes the time it thinks we see instead, and the shot misses everybody who moves. No game access in here.
// It takes its own latency for that, most likely about both ways together, maybe less.
namespace backtrack_window
{
    constexpr float serverLimit = 0.2f;

    // Seconds that are left until the server refuses, below 0 if it already does. For the choice of an old position,
    // where another one is just as good: the worst case of what the server may take.
    // age: how long ago it was when the command runs. Latency in seconds, each way. maxUnlag: sv_maxunlag
    [[nodiscard]] inline float leftWith(float age, float latency, float lerp, float maxUnlag) noexcept
    {
        return serverLimit - std::abs(std::clamp(latency + lerp, 0.0f, maxUnlag) - age);
    }

    [[nodiscard]] inline float left(float age, float latencyToServer, float latencyToUs, float lerp, float maxUnlag) noexcept
    {
        return (std::min)(leftWith(age, latencyToServer, lerp, maxUnlag), leftWith(age, latencyToServer + latencyToUs, lerp, maxUnlag));
    }
    // From real shots at 64 tick with 93 + 17 ms: at the edge, 11 and 12 ticks back, 0 of 21 hit somebody who moved, while
    // there were hits up to 10. This leaves 8 ticks. The shot log has the numbers to find the limit.
    constexpr float margin = 0.045f;

    // For what is on the screen
    [[nodiscard]] inline float leftOnScreen(float age, float latencyToServer, float latencyToUs, float lerp, float maxUnlag) noexcept
    {
        return leftWith(age, latencyToServer + latencyToUs, lerp, maxUnlag);
    }
    // The bullet needs a moment to the server. From real shots at the newest update of somebody who holds commands back,
    // at 64 tick with 93 + 17 ms: 10 to 13 ticks old 0 of 8 hit, up to 4 ticks 8 of 22. The next update comes soon then.
    constexpr float marginOnScreen = 0.045f;
}
