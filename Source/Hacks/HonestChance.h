#pragma once

#include <algorithm>
#include <array>
#include <cstddef>

#include "ResolverLogic.h"

// How likely a bullet hits somebody whose body may be turned to either side. The chance for the side we believe in alone
// is far too good: in the matches of 2026-12-26 and 27 shots at the head of somebody who looked down had 93 % on average
// and 27 % hit, at the body it was 96 % and 61 %. No game access in here.
namespace honest_chance
{

// How much each side counts. However sure the resolver is, the logs don't show that it is right more often then.
[[nodiscard]] inline resolver::Sides weights(const resolver::Sides& probability) noexcept
{
    constexpr float most = 0.6f;
    const float total = probability[0] + probability[1] + probability[2];
    if (!(total > 0.0f) || !(total < 1e6f) || *std::min_element(probability.begin(), probability.end()) < 0.0f)
        return { 1.0f / 3.0f, 1.0f / 3.0f, 1.0f / 3.0f };
    resolver::Sides result{ probability[0] / total, probability[1] / total, probability[2] / total };
    for (std::size_t i = 0; i < result.size(); ++i) {
        if (result[i] <= most)
            continue;
        // what is too much goes to the other two, there can only be one like that
        const std::size_t a = (i + 1) % 3, b = (i + 2) % 3;
        const float others = result[a] + result[b];
        const float partOfA = others > 0.0f ? result[a] / others : 0.5f;
        result[i] = most;
        result[a] = (1.0f - most) * partOfA;
        result[b] = (1.0f - most) * (1.0f - partOfA);
        break;
    }
    return result;
}

enum class Ready {
    No,
    IfRight, // likely enough to hit only if the body is on the side we believe in
    Anyway
};

// All from 0 to 1. believed: the chance if the body is where we have it, overall: over all sides
[[nodiscard]] constexpr Ready ready(float believed, float overall, float wanted) noexcept
{
    constexpr float tolerance = 0.03f; // it is checked again with more samples
    if (wanted <= 0.0f)
        return Ready::Anyway;
    if (!(believed + tolerance >= wanted))
        return Ready::No;
    return overall + tolerance >= wanted ? Ready::Anyway : Ready::IfRight;
}

// Somebody who comes around a corner often shows the head first and the body a moment later. This waits for it, once for
// each time they show up. Every target has its own time: two of them in turn must not start it again and again.
class ShortWait {
public:
    static constexpr float longest = 0.1f;

    [[nodiscard]] bool wait(int target, float time) noexcept
    {
        if (target < 0 || target >= static_cast<int>(players.size()))
            return false;
        auto& player = players[static_cast<std::size_t>(target)];
        if (!(time >= player.lastAsked && time - player.lastAsked <= 0.5f))
            player.since = time;
        player.lastAsked = time;
        return time - player.since < longest;
    }

private:
    struct Player {
        float since = 0.0f;
        float lastAsked = 0.0f;
    };
    std::array<Player, 65> players{ };
};

}
