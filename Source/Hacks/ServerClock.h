#pragma once

// Which updates of a player does the server keep to go back to? Only those with a later simulation time than all before
// (server.dll 0x1033C3BA). Somebody with a cheat can turn their clock back by up to 14 commands. Until it has caught up,
// the server stores nothing of them, and a shot at them meets the last place it did store, not the one on our screen.
// In two days of logs 4 of 84 shots hit in that time, and 122 of 221 otherwise. No game access in here.
class ServerClock {
public:
    // Call with the simulation time of a player as often as you like. True if it is a new update.
    bool isNew(float simulationTime) noexcept
    {
        if (simulationTime == last)
            return false;
        last = simulationTime;
        // further back than any cheat gets: a new map or somebody else
        wasBehind = isBehind;
        isBehind = newestStored >= 0.0f && simulationTime <= newestStored && newestStored - simulationTime < furthest
            && !(unseen && simulationTime == newestStored); // the one from before they were out of sight
        unseen = false;
        if (!isBehind)
            newestStored = simulationTime;
        return true;
    }

    // The server has nothing of the newest update
    [[nodiscard]] bool behind() const noexcept { return isBehind; }
    // The newest update is the first one it stored again
    [[nodiscard]] bool caughtUp() const noexcept { return wasBehind && !isBehind; }
    // Seconds until it stores them again
    [[nodiscard]] float left() const noexcept { return isBehind ? newestStored - last : 0.0f; }

    // What we knew is still right for the server, but the next update is a new one even if its time is the same
    void outOfSight() noexcept
    {
        last = -1.0f;
        unseen = !isBehind;
    }

private:
    static constexpr float furthest = 0.5f; // seconds

    float last = -1.0f;
    float newestStored = -1.0f;
    bool isBehind = false;
    bool wasBehind = false;
    bool unseen = false;
};
