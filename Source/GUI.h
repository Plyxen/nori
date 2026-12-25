#pragma once

#include <optional>
#include <span>

#include "Config.h"
#include "Memory.h"
#include "InventoryChanger/InventoryChanger.h"
#include "Texture.h"

class Visuals;
struct ImFont;
struct ImGuiContext;
class ClientInterfaces;
class Hooks;
class Misc;

class GUI {
public:
    GUI() noexcept;
    void render(Hooks& hooks, const EngineInterfaces& engineInterfaces, const ClientInterfaces& clientInterfaces, const OtherInterfaces& interfaces, const Memory& memory, Config& config) noexcept;
    void handleToggle(Misc& misc, const OtherInterfaces& interfaces) noexcept;
    void updateColors(Config& config) const noexcept;
    void releaseTextures() noexcept; // before the game resets its device
    [[nodiscard]] bool loadEastAsianFonts() noexcept; // call between frames, true when the font texture has to be rebuilt
    [[nodiscard]] bool isOpen() const noexcept { return open; }
private:
    bool open = false;
    bool eastAsianFontsLoaded = false;

    void renderMenuBar(Features& features) noexcept;
    void renderAimbotWindow(Config& config, bool contentOnly = false) noexcept;
    void renderTriggerbotWindow(Config& config, bool contentOnly = false) noexcept;
    void renderChamsWindow(Config& config, bool contentOnly = false) noexcept;
    void renderStyleWindow(Config& config, bool contentOnly = false) noexcept;
    void renderConfigWindow(const OtherInterfaces& interfaces, const Memory& memory, Config& config, bool contentOnly = false) noexcept;
    void renderGuiStyle2(const EngineInterfaces& engineInterfaces, const ClientInterfaces& clientInterfaces, const OtherInterfaces& interfaces, const Memory& memory, Config& config) noexcept;

    struct {
        bool aimbot = false;
        bool triggerbot = false;
        bool chams = false;
        bool sound = false;
        bool style = false;
        bool config = false;
    } window;

    struct {
        ImFont* normal15px = nullptr;
    } fonts;

    void drawChamsGroup(Config& config) noexcept;
    void drawStyleGroup(Config& config, int column) noexcept;
    void drawSkinFiles(const OtherInterfaces& interfaces, const Memory& memory, Config& config) noexcept;
    struct Picture {
        Texture texture;
        bool tried = false;
    };
    ImTextureID getPicture(Picture& picture, std::span<const unsigned char> file) noexcept;

    Picture wallpaper, torii, toriiSmall;
    ImGuiContext* gameContext = nullptr;

    float timeToNextConfigRefresh = 0.1f;
    float timeToNextSkinRefresh = 0.5f;
};

inline std::optional<GUI> gui;
