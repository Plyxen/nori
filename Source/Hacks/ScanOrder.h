#pragma once

#include <algorithm>
#include <array>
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

// Decides who is looked at first on every command: whoever has the thinnest wall in front, but everybody moves up
// with each command they had to wait. So somebody at a corner is there at once, and nobody waits for long.
class Order {
public:
    void begin(std::span<Candidate> candidates) noexcept
    {
        for (int i = 0; i < static_cast<int>(waited.size()); ++i)
            waited[i] = (std::min)(waited[i] + 1, 1000);
        std::sort(candidates.begin(), candidates.end(), [this](const Candidate& a, const Candidate& b) noexcept {
            const float first = rank(a), second = rank(b);
            return first != second ? first < second : a.index < b.index;
        });
        leftOut = leftOutAtCorner = false;
        looksAt = number = 0;
    }

    // For every candidate in this order. wallsLeft: false if there is nothing left for them, placesLeft: the same for
    // the search for a place to peek from
    void next(const Candidate& candidate, bool wallsLeft, bool placesLeft = true) noexcept
    {
        const bool everythingLeft = wallsLeft && placesLeft;
        if (known(candidate.index)) {
            waitedBefore[candidate.index] = waited[candidate.index];
            if (everythingLeft)
                waited[candidate.index] = 0;
        }
        leftOut |= !everythingLeft;
        leftOutAtCorner |= !wallsLeft && atCorner(candidate);
        looksAt = wallsLeft ? candidate.index : 0;
        ++number;
    }

    // After the walls of a candidate. If there weren't enough of them they keep their place. Not the first one: they
    // had everything there was, and would stay the first for ever.
    void walls(bool ranOut) noexcept
    {
        if (ranOut && looksAt && number > 1)
            keepPlace(looksAt);
        looksAt = 0;
    }

    // They were looked at, but there was no time for the rest, so they keep their place. Not the first one, see walls()
    void cutShort(const Candidate& candidate) noexcept
    {
        leftOut = true;
        if (number > 1)
            keepPlace(candidate.index);
    }

    [[nodiscard]] bool somebodyLeftOut() const noexcept { return leftOut; }
    [[nodiscard]] bool somebodyAtCornerLeftOut() const noexcept { return leftOutAtCorner; }

private:
    [[nodiscard]] static bool atCorner(const Candidate& candidate) noexcept { return candidate.hittableLately || candidate.wall <= thinWall; }
    [[nodiscard]] bool known(int index) const noexcept { return index >= 0 && index < static_cast<int>(waited.size()); }

    void keepPlace(int index) noexcept
    {
        leftOut = true;
        if (known(index))
            waited[index] = waitedBefore[index];
    }

    [[nodiscard]] float rank(const Candidate& candidate) const noexcept
    {
        constexpr float thickWall = 2.0f * thinWall, perCommand = 16.0f;
        return (candidate.hittableLately ? 0.0f : (std::min)(candidate.wall, thickWall)) - perCommand * static_cast<float>(known(candidate.index) ? waited[candidate.index] : 0);
    }

    std::array<int, 65> waited{ }; // commands
    std::array<int, 65> waitedBefore{ }; // this command
    int number = 0;  // how many were next() on this command
    int looksAt = 0; // whose walls are being checked, 0: nobody's
    bool leftOut = false;
    bool leftOutAtCorner = false;
};

}
