#include <limits>
#include <tuple>
#include <utility>
#include <cmath>
#include <algorithm>
#include "Entity.h"

#include "../Memory.h"
#include "GlobalVars.h"
#include "Localize.h"
#include "ModelInfo.h"
#include "../Hacks/Misc.h"

#include "Engine.h"
#include "EngineTrace.h"
#include "LocalPlayer.h"

#include "matrix3x4.h"

#include <Interfaces/OtherInterfaces.h>

namespace csgo
{

bool Entity::setupBones(matrix3x4* out, int maxBones, int boneMask, float currentTime) const noexcept
{
    return getRenderable().setupBones(out, maxBones, boneMask, currentTime);
}

bool Entity::setupBonesTurned(matrix3x4* out, int maxBones, int boneMask, float currentTime, float feetYaw, float viewYaw, float eyeYaw, std::optional<float> eyePitch) const noexcept
{
#if IS_WIN32()
    constexpr int leanDirection = 2, bodyYaw = 11, bodyPitch = 12;

    auto& angles = const_cast<Vector&>(getAbsAngle());
    auto& eyes = const_cast<Vector&>(eyeAngles()); // the head is turned by these as well
    auto& poses = poseParameters();
    const float previousYaw = angles.y;
    const auto previousEyes = eyes;
    const auto previousPoses = std::tuple{ poses[leanDirection], poses[bodyYaw], poses[bodyPitch] };
    const auto forgetBones = [this] {
        mostRecentBoneCounter() = 0;
        lastBoneSetupTime() = -(std::numeric_limits<float>::max)();
    };

    // The upper body is turned back to the view, up to 60 degrees. Compared with the game's own values, also of moving players.
    const float turnBack = std::clamp(std::remainder(viewYaw - feetYaw, 360.0f), -60.0f, 60.0f);
    angles.y = feetYaw;
    eyes.y = eyeYaw;
    // they lean the way they accelerate, whichever way the feet point
    const float lean = poses[leanDirection] + std::remainder(feetYaw - previousYaw, 360.0f) / 360.0f;
    poses[leanDirection] = lean - std::floor(lean);
    poses[bodyYaw] = 0.5f + turnBack / 120.0f;
    if (eyePitch) {
        eyes.x = *eyePitch;
        poses[bodyPitch] = 0.5f + std::clamp(*eyePitch, -90.0f, 90.0f) / 180.0f;
    }

    forgetBones();
    const bool success = setupBones(out, maxBones, boneMask, currentTime);

    angles.y = previousYaw;
    eyes = previousEyes;
    std::tie(poses[leanDirection], poses[bodyYaw], poses[bodyPitch]) = previousPoses;
    forgetBones();
    return success;
#else
    return false;
#endif
}

Vector Entity::getBonePosition(int bone) const noexcept
{
    if (matrix3x4 boneMatrices[256]; setupBones(boneMatrices, 256, 256, 0.0f))
        return boneMatrices[bone].origin();
    else
        return Vector{ };
}

bool Entity::isVisible(const EngineTrace& engineTrace, const Vector& position) const noexcept
{
    if (!localPlayer)
        return false;

    Trace trace;
    engineTrace.traceRay({ localPlayer.get().getEyePosition(), position.notNull() ? position : getBonePosition(8) }, 0x46004009, { localPlayer.get().getPOD() }, trace);
    return trace.entity == getPOD() || trace.fraction > 0.97f;
}

bool Entity::isOtherEnemy(const Memory& memory, const Entity& other) const noexcept
{
    return memory.isOtherEnemy(getPOD(), other.getPOD());
}

float Entity::getMaxDesyncAngle() const noexcept
{
    const auto animState = getAnimstate();

    if (!animState)
        return 58.0f;

    float yawModifier = (animState->stopToFullRunningFraction * -0.3f - 0.2f) * std::clamp(animState->footSpeed, 0.0f, 1.0f) + 1.0f;

    if (animState->duckAmount > 0.0f)
        yawModifier += (animState->duckAmount * std::clamp(animState->footSpeed2, 0.0f, 1.0f) * (0.5f - yawModifier));

    const float maxAngle = animState->aimYawMax * yawModifier;
    return maxAngle >= 0.0f && maxAngle <= 60.0f ? maxAngle : 58.0f;
}

int Entity::getUserId(const Engine& engine) const noexcept
{
    if (PlayerInfo playerInfo; engine.getPlayerInfo(getNetworkable().index(), playerInfo))
        return playerInfo.userId;
    return -1;
}

std::uint64_t Entity::getSteamId(const Engine& engine) const noexcept
{
    if (PlayerInfo playerInfo; engine.getPlayerInfo(getNetworkable().index(), playerInfo))
        return playerInfo.xuid;
    return 0;
}

[[nodiscard]] static wchar_t* removeNewlineChars(wchar_t* begin, wchar_t* end) noexcept
{
    return std::remove(begin, end, L'\n');
}

[[nodiscard]] static wchar_t* removeColorMarkup(wchar_t* begin, wchar_t* end) noexcept
{
    return std::remove_if(begin, end, [](wchar_t c) { return c > 0 && c < 17; });
}

[[nodiscard]] static wchar_t* removeConsecutiveSpaces(wchar_t* begin, wchar_t* end) noexcept
{
    return std::unique(begin, end, [](wchar_t a, wchar_t b) { return a == L' ' && a == b; });
}

void Entity::getPlayerName(const OtherInterfaces& interfaces, const Memory& memory, char(&out)[128]) const noexcept
{
    if (!*memory.playerResource) {
        strcpy(out, "unknown");
        return;
    }

    wchar_t wide[128];
    memory.getDecoratedPlayerName(*memory.playerResource, getNetworkable().index(), wide, sizeof(wide), 4);

    auto end = removeNewlineChars(wide, wide + wcslen(wide));
    end = removeColorMarkup(wide, end);
    end = removeConsecutiveSpaces(wide, end);
    *end = L'\0';

    interfaces.getLocalize().convertUnicodeToAnsi(wide, out, 128);
}

bool Entity::canSee(const EngineTrace& engineTrace, const Memory& memory, const Entity& other, const Vector& pos) const noexcept
{
    const auto eyePos = getEyePosition();
    if (memory.lineGoesThroughSmoke(eyePos, pos, 1))
        return false;

    Trace trace;
    engineTrace.traceRay({ eyePos, pos }, 0x46004009, getPOD(), trace);
    return trace.entity == other.getPOD() || trace.fraction > 0.97f;
}

bool Entity::visibleTo(const EngineInterfaces& engineInterfaces, const Memory& memory, const Entity& other) const noexcept
{
    assert(isAlive());

    if (other.canSee(engineInterfaces.engineTrace(), memory, *this, getAbsOrigin() + Vector{ 0.0f, 0.0f, 5.0f }))
        return true;

    if (other.canSee(engineInterfaces.engineTrace(), memory, *this, getEyePosition() + Vector{ 0.0f, 0.0f, 5.0f }))
        return true;

    const auto model = getRenderable().getModel();
    if (!model)
        return false;

    const auto studioModel = engineInterfaces.getModelInfo().getStudioModel(model);
    if (!studioModel)
        return false;

    const auto set = studioModel->getHitboxSet(hitboxSet());
    if (!set)
        return false;

    matrix3x4 boneMatrices[MAXSTUDIOBONES];
    if (!setupBones(boneMatrices, MAXSTUDIOBONES, BONE_USED_BY_HITBOX, memory.globalVars->currenttime))
        return false;

    for (const auto boxNum : { Hitbox::Belly, Hitbox::LeftForearm, Hitbox::RightForearm }) {
        const auto hitbox = set->getHitbox(boxNum);
        if (hitbox && other.canSee(engineInterfaces.engineTrace(), memory, *this, boneMatrices[hitbox->bone].origin()))
            return true;
    }

    return false;
}

}
