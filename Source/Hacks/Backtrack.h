#pragma once

#include <array>
#include <cstddef>
#include <deque>
#include <optional>

#include "../JsonForward.h"
#include "LagJump.h"
#include "ServerClock.h"

#include <CSGO/matrix3x4.h>
#include <CSGO/Vector.h>
#include <CSGO/ConVar.h>

#include "../Memory.h"

namespace csgo
{
    enum class FrameStage;
    struct UserCmd;
    struct Cvar;
}

class ClientInterfaces;
class EngineInterfaces;

class Backtrack {
public:
    explicit Backtrack(const csgo::Cvar& cvar);

    void update(const EngineInterfaces& engineInterfaces, const ClientInterfaces& clientInterfaces, const OtherInterfaces& interfaces, const Memory& memory, csgo::FrameStage) noexcept;
    void run(const ClientInterfaces& clientInterfaces, const EngineInterfaces& engineInterfaces, const OtherInterfaces& interfaces, const Memory& memory, csgo::UserCmd*) noexcept;
    [[nodiscard]] bool isEnabled() const noexcept { return enabled; }

    struct Record {
        csgo::Vector origin;
        float simulationTime;
        float eyePitch; // when the pose was made. That can be a little later than the update, on the way to the next one
        csgo::matrix3x4 matrix[256];
    };

    std::deque<Record>* getRecords(std::size_t index) noexcept;
    // where the player was in that update, nothing if we don't know it any more
    [[nodiscard]] std::optional<csgo::Vector> originAt(std::size_t index, float simulationTime) const noexcept;
    // will the server go back to that time for a shot now? For old positions, the ones on the screen have validOnScreen()
    bool valid(const csgo::Engine& engine, const Memory& memory, float simtime) noexcept;
    [[nodiscard]] bool validOnScreen(const csgo::Engine& engine, const Memory& memory, float simtime) noexcept;
    // for the shot log, see backtrack_window
    struct Window {
        float left = -1.0f; // seconds
        float leftOnScreen = -1.0f;
        float age = 0.0f;
        float latencyToServer = 0.0f;
        float latencyToUs = 0.0f;
    };
    [[nodiscard]] Window window(const csgo::Engine& engine, const Memory& memory, float simtime) noexcept;
    // They jump from packet to packet and the server won't have them where we see them, see LagJump
    [[nodiscard]] bool jumpingAway(std::size_t index, float serverTime) noexcept { return enabled && lagJumps[index].wrongMoment(drawnTime(), serverTime); }
    // the same for a shot at one of their older positions
    [[nodiscard]] bool jumpsBefore(std::size_t index, float serverTime) const noexcept { return enabled && lagJumps[index].goneBefore(serverTime); }
    // They turned their clock back, so the server doesn't have them where we see them, only at older positions. See ServerClock
    [[nodiscard]] bool clockTurnedBack(std::size_t index) const noexcept { return enabled && index < clocks.size() && clocks[index].behind(); }
    // the tick count of a command that shoots at the players as they were at that time
    [[nodiscard]] int commandTick(const Memory& memory, float simulationTime) noexcept;
    // ... to hit players where they are on the screen. That is up to a tick newer than the time of the command, or older with less than one frame per tick
    [[nodiscard]] int drawnTick(const Memory& memory) const noexcept;
    // the simulation time of the players as they are on the screen
    [[nodiscard]] float drawnTime() noexcept;
    // Is everything on the screen covered by a packet? If our own packets are late, the game lets the players run on by itself
    [[nodiscard]] bool packetsInTime() noexcept { return drawnTime() <= newestPacket; }
    // the time the server goes back to for a command with that tick count: it takes off the interpolation in whole ticks
    [[nodiscard]] float targetTime(const Memory& memory) noexcept { return targetTime(memory, drawnAt); }
    [[nodiscard]] float targetTime(const Memory& memory, float drawnAt) noexcept; // ... if a frame is drawn at that time

    // GUI
    void menuBarItem() noexcept;
    void tabItem() noexcept;
    void drawGUI(bool contentOnly) noexcept;
    void drawGroup() noexcept;
  
    template <typename Configurator>
    void configure(Configurator& configurator)
    {
        configurator("Enabled", enabled).def(false);
        configurator("Ignore smoke", ignoreSmoke).def(false);
        configurator("Recoil based fov", recoilBasedFov).def(false);
        configurator("Time limit", timeLimit).def(200);
    }

private:
    float getLerp() noexcept;

    struct Cvars {
        csgo::ConVar updateRate;
        csgo::ConVar minUpdateRate;
        csgo::ConVar maxUpdateRate;
        csgo::ConVar interp;
        csgo::ConVar interpRatio;
        csgo::ConVar minInterpRatio;
        csgo::ConVar maxInterpRatio;
        csgo::ConVar maxUnlag;
    };

    bool enabled;
    bool ignoreSmoke;
    bool recoilBasedFov;
    int timeLimit;
    Cvars cvars;
    std::array<std::deque<Record>, 65> records;

    // Updates we have received but don't see yet, as the game draws everybody a moment behind
    struct Update {
        csgo::Vector origin;
        float simulationTime;
    };
    std::array<std::deque<Update>, 65> notDrawnYet;
    std::array<LagJump, 65> lagJumps;
    std::array<ServerClock, 65> clocks;
    std::array<Pace, 65> paces;
    float drawnAt = 0.0f; // the time of the last frame
    float newestPacket = 0.0f; // the server's time in the newest packet we have
    bool backtrackWindowOpen = false;
};
