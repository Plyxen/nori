#pragma once

#include <algorithm>
#include <span>

// Whom to look at first when there is not enough time for the walls of everybody. No game access in here.
namespace scan_order
{

struct Candidate {
    int index = 0; // 1 to maxPlayers
    float wall = 0.0f; // from where the line to their head goes in to where it comes out, 0: free
    bool hittableLately = false;
};

// About to come out, or close enough to the edge for a bullet to get through
inline constexpr float thinWall = 48.0f;

// The urgent ones come first, the thinner the wall the sooner. The others take turns, beginning after the player
// number first. takeTurns: everybody takes turns, so that nobody waits forever. Returns how many are urgent.
[[nodiscard]] inline int arrange(std::span<Candidate> candidates, int first, int maxPlayers, bool takeTurns) noexcept
{
    const auto urgent = [takeTurns](const Candidate& candidate) noexcept { return !takeTurns && (candidate.hittableLately || candidate.wall <= thinWall); };
    const auto wall = [](const Candidate& candidate) noexcept { return candidate.hittableLately ? -1.0f : candidate.wall; };
    const auto turn = [first, maxPlayers](const Candidate& candidate) noexcept { return (candidate.index - 1 - first + maxPlayers) % (std::max)(maxPlayers, 1); };
    std::sort(candidates.begin(), candidates.end(), [&](const Candidate& a, const Candidate& b) noexcept {
        if (urgent(a) != urgent(b))
            return urgent(a);
        if (urgent(a) && wall(a) != wall(b))
            return wall(a) < wall(b);
        return turn(a) < turn(b);
    });
    return static_cast<int>(std::count_if(candidates.begin(), candidates.end(), urgent));
}

}
