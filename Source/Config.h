#pragma once

#include <array>
#include <cstddef>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "ConfigStructs.h"
#include "InputUtil.h"

#include "Memory.h"
#include "InventoryChanger/InventoryChanger.h"
#include "Hacks/Chams/ChamsMaterial.h"

struct ImFont;
class Backtrack;
class Glow;
class Visuals;
class Misc;
struct Features;

class Config {
public:
    Config(Features& features, const Memory& memory) noexcept;
    void load(std::size_t, bool incremental) noexcept;
    void load(const char8_t* name, bool incremental) noexcept;
    bool save(std::size_t) noexcept;
    bool add(const char8_t*) noexcept;
    void remove(std::size_t) noexcept;
    bool rename(std::size_t, std::u8string_view newName) noexcept;
    void reset() noexcept;
    void resetAimbot() noexcept;
    void resetTriggerbot() noexcept;
    void listConfigs() noexcept;
    void createConfigDir() const noexcept;
    void openConfigDir() const noexcept;

    // Skins are kept apart from the configs, in files of their own, so any skins can be used with any config
    void listSkins() noexcept;
    // these return false if the file could not be read or written
    bool loadSkins(const Memory& memory, const std::u8string& name) noexcept; // the items change in the next frame
    bool saveSkins(const OtherInterfaces& interfaces, const Memory& memory, const std::u8string& name) noexcept;
    bool addSkins(const OtherInterfaces& interfaces, const Memory& memory, const std::u8string& name) noexcept;
    bool removeSkins(const std::u8string& name) noexcept;
    [[nodiscard]] bool skinsUnsaved(const OtherInterfaces& interfaces, const Memory& memory) const noexcept;
    const auto& getLoadedSkins() const noexcept { return loadedSkins; }
    const auto& getSkins() const noexcept { return skins; }

    void useThemeColors() noexcept; // on everything drawn in the game
    void useAllyLook() noexcept; // blue and without a box, so that nobody takes them for enemies
    void logSettings() noexcept; // writes the current settings to the shot log
    void logChangedSettings() noexcept; // ... only what was changed since then

    constexpr auto& getConfigs() noexcept
    {
        return configs;
    }

    struct Aimbot {
        bool enabled{ false };
        bool aimlock{ false };
        bool silent{ false };
        bool friendlyFire{ false };
        bool visibleOnly{ false };
        bool scopedOnly{ false };
        bool ignoreFlash{ false };
        bool ignoreSmoke{ false };
        bool autoShot{ false };
        bool autoScope{ false };
        float fov{ 0.0f };
        float smooth{ 1.0f };
        int bone{ 0 };
        float maxAimInaccuracy{ 1.0f };
        float maxShotInaccuracy{ 1.0f };
        int minDamage{ 1 };
        int damageOverride{ 0 }; // the min damage while the key is held, 0 is off
        bool bodyFirst{ true };  // against anti-aim, see resolver::headTrust()
        int waitForKill{ 0 };    // ms to hold back a shot at the body if the head may show up, 0 is off
        bool killshot{ false };
        int hitChance{ 0 };
        int multipoint{ 0 };
        bool betweenShots{ false };
        bool recoilControl{ false };
        float recoilControlScale{ 100.0f };
    };
    std::array<Aimbot, 40> aimbot;
    bool aimbotOnKey{ false };
    KeyBind aimbotKey;
    int aimbotKeyMode{ 0 };
    KeyBind damageOverrideKey;
    KeyBind bodyAimKey;

    struct Triggerbot {
        bool enabled = false;
        bool friendlyFire = false;
        bool scopedOnly = false;
        bool ignoreFlash = false;
        bool ignoreSmoke = false;
        bool killshot = false;
        int hitgroup = 0;
        int shotDelay = 0;
        int minDamage = 1;
        float burstTime = 0.0f;
    };
    std::array<Triggerbot, 40> triggerbot;
    KeyBind triggerbotHoldKey;

    struct StreamProofESP {
        KeyBindToggle toggleKey;
        KeyBind holdKey;

        std::unordered_map<std::string, Player> allies;
        std::unordered_map<std::string, Player> enemies;
        std::unordered_map<std::string, Weapon> weapons;
        std::unordered_map<std::string, Projectile> projectiles;
        std::unordered_map<std::string, Shared> lootCrates;
        std::unordered_map<std::string, Shared> otherEntities;
    } streamProofESP;

    struct Font {
        ImFont* tiny;
        ImFont* medium;
        ImFont* big;
    };
   
    struct Style {
        int menuStyle{ 1 };
        int menuColors{ 0 };
    } style;

    void scheduleFontLoad(const std::string& name) noexcept;
    bool loadScheduledFonts() noexcept;
    const auto& getSystemFonts() const noexcept { return systemFonts; }
    const auto& getFonts() const noexcept { return fonts; }
    Features& getFeatures() const noexcept { return features; }
private:
    bool keepOldSkins(const std::u8string& name, const json& config, bool useOtherName = false) const noexcept;

    std::vector<std::string> scheduledFonts{ "Default" };
    std::vector<std::string> systemFonts{ "Default" };
    std::unordered_map<std::string, Font> fonts;
    std::filesystem::path path;
    std::filesystem::path skinsPath;
    std::vector<std::u8string> configs;
    std::vector<std::u8string> skins;
    std::u8string loadedSkins; // name of the file loaded or saved last
    json savedSkins; // what is in it
    std::u8string loadedConfig; // the one last loaded or saved
    json loggedSettings;
    Features& features;
};