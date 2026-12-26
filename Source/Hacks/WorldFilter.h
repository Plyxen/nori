#pragma once

#include <algorithm>
#include <array>

#include <CSGO/EngineTrace.h>
#include <CSGO/EntityList.h>
#include <Interfaces/ClientInterfaces.h>

// Players of the past are not where the game's traces would find them, so only the world counts. The filter is also
// asked about things that aren't entities (static props), so players are recognised by their address.
struct WorldFilter : csgo::TraceFilter {
    WorldFilter(const ClientInterfaces& clientInterfaces, int maxClients) noexcept : TraceFilter{ nullptr }
    {
        for (int i = 1; i <= maxClients && i < static_cast<int>(players.size()); ++i)
            players[i] = clientInterfaces.getEntityList().getEntity(i);
        world = clientInterfaces.getEntityList().getEntity(0);
    }

    bool shouldHitEntity(csgo::EntityPOD* entity, int) override
    {
        return std::find(players.begin() + 1, players.end(), entity) == players.end();
    }

    std::array<csgo::EntityPOD*, 65> players{ };
    csgo::EntityPOD* world = nullptr;
};
