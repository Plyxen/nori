#pragma once

#include <type_traits>

#include <CSGO/ConVar.h>

// Gives a setting of the game our value while an option is on, and its old value back afterwards.
// While the option is off the setting is left alone: some of them make the game reload everything when they change.
template <typename T>
class SettingOverride {
public:
    void update(const csgo::ConVar& setting, bool wanted, T value) noexcept
    {
        if (setting.getPOD() == nullptr)
            return;

        if (wanted) {
            if (!active) {
                previous = read(setting);
                active = true;
            }
            if (read(setting) != value)
                setting.setValue(value);
        } else if (active) {
            active = false;
            setting.setValue(previous);
        }
    }

private:
    [[nodiscard]] static T read(const csgo::ConVar& setting) noexcept
    {
        if constexpr (std::is_same_v<T, float>)
            return setting.getFloat();
        else
            return setting.getInt();
    }

    bool active = false;
    T previous{};
};
