#pragma once

#include <cstddef>

#include <Platform/Macros/IsPlatform.h>
#include <Utils/Pad.h>

namespace csgo
{

struct EntityPOD;

struct AnimState {
    PAD(0x60);
    EntityPOD* player;
    PAD(0x8);
    float lastUpdateTime;
    int lastUpdateFrame;
    PAD(0x4);
    float eyeYaw;
    float eyePitch;
    float goalFeetYaw;
    PAD(0x20);
    float duckAmount;
    PAD(0x50);
    float footSpeed;  // part of the walking speed
    float footSpeed2; // part of the crouching speed
    PAD(0x1C);
    float stopToFullRunningFraction;
    PAD(0x214);
    float aimYawMin;
    float aimYawMax;
};

#if IS_WIN32()
static_assert(offsetof(AnimState, player) == 0x60);
static_assert(offsetof(AnimState, lastUpdateTime) == 0x6C);
static_assert(offsetof(AnimState, goalFeetYaw) == 0x80);
static_assert(offsetof(AnimState, duckAmount) == 0xA4);
static_assert(offsetof(AnimState, footSpeed) == 0xF8);
static_assert(offsetof(AnimState, stopToFullRunningFraction) == 0x11C);
static_assert(offsetof(AnimState, aimYawMax) == 0x338);
#endif

}
