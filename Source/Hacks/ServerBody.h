#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

// The rules by which the server turns our body, run for every command we create. With it the anti-aim knows when
// the lower body is about to follow the view. No game access in here.
struct ServerBody {
    float feetYaw = 0.0f;
    float lowerBodyYaw = 0.0f;
    float nextLowerBodyUpdate = 0.0f;
    float lastTime = 0.0f;

    float lastLowerBodyUpdate = -1.0f; // when the lower body last moved, by our own calculation
    float seenLowerBodyYaw = 0.0f;     // what the server told us, that is some time ago
    float lastSeenChange = -1.0f;

    static constexpr float lowerBodyInterval = 1.1f;

    // the difference between view and feet above which the lower body follows
    static constexpr float lowerBodyThreshold = 35.0f;

    [[nodiscard]] static float wrap(float angle) noexcept
    {
        const float wrapped = std::remainder(angle, 360.0f);
        return std::isfinite(wrapped) ? wrapped : 0.0f;
    }

    // Will the lower body move to the yaw of a command around this time, if it is far enough from the feet?
    // The server's timer can be a tick away from ours.
    [[nodiscard]] bool lowerBodyDue(float time, float speed, float tickInterval) const noexcept
    {
        return speed <= 0.1f && (time > nextLowerBodyUpdate - tickInterval * 1.5f || time < lastLowerBodyUpdate + tickInterval * 1.5f);
    }

    // time: the server's time when it sent this yaw, at the end of a packet. The lower body copied the yaw of one
    // of our commands, so a change tells at which of them the server's timer ran out.
    void lowerBodySeen(float yaw, float time, float speed, float tickInterval) noexcept
    {
        if (time != packetTime) {
            previousPacketTime = packetTime;
            packetTime = time;
        }

        if (lastSeenChange < 0.0f || time < lastSeenChange - 1.0f || speed > 0.1f) {
            seenLowerBodyYaw = yaw;
            lastSeenChange = time;
        } else if (std::abs(wrap(yaw - seenLowerBodyYaw)) > 2.0f) {
            seenLowerBodyYaw = yaw;
            lastSeenChange = time;
            const float updateTime = timeOfCommand(yaw, tickInterval);
            if (updateTime != lastLowerBodyUpdate)
                nextLowerBodyUpdate = updateTime + lowerBodyInterval;
        }
    }

    // The lower body stays somewhere we don't want it, so the server's timer must run out at another time than ours.
    [[nodiscard]] bool outOfStep(float time, float wantedYaw, float tolerance) const noexcept
    {
        return lastSeenChange >= 0.0f && time - lastSeenChange > lowerBodyInterval + 0.4f && std::abs(wrap(seenLowerBodyYaw - wantedYaw)) > tolerance;
    }

    // Being careful hides the server's timer if the lower body already is where the careful commands put it.
    [[nodiscard]] bool stuck(float time) const noexcept
    {
        return lastSeenChange >= 0.0f && time - lastSeenChange > lowerBodyInterval * 3.0f;
    }

    // Where the body should be: this far from the yaw others see, 1 to the left of it, -1 to the right
    struct Place {
        float side = 1.0f;
        float amount = 0.0f;

        [[nodiscard]] float offset() const noexcept { return side * amount; }
    };

    // Nobody can learn a side that is drawn again for every packet. Standing, the heads of a body to the left, in
    // the middle and to the right are so far apart that a bullet only hits one of them, so there are three places to
    // guess from. Moving, the body can't turn as far and the middle is so close to both that it would only help them.
    // draw: 0 to 1
    [[nodiscard]] Place randomPlace(float draw, float fakeYaw, float maxDesync, float amount) const noexcept
    {
        constexpr float farEnough = 45.0f; // degrees
        if ((std::min)(maxDesync, amount) < farEnough)
            return { draw < 0.5f ? 1.0f : -1.0f, amount };
        if (draw < 1.0f / 3.0f)
            return { 1.0f, amount };
        if (draw < 2.0f / 3.0f)
            return { -1.0f, amount };
        return middle(fakeYaw);
    }

    // It is reached from the other side
    [[nodiscard]] Place middle(float fakeYaw) const noexcept { return { wrap(feetYaw - fakeYaw) > 0.0f ? -1.0f : 1.0f, 0.0f }; }

    // The yaw of a held back command that drags the body to this place, wherever it is now on the way there
    [[nodiscard]] static float draggingYaw(const Place& place, float fakeYaw, float maxDesync) noexcept
    {
        return fakeYaw + place.side * (place.amount + maxDesync);
    }

    // Is the body so far on the other side that the command for the middle would drag it the wrong way round?
    // With a view that jumps it can be. Then a command at closerYaw() has to come first.
    [[nodiscard]] bool tooFarFrom(const Place& place, float fakeYaw, float maxDesync) const noexcept
    {
        return place.amount == 0.0f && -place.side * wrap(feetYaw - fakeYaw) > 180.0f - maxDesync - 2.0f;
    }

    [[nodiscard]] static float closerYaw(const Place& place, float fakeYaw, float maxDesync) noexcept
    {
        return fakeYaw - place.side * maxDesync;
    }

    void advance(float time, float eyeYaw, float speed, float maxDesync, float runFraction) noexcept
    {
        history[historySize++ % history.size()] = { time, eyeYaw };

        const float elapsed = std::clamp(time - lastTime, 0.0f, 0.25f);
        if (time < lastTime - 1.0f) // another map, small steps back are corrections of our clock
            nextLowerBodyUpdate = lastLowerBodyUpdate = time;
        lastTime = time;

        const float fromEyes = std::clamp(wrap(feetYaw - eyeYaw), -maxDesync, maxDesync);
        feetYaw = wrap(eyeYaw + fromEyes);

        if (speed > 0.1f) {
            turnFeet(eyeYaw, elapsed * (30.0f + 20.0f * runFraction));
            lowerBodyYaw = eyeYaw;
            nextLowerBodyUpdate = time + 0.22f;
        } else {
            turnFeet(lowerBodyYaw, elapsed * 100.0f);
            if (time > nextLowerBodyUpdate && std::abs(wrap(feetYaw - eyeYaw)) > lowerBodyThreshold) {
                lowerBodyYaw = eyeYaw;
                nextLowerBodyUpdate = time + lowerBodyInterval;
                lastLowerBodyUpdate = time;
            }
        }
    }

private:
    struct Command {
        float time = -1.0f;
        float yaw = 0.0f;
    };

    std::array<Command, 128> history{ };
    std::size_t historySize = 0;
    float packetTime = -1.0f; // the newest answer of the server
    float previousPacketTime = -1.0f;

    // Our own estimate if it fits, else the first command of the packet that ended at this time with such a yaw.
    [[nodiscard]] float timeOfCommand(float yaw, float tickInterval) const noexcept
    {
        float result = packetTime - tickInterval;
        bool found = false;
        for (const auto& command : history) {
            if (command.time < 0.0f || command.time > packetTime + tickInterval * 0.5f || command.time < (std::max)(previousPacketTime + tickInterval * 0.5f, packetTime - tickInterval * 15.5f) || std::abs(wrap(command.yaw - yaw)) > 1.0f)
                continue;
            if (command.time == lastLowerBodyUpdate)
                return command.time;
            if (!found || command.time < result)
                result = command.time;
            found = true;
        }
        return result;
    }

    void turnFeet(float to, float by) noexcept
    {
        feetYaw = wrap(feetYaw + std::clamp(wrap(to - feetYaw), -by, by));
    }
};
