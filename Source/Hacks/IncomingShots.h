#pragma once

#include <algorithm>
#include <cstddef>
#include <optional>
#include <vector>

#include <CSGO/Vector.h>

// Bullets of others that came close to us, for the shot log: how often we get shot at and how often that hits tells how
// well the anti-aim works. No game access in here.
namespace incoming_shots
{

struct Shot {
    int shooter = 0;
    float time = 0.0f;
    float beside = 0.0f;  // how far the bullet's line passes from our head, in units
    bool stopped = false; // it hit something before it got to us
};

struct Path {
    float besideHead = 0.0f;
    float besideBody = 0.0f; // the distance to the closest point between feet and head
    bool stopped = false;
};

// from: where they shoot from, impact: something the bullet hit, it may have gone on from there
[[nodiscard]] inline std::optional<Path> pathOf(const csgo::Vector& from, const csgo::Vector& impact, const csgo::Vector& feet, const csgo::Vector& head) noexcept
{
    auto direction = impact - from;
    const float length = direction.length();
    if (length < 1.0f)
        return std::nullopt;
    direction /= length;

    const auto beside = [&](const csgo::Vector& point) { return (point - from - direction * (point - from).dotProduct(direction)).length(); };
    const float along = (head - from).dotProduct(direction);
    if (along <= 0.0f)
        return std::nullopt; // they shot the other way

    Path path;
    path.besideHead = path.besideBody = beside(head);
    constexpr int steps = 8;
    for (int i = 0; i < steps; ++i)
        path.besideBody = (std::min)(path.besideBody, beside(feet + (head - feet) * (static_cast<float>(i) / steps)));
    constexpr float bodyWidth = 24.0f;
    path.stopped = length + bodyWidth < along;
    return path;
}

class Tracker {
public:
    // Further away than this it wasn't meant for us
    static constexpr float close = 40.0f;

    // every impact of one bullet, and every pellet of a shotgun, arrives at the same time
    void impact(int shooter, const Path& path, float time)
    {
        if (path.besideBody > close)
            return;
        if (const auto shot = find(shooter, time); shot != shots.end()) {
            shot->beside = (std::min)(shot->beside, path.besideHead);
            shot->stopped = shot->stopped && path.stopped; // it went through what it hit first
        } else if (shots.size() < 64) {
            shots.push_back({ shooter, time, path.besideHead, path.stopped });
        }
    }

    // the damage arrives together with the impacts or right after them
    void hurt(int shooter, float time) noexcept
    {
        for (auto shot = shots.begin(); shot != shots.end(); ++shot) {
            if (shot->shooter == shooter && time >= shot->time && time - shot->time < answerTime) {
                shots.erase(shot);
                return;
            }
        }
    }

    // call until it returns nothing
    [[nodiscard]] std::optional<Shot> nextMiss(float time) noexcept
    {
        if (shots.empty() || (time >= shots.front().time && time - shots.front().time < answerTime))
            return std::nullopt;
        const auto shot = shots.front();
        shots.erase(shots.begin());
        return shot;
    }

    void clear() noexcept { shots.clear(); }

private:
    static constexpr float answerTime = 0.05f; // less than between two shots of any weapon

    [[nodiscard]] std::vector<Shot>::iterator find(int shooter, float time) noexcept
    {
        return std::find_if(shots.begin(), shots.end(), [&](const Shot& shot) { return shot.shooter == shooter && shot.time == time; });
    }

    std::vector<Shot> shots;
};

// What happened in a round or on a map
struct Totals {
    int shots = 0; // ours, with a result
    int hits = 0;
    int heads = 0;
    int spread = 0;
    int resolver = 0;
    int otherMisses = 0;
    int kills = 0;
    int deaths = 0;
    int shotsAtUs = 0;
    int hitsAtUs = 0;
    int headsAtUs = 0;

    [[nodiscard]] bool empty() const noexcept { return !shots && !shotsAtUs && !kills && !deaths; }

    Totals& operator+=(const Totals& other) noexcept
    {
        shots += other.shots;
        hits += other.hits;
        heads += other.heads;
        spread += other.spread;
        resolver += other.resolver;
        otherMisses += other.otherMisses;
        kills += other.kills;
        deaths += other.deaths;
        shotsAtUs += other.shotsAtUs;
        hitsAtUs += other.hitsAtUs;
        headsAtUs += other.headsAtUs;
        return *this;
    }
};

}
