#pragma once

#include <Config.h>
#include "../Memory.h"

namespace csgo
{
    struct UserCmd;
    struct Vector;
}

class ClientInterfaces;
class EngineInterfaces;

class Aimbot {
public:
    static csgo::Vector calculateRelativeAngle(const csgo::Vector& source, const csgo::Vector& destination, const csgo::Vector& viewAngles) noexcept;
    // returns whether there is a target, even if it is not the time to shoot at it yet
    bool run(Misc& misc, const EngineInterfaces& engineInterfaces, const ClientInterfaces& clientInterfaces, const OtherInterfaces& interfaces, const Config& config, const Memory& memory, csgo::UserCmd*) noexcept;

    void updateInput(const Config& config) noexcept;
};
