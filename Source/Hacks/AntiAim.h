#pragma once

#include <optional>
#include <array>
#include <cstddef>
#include <random>
#include <vector>

#include <CSGO/Vector.h>
#include "../InputUtil.h"
#include "HeadCover.h"
#include "ServerBody.h"

namespace csgo { struct UserCmd; struct EntityPOD; }

class ClientInterfaces;
class EngineInterfaces;
class Memory;
class OtherInterfaces;
struct ImDrawList;

class Misc;

class AntiAim {
public:
    // sendPacket is false if the command is held back; the desync may hold back more of them
    void drawManualYaw(ImDrawList* drawList) const noexcept; // an arrow next to the crosshair
    bool run(const ClientInterfaces& clientInterfaces, const EngineInterfaces& engineInterfaces, const OtherInterfaces& interfaces, const Memory& memory, csgo::UserCmd* cmd, bool aimAdjusted, bool cockingRevolver, const std::optional<csgo::Vector>& peekWay, bool& sendPacket) noexcept;
    // call for every command, after its angles are final
    void commandCreated(const Memory& memory, const csgo::UserCmd* cmd, bool sendPacket) noexcept;

    // How we looked to others at the end of a packet, for the shot log
    struct Look {
        float time = -1.0f; // real time
        bool faked = false; // false: the anti-aim was off or we needed the real angles, for a shot for example
        float viewYaw = 0.0f;
        float bodyOffset = 0.0f; // of the body from the view, positive is to the left
        csgo::Vector feet{ };
        csgo::Vector head{ };
        float speed = 0.0f;
        float limit = 0.0f; // how far the body could be turned at most
        float duck = 0.0f;  // 0 standing, 1 ducking
        bool inAir = false;
        bool behindWall = false; // the head was turned to a wall, see head_cover
    };
    [[nodiscard]] std::vector<Look> looksBetween(float from, float to) const; // the newest one first
    [[nodiscard]] const char* keysInUse() const noexcept; // "" if there are none
    void updateInput() noexcept;

    [[nodiscard]] bool isEnabled() const noexcept { return enabled; }
    [[nodiscard]] bool isSpinbot() const noexcept { return spinbot; }

    void menuBarItem() noexcept;
    void tabItem(Misc& misc) noexcept;
    void drawGUI(bool contentOnly, Misc& misc) noexcept;
    [[nodiscard]] bool hasFakeAngles() const noexcept { return enabled && visualValid; }
    [[nodiscard]] csgo::Vector getLastFakeAngles() const noexcept;
    // where the server has our body, if that is somewhere else than the view says
    [[nodiscard]] std::optional<float> realBodyYaw() const noexcept { return desync && hasFakeAngles() ? visualBodyYaw : std::nullopt; }

    template <typename Configurator>
    void configure(Configurator& configurator)
    {
        configurator("Enabled", enabled).def(false);
        configurator("Pitch", pitch).def(PITCH_DOWN);
        configurator("Yaw", yaw).def(YAW_BACKWARD);
        configurator("Yaw offset", yawOffset).def(90.0f);
        configurator("Spinbot", spinbot).def(false);
        configurator("Spin speed", spinSpeed).def(35.0f);
        configurator("At targets", atTargets).def(false);
        configurator("Yaw jitter", yawJitter).def(0.0f);
        configurator("Freestanding", freestanding).def(false);
        configurator("Avoid backstab", avoidBackstab).def(true);
        configurator("Desync", desync).def(false);
        configurator("Desync side", desyncSide).def(SIDE_LEFT);
        configurator("Desync amount", desyncAmount).def(100.0f);
        configurator("Break lower body yaw", breakLowerBodyYaw).def(false);
        configurator("Switch side when shot at", switchWhenShotAt).def(false);
        configurator("Invert key", invertKey);
        configurator("Left key", leftKey);
        configurator("Right key", rightKey);
        configurator("Back key", backKey);
    }

private:
    enum PitchMode : int {
        PITCH_OFF,
        PITCH_DOWN,
        PITCH_UP,
        PITCH_JITTER
    };

    enum YawMode : int {
        YAW_BACKWARD,
        YAW_SIDEWAYS,
        YAW_JITTER,
        YAW_SPIN,
        YAW_AT_TARGET,
        YAW_STATIC
    };

    enum DesyncSide : int {
        SIDE_LEFT,
        SIDE_RIGHT,
        SIDE_JITTER,
        SIDE_AUTO,
        SIDE_RANDOM
    };

    // only while a key is held
    enum ManualYaw : int {
        MANUAL_NONE,
        MANUAL_LEFT,
        MANUAL_RIGHT,
        MANUAL_BACK
    };

    [[nodiscard]] csgo::EntityPOD* findTarget(const ClientInterfaces& clientInterfaces, const EngineInterfaces& engineInterfaces, const Memory& memory, const csgo::Vector& viewAngles) noexcept;
    int lastTarget = 0; // entity index
    [[nodiscard]] static std::optional<float> yawToKnife(const ClientInterfaces& clientInterfaces, const EngineInterfaces& engineInterfaces, const Memory& memory) noexcept;
    void watchShots(const ClientInterfaces& clientInterfaces, const EngineInterfaces& engineInterfaces, const Memory& memory) noexcept;
    [[nodiscard]] int chooseSide(const EngineInterfaces& engineInterfaces, csgo::EntityPOD* target, float fakeYaw) noexcept;
    [[nodiscard]] ServerBody::Place chooseBody(const EngineInterfaces& engineInterfaces, csgo::EntityPOD* target, float fakeYaw, float limit) noexcept;

    bool enabled = false;
    bool spinbot = false;
    int pitch = PITCH_DOWN;
    int yaw = YAW_BACKWARD;
    float yawOffset = 90.0f;
    float spinSpeed = 35.0f;

    bool atTargets = false;
    float yawJitter = 0.0f;
    bool freestanding = false;
    bool avoidBackstab = true;
    bool desync = false;
    int desyncSide = SIDE_LEFT;
    float desyncAmount = 100.0f;
    bool breakLowerBodyYaw = false;
    bool switchWhenShotAt = false;
    KeyBind invertKey;
    KeyBind leftKey;
    KeyBind rightKey;
    KeyBind backKey;

    ServerBody serverBody;
    int manualYaw = MANUAL_NONE;
    int lastManualKey = MANUAL_NONE;
    bool inverted = false;

    struct SeenWeapon {
        const void* weapon = nullptr;
        float lastShotTime = 0.0f;
    };
    std::array<SeenWeapon, 65> seenWeapons{ };
    bool sideSwitched = false;
    int autoSide = 1;
    head_cover::Side cover;
    bool commandWasSent = true;
    bool lowerBodyJustMoved = false;
    bool anotherCommand = false; // is needed before the packet can go, see ServerBody::tooFarFrom()

    float spinAngle = 0.0f;
    int spinCommands = 0;
    bool jitterToggle = false;
    bool newPacket = false; // this command is the first of one
    std::minstd_rand random{ std::random_device{ }() };
    ServerBody::Place randomBody;
    bool aaWindowOpen = false;

    bool anglesFaked = false; // in the command being created
    std::array<Look, 64> looks{ };
    std::size_t looksSize = 0;

    float visualFakePitch{ 0.0f };
    float visualFakeYaw{ 0.0f };
    std::optional<float> visualBodyYaw; // at the end of the same packet
    bool visualValid{ false };
    float lastFaked = 0.0f;
};
