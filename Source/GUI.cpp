#include <algorithm>
#include <array>
#include <fstream>
#include <iterator>
#include <string>
#include <unordered_map>
#include <vector>

#include "Platform/Macros/IsPlatform.h"

#if IS_WIN32()
#include <ShlObj.h>
#include <Windows.h>
#endif

#include "imgui/imgui.h"
#include "imgui/imgui_stdlib.h"

#include "imguiCustom.h"

#include "GUI.h"
#include "Version.h"
#include "RiceTheme.h"
#include "Config.h"
#include "ConfigStructs.h"
#include "Hacks/Misc.h"
#include "InventoryChanger/InventoryChanger.h"
#include "Helpers.h"
#include "CSGO/InputSystem.h"
#include "Hacks/Visuals.h"
#include "Hacks/Glow.h"
#include "Hacks/Backtrack.h"
#include "Hacks/Sound.h"
#include "Hacks/StreamProofESP.h"
#include <Config/ResetConfigurator.h>
#include "Hacks/Features.h"

#include "Hooks.h"
#include "Resources/wallpaper.h"

#include <stb_image.h>

constexpr auto windowFlags = ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize
| ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;

static ImFont* addFontFromVFONT(const std::string& path, float size, const ImWchar* glyphRanges, ImFont* mergeInto = nullptr) noexcept
{
    auto file = Helpers::loadBinaryFile(path);
    if (!Helpers::decodeVFONT(file))
        return nullptr;

    ImFontConfig cfg;
    cfg.FontData = file.data();
    cfg.FontDataSize = file.size();
    cfg.FontDataOwnedByAtlas = false;
    cfg.MergeMode = mergeInto != nullptr;
    cfg.DstFont = mergeInto;
    cfg.GlyphRanges = glyphRanges;
    cfg.SizePixels = size;

    return ImGui::GetIO().Fonts->AddFont(&cfg);
}

GUI::GUI() noexcept
{
    gameContext = ImGui::GetCurrentContext();
    rice::applyTheme();

    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;

    ImFontConfig cfg;
    cfg.SizePixels = 15.0f;

#if IS_WIN32()
    fonts.normal15px = rice::addFonts(15.0f, Helpers::getFontGlyphRanges());
#else
    fonts.normal15px = addFontFromVFONT("csgo/panorama/fonts/notosans-regular.vfont", 15.0f, Helpers::getFontGlyphRanges());
#endif
    if (!fonts.normal15px)
        io.Fonts->AddFontDefault(&cfg);
}

extern bool ImGui_EastAsianGlyphMissing;

// These 34000 characters need about 50 MB, which the game can be short of (it can't use more than 4 GB),
// so they are only loaded once a name or text with one of them shows up.
bool GUI::loadEastAsianFonts() noexcept
{
    if (eastAsianFontsLoaded || !ImGui_EastAsianGlyphMissing)
        return false;
    eastAsianFontsLoaded = true;

    ImFontAtlas* const atlas = ImGui::GetIO().Fonts;
    ImFont* const font = fonts.normal15px ? fonts.normal15px : atlas->Fonts[0];
    addFontFromVFONT("csgo/panorama/fonts/notosanskr-regular.vfont", 15.0f, atlas->GetGlyphRangesKorean(), font);
    addFontFromVFONT("csgo/panorama/fonts/notosanssc-regular.vfont", 17.0f, atlas->GetGlyphRangesChineseFull(), font);
    return true;
}

void GUI::render(Hooks& hooks, const EngineInterfaces& engineInterfaces, const ClientInterfaces& clientInterfaces, const OtherInterfaces& interfaces, const Memory& memory, Config& config) noexcept
{
    auto& features = config.getFeatures();
    if (!config.style.menuStyle) {
        renderMenuBar(features);
        renderAimbotWindow(config);
        renderTriggerbotWindow(config);
        features.backtrack.drawGUI(false);
        features.antiAim.drawGUI(false, features.misc);
        features.glow.drawGUI(false);
        renderChamsWindow(config);
        StreamProofESP::drawGUI(config, false);
        features.visuals.drawGUI(false);
        features.inventoryChanger.drawGUI(memory, false);
        features.sound.drawGUI(false);
        renderStyleWindow(config);
        features.misc.drawGUI(features.visuals, features.inventoryChanger, features.glow, false);
        renderConfigWindow(interfaces, memory, config);
    } else {
        renderGuiStyle2(engineInterfaces, clientInterfaces, interfaces, memory, config);
    }
}

void GUI::updateColors(Config& config) const noexcept
{
    switch (config.style.menuColors) {
    case 0: rice::applyTheme(); break;
    case 1: ImGui::StyleColorsLight(); break;
    case 2: ImGui::StyleColorsClassic(); break;
    }
}

void GUI::handleToggle(Misc& misc, const OtherInterfaces& interfaces) noexcept
{
    if (misc.isMenuKeyPressed()) {
        open = !open;
        if (!open)
            interfaces.getInputSystem().resetInputState();
#if !IS_WIN32()
        ImGui::GetIO().MouseDrawCursor = open;
#endif
    }
}

static void menuBarItem(const char* name, bool& enabled) noexcept
{
    if (ImGui::MenuItem(name)) {
        enabled = true;
        ImGui::SetWindowFocus(name);
        ImGui::SetWindowPos(name, { 100.0f, 100.0f });
    }
}

void GUI::renderMenuBar(Features& features) noexcept
{
    if (ImGui::BeginMainMenuBar()) {
        menuBarItem("Aimbot", window.aimbot);
        menuBarItem("Triggerbot", window.triggerbot);
        features.backtrack.menuBarItem();
        features.antiAim.menuBarItem();
        features.glow.menuBarItem();
        menuBarItem("Chams", window.chams);
        StreamProofESP::menuBarItem();
        features.visuals.menuBarItem();
        features.inventoryChanger.menuBarItem();
        features.sound.menuBarItem();
        menuBarItem("Style", window.style);
        features.misc.menuBarItem();
        menuBarItem("Config", window.config);
        ImGui::EndMainMenuBar();   
    }
}

void GUI::renderAimbotWindow(Config& config, bool contentOnly) noexcept
{
    if (!contentOnly) {
        if (!window.aimbot)
            return;
        ImGui::SetNextWindowSize({ 720.0f, 0.0f });
        ImGui::Begin("Aimbot", &window.aimbot, windowFlags);
    }
    rice::beginColumns();

    rice::beginGroup("Weapon", 0);
    static int currentCategory{ 0 };
    rice::row("Category");
    ImGui::PushID(0);
    ImGui::Combo("", &currentCategory, "All\0Pistols\0Heavy\0SMG\0Rifles\0");
    ImGui::PopID();
    static int currentWeapon{ 0 };
    ImGui::PushID(1);

    switch (currentCategory) {
    case 0:
        currentWeapon = 0;
        break;
    case 1: {
        static int currentPistol{ 0 };
        static constexpr const char* pistols[]{ "All", "Glock-18", "P2000", "USP-S", "Dual Berettas", "P250", "Tec-9", "Five-Seven", "CZ-75", "Desert Eagle", "Revolver" };

        rice::row("Weapon");
        ImGui::Combo("", &currentPistol, [](void* config, int idx, const char** out_text) {
            if (static_cast<Config*>(config)->aimbot[idx ? idx : 35].enabled) {
                static std::string name;
                name = pistols[idx];
                *out_text = name.append(" *").c_str();
            } else {
                *out_text = pistols[idx];
            }
            return true;
            }, &config, IM_ARRAYSIZE(pistols));

        currentWeapon = currentPistol ? currentPistol : 35;
        break;
    }
    case 2: {
        static int currentHeavy{ 0 };
        static constexpr const char* heavies[]{ "All", "Nova", "XM1014", "Sawed-off", "MAG-7", "M249", "Negev" };

        rice::row("Weapon");
        ImGui::Combo("", &currentHeavy, [](void* config, int idx, const char** out_text) {
            if (static_cast<Config*>(config)->aimbot[idx ? idx + 10 : 36].enabled) {
                static std::string name;
                name = heavies[idx];
                *out_text = name.append(" *").c_str();
            } else {
                *out_text = heavies[idx];
            }
            return true;
            }, &config, IM_ARRAYSIZE(heavies));

        currentWeapon = currentHeavy ? currentHeavy + 10 : 36;
        break;
    }
    case 3: {
        static int currentSmg{ 0 };
        static constexpr const char* smgs[]{ "All", "Mac-10", "MP9", "MP7", "MP5-SD", "UMP-45", "P90", "PP-Bizon" };

        rice::row("Weapon");
        ImGui::Combo("", &currentSmg, [](void* config, int idx, const char** out_text) {
            if (static_cast<Config*>(config)->aimbot[idx ? idx + 16 : 37].enabled) {
                static std::string name;
                name = smgs[idx];
                *out_text = name.append(" *").c_str();
            } else {
                *out_text = smgs[idx];
            }
            return true;
            }, &config, IM_ARRAYSIZE(smgs));

        currentWeapon = currentSmg ? currentSmg + 16 : 37;
        break;
    }
    case 4: {
        static int currentRifle{ 0 };
        static constexpr const char* rifles[]{ "All", "Galil AR", "Famas", "AK-47", "M4A4", "M4A1-S", "SSG-08", "SG-553", "AUG", "AWP", "G3SG1", "SCAR-20" };

        rice::row("Weapon");
        ImGui::Combo("", &currentRifle, [](void* config, int idx, const char** out_text) {
            if (static_cast<Config*>(config)->aimbot[idx ? idx + 23 : 38].enabled) {
                static std::string name;
                name = rifles[idx];
                *out_text = name.append(" *").c_str();
            } else {
                *out_text = rifles[idx];
            }
            return true;
            }, &config, IM_ARRAYSIZE(rifles));

        currentWeapon = currentRifle ? currentRifle + 23 : 38;
        break;
    }
    }
    ImGui::PopID();
    rice::toggle("Enabled", &config.aimbot[currentWeapon].enabled);
    rice::toggle("On key", &config.aimbotOnKey);
    rice::beside(78.0f);
    ImGui::Combo("##mode", &config.aimbotKeyMode, "Hold\0Toggle\0");
    ImGui::hotkeyBeside("Aimbot Key", config.aimbotKey);
    rice::endGroup();

    rice::beginGroup("Aim", 0);
    rice::row("Fov");
    ImGui::SliderFloat("##Fov", &config.aimbot[currentWeapon].fov, 0.0f, 255.0f, "%.2f", ImGuiSliderFlags_Logarithmic);
    rice::row("Smooth");
    ImGui::SliderFloat("##Smooth", &config.aimbot[currentWeapon].smooth, 1.0f, 100.0f, "%.2f");
    rice::row("Bone");
    ImGui::Combo("##Bone", &config.aimbot[currentWeapon].bone, "Nearest\0Best damage\0Head\0Neck\0Sternum\0Chest\0Stomach\0Pelvis\0");
    rice::toggle("Silent", &config.aimbot[currentWeapon].silent);
    rice::toggle("Aimlock", &config.aimbot[currentWeapon].aimlock);
    rice::toggle("Auto shot", &config.aimbot[currentWeapon].autoShot);
    rice::toggle("Auto scope", &config.aimbot[currentWeapon].autoScope);
    rice::toggle("Between shots", &config.aimbot[currentWeapon].betweenShots);
    rice::endGroup();

    rice::beginGroup("Conditions", 0);
    rice::toggle("Friendly fire", &config.aimbot[currentWeapon].friendlyFire);
    rice::toggle("Visible only", &config.aimbot[currentWeapon].visibleOnly);
    rice::toggle("Scoped only", &config.aimbot[currentWeapon].scopedOnly);
    rice::toggle("Ignore flash", &config.aimbot[currentWeapon].ignoreFlash);
    rice::toggle("Ignore smoke", &config.aimbot[currentWeapon].ignoreSmoke);
    rice::endGroup();

    rice::beginGroup("Damage", 1);
    rice::row("Min damage");
    ImGui::InputInt("##Min damage", &config.aimbot[currentWeapon].minDamage);
    config.aimbot[currentWeapon].minDamage = std::clamp(config.aimbot[currentWeapon].minDamage, 0, 250);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Also shoots when it would kill, if the enemy has less health than this.");
    rice::row("Override");
    ImGui::InputInt("##Damage override", &config.aimbot[currentWeapon].damageOverride);
    config.aimbot[currentWeapon].damageOverride = std::clamp(config.aimbot[currentWeapon].damageOverride, 0, 250);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Used instead of the min damage while the key is held. 0 turns it off for this weapon.");
    ImGui::hotkeyRow("Override key", config.damageOverrideKey);
    rice::toggle("Killshot", &config.aimbot[currentWeapon].killshot);
    rice::row("Wait for kill");
    ImGui::InputInt("##Wait for kill", &config.aimbot[currentWeapon].waitForKill, 50, 100);
    config.aimbot[currentWeapon].waitForKill = std::clamp(config.aimbot[currentWeapon].waitForKill, 0, 1000);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("In milliseconds. Holds back a shot that doesn't kill for up to this long,\nif the head is close enough to hit but covered. Needs Best damage and Auto shot, 0 turns it off.");
    ImGui::hotkeyRow("Body aim key", config.bodyAimKey);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("While it is held, the aimbot leaves out the head and the neck.");
    rice::endGroup();

    rice::beginGroup("Accuracy", 1);
    rice::row("Hit chance");
    ImGui::SliderInt("##Hit chance", &config.aimbot[currentWeapon].hitChance, 0, 100, "%d%%");
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Auto shot waits until this many of 100 bullets would hit for at least the min damage. 0 turns it off.");
    rice::row("Multipoint");
    ImGui::SliderInt("##Multipoint", &config.aimbot[currentWeapon].multipoint, 0, 95, "%d%%");
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Also aims at points this far from the middle of a hitbox, for enemies who only show a part. 0 turns it off.");
    rice::row("Max aim inaccuracy");
    ImGui::SliderFloat("##Max aim inaccuracy", &config.aimbot[currentWeapon].maxAimInaccuracy, 0.0f, 1.0f, "%.5f", ImGuiSliderFlags_Logarithmic);
    rice::row("Max shot inaccuracy");
    ImGui::SliderFloat("##Max shot inaccuracy", &config.aimbot[currentWeapon].maxShotInaccuracy, 0.0f, 1.0f, "%.5f", ImGuiSliderFlags_Logarithmic);
    config.getFeatures().misc.drawAccuracyGUI(config, currentWeapon);
    rice::endGroup();

    if (contentOnly)
        config.getFeatures().backtrack.drawGroup();

    rice::endColumns();

    if (!contentOnly)
        ImGui::End();
}

void GUI::renderTriggerbotWindow(Config& config, bool contentOnly) noexcept
{
    if (!contentOnly) {
        if (!window.triggerbot)
            return;
        ImGui::SetNextWindowSize({ 720.0f, 0.0f });
        ImGui::Begin("Triggerbot", &window.triggerbot, windowFlags);
    }
    rice::beginColumns();

    rice::beginGroup("Weapon", 0);
    static int currentCategory{ 0 };
    rice::row("Category");
    ImGui::PushID(0);
    ImGui::Combo("", &currentCategory, "All\0Pistols\0Heavy\0SMG\0Rifles\0Zeus x27\0");
    ImGui::PopID();
    static int currentWeapon{ 0 };
    ImGui::PushID(1);
    switch (currentCategory) {
    case 0:
        currentWeapon = 0;
        break;
    case 5:
        currentWeapon = 39;
        break;

    case 1: {
        static int currentPistol{ 0 };
        static constexpr const char* pistols[]{ "All", "Glock-18", "P2000", "USP-S", "Dual Berettas", "P250", "Tec-9", "Five-Seven", "CZ-75", "Desert Eagle", "Revolver" };

        rice::row("Weapon");
        ImGui::Combo("", &currentPistol, [](void* config, int idx, const char** out_text) {
            if (static_cast<Config*>(config)->triggerbot[idx ? idx : 35].enabled) {
                static std::string name;
                name = pistols[idx];
                *out_text = name.append(" *").c_str();
            } else {
                *out_text = pistols[idx];
            }
            return true;
            }, &config, IM_ARRAYSIZE(pistols));

        currentWeapon = currentPistol ? currentPistol : 35;
        break;
    }
    case 2: {
        static int currentHeavy{ 0 };
        static constexpr const char* heavies[]{ "All", "Nova", "XM1014", "Sawed-off", "MAG-7", "M249", "Negev" };

        rice::row("Weapon");
        ImGui::Combo("", &currentHeavy, [](void* config, int idx, const char** out_text) {
            if (static_cast<Config*>(config)->triggerbot[idx ? idx + 10 : 36].enabled) {
                static std::string name;
                name = heavies[idx];
                *out_text = name.append(" *").c_str();
            } else {
                *out_text = heavies[idx];
            }
            return true;
            }, &config, IM_ARRAYSIZE(heavies));

        currentWeapon = currentHeavy ? currentHeavy + 10 : 36;
        break;
    }
    case 3: {
        static int currentSmg{ 0 };
        static constexpr const char* smgs[]{ "All", "Mac-10", "MP9", "MP7", "MP5-SD", "UMP-45", "P90", "PP-Bizon" };

        rice::row("Weapon");
        ImGui::Combo("", &currentSmg, [](void* config, int idx, const char** out_text) {
            if (static_cast<Config*>(config)->triggerbot[idx ? idx + 16 : 37].enabled) {
                static std::string name;
                name = smgs[idx];
                *out_text = name.append(" *").c_str();
            } else {
                *out_text = smgs[idx];
            }
            return true;
            }, &config, IM_ARRAYSIZE(smgs));

        currentWeapon = currentSmg ? currentSmg + 16 : 37;
        break;
    }
    case 4: {
        static int currentRifle{ 0 };
        static constexpr const char* rifles[]{ "All", "Galil AR", "Famas", "AK-47", "M4A4", "M4A1-S", "SSG-08", "SG-553", "AUG", "AWP", "G3SG1", "SCAR-20" };

        rice::row("Weapon");
        ImGui::Combo("", &currentRifle, [](void* config, int idx, const char** out_text) {
            if (static_cast<Config*>(config)->triggerbot[idx ? idx + 23 : 38].enabled) {
                static std::string name;
                name = rifles[idx];
                *out_text = name.append(" *").c_str();
            } else {
                *out_text = rifles[idx];
            }
            return true;
            }, &config, IM_ARRAYSIZE(rifles));

        currentWeapon = currentRifle ? currentRifle + 23 : 38;
        break;
    }
    }
    ImGui::PopID();
    rice::toggle("Enabled", &config.triggerbot[currentWeapon].enabled);
    ImGui::hotkeyRow("Hold Key", config.triggerbotHoldKey);
    rice::endGroup();

    rice::beginGroup("Conditions", 0);
    rice::toggle("Friendly fire", &config.triggerbot[currentWeapon].friendlyFire);
    rice::toggle("Scoped only", &config.triggerbot[currentWeapon].scopedOnly);
    rice::toggle("Ignore flash", &config.triggerbot[currentWeapon].ignoreFlash);
    rice::toggle("Ignore smoke", &config.triggerbot[currentWeapon].ignoreSmoke);
    rice::endGroup();

    rice::beginGroup("Trigger", 1);
    rice::row("Hitgroup");
    ImGui::Combo("##Hitgroup", &config.triggerbot[currentWeapon].hitgroup, "All\0Head\0Chest\0Stomach\0Left arm\0Right arm\0Left leg\0Right leg\0");
    rice::row("Shot delay");
    ImGui::SliderInt("##Shot delay", &config.triggerbot[currentWeapon].shotDelay, 0, 250, "%d ms");
    rice::row("Burst Time");
    ImGui::SliderFloat("##Burst Time", &config.triggerbot[currentWeapon].burstTime, 0.0f, 0.5f, "%.3f s");
    rice::row("Min damage");
    ImGui::InputInt("##Min damage", &config.triggerbot[currentWeapon].minDamage);
    config.triggerbot[currentWeapon].minDamage = std::clamp(config.triggerbot[currentWeapon].minDamage, 0, 250);
    rice::toggle("Killshot", &config.triggerbot[currentWeapon].killshot);
    rice::endGroup();

    config.getFeatures().misc.drawKnifebotGUI();

    rice::endColumns();

    if (!contentOnly)
        ImGui::End();
}

void GUI::drawChamsGroup(Config& config) noexcept
{
    rice::beginGroup("Chams", 0);
    ImGui::hotkeyRow("Toggle Key", config.getFeatures().chams.toggleKey);
    ImGui::hotkeyRow("Hold Key", config.getFeatures().chams.holdKey);
    static int currentCategory{ 0 };
    rice::row("Target");
    ImGui::PushID(0);

    static int material = 1;

    if (ImGui::Combo("", &currentCategory, "Allies\0Enemies\0Planting\0Defusing\0Local player\0Weapons\0Hands\0Backtrack\0Sleeves\0"))
        material = 1;

    ImGui::PopID();

    rice::label("Layer");
    rice::beside(70.0f);

    if (material <= 1)
        ImGuiCustom::arrowButtonDisabled("##left", ImGuiDir_Left);
    else if (ImGui::ArrowButton("##left", ImGuiDir_Left))
        --material;

    ImGui::SameLine();
    ImGui::Text("%d", material);
    ImGui::SameLine();

    if (material >= int(config.getFeatures().chams.chamsMaterials[currentCategory].materials.size()))
        ImGuiCustom::arrowButtonDisabled("##right", ImGuiDir_Right);
    else if (ImGui::ArrowButton("##right", ImGuiDir_Right))
        ++material;

    auto& chams{ config.getFeatures().chams.chamsMaterials[currentCategory].materials[material - 1] };

    rice::toggle("Enabled", &chams.enabled);
    int material_ = static_cast<int>(chams.material);
    rice::row("Material");
    ImGui::Combo("##Material", &material_, [](void*, int idx, const char** out_text) {
        *out_text = toString(static_cast<ChamsMaterial>(idx)).data();
        return true;
    }, nullptr, ChamsMaterials::numberOfMaterials);
    chams.material = static_cast<ChamsMaterial>(material_);

    ImGuiCustom::colorPicker("Color", chams.color);
    rice::toggle("Health based", &chams.healthBased);
    rice::toggle("Blinking", &chams.blinking);
    rice::toggle("Wireframe", &chams.wireframe);
    rice::toggle("Cover", &chams.cover);
    rice::toggle("Ignore-Z", &chams.ignorez);
    rice::endGroup();
}

void GUI::renderChamsWindow(Config& config, bool contentOnly) noexcept
{
    if (!contentOnly) {
        if (!window.chams)
            return;
        ImGui::SetNextWindowSize({ 720.0f, 0.0f });
        ImGui::Begin("Chams", &window.chams, windowFlags);
    }
    rice::beginColumns();

    drawChamsGroup(config);

    rice::endColumns();

    if (!contentOnly) {
        ImGui::End();
    }
}

void GUI::drawStyleGroup(Config& config, int column) noexcept
{
    rice::beginGroup("Style", column);
    rice::row("Menu style");
    if (ImGui::Combo("##Menu style", &config.style.menuStyle, "Classic\0Rice\0"))
        window = { };
    rice::row("Menu colors");
    if (ImGui::Combo("##Menu colors", &config.style.menuColors, "Rice\0Light\0Classic\0Custom\0"))
        updateColors(config);

    if (rice::button("Use theme colors for the visuals", 25.0f))
        config.useThemeColors();
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Recolors ESP, chams, glow, tracers and the HUD of the loaded config.\nSave the config to keep it.");
    if (rice::button("Make the world dark", 25.0f))
        config.getFeatures().visuals.useDarkWorld();
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Darkens the map and the sky and adds dark fog.\nCosts some fps. Change it or turn it off under Visuals > World.\nSave the config to keep it.");

    if (config.style.menuColors == 3) {
        ImGuiStyle& style = ImGui::GetStyle();
        for (int i = 0; i < ImGuiCol_COUNT; i++)
            ImGuiCustom::colorPicker(ImGui::GetStyleColorName(i), (float*)&style.Colors[i], &style.Colors[i].w);
    }
    rice::endGroup();
}

// On the page with the configs and above the list of skins
void GUI::drawSkinFiles(const OtherInterfaces& interfaces, const Memory& memory, Config& config) noexcept
{
    static std::u8string selected{ u8"default.json" }; // loaded at startup
    static std::u8string newName;
    static const char* problem = ""; // of the last click
    static const char* askedFor = nullptr; // button that has to be clicked again
    static double askedUntil = 0.0;
    static bool unsaved = false;

    timeToNextSkinRefresh -= ImGui::GetIO().DeltaTime;
    if (timeToNextSkinRefresh <= 0.0f) {
        config.listSkins();
        unsaved = config.skinsUnsaved(interfaces, memory);
        timeToNextSkinRefresh = 0.5f;
    }

    const auto& skins = config.getSkins();
    const bool found = std::ranges::find(skins, selected) != skins.end();

    const auto buttonWidth = [](const char* text) noexcept { return ImGui::CalcTextSize(text).x + ImGui::GetStyle().FramePadding.x * 2.0f; };
    // for what can't be undone
    const auto clickedTwice = [buttonWidth](const char* text) noexcept {
        const bool asked = askedFor == text && ImGui::GetTime() < askedUntil;
        ImGui::PushID(text);
        const bool clicked = ImGui::Button(asked ? "Sure?###button" : (std::string{ text } + "###button").c_str(), { buttonWidth(text), 0.0f });
        ImGui::PopID();
        if (clicked) {
            askedFor = asked ? nullptr : text;
            askedUntil = ImGui::GetTime() + 3.0;
        }
        return clicked && asked;
    };
    const float spacing = ImGui::GetStyle().ItemSpacing.x;
    const float space = (std::min)(ImGui::GetContentRegionAvail().x, 520.0f);

    ImGui::PushID("skin files");
    ImGui::SetNextItemWidth(found ? space - buttonWidth("Load") - buttonWidth("Save") - buttonWidth("Delete") - spacing * 3.0f : space);
    if (ImGui::BeginCombo("##files", found ? reinterpret_cast<const char*>(selected.c_str()) : "choose skins")) {
        for (const auto& name : skins) {
            if (ImGui::Selectable(reinterpret_cast<const char*>(name.c_str()), name == selected))
                selected = name;
        }
        ImGui::EndCombo();
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Skins work with every config. default.json is loaded when the game starts.");

    if (found) {
        ImGui::SameLine();
        if (ImGui::Button("Load")) {
            problem = config.loadSkins(memory, selected) ? "" : "Could not read this file";
            timeToNextSkinRefresh = 0.0f;
            config.getFeatures().inventoryChanger.scheduleHudUpdate();
        }
        ImGui::SameLine();
        if (ImGui::Button("Save")) {
            problem = config.saveSkins(interfaces, memory, selected) ? "" : "Could not save, is the file write-protected?";
            timeToNextSkinRefresh = 0.0f;
        }
        ImGui::SameLine();
        if (clickedTwice("Delete")) {
            problem = config.removeSkins(selected) ? "" : "Could not delete this file";
            timeToNextSkinRefresh = 0.0f;
        }
    }

    ImGui::SetNextItemWidth(space - buttonWidth("Create") - buttonWidth("Remove all") - spacing * 2.0f);
    ImGui::InputTextWithHint("##name", "name for new skins", &newName);
    ImGui::SameLine();
    if (ImGui::Button("Create") && !newName.empty()) {
        if (config.addSkins(interfaces, memory, newName)) {
            selected = newName;
            newName.clear();
            problem = "";
        } else {
            problem = "This name is taken or can't be used for a file";
        }
        timeToNextSkinRefresh = 0.0f;
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Saves the skins you have now under this name.");
    ImGui::SameLine();
    if (clickedTwice("Remove all")) {
        timeToNextSkinRefresh = 0.0f;
        config.getFeatures().inventoryChanger.reset(memory);
        config.getFeatures().inventoryChanger.scheduleHudUpdate();
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Empties your inventory. The file stays as it is until you save.");

    if (problem[0] != '\0') {
        ImGui::TextUnformatted(problem);
    } else {
        const auto& loaded = config.getLoadedSkins();
        ImGui::TextDisabled("%s%s", loaded.empty() ? "No file in use" : ("In use: " + std::string{ loaded.begin(), loaded.end() }).c_str(), unsaved ? ", changes not saved" : "");
    }
    ImGui::PopID();
}

void GUI::renderStyleWindow(Config& config, bool contentOnly) noexcept
{
    if (!contentOnly) {
        if (!window.style)
            return;
        ImGui::SetNextWindowSize({ 720.0f, 0.0f });
        ImGui::Begin("Style", &window.style, windowFlags);
    }
    rice::beginColumns();

    drawStyleGroup(config, 0);

    rice::endColumns();

    if (!contentOnly)
        ImGui::End();
}

void GUI::renderConfigWindow(const OtherInterfaces& interfaces, const Memory& memory, Config& config, bool contentOnly) noexcept
{
    if (!contentOnly) {
        if (!window.config)
            return;
        ImGui::SetNextWindowSize({ 720.0f, 0.0f });
        if (!ImGui::Begin("Config", &window.config, windowFlags)) {
            ImGui::End();
            return;
        }
    }

    rice::beginColumns();
    rice::beginGroup("Configs", 0);

    static bool incrementalLoad = false;

    auto& configItems = config.getConfigs();
    static int currentConfig = -1;

    static std::u8string buffer;
    static std::u8string selected; // kept apart from the text box, so typing a name can't select another config
    static const char* problem = "";
    static std::u8string askedFor; // the config that is deleted with another click
    static double askedUntil = 0.0;

    timeToNextConfigRefresh -= ImGui::GetIO().DeltaTime;
    if (timeToNextConfigRefresh <= 0.0f) {
        config.listConfigs();
        const auto it = std::find(configItems.begin(), configItems.end(), selected);
        currentConfig = it != configItems.end() ? std::distance(configItems.begin(), it) : -1;
        timeToNextConfigRefresh = 0.1f;
    }

    if (static_cast<std::size_t>(currentConfig) >= configItems.size())
        currentConfig = -1;

    ImGui::SetNextItemWidth(-1.0f);
    if (ImGui::ListBox("##list", &currentConfig, [](void* data, int idx, const char** out_text) {
        auto& vector = *static_cast<std::vector<std::u8string>*>(data);
        *out_text = (const char*)vector[idx].c_str();
        return true;
        }, &configItems, configItems.size(), 12) && currentConfig != -1)
            buffer = selected = configItems[currentConfig];

        ImGui::PushID(0);
        ImGui::SetNextItemWidth(-1.0f);
        if (ImGui::InputTextWithHint("", "config name", &buffer, ImGuiInputTextFlags_EnterReturnsTrue)) {
            if (currentConfig != -1 && config.rename(currentConfig, buffer))
                selected = buffer;
        }
        ImGui::PopID();
        rice::endGroup();

        rice::beginGroup("Actions", 1);
        rice::toggle("Incremental Load", &incrementalLoad);

        if (rice::button("Open config directory", 25.0f))
            config.openConfigDir();

        if (rice::button("Create config", 25.0f)) {
            if (config.add(buffer.c_str())) {
                selected = buffer;
                problem = "";
            } else {
                problem = "Could not create it. Is the name taken?";
            }
        }

        if (rice::button("Reset config", 25.0f))
            ImGui::OpenPopup("Config to reset");

        if (ImGui::BeginPopup("Config to reset")) {
            static constexpr const char* names[]{ "Whole", "Aimbot", "Triggerbot", "Backtrack", "Anti-aim", "Glow", "Chams", "ESP", "Visuals", "Sound", "Style", "Misc" };
            for (int i = 0; i < IM_ARRAYSIZE(names); i++) {
                if (i == 1) ImGui::Separator();

                ResetConfigurator configurator;

                if (ImGui::Selectable(names[i])) {
                    switch (i) {
                    case 0: config.reset(); updateColors(config); break;
                    case 1: config.resetAimbot(); break;
                    case 2: config.resetTriggerbot(); break;
                    case 3: config.getFeatures().backtrack.configure(configurator); break;
                    case 4: config.getFeatures().antiAim.configure(configurator); break;
                    case 5: config.getFeatures().glow.resetConfig(); break;
                    case 6: config.getFeatures().chams.configure(configurator); break;
                    case 7: config.streamProofESP = { }; break;
                    case 8: config.getFeatures().visuals.resetConfig(); break;
                    case 9: config.getFeatures().sound.configure(configurator); break;
                    case 10: config.style = { }; updateColors(config); break;
                    case 11: config.getFeatures().misc.resetConfig(); break;
                    }
                }
            }
            ImGui::EndPopup();
        }
        if (currentConfig != -1) {
            if (rice::button("Load selected", 25.0f)) {
                config.load(currentConfig, incrementalLoad);
                updateColors(config);
            }
            if (rice::button("Save selected", 25.0f))
                problem = config.save(currentConfig) ? "" : "Could not save, is the file write-protected?";
            const bool asked = askedFor == selected && ImGui::GetTime() < askedUntil;
            if (rice::button(asked ? "Sure? Click again###delete" : "Delete selected###delete", 25.0f)) {
                if (asked) {
                    config.remove(currentConfig);
                    currentConfig = -1;
                    buffer.clear();
                    selected.clear();
                    askedUntil = 0.0;
                } else {
                    askedFor = selected;
                    askedUntil = ImGui::GetTime() + 3.0;
                }
            }
        }
        if (*problem)
            ImGui::TextWrapped("%s", problem);
        rice::endGroup();

        rice::beginGroup("Skins", 1);
        drawSkinFiles(interfaces, memory, config);
        rice::endGroup();

        if (contentOnly)
            drawStyleGroup(config, 1);
        rice::endColumns();
        if (!contentOnly)
            ImGui::End();
}

ImTextureID GUI::getWallpaper() noexcept
{
    // a texture only works on the device it was made on, so it is kept to the game's own ImGui context
    if (ImGui::GetCurrentContext() != gameContext)
        return nullptr;

    if (!wallpaperTried) {
        wallpaperTried = true;
        int width, height;
        stbi_set_flip_vertically_on_load_thread(false);
        if (const auto data = stbi_load_from_memory(Resource::wallpaper, sizeof(Resource::wallpaper), &width, &height, nullptr, STBI_rgb_alpha)) {
            wallpaper.init(width, height, data);
            stbi_image_free(data);
        }
    }
    return wallpaper.get();
}

void GUI::releaseTextures() noexcept
{
    wallpaper.clear();
    wallpaperTried = false;
}

void GUI::renderGuiStyle2(const EngineInterfaces& engineInterfaces, const ClientInterfaces& clientInterfaces, const OtherInterfaces& interfaces, const Memory& memory, Config& config) noexcept
{
    static constexpr rice::Page pages[]{
        { "AIMBOT", "Aimbot" }, { nullptr, "Anti-aim" }, { nullptr, "Triggerbot" },
        { "VISUALS", "ESP" }, { nullptr, "Models" }, { nullptr, "World" }, { nullptr, "View" },
        { "MISCELLANEOUS", "Main" }, { nullptr, "Interface" }, { nullptr, "Inventory" }, { nullptr, "Sound" }, { nullptr, "Configs" }
    };
    static int currentPage = 0;

    auto& features = config.getFeatures();

    const auto drawPage = [&](int page) {
        switch (page) {
        case 0: renderAimbotWindow(config, true); break;
        case 1: features.antiAim.drawGUI(true, features.misc); break;
        case 2: renderTriggerbotWindow(config, true); break;
        case 3: StreamProofESP::drawGUI(config, true); break;
        case 4:
            rice::beginColumns();
            drawChamsGroup(config);
            features.glow.drawGroup(1);
            rice::endColumns();
            break;
        case 5: features.visuals.drawWorldGUI(); break;
        case 6: features.visuals.drawViewGUI(); break;
        case 7: features.misc.drawMainGUI(); break;
        case 8: features.misc.drawInterfaceGUI(); break;
        case 9:
            drawSkinFiles(interfaces, memory, config);
            ImGui::Separator();
            features.inventoryChanger.drawGUI(memory, true);
            break;
        case 10: features.sound.drawGUI(true); break;
        case 11: renderConfigWindow(interfaces, memory, config, true); break;
        }
    };

    if (rice::searchNeedsIndex()) {
        for (int i = 0; i < IM_ARRAYSIZE(pages); ++i) {
            if (i == 9) // a list of owned items, not settings
                continue;
            rice::beginIndexPage(i);
            drawPage(i);
            rice::endIndexPage();
        }
    }

    rice::beginShell(pages, IM_ARRAYSIZE(pages), currentPage, getWallpaper(), ImVec2{ 736.0f, 414.0f });
    const int shownPage = currentPage;
    if (rice::searching())
        rice::drawSearchResults(pages, IM_ARRAYSIZE(pages), currentPage);
    else
        drawPage(shownPage);

    rice::endShell(pages[shownPage].name, noriVersion);
}
