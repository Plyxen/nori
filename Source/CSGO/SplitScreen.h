#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include <Platform/Macros/IsPlatform.h>
#include <Utils/Pad.h>

namespace csgo
{

struct ClientState {};

// CSVCMsg_VoiceData
struct VoiceData {
    PAD(8);
    int client;
    int audibleMask;
    std::uint64_t xuid;
    const std::string* sound;
    int proximity;
    std::uint32_t format;
    std::uint32_t sequenceBytes;
    std::uint32_t sectionNumber;
    std::uint32_t uncompressedSampleOffset;
    PAD(4);
    std::uint32_t fieldsSet;
};

#if IS_WIN32()
static_assert(offsetof(VoiceData, xuid) == 0x10 && offsetof(VoiceData, format) == 0x20 && offsetof(VoiceData, fieldsSet) == 0x34);
#endif

// CCLCMsg_VoiceData as the engine sends it, made by its own constructor
struct ClientVoiceMessage {
    PAD(24);
    std::uint64_t xuid;
    std::uint32_t format;
    std::uint32_t sequenceBytes;
    std::uint32_t sectionNumber;
    std::uint32_t uncompressedSampleOffset;
    PAD(4);
    std::uint32_t fieldsSet;
    PAD(32);
};

#if IS_WIN32()
static_assert(offsetof(ClientVoiceMessage, fieldsSet) == 0x34 && sizeof(ClientVoiceMessage) == 0x58);
#endif

struct SplitScreen {
    void* vmt;

    struct SplitPlayer {
        PAD(8);
        ClientState client;
    };

    SplitPlayer* splitScreenPlayers[1];
};

}
