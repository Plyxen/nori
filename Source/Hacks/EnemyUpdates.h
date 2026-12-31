#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <string>

#include "LegsSide.h"

// What an enemy sent in their last packets, for the shot log and to read their legs. The resolver only keeps what it needs,
// this is what is needed to find out afterwards why it was wrong. No game access in here.
namespace enemy_updates
{

struct Update {
    float simulationTime = 0.0f;
    float yaw = 0.0f;
    float pitch = 0.0f;
    float lowerBodyYaw = 0.0f;
    float x = 0.0f, y = 0.0f; // where they are
    bool inAir = false;
    bool ducking = false;
    float speed = 0.0f, moveYaw = 0.0f; // where they go
    // The layer with the legs as the server sent it. Its rate depends on where the feet point while they run.
    int legs = 0;              // the animation, 0 if unknown
    float legsRate = 0.0f, legsWeight = 0.0f, legsCycle = 0.0f;
    float strafeWeight = 0.0f; // of the next layer
    float duckAmount = 0.0f;
    float maxSpeed = 260.0f; // with their weapon, the server takes this without one
    // filled in by add()
    int ticks = 0;            // how many commands came together, below 0 if they turned their clock back
    bool stored = true;       // by the server, see ServerClock
    float moved = 0.0f;       // since the packet before
    float wayYaw = 0.0f;      // in this direction
    // What LegsSide.h reads from the legs
    bool feetKnown = false;
    int feetSide = 0;
    float feetOffset = 0.0f;  // feet yaw minus view yaw
    float misfit = -1.0f;     // how badly it explains the legs, below 0 if it can't say
};

class History {
public:
    void add(Update update, float tickInterval) noexcept
    {
        const float elapsed = count ? update.simulationTime - newest().simulationTime : 0.0f;
        if (count && elapsed == 0.0f)
            return; // nothing new came
        if (std::abs(elapsed) > 0.5f) { // out of sight, a new round or somebody else
            count = 0;
            legs.reset();
        } else if (elapsed < 0.0f) {
            legs.reset();
        }
        update.stored = !count || update.simulationTime > newestStored;
        if (update.stored)
            newestStored = update.simulationTime;
        if (count) {
            update.ticks = static_cast<int>(std::lround(elapsed / tickInterval));
            update.moved = std::hypot(update.x - newest().x, update.y - newest().y);
            update.wayYaw = update.moved > 0.0f ? std::atan2(update.y - newest().y, update.x - newest().x) * 57.29578f : 0.0f;
        }

        legs::Packet packet{ .simulationTime = update.simulationTime, .commands = (std::max)(update.ticks, 1), .tickInterval = tickInterval, .eyeYaw = update.yaw,
            .maxSpeed = update.maxSpeed, .duckAmount = update.duckAmount, .onGround = !update.inAir, .sequence = update.legs, .rate = update.legsRate,
            .weight = update.legsWeight, .cycle = update.legsCycle, .strafeWeight = update.strafeWeight };
        legs::setWay(packet, update.x, update.y, count ? newest().x : update.x, count ? newest().y : update.y);
        const auto& result = legs.add(packet);
        update.feetKnown = result.has_value();
        update.feetSide = result ? result->side : 0;
        update.feetOffset = result ? result->feetOffset : 0.0f;
        update.misfit = legs.misfit();
        updates[static_cast<std::size_t>(count++) % updates.size()] = update;
    }

    // For the resolver: the side of their feet in the update with this time, 0 if the legs don't tell or don't fit well
    [[nodiscard]] int legsSide(float simulationTime) const noexcept
    {
        if (!count || newest().simulationTime != simulationTime || !newest().feetKnown)
            return 0;
        return newest().misfit >= 0.0f && newest().misfit <= 2.0f ? newest().feetSide : 0;
    }

    // time: what the server goes back to for the shot, yawToUs: from them to us
    [[nodiscard]] std::string text(float time, float yawToUs, float tickInterval) const
    {
        const int known = (std::min)(count, static_cast<int>(updates.size()));
        if (!known)
            return "";

        int shotAt = 0; // the newest one that isn't later, as the server chooses it
        while (shotAt < known && (!at(shotAt).stored || at(shotAt).simulationTime > time + 0.001f))
            ++shotAt;

        // Later than that packet, the server blends their place and view with the next one. We may not have that one yet.
        const bool between = shotAt < known && time > at(shotAt).simulationTime + tickInterval * 0.5f;

        std::string result = " | their packets, newest first (ticks: view away from us/pitch/lower body from the view, * is the one shot at, ~ the next one if it was between the two):";
        const int shown = (std::min)(known, (std::max)(8, shotAt + 5));
        for (int i = 0; i < shown; ++i) {
            const auto& update = at(i);
            char buffer[192];
            std::snprintf(buffer, sizeof(buffer), "%s %s%dt: %+.1f/%.0f/%+.0f", i ? "," : "", i == shotAt ? "*" : between && i == shotAt - 1 ? "~" : "", update.ticks, delta(update.yaw, yawToUs), update.pitch, delta(update.lowerBodyYaw, update.yaw));
            result += buffer;
            if (!update.stored)
                result += " not stored";
            if (update.inAir)
                result += " air";
            if (update.ducking)
                result += " duck";
            if (update.legs && (update.speed > 1.0f || update.moved > 0.0f)) {
                std::snprintf(buffer, sizeof(buffer), " legs %d %.6f/%.3f/%.5f run %+.1f %.1f way %+.1f %.2f max %.0f", update.legs, update.legsRate, update.legsWeight, update.legsCycle, delta(update.moveYaw, update.yaw), update.speed,
                    delta(update.wayYaw, update.yaw), update.moved, update.maxSpeed);
                result += buffer;
                if (update.duckAmount > 0.0f || update.strafeWeight > 0.0f) {
                    std::snprintf(buffer, sizeof(buffer), " duck %.2f strafe %.2f", update.duckAmount, update.strafeWeight);
                    result += buffer;
                }
                if (update.feetKnown)
                    std::snprintf(buffer, sizeof(buffer), " feet %+.0f (off %.1f)", update.feetOffset, update.misfit);
                else
                    std::snprintf(buffer, sizeof(buffer), " feet ? (off %.1f)", update.misfit);
                result += buffer;
            }
            if (update.moved > tooFar) {
                std::snprintf(buffer, sizeof(buffer), " moved %.0fu", update.moved);
                result += buffer;
            }
        }
        if (shotAt == known)
            result += ", the one shot at is older";
        else if (between && shotAt == 0)
            result += ", or one that came later";
        return result;
    }

private:
    // the server doesn't go back past a packet in which somebody moved further than this
    static constexpr float tooFar = 64.0f;

    [[nodiscard]] static float delta(float to, float from) noexcept
    {
        const float result = std::remainder(to - from, 360.0f);
        return std::isfinite(result) ? result : 0.0f;
    }

    [[nodiscard]] const Update& at(int age) const noexcept { return updates[static_cast<std::size_t>(count - 1 - age) % updates.size()]; }
    [[nodiscard]] const Update& newest() const noexcept { return at(0); }

    std::array<Update, 24> updates{ };
    int count = 0;
    float newestStored = 0.0f;
    legs::Player legs;
};

}
