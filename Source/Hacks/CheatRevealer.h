#pragma once

#include <array>
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <utility>

// Many cheats tell each other where the enemies are by sending voice messages without any sound in them. The server
// passes them on to everybody, and the fields show which cheat they come from. Nothing is sent here, only read.
// What the fields mean is documented by https://github.com/tickcount/voice-listener.lua
namespace cheat_revealer
{

// The fields of CSVCMsg_VoiceData which matter
struct VoiceMessage {
    std::uint64_t xuid = 0;
    std::uint32_t format = 0;
    std::uint32_t sequenceBytes = 0;
    std::uint32_t sectionNumber = 0;
    std::uint32_t uncompressedSampleOffset = 0;
    std::uint32_t fieldsSet = 0; // one bit for each field
    bool hasSound = false;
};

// Our own mark, "Nori" in the xuid field. It says which cheat this is and nothing else.
constexpr std::uint64_t noriXuid = 0x69726F4E'69726F4E;

namespace detail
{

// The first block of GameSense's message, decrypted: RC4, then a block cipher with 16 bit words
[[nodiscard]] inline std::uint16_t gamesenseCheck(const VoiceMessage& message) noexcept
{
    constexpr std::array<std::uint8_t, 16> key{ 0x68, 0x33, 0x05, 0x97, 0x36, 0x06, 0xD4, 0xEA, 0x4F, 0xC4, 0xA4, 0x3E, 0x85, 0xB2, 0xAC, 0x0F };

    std::array<std::uint8_t, 256> state;
    for (std::size_t i = 0; i < state.size(); ++i)
        state[i] = static_cast<std::uint8_t>(i);
    for (std::uint32_t i = 0, j = 0; i < 256; ++i) {
        j = (j + state[i] + key[i % key.size()]) & 0xFF;
        std::swap(state[i], state[j]);
    }

    std::uint8_t i = 0, j = 0;
    const auto next = [&]() noexcept {
        j = static_cast<std::uint8_t>(j + state[++i]);
        std::swap(state[i], state[j]);
        return state[static_cast<std::uint8_t>(state[i] + state[j])];
    };
    for (int skipped = 0; skipped < 128; ++skipped)
        static_cast<void>(next());

    // the message starts with the xuid, the block is in its bytes 2 to 5
    std::array<std::uint8_t, 6> bytes;
    for (std::size_t k = 0; k < bytes.size(); ++k)
        bytes[k] = static_cast<std::uint8_t>(message.xuid >> (k * 8)) ^ next();
    auto a = static_cast<std::uint16_t>(bytes[2] | bytes[3] << 8);
    auto b = static_cast<std::uint16_t>(bytes[4] | bytes[5] << 8);

    std::uint32_t roundKey = 0x91D58E85;
    for (int round = 0; round < 15; ++round) {
        b = static_cast<std::uint16_t>(a ^ std::rotr(static_cast<std::uint16_t>(b - roundKey), a & 15));
        roundKey = std::rotl(roundKey, 1);
        a = static_cast<std::uint16_t>(b ^ std::rotr(static_cast<std::uint16_t>(a - roundKey), b & 15));
        roundKey = std::rotl(roundKey, 1);
    }
    return static_cast<std::uint16_t>(a - std::rotl(roundKey, 1));
}

}

// The name of the cheat, nullptr if the message is normal voice or not known.
// senderIndex and senderXuidLow belong to the player who sent it
[[nodiscard]] inline const char* identify(const VoiceMessage& message, int senderIndex, std::uint32_t senderXuidLow) noexcept
{
    if (message.sequenceBytes == 0 && message.sectionNumber == 0 && message.uncompressedSampleOffset == 0)
        return nullptr;

    constexpr std::uint32_t neededFields = 0x185, formatField = 0x40;
    if (!message.hasSound && message.xuid == noriXuid)
        return "nori";
    if (!message.hasSound && message.format == 0 && (message.fieldsSet & formatField) && (message.fieldsSet & neededFields) == neededFields) {
        if ((detail::gamesenseCheck(message) ^ senderXuidLow >> 16) == 0x2424)
            return "gamesense";

        switch (message.xuid & 0xFFFF) {
        case 0x7FFA:
        case 0x7FFB: return "fatality";
        case 0x57FA: return "onetap";
        case 0x7FFC:
        case 0x7FFD: return "ev0lve";
        case 0x695B:
        case 0xAFF1:
        case 0x1B39: return "pandora";
        case 0x234:
        case 0x134: return "rifk7";
        }
        if ((message.uncompressedSampleOffset & 0xFFFF) == 0x7275)
            return "plaguecheat";
        return nullptr;
    }

    // primordial sends the index of the player it is about, which has to be the sender
    const std::uint32_t sequence = message.sequenceBytes;
    const auto check = static_cast<std::uint8_t>(((sequence ^ message.uncompressedSampleOffset >> 16) & 0xFF) - (sequence >> 16));
    if (check == 0x4D && static_cast<int>((sequence >> 16 ^ sequence >> 8) & 0xFF) == senderIndex)
        return "primordial";
    return nullptr;
}

// Neverlose encrypts everything and has no fixed mark. But a part of its messages comes again a few messages later, while
// GameSense never sends the same thing twice. The Cheat Revealer script for GameSense finds it by that as well
// (https://github.com/dave8x3/revealer-lua). It is a sign and no proof, but a player it named said that it is right.
class NeverloseSigns {
public:
    static constexpr const char* name = "neverlose";

    // Call for every message that isn't from a known cheat. Returns whether it looks like Neverlose.
    [[nodiscard]] bool add(const VoiceMessage& message) noexcept
    {
        const auto value = static_cast<std::uint32_t>(message.xuid >> 32);
        if (message.hasSound || message.format != 0 || (message.fieldsSet & 0x1C5) != 0x1C5 || value == 0)
            return false;

        values[static_cast<std::size_t>(count++) % values.size()] = value;
        if (count < static_cast<int>(values.size()))
            return false;

        const auto at = [this](std::size_t i) noexcept { return values[(static_cast<std::size_t>(count) + i) % values.size()]; };
        int different = 0, again = 0;
        for (std::size_t i = 0; i < values.size(); ++i) {
            bool seen = false, seenLongAgo = false;
            for (std::size_t k = 0; k < i; ++k) {
                seen |= at(k) == at(i);
                seenLongAgo |= at(k) == at(i) && i - k >= 4;
            }
            different += seen ? 0 : 1;
            again += seenLongAgo ? 1 : 0;
        }
        return different >= 6 && again >= 2; // with only a few values it is a cheat that always sends the same
    }

private:
    std::array<std::uint32_t, 24> values{ };
    int count = 0;
};

// Somebody who shares nothing, but clearly uses anti-aim
inline constexpr const char* unknownCheat = "unknown cheat";

// Looking straight down or up and holding commands back at the same time, for seconds. A slow PC holds commands back as
// well, and everybody looks at the floor once in a while, but hardly ever both for that long.
class AntiAimSigns {
public:
    // Call for every update of a living player. Returns whether it is anti-aim.
    // holdsBack: only what was measured, not guessed from where they look. nullopt if it can't be told.
    [[nodiscard]] bool add(int userId, std::optional<bool> holdsBack, float pitch, float simulationTime) noexcept
    {
        if (userId != player) {
            player = userId;
            seconds = 0.0f;
            lastTime = simulationTime;
        }
        constexpr float enough = 8.0f;
        float elapsed = simulationTime - std::exchange(lastTime, simulationTime);
        if (!(elapsed > 0.0f && elapsed < 0.3f)) // they were out of sight, that says nothing
            elapsed = 0.0f;
        const bool straight = std::abs(std::remainder(pitch, 360.0f)) >= 80.0f;
        if (holdsBack || !straight)
            seconds = std::clamp(seconds + (straight && *holdsBack ? elapsed : -2.0f * elapsed), 0.0f, enough);
        return seconds >= enough;
    }

private:
    int player = 0;
    float lastTime = 0.0f;
    float seconds = 0.0f;
};

// What we know about the players. One message may look like a cheat's by accident, several in a row don't.
class Players {
public:
    void seen(int index, int userId, const char* cheat, float time) noexcept
    {
        if (!cheat || index < 1 || index >= static_cast<int>(players.size()))
            return;
        auto& player = players[index];
        // Only a sign, it doesn't replace a cheat with a clear mark. One message may have such a mark by accident.
        if (cheat == NeverloseSigns::name && player.cheat && player.cheat != cheat && player.userId == userId && !expired(player, time)
            && (player.messages >= neededMessages || time - player.lastSeen < 5.0f))
            return;
        if (player.userId != userId || player.cheat != cheat || expired(player, time))
            player = { cheat, userId, 0, time };
        ++player.messages;
        player.lastSeen = time;
        if (player.messages >= neededMessages)
            known[index] = { cheat, userId };
    }

    // Only as long as nothing better is known, and it isn't remembered for another day
    void usesAntiAim(int index, int userId) noexcept
    {
        if (index >= 1 && index < static_cast<int>(known.size()) && known[index].userId != userId)
            known[index] = { unknownCheat, userId };
    }

    // What we found out about this player on another day, or before Nori was loaded again. New messages count more.
    void remember(int index, int userId, std::string_view name) noexcept
    {
        if (index < 1 || index >= static_cast<int>(known.size()) || (known[index].userId == userId && known[index].cheat != unknownCheat))
            return;
        for (const auto cheat : { "gamesense", "fatality", "onetap", "ev0lve", "pandora", "rifk7", "plaguecheat", "primordial", "nori", NeverloseSigns::name }) {
            if (name == cheat)
                known[index] = { cheat, userId };
        }
        if (name == "neverlose?") // what older versions saved
            known[index] = { NeverloseSigns::name, userId };
    }

    // Together with the profiles. Who still sends messages is recognised again after a few of them.
    void forget() noexcept { *this = { }; }

    // Many send nothing for minutes, so it stays until they leave or show another cheat
    [[nodiscard]] const char* cheatOf(int index, int userId) const noexcept
    {
        if (index < 1 || index >= static_cast<int>(known.size()))
            return nullptr;
        return known[index].userId == userId ? known[index].cheat : nullptr;
    }

private:
    static constexpr int neededMessages = 4;
    static constexpr float lifetime = 120.0f;

    struct Player {
        const char* cheat = nullptr;
        int userId = 0;
        int messages = 0;
        float lastSeen = 0.0f;
    };

    [[nodiscard]] static bool expired(const Player& player, float time) noexcept
    {
        return time < player.lastSeen || time - player.lastSeen > lifetime;
    }

    struct Known {
        const char* cheat = nullptr;
        int userId = 0;
    };

    std::array<Player, 65> players{ };
    std::array<Known, 65> known{ };
};

inline Players players;

}
