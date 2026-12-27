#pragma once

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <optional>
#include <string>

// For the shot log: did the game stutter while an auto peek key was held, and because of whom? No game access in here.
namespace lag_watch
{

struct Command {
    float time = 0.0f;       // seconds, a clock that doesn't stop
    float tick = 1.0f / 64;  // seconds
    float work = 0.0f;       // ms Nori took for the last command
    float search = 0.0f;     // ... of it for the place to step out to
    float x = 0.0f, y = 0.0f;   // where this command leads
    float vx = 0.0f, vy = 0.0f; // and how fast
    int heldBack = 0;        // commands in this packet so far
    bool outOfTime = false;  // the aimbot had to leave something for the next command
    bool stopped = false;    // the aimbot stopped us to shoot
    bool cornerLeftOut = false; // no time for somebody about to come out
};

class Peek {
public:
    // Call for every command. Returns a text once the key is let go.
    [[nodiscard]] std::optional<std::string> update(const char* key, const Command& command) noexcept
    {
        std::optional<std::string> result;
        if (key != name) {
            if (name && count >= 16)
                result = text();
            *this = { };
            name = key;
        } else if (name) {
            const float gap = (command.time - last.time) * 1000.0f;
            longestGap = (std::max)(longestGap, gap);
            late += gap > command.tick * 2000.0f + 5.0f;
            // The way since the last command, against our speed. The game moves us when the server disagrees.
            const float off = std::hypot(command.x - last.x - command.vx * command.tick, command.y - last.y - command.vy * command.tick);
            if (off > 1.5f) { // one lost command of a slow walk
                ++jumps;
                longestJump = (std::max)(longestJump, off);
            }
            work += command.work;
            mostWork = (std::max)(mostWork, command.work);
            mostSearch = (std::max)(mostSearch, command.search);
            mostHeldBack = (std::max)(mostHeldBack, command.heldBack);
            outOfTime += command.outOfTime;
            stopped += command.stopped;
            cornerLeftOut += command.cornerLeftOut;
            ++count;
        }
        last = command;
        return result;
    }

private:
    [[nodiscard]] std::string text() const noexcept
    {
        char buffer[400];
        std::snprintf(buffer, sizeof(buffer), "Held %s for %d commands: Nori took %.1f ms per command, %.1f at most (%.1f to find the place), left something for later in %d, somebody at a corner in %d | %d commands came late, longest gap %.0f ms | moved by the server %d times, %.0fu at most | up to %d held back | stopped to shoot in %d",
            name, count, work / count, mostWork, mostSearch, outOfTime, cornerLeftOut, late, longestGap, jumps, longestJump, mostHeldBack, stopped);
        return buffer;
    }

    const char* name = nullptr; // always one of the same two texts
    Command last;
    int count = 0, late = 0, jumps = 0, outOfTime = 0, stopped = 0, cornerLeftOut = 0, mostHeldBack = 0;
    float work = 0.0f, mostWork = 0.0f, mostSearch = 0.0f, longestGap = 0.0f, longestJump = 0.0f;
};

}
