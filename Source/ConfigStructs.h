#pragma once

#include <algorithm>
#include <array>
#include <sstream>
#include <string>
#include <type_traits>

#include "nlohmann/json.hpp"
#include "JsonForward.h"
#include "InputUtil.h"

enum class WeaponId : short;

// The colors of the menu for what is drawn in the game, see RiceTheme.h
using ThemeColor = std::array<float, 4>;

namespace theme
{
    [[nodiscard]] constexpr ThemeColor rgb(int r, int g, int b, float alpha = 1.0f) noexcept { return { r / 255.0f, g / 255.0f, b / 255.0f, alpha }; }
    [[nodiscard]] constexpr ThemeColor grey(int value) noexcept { return rgb(value, value, value); }

    constexpr ThemeColor strong = grey(235);
    constexpr ThemeColor text = grey(214);
    constexpr ThemeColor dim = grey(163);
    constexpr ThemeColor faint = grey(128);
    constexpr ThemeColor red = rgb(222, 127, 137);
    constexpr ThemeColor green = rgb(114, 187, 142);
    constexpr ThemeColor ally = rgb(77, 163, 255); // nothing about enemies is blue, their health goes from green to red
}

#pragma pack(push, 1)
struct Color4 {
    ThemeColor color = theme::text;
    float rainbowSpeed = 0.6f;
    bool rainbow = false;

    // stays as see-through as it was
    void recolor(const ThemeColor& newColor) noexcept
    {
        std::copy_n(newColor.begin(), 3, color.begin());
        rainbow = false;
    }

    template <typename Configurator>
    void configure(Configurator& configurator)
    {
        configurator("Color", color)
            .def(theme::text)
            .loadString([this](std::string str) {
                if (str.length() == 7 && str[0] == '#') {
                    const auto color_ = std::strtol(str.c_str() + 1, nullptr, 16);
                    color[0] = ((color_ >> 16) & 0xFF) / 255.0f;
                    color[1] = ((color_ >> 8) & 0xFF) / 255.0f;
                    color[2] = (color_ & 0xFF) / 255.0f;
                }
            })
            .save([this]() {
                std::ostringstream s;
                s << '#' << std::hex << std::setfill('0') << std::setw(2) << static_cast<int>(color[0] * 255) << std::setw(2) << static_cast<int>(color[1] * 255) << std::setw(2) << static_cast<int>(color[2] * 255);
                return s.str();
            });

        configurator("Alpha", color[3]).def(1.0f);
        configurator("Rainbow Speed", rainbowSpeed).def(0.6f);
        configurator("Rainbow", rainbow).def(false);
    }
};

struct Color3 {
    std::array<float, 3> color{ 1.0f, 1.0f, 1.0f };
    float rainbowSpeed = 0.6f;
    bool rainbow = false;
};
#pragma pack(pop)

struct ColorToggle3 : private Color3 {
    ColorToggle3() = default;
    explicit ColorToggle3(const ThemeColor& color) : Color3{ { color[0], color[1], color[2] } } {}

    bool enabled = false;

    Color3& asColor3() noexcept { return static_cast<Color3&>(*this); }
    const Color3& asColor3() const noexcept { return static_cast<const Color3&>(*this); }
};

struct ColorToggle : private Color4 {
    ColorToggle() = default;
    explicit ColorToggle(const ThemeColor& color) : Color4{ color } {}

    bool enabled = false;

    Color4& asColor4() noexcept { return static_cast<Color4&>(*this); }
    const Color4& asColor4() const noexcept { return static_cast<const Color4&>(*this); }
};

struct ColorToggleThickness : private ColorToggle {
    ColorToggleThickness() = default;
    ColorToggleThickness(float thickness) : thickness{ thickness } { }
    float thickness = 1.0f;

    ColorToggle& asColorToggle() noexcept { return static_cast<ColorToggle&>(*this); }
    const ColorToggle& asColorToggle() const noexcept { return static_cast<const ColorToggle&>(*this); }
};

struct ColorToggleRounding : ColorToggle {
    float rounding = 0.0f;
};

struct ColorToggleThicknessRounding : ColorToggleRounding {
    float thickness = 1.0f;
};

struct Font {
    int index = 0; // do not save
    std::string name;
};

struct Snapline : ColorToggleThickness {
    enum Type {
        Bottom = 0,
        Top,
        Crosshair
    };

    int type = Bottom;
};

struct Box : ColorToggleRounding {
    enum Type {
        _2d = 0,
        _2dCorners,
        _3d,
        _3dCorners
    };

    int type = _2d;
    std::array<float, 3> scale{ 0.25f, 0.25f, 0.25f };
    ColorToggle fill{ theme::rgb(214, 214, 214, 0.4f) };
};

struct Shared {
    bool enabled = false;
    Font font;
    Snapline snapline;
    Box box;
    ColorToggle name{ theme::strong };
    float textCullDistance = 0.0f;
};

struct HealthBar : ColorToggle {
    enum Type {
        Gradient = 0,
        Solid,
        HealthBased
    };

    int type = Type::Gradient;
};

struct Player : Shared {
    Player() : Shared{}
    {
        box.type = Box::_2dCorners;
    }

    ColorToggle weapon;
    ColorToggle distance{ theme::dim };
    ColorToggle flashDuration;
    bool audibleOnly = false;
    bool spottedOnly = false;
    HealthBar healthBar;
    ColorToggleThickness skeleton;
    Box headBox;
    ColorToggle marker{ theme::ally };

    using Shared::operator=;
};

struct Weapon : Shared {
    ColorToggle ammo{ theme::dim };

    using Shared::operator=;
};

struct Trail : ColorToggleThickness {
    enum Type {
        Line = 0,
        Circles,
        FilledCircles
    };

    int type = Line;
    float time = 2.0f;
};

struct Trails {
    bool enabled = false;

    Trail localPlayer;
    Trail allies;
    Trail enemies;
};

struct Projectile : Shared {
    Trails trails;

    using Shared::operator=;
};

using value_t = json::value_t;

// WRITE macro requires:
// - json object named 'j'
// - object holding default values named 'dummy'
// - object to write to json named 'o'
#define WRITE(name, valueName) to_json(j[name], o.valueName, dummy.valueName)

template <typename T>
void to_json(json& j, const T& o, const T& dummy)
{
    if (o != dummy)
        j = o;
}

void to_json(json& j, const Color4& o, const Color4& dummy = {});
void to_json(json& j, const KeyBind& o, const KeyBind& dummy);
void to_json(json& j, const KeyBindToggle& o, const KeyBindToggle& dummy);
void to_json(json& j, const ColorToggle& o, const ColorToggle& dummy = {});
void to_json(json& j, const Color3& o, const Color3& dummy = {});
void to_json(json& j, const ColorToggle3& o, const ColorToggle3& dummy = {});
void to_json(json& j, const ColorToggleThickness& o, const ColorToggleThickness& dummy = {});
void to_json(json& j, const HealthBar& o, const HealthBar& dummy = {});

template <value_t Type, typename T>
std::enable_if_t<!std::is_same_v<T, bool>> read(const json& j, const char* key, T& o) noexcept
{
    if (!j.contains(key))
        return;

    if (const auto& val = j[key]; val.type() == Type)
        val.get_to(o);
}

void read(const json& j, const char* key, bool& o) noexcept;
void read(const json& j, const char* key, float& o) noexcept;
void read(const json& j, const char* key, int& o) noexcept;
void read(const json& j, const char* key, WeaponId& o) noexcept;
void read(const json& j, const char* key, KeyBind& o) noexcept;
void read(const json& j, const char* key, char* o, std::size_t size) noexcept;

// A value of the wrong kind, as in a config edited by hand, is skipped. Converting it would end the game:
// without exceptions the JSON library can't report the error in another way.
template <typename T>
void readValue(const json& j, T& o) noexcept
{
    if constexpr (std::is_same_v<T, bool>) {
        if (j.is_boolean())
            j.get_to(o);
    } else if constexpr (std::is_arithmetic_v<T>) {
        if (j.is_number())
            j.get_to(o);
    } else if constexpr (std::is_enum_v<T>) {
        if (j.is_number_integer())
            j.get_to(o);
    } else {
        j.get_to(o); // our own types look at what they are given
    }
}

template <typename T, size_t Size>
void read_array_opt(const json& j, const char* key, std::array<T, Size>& o) noexcept
{
    if (j.contains(key) && j[key].type() == value_t::array) {
        for (std::size_t i = 0; const auto& e : j[key]) {
            if (i >= o.size())
                break;

            if (e.is_null())
                continue;

            readValue(e, o[i]);
            ++i;
        }
    }
}

template <typename T, size_t Size>
void read(const json& j, const char* key, std::array<T, Size>& o) noexcept
{
    if (!j.contains(key))
        return;

    if (const auto& val = j[key]; val.type() == value_t::array) {
        for (std::size_t i = 0; i < (std::min)(val.size(), o.size()); ++i) {
            if (!val[i].empty())
                readValue(val[i], o[i]);
        }
    }
}

template <typename T>
void read(const json& j, const char* key, std::unordered_map<std::string, T>& o) noexcept
{
    if (j.contains(key) && j[key].is_object()) {
        for (auto& element : j[key].items())
            element.value().get_to(o[element.key()]);
    }
}

void from_json(const json& j, Color4& c);
void from_json(const json& j, ColorToggle& ct);
void from_json(const json& j, Color3& c);
void from_json(const json& j, ColorToggle3& ct);
void from_json(const json& j, HealthBar& o);
void from_json(const json& j, ColorToggleThickness& ctt);
