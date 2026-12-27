#pragma once

#include <algorithm>
#include <cmath>

// How many commands may be held back, and when it is better not to. No game access in here.
namespace fake_lag
{

// The server runs at most 16 commands per packet (sv_maxusrcmdprocessticks) and drops the rest. Its value can't be
// read from the client, so stay a little under the default.
inline constexpr int most = 14;

// A packet has room for 15 new commands (CL_SendMove in engine.dll), the server never runs an older one and moves us back.
// In a slow frame the engine makes two commands and never sends the first one. If that is the 15th, it has to go out
// anyway. Ask before the angles are chosen, a held back command gets other ones.
[[nodiscard]] constexpr bool mustSend(int heldBack) noexcept { return heldBack >= most; }

// On 128 tick a late packet is late by twice as many commands, so fewer can wait
[[nodiscard]] constexpr int mostAt(float tickInterval) noexcept { return tickInterval > 0.0f && tickInterval < 0.01f ? 10 : most; }

// While an auto peek key is held. If a packet is late or lost, the server repeats the last command in the meantime or
// never runs some of ours. Running straight on nobody notices, but a peek stops and turns around, and then we are pulled back.
inline constexpr int mostWhilePeeking = 6;

[[nodiscard]] constexpr int limitFor(int setting, bool peeking, float tickInterval) noexcept { return std::clamp(setting, 1, peeking ? mostWhilePeeking : mostAt(tickInterval)); }

// The server reads 3 voice messages per packet and throws the rest of it away, and our commands come after them. There is
// at most one for each command, one more when the key is let go and one from cheat_signature every few seconds. So two
// commands in a packet are safe.
inline constexpr int mostWhileTalking = 1;

[[nodiscard]] constexpr int whileTalking(int limit, bool talking) noexcept { return talking ? (std::min)(limit, mostWhileTalking) : limit; }

// Everybody sees where we really look in the packet with our shot. Until the next one arrives that is our newest
// picture, so that one shouldn't be held back.
class AfterShot {
public:
    void shot() noexcept { state = State::Shot; }

    // heldBack: commands already held back in this packet. Call for every command that is no shot.
    [[nodiscard]] bool sendSoon(int heldBack) noexcept
    {
        if (heldBack == 0 && state != State::None) // a new packet begins
            state = state == State::Shot ? State::NextPacket : State::None;
        return state != State::None;
    }

private:
    enum class State { None, Shot, NextPacket };
    State state = State::None;
};

// Adaptive: about one held back command per 64 units travelled, at most the limit. Standing there is no way to hide,
// and the first packet of a peek begins with the first step.
[[nodiscard]] inline int adaptive(float speed, float tickInterval, int limit) noexcept
{
    constexpr float standing = 15.0f;
    if (!(speed >= standing))
        return 0;
    return std::clamp(static_cast<int>(std::ceil(64.0f / (speed * tickInterval))), 1, limit);
}

// The limit of a packet can only go up while it is filled. Turning around in a peek we stand for a moment, and that is
// the worst place to send one from.
class PacketLimit {
public:
    [[nodiscard]] int update(int heldBack, int wanted) noexcept { return limit = heldBack == 0 ? wanted : (std::max)(limit, wanted); }

private:
    int limit = 0;
};

// Turning the lower body away takes up to 4 commands and the body back another one. If they don't all fit into the
// packet, it shows the body on the wrong side.
[[nodiscard]] constexpr bool timeForLowerBody(int heldBack, bool started) noexcept { return started || heldBack <= most - 5; }

}
