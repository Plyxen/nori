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

constexpr auto windowFlags = ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize
| ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;

static void applyNeverloseTheme() noexcept
{
    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();

    style.WindowRounding = 10.0f;
    style.ChildRounding = 8.0f;
    style.FrameRounding = 6.0f;
    style.PopupRounding = 8.0f;
    style.ScrollbarRounding = 8.0f;
    style.GrabRounding = 6.0f;
    style.TabRounding = 6.0f;
    style.WindowBorderSize = 1.0f;
    style.ChildBorderSize = 1.0f;
    style.FrameBorderSize = 0.0f;
    style.PopupBorderSize = 1.0f;
    style.WindowPadding = ImVec2{ 10.0f, 10.0f };
    style.FramePadding = ImVec2{ 8.0f, 5.0f };
    style.ItemSpacing = ImVec2{ 8.0f, 6.0f };
    style.ItemInnerSpacing = ImVec2{ 6.0f, 5.0f };
    style.CellPadding = ImVec2{ 6.0f, 4.0f };
    style.IndentSpacing = 16.0f;
    style.ScrollbarSize = 8.0f;
    style.GrabMinSize = 9.0f;

    const ImVec4 bg{ 0.055f, 0.050f, 0.082f, 0.97f };
    const ImVec4 panel{ 0.086f, 0.078f, 0.125f, 1.0f };
    const ImVec4 accent{ 0.573f, 0.408f, 1.000f, 1.0f };
    const ImVec4 text{ 0.918f, 0.910f, 0.957f, 1.0f };
    const ImVec4 textDim{ 0.55f, 0.53f, 0.66f, 1.0f };

    style.Colors[ImGuiCol_Text] = text;
    style.Colors[ImGuiCol_TextDisabled] = textDim;
    style.Colors[ImGuiCol_WindowBg] = bg;
    style.Colors[ImGuiCol_ChildBg] = ImVec4{ 0.072f, 0.065f, 0.105f, 0.90f };
    style.Colors[ImGuiCol_PopupBg] = ImVec4{ 0.066f, 0.059f, 0.096f, 0.98f };
    style.Colors[ImGuiCol_Border] = ImVec4{ 1.0f, 1.0f, 1.0f, 0.07f };
    style.Colors[ImGuiCol_BorderShadow] = ImVec4{ 0.0f, 0.0f, 0.0f, 0.0f };
    style.Colors[ImGuiCol_FrameBg] = panel;
    style.Colors[ImGuiCol_FrameBgHovered] = ImVec4{ 0.130f, 0.115f, 0.200f, 1.0f };
    style.Colors[ImGuiCol_FrameBgActive] = ImVec4{ 0.190f, 0.155f, 0.330f, 1.0f };
    style.Colors[ImGuiCol_TitleBg] = bg;
    style.Colors[ImGuiCol_TitleBgActive] = bg;
    style.Colors[ImGuiCol_TitleBgCollapsed] = bg;
    style.Colors[ImGuiCol_MenuBarBg] = ImVec4{ 0.072f, 0.065f, 0.105f, 1.0f };
    style.Colors[ImGuiCol_ScrollbarBg] = ImVec4{ 0.050f, 0.045f, 0.072f, 0.60f };
    style.Colors[ImGuiCol_ScrollbarGrab] = ImVec4{ 0.240f, 0.210f, 0.380f, 0.90f };
    style.Colors[ImGuiCol_ScrollbarGrabHovered] = ImVec4{ 0.350f, 0.290f, 0.620f, 0.95f };
    style.Colors[ImGuiCol_ScrollbarGrabActive] = accent;
    style.Colors[ImGuiCol_CheckMark] = accent;
    style.Colors[ImGuiCol_SliderGrab] = accent;
    style.Colors[ImGuiCol_SliderGrabActive] = ImVec4{ 0.68f, 0.55f, 1.0f, 1.0f };
    style.Colors[ImGuiCol_Button] = ImVec4{ 0.130f, 0.115f, 0.205f, 1.0f };
    style.Colors[ImGuiCol_ButtonHovered] = ImVec4{ 0.250f, 0.190f, 0.470f, 1.0f };
    style.Colors[ImGuiCol_ButtonActive] = accent;
    style.Colors[ImGuiCol_Header] = ImVec4{ 0.200f, 0.155f, 0.420f, 0.70f };
    style.Colors[ImGuiCol_HeaderHovered] = ImVec4{ 0.270f, 0.200f, 0.550f, 0.80f };
    style.Colors[ImGuiCol_HeaderActive] = accent;
    style.Colors[ImGuiCol_Separator] = ImVec4{ 1.0f, 1.0f, 1.0f, 0.08f };
    style.Colors[ImGuiCol_SeparatorHovered] = ImVec4{ 0.573f, 0.408f, 1.0f, 0.70f };
    style.Colors[ImGuiCol_SeparatorActive] = accent;
    style.Colors[ImGuiCol_ResizeGrip] = ImVec4{ 0.24f, 0.20f, 0.40f, 0.35f };
    style.Colors[ImGuiCol_ResizeGripHovered] = ImVec4{ 0.42f, 0.34f, 0.80f, 0.70f };
    style.Colors[ImGuiCol_ResizeGripActive] = accent;
    style.Colors[ImGuiCol_Tab] = ImVec4{ 0.110f, 0.095f, 0.170f, 1.0f };
    style.Colors[ImGuiCol_TabHovered] = ImVec4{ 0.360f, 0.486f, 1.0f, 1.0f };
    style.Colors[ImGuiCol_TabActive] = accent;
    style.Colors[ImGuiCol_TabUnfocused] = ImVec4{ 0.086f, 0.078f, 0.125f, 1.0f };
    style.Colors[ImGuiCol_TabUnfocusedActive] = ImVec4{ 0.200f, 0.155f, 0.420f, 1.0f };
    style.Colors[ImGuiCol_PlotLines] = accent;
    style.Colors[ImGuiCol_PlotLinesHovered] = ImVec4{ 0.80f, 0.68f, 1.0f, 1.0f };
    style.Colors[ImGuiCol_PlotHistogram] = accent;
    style.Colors[ImGuiCol_PlotHistogramHovered] = ImVec4{ 0.80f, 0.68f, 1.0f, 1.0f };
    style.Colors[ImGuiCol_TextSelectedBg] = ImVec4{ 0.573f, 0.408f, 1.0f, 0.35f };
    style.Colors[ImGuiCol_NavHighlight] = accent;
    style.Colors[ImGuiCol_NavWindowingHighlight] = ImVec4{ 1.0f, 1.0f, 1.0f, 0.70f };
    style.Colors[ImGuiCol_NavWindowingDimBg] = ImVec4{ 0.80f, 0.80f, 0.80f, 0.20f };
    style.Colors[ImGuiCol_ModalWindowDimBg] = ImVec4{ 0.05f, 0.04f, 0.08f, 0.55f };
    style.Colors[ImGuiCol_TableHeaderBg] = ImVec4{ 0.10f, 0.09f, 0.15f, 1.0f };
    style.Colors[ImGuiCol_TableRowBgAlt] = ImVec4{ 1.0f, 1.0f, 1.0f, 0.02f };
}

static ImFont* addFontFromVFONT(const std::string& path, float size, const ImWchar* glyphRanges, bool merge) noexcept
{
    auto file = Helpers::loadBinaryFile(path);
    if (!Helpers::decodeVFONT(file))
        return nullptr;

    ImFontConfig cfg;
    cfg.FontData = file.data();
    cfg.FontDataSize = file.size();
    cfg.FontDataOwnedByAtlas = false;
    cfg.MergeMode = merge;
    cfg.GlyphRanges = glyphRanges;
    cfg.SizePixels = size;

    return ImGui::GetIO().Fonts->AddFont(&cfg);
}

GUI::GUI() noexcept
{
    applyNeverloseTheme();
    ImGuiStyle& style = ImGui::GetStyle();

    style.ScrollbarSize = 9.0f;

    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;

    ImFontConfig cfg;
    cfg.SizePixels = 15.0f;

#if IS_WIN32()
    if (PWSTR pathToFonts; SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Fonts, 0, nullptr, &pathToFonts))) {
        const std::filesystem::path path{ pathToFonts };
        CoTaskMemFree(pathToFonts);

        fonts.normal15px = io.Fonts->AddFontFromFileTTF((path / "tahoma.ttf").string().c_str(), 15.0f, &cfg, Helpers::getFontGlyphRanges());
        if (!fonts.normal15px)
            io.Fonts->AddFontDefault(&cfg);

        cfg.MergeMode = true;
        static constexpr ImWchar symbol[]{
            0x2605, 0x2605, // ★
            0
        };
        io.Fonts->AddFontFromFileTTF((path / "seguisym.ttf").string().c_str(), 15.0f, &cfg, symbol);
        cfg.MergeMode = false;
    }
#else
    fonts.normal15px = addFontFromVFONT("csgo/panorama/fonts/notosans-regular.vfont", 15.0f, Helpers::getFontGlyphRanges(), false);
#endif
    if (!fonts.normal15px)
        io.Fonts->AddFontDefault(&cfg);
    addFontFromVFONT("csgo/panorama/fonts/notosanskr-regular.vfont", 15.0f, io.Fonts->GetGlyphRangesKorean(), true);
    addFontFromVFONT("csgo/panorama/fonts/notosanssc-regular.vfont", 17.0f, io.Fonts->GetGlyphRangesChineseFull(), true);
}

void GUI::render(Hooks& hooks, const EngineInterfaces& engineInterfaces, const ClientInterfaces& clientInterfaces, const OtherInterfaces& interfaces, const Memory& memory, Config& config) noexcept
{
    auto& features = config.getFeatures();
    if (!config.style.menuStyle) {
        renderMenuBar(features);
        renderAimbotWindow(config);
        renderTriggerbotWindow(config);
        features.backtrack.drawGUI(false);
        features.antiAim.drawGUI(false);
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
    if (features.misc.unhook) {
        hooks.uninstall(features.misc, features.glow, features.visuals, features.inventoryChanger);
        features.misc.unhook = false;
    }
}

void GUI::updateColors(Config& config) const noexcept
{
    switch (config.style.menuColors) {
    case 0: applyNeverloseTheme(); break;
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
        ImGui::SetNextWindowSize({ 600.0f, 0.0f });
        ImGui::Begin("Aimbot", &window.aimbot, windowFlags);
    }
    ImGui::Checkbox("On key", &config.aimbotOnKey);
    ImGui::SameLine();
    ImGui::PushID("Aimbot Key");
    ImGui::hotkey("", config.aimbotKey);
    ImGui::PopID();
    ImGui::SameLine();
    ImGui::PushID(2);
    ImGui::PushItemWidth(70.0f);
    ImGui::Combo("", &config.aimbotKeyMode, "Hold\0Toggle\0");
    ImGui::PopItemWidth();
    ImGui::PopID();
    ImGui::Separator();
    static int currentCategory{ 0 };
    ImGui::PushItemWidth(110.0f);
    ImGui::PushID(0);
    ImGui::Combo("", &currentCategory, "All\0Pistols\0Heavy\0SMG\0Rifles\0");
    ImGui::PopID();
    ImGui::SameLine();
    static int currentWeapon{ 0 };
    ImGui::PushID(1);

    switch (currentCategory) {
    case 0:
        currentWeapon = 0;
        ImGui::NewLine();
        break;
    case 1: {
        static int currentPistol{ 0 };
        static constexpr const char* pistols[]{ "All", "Glock-18", "P2000", "USP-S", "Dual Berettas", "P250", "Tec-9", "Five-Seven", "CZ-75", "Desert Eagle", "Revolver" };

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
    ImGui::SameLine();
    ImGui::Checkbox("Enabled", &config.aimbot[currentWeapon].enabled);
    ImGui::Columns(2, nullptr, false);
    ImGui::SetColumnOffset(1, 220.0f);
    ImGui::Checkbox("Aimlock", &config.aimbot[currentWeapon].aimlock);
    ImGui::Checkbox("Silent", &config.aimbot[currentWeapon].silent);
    ImGui::Checkbox("Friendly fire", &config.aimbot[currentWeapon].friendlyFire);
    ImGui::Checkbox("Visible only", &config.aimbot[currentWeapon].visibleOnly);
    ImGui::Checkbox("Scoped only", &config.aimbot[currentWeapon].scopedOnly);
    ImGui::Checkbox("Ignore flash", &config.aimbot[currentWeapon].ignoreFlash);
    ImGui::Checkbox("Ignore smoke", &config.aimbot[currentWeapon].ignoreSmoke);
    ImGui::Checkbox("Auto shot", &config.aimbot[currentWeapon].autoShot);
    ImGui::Checkbox("Auto scope", &config.aimbot[currentWeapon].autoScope);
    ImGui::Combo("Bone", &config.aimbot[currentWeapon].bone, "Nearest\0Best damage\0Head\0Neck\0Sternum\0Chest\0Stomach\0Pelvis\0");
    ImGui::NextColumn();
    ImGui::PushItemWidth(240.0f);
    ImGui::SliderFloat("Fov", &config.aimbot[currentWeapon].fov, 0.0f, 255.0f, "%.2f", ImGuiSliderFlags_Logarithmic);
    ImGui::SliderFloat("Smooth", &config.aimbot[currentWeapon].smooth, 1.0f, 100.0f, "%.2f");
    ImGui::SliderFloat("Max aim inaccuracy", &config.aimbot[currentWeapon].maxAimInaccuracy, 0.0f, 1.0f, "%.5f", ImGuiSliderFlags_Logarithmic);
    ImGui::SliderFloat("Max shot inaccuracy", &config.aimbot[currentWeapon].maxShotInaccuracy, 0.0f, 1.0f, "%.5f", ImGuiSliderFlags_Logarithmic);
    ImGui::InputInt("Min damage", &config.aimbot[currentWeapon].minDamage);
    config.aimbot[currentWeapon].minDamage = std::clamp(config.aimbot[currentWeapon].minDamage, 0, 250);
    ImGui::Checkbox("Killshot", &config.aimbot[currentWeapon].killshot);
    ImGui::Checkbox("Between shots", &config.aimbot[currentWeapon].betweenShots);
    config.getFeatures().misc.drawAccuracyGUI(config, currentWeapon);
    ImGui::Columns(1);
    if (!contentOnly)
        ImGui::End();
}

void GUI::renderTriggerbotWindow(Config& config, bool contentOnly) noexcept
{
    if (!contentOnly) {
        if (!window.triggerbot)
            return;
        ImGui::SetNextWindowSize({ 0.0f, 0.0f });
        ImGui::Begin("Triggerbot", &window.triggerbot, windowFlags);
    }
    static int currentCategory{ 0 };
    ImGui::PushItemWidth(110.0f);
    ImGui::PushID(0);
    ImGui::Combo("", &currentCategory, "All\0Pistols\0Heavy\0SMG\0Rifles\0Zeus x27\0");
    ImGui::PopID();
    ImGui::SameLine();
    static int currentWeapon{ 0 };
    ImGui::PushID(1);
    switch (currentCategory) {
    case 0:
        currentWeapon = 0;
        ImGui::NewLine();
        break;
    case 5:
        currentWeapon = 39;
        ImGui::NewLine();
        break;

    case 1: {
        static int currentPistol{ 0 };
        static constexpr const char* pistols[]{ "All", "Glock-18", "P2000", "USP-S", "Dual Berettas", "P250", "Tec-9", "Five-Seven", "CZ-75", "Desert Eagle", "Revolver" };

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
    ImGui::SameLine();
    ImGui::Checkbox("Enabled", &config.triggerbot[currentWeapon].enabled);
    ImGui::Separator();
    ImGui::hotkey("Hold Key", config.triggerbotHoldKey);
    ImGui::Checkbox("Friendly fire", &config.triggerbot[currentWeapon].friendlyFire);
    ImGui::Checkbox("Scoped only", &config.triggerbot[currentWeapon].scopedOnly);
    ImGui::Checkbox("Ignore flash", &config.triggerbot[currentWeapon].ignoreFlash);
    ImGui::Checkbox("Ignore smoke", &config.triggerbot[currentWeapon].ignoreSmoke);
    ImGui::SetNextItemWidth(85.0f);
    ImGui::Combo("Hitgroup", &config.triggerbot[currentWeapon].hitgroup, "All\0Head\0Chest\0Stomach\0Left arm\0Right arm\0Left leg\0Right leg\0");
    ImGui::PushItemWidth(220.0f);
    ImGui::SliderInt("Shot delay", &config.triggerbot[currentWeapon].shotDelay, 0, 250, "%d ms");
    ImGui::InputInt("Min damage", &config.triggerbot[currentWeapon].minDamage);
    config.triggerbot[currentWeapon].minDamage = std::clamp(config.triggerbot[currentWeapon].minDamage, 0, 250);
    ImGui::Checkbox("Killshot", &config.triggerbot[currentWeapon].killshot);
    ImGui::SliderFloat("Burst Time", &config.triggerbot[currentWeapon].burstTime, 0.0f, 0.5f, "%.3f s");

    if (!contentOnly)
        ImGui::End();
}

void GUI::renderChamsWindow(Config& config, bool contentOnly) noexcept
{
    if (!contentOnly) {
        if (!window.chams)
            return;
        ImGui::SetNextWindowSize({ 0.0f, 0.0f });
        ImGui::Begin("Chams", &window.chams, windowFlags);
    }

    ImGui::hotkey("Toggle Key", config.getFeatures().chams.toggleKey, 80.0f);
    ImGui::hotkey("Hold Key", config.getFeatures().chams.holdKey, 80.0f);
    ImGui::Separator();

    static int currentCategory{ 0 };
    ImGui::PushItemWidth(110.0f);
    ImGui::PushID(0);

    static int material = 1;

    if (ImGui::Combo("", &currentCategory, "Allies\0Enemies\0Planting\0Defusing\0Local player\0Weapons\0Hands\0Backtrack\0Sleeves\0"))
        material = 1;

    ImGui::PopID();

    ImGui::SameLine();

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

    ImGui::SameLine();

    auto& chams{ config.getFeatures().chams.chamsMaterials[currentCategory].materials[material - 1] };

    ImGui::Checkbox("Enabled", &chams.enabled);
    ImGui::Separator();
    ImGui::Checkbox("Health based", &chams.healthBased);
    ImGui::Checkbox("Blinking", &chams.blinking);

    int material_ = static_cast<int>(chams.material);
    ImGui::Combo("Material", &material_, [](void*, int idx, const char** out_text) {
        *out_text = toString(static_cast<ChamsMaterial>(idx)).data();
        return true;
    }, nullptr, ChamsMaterials::numberOfMaterials);
    chams.material = static_cast<ChamsMaterial>(material_);

    ImGui::Checkbox("Wireframe", &chams.wireframe);
    ImGui::Checkbox("Cover", &chams.cover);
    ImGui::Checkbox("Ignore-Z", &chams.ignorez);
    ImGuiCustom::colorPicker("Color", chams.color);

    if (!contentOnly) {
        ImGui::End();
    }
}

void GUI::renderStyleWindow(Config& config, bool contentOnly) noexcept
{
    if (!contentOnly) {
        if (!window.style)
            return;
        ImGui::SetNextWindowSize({ 0.0f, 0.0f });
        ImGui::Begin("Style", &window.style, windowFlags);
    }

    ImGui::PushItemWidth(150.0f);
    if (ImGui::Combo("Menu style", &config.style.menuStyle, "Classic\0Neverlose\0"))
        window = { };
    if (ImGui::Combo("Menu colors", &config.style.menuColors, "Neverlose\0Light\0Classic\0Custom\0"))
        updateColors(config);
    ImGui::PopItemWidth();

    if (config.style.menuColors == 3) {
        ImGuiStyle& style = ImGui::GetStyle();
        for (int i = 0; i < ImGuiCol_COUNT; i++) {
            if (i && i & 3) ImGui::SameLine(220.0f * (i & 3));

            ImGuiCustom::colorPicker(ImGui::GetStyleColorName(i), (float*)&style.Colors[i], &style.Colors[i].w);
        }
    }

    if (!contentOnly)
        ImGui::End();
}

void GUI::renderConfigWindow(const OtherInterfaces& interfaces, const Memory& memory, Config& config, bool contentOnly) noexcept
{
    if (!contentOnly) {
        if (!window.config)
            return;
        ImGui::SetNextWindowSize({ 320.0f, 0.0f });
        if (!ImGui::Begin("Config", &window.config, windowFlags)) {
            ImGui::End();
            return;
        }
    }

    ImGui::Columns(2, nullptr, false);
    ImGui::SetColumnOffset(1, 170.0f);

    static bool incrementalLoad = false;
    ImGui::Checkbox("Incremental Load", &incrementalLoad);

    ImGui::PushItemWidth(160.0f);

    auto& configItems = config.getConfigs();
    static int currentConfig = -1;

    static std::u8string buffer;

    timeToNextConfigRefresh -= ImGui::GetIO().DeltaTime;
    if (timeToNextConfigRefresh <= 0.0f) {
        config.listConfigs();
        if (const auto it = std::find(configItems.begin(), configItems.end(), buffer); it != configItems.end())
            currentConfig = std::distance(configItems.begin(), it);
        timeToNextConfigRefresh = 0.1f;
    }

    if (static_cast<std::size_t>(currentConfig) >= configItems.size())
        currentConfig = -1;

    if (ImGui::ListBox("", &currentConfig, [](void* data, int idx, const char** out_text) {
        auto& vector = *static_cast<std::vector<std::u8string>*>(data);
        *out_text = (const char*)vector[idx].c_str();
        return true;
        }, &configItems, configItems.size(), 5) && currentConfig != -1)
            buffer = configItems[currentConfig];

        ImGui::PushID(0);
        if (ImGui::InputTextWithHint("", "config name", &buffer, ImGuiInputTextFlags_EnterReturnsTrue)) {
            if (currentConfig != -1)
                config.rename(currentConfig, buffer);
        }
        ImGui::PopID();
        ImGui::NextColumn();

        ImGui::PushItemWidth(100.0f);

        if (ImGui::Button("Open config directory"))
            config.openConfigDir();

        if (ImGui::Button("Create config", { 100.0f, 25.0f }))
            config.add(interfaces, memory, buffer.c_str());

        if (ImGui::Button("Reset config", { 100.0f, 25.0f }))
            ImGui::OpenPopup("Config to reset");

        if (ImGui::BeginPopup("Config to reset")) {
            static constexpr const char* names[]{ "Whole", "Aimbot", "Triggerbot", "Backtrack", "Anti-aim", "Glow", "Chams", "ESP", "Visuals", "Inventory Changer", "Sound", "Style", "Misc" };
            for (int i = 0; i < IM_ARRAYSIZE(names); i++) {
                if (i == 1) ImGui::Separator();

                ResetConfigurator configurator;

                if (ImGui::Selectable(names[i])) {
                    switch (i) {
                    case 0: config.reset(interfaces, memory); updateColors(config); config.getFeatures().misc.updateClanTag(true); config.getFeatures().inventoryChanger.scheduleHudUpdate(); break;
                    case 1: config.aimbot = { }; break;
                    case 2: config.triggerbot = { }; break;
                    case 3: config.getFeatures().backtrack.configure(configurator); break;
                    case 4: config.getFeatures().antiAim.configure(configurator); break;
                    case 5: config.getFeatures().glow.resetConfig(); break;
                    case 6: config.getFeatures().chams.configure(configurator); break;
                    case 7: config.streamProofESP = { }; break;
                    case 8: config.getFeatures().visuals.resetConfig(); break;
                    case 9: config.getFeatures().inventoryChanger.reset(memory); config.getFeatures().inventoryChanger.scheduleHudUpdate(); break;
                    case 10: config.getFeatures().sound.configure(configurator); break;
                    case 11: config.style = { }; updateColors(config); break;
                    case 12: config.getFeatures().misc.resetConfig(); config.getFeatures().misc.updateClanTag(true); break;
                    }
                }
            }
            ImGui::EndPopup();
        }
        if (currentConfig != -1) {
            if (ImGui::Button("Load selected", { 100.0f, 25.0f })) {
                config.load(interfaces, memory, currentConfig, incrementalLoad);
                updateColors(config);
                config.getFeatures().inventoryChanger.scheduleHudUpdate();
                config.getFeatures().misc.updateClanTag(true);
            }
            if (ImGui::Button("Save selected", { 100.0f, 25.0f }))
                config.save(interfaces, memory, currentConfig);
            if (ImGui::Button("Delete selected", { 100.0f, 25.0f })) {
                config.remove(currentConfig);

                if (static_cast<std::size_t>(currentConfig) < configItems.size())
                    buffer = configItems[currentConfig];
                else
                    buffer.clear();
            }
        }
        ImGui::Columns(1);
        if (!contentOnly)
            ImGui::End();
}

void GUI::renderGuiStyle2(const EngineInterfaces& engineInterfaces, const ClientInterfaces& clientInterfaces, const OtherInterfaces& interfaces, const Memory& memory, Config& config) noexcept
{
    static constexpr const char* tabNames[]{
        "Aimbot", "Anti-aim", "Triggerbot", "Backtrack", "Glow", "Chams",
        "ESP", "Visuals", "Misc", "Inventory", "Sound", "Style", "Config"
    };
    static int currentTab = 0;

    ImGui::SetNextWindowSize(ImVec2{ 920.0f, 610.0f }, ImGuiCond_FirstUseEver);
    ImGui::Begin("Osiris", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

    const ImU32 accentU32 = ImGui::ColorConvertFloat4ToU32(ImVec4{ 0.573f, 0.408f, 1.0f, 1.0f });
    const ImU32 whiteU32 = IM_COL32(255, 255, 255, 255);

    // ambient glows behind the panels
    {
        const ImVec2 wpos = ImGui::GetWindowPos();
        const ImVec2 wsize = ImGui::GetWindowSize();
        ImDrawList* const wdl = ImGui::GetWindowDrawList();
        wdl->PushClipRect(wpos, ImVec2{ wpos.x + wsize.x, wpos.y + wsize.y }, false);
        wdl->AddCircleFilled(ImVec2{ wpos.x + wsize.x - 120.0f, wpos.y + 40.0f }, 260.0f, ImGui::ColorConvertFloat4ToU32(ImVec4{ 0.42f, 0.24f, 0.95f, 0.10f }), 48);
        wdl->AddCircleFilled(ImVec2{ wpos.x + 90.0f, wpos.y + wsize.y - 40.0f }, 220.0f, ImGui::ColorConvertFloat4ToU32(ImVec4{ 0.24f, 0.38f, 0.96f, 0.08f }), 48);
        wdl->PopClipRect();
    }

    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4{ 0.058f, 0.052f, 0.084f, 0.90f });
    ImGui::BeginChild("##sidebar", ImVec2{ 180.0f, 0.0f }, true);
    {
        ImDrawList* const dl = ImGui::GetWindowDrawList();
        const float sideW = ImGui::GetContentRegionAvail().x;

        // logo banner
        {
            const ImVec2 p = ImGui::GetCursorScreenPos();
            const float h = 60.0f;
            dl->AddRectFilledMultiColor(p, ImVec2{ p.x + sideW, p.y + h },
                ImGui::ColorConvertFloat4ToU32(ImVec4{ 0.42f, 0.24f, 0.95f, 0.95f }),
                ImGui::ColorConvertFloat4ToU32(ImVec4{ 0.24f, 0.40f, 1.00f, 0.95f }),
                ImGui::ColorConvertFloat4ToU32(ImVec4{ 0.24f, 0.40f, 1.00f, 0.95f }),
                ImGui::ColorConvertFloat4ToU32(ImVec4{ 0.42f, 0.24f, 0.95f, 0.95f }));
            dl->AddText(ImGui::GetFont(), 19.0f, ImVec2{ p.x + 12.0f, p.y + 10.0f }, whiteU32, "OSIRIS");
            dl->AddText(ImVec2{ p.x + 13.0f, p.y + 36.0f }, IM_COL32(232, 228, 255, 210), "hv edition");
            ImGui::Dummy(ImVec2{ sideW, h });
        }

        ImGui::Spacing();

        const float lineH = ImGui::GetTextLineHeight();
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2{ 8.0f, 4.0f });
        for (int i = 0; i < IM_ARRAYSIZE(tabNames); i++) {
            const ImVec2 p = ImGui::GetCursorScreenPos();
            const ImVec2 sz{ ImGui::GetContentRegionAvail().x, 30.0f };
            const bool selected = currentTab == i;
            const bool hovered = ImGui::IsMouseHoveringRect(p, ImVec2{ p.x + sz.x, p.y + sz.y });

            if (ImGui::InvisibleButton(tabNames[i], sz))
                currentTab = i;

            const float textY = p.y + (sz.y - lineH) * 0.5f;
            if (selected) {
                dl->AddRectFilled(p, ImVec2{ p.x + sz.x, p.y + sz.y }, IM_COL32(92, 68, 210, 235), 6.0f);
                dl->AddRect(p, ImVec2{ p.x + sz.x, p.y + sz.y }, IM_COL32(150, 130, 255, 140), 6.0f);
                dl->AddCircleFilled(ImVec2{ p.x + 9.0f, p.y + sz.y * 0.5f }, 2.5f, whiteU32, 12);
                dl->AddText(ImVec2{ p.x + 17.0f, textY }, whiteU32, tabNames[i]);
            } else if (hovered) {
                dl->AddRectFilled(p, ImVec2{ p.x + sz.x, p.y + sz.y }, IM_COL32(255, 255, 255, 18), 6.0f);
                dl->AddText(ImVec2{ p.x + 17.0f, textY }, IM_COL32(235, 232, 250, 255), tabNames[i]);
            } else {
                dl->AddText(ImVec2{ p.x + 17.0f, textY }, IM_COL32(185, 180, 210, 220), tabNames[i]);
            }
        }
        ImGui::PopStyleVar();

        // footer
        ImGui::SetCursorPosY(ImGui::GetWindowHeight() - 44.0f);
        ImGui::Separator();
        ImGui::TextDisabled("osiris.hv v0.9.2 | %.0f fps", ImGui::GetIO().Framerate);
    }
    ImGui::EndChild();

    ImGui::SameLine();

    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4{ 0.072f, 0.065f, 0.105f, 0.86f });
    ImGui::BeginChild("##content", ImVec2{ 0.0f, 0.0f }, true);
    {
        // section header with accent bar
        const ImVec2 tp = ImGui::GetCursorScreenPos();
        ImGui::GetWindowDrawList()->AddRectFilled(ImVec2{ tp.x, tp.y + 1.0f }, ImVec2{ tp.x + 3.0f, tp.y + 16.0f }, accentU32, 2.0f);
        ImGui::Dummy(ImVec2{ 10.0f, 0.0f });
        ImGui::SameLine(0.0f, 0.0f);
        ImGui::TextColored(ImVec4{ 0.75f, 0.68f, 1.0f, 1.0f }, "%s", tabNames[currentTab]);
        ImGui::Separator();
        ImGui::Spacing();

        switch (currentTab) {
        case 0: renderAimbotWindow(config, true); break;
        case 1: config.getFeatures().antiAim.drawGUI(true); config.getFeatures().misc.drawFakeLagGUI(); break;
        case 2: renderTriggerbotWindow(config, true); config.getFeatures().misc.drawKnifebotGUI(); break;
        case 3: config.getFeatures().backtrack.drawGUI(true); break;
        case 4: config.getFeatures().glow.drawGUI(true); break;
        case 5: renderChamsWindow(config, true); break;
        case 6: StreamProofESP::drawGUI(config, true); break;
        case 7: config.getFeatures().visuals.drawGUI(true); break;
        case 8: config.getFeatures().misc.drawGUI(config.getFeatures().visuals, config.getFeatures().inventoryChanger, config.getFeatures().glow, true); break;
        case 9: config.getFeatures().inventoryChanger.drawGUI(memory, true); break;
        case 10: config.getFeatures().sound.drawGUI(true); break;
        case 11: renderStyleWindow(config, true); break;
        case 12: renderConfigWindow(interfaces, memory, config, true); break;
        }
    }
    ImGui::EndChild();

    ImGui::PopStyleColor(2);
    ImGui::End();
}
