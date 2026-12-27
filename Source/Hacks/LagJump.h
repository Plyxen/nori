#pragma once

#include <cmath>

// Somebody who holds commands back while moving fast arrives far away with the next packet. The server only goes back to
// older positions as long as no step between two of them is longer than 64 units (player_lagcompensation.cpp). Past such a
// jump it leaves the player where they are, so none of the positions before it can be hit any more. No game access in here.
class LagJump {
public:
    static constexpr float tooFar = 64.0f; // units

    // Call for every new packet of a player. True if everything we know from before it is out of reach now.
    bool add(float simulationTime, float x, float y, float z) noexcept
    {
        const float elapsed = simulationTime - time;
        if (time >= 0.0f && elapsed == 0.0f)
            return false; // the same packet again
        const bool outOfReach = time >= 0.0f && (x - lastX) * (x - lastX) + (y - lastY) * (y - lastY) + (z - lastZ) * (z - lastZ) > tooFar * tooFar;
        // after a longer time it is another life or they were out of sight, that says nothing about the next packet
        holdBack = outOfReach && elapsed > 0.0f && elapsed <= longestHoldBack ? elapsed : 0.0f;
        time = simulationTime;
        lastX = x;
        lastY = y;
        lastZ = z;
        return outOfReach;
    }

    // After a jump they can only be hit in the newest packet. Is it the wrong moment for a shot at it?
    // shownTime: the time of what is on the screen. arrival: the server's time when our shot gets there.
    [[nodiscard]] bool wrongMoment(float shownTime, float arrival) const noexcept
    {
        return holdBack > 0.0f && (shownTime < time || goneBefore(arrival)); // or still sliding there on the screen
    }

    // The next jump comes after as much time as the last one. Is it there before our bullet? Then also an older position
    // can't be hit any more.
    [[nodiscard]] bool goneBefore(float arrival) const noexcept
    {
        return holdBack > 0.0f && arrival > time + holdBack && arrival < time + holdBack + longestHoldBack;
    }

    // Is this further from the newest packet than the server goes back? With some reserve, as they move on until our shot arrives.
    [[nodiscard]] bool outOfReach(float x, float y, float z) const noexcept
    {
        constexpr float limit = tooFar - 12.0f;
        return time >= 0.0f && (x - lastX) * (x - lastX) + (y - lastY) * (y - lastY) + (z - lastZ) * (z - lastZ) > limit * limit;
    }

    // The last jump came from a clock that was turned back, so it doesn't say when the next one comes
    void onlyOnce() noexcept { holdBack = 0.0f; }

    void reset() noexcept { *this = { }; }

private:
    static constexpr float longestHoldBack = 0.3f; // seconds, 16 commands on 64 tick and a little more

    float time = -1.0f;
    float lastX = 0.0f, lastY = 0.0f, lastZ = 0.0f;
    float holdBack = 0.0f; // how long they collected commands for the last jump, 0 if the last packet was none
};
