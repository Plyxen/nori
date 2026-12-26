#pragma once

#include <algorithm>
#include <cmath>

// How far the server goes back to for a shot (CLagCompensationManager::StartLagCompensation in server.dll). If a shot asks
// for more, the server takes the time it thinks we see instead, and the shot misses everybody who moves. No game access in here.
namespace backtrack_window
{
    constexpr float serverLimit = 0.2f;
    // The tick of the command is rounded, and the server uses the latency of its last packet to us, which we only know roughly
    constexpr float margin = 0.031f;

    // Seconds that are left until the server refuses, below 0 if it already does.
    // age: how long ago it was when the command runs. Latency in seconds, each way. maxUnlag: sv_maxunlag
    [[nodiscard]] inline float left(float age, float latencyToServer, float latencyToUs, float lerp, float maxUnlag) noexcept
    {
        // the server only counts its own way to us, so take the worse case of that and both ways
        const auto leftWith = [&](float latency) { return serverLimit - std::abs(std::clamp(latency + lerp, 0.0f, maxUnlag) - age); };
        return (std::min)({ leftWith(latencyToServer), leftWith(latencyToUs), leftWith(latencyToServer + latencyToUs) });
    }
}
