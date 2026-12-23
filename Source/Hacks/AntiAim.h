#pragma once

namespace csgo
{
    struct UserCmd;
    struct Vector;
}

class ClientInterfaces;
class EngineInterfaces;
class Memory;
struct ImDrawList;

class Misc;

class AntiAim {
public:
    bool run(const ClientInterfaces& clientInterfaces, const EngineInterfaces& engineInterfaces, const Memory& memory, csgo::UserCmd* cmd, bool aimAdjusted) noexcept;

    [[nodiscard]] bool isEnabled() const noexcept { return enabled; }
    [[nodiscard]] bool isSpinbot() const noexcept { return spinbot; }

    void menuBarItem() noexcept;
    void tabItem(Misc& misc) noexcept;
    void drawGUI(bool contentOnly, Misc& misc) noexcept;
    void drawVisuals(ImDrawList* drawList, const ClientInterfaces& clientInterfaces, const EngineInterfaces& engineInterfaces, const Memory& memory) noexcept;
    [[nodiscard]] csgo::Vector getLastFakeAngles() const noexcept;

    template <typename Configurator>
    void configure(Configurator& configurator)
    {
        configurator("Enabled", enabled).def(false);
        configurator("Show direction", showDirection).def(false);
        configurator("Pitch", pitch).def(PITCH_DOWN);
        configurator("Yaw", yaw).def(YAW_BACKWARD);
        configurator("Yaw offset", yawOffset).def(90.0f);
        configurator("Spinbot", spinbot).def(false);
        configurator("Spin speed", spinSpeed).def(35.0f);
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

    bool enabled = false;
    bool showDirection = false;
    bool spinbot = false;
    int pitch = PITCH_DOWN;
    int yaw = YAW_BACKWARD;
    float yawOffset = 90.0f;
    float spinSpeed = 35.0f;

    float spinAngle = 0.0f;
    bool jitterToggle = false;
    bool aaWindowOpen = false;

    float visualFakePitch{ 0.0f };
    float visualFakeYaw{ 0.0f };
    float visualRealYaw{ 0.0f };
    bool visualValid{ false };
};
