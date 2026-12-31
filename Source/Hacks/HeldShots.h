#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdio>
#include <numeric>
#include <optional>
#include <string>
#include <utility>

// Why the aimbot didn't shoot at somebody it could see, for the shot log. No game access in here.
namespace held_shots
{

enum class Reason : std::size_t {
    Damage,      // too little for the settings
    NoLine,      // they can be seen, but none of the chosen body parts
    Smoke,
    HitChance,
    Inaccuracy,
    Scope,       // not scoped in yet
    Head,        // waits for the head to show up
    Body,        // only the head can be hit and may be turned away, waits for the body
    TurningBack, // they shot a moment ago, and the server has them turned
    NextUpdate,  // the packet they stand on is too old for the server
    ClockBack,   // the server doesn't have them where we see them, see ServerClock
    AimMoving,   // the aim isn't there yet
    Flashed,
    Count
};

struct Moment {
    int target = 0;
    Reason reason = Reason::Count;
    float value = -1.0f; // damage, hit chance or inaccuracy, below 0 if there is none
    float needed = -1.0f;
};

// how things were the last time
struct Situation {
    float distance = 0.0f;
    float speed = 0.0f;
    float theirSpeed = 0.0f;
    int health = 0;
    bool scoped = false;
};

struct Held {
    int target = 0;
    float start = 0.0f;
    float last = 0.0f;
    std::array<float, static_cast<std::size_t>(Reason::Count)> seconds{ };
    std::array<float, static_cast<std::size_t>(Reason::Count)> best{ };
    std::array<float, static_cast<std::size_t>(Reason::Count)> needed{ };
    Situation situation;

    [[nodiscard]] float total() const noexcept { return std::accumulate(seconds.begin(), seconds.end(), 0.0f); }

    // the reasons, the longest one first
    [[nodiscard]] std::string text() const
    {
        static constexpr std::array<const char*, static_cast<std::size_t>(Reason::Count)> names{ "too little damage", "no chosen body part free", "smoke", "hit chance too low", "too inaccurate",
            "not scoped in", "waited for the head", "waited for the body", "they were still turned from their shot", "waited for their next packet", "they turned their clock back", "aim still moving", "flashed" };

        std::array<std::size_t, static_cast<std::size_t>(Reason::Count)> order;
        std::iota(order.begin(), order.end(), std::size_t{ 0 });
        std::stable_sort(order.begin(), order.end(), [this](auto a, auto b) { return seconds[a] > seconds[b]; });

        std::string result;
        for (const auto i : order) {
            if (seconds[i] <= 0.0f)
                break;
            char buffer[128];
            std::snprintf(buffer, sizeof(buffer), "%s%s %.2f s", result.empty() ? "" : ", ", names[i], seconds[i]);
            result += buffer;
            if (best[i] >= 0.0f) {
                const bool fraction = static_cast<Reason>(i) == Reason::Inaccuracy;
                std::snprintf(buffer, sizeof(buffer), fraction ? " (at best %.3f, allowed %.3f)" : " (at best %.0f of %.0f)", best[i], needed[i]);
                result += buffer;
            }
        }
        return result;
    }
};

class Watch {
public:
    static constexpr float shortest = 0.1f; // seconds, less than that isn't worth a line

    // Call for every command in which the weapon could have been fired at them
    void add(const Moment& moment, const Situation& situation, float time, float tickInterval) noexcept
    {
        if (moment.target < 1 || moment.target >= static_cast<int>(players.size()) || moment.reason >= Reason::Count)
            return;
        auto& player = players[static_cast<std::size_t>(moment.target)];
        if (!player.target || ended(player, time)) {
            if (player.target) // nobody asked for it in time
                waiting = player;
            player = { moment.target, time };
            player.best.fill(-1.0f);
        }
        player.last = time;
        player.situation = situation;
        const auto i = static_cast<std::size_t>(moment.reason);
        // as few of them as possible for the inaccuracy, as many as possible for the others
        if (moment.value >= 0.0f && (player.best[i] < 0.0f || (moment.reason == Reason::Inaccuracy ? moment.value < player.best[i] : moment.value > player.best[i]))) {
            player.best[i] = moment.value;
            player.needed[i] = moment.needed;
        }
        player.seconds[i] += tickInterval;
    }

    // It did shoot now. Returns why not earlier.
    [[nodiscard]] std::optional<Held> fired(int target, float time) noexcept
    {
        if (target < 1 || target >= static_cast<int>(players.size()))
            return std::nullopt;
        auto& player = players[static_cast<std::size_t>(target)];
        if (!player.target || ended(player, time)) // the older one still gets its own line
            return std::nullopt;
        const auto held = std::exchange(player, { });
        return worthIt(held) ? std::optional{ held } : std::nullopt;
    }

    // Somebody who can't be shot at any more, and wasn't
    [[nodiscard]] std::optional<Held> next(float time) noexcept
    {
        if (const auto held = std::exchange(waiting, std::nullopt); held && worthIt(*held))
            return held;
        for (auto& player : players) {
            if (!player.target || !ended(player, time))
                continue;
            if (const auto held = std::exchange(player, { }); worthIt(held))
                return held;
        }
        return std::nullopt;
    }

    void clear() noexcept { *this = { }; }

private:
    [[nodiscard]] static bool ended(const Held& player, float time) noexcept { return time < player.last || time - player.last > 0.25f; }
    [[nodiscard]] static bool worthIt(const Held& held) noexcept { return held.total() >= shortest - 0.001f; }

    std::array<Held, 65> players{ };
    std::optional<Held> waiting;
};

}
