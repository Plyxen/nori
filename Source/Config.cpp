#include <algorithm>
#include "Brand.h"
#include <cstdlib>
#include <fstream>
#include <initializer_list>
#include <iomanip>
#include <iterator>
#include <string_view>
#include <system_error>
#include <tuple>

#include <Platform/Macros/IsPlatform.h>

#if IS_WIN32() || IS_WIN64()
#include <Windows.h>
#include <shellapi.h>
#include <ShlObj.h>

#include <Platform/Windows/UserDocumentsFolderPath.h>
#elif IS_LINUX()
#include <unistd.h>
#include <Platform/Linux/UserHomeFolderPath.h>
#endif

#include "nlohmann/json.hpp"

#include "imgui/imgui.h"

#include "Config.h"
#include "RiceTheme.h"
#include "SettingChanges.h"
#include "WeaponConfigNames.h"
#include "Hacks/Backtrack.h"
#include "Hacks/Glow.h"
#include "InventoryChanger/InventoryChanger.h"
#include "InventoryChanger/InventoryConfig.h"
#include "Hacks/Sound.h"
#include "Hacks/Visuals.h"
#include "Hacks/Misc.h"
#include <Config/LoadConfigurator.h>
#include <Config/ResetConfigurator.h>
#include <Config/SaveConfigurator.h>

#include "Hacks/Features.h"

#if IS_WIN32()
int CALLBACK fontCallback(const LOGFONTW* lpelfe, const TEXTMETRICW*, DWORD, LPARAM lParam)
{
    const wchar_t* const fontName = reinterpret_cast<const ENUMLOGFONTEXW*>(lpelfe)->elfFullName;

    if (fontName[0] == L'@')
        return TRUE;

    if (HFONT font = CreateFontW(0, 0, 0, 0,
        FW_NORMAL, FALSE, FALSE, FALSE,
        ANSI_CHARSET, OUT_DEFAULT_PRECIS,
        CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
        DEFAULT_PITCH, fontName)) {

        DWORD fontData = GDI_ERROR;

        if (HDC hdc = CreateCompatibleDC(nullptr)) {
            SelectObject(hdc, font);
            // Do not use TTC fonts as we only support TTF fonts
            fontData = GetFontData(hdc, 'fctt', 0, NULL, 0);
            DeleteDC(hdc);
        }
        DeleteObject(font);

        if (fontData == GDI_ERROR) {
            if (char buff[1024]; WideCharToMultiByte(CP_UTF8, 0, fontName, -1, buff, sizeof(buff), nullptr, nullptr))
                reinterpret_cast<std::vector<std::string>*>(lParam)->emplace_back(buff);
        }
    }
    return TRUE;
}
#endif

[[nodiscard]] static std::filesystem::path buildConfigsFolderPath() noexcept
{
    std::filesystem::path path;
#if IS_WIN32() || IS_WIN64()
    path = UserDocumentsFolderPath{}.get();
#else
    path = UserHomeFolderPath{}.get();
#endif

    path /= brand::folder;
    return path;
}

// what a file is called while it is being written
constexpr std::u8string_view unfinishedSave{ u8".saving" };

// not an object if there is no such file or it could not be parsed
[[nodiscard]] static json readFile(const std::filesystem::path& file) noexcept
{
    std::ifstream in{ file };
    return in.good() ? json::parse(in, nullptr, false, true) : json{ };
}

static bool writeFile(const std::filesystem::path& target, const json& j) noexcept
{
    // Text typed by the user may not be valid UTF-8. Writing it directly ended the game, after the file had been emptied.
    const auto text = j.dump(2, ' ', false, json::error_handler_t::replace);

    // Written beside the file and then moved over it: when the write fails, the old file is still there.
    auto beside = target;
    beside += unfinishedSave;

    bool written = false;
    if (std::ofstream out{ beside }; out.good()) {
        out << text;
        out.flush();
        written = out.good();
    }

    std::error_code ec;
    if (written)
        std::filesystem::rename(beside, target, ec);
    if (written && !ec)
        return true;
    std::filesystem::remove(beside, ec);
    return false;
}

[[nodiscard]] static std::vector<std::u8string> listFiles(const std::filesystem::path& folder) noexcept
{
    std::vector<std::u8string> names;
    std::error_code ec;
    // Not a range-based for loop, and no u8string(): both throw on an error, and that would end the game
    for (std::filesystem::directory_iterator it{ folder, ec }; !ec && it != std::filesystem::directory_iterator{}; it.increment(ec)) {
        if (std::error_code error; it->is_directory(error))
            continue;
#if IS_WIN32()
        const auto name = it->path().filename().native();
        std::u8string utf8(name.length() * 3, u8'\0');
        const auto length = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, name.c_str(), static_cast<int>(name.length()), reinterpret_cast<char*>(utf8.data()), static_cast<int>(utf8.length()), nullptr, nullptr);
        if (length <= 0)
            continue;
        utf8.resize(length);
        names.push_back(std::move(utf8));
#else
        names.push_back(it->path().filename().u8string());
#endif
    }

    // left behind if the game was closed in the middle of a save
    std::erase_if(names, [](const std::u8string& name) { return name.ends_with(unfinishedSave); });
    return names;
}

Config::Config(Features& features, const Memory& memory) noexcept : path{ buildConfigsFolderPath() }, skinsPath{ path / "Skins" }, features{ features }
{
    listConfigs();

#if IS_WIN32()
    LOGFONTW logfont;
    logfont.lfCharSet = ANSI_CHARSET;
    logfont.lfPitchAndFamily = DEFAULT_PITCH;
    logfont.lfFaceName[0] = L'\0';

    EnumFontFamiliesExW(GetDC(nullptr), &logfont, fontCallback, (LPARAM)&systemFonts, 0);
#endif

    std::sort(std::next(systemFonts.begin()), systemFonts.end());

    // after the font list is filled, so the saved ESP fonts are found in it
    load(u8"default.json", false);
    logSettings();

    // a config of that name from an older version is or was in the way
    if (std::error_code ec; std::filesystem::is_directory(path / "Skin files", ec) || (std::filesystem::exists(skinsPath, ec) && !std::filesystem::is_directory(skinsPath, ec)))
        skinsPath = path / "Skin files";

    if (std::error_code ec; !configs.empty() && !std::filesystem::exists(skinsPath, ec)) {
        for (const auto& name : configs)
            keepOldSkins(name, readFile(path / name));
        std::filesystem::create_directory(skinsPath, ec);
    }
    listSkins();
    loadSkins(memory, u8"default.json");
}

static void from_json(const json& j, ColorToggleRounding& ctr)
{
    from_json(j, static_cast<ColorToggle&>(ctr));

    read(j, "Rounding", ctr.rounding);
}

static void from_json(Config& config, const json& j, Font& f)
{
    read<value_t::string>(j, "Name", f.name);

    if (const auto it = std::ranges::find(config.getSystemFonts(), f.name); it != config.getSystemFonts().end()) {
        f.index = std::distance(config.getSystemFonts().begin(), it);
    } else { // not on this computer
        f.index = 0;
        f.name = "Default";
    }
    config.scheduleFontLoad(f.name);
}

static void from_json(const json& j, Snapline& s)
{
    from_json(j, static_cast<ColorToggleThickness&>(s));

    read(j, "Type", s.type);
}

static void from_json(const json& j, Box& b)
{
    from_json(j, static_cast<ColorToggleRounding&>(b));

    read(j, "Type", b.type);
    read(j, "Scale", b.scale);
    read<value_t::object>(j, "Fill", b.fill);
}

static void from_json(Config& config, const json& j, Shared& s)
{
    read(j, "Enabled", s.enabled);

    if (j.contains("Font")) {
        if (const auto& val = j["Font"]; val.type() == value_t::object)
            from_json(config, val, s.font);
    }

    read<value_t::object>(j, "Snapline", s.snapline);
    read<value_t::object>(j, "Box", s.box);
    read<value_t::object>(j, "Name", s.name);
    read(j, "Text Cull Distance", s.textCullDistance);
}

static void from_json(Config& config, const json& j, Weapon& w)
{
    from_json(config, j, static_cast<Shared&>(w));

    read<value_t::object>(j, "Ammo", w.ammo);
}

static void from_json(const json& j, Trail& t)
{
    from_json(j, static_cast<ColorToggleThickness&>(t));

    read(j, "Type", t.type);
    read(j, "Time", t.time);
}

static void from_json(const json& j, Trails& t)
{
    read(j, "Enabled", t.enabled);
    read<value_t::object>(j, "Local Player", t.localPlayer);
    read<value_t::object>(j, "Allies", t.allies);
    read<value_t::object>(j, "Enemies", t.enemies);
}

static void from_json(Config& config, const json& j, Projectile& p)
{
    from_json(config, j, static_cast<Shared&>(p));

    read<value_t::object>(j, "Trails", p.trails);
}

static void from_json(Config& config, const json& j, Player& p)
{
    from_json(config, j, static_cast<Shared&>(p));

    read<value_t::object>(j, "Weapon", p.weapon);
    read<value_t::object>(j, "Distance", p.distance);
    read<value_t::object>(j, "Flash Duration", p.flashDuration);
    read(j, "Audible Only", p.audibleOnly);
    read(j, "Spotted Only", p.spottedOnly);
    read<value_t::object>(j, "Health Bar", p.healthBar);
    read<value_t::object>(j, "Skeleton", p.skeleton);
    read<value_t::object>(j, "Head Box", p.headBox);
    read<value_t::object>(j, "Marker", p.marker);
}

static void from_json(const json& j, Config::Aimbot& a)
{
    read(j, "Enabled", a.enabled);
    read(j, "Aimlock", a.aimlock);
    read(j, "Silent", a.silent);
    read(j, "Friendly fire", a.friendlyFire);
    read(j, "Visible only", a.visibleOnly);
    read(j, "Scoped only", a.scopedOnly);
    read(j, "Ignore flash", a.ignoreFlash);
    read(j, "Ignore smoke", a.ignoreSmoke);
    read(j, "Auto shot", a.autoShot);
    read(j, "Auto scope", a.autoScope);
    read(j, "Fov", a.fov);
    read(j, "Smooth", a.smooth);
    a.smooth = (std::max)(a.smooth, 1.0f);
    read(j, "Bone", a.bone);
    read(j, "Max aim inaccuracy", a.maxAimInaccuracy);
    read(j, "Max shot inaccuracy", a.maxShotInaccuracy);
    read(j, "Min damage", a.minDamage);
    read(j, "Damage override", a.damageOverride);
    read(j, "Body first", a.bodyFirst);
    read(j, "Wait for kill", a.waitForKill);
    read(j, "Killshot", a.killshot);
    read(j, "Hit chance", a.hitChance);
    read(j, "Multipoint", a.multipoint);
    read(j, "Between shots", a.betweenShots);
    read(j, "Recoil control", a.recoilControl);
    read(j, "Recoil control scale", a.recoilControlScale);
}

static void from_json(const json& j, Config::Triggerbot& t)
{
    read(j, "Enabled", t.enabled);
    read(j, "Friendly fire", t.friendlyFire);
    read(j, "Scoped only", t.scopedOnly);
    read(j, "Ignore flash", t.ignoreFlash);
    read(j, "Ignore smoke", t.ignoreSmoke);
    read(j, "Hitgroup", t.hitgroup);
    read(j, "Shot delay", t.shotDelay);
    read(j, "Min damage", t.minDamage);
    read(j, "Killshot", t.killshot);
    read(j, "Burst Time", t.burstTime);
}

template <typename T>
void read(Config& config, const json& j, const char* key, std::unordered_map<std::string, T>& o) noexcept
{
    if (j.contains(key) && j[key].is_object()) {
        for (auto& element : j[key].items())
            from_json(config, element.value(), o[element.key()]);
    }
}

static void from_json(Config& config, const json& j, Config::StreamProofESP& e)
{
    read(j, "Toggle Key", e.toggleKey);
    read(j, "Hold Key", e.holdKey);
    read(config, j, "Allies", e.allies);
    read(config, j, "Enemies", e.enemies);
    read(config, j, "Weapons", e.weapons);
    read(config, j, "Projectiles", e.projectiles);
    read(config, j, "Loot Crates", e.lootCrates);
    read(config, j, "Other Entities", e.otherEntities);
}

static void from_json(const json& j, Config::Style& s)
{
    read(j, "Menu style", s.menuStyle);
    read(j, "Menu colors", s.menuColors);

    if (j.contains("Colors") && j["Colors"].is_object()) {
        const auto& colors = j["Colors"];

        ImGuiStyle& style = ImGui::GetStyle();

        for (int i = 0; i < ImGuiCol_COUNT; i++) {
            if (const char* name = ImGui::GetStyleColorName(i); colors.contains(name)) {
                // what is not read keeps its value
                std::array<float, 4> temp{ style.Colors[i].x, style.Colors[i].y, style.Colors[i].z, style.Colors[i].w };
                read(colors, name, temp);
                style.Colors[i].x = temp[0];
                style.Colors[i].y = temp[1];
                style.Colors[i].z = temp[2];
                style.Colors[i].w = temp[3];
            }
        }
    }
}

// Settings equal to their default are not saved. These defaults were true in the files saved
// before "Version" was added, so a missing value in such a file means true.
static void restoreOldDefaults(json& j) noexcept
{
    if (j.contains("Version"))
        return;

    const auto setMissing = [&j](const char* section, std::initializer_list<const char*> keys) noexcept {
        if (!j.contains(section) || !j[section].is_array())
            return;

        for (auto& weapon : j[section]) {
            // weapons that were never set up stay blank
            if (!weapon.is_object() || weapon.empty())
                continue;

            for (const auto key : keys) {
                if (!weapon.contains(key))
                    weapon[key] = true;
            }
        }
    };

    setMissing("Aimbot", { "Visible only", "Scoped only", "Between shots" });
    setMissing("Triggerbot", { "Scoped only" });
}

void Config::load(size_t id, bool incremental) noexcept
{
    keepOldSkins(configs[id], readFile(path / configs[id]));
    load(configs[id].c_str(), incremental);
    logSettings();
}

void Config::load(const char8_t* name, bool incremental) noexcept
{
    json j = readFile(path / name);
    if (!j.is_object())
        return;

    restoreOldDefaults(j);

    if (!incremental)
        reset();

    read(j, "Aimbot", aimbot);
    read(j, "Aimbot On key", aimbotOnKey);
    read(j, "Aimbot Key", aimbotKey);
    read(j, "Aimbot Key mode", aimbotKeyMode);
    read(j, "Damage override key", damageOverrideKey);
    read(j, "Body aim key", bodyAimKey);

    read(j, "Triggerbot", triggerbot);
    read(j, "Triggerbot Key", triggerbotHoldKey);

    if (j.contains("ESP")) {
        if (const auto& val = j["ESP"]; val.type() == value_t::object)
            from_json(*this, val, streamProofESP);
    }

    read<value_t::object>(j, "Style", style);

    LoadConfigurator backtrackConfigurator{ j["Backtrack"] };
    features.backtrack.configure(backtrackConfigurator);
    LoadConfigurator antiAimConfigurator{ j["Anti-aim"] };
    features.antiAim.configure(antiAimConfigurator);
    LoadConfigurator chamsConfigurator{ j["Chams"] };
    features.chams.configure(chamsConfigurator);
    features.glow.fromJson(j["Glow"]);
    features.visuals.fromJson(j["Visuals"]);
    LoadConfigurator soundConfigurator{ j["Sound"] };
    features.sound.configure(soundConfigurator);
    features.misc.fromJson(j["Misc"]);

    loadedConfig = incremental && !loadedConfig.empty() ? loadedConfig + u8" + " + name : name;
}

static void to_json(json& j, const ColorToggleRounding& o, const ColorToggleRounding& dummy = {})
{
    to_json(j, static_cast<const ColorToggle&>(o), dummy);
    WRITE("Rounding", rounding);
}

static void to_json(json& j, const ColorToggleThicknessRounding& o, const ColorToggleThicknessRounding& dummy = {})
{
    to_json(j, static_cast<const ColorToggleRounding&>(o), dummy);
    WRITE("Thickness", thickness);
}

static void to_json(json& j, const Font& o, const Font& dummy = {})
{
    WRITE("Name", name);
}

static void to_json(json& j, const Snapline& o, const Snapline& dummy = {})
{
    to_json(j, static_cast<const ColorToggleThickness&>(o), dummy);
    WRITE("Type", type);
}

static void to_json(json& j, const Box& o, const Box& dummy = {})
{
    to_json(j, static_cast<const ColorToggleRounding&>(o), dummy);
    WRITE("Type", type);
    WRITE("Scale", scale);
    WRITE("Fill", fill);
}

static void to_json(json& j, const Shared& o, const Shared& dummy = {})
{
    WRITE("Enabled", enabled);
    WRITE("Font", font);
    WRITE("Snapline", snapline);
    WRITE("Box", box);
    WRITE("Name", name);
    WRITE("Text Cull Distance", textCullDistance);
}

static void to_json(json& j, const Player& o, const Player& dummy = {})
{
    to_json(j, static_cast<const Shared&>(o), dummy);
    WRITE("Weapon", weapon);
    WRITE("Distance", distance);
    WRITE("Flash Duration", flashDuration);
    WRITE("Audible Only", audibleOnly);
    WRITE("Spotted Only", spottedOnly);
    WRITE("Health Bar", healthBar);
    WRITE("Skeleton", skeleton);
    WRITE("Head Box", headBox);
    WRITE("Marker", marker);
}

static void to_json(json& j, const Weapon& o, const Weapon& dummy = {})
{
    to_json(j, static_cast<const Shared&>(o), dummy);
    WRITE("Ammo", ammo);
}

static void to_json(json& j, const Trail& o, const Trail& dummy = {})
{
    to_json(j, static_cast<const ColorToggleThickness&>(o), dummy);
    WRITE("Type", type);
    WRITE("Time", time);
}

static void to_json(json& j, const Trails& o, const Trails& dummy = {})
{
    WRITE("Enabled", enabled);
    WRITE("Local Player", localPlayer);
    WRITE("Allies", allies);
    WRITE("Enemies", enemies);
}

static void to_json(json& j, const Projectile& o, const Projectile& dummy = {})
{
    j = static_cast<const Shared&>(o);

    WRITE("Trails", trails);
}

static void to_json(json& j, const ImVec2& o, const ImVec2& dummy = {})
{
    WRITE("X", x);
    WRITE("Y", y);
}

static void to_json(json& j, const Config::Aimbot& o, const Config::Aimbot& dummy = {})
{
    WRITE("Enabled", enabled);
    WRITE("Aimlock", aimlock);
    WRITE("Silent", silent);
    WRITE("Friendly fire", friendlyFire);
    WRITE("Visible only", visibleOnly);
    WRITE("Scoped only", scopedOnly);
    WRITE("Ignore flash", ignoreFlash);
    WRITE("Ignore smoke", ignoreSmoke);
    WRITE("Auto shot", autoShot);
    WRITE("Auto scope", autoScope);
    WRITE("Fov", fov);
    WRITE("Smooth", smooth);
    WRITE("Bone", bone);
    WRITE("Max aim inaccuracy", maxAimInaccuracy);
    WRITE("Max shot inaccuracy", maxShotInaccuracy);
    WRITE("Min damage", minDamage);
    WRITE("Damage override", damageOverride);
    WRITE("Body first", bodyFirst);
    WRITE("Wait for kill", waitForKill);
    WRITE("Killshot", killshot);
    WRITE("Hit chance", hitChance);
    WRITE("Multipoint", multipoint);
    WRITE("Between shots", betweenShots);
    WRITE("Recoil control", recoilControl);
    WRITE("Recoil control scale", recoilControlScale);
}

static void to_json(json& j, const Config::Triggerbot& o, const Config::Triggerbot& dummy = {})
{
    WRITE("Enabled", enabled);
    WRITE("Friendly fire", friendlyFire);
    WRITE("Scoped only", scopedOnly);
    WRITE("Ignore flash", ignoreFlash);
    WRITE("Ignore smoke", ignoreSmoke);
    WRITE("Hitgroup", hitgroup);
    WRITE("Shot delay", shotDelay);
    WRITE("Min damage", minDamage);
    WRITE("Killshot", killshot);
    WRITE("Burst Time", burstTime);
}

static void to_json(json& j, const Config::StreamProofESP& o, const Config::StreamProofESP& dummy = {})
{
    WRITE("Toggle Key", toggleKey);
    WRITE("Hold Key", holdKey);
    j["Allies"] = o.allies;
    j["Enemies"] = o.enemies;
    j["Weapons"] = o.weapons;
    j["Projectiles"] = o.projectiles;
    j["Loot Crates"] = o.lootCrates;
    j["Other Entities"] = o.otherEntities;
}

static void to_json(json& j, const ImVec4& o)
{
    j[0] = o.x;
    j[1] = o.y;
    j[2] = o.z;
    j[3] = o.w;
}

static void to_json(json& j, const Config::Style& o)
{
    const Config::Style dummy;

    WRITE("Menu style", menuStyle);
    WRITE("Menu colors", menuColors);

    auto& colors = j["Colors"];
    ImGuiStyle& style = ImGui::GetStyle();

    for (int i = 0; i < ImGuiCol_COUNT; i++)
        colors[ImGui::GetStyleColorName(i)] = style.Colors[i];
}

void removeEmptyObjects(json& j) noexcept
{
    for (auto it = j.begin(); it != j.end();) {
        auto& val = it.value();
        if (val.is_object() || val.is_array())
            removeEmptyObjects(val);
        if (val.empty() && !j.is_array())
            it = j.erase(it);
        else
            ++it;
    }
}

// everything that changes how the cheat plays, without the menu colors and the inventory
static json gameplaySettings(const Config& config) noexcept
{
    const auto& [aimbot, aimbotOnKey, aimbotKey, aimbotKeyMode] = std::tie(config.aimbot, config.aimbotOnKey, config.aimbotKey, config.aimbotKeyMode);
    const auto& [triggerbot, triggerbotHoldKey, streamProofESP] = std::tie(config.triggerbot, config.triggerbotHoldKey, config.streamProofESP);
    Features& features = config.getFeatures();
    json j;

    j["Version"] = 1;
    j["Aimbot"] = aimbot;
    j["Aimbot On key"] = aimbotOnKey;
    to_json(j["Aimbot Key"], aimbotKey, {});
    j["Aimbot Key mode"] = aimbotKeyMode;
    to_json(j["Damage override key"], config.damageOverrideKey, {});
    to_json(j["Body aim key"], config.bodyAimKey, {});

    j["Triggerbot"] = triggerbot;
    to_json(j["Triggerbot Key"], triggerbotHoldKey, {});

    SaveConfigurator backtrackConfigurator;
    features.backtrack.configure(backtrackConfigurator);
    j["Backtrack"] = backtrackConfigurator.getJson();
    SaveConfigurator antiAimConfigurator;
    features.antiAim.configure(antiAimConfigurator);
    j["Anti-aim"] = antiAimConfigurator.getJson();
    j["Glow"] = features.glow.toJson();

    SaveConfigurator chamsConfigurator;
    features.chams.configure(chamsConfigurator);
    j["Chams"] = chamsConfigurator.getJson();
    j["ESP"] = streamProofESP;
    SaveConfigurator soundConfigurator;
    features.sound.configure(soundConfigurator);
    j["Sound"] = soundConfigurator.getJson();
    j["Visuals"] = features.visuals.toJson();
    j["Misc"] = features.misc.toJson();
    return j;
}

[[nodiscard]] static json settingsForLog(const Config& config) noexcept
{
    json j = gameplaySettings(config);
    removeEmptyObjects(j);

    // weapon names instead of 40 numbered entries
    for (const auto section : { "Aimbot", "Triggerbot" }) {
        json byWeapon = json::object();
        if (const auto it = j.find(section); it != j.end() && it->is_array()) {
            for (std::size_t i = 0; i < it->size() && i < weaponConfigNames.size(); ++i) {
                if (!(*it)[i].empty())
                    byWeapon[weaponConfigNames[i]] = (*it)[i];
            }
        }
        j[section] = std::move(byWeapon);
    }

    return j;
}

void Config::logSettings() noexcept
{
    loggedSettings = settingsForLog(*this);
    const std::string name = loadedConfig.empty() ? "none (defaults)" : std::string{ loadedConfig.begin(), loadedConfig.end() };
    // names typed by the user may not be valid UTF-8, a plain dump() would end the program
    Misc::writeToLog("Config: " + name + " | current settings, only what differs from the defaults: " + loggedSettings.dump(-1, ' ', false, json::error_handler_t::replace));
}

void Config::logChangedSettings() noexcept
{
    json now = settingsForLog(*this);
    if (now == loggedSettings)
        return;

    const auto changes = setting_changes::between(loggedSettings, now);
    if (constexpr std::size_t tooMany = 40; changes.size() > tooMany) { // everything was reset for example
        logSettings();
        return;
    }
    loggedSettings = std::move(now);

    std::string text;
    for (const auto& change : changes)
        text += (text.empty() ? "Changed settings: " : " | ") + change;
    if (!text.empty())
        Misc::writeToLog(text);
}

bool Config::save(size_t id) noexcept
{
    json j = gameplaySettings(*this);
    j["Style"] = style;

    removeEmptyObjects(j);

    createConfigDir();

    if (const auto before = readFile(path / configs[id]); !keepOldSkins(configs[id], before, true))
        j["Inventory Changer"] = before["Inventory Changer"]; // this would be the only copy
    if (!writeFile(path / configs[id], j))
        return false;

    loadedConfig = configs[id];
    logChangedSettings();
    Misc::writeToLog("Saved config " + std::string{ loadedConfig.begin(), loadedConfig.end() });
    return true;
}

// A name Windows can't use for a file, or one that leads out of the config folder
[[nodiscard]] static bool usableName(std::u8string_view name) noexcept
{
    if (name.empty() || name.back() == u8' ' || name.back() == u8'.' || name.ends_with(unfinishedSave))
        return false;

    constexpr std::u8string_view notAllowed{ u8"<>:\"/\\|?*" };
    return std::ranges::none_of(name, [notAllowed](char8_t c) { return c < 0x20 || notAllowed.find(c) != notAllowed.npos; });
}

bool Config::add(const char8_t* name) noexcept
{
    std::error_code ec; // asks Windows, which takes "Default.json" and "default.json" for the same file
    if (!usableName(name) || std::filesystem::exists(path / name, ec))
        return false;
    configs.emplace_back(name);
    return save(configs.size() - 1);
}

void Config::remove(size_t id) noexcept
{
    std::error_code ec;
    std::filesystem::remove(path / configs[id], ec);
    configs.erase(configs.cbegin() + id);
}

bool Config::rename(size_t item, std::u8string_view newName) noexcept
{
    if (!usableName(newName))
        return false;

    const auto from = path / configs[item];
    const auto to = path / newName;
    std::error_code ec;
    // renaming would replace another config, only a change of upper/lower case may find an existing file
    if (std::filesystem::exists(to, ec) && !std::filesystem::equivalent(from, to, ec))
        return false;

    std::filesystem::rename(from, to, ec);
    if (ec)
        return false;

    configs[item] = newName;
    return true;
}

void Config::resetAimbot() noexcept
{
    aimbot = { };
    aimbotOnKey = false;
    aimbotKey = { };
    aimbotKeyMode = 0;
    damageOverrideKey = { };
    bodyAimKey = { };
}

void Config::resetTriggerbot() noexcept
{
    triggerbot = { };
    triggerbotHoldKey = { };
}

void Config::reset() noexcept
{
    resetAimbot();
    resetTriggerbot();
    streamProofESP = { };
    style = { };

    ResetConfigurator configurator;
    features.backtrack.configure(configurator);
    features.antiAim.configure(configurator);
    features.chams.configure(configurator);
    features.glow.resetConfig();
    features.visuals.resetConfig();
    features.sound.configure(configurator);
    features.misc.resetConfig();
    loadedConfig.clear();
}

void Config::listConfigs() noexcept
{
    configs = listFiles(path);
}

void Config::listSkins() noexcept
{
    skins = listFiles(skinsPath);
}

[[nodiscard]] static bool hasSkins(const json& j) noexcept
{
    return j.is_object() && (j.contains("Items") || j.contains("Pick'Em"));
}

[[nodiscard]] static bool sameSkins(const json& a, const json& b) noexcept
{
    const auto part = [](const json& j, const char* key) { return j.is_object() && j.contains(key) ? j[key] : json{ }; };
    return part(a, "Items") == part(b, "Items") && part(a, "Pick'Em") == part(b, "Pick'Em");
}

bool Config::loadSkins(const Memory& memory, const std::u8string& name) noexcept
{
    json j = readFile(skinsPath / name);
    if (!j.is_object())
        return false;

    // see InventoryChanger::lockForMenu(), the name and the saved skins are read together with the items
    features.inventoryChanger.changeLater([this, &memory, name, j = std::move(j)]() mutable {
        features.inventoryChanger.reset(memory);
        fromJson(j, features.inventoryChanger);
        features.inventoryChanger.scheduleHudUpdate();
        loadedSkins = name;
        savedSkins = std::move(j);
    });
    return true;
}

bool Config::skinsUnsaved(const OtherInterfaces& interfaces, const Memory& memory) const noexcept
{
    json j = toJson(interfaces, memory, features.inventoryChanger);
    removeEmptyObjects(j);
    return !sameSkins(j, savedSkins);
}

bool Config::saveSkins(const OtherInterfaces& interfaces, const Memory& memory, const std::u8string& name) noexcept
{
    json j = toJson(interfaces, memory, features.inventoryChanger);
    removeEmptyObjects(j);

    std::error_code ec;
    std::filesystem::create_directories(skinsPath, ec);
    if (!writeFile(skinsPath / name, j))
        return false;
    loadedSkins = name;
    savedSkins = std::move(j);
    return true;
}

bool Config::addSkins(const OtherInterfaces& interfaces, const Memory& memory, const std::u8string& name) noexcept
{
    // the menu shows the names without .json, so there can't be a "default" next to "default.json"
    constexpr std::u8string_view ending{ u8".json" };
    const auto shortName = name.ends_with(ending) ? name.substr(0, name.size() - ending.size()) : name;
    const auto file = shortName + std::u8string{ ending };
    if (std::error_code ec; !usableName(shortName) || std::filesystem::exists(skinsPath / shortName, ec) || std::filesystem::exists(skinsPath / file, ec))
        return false;

    const bool saved = saveSkins(interfaces, memory, file);
    listSkins();
    return saved;
}

bool Config::removeSkins(const std::u8string& name) noexcept
{
    std::error_code ec;
    const bool removed = std::filesystem::remove(skinsPath / name, ec);
    listSkins();
    if (removed && name == loadedSkins) {
        loadedSkins.clear();
        savedSkins = { };
    }
    return removed;
}

// Up to v0.9.24 the skins were part of a config. They get a file with the name of the config.
// Returns false if they are in no file, then the config has to keep them.
// useOtherName: if that file has other skins, use "name (old)" so that they can still be loaded from the menu.
bool Config::keepOldSkins(const std::u8string& name, const json& config, bool useOtherName) const noexcept
{
    if (!config.is_object())
        return true;

    const auto old = config.find("Inventory Changer");
    if (old == config.end() || !hasSkins(*old))
        return true;

    std::error_code ec;
    std::filesystem::create_directories(skinsPath, ec);

    auto file = skinsPath / name;
    for (int i = 1; std::filesystem::exists(file, ec); ++i) {
        if (sameSkins(readFile(file), *old))
            return true;
        if (!useOtherName || i == 100)
            return false;
        file = skinsPath / std::filesystem::path{ name }.stem();
        file += i == 1 ? std::string{ " (old)" } : " (old " + std::to_string(i) + ')';
        file += std::filesystem::path{ name }.extension();
    }
    return writeFile(file, *old);
}

void Config::useAllyLook() noexcept
{
    auto& ally = streamProofESP.allies["All"];
    const auto font = ally.font;
    ally = Player{};
    ally.font = font;
    ally.enabled = true;
    ally.marker.enabled = true;
    ally.name.enabled = true;
    ally.name.asColor4().recolor(theme::ally);

    features.chams.useAllyLook();
}

void Config::useThemeColors() noexcept
{
    const auto useDefaults = [](Shared& item, const Shared& defaults, const ThemeColor& shapes) noexcept {
        item.snapline.asColorToggle().asColor4().recolor(shapes);
        item.box.asColor4().recolor(shapes);
        item.box.fill.asColor4().recolor(shapes);
        item.name.asColor4().recolor(defaults.name.asColor4().color);
    };

    const auto usePlayerDefaults = [&useDefaults](auto& players, const ThemeColor& shapes) noexcept {
        const Player defaults;
        for (auto& [_, player] : players) {
            useDefaults(player, defaults, shapes);
            player.weapon.asColor4().recolor(defaults.weapon.asColor4().color);
            player.distance.asColor4().recolor(defaults.distance.asColor4().color);
            player.flashDuration.asColor4().recolor(defaults.flashDuration.asColor4().color);
            player.healthBar.asColor4().recolor(defaults.healthBar.asColor4().color);
            player.skeleton.asColorToggle().asColor4().recolor(shapes);
            player.headBox.asColor4().recolor(shapes);
            player.headBox.fill.asColor4().recolor(shapes);
        }
    };
    usePlayerDefaults(streamProofESP.enemies, theme::strong);
    usePlayerDefaults(streamProofESP.allies, theme::ally);
    for (auto& [_, player] : streamProofESP.allies) {
        player.name.asColor4().recolor(theme::ally);
        player.marker.asColor4().recolor(theme::ally);
    }

    for (auto& [_, weapon] : streamProofESP.weapons) {
        useDefaults(weapon, Weapon{}, theme::dim);
        weapon.ammo.asColor4().recolor(Weapon{}.ammo.asColor4().color);
    }
    for (auto& [_, projectile] : streamProofESP.projectiles) {
        useDefaults(projectile, Projectile{}, theme::text);
        for (auto* const trail : { &projectile.trails.localPlayer, &projectile.trails.allies, &projectile.trails.enemies })
            trail->asColorToggle().asColor4().recolor(theme::text);
    }
    for (auto* const entities : { &streamProofESP.lootCrates, &streamProofESP.otherEntities }) {
        for (auto& [_, entity] : *entities)
            useDefaults(entity, Shared{}, theme::dim);
    }

    features.chams.useThemeColors();
    features.glow.useThemeColors();
    features.visuals.useThemeColors();
    features.misc.useThemeColors();
}

void Config::createConfigDir() const noexcept
{
    std::error_code ec; std::filesystem::create_directory(path, ec);
}

void Config::openConfigDir() const noexcept
{
    createConfigDir();
#if IS_WIN32()
    ShellExecuteW(nullptr, L"open", path.wstring().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
#elif IS_LINUX()
    if (fork() == 0) {
        constexpr auto xdgPath = "/usr/bin/xdg-open";
        execl(xdgPath, xdgPath, path.string().c_str(), static_cast<char*>(nullptr));
    }
#endif
}

void Config::scheduleFontLoad(const std::string& name) noexcept
{
    scheduledFonts.push_back(name);
}

#if IS_WIN32()
static auto getFontData(const std::string& fontName) noexcept
{
    HFONT font = CreateFontA(0, 0, 0, 0,
        FW_NORMAL, FALSE, FALSE, FALSE,
        ANSI_CHARSET, OUT_DEFAULT_PRECIS,
        CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
        DEFAULT_PITCH, fontName.c_str());

    std::unique_ptr<std::byte[]> data;
    DWORD dataSize = GDI_ERROR;

    if (font) {
        HDC hdc = CreateCompatibleDC(nullptr);

        if (hdc) {
            SelectObject(hdc, font);
            dataSize = GetFontData(hdc, 0, 0, nullptr, 0);

            if (dataSize != GDI_ERROR) {
                data = std::make_unique<std::byte[]>(dataSize);
                dataSize = GetFontData(hdc, 0, 0, data.get(), dataSize);

                if (dataSize == GDI_ERROR)
                    data.reset();
            }
            DeleteDC(hdc);
        }
        DeleteObject(font);
    }
    return std::make_pair(std::move(data), dataSize);
}
#endif

bool Config::loadScheduledFonts() noexcept
{
    bool result = false;

    for (const auto& fontName : scheduledFonts) {
        if (fontName == "Default") {
            if (fonts.find("Default") == fonts.cend()) {
                ImFontConfig cfg;
                cfg.OversampleH = cfg.OversampleV = 1;
                cfg.PixelSnapH = true;
                cfg.RasterizerMultiply = 1.7f;

                Font newFont;

                // the font of the menu, or the one built into ImGui if there is none
                const auto add = [&cfg](float size, float builtInSize) noexcept {
                    if (ImFont* const font = rice::addFonts(size, Helpers::getFontGlyphRanges()))
                        return font;
                    cfg.SizePixels = builtInSize;
                    return ImGui::GetIO().Fonts->AddFontDefault(&cfg);
                };
                newFont.big = add(14.0f, 13.0f);
                newFont.medium = add(12.0f, 10.0f);
                newFont.tiny = add(11.0f, 8.0f);

                fonts.emplace(fontName, newFont);
                result = true;
            }
            continue;
        }

#if IS_WIN32()
        const auto [fontData, fontDataSize] = getFontData(fontName);
        if (fontDataSize == GDI_ERROR)
            continue;

        if (fonts.find(fontName) == fonts.cend()) {
            const auto ranges = Helpers::getFontGlyphRanges();
            ImFontConfig cfg;
            cfg.FontDataOwnedByAtlas = false;
            cfg.RasterizerMultiply = 1.7f;

            Font newFont;
            newFont.tiny = ImGui::GetIO().Fonts->AddFontFromMemoryTTF(fontData.get(), fontDataSize, 8.0f, &cfg, ranges);
            newFont.medium = ImGui::GetIO().Fonts->AddFontFromMemoryTTF(fontData.get(), fontDataSize, 10.0f, &cfg, ranges);
            newFont.big = ImGui::GetIO().Fonts->AddFontFromMemoryTTF(fontData.get(), fontDataSize, 13.0f, &cfg, ranges);
            fonts.emplace(fontName, newFont);
            result = true;
        }
#endif
    }
    scheduledFonts.clear();
    return result;
}
