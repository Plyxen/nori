#include <algorithm>
#include "Brand.h"
#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <filesystem>
#include <fstream>
#include <optional>
#include <utility>
#include <ctime>
#include <iomanip>
#include <mutex>
#include <numbers>
#include <numeric>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include <windows.h>
#pragma comment(lib, "advapi32") // RegGetValueA

#include <imgui/imgui.h>
#define IMGUI_DEFINE_MATH_OPERATORS
#include <imgui/imgui_internal.h>
#include <imgui/imgui_stdlib.h>

#include "HeadCover.h"
#include "SettingOverride.h"
#include "Autobuy.h"
#include "AutoNade.h"
#include "ChatFilter.h"
#include "CheatRevealer.h"
#include "ClanTag.h"
#include "../Config.h"
#include "../ConfigStructs.h"
#include "../InputUtil.h"
#include "../Memory.h"
#include "../ProtobufReader.h"

#include "EnginePrediction.h"
#include "GrenadeMath.h"
#include "EnemyUpdates.h"
#include "FakeLag.h"
#include "LagWatch.h"
#include "HiddenSide.h"
#include "HeldShots.h"
#include "IncomingShots.h"
#include "PlayerProfilesFile.h"
#include "ResolverLogic.h"
#include "ServerBody.h"
#include "ShotReplay.h"
#include "ShotTracker.h"
#include "AntiAim.h"
#include "Features.h"
#include "Misc.h"
#include "../RiceTheme.h"
#include "../Version.h"
#include "../WeaponConfigNames.h"

#include <Platform/Macros/IsPlatform.h>
#if IS_WIN32()
#include <Platform/Windows/UserDocumentsFolderPath.h>
#endif

#include <CSGO/PODs/ConVar.h>
#include <CSGO/Constants/ClassId.h>
#include <CSGO/Client.h>
#include <CSGO/ClientClass.h>
#include <CSGO/ClientMode.h>
#include <CSGO/ConVar.h>
#include <CSGO/Cvar.h>
#include <CSGO/Engine.h>
#include <CSGO/EngineTrace.h>
#include <CSGO/Entity.h>
#include <CSGO/EntityList.h>
#include <CSGO/Constants/ConVarNames.h>
#include <CSGO/Constants/FrameStage.h>
#include <CSGO/Constants/GameEventNames.h>
#include <CSGO/Constants/UserMessages.h>
#include <CSGO/GameEvent.h>
#include <CSGO/GlobalVars.h>
#include <CSGO/ItemSchema.h>
#include <CSGO/Localize.h>
#include <CSGO/LocalPlayer.h>
#include <CSGO/NetworkChannel.h>
#include <CSGO/Panorama.h>
#include <CSGO/PlayerResource.h>
#include <CSGO/UserCmd.h>
#include <CSGO/UtlVector.h>
#include <CSGO/Vector.h>
#include <CSGO/WeaponData.h>
#include <CSGO/WeaponId.h>
#include <CSGO/WeaponSystem.h>
#include <CSGO/PODs/RenderableInfo.h>

#include "../GUI.h"
#include "WorldFilter.h"
#include "../Helpers.h"
#include "../Hooks.h"
#include "../GameData.h"
#include "../GlobalContext.h"

#include "../imguiCustom.h"
#include <Interfaces/ClientInterfaces.h>
#include <RetSpoof/FunctionInvoker.h>

#include <Utils/StringBuilder.h>

struct PreserveKillfeed {
    bool enabled = false;
    bool onlyHeadshots = false;
};

struct OffscreenEnemies : ColorToggle {
    OffscreenEnemies() : ColorToggle{ theme::red } {}
    HealthBar healthBar;
};

struct PurchaseList {
    bool enabled = false;
    bool onlyDuringFreezeTime = false;
    bool showPrices = false;
    bool noTitleBar = false;

    enum Mode {
        Details = 0,
        Summary
    };
    int mode = Details;
};

struct MiscConfig {
    MiscConfig() { clanTag[0] = '\0'; }

    KeyBind menuKey{ KeyBind::INSERT };
    bool antiAfkKick{ false };
    bool autoStrafe{ false };
    bool bunnyHop{ false };
    bool customClanTag{ false };
    bool clocktag{ false };
    int clanTagAnimation{ 0 }; // clan_tag::Animation
    float clanTagSpeed{ 0.4f }; // seconds per step
    std::string clanTagFrames;
    bool fastDuck{ false };
    bool moonwalk{ false };
    bool edgejump{ false };
    bool slowwalk{ false };
    bool autoPistol{ false };
    bool autoReload{ false };
    bool autoAccept{ false };
    bool radarHack{ false };
    bool revealRanks{ false };
    bool revealMoney{ false };
    bool revealSuspect{ false };
    bool revealVotes{ false };
    bool fixAnimationLOD{ false };
    bool fixMovement{ false };
    bool recoilControl{ false };
    float recoilControlScale{ 100.0f };
    bool knifebot{ false };
    int knifebotMode{ 1 };
    float autoStrafeAngle{ 90.0f };
    bool autoStop{ false };
    bool earlyStop{ false };
    bool fakeLag{ false };
    int fakeLagMode{ 0 };
    int fakeLagLimit{ 6 };
    bool fakeCrouch{ false };
    KeyBind fakeCrouchKey;
    bool resolver{ false };
    bool eventLog{ true };
    bool disableModelOcclusion{ false };
    bool nameStealer{ false };
    bool hideSpamChat{ false };
    bool disablePanoramablur{ false };
    bool killMessage{ false };
    bool nadePredict{ false };
    bool superToss{ false };
    bool autoNade{ false };
    KeyBind autoNadeKey;
    bool autoNadeHe{ true };
    bool autoNadeFire{ true };
    int autoNadeMinDamage{ 30 };
    bool grenadeWarning{ false };
    bool fixTabletSignal{ false };
    bool fastPlant{ false };
    bool fastStop{ false };
    bool quickReload{ false };
    bool prepareRevolver{ false };
    bool oppositeHandKnife = false;
    PreserveKillfeed preserveKillfeed;
    char clanTag[16];
    KeyBind edgejumpkey;
    KeyBind slowwalkKey;
    bool autoPeek{ false };
    KeyBind autoPeekKey;
    bool backtrackPeek{ false };
    KeyBind backtrackPeekKey;
    ColorToggleThickness noscopeCrosshair;
    ColorToggleThickness recoilCrosshair;

    struct SpectatorList {
        bool enabled = false;
        bool noTitleBar = false;
        ImVec2 pos;
        ImVec2 size{ 200.0f, 200.0f };
    };

    SpectatorList spectatorList;
    bool cheatRevealer = false;
    bool cheatSignature = false;
    bool playerProfiles = false;
    ImVec2 playerProfilesPos{ 15.0f, 500.0f };
    struct Watermark {
        bool enabled = true;
        bool showName = true;
        bool showFps = true;
        bool showPing = true;
        bool showTime = true;
        bool showBinds = true;
        float opacity = 0.80f;
        Color4 accent;
        ImVec2 pos{ 14.0f, 14.0f };
        ImVec2 bindsPos{ 14.0f, 52.0f };
    };
    Watermark watermark;
    float aspectratio{ 0 };
    std::string killMessageString{ "Gotcha!" };
    int banColor{ 6 };
    std::string banText{ "Cheater has been permanently banned from official CS:GO servers." };
    ColorToggle3 bombTimer{ theme::text };
    KeyBind prepareRevolverKey;
    int hitSound{ 0 };
    int quickHealthshotKey{ 0 };
    float maxAngleDelta{ 255.0f };
    int killSound{ 0 };
    std::string customKillSound;
    std::string customHitSound;
    PurchaseList purchaseList;
    autobuy::Settings autobuy;

    struct Reportbot {
        bool enabled = false;
        bool textAbuse = false;
        bool griefing = false;
        bool wallhack = true;
        bool aimbot = true;
        bool other = true;
        int target = 0;
        int delay = 1;
        int rounds = 1;
    } reportbot;

    OffscreenEnemies offscreenEnemies;
} miscConfig;

static void appendShotLog(const std::string& text) noexcept;

static std::string gameVersion() noexcept
{
#if IS_WIN32()
    wchar_t path[MAX_PATH]{ };
    if (const auto length = GetModuleFileNameW(nullptr, path, MAX_PATH); length == 0 || length >= MAX_PATH)
        return "?";
    std::wstring file{ path };
    file.resize(file.find_last_of(L"\\/") + 1);
    if (std::ifstream in{ (file + L"csgo\\steam.inf").c_str() }; in.good()) {
        constexpr std::string_view key = "PatchVersion=";
        for (std::string line; std::getline(in, line);) {
            if (line.starts_with(key)) {
                line.erase(0, key.size());
                while (!line.empty() && line.back() == '\r')
                    line.pop_back();
                return line;
            }
        }
    }
#endif
    return "?";
}

// The game is a 32-bit program: it closes itself when the 4 GB it can use are full, no matter how much memory the PC has.
[[nodiscard]] static int usedMemory() noexcept
{
#if IS_WIN32()
    MEMORYSTATUSEX status{ };
    status.dwLength = sizeof(status);
    if (GlobalMemoryStatusEx(&status))
        return static_cast<int>((status.ullTotalVirtual - status.ullAvailVirtual) >> 20);
#endif
    return 0;
}

static std::string windowsBuild() noexcept
{
#if IS_WIN32()
    char build[32]{ };
    DWORD size = sizeof(build);
    if (RegGetValueA(HKEY_LOCAL_MACHINE, "SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", "CurrentBuildNumber", RRF_RT_REG_SZ, nullptr, build, &size) == ERROR_SUCCESS)
        return build;
#endif
    return "?";
}

Misc::Misc(const ClientInterfaces& clientInterfaces, const EngineInterfaces& engineInterfaces, const OtherInterfaces& otherInterfaces, const Memory& memory, const ClientPatternFinder& clientPatternFinder, const EnginePatternFinder& enginePatternFinder)
    : clientInterfaces{ clientInterfaces }
    , engineInterfaces{ engineInterfaces }
    , interfaces{ otherInterfaces }
    , memory{ memory }
    , setClanTag{ retSpoofGadgets->engine, enginePatternFinder.sendClanTag() }
    , submitReport{ retSpoofGadgets->client, clientPatternFinder.submitReport() }
    , demoOrHLTV{ clientPatternFinder.demoOrHLTV() }
    , insertIntoTree{ clientPatternFinder.insertIntoTree() }
    , demoFileEndReached{ clientPatternFinder.demoFileEndReached() }
{ 
    money = clientPatternFinder.money();
    appendShotLog("----------------------------------------");
    appendShotLog(std::string{ brand::name } + " " + noriVersion + " loaded, built " __DATE__ " " __TIME__ ", CS:GO " + gameVersion() + ", Windows build " + windowsBuild() + ", game uses " + std::to_string(usedMemory()) + " of 4096 MB");
}

bool Misc::isRadarHackOn() noexcept
{
    return miscConfig.radarHack;
}

bool Misc::isMenuKeyPressed() noexcept
{
    if (!miscConfig.menuKey.isSet())
        miscConfig.menuKey = KeyBind{ KeyBind::INSERT }; // without a key the menu could never be opened again
    return miscConfig.menuKey.isPressed();
}

float Misc::maxAngleDelta() noexcept
{
    return miscConfig.maxAngleDelta;
}

float Misc::aspectRatio() noexcept
{
    return miscConfig.aspectratio;
}

void Misc::edgejump(csgo::UserCmd* cmd) noexcept
{
    if (!miscConfig.edgejump || !miscConfig.edgejumpkey.isDown())
        return;

    if (!localPlayer || !localPlayer.get().isAlive())
        return;

    if (const auto mt = localPlayer.get().moveType(); mt == MoveType::LADDER || mt == MoveType::NOCLIP)
        return;

    if ((EnginePrediction::getFlags() & 1) && !localPlayer.get().isOnGround())
        cmd->buttons |= csgo::UserCmd::IN_JUMP;
}

static bool revolverCocking = false;

bool Misc::isCockingRevolver() const noexcept
{
    return revolverCocking;
}

namespace {
    struct AutoPeek {
        bool active = false;    // the key is held
        bool returning = false; // a shot was fired, on the way back
        csgo::Vector start{ };
        csgo::Vector last{ }; // where we were a command ago
        head_cover::PeekWay way;
    } autoPeekState;
}

static void updatePeekWay(const std::optional<csgo::Vector>& backtrackSpot, const csgo::Vector& velocity, float time) noexcept
{
    // where we are tells it on the way out and on the way back
    auto way = autoPeekState.last - autoPeekState.start;
    const bool sure = way.length2D() >= 4.0f;
    if (!sure) {
        if (autoPeekState.returning)
            return;
        way = backtrackSpot ? *backtrackSpot - autoPeekState.start : velocity;
        if (way.length2D() < (backtrackSpot ? 1.0f : 20.0f))
            return;
    }
    const float length = way.length2D();
    autoPeekState.way.add(way.x / length, way.y / length, sure, time);
}

bool Misc::backtrackPeekHeld() const noexcept
{
    return miscConfig.backtrackPeek && miscConfig.backtrackPeekKey.isSet() && miscConfig.backtrackPeekKey.isDown();
}

// Are we out of cover for a shot, or on the way?
bool Misc::autoPeeking() const noexcept
{
    return autoPeekState.active;
}

std::optional<csgo::Vector> Misc::backtrackPeekStart() const noexcept
{
    if (!backtrackPeekHeld() || !autoPeekState.active || autoPeekState.returning)
        return { };
    return autoPeekState.start;
}

void Misc::autoPeek(csgo::UserCmd* cmd, float viewYaw, const std::optional<csgo::Vector>& backtrackSpot, bool aiming) noexcept
{
    const bool normalPeek = miscConfig.autoPeek && miscConfig.autoPeekKey.isSet() && miscConfig.autoPeekKey.isDown();
    static int commandsHeld = 0; // in the air too, where no peek starts
    if ((!normalPeek && !backtrackPeekHeld()) || !localPlayer || !localPlayer.get().isAlive()) {
        autoPeekState = { };
        commandsHeld = 0;
        return;
    }

    // The key may be the one for the voice chat as well. Its messages go out together with the commands fake lag holds back,
    // and the server throws some of those packets away and moves us back. See fake_lag::mostWhileTalking The game runs its own command for the key a little later than this.
    if (const int command = commandsHeld++; command < 4 || command % 32 == 0)
        engineInterfaces.getEngine().clientCmdUnrestricted("-voicerecord");

    const auto player = localPlayer.get();
    if (autoPeekState.active && (autoPeekState.last - player.getAbsOrigin()).length2D() > 100.0f)
        autoPeekState = { }; // a new round put us somewhere else
    if (!autoPeekState.active) {
        if (!player.isOnGround())
            return;
        autoPeekState = { true, false, player.getAbsOrigin() };
    }
    autoPeekState.last = player.getAbsOrigin();

    const auto weapon = csgo::Entity::from(retSpoofGadgets->client, player.getActiveWeapon());
    const float now = memory.globalVars->serverTime();
    updatePeekWay(backtrackSpot, player.velocity(), now);
    const bool canFire = weapon.getPOD() != nullptr && weapon.isGun() && weapon.clip() && weapon.nextPrimaryAttack() <= now && player.nextAttack() <= now;
    const bool wantsToMove = cmd->buttons & (csgo::UserCmd::IN_FORWARD | csgo::UserCmd::IN_BACK | csgo::UserCmd::IN_MOVELEFT | csgo::UserCmd::IN_MOVERIGHT);

    const bool stepOut = !autoPeekState.returning && !wantsToMove && backtrackPeekHeld() && backtrackSpot.has_value();
    const bool stayToShoot = !autoPeekState.returning && backtrackPeekHeld() && aiming; // auto stop has the movement
    if (autoPeekState.returning || (!wantsToMove && !stayToShoot)) {
        const auto way = (stepOut ? *backtrackSpot : autoPeekState.start) - player.getAbsOrigin();
        const float distance = way.length2D();
        if (distance >= (stepOut ? 1.0f : 4.0f)) {
            // full speed, and push against it just in time to not run past the place
            const auto velocity = player.velocity();
            const float speedThere = (velocity.x * way.x + velocity.y * way.y) / distance;
            const float tick = memory.globalVars->intervalPerTick;
            const bool brake = speedThere > 0.0f && bullet_math::braking(speedThere, 0.0f, tick).distance + speedThere * tick >= distance;
            const float angle = Helpers::deg2rad(viewYaw) - std::atan2(way.y, way.x);
            const float push = brake ? -(std::min)(450.0f, speedThere) : 450.0f;
            cmd->forwardmove = std::cos(angle) * push;
            cmd->sidemove = std::sin(angle) * push;
            cmd->buttons &= ~(csgo::UserCmd::IN_JUMP | csgo::UserCmd::IN_SPEED);
        } else if (autoPeekState.returning) {
            // no use to walk out again before the weapon is ready
            cmd->forwardmove = 0.0f;
            cmd->sidemove = 0.0f;
            autoPeekState.returning = !canFire;
        }
    }

    if (!autoPeekState.returning && canFire && !revolverCocking && (cmd->buttons & csgo::UserCmd::IN_ATTACK))
        autoPeekState.returning = true;
}

std::optional<csgo::Vector> Misc::peekWay() const noexcept
{
    if (!autoPeekState.active || !localPlayer || !localPlayer.get().isAlive())
        return std::nullopt;
    return csgo::Vector{ autoPeekState.way.x, autoPeekState.way.y, 0.0f };
}

void Misc::drawAutoPeek(ImDrawList* drawList) noexcept
{
    if (!autoPeekState.active || !localPlayer || !localPlayer.get().isAlive() || !engineInterfaces.getEngine().isInGame())
        return;

    constexpr int pointCount = 24;
    std::array<ImVec2, pointCount> points;
    for (int i = 0; i < pointCount; ++i) {
        const auto offset = csgo::Vector::fromAngle({ 0.0f, 360.0f * i / pointCount, 0.0f }) * 14.0f;
        if (!Helpers::worldToScreen(autoPeekState.start + offset, points[i]))
            return;
    }
    drawList->AddConvexPolyFilled(points.data(), pointCount, autoPeekState.returning ? IM_COL32(255, 255, 255, 110) : IM_COL32(255, 255, 255, 45));
    drawList->AddPolyline(points.data(), pointCount, IM_COL32(255, 255, 255, 200), ImDrawFlags_Closed, 1.5f);
}

bool Misc::crouchesInGame(const KeyBind& key) const noexcept
{
    const int buttonCode = key == KeyBind::LSHIFT ? 79 : key == KeyBind::LALT ? 81 : key == KeyBind::LCTRL ? 83 : 0; // the game's numbers
    if (!buttonCode)
        return false;
    const char* const binding = engineInterfaces.getEngine().bindingForKey(buttonCode);
    return binding && std::string_view{ binding } == "+duck";
}

void Misc::slowwalk(csgo::UserCmd* cmd) noexcept
{
    if (!miscConfig.slowwalk || !miscConfig.slowwalkKey.isDown())
        return;

    if (!localPlayer || !localPlayer.get().isAlive() || !localPlayer.get().isOnGround()) // it would ruin air strafing
        return;

    const auto activeWeapon = csgo::Entity::from(retSpoofGadgets->client, localPlayer.get().getActiveWeapon());
    if (activeWeapon.getPOD() == nullptr)
        return;

    const auto weaponData = activeWeapon.getWeaponData();
    if (!weaponData)
        return;

    // The key may also crouch in the game, Ctrl does if nobody changed it. Walk upright with it, standing still it crouches as usual.
    if ((cmd->forwardmove || cmd->sidemove) && !fakeCrouching() && crouchesInGame(miscConfig.slowwalkKey))
        cmd->buttons &= ~csgo::UserCmd::IN_DUCK;

    const float maxSpeed = (localPlayer.get().isScoped() ? weaponData->maxSpeedAlt : weaponData->maxSpeed) / 3;

    if (cmd->forwardmove && cmd->sidemove) {
        const float maxSpeedRoot = maxSpeed * static_cast<float>(M_SQRT1_2);
        cmd->forwardmove = cmd->forwardmove < 0.0f ? -maxSpeedRoot : maxSpeedRoot;
        cmd->sidemove = cmd->sidemove < 0.0f ? -maxSpeedRoot : maxSpeedRoot;
    } else if (cmd->forwardmove) {
        cmd->forwardmove = cmd->forwardmove < 0.0f ? -maxSpeed : maxSpeed;
    } else if (cmd->sidemove) {
        cmd->sidemove = cmd->sidemove < 0.0f ? -maxSpeed : maxSpeed;
    }
}

void Misc::updateClanTag(bool unhooking) noexcept
{
    if (unhook && !unhooking)
        return;

    static std::string shown;
    static auto lastTime = 0.0f;
    const auto now = memory.globalVars->realtime;

    std::string tag;
    if (unhooking) {
    } else if (miscConfig.clocktag) {
        const auto time = std::time(nullptr);
        const auto localTime = std::localtime(&time);
        char s[11];
        s[0] = '\0';
        snprintf(s, sizeof(s), "[%02d:%02d:%02d]", localTime->tm_hour, localTime->tm_min, localTime->tm_sec);
        tag = s;
    } else if (miscConfig.customClanTag) {
        tag = clan_tag::frame(clan_tag::Animation{ miscConfig.clanTagAnimation }, miscConfig.clanTag, miscConfig.clanTagFrames, static_cast<unsigned>(now / miscConfig.clanTagSpeed));
    }

    static clan_tag::ServerCheck serverCheck;
    if (!unhooking && !tag.empty() && localPlayer && *memory.playerResource) {
        const int index = localPlayer.get().getNetworkable().index();
        if (index >= 1 && index <= 64) {
            const auto& bytes = (*memory.playerResource)->clanTags()[index];
            const std::string onServer(bytes, std::find(std::begin(bytes), std::end(bytes), '\0'));
            static clan_tag::Spelling spelling;
            tag = spelling.fix(std::move(tag), onServer);
            if (miscConfig.eventLog && serverCheck.update(onServer, tag, now))
                appendShotLog(serverCheck.isStuck() ? "Clan tag: the server doesn't take changes any more, everybody sees \"" + onServer + "\". Joining again may help" : "Clan tag: the server takes changes again");
        }
    }

    // Send it when it changes, and once in a while because a new server doesn't know it yet
    if (tag == shown && (tag.empty() || std::abs(now - lastTime) < 2.0f))
        return;
    shown = tag;
    lastTime = now;
    setClanTag(tag.c_str(), tag.c_str());
}

// The lists on the HUD look like the keybinds. The name of the window stays, its place is saved under it.
static void beginHudWindow(const char* name, const char* title, ImGuiWindowFlags flags = 0) noexcept
{
    flags |= ImGuiWindowFlags_NoTitleBar;
    if (!gui->isOpen())
        flags |= ImGuiWindowFlags_NoInputs;

    ImGui::SetNextWindowBgAlpha(std::clamp(miscConfig.watermark.opacity, 0.0f, 1.0f));
    ImGui::Begin(name, nullptr, flags);
    if (title)
        rice::hudTitle(title);
}

void Misc::spectatorList() noexcept
{
    if (!miscConfig.spectatorList.enabled)
        return;

    GameData::Lock lock;

    const auto& observers = GameData::observers();

    if (std::ranges::none_of(observers, [](const auto& obs) { return obs.targetIsLocalPlayer; }) && !gui->isOpen())
        return;

    if (miscConfig.spectatorList.pos != ImVec2{}) {
        ImGui::SetNextWindowPos(miscConfig.spectatorList.pos);
        miscConfig.spectatorList.pos = {};
    }

    if (miscConfig.spectatorList.size != ImVec2{}) {
        ImGui::SetNextWindowSize(ImClamp(miscConfig.spectatorList.size, {}, ImGui::GetIO().DisplaySize));
        miscConfig.spectatorList.size = {};
    }

    beginHudWindow("Spectator list", miscConfig.spectatorList.noTitleBar ? nullptr : "spectators");

    for (const auto& observer : observers) {
        if (!observer.targetIsLocalPlayer)
            continue;

        if (const auto it = std::ranges::find(GameData::players(), observer.playerHandle, &PlayerData::handle); it != GameData::players().cend()) {
            if (const auto texture = it->getAvatarTexture()) {
                const auto textSize = ImGui::CalcTextSize(it->name.c_str());
                ImGui::Image(texture, ImVec2(textSize.y, textSize.y), ImVec2(0, 0), ImVec2(1, 1), ImVec4(1, 1, 1, 1), ImVec4(1, 1, 1, 0.3f));
                ImGui::SameLine();
                ImGui::TextWrapped("%s", it->name.c_str());
            }
        }
    }

    ImGui::End();
}

void Misc::voiceMessage(const csgo::VoiceData& message) noexcept
{
    if (!miscConfig.cheatRevealer)
        return;

    const int index = message.client + 1;
    csgo::PlayerInfo info;
    if (!engineInterfaces.getEngine().getPlayerInfo(index, info))
        return;

    cheat_revealer::VoiceMessage fields;
    fields.xuid = message.xuid;
    fields.format = message.format;
    fields.sequenceBytes = message.sequenceBytes;
    fields.sectionNumber = message.sectionNumber;
    fields.uncompressedSampleOffset = message.uncompressedSampleOffset;
    fields.fieldsSet = message.fieldsSet;
    fields.hasSound = (message.fieldsSet & 0x10) && message.sound && !message.sound->empty();

    auto cheat = cheat_revealer::identify(fields, index, info.xuidLow);
    if (!cheat && !fields.hasSound && !(localPlayer && localPlayer.get().getNetworkable().index() == index))
        cheat = unknownVoiceMessage(index, info, fields);

    GameData::Lock lock;
    cheat_revealer::players.seen(index, info.userId, cheat, memory.globalVars->realtime);
}

// Returns false if the game has no HUD at the moment.
// Only for the main thread: the game crashes when two threads run scripts at the same time.
bool Misc::runHudScript([[maybe_unused]] const std::string& script) noexcept
{
#if IS_WIN32()
    const auto deathNotice = std::uintptr_t(memory.findHudElement(memory.hud, "CCSGO_HudDeathNotice"));
    if (!deathNotice)
        return false;
    const auto panel = *reinterpret_cast<csgo::UIPanelPOD**>(*reinterpret_cast<std::uintptr_t*>(deathNotice - 20 + 88) + sizeof(std::uintptr_t));
    if (!panel)
        return false;
    csgo::UIEngine::from(retSpoofGadgets->client, interfaces.getPanoramaUIEngine().accessUIEngine()).runScript(panel, script.c_str(), "panorama/layout/hud/hud.xml", 8, 10);
    return true;
#else
    return false;
#endif
}

// Adds the names of the cheats to the rows of the game's own scoreboard. cheats is a JS object: player index -> cheat
void Misc::updateScoreboard(const std::string& cheats) noexcept
{
    runHudScript("(function(){try{var cheats=" + cheats + R"(;
        var root = $.GetContextPanel();
        while (root.GetParent()) root = root.GetParent();
        for (var i = 1; i <= 64; ++i) {
            var xuid = GameStateAPI.GetPlayerXuidStringFromEntIndex(i);
            var row = xuid && xuid !== '0' ? root.FindChildTraverse('player-' + xuid) : null;
            var name = row ? row.FindChildTraverse('name') : null;
            if (!name) continue;
            var label = row.FindChildTraverse('nori-cheat');
            if (!cheats[i]) { if (label) label.DeleteAsync(0); continue; }
            if (!label) {
                label = $.CreatePanel('Label', name.GetParent(), 'nori-cheat');
                label.style.color = '#e0a5b8';
                label.style.fontSize = '14px';
                label.style.width = 'fit-children';
                label.style.marginRight = '6px';
                label.style.verticalAlign = 'center';
            }
            label.text = cheats[i];
        }
    } catch (e) {}})();)");
}

static std::string cheatsInScoreboardNow = "{}";
static std::atomic<bool> scoreboardOpen = false;

void Misc::cheatsInScoreboard(const csgo::UserCmd* cmd) noexcept
{
    if (unhook)
        return;

    scoreboardOpen = (cmd->buttons & csgo::UserCmd::IN_SCORE) != 0;
    static float nextUpdate = 0.0f;
    const auto time = memory.globalVars->realtime;
    if (time < nextUpdate && nextUpdate - time < 1.0f)
        return;
    nextUpdate = time + 0.5f;

    std::string cheats = "{";
    if (miscConfig.cheatRevealer) {
        const auto& engine = engineInterfaces.getEngine();
        GameData::Lock lock;
        for (int i = 1; i <= memory.globalVars->maxClients; ++i) {
            if (csgo::PlayerInfo info; engine.getPlayerInfo(i, info)) {
                if (const auto cheat = cheat_revealer::players.cheatOf(i, info.userId))
                    cheats += std::to_string(i) + ":'" + cheat + "',";
            }
        }
    }
    cheats += '}';

    // the game makes new rows when somebody changes the team, so look again while the scoreboard is open
    if (cheats == cheatsInScoreboardNow && (cheats == "{}" || !(cmd->buttons & csgo::UserCmd::IN_SCORE)))
        return;
    cheatsInScoreboardNow = cheats;
    updateScoreboard(cheats);
}

void Misc::removeCheatsFromScoreboard() noexcept
{
    if (cheatsInScoreboardNow != "{}" && engineInterfaces.getEngine().isInGame())
        updateScoreboard("{}");
    cheatsInScoreboardNow = "{}";
}

void Misc::sendCheatSignature() noexcept
{
#if IS_WIN32()
    static float nextTime = 0.0f;
    const auto time = memory.globalVars->realtime;
    if (!miscConfig.cheatSignature || (time < nextTime && nextTime - time < 6.0f))
        return;
    nextTime = time + 5.0f;

    const auto channel = engineInterfaces.getEngine().getNetworkChannel();
    if (!channel)
        return;

    // the fields: no sound, but everything else
    csgo::ClientVoiceMessage message;
    memory.createVoiceMessage(&message);
    message.xuid = cheat_revealer::noriXuid;
    message.format = 0;
    message.sequenceBytes = 1;
    message.sectionNumber = 1;
    message.uncompressedSampleOffset = 1;
    message.fieldsSet |= 0x3E;
    csgo::NetworkChannel::from(retSpoofGadgets->engine, channel).sendNetMessage(&message);
    memory.destroyVoiceMessage(&message);
#endif
}

static void drawCrosshair(ImDrawList* drawList, const ImVec2& pos, ImU32 color) noexcept
{
    // dot
    drawList->AddRectFilled(pos - ImVec2{ 1, 1 }, pos + ImVec2{ 2, 2 }, color & IM_COL32_A_MASK);
    drawList->AddRectFilled(pos, pos + ImVec2{ 1, 1 }, color);

    // left
    drawList->AddRectFilled(ImVec2{ pos.x - 11, pos.y - 1 }, ImVec2{ pos.x - 3, pos.y + 2 }, color & IM_COL32_A_MASK);
    drawList->AddRectFilled(ImVec2{ pos.x - 10, pos.y }, ImVec2{ pos.x - 4, pos.y + 1 }, color);

    // right
    drawList->AddRectFilled(ImVec2{ pos.x + 4, pos.y - 1 }, ImVec2{ pos.x + 12, pos.y + 2 }, color & IM_COL32_A_MASK);
    drawList->AddRectFilled(ImVec2{ pos.x + 5, pos.y }, ImVec2{ pos.x + 11, pos.y + 1 }, color);

    // top (left with swapped x/y offsets)
    drawList->AddRectFilled(ImVec2{ pos.x - 1, pos.y - 11 }, ImVec2{ pos.x + 2, pos.y - 3 }, color & IM_COL32_A_MASK);
    drawList->AddRectFilled(ImVec2{ pos.x, pos.y - 10 }, ImVec2{ pos.x + 1, pos.y - 4 }, color);

    // bottom (right with swapped x/y offsets)
    drawList->AddRectFilled(ImVec2{ pos.x - 1, pos.y + 4 }, ImVec2{ pos.x + 2, pos.y + 12 }, color & IM_COL32_A_MASK);
    drawList->AddRectFilled(ImVec2{ pos.x, pos.y + 5 }, ImVec2{ pos.x + 1, pos.y + 11 }, color);
}

void Misc::noscopeCrosshair(ImDrawList* drawList) noexcept
{
    if (!miscConfig.noscopeCrosshair.asColorToggle().enabled)
        return;

    {
        GameData::Lock lock;
        if (const auto& local = GameData::local(); !local.exists || !local.alive || !local.noScope)
            return;
    }

    drawCrosshair(drawList, ImGui::GetIO().DisplaySize / 2, Helpers::calculateColor(memory.globalVars->realtime, miscConfig.noscopeCrosshair.asColorToggle().asColor4()));
}

void Misc::recoilCrosshair(ImDrawList* drawList) noexcept
{
    if (!miscConfig.recoilCrosshair.asColorToggle().enabled)
        return;

    GameData::Lock lock;
    const auto& localPlayerData = GameData::local();

    if (!localPlayerData.exists || !localPlayerData.alive)
        return;

    if (!localPlayerData.shooting)
        return;

    if (ImVec2 pos; Helpers::worldToScreenPixelAligned(localPlayerData.aimPunch, pos))
        drawCrosshair(drawList, pos, Helpers::calculateColor(memory.globalVars->realtime, miscConfig.recoilCrosshair.asColorToggle().asColor4()));
}

void Misc::watermark(const Config& config) noexcept
{
    auto& hud = miscConfig.watermark;
    if (!hud.enabled)
        return;


    const ImU32 accent = ImGui::ColorConvertFloat4ToU32(ImVec4{ hud.accent.color[0], hud.accent.color[1], hud.accent.color[2], 1.0f });
    const int panelAlpha = static_cast<int>(std::clamp(hud.opacity, 0.0f, 1.0f) * 255.0f);

    static float frameRate{ 1.0f };
    frameRate = 0.9f * frameRate + 0.1f * memory.globalVars->absoluteFrameTime;

    std::vector<std::string> segments;
    const auto addSegment = [&segments](std::string text) noexcept {
        if (!text.empty())
            segments.push_back(std::move(text));
    };

    if (hud.showName && localPlayer) {
        csgo::PlayerInfo playerInfo;
        if (engineInterfaces.getEngine().getPlayerInfo(localPlayer.get().getNetworkable().index(), playerInfo))
            addSegment(playerInfo.name);
    }

    if (hud.showFps)
        addSegment(std::to_string(frameRate > 0.0f ? static_cast<int>(1.0f / frameRate) : 0) + " fps");

    if (hud.showPing)
        addSegment(std::to_string(GameData::getNetOutgoingLatency()) + " ms");

    if (hud.showTime) {
        const std::time_t now = std::time(nullptr);
        std::tm tm{};
        localtime_s(&tm, &now);
        char buffer[16];
        std::snprintf(buffer, sizeof(buffer), "%02d:%02d:%02d", tm.tm_hour, tm.tm_min, tm.tm_sec);
        addSegment(buffer);
    }

    const ImVec2 barSize = rice::statusBarSize(segments);

    ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_AlwaysAutoResize
        | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNav;
    if (!gui->isOpen())
        flags |= ImGuiWindowFlags_NoInputs;

    static ImVec2 lastBarPos{ -1.0f, -1.0f };
    if (hud.pos.x != lastBarPos.x || hud.pos.y != lastBarPos.y)
        ImGui::SetNextWindowPos(hud.pos, ImGuiCond_Always);

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{ 0.0f, 0.0f });
    ImGui::Begin("##osiris_hud_bar", nullptr, flags);
    ImGui::PopStyleVar();

    const ImVec2 winPos = ImGui::GetWindowPos();
    ImGui::Dummy(barSize);
    hud.pos = winPos;
    lastBarPos = winPos;

    rice::drawStatusBar(ImGui::GetWindowDrawList(), winPos, segments, accent, panelAlpha);

    ImGui::End();

    // ---------------- keybinds list ----------------
    if (!hud.showBinds)
        return;

    std::vector<rice::KeyRow> rows;

    const auto anyEnabled = [](const auto& entries) noexcept {
        return std::any_of(entries.begin(), entries.end(), [](const auto& entry) { return entry.enabled; });
    };
    const auto anyMapEnabled = [](const auto& entries) noexcept {
        return std::any_of(entries.begin(), entries.end(), [](const auto& entry) { return entry.second.enabled; });
    };

    if (anyEnabled(config.aimbot))
        rows.push_back({ "Aimbot", config.aimbotOnKey && config.aimbotKey.isSet() ? config.aimbotKey.toString() : "ON" });

    if (anyEnabled(config.triggerbot))
        rows.push_back({ "Triggerbot", config.triggerbotHoldKey.isSet() ? config.triggerbotHoldKey.toString() : "ON" });

    if (config.getFeatures().backtrack.isEnabled())
        rows.push_back({ "Backtrack", "ON" });

    if (config.getFeatures().antiAim.isEnabled())
        rows.push_back({ config.getFeatures().antiAim.isSpinbot() ? "Spinbot" : "Anti-aim", "ON" });

    if (anyMapEnabled(config.streamProofESP.enemies) || anyMapEnabled(config.streamProofESP.allies)) {
        std::string key{ "ON" };
        if (config.streamProofESP.toggleKey.isSet())
            key = config.streamProofESP.toggleKey.toString();
        else if (config.streamProofESP.holdKey.isSet())
            key = config.streamProofESP.holdKey.toString();
        rows.push_back({ "ESP", key });
    }

    if (miscConfig.edgejump)
        rows.push_back({ "Edge Jump", miscConfig.edgejumpkey.isSet() ? miscConfig.edgejumpkey.toString() : "ON" });

    if (miscConfig.slowwalk)
        rows.push_back({ "Slow Walk", miscConfig.slowwalkKey.isSet() ? miscConfig.slowwalkKey.toString() : "ON" });

    if (miscConfig.autoNade && miscConfig.autoNadeKey.isSet())
        rows.push_back({ "Auto Nade", miscConfig.autoNadeKey.toString() });

    if (miscConfig.autoPeek && miscConfig.autoPeekKey.isSet())
        rows.push_back({ "Auto Peek", miscConfig.autoPeekKey.toString() });

    if (miscConfig.backtrackPeek && miscConfig.backtrackPeekKey.isSet())
        rows.push_back({ "Backtrack Peek", miscConfig.backtrackPeekKey.toString() });

    if (config.damageOverrideKey.isSet() && std::any_of(config.aimbot.begin(), config.aimbot.end(), [](const auto& entry) { return entry.enabled && entry.damageOverride > 0; }))
        rows.push_back({ "Damage override", config.damageOverrideKey.isDown() ? "ON" : config.damageOverrideKey.toString() });

    if (config.bodyAimKey.isSet())
        rows.push_back({ "Body aim", config.bodyAimKey.isDown() ? "ON" : config.bodyAimKey.toString() });

    if (rows.empty())
        return;

    const ImVec2 bindsSize = rice::keybindsSize(rows);

    static ImVec2 lastBindsPos{ -1.0f, -1.0f };
    if (hud.bindsPos.x != lastBindsPos.x || hud.bindsPos.y != lastBindsPos.y)
        ImGui::SetNextWindowPos(hud.bindsPos, ImGuiCond_Always);

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{ 0.0f, 0.0f });
    ImGui::Begin("##osiris_hud_binds", nullptr, flags);
    ImGui::PopStyleVar();

    const ImVec2 pos = ImGui::GetWindowPos();
    ImGui::Dummy(bindsSize);
    hud.bindsPos = pos;
    lastBindsPos = pos;

    rice::drawKeybinds(ImGui::GetWindowDrawList(), pos, rows, accent, panelAlpha);

    ImGui::End();
}

void Misc::prepareRevolver(csgo::UserCmd* cmd) noexcept
{
    auto timeToTicks = [this](float time) {  return static_cast<int>(0.5f + time / memory.globalVars->intervalPerTick); };
    constexpr float revolverPrepareTime{ 0.234375f };

    revolverCocking = false;
    static float readyTime;
    if (miscConfig.prepareRevolver && localPlayer && (!miscConfig.prepareRevolverKey.isSet() || miscConfig.prepareRevolverKey.isDown())) {
        const auto activeWeapon = csgo::Entity::from(retSpoofGadgets->client, localPlayer.get().getActiveWeapon());
        if (activeWeapon.getPOD() != nullptr && activeWeapon.itemDefinitionIndex() == WeaponId::Revolver) {
            if (!readyTime) readyTime = memory.globalVars->serverTime() + revolverPrepareTime;
            auto ticksToReady = timeToTicks(readyTime - memory.globalVars->serverTime() - csgo::NetworkChannel::from(retSpoofGadgets->client, engineInterfaces.getEngine().getNetworkChannel()).getLatency(0));
            if (ticksToReady > 0 && ticksToReady <= timeToTicks(revolverPrepareTime)) {
                revolverCocking = !(cmd->buttons & csgo::UserCmd::IN_ATTACK);
                cmd->buttons |= csgo::UserCmd::IN_ATTACK;
            } else
                readyTime = 0.0f;
        }
    }
}

void Misc::fastPlant(csgo::UserCmd* cmd) noexcept
{
    if (!miscConfig.fastPlant)
        return;

    if (static auto plantAnywhere = csgo::ConVar::from(retSpoofGadgets->client, interfaces.getCvar().findVar(csgo::mp_plant_c4_anywhere)); plantAnywhere.getInt())
        return;

    if (!localPlayer || !localPlayer.get().isAlive() || (localPlayer.get().inBombZone() && localPlayer.get().isOnGround()))
        return;

    if (const auto activeWeapon = csgo::Entity::from(retSpoofGadgets->client, localPlayer.get().getActiveWeapon()); activeWeapon.getPOD() == nullptr || activeWeapon.getNetworkable().getClientClass()->classId != ClassId::C4)
        return;

    cmd->buttons &= ~csgo::UserCmd::IN_ATTACK;

    constexpr auto doorRange = 200.0f;

    csgo::Trace trace;
    const auto startPos = localPlayer.get().getEyePosition();
    const auto endPos = startPos + csgo::Vector::fromAngle(cmd->viewangles) * doorRange;
    engineInterfaces.engineTrace().traceRay({ startPos, endPos }, 0x46004009, localPlayer.get().getPOD(), trace);

    const auto entity = csgo::Entity::from(retSpoofGadgets->client, trace.entity);
    if (entity.getPOD() == nullptr || entity.getNetworkable().getClientClass()->classId != ClassId::PropDoorRotating)
        cmd->buttons &= ~csgo::UserCmd::IN_USE;
}

void Misc::fastStop(csgo::UserCmd* cmd) noexcept
{
    if (!miscConfig.fastStop)
        return;

    if (!localPlayer || !localPlayer.get().isAlive())
        return;

    if (localPlayer.get().moveType() == MoveType::NOCLIP || localPlayer.get().moveType() == MoveType::LADDER || !localPlayer.get().isOnGround() || cmd->buttons & csgo::UserCmd::IN_JUMP)
        return;

    if (cmd->buttons & (csgo::UserCmd::IN_MOVELEFT | csgo::UserCmd::IN_MOVERIGHT | csgo::UserCmd::IN_FORWARD | csgo::UserCmd::IN_BACK))
        return;
    
    const auto velocity = localPlayer.get().velocity();
    const auto speed = velocity.length2D();
    if (speed < 15.0f)
        return;
    
    csgo::Vector direction = velocity.toAngle();
    direction.y = cmd->viewangles.y - direction.y;

    const auto negatedDirection = csgo::Vector::fromAngle(direction) * -speed;
    cmd->forwardmove = negatedDirection.x;
    cmd->sidemove = negatedDirection.y;
}

void Misc::drawBombTimer() noexcept
{
    if (!miscConfig.bombTimer.enabled)
        return;

    GameData::Lock lock;
    
    const auto& plantedC4 = GameData::plantedC4();
    if (plantedC4.blowTime == 0.0f && !gui->isOpen())
        return;

    ImGui::SetNextWindowBgAlpha(std::clamp(miscConfig.watermark.opacity, 0.0f, 1.0f));

    static float windowWidth = 200.0f;
    ImGui::SetNextWindowPos({ (ImGui::GetIO().DisplaySize.x - 200.0f) / 2.0f, 60.0f }, ImGuiCond_Once);
    ImGui::SetNextWindowSize({ windowWidth, 0 }, ImGuiCond_Once);

    if (!gui->isOpen())
        ImGui::SetNextWindowSize({ windowWidth, 0 });

    ImGui::SetNextWindowSizeConstraints({ 0, -1 }, { FLT_MAX, -1 });
    ImGui::Begin("Bomb Timer", nullptr, ImGuiWindowFlags_NoTitleBar | (gui->isOpen() ? 0 : ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoDecoration));

    rice::hudTitle(!plantedC4.bombsite ? "bomb on a" : "bomb on b");
    char timeLeft[32];
    std::snprintf(timeLeft, sizeof(timeLeft), "%.1f s", (std::max)(plantedC4.blowTime - memory.globalVars->currenttime, 0.0f));
    ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - ImGui::CalcTextSize(timeLeft).x);
    ImGui::TextUnformatted(timeLeft);

    ImGui::PushStyleColor(ImGuiCol_PlotHistogram, Helpers::calculateColor(memory.globalVars->realtime, miscConfig.bombTimer.asColor3()));
    ImGui::PushStyleColor(ImGuiCol_FrameBg, rice::hover);
    ImGui::progressBarFullWidth((plantedC4.blowTime - memory.globalVars->currenttime) / plantedC4.timerLength, 5.0f);

    if (plantedC4.defuserHandle != -1) {
        const bool canDefuse = plantedC4.blowTime >= plantedC4.defuseCountDown;

        if (plantedC4.defuserHandle == GameData::local().handle) {
            if (canDefuse) {
                ImGui::PushStyleColor(ImGuiCol_Text, rice::green);
                ImGui::textUnformattedCentered("you can defuse");
            } else {
                ImGui::PushStyleColor(ImGuiCol_Text, rice::red);
                ImGui::textUnformattedCentered("no time to defuse");
            }
            ImGui::PopStyleColor();
        } else if (const auto defusingPlayer = GameData::playerByHandle(plantedC4.defuserHandle)) {
            std::ostringstream ss; ss << defusingPlayer->name << " is defusing: " << std::fixed << std::showpoint << std::setprecision(1) << (std::max)(plantedC4.defuseCountDown - memory.globalVars->currenttime, 0.0f) << " s";
            ImGui::textUnformattedCentered(ss.str().c_str());

            ImGui::PushStyleColor(ImGuiCol_PlotHistogram, canDefuse ? rice::green : rice::red);
            ImGui::progressBarFullWidth((plantedC4.defuseCountDown - memory.globalVars->currenttime) / plantedC4.defuseLength, 5.0f);
            ImGui::PopStyleColor();
        }
    }

    windowWidth = ImGui::GetCurrentWindow()->SizeFull.x;

    ImGui::PopStyleColor(2);
    ImGui::End();
}

void Misc::stealNames() noexcept
{
    if (!miscConfig.nameStealer)
        return;

    if (!localPlayer)
        return;

    static std::vector<int> stolenIds;

    for (int i = 1; i <= memory.globalVars->maxClients; ++i) {
        const auto entityPtr = clientInterfaces.getEntityList().getEntity(i);
        const auto entity = csgo::Entity::from(retSpoofGadgets->client, entityPtr);

        if (entity.getPOD() == nullptr || entity.getPOD() == localPlayer.get().getPOD())
            continue;

        csgo::PlayerInfo playerInfo;
        if (!engineInterfaces.getEngine().getPlayerInfo(entity.getNetworkable().index(), playerInfo))
            continue;

        if (playerInfo.fakeplayer || std::ranges::find(stolenIds, playerInfo.userId) != stolenIds.cend())
            continue;

        if (changeName(false, (std::string{ playerInfo.name } +'\x1').c_str(), 1.0f))
            stolenIds.push_back(playerInfo.userId);

        return;
    }
    stolenIds.clear();
}

void Misc::disablePanoramablur() noexcept
{
    static const auto blur = interfaces.getCvar().findVar(csgo::panorama_disable_blur);
    static SettingOverride<int> setting;
    setting.update(csgo::ConVar::from(retSpoofGadgets->client, blur), miscConfig.disablePanoramablur && !unhook, 1);
}

void Misc::quickReload(csgo::UserCmd* cmd) noexcept
{
    if (miscConfig.quickReload && localPlayer) {
        static csgo::EntityPOD* reloadedWeapon = nullptr;

        if (reloadedWeapon) {
            for (auto weaponHandle : localPlayer.get().weapons()) {
                if (weaponHandle == -1)
                    continue;

                if (clientInterfaces.getEntityList().getEntityFromHandle(weaponHandle) == reloadedWeapon) {
                    cmd->weaponselect = csgo::Entity::from(retSpoofGadgets->client, reloadedWeapon).getNetworkable().index();
                    cmd->weaponsubtype = csgo::Entity::from(retSpoofGadgets->client, reloadedWeapon).getWeaponSubType();
                    break;
                }
            }
            reloadedWeapon = nullptr;
        }

        if (const auto activeWeapon = csgo::Entity::from(retSpoofGadgets->client, localPlayer.get().getActiveWeapon()); activeWeapon.getPOD() != nullptr && activeWeapon.isInReload() && activeWeapon.clip() == activeWeapon.getWeaponData()->maxClip) {
            reloadedWeapon = activeWeapon.getPOD();

            for (auto weaponHandle : localPlayer.get().weapons()) {
                if (weaponHandle == -1)
                    continue;

                if (const auto weapon = csgo::Entity::from(retSpoofGadgets->client, clientInterfaces.getEntityList().getEntityFromHandle(weaponHandle)); weapon.getPOD() && weapon.getPOD() != reloadedWeapon) {
                    cmd->weaponselect = weapon.getNetworkable().index();
                    cmd->weaponsubtype = weapon.getWeaponSubType();
                    break;
                }
            }
        }
    }
}

static autobuy::Timer autobuyTimer;

void Misc::autobuyRoundStarted() noexcept
{
    autobuyTimer.roundStarted();
}

void Misc::autobuy() noexcept
{
    if (!localPlayer)
        return;
    const auto player = localPlayer.get();
    const float time = memory.globalVars->realtime;

    static int lastTick = 0;
    if (memory.globalVars->tickCount < lastTick) // another map
        autobuyTimer.roundStarted();
    lastTick = memory.globalVars->tickCount;

    static float logAt = -1.0f; // what it did shows a moment later
    static int moneyBefore = 0;
    static std::string lastCommands;
    if (logAt >= 0.0f && (time >= logAt || logAt - time > 5.0f)) {
        logAt = -1.0f;
        if (miscConfig.eventLog)
            writeToLog("Autobuy with $" + std::to_string(moneyBefore) + ": " + lastCommands + " | $" + std::to_string(player.account()) + " left");
    }

    if (!autobuyTimer.update(player.isAlive(), player.inBuyZone(), time) || !miscConfig.autobuy.enabled)
        return;

    ::autobuy::Owned owned;
    owned.armor = player.armor() >= 100 && player.hasHelmet();
    owned.defuseKit = player.hasDefuser();
    for (const auto weaponHandle : player.weapons()) {
        if (weaponHandle == -1)
            continue; // the list has gaps after a grenade was thrown or the bomb planted
        const auto weapon = csgo::Entity::from(retSpoofGadgets->client, clientInterfaces.getEntityList().getEntityFromHandle(weaponHandle));
        if (!weapon.getPOD())
            continue;
        switch (weapon.itemDefinitionIndex()) {
        case WeaponId::Glock:
        case WeaponId::Hkp2000:
        case WeaponId::Usp_s: break;
        case WeaponId::Taser: owned.zeus = true; break;
        case WeaponId::Molotov:
        case WeaponId::IncGrenade: owned.fire = true; break;
        case WeaponId::HeGrenade: owned.heGrenade = true; break;
        case WeaponId::SmokeGrenade: owned.smoke = true; break;
        case WeaponId::Flashbang: owned.flashbang = true; break;
        default:
            if (weapon.isPistol())
                owned.pistol = true;
            else if (weapon.isGun())
                owned.primary = true;
        }
    }

    lastCommands = ::autobuy::commands(miscConfig.autobuy, owned, player.getTeamNumber() == csgo::Team::CT);
    if (lastCommands.empty())
        return;
    moneyBefore = player.account();
    logAt = time + 1.0f;
    engineInterfaces.getEngine().clientCmdUnrestricted(lastCommands.c_str());
}

bool Misc::changeName(bool reconnect, const char* newName, float delay) noexcept
{
    static auto exploitInitialized{ false };

    static auto name{ interfaces.getCvar().findVar(csgo::name) };

    if (reconnect) {
        exploitInitialized = false;
        return false;
    }

    if (!exploitInitialized && engineInterfaces.getEngine().isInGame()) {
        if (csgo::PlayerInfo playerInfo; localPlayer && engineInterfaces.getEngine().getPlayerInfo(localPlayer.get().getNetworkable().index(), playerInfo) && (!strcmp(playerInfo.name, "?empty") || !strcmp(playerInfo.name, "\n\xAD\xAD\xAD"))) {
            exploitInitialized = true;
        } else {
            name->onChangeCallbacks.size = 0;
            csgo::ConVar::from(retSpoofGadgets->client, name).setValue("\n\xAD\xAD\xAD");
            return false;
        }
    }

    if (static auto nextChangeTime = 0.0f; nextChangeTime <= memory.globalVars->realtime) {
        csgo::ConVar::from(retSpoofGadgets->client, name).setValue(newName);
        nextChangeTime = memory.globalVars->realtime + delay;
        return true;
    }
    return false;
}

void Misc::bunnyHop(csgo::UserCmd* cmd) noexcept
{
    if (!localPlayer)
        return;

    static auto wasLastTimeOnGround{ localPlayer.get().isOnGround() };

    if (miscConfig.bunnyHop && !localPlayer.get().isOnGround() && localPlayer.get().moveType() != MoveType::LADDER && !wasLastTimeOnGround)
        cmd->buttons &= ~csgo::UserCmd::IN_JUMP;

    wasLastTimeOnGround = localPlayer.get().isOnGround();
}

void Misc::fakeBan(bool set) noexcept
{
    static bool shouldSet = false;

    if (set)
        shouldSet = set;

    if (shouldSet && engineInterfaces.getEngine().isInGame() && changeName(false, std::string{ "\x1\xB" }.append(std::string{ static_cast<char>(miscConfig.banColor + 1) }).append(miscConfig.banText).append("\x1").c_str(), 5.0f))
        shouldSet = false;
}

void Misc::nadePredict() noexcept
{
    static auto nadeVar{ interfaces.getCvar().findVar(csgo::cl_grenadepreview) };

    static SettingOverride<int> setting;
    nadeVar->onChangeCallbacks.size = 0;
    setting.update(csgo::ConVar::from(retSpoofGadgets->client, nadeVar), miscConfig.nadePredict && !unhook, 1);
}

bool Misc::isThrowingGrenade() noexcept
{
    if (!localPlayer || !localPlayer.get().isAlive())
        return false;

    // released but not in the air yet: the throw uses the view angles of the tick it leaves the hand
    const auto activeWeapon = csgo::Entity::from(retSpoofGadgets->client, localPlayer.get().getActiveWeapon());
    return activeWeapon.getPOD() != nullptr && activeWeapon.isGrenade() && !activeWeapon.pinPulled() && activeWeapon.throwTime() > 0.0f;
}

bool Misc::superToss(csgo::UserCmd* cmd) noexcept
{
    if (!miscConfig.superToss || !isThrowingGrenade())
        return false;

    const auto activeWeapon = csgo::Entity::from(retSpoofGadgets->client, localPlayer.get().getActiveWeapon());
    const auto angles = GrenadeMath::superTossAngles(cmd->viewangles, localPlayer.get().velocity(), activeWeapon.throwStrength());
    if (!angles)
        return false;

    cmd->viewangles = *angles;
    return true;
}

namespace {
    struct {
        const char* text = nullptr;
        float until = 0.0f;
    } autoNadeState;
}

void Misc::drawAutoNade(ImDrawList* drawList) const noexcept
{
    const char* const text = autoNadeState.text;
    if (!text || !miscConfig.autoNade || !localPlayer || !localPlayer.get().isAlive())
        return;
    const float left = autoNadeState.until - memory.globalVars->realtime;
    if (left <= 0.0f || left > 10.0f)
        return;

    const auto size = ImGui::CalcTextSize(text);
    const auto& display = ImGui::GetIO().DisplaySize;
    const auto position = ImFloor(ImVec2{ (display.x - size.x) / 2.0f, display.y / 2.0f + 78.0f });
    drawList->AddText(position + ImVec2{ 1.0f, 1.0f }, IM_COL32(0, 0, 0, 200), text);
    drawList->AddText(position, IM_COL32(224, 165, 184, 255), text);
}

bool Misc::autoNade(csgo::UserCmd* cmd) noexcept
{
    using Do = auto_nade::Hand::Do;
    struct Kind { auto_nade::Search search; int weapon = -1; }; // weapon: handle
    static std::array<Kind, 2> kinds; // HE, fire
    static auto_nade::Hand hand;
    static int chosen = 0, oldWeapon = -1, enemies = 0;
    static float strengthHeld = 1.0f;
    static auto_nade::Wish wish;
    static bool threw = false;

    const float time = memory.globalVars->realtime;
    const auto show = [time](const char* text) noexcept { autoNadeState = { text, time + 1.5f }; };
    const bool keyDown = miscConfig.autoNade && miscConfig.autoNadeKey.isSet() && miscConfig.autoNadeKey.isDown();
    const bool wanted = wish.update(keyDown, !hand.idle(), time) && miscConfig.autoNade; // turned off with the pin pulled: the hand puts it back
    if (!localPlayer || !localPlayer.get().isAlive() || (!wanted && hand.idle())) {
        if (const int commands = (std::max)(kinds[0].search.searchedFor(), kinds[1].search.searchedFor()); !threw && commands > 0) {
            show(enemies > 0 ? "auto nade: no throw" : "auto nade: nobody in reach");
            if (miscConfig.eventLog) {
                std::string text = "Auto nade: no throw in " + std::to_string(commands) + " commands, " + std::to_string(enemies) + " enemies in reach";
                for (int k = 0; k < 2; ++k) {
                    if (const auto& search = kinds[k].search; search.tried() > 0) {
                        constexpr const char* reasons[]{ "beside them", "behind something", "would hurt us", "goes off in the air", "too far to turn" };
                        const auto& closest = search.closest();
                        text += std::string{ k ? " | molotov: " : " | HE: " } + std::to_string(search.tried()) + " tries, closest " + (closest.worth > 0.0f ? "one was good" : std::to_string(static_cast<int>(closest.miss)) + "u, " + reasons[static_cast<int>(closest.why)]);
                    }
                }
                writeToLog(text);
            }
        }
        if (!localPlayer || !localPlayer.get().isAlive())
            wish.granted();
        kinds = { };
        hand.forget();
        threw = false;
        return false;
    }

    const auto player = localPlayer.get();
    const auto weaponFrom = [&](int handle) noexcept { return csgo::Entity::from(retSpoofGadgets->client, handle != -1 ? clientInterfaces.getEntityList().getEntityFromHandle(handle) : nullptr); };
    const auto active = csgo::Entity::from(retSpoofGadgets->client, player.getActiveWeapon());
    int activeHandle = -1;
    kinds[0].weapon = kinds[1].weapon = -1;
    for (const auto handle : player.weapons()) {
        if (handle == -1)
            continue;
        const auto weapon = weaponFrom(handle);
        if (!weapon.getPOD())
            continue;
        if (weapon.getPOD() == active.getPOD())
            activeHandle = handle;
        const auto id = weapon.itemDefinitionIndex();
        if (id == WeaponId::HeGrenade && miscConfig.autoNadeHe)
            kinds[0].weapon = handle;
        else if ((id == WeaponId::Molotov || id == WeaponId::IncGrenade) && miscConfig.autoNadeFire)
            kinds[1].weapon = handle;
    }
    if (hand.idle() && kinds[0].weapon == -1 && kinds[1].weapon == -1) {
        wish.granted();
        show("auto nade: no HE or molotov");
        return false;
    }

    struct Person { csgo::Vector feet; csgo::Vector middle; float distance; float yaw; bool enemy; bool armor; };
    static std::vector<Person> people;
    people.clear();
    const auto eyes = player.getEyePosition();
    const float reach = 1400.0f + player.velocity().length() * 1.5f; // the longest throw, with a little reserve
    static const auto friendlyFireVar = csgo::ConVar::from(retSpoofGadgets->client, interfaces.getCvar().findVar("mp_friendlyfire"));
    const bool friendlyFire = !friendlyFireVar.getPOD() || friendlyFireVar.getFloat() != 0.0f;
    for (int i = 1; i <= engineInterfaces.getEngine().getMaxClients(); ++i) {
        const auto entity = csgo::Entity::from(retSpoofGadgets->client, clientInterfaces.getEntityList().getEntity(i));
        if (entity.getPOD() == nullptr || entity.getNetworkable().isDormant() || !entity.isAlive())
            continue;
        const bool us = entity.getPOD() == player.getPOD();
        const auto velocity = entity.velocity();
        const auto feet = us ? entity.getAbsOrigin() : entity.getAbsOrigin() + csgo::Vector{ velocity.x, velocity.y, 0.0f } * 0.3f; // nobody runs straight on for long
        const auto way = feet - eyes;
        const bool enemy = !us && entity.isOtherEnemy(memory, player);
        if (way.length() > reach || (enemy && entity.gunGameImmunity()) || (!us && !enemy && !friendlyFire))
            continue;
        people.push_back({ feet, feet + csgo::Vector{ 0.0f, 0.0f, 40.0f }, way.length(), way.toAngle().y, enemy, entity.armor() > 0 });
    }
    std::sort(people.begin(), people.end(), [](const Person& a, const Person& b) { return a.enemy != b.enemy ? a.enemy : a.distance < b.distance; });
    enemies = static_cast<int>(std::count_if(people.begin(), people.end(), [](const Person& person) { return person.enemy; }));

    static const auto gravityVar = csgo::ConVar::from(retSpoofGadgets->client, interfaces.getCvar().findVar(csgo::sv_gravity));
    const float gravity = gravityVar.getPOD() ? gravityVar.getFloat() : 800.0f;
    const auto engineTrace = engineInterfaces.engineTrace();
    const WorldFilter worldFilter{ clientInterfaces, engineInterfaces.getEngine().getMaxClients() };
    const auto fly = [&](const csgo::Vector& from, const csgo::Vector& to) noexcept {
        csgo::Trace trace;
        engineTrace.traceRay({ from, to, 2.0f }, 0x208400B, worldFilter, trace); // the mask the game's own preview uses
        return GrenadeMath::Hit{ trace.fraction, trace.planeNormal };
    };
    const auto free = [&](const csgo::Vector& from, const csgo::Vector& to) noexcept {
        csgo::Trace trace;
        engineTrace.traceRay({ from, to }, 0x4600400B, worldFilter, trace);
        return trace.fraction >= 0.97f;
    };
    using auto_nade::Judged;
    using auto_nade::Why;
    const auto worthOf = [&](const auto_nade::Aim& wantedAim, bool fire, float step) noexcept -> Judged {
        const auto aim = auto_nade::whileMoving(wantedAim, player.velocity());
        if (miscConfig.maxAngleDelta < 180.0f) { // turning further than allowed would throw it somewhere else
            auto turn = csgo::Vector{ aim.pitch, aim.yaw, 0.0f } - cmd->viewangles;
            turn.normalize();
            if (std::abs(turn.x) > miscConfig.maxAngleDelta || std::abs(turn.y) > miscConfig.maxAngleDelta)
                return { 0.0f, 2000.0f, Why::TooFarToTurn };
        }
        const auto start = auto_nade::startOf(eyes, aim, player.velocity(), fly);
        const float fuse = fire ? GrenadeMath::molotovFuseTime : GrenadeMath::heFuseTime;
        const auto landing = GrenadeMath::simulate(start.position, start.velocity, fuse, step, gravity, fire, fly);

        const float leastWorth = fire ? 45.0f : static_cast<float>(miscConfig.autoNadeMinDamage);
        Judged judged;
        const auto missed = [&judged](float miss, Why why) noexcept {
            if (miss < judged.miss)
                judged = { 0.0f, miss, why };
        };
        for (const auto& person : people) {
            if (person.enemy)
                missed((landing.position - (fire ? person.feet : person.middle)).length(), Why::Beside);
        }
        if (fire && landing.time >= fuse - 0.01f)
            return { 0.0f, judged.miss + 200.0f, Why::InTheAir };

        const float closest = judged.miss;
        judged.miss = 1.0e6f;
        for (const auto& person : people) {
            const float distance = (landing.position - (fire ? person.feet : person.middle)).length();
            const float hurt = fire ? auto_nade::fireHit(landing.position, person.feet) * 100.0f : auto_nade::heDamage(distance, person.armor);
            if (!person.enemy) {
                if (hurt > 10.0f && (fire || free(landing.position, person.middle)))
                    return { 0.0f, closest + 500.0f, Why::HurtsUs }; // us or a teammate
            } else if (hurt < leastWorth) {
                if (judged.worth <= 0.0f)
                    missed(distance, Why::Beside);
            } else if (hurt > judged.worth) {
                const auto from = landing.position + csgo::Vector{ 0.0f, 0.0f, 4.0f };
                if (free(from, person.middle) || free(from, person.middle + csgo::Vector{ 0.0f, 0.0f, 16.0f }))
                    judged = { hurt, 0.0f, Why::Beside };
                else if (judged.worth <= 0.0f)
                    missed(distance + 150.0f, Why::Covered);
            }
        }
        return judged;
    };

    // Search. Once a grenade is chosen only that one, and with the strength the hand already has.
    const float mostWorth[]{ 57.0f, 100.0f };
    const float tick = memory.globalVars->intervalPerTick;
    const auto until = std::chrono::steady_clock::now() + std::chrono::microseconds{ static_cast<int>(tick * 150'000.0f) };
    if (!hand.done()) {
        for (int k = 0; k < 2; ++k) {
            if (kinds[k].weapon != -1 && (hand.idle() || k == chosen))
                kinds[k].search.update([&](const auto_nade::Aim& aim) noexcept { return worthOf(aim, k == 1, hand.onItsWay() ? tick : auto_nade::roughStep); });
        }
        for (int i = 0; enemies > 0 && i < 64 && std::chrono::steady_clock::now() < until; ++i) {
            const int k = hand.idle() ? i % 2 : chosen;
            if (kinds[k].weapon == -1)
                continue;
            auto& search = kinds[k].search;
            search.tryOne(people[i / 2 % (std::min)(enemies, 3)].yaw, [&](const auto_nade::Aim& aim) noexcept -> Judged {
                if (hand.aiming() && (hand.onItsWay() || search.worth() > 0.0f) && aim.strength != search.aim().strength)
                    return { };
                const auto judged = worthOf(aim, k == 1, auto_nade::roughStep);
                return hand.onItsWay() && judged.worth <= 0.0f ? Judged{ } : judged; // once it is let go only a good throw may replace the aim
            });
        }
        if (hand.idle())
            chosen = kinds[0].weapon != -1 && kinds[0].search.ready(mostWorth[0]) ? 0 : 1;
    }

    auto& search = kinds[chosen].search;
    const bool inHand = kinds[chosen].weapon != -1 && kinds[chosen].weapon == activeHandle;
    const bool leaving = inHand && isThrowingGrenade();
    bool ready = kinds[chosen].weapon != -1 && search.ready(mostWorth[chosen]);
    if (hand.aiming())
        ready = ready && inHand && std::abs(active.throwStrength() - search.aim().strength) < 0.03f;

    const bool wasIdle = hand.idle(), wasOnItsWay = hand.onItsWay();
    const auto what = hand.update(wanted, ready, inHand, inHand && active.pinPulled(), leaving);
    if (wasIdle && !hand.idle())
        oldWeapon = inHand ? -1 : activeHandle;
    if (hand.done())
        wish.granted();
    else if (wanted || !hand.idle())
        show(hand.idle() ? "auto nade: searching" : "auto nade: throwing");

    const auto take = [&](int handle) noexcept {
        if (const auto weapon = weaponFrom(handle); weapon.getPOD() != nullptr && handle != activeHandle) {
            cmd->weaponselect = weapon.getNetworkable().index();
            cmd->weaponsubtype = weapon.getWeaponSubType();
        }
    };
    constexpr int bothButtons = csgo::UserCmd::IN_ATTACK | csgo::UserCmd::IN_ATTACK2;
    switch (what) {
    case Do::TakeGrenade:
        take(kinds[chosen].weapon);
        cmd->buttons &= ~bothButtons;
        break;
    case Do::PullPin:
        if (search.worth() > 0.0f)
            strengthHeld = search.aim().strength;
        cmd->buttons &= ~bothButtons;
        cmd->buttons |= strengthHeld > 0.75f ? csgo::UserCmd::IN_ATTACK : strengthHeld < 0.25f ? csgo::UserCmd::IN_ATTACK2 : bothButtons;
        break;
    case Do::Throw:
        cmd->buttons &= ~bothButtons;
        break;
    case Do::TakeWeapon:
        take(oldWeapon);
        break;
    default:
        break;
    }

    if (hand.onItsWay() && !wasOnItsWay) {
        threw = true;
        if (miscConfig.eventLog) {
            char text[160];
            std::snprintf(text, sizeof(text), "Auto nade: %s, about %.0f %s, strength %.1f, pitch %.0f, thrown %d commands after the key", chosen ? "molotov" : "HE", search.worth(), chosen ? "% at their feet" : "damage", search.aim().strength, search.aim().pitch, search.searchedFor());
            writeToLog(text);
        }
    }

    if (!hand.onItsWay() || !leaving)
        return false;
    const auto aim = auto_nade::whileMoving(search.aim(), player.velocity());
    cmd->viewangles = csgo::Vector{ aim.pitch, aim.yaw, 0.0f } - player.getAimPunch(); // the game adds it to the throw
    cmd->viewangles.normalize();
    return true;
}

namespace {
    struct GrenadeWarning {
        csgo::Vector position;
        float detonationTime;
        float fuse;
        bool fire;
    };
    std::vector<GrenadeWarning> grenadeWarnings; // guarded by GameData::Lock
}

void Misc::updateGrenadeWarnings() noexcept
{
    static int lastTick = 0;
    if (lastTick == memory.globalVars->tickCount)
        return;
    lastTick = memory.globalVars->tickCount;

    GameData::Lock lock;
    grenadeWarnings.clear();
    if (!miscConfig.grenadeWarning || !localPlayer || !localPlayer.get().isAlive() || !engineInterfaces.getEngine().isInGame())
        return;

    static const auto gravityVar = csgo::ConVar::from(retSpoofGadgets->client, interfaces.getCvar().findVar(csgo::sv_gravity));
    const float gravity = gravityVar.getPOD() ? gravityVar.getFloat() : 800.0f;
    const auto engineTrace = engineInterfaces.engineTrace();
    const float now = memory.globalVars->currenttime;

    for (const auto& projectile : GameData::projectiles()) {
        if (projectile.danger == ProjectileData::Danger::None || projectile.exploded || projectile.detonated)
            continue;
        if (!projectile.thrownByEnemy && !projectile.thrownByLocalPlayer)
            continue;

        const auto entity = clientInterfaces.getEntityList().getEntityFromHandle(projectile.handle);
        if (!entity || csgo::Entity::from(retSpoofGadgets->client, entity).getNetworkable().isDormant())
            continue;

        const bool fire = projectile.danger == ProjectileData::Danger::Fire;
        const float fuse = fire ? GrenadeMath::molotovFuseTime : GrenadeMath::heFuseTime;
        const float fuseLeft = fuse - (now - projectile.firstSeenTime);
        if (fuseLeft <= 0.0f)
            continue;

        const auto landing = GrenadeMath::simulate(projectile.networkedOrigin, projectile.velocity, fuseLeft, memory.globalVars->intervalPerTick, gravity, fire,
            [&](const csgo::Vector& from, const csgo::Vector& to) noexcept {
                csgo::Trace trace;
                engineTrace.traceRay({ from, to, 2.0f }, 0x208400B, entity, trace); // the mask the game's own preview uses
                return GrenadeMath::Hit{ trace.fraction, trace.planeNormal };
            });
        grenadeWarnings.push_back({ landing.position, now + landing.time, fuse, fire });
    }
}

void Misc::drawGrenadeWarnings(ImDrawList* drawList) noexcept
{
    if (!miscConfig.grenadeWarning)
        return;

    GameData::Lock lock;
    if (grenadeWarnings.empty() || !GameData::local().exists || !GameData::local().alive)
        return;

    constexpr float maxDistance = 1200.0f;
    constexpr float explosionRadius = 350.0f;
    constexpr float fireRadius = 180.0f;
    constexpr float circleRadius = 20.0f;

    const auto display = ImGui::GetIO().DisplaySize;
    const auto viewYaw = Helpers::deg2rad(engineInterfaces.getEngine().getViewAngles().y);

    for (const auto& warning : grenadeWarnings) {
        const auto toGrenade = warning.position - GameData::local().origin;
        const float distance = toGrenade.length();
        if (distance > maxDistance)
            continue;

        constexpr float margin = circleRadius + 24.0f;
        ImVec2 pos;
        if (!Helpers::worldToScreen(warning.position, pos) || pos.x < margin || pos.y < margin || pos.x > display.x - margin || pos.y > display.y - margin) {
            // out of view: show which way it is, around the middle of the screen
            const float forward = std::cos(viewYaw) * toGrenade.x + std::sin(viewYaw) * toGrenade.y;
            const float right = std::sin(viewYaw) * toGrenade.x - std::cos(viewYaw) * toGrenade.y;
            const float length = (std::max)(std::hypot(forward, right), 1.0f);
            pos = display / 2 + ImVec2{ right / length, -forward / length } * (display.y * 0.32f);
        }

        const bool inRange = distance < (warning.fire ? fireRadius : explosionRadius);
        const ImU32 color = inRange ? rice::red : rice::yellow;
        const float timeLeft = (std::max)(warning.detonationTime - memory.globalVars->currenttime, 0.0f);

        drawList->AddCircleFilled(pos, circleRadius, rice::grey(18, 204), 32);
        drawList->AddCircle(pos, circleRadius, rice::border, 32);
        constexpr float pi = std::numbers::pi_v<float>;
        drawList->PathArcTo(pos, circleRadius, -pi / 2, -pi / 2 + 2 * pi * std::clamp(timeLeft / warning.fuse, 0.0f, 1.0f), 32);
        drawList->PathStroke(color, false, 2.5f);

        const char* label = warning.fire ? "fire" : "he";
        const auto labelSize = ImGui::CalcTextSize(label);
        drawList->AddText(ImFloor(pos - labelSize / 2), color, label);

        char text[32];
        std::snprintf(text, sizeof(text), "%.0fm  %.1fs", distance * 0.0254f, timeLeft);
        const auto textSize = ImGui::CalcTextSize(text);
        const auto textPos = ImFloor(ImVec2{ pos.x - textSize.x / 2, pos.y + circleRadius + 4.0f });
        drawList->AddText(textPos + ImVec2{ 1.0f, 1.0f }, IM_COL32(0, 0, 0, 200), text);
        drawList->AddText(textPos, rice::grey(214, 255), text);
    }
}

void Misc::fixTabletSignal() noexcept
{
    if (miscConfig.fixTabletSignal && localPlayer) {
        if (const auto activeWeapon = csgo::Entity::from(retSpoofGadgets->client, localPlayer.get().getActiveWeapon()); activeWeapon.getPOD() != nullptr && activeWeapon.getNetworkable().getClientClass()->classId == ClassId::Tablet)
            activeWeapon.tabletReceptionIsBlocked() = false;
    }
}

// Text of the config that becomes part of a console command. With these characters it could start another command.
[[nodiscard]] static std::string consoleSafe(std::string text) noexcept
{
    std::erase_if(text, [](char c) { return c == '"' || c == ';' || (c >= 0 && c < ' '); });
    return text;
}

void Misc::killMessage(const csgo::GameEvent& event) noexcept
{
    if (!miscConfig.killMessage)
        return;

    if (!localPlayer || !localPlayer.get().isAlive())
        return;

    if (const auto localUserId = localPlayer.get().getUserId(engineInterfaces.getEngine()); event.getInt("attacker") != localUserId || event.getInt("userid") == localUserId)
        return;

    std::string cmd = "say \"";
    cmd += consoleSafe(miscConfig.killMessageString);
    cmd += '"';
    engineInterfaces.getEngine().clientCmdUnrestricted(cmd.c_str());
}

bool Misc::fixMovement(csgo::UserCmd* cmd, float yaw, bool force) noexcept
{
    const bool fix = miscConfig.fixMovement || force;
    if (fix) {
        float oldYaw = yaw + (yaw < 0.0f ? 360.0f : 0.0f);
        float newYaw = cmd->viewangles.y + (cmd->viewangles.y < 0.0f ? 360.0f : 0.0f);
        float yawDelta = newYaw < oldYaw ? fabsf(newYaw - oldYaw) : 360.0f - fabsf(newYaw - oldYaw);
        yawDelta = 360.0f - yawDelta;

        const float forwardmove = cmd->forwardmove;
        const float sidemove = cmd->sidemove;
        cmd->forwardmove = std::cos(Helpers::deg2rad(yawDelta)) * forwardmove + std::cos(Helpers::deg2rad(yawDelta + 90.0f)) * sidemove;
        cmd->sidemove = std::sin(Helpers::deg2rad(yawDelta)) * forwardmove + std::sin(Helpers::deg2rad(yawDelta + 90.0f)) * sidemove;
    }
    return fix;
}

void Misc::recoilControl(csgo::UserCmd* cmd, Config& config) noexcept
{
    if (!localPlayer || !localPlayer.get().isAlive() || !(cmd->buttons & csgo::UserCmd::IN_ATTACK))
        return;

    // weapon-specific RCS: exact weapon -> weapon class -> "All" (index 0)
    const auto activeWeapon = csgo::Entity::from(retSpoofGadgets->client, localPlayer.get().getActiveWeapon());
    if (activeWeapon.getPOD() == nullptr || !activeWeapon.clip())
        return;

    auto weaponIndex = getWeaponIndex(activeWeapon.itemDefinitionIndex());
    if (!weaponIndex)
        return;
    if (!config.aimbot[weaponIndex].recoilControl)
        weaponIndex = getWeaponClass(activeWeapon.itemDefinitionIndex());
    if (!config.aimbot[weaponIndex].recoilControl)
        weaponIndex = 0;
    if (!config.aimbot[weaponIndex].recoilControl)
        return;

    // Bullets leave at viewangles + getAimPunch(), which already includes weapon_recoil_scale.
    // createMove returns false, so the game drops these angles after each command: remove the whole punch every tick.
    const auto aimPunch = localPlayer.get().getAimPunch();
    const float scale = std::clamp(config.aimbot[weaponIndex].recoilControlScale, 0.0f, 100.0f) / 100.0f;

    cmd->viewangles.x -= aimPunch.x * scale;
    cmd->viewangles.y -= aimPunch.y * scale;
    cmd->viewangles.normalize();
    cmd->viewangles.x = std::clamp(cmd->viewangles.x, -89.0f, 89.0f);
}

void Misc::knifebot(csgo::UserCmd* cmd, const csgo::EngineTrace& engineTrace) noexcept
{
    if (!miscConfig.knifebot)
        return;

    if (!localPlayer || !localPlayer.get().isAlive() || localPlayer.get().isDefusing() || localPlayer.get().waitForNoAttack())
        return;

    const auto local = localPlayer.get();
    const auto activeWeapon = csgo::Entity::from(retSpoofGadgets->client, local.getActiveWeapon());
    if (activeWeapon.getPOD() == nullptr || activeWeapon.getWeaponType() != WeaponType::Knife)
        return;

    const auto now = memory.globalVars->serverTime();
    if (local.nextAttack() > now || activeWeapon.nextPrimaryAttack() > now)
        return;

    const auto eyePos = local.getEyePosition();
    const auto localOrigin = local.origin();

    // damage-based stab choice (Osiris&Extra knifebot logic)
    const auto shouldStab = [&](const csgo::Entity& enemy, bool behind, bool stabInReach) noexcept {
        float stabDamage = behind ? 180.0f : 65.0f;
        if (enemy.armor() > 1)
            stabDamage *= 0.85f;
        return stabInReach && enemy.health() <= static_cast<int>(stabDamage);
    };

    const auto isBehind = [&](const csgo::Entity& enemy) noexcept {
        const auto enemyAngles = enemy.eyeAngles();
        const csgo::Vector enemyForward{ std::cos(Helpers::deg2rad(enemyAngles.y)), std::sin(Helpers::deg2rad(enemyAngles.y)), 0.0f };
        auto toLocal = localOrigin - enemy.origin();
        toLocal.z = 0.0f;
        toLocal.normalize();
        return toLocal.dotProduct(enemyForward) > 0.475f;
    };

    if (miscConfig.knifebotMode == 0) {
        // trigger: only swing when the crosshair itself is on an enemy in knife reach
        const auto forward = csgo::Vector::fromAngle(cmd->viewangles);
        csgo::Trace trace;
        engineTrace.traceRay({ eyePos, eyePos + forward * 48.0f }, 0x200400B, local.getPOD(), trace);
        const auto entity = csgo::Entity::from(retSpoofGadgets->client, trace.entity);
        if (entity.getPOD() == nullptr || entity.getPOD() == local.getPOD() || !entity.isPlayer() || !entity.isAlive()
            || !entity.isOtherEnemy(memory, local) || entity.gunGameImmunity())
            return;

        csgo::Trace shortTrace;
        engineTrace.traceRay({ eyePos, eyePos + forward * 32.0f }, 0x200400B, local.getPOD(), shortTrace);
        const bool stabInReach = shortTrace.entity == entity.getPOD();

        cmd->buttons |= shouldStab(entity, isBehind(entity), stabInReach) ? csgo::UserCmd::IN_ATTACK2 : csgo::UserCmd::IN_ATTACK;
        return;
    }

    // assist: pick the nearest enemy in knife range, aim at their neck and swing
    csgo::EntityPOD* bestPOD = nullptr;
    csgo::Vector bestDir{ };
    float bestDist = 75.0f;
    bool bestStab{ false };

    for (int i = 1; i <= engineInterfaces.getEngine().getMaxClients(); i++) {
        const auto entity = csgo::Entity::from(retSpoofGadgets->client, clientInterfaces.getEntityList().getEntity(i));
        if (entity.getPOD() == nullptr || entity.getPOD() == local.getPOD() || entity.getNetworkable().isDormant() || !entity.isPlayer() || !entity.isAlive()
            || !entity.isOtherEnemy(memory, local) || entity.gunGameImmunity())
            continue;

        const auto origin = entity.origin();
        const auto delta = origin - localOrigin;
        if (delta.length2D() > 75.0f)
            continue;

        const auto aimPoint = entity.getBonePosition(7); // neck
        auto dir = aimPoint - eyePos;
        const auto dist = dir.length();
        if (dist < 1.0f)
            continue;
        dir /= dist;

        const auto traceHit = [&](bool stab) noexcept {
            csgo::Trace trace;
            const float range = stab ? 32.0f : 48.0f;
            engineTrace.traceRay({ eyePos, eyePos + dir * range }, 0x200400B, local.getPOD(), trace);
            return trace.entity == entity.getPOD();
        };

        if (!traceHit(false))
            continue;

        const bool stab = shouldStab(entity, isBehind(entity), traceHit(true));

        if (dist < bestDist) {
            bestDist = dist;
            bestPOD = entity.getPOD();
            bestDir = dir;
            bestStab = stab;
        }
    }

    if (!bestPOD)
        return;

    cmd->viewangles.x = Helpers::rad2deg(std::asin(-bestDir.z));
    cmd->viewangles.y = Helpers::rad2deg(std::atan2(bestDir.y, bestDir.x));
    cmd->viewangles.z = 0.0f;
    cmd->buttons |= bestStab ? csgo::UserCmd::IN_ATTACK2 : csgo::UserCmd::IN_ATTACK;
}

void Misc::autoStop(csgo::UserCmd* cmd, float viewYaw, bool aiming) noexcept
{
    if (!miscConfig.autoStop || !localPlayer || !localPlayer.get().isAlive())
        return;

    if (!aiming && (!(cmd->buttons & csgo::UserCmd::IN_ATTACK) || revolverCocking))
        return;

    const auto local = localPlayer.get();
    if (!(local.flags() & 1)) // FL_ONGROUND
        return;

    const auto activeWeapon = csgo::Entity::from(retSpoofGadgets->client, local.getActiveWeapon());
    if (activeWeapon.getPOD() == nullptr)
        return;

    switch (activeWeapon.getWeaponType()) {
    case WeaponType::Pistol:
    case WeaponType::SubMachinegun:
    case WeaponType::Rifle:
    case WeaponType::Shotgun:
    case WeaponType::SniperRifle:
    case WeaponType::Machinegun:
        break;
    default:
        return;
    }

    const auto velocity = local.velocity();
    const float speed = velocity.length2D();
    if (speed < 5.0f)
        return;

    // counter-strafe: push opposite to the velocity vector, expressed in the real view frame
    const float velocityYaw = Helpers::rad2deg(std::atan2(velocity.y, velocity.x));
    const float radians = Helpers::deg2rad(viewYaw - velocityYaw);

    cmd->forwardmove = std::clamp(-speed * std::cos(radians), -450.0f, 450.0f);
    cmd->sidemove = std::clamp(-speed * std::sin(radians), -450.0f, 450.0f);
}

bool Misc::earlyStopEnabled() const noexcept
{
    return miscConfig.autoStop && miscConfig.earlyStop;
}

// Slow enough to shoot, but still moving on
void Misc::slowDown(csgo::UserCmd* cmd, float viewYaw) noexcept
{
    if (!miscConfig.autoStop || !localPlayer || !localPlayer.get().isAlive())
        return;

    const auto local = localPlayer.get();
    const auto activeWeapon = csgo::Entity::from(retSpoofGadgets->client, local.getActiveWeapon());
    const auto weaponData = activeWeapon.getPOD() != nullptr ? activeWeapon.getWeaponData() : nullptr;
    if (!weaponData)
        return;

    const float limit = bullet_math::accurateSpeed(local.isScoped() ? weaponData->maxSpeedAlt : weaponData->maxSpeed);
    if (local.velocity().length2D() > limit) {
        autoStop(cmd, viewYaw, true);
        return;
    }

    if (const float wanted = std::hypot(cmd->forwardmove, cmd->sidemove); wanted > limit) {
        cmd->forwardmove *= limit / wanted;
        cmd->sidemove *= limit / wanted;
    }
}

void Misc::fakeLag(const csgo::UserCmd* cmd, bool& sendPacket) noexcept
{
    if (engineInterfaces.getEngine().isInGame()) {
        if (const auto netChannel = engineInterfaces.getEngine().getNetworkChannel(); netChannel && fake_lag::mustSend(netChannel->chokedPackets))
            sendPacket = true; // also if the engine wanted to hold it back
    }

    // a shot goes out at once, or it arrives up to 14 ticks late
    const bool shotLeaves = [&]() noexcept {
        if (!(cmd->buttons & csgo::UserCmd::IN_ATTACK) || revolverCocking || !localPlayer || !localPlayer.get().isAlive())
            return false;
        const auto player = localPlayer.get();
        const auto weapon = csgo::Entity::from(retSpoofGadgets->client, player.getActiveWeapon());
        const float now = memory.globalVars->serverTime();
        return weapon.getPOD() != nullptr && weapon.isGun() && weapon.nextPrimaryAttack() <= now && player.nextAttack() <= now;
    }();
    static fake_lag::AfterShot afterShot;
    if (shotLeaves) {
        afterShot.shot();
        return;
    }

    // fake crouch (fake duck): choke the duck/un-duck alternation and send only the ducked tail command
    if (fakeCrouching() && engineInterfaces.getEngine().isInGame()) {
        if (const auto netChannel = engineInterfaces.getEngine().getNetworkChannel(); netChannel) {
            sendPacket = sendPacket && netChannel->chokedPackets >= fake_lag::most;
            return;
        }
    }

    if (!miscConfig.fakeLag)
        return;

    if (!localPlayer || !localPlayer.get().isAlive())
        return;

    if (!engineInterfaces.getEngine().isInGame())
        return;

    const auto netChannel = engineInterfaces.getEngine().getNetworkChannel();
    if (!netChannel)
        return;

    if (afterShot.sendSoon(netChannel->chokedPackets))
        return;

    // On the way back into cover everybody would see us stand outside until the packet arrives, and hit us there
    if (autoPeekState.active && autoPeekState.returning)
        return;

    const int limit = fake_lag::limitFor(miscConfig.fakeLagLimit, autoPeekState.active, memory.globalVars->intervalPerTick);
    int chokeLimit{ 0 };

    switch (miscConfig.fakeLagMode) {
    case 1: {
        static fake_lag::PacketLimit packetLimit;
        chokeLimit = packetLimit.update(netChannel->chokedPackets, fake_lag::adaptive(localPlayer.get().velocity().length2D(), memory.globalVars->intervalPerTick, limit));
        break;
    }
    case 2: { // Random: once per packet
        static int random = 1;
        if (netChannel->chokedPackets == 0)
            random = std::rand() % limit + 1;
        chokeLimit = (std::min)(random, limit);
        break;
    }
    default: // Static
        chokeLimit = limit;
        break;
    }

#if IS_WIN32()
    chokeLimit = fake_lag::whileTalking(chokeLimit, memory.voiceRecording && *memory.voiceRecording);
#endif
    sendPacket = sendPacket && netChannel->chokedPackets >= chokeLimit;
}

namespace {
    std::array<resolver::Player, 65> resolverPlayers;
    std::array<int, 65> resolverUserIds;

    std::optional<Misc::AimInfo> currentAim; // of the command being created
    shot_tracker::ShotTracker shotTracker;
    std::string loggedMap;
    incoming_shots::Tracker incomingShots;
    incoming_shots::Totals roundTotals, mapTotals;
    std::array<std::pair<int, std::string>, 65> loggedCheats; // user id and cheat
    std::array<enemy_updates::History, 65> enemyUpdates; // only while the log or the resolver is on
    held_shots::Watch heldShots;
    struct UnknownVoice {
        int userId = 0;
        int logged = 0;
        float lastTime = 0.0f;
        cheat_revealer::NeverloseSigns neverlose;
    };
    std::array<UnknownVoice, 65> unknownVoice; // silent messages from a cheat we don't know

    // Only used by the game's main thread
    player_profiles::Profiles profiles;
    player_profiles::SignCounts everybodysSigns; // of all the profiles together
    std::array<player_profiles::Profile*, 65> profilesHere{ };
    std::array<int, 65> profileUserIds{ };
    std::array<player_profiles::Watcher, 65> profileWatchers;
    std::array<resolver::Player, 65> watchedTeammates;
    std::array<int, 65> watchedUserIds{ };
    bool profilesLoaded = false;
    bool profilesLoading = false;
    // Reads or writes the file, thousands of players would stop the game for a moment. Never destroyed: it may still be
    // running when the game closes.
    std::thread& profileThread = *new std::thread;
    std::atomic<bool> profileThreadBusy = false;
    std::atomic<bool> profileFileBlocked = false;
    player_profiles::Profiles profilesFromFile; // belongs to the thread while it is busy
    bool profilesChanged = false;
    float profilesSavedAt = 0.0f;
    std::atomic<bool> forgetProfiles = false;

    // For the window, guarded by GameData::Lock
    struct ProfileRow {
        std::string name;
        std::string habit;
        std::string numbers;
    };
    std::vector<ProfileRow> profileRows;

    struct EventLogEntry {
        float time{ 0.0f };
        std::string text;
    };
    std::deque<EventLogEntry> eventLogEntries;
}

static hidden_side::Cover hiddenSide(const csgo::EngineTrace& engineTrace, const WorldFilter& onlyWorld, const csgo::Entity& enemy, float eyeYaw) noexcept
{
    const auto eyePosition = localPlayer.get().getEyePosition();
    const auto head = enemy.origin() + csgo::Vector{ 0.0f, 0.0f, 62.0f };
    const float yawToUs = (eyePosition - head).toAngle().y;
    const auto toTheLeft = csgo::Vector::fromAngle({ 0.0f, yawToUs + 90.0f, 0.0f });
    return hidden_side::find(eyeYaw, yawToUs, [&](float offset) noexcept {
        csgo::Trace trace;
        engineTrace.traceRay({ eyePosition, head + toTheLeft * offset }, 0x4600400B, onlyWorld, trace);
        return trace.fraction < 0.999f;
    });
}

void Misc::watchSettings(int entityIndex, resolver::Player& player) noexcept
{
    auto& watcher = profileWatchers[entityIndex];
    if (player.looks == watcher.looks)
        return;
    const auto profile = profileOf(entityIndex);
    if (!profile)
        return;
    if (watcher.update(player, *profile))
        logChangedSettings(entityIndex);
    if (watcher.settled() && watcher.different == 0 && player_profiles::rememberLook(*profile, watcher.look, static_cast<std::int64_t>(std::time(nullptr))))
        profilesChanged = true;
}

void Misc::lookForAntiAim(int entityIndex, const csgo::Entity& entity, const resolver::Player& player) noexcept
{
    static std::array<cheat_revealer::AntiAimSigns, 65> signs;
    if (!miscConfig.cheatRevealer || entity.isDefusing()) // they look at the bomb for seconds
        return;
    using HeldBack = resolver::Player::HeldBack;
    const auto holdsBack = player.active && player.newest == HeldBack::Guessed ? std::nullopt : std::optional{ player.active && player.newest == HeldBack::Measured };
    const int userId = entity.getUserId(engineInterfaces.getEngine());
    if (!signs[entityIndex].add(userId, holdsBack, entity.eyeAngles().x, entity.simulationTime()))
        return;
    GameData::Lock lock;
    cheat_revealer::players.usesAntiAim(entityIndex, userId);
}

// Teammates can be enemies the next time. Nothing about how they are shown is changed.
void Misc::watchTeammate(int entityIndex, const csgo::Entity& entity) noexcept
{
    auto& player = watchedTeammates[entityIndex];
    if (!miscConfig.playerProfiles)
        return;

    resolver::Input input;
    input.simulationTime = entity.simulationTime();
    input.serverTick = memory.globalVars->tickCount;
    input.tickInterval = memory.globalVars->intervalPerTick;
    input.eyeYaw = entity.eyeAngles().y;
    input.eyePitch = entity.eyeAngles().x;
    input.lowerBodyYaw = entity.lby();
    input.speed = entity.velocity().length2D();
    input.time = memory.globalVars->realtime;
    input.maxDesync = entity.getMaxDesyncAngle();
    if (player.update(input))
        lookForAntiAim(entityIndex, entity, player);

    if (!player.updates) { // the slot may belong to somebody else by now, or they were an enemy
        if (const int userId = entity.getUserId(engineInterfaces.getEngine()); userId != watchedUserIds[entityIndex] || resolverUserIds[entityIndex] == userId) {
            watchedUserIds[entityIndex] = userId;
            resolverUserIds[entityIndex] = 0;
            player = { };
            profileWatchers[entityIndex] = { };
        }
    }
    watchSettings(entityIndex, player);
}

// Turns the enemies' bodies to where the server has them. It happens right before the game animates them, so the
// aimbot, backtrack and visuals all work with the corrected body.
// What they sent is read once for every update of the server, and not once per frame: with fewer frames than updates
// some would be skipped, and everybody would seem to hold commands back. The tick count is taken as the server's tick
// of the update being read. If the game gives the same tick for two updates, the second one waits for the next.
void Misc::runResolver(Backtrack& backtrack, csgo::FrameStage stage) noexcept
{
#if IS_WIN32()
    const bool serverUpdate = stage == csgo::FrameStage::NET_UPDATE_END;
    // the profiles want to know about their anti-aim as well, but only the resolver turns bodies
    if (serverUpdate ? !miscConfig.resolver && !miscConfig.playerProfiles : !miscConfig.resolver || stage != csgo::FrameStage::RENDER_START)
        return;
    if (!localPlayer || !localPlayer.get().isAlive())
        return;

    std::optional<WorldFilter> onlyWorld;
    if (serverUpdate)
        onlyWorld.emplace(clientInterfaces, engineInterfaces.getEngine().getMaxClients());

    for (int i = 1; i <= engineInterfaces.getEngine().getMaxClients() && i < static_cast<int>(resolverPlayers.size()); i++) {
        const auto entity = csgo::Entity::from(retSpoofGadgets->client, clientInterfaces.getEntityList().getEntity(i));
        if (entity.getPOD() == nullptr || entity.getPOD() == localPlayer.get().getPOD() || entity.getNetworkable().isDormant() || !entity.isAlive())
            continue;
        if (!entity.isOtherEnemy(memory, localPlayer.get())) {
            if (serverUpdate) {
                if (resolverPlayers[i].updates) // was an enemy, or an enemy had this slot
                    resolverPlayers[i] = { };
                watchTeammate(i, entity);
            }
            continue;
        }

        const auto animState = entity.getAnimstate();
        if (!animState)
            continue;

        auto& player = resolverPlayers[i];
        const float eyeYaw = entity.eyeAngles().y;
        if (serverUpdate) {
            const bool moved = player.simulationTime != entity.simulationTime();
            resolver::Input input;
            input.simulationTime = entity.simulationTime();
            input.serverTick = memory.globalVars->tickCount;
            input.tickInterval = memory.globalVars->intervalPerTick;
            input.eyeYaw = eyeYaw;
            input.eyePitch = entity.eyeAngles().x;
            input.lowerBodyYaw = entity.lby();
            input.speed = entity.velocity().length2D();
            input.time = memory.globalVars->realtime;
            input.maxDesync = entity.getMaxDesyncAngle();
            if (const auto weapon = csgo::Entity::from(retSpoofGadgets->client, entity.getActiveWeapon()); weapon.getPOD() != nullptr && weapon.isGun()) {
                input.lastShotTime = weapon.lastShotTime();
                if (const auto weaponData = weapon.getWeaponData())
                    input.cycleTime = weaponData->cycletime;
            }
            input.legsSide = enemyUpdates[i].legsSide(input.simulationTime);
            input.legsWeight = player_profiles::legsWeight(everybodysSigns);
            if (player.active && moved) {
                const auto cover = hiddenSide(engineInterfaces.engineTrace(), *onlyWorld, entity, eyeYaw);
                input.hiddenSide = cover.side;
                input.hiddenDistance = cover.distance;
            }
            if (player.update(input))
                lookForAntiAim(i, entity, player);

            // the slot may belong to somebody else by now
            if (const int userId = player.updates ? resolverUserIds[i] : entity.getUserId(engineInterfaces.getEngine()); userId != resolverUserIds[i]) {
                resolverUserIds[i] = userId;
                watchedUserIds[i] = 0;
                player = { };
                if (const auto profile = profileOf(i)) {
                    if (const auto before = player_profiles::lastUsed(*profile); before.results)
                        player.expect(before);
                    else
                        player.expectLikeOthers(player_profiles::mostCommon(profiles));
                }
                profileWatchers[i] = { };
            }

            watchSettings(i, player);
            continue;
        }

        player.show(backtrack.targetTime(memory, memory.globalVars->currenttime));
        if (!player.leaveAlone(eyeYaw, entity.lby()))
            animState->goalFeetYaw = player.bodyYaw(player.side, eyeYaw, entity.getMaxDesyncAngle());
    }
#endif
}

float Misc::resolverOffset(int entityIndex) noexcept
{
    if (!miscConfig.resolver || entityIndex < 1 || entityIndex > 64 || !resolverPlayers[entityIndex].active)
        return 0.0f;

    const auto entity = csgo::Entity::from(retSpoofGadgets->client, clientInterfaces.getEntityList().getEntity(entityIndex));
    return entity.getPOD() != nullptr ? resolverPlayers[entityIndex].side * entity.getMaxDesyncAngle() : 0.0f;
}

const resolver::Player* Misc::resolvedPlayer(int entityIndex) const noexcept
{
    if (!miscConfig.resolver || entityIndex < 1 || entityIndex > 64 || !resolverPlayers[entityIndex].active)
        return nullptr;
    return &resolverPlayers[entityIndex];
}

// Slots and user ids start again on every server, so nothing about them may stay
void Misc::forgetSlots() noexcept
{
    saveProfiles(); // the game may be closed next
    resolverPlayers.fill({ });
    resolverUserIds = { };
    watchedTeammates.fill({ });
    watchedUserIds = { };
    profilesHere = { };
    profileUserIds = { };
    profileWatchers = { };
    shotTracker.clear();
    incomingShots.clear();
    logMapTotals();
    loggedMap.clear(); // the next server may have the same map
    loggedCheats.fill({ });
    enemyUpdates.fill({ });
    heldShots.clear();
    unknownVoice.fill({ });

    GameData::Lock lock;
    cheat_revealer::players = { };
    profileRows.clear();
    scoreboardOpen = false;
}

void Misc::resetResolver() noexcept
{
    // what was learned about a player's anti-aim stays, it rarely changes between rounds
    shotTracker.clear();
    saveProfiles();
}

bool Misc::eventLogEnabled() noexcept
{
    return miscConfig.eventLog;
}

bool needsShotEvents() noexcept
{
    return miscConfig.eventLog || miscConfig.resolver || miscConfig.playerProfiles || shotReplaySettings().wanted(); // the resolver learns from hits and misses
}

#if IS_WIN32()
// One file for each day, named like 2026-12-25.txt so that they are sorted by date
static std::FILE* openShotLogIn(const std::wstring& folder, const SYSTEMTIME& now) noexcept
{
    wchar_t name[32]{ };
    std::swprintf(name, std::size(name), L"\\%04u-%02u-%02u.txt", now.wYear, now.wMonth, now.wDay);
    // wide paths: a narrow fopen can't open folders with accented letters in the name
    const auto path = folder + name;
    if (const auto file = _wfopen(path.c_str(), L"a"))
        return file;

    std::error_code ec; // the folder isn't there the first time, or was deleted
    if (!std::filesystem::create_directories(folder, ec))
        return nullptr;
    return _wfopen(path.c_str(), L"a");
}

static std::FILE* openShotLog(const SYSTEMTIME& now) noexcept
{
    // Next to the cheat DLL, so a tester only has to look in the folder they loaded it from
    static const std::wstring besideDll = [] {
        HMODULE self{ };
        wchar_t path[MAX_PATH]{ };
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&openShotLog), &self))
            return std::wstring{ };
        if (const auto length = GetModuleFileNameW(self, path, MAX_PATH); length == 0 || length >= MAX_PATH)
            return std::wstring{ };
        std::wstring result{ path };
        result.resize(result.find_last_of(L"\\/") + 1);
        return result + L"logs";
    }();

    if (!besideDll.empty()) {
        if (const auto file = openShotLogIn(besideDll, now))
            return file;
    }

    // only when the DLL's folder can't be written to
    static const std::wstring inDocuments = std::wstring{ UserDocumentsFolderPath{ }.get() } + L"\\" + std::wstring{ brand::folderW } + L"\\logs";
    return openShotLogIn(inDocuments, now);
}
#endif

static std::atomic_bool newDayInShotLog{ false };

bool Misc::logNeedsSettings() noexcept
{
    return newDayInShotLog.exchange(false);
}

static void appendShotLog(const std::string& text) noexcept
{
#if IS_WIN32()
    SYSTEMTIME st{ };
    GetLocalTime(&st);
    if (const auto file = openShotLog(st)) {
        const auto write = [&](const char* line) {
            std::fprintf(file, "[%04u-%02u-%02u %02u:%02u:%02u] %s\n", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, line);
        };
        // After midnight the new file also has to say which version and settings it is about. More than one thread writes.
        static std::atomic<int> lastDay{ 0 };
        const int today = st.wYear * 10000 + st.wMonth * 100 + st.wDay;
        if (const int before = lastDay.exchange(today); before != 0 && before != today) {
            write((std::string{ brand::name } + " " + noriVersion + ", still loaded from the day before").c_str());
            newDayInShotLog = true;
        }
        write(text.c_str());
        std::fclose(file);
    }
#endif
}

void Misc::logEvent(std::string text, const std::string& details) noexcept
{
    if (!miscConfig.eventLog)
        return;

    {
        GameData::Lock lock; // drawn by another thread
        if (eventLogEntries.size() >= 8)
            eventLogEntries.pop_front();
        eventLogEntries.push_back({ memory.globalVars ? memory.globalVars->realtime : 0.0f, text });
    }

    appendShotLog(text + details); // the details would not fit on the screen
}

void Misc::writeToLog(const std::string& text) noexcept
{
    appendShotLog(text);
}

void Misc::shotDebugAim(const AimInfo& aim) noexcept
{
    revolverCocking = false; // the aimbot shoots with it
    currentAim = aim;
}

// a line for every 100 MB more, to see what fills up the game's memory
static void logMemoryUse() noexcept
{
    static ULONGLONG nextCheck = 0;
    static int logged = usedMemory();
    const auto now = GetTickCount64();
    if (now < nextCheck)
        return;
    nextCheck = now + 5000;

    if (const int used = usedMemory(); used >= logged + 100 || used <= logged - 300) {
        logged = used;
        appendShotLog("Memory: game uses " + std::to_string(used) + " of 4096 MB" + (used > 3700 ? ", almost full: restart the game soon" : ""));
    }
}

std::string Misc::nameOf(int entityIndex) const noexcept
{
    csgo::PlayerInfo info{ };
    return engineInterfaces.getEngine().getPlayerInfo(entityIndex, info) ? info.name : "player";
}

std::string Misc::cheatOf(int entityIndex) const noexcept
{
    csgo::PlayerInfo info{ };
    if (!engineInterfaces.getEngine().getPlayerInfo(entityIndex, info))
        return "";
    GameData::Lock lock;
    const auto cheat = cheat_revealer::players.cheatOf(entityIndex, info.userId);
    return cheat ? cheat : "";
}

void Misc::logCheats() noexcept
{
    static float nextLook = 0.0f;
    const auto time = memory.globalVars->realtime;
    if (!miscConfig.eventLog || !miscConfig.cheatRevealer || (time < nextLook && nextLook - time < 2.0f))
        return;
    nextLook = time + 1.0f;

    for (int i = 1; i <= engineInterfaces.getEngine().getMaxClients() && i < static_cast<int>(loggedCheats.size()); ++i) {
        const auto cheat = cheatOf(i);
        csgo::PlayerInfo info{ };
        if (cheat.empty() || !engineInterfaces.getEngine().getPlayerInfo(i, info) || loggedCheats[i] == std::pair{ info.userId, cheat })
            continue;
        loggedCheats[i] = { info.userId, cheat };
        appendShotLog(std::string{ info.name } + " uses " + cheat);
    }
}

static std::string totalsText(const incoming_shots::Totals& totals)
{
    char buffer[256];
    std::snprintf(buffer, sizeof(buffer), "%d shots, %d hits (%d heads), missed: %d resolver, %d spread, %d other | %d kills, %d deaths | shot at %d times, hit %d times (%d heads)",
        totals.shots, totals.hits, totals.heads, totals.resolver, totals.spread, totals.otherMisses, totals.kills, totals.deaths, totals.shotsAtUs, totals.hitsAtUs, totals.headsAtUs);
    return buffer;
}

// A voice message without sound is from a cheat. The log gets some of them, to find out how to recognize it: a few in a
// row and then one every now and then, but none of players whose cheat we know. Returns the cheat if there are signs of one.
const char* Misc::unknownVoiceMessage(int index, const csgo::PlayerInfo& info, const cheat_revealer::VoiceMessage& message) noexcept
{
    if (index < 1 || index >= static_cast<int>(unknownVoice.size()))
        return nullptr;
    auto& player = unknownVoice[index];
    if (player.userId != info.userId)
        player = { .userId = info.userId };

    const char* const cheat = player.neverlose.add(message) ? cheat_revealer::NeverloseSigns::name : nullptr;

    constexpr int inARow = 8, most = 12;
    const float time = memory.globalVars->realtime;
    if (!miscConfig.eventLog || cheat || player.logged >= most || (player.logged >= inARow && std::abs(time - player.lastTime) < 10.0f))
        return cheat;
    if (const auto known = cheatOf(index); !known.empty() && known != cheat_revealer::unknownCheat)
        return cheat;
    ++player.logged;
    player.lastTime = time;
    char buffer[192];
    std::snprintf(buffer, sizeof(buffer), " sent a silent voice message of an unknown cheat: %08X %08X, format %u, %08X %08X %08X, fields %X",
        static_cast<unsigned>(message.xuid >> 32), static_cast<unsigned>(message.xuid), message.format, message.sequenceBytes, message.sectionNumber, message.uncompressedSampleOffset, message.fieldsSet);
    appendShotLog(std::string{ info.name } + buffer);
    return cheat;
}

// What the enemies send, call after every update of the server and before the resolver, which reads their legs from it
void Misc::recordEnemyUpdates(csgo::FrameStage stage) noexcept
{
    if (stage != csgo::FrameStage::NET_UPDATE_END || !(miscConfig.eventLog || miscConfig.resolver) || !localPlayer)
        return;

    for (int i = 1; i <= engineInterfaces.getEngine().getMaxClients() && i < static_cast<int>(enemyUpdates.size()); ++i) {
        const auto entity = csgo::Entity::from(retSpoofGadgets->client, clientInterfaces.getEntityList().getEntity(i));
        if (entity.getPOD() == nullptr || entity.getPOD() == localPlayer.get().getPOD() || entity.getNetworkable().isDormant() || !entity.isAlive() || !entity.isOtherEnemy(memory, localPlayer.get()))
            continue;
        const auto origin = entity.origin();
        enemy_updates::Update update{ .simulationTime = entity.simulationTime(), .yaw = entity.eyeAngles().y, .pitch = entity.eyeAngles().x, .lowerBodyYaw = entity.lby(),
            .x = origin.x, .y = origin.y, .inAir = !entity.isOnGround(), .ducking = (entity.flags() & 2) != 0, .speed = entity.velocity().length2D(), .moveYaw = entity.velocity().toAngle().y };
#if IS_WIN32()
        if (const auto legs = entity.legsLayer()) {
            update.legs = legs->sequence;
            update.legsRate = legs->rate;
            update.legsWeight = legs->weight;
            update.legsCycle = legs->cycle;
            update.strafeWeight = legs[1].weight;
        }
#endif
        update.duckAmount = entity.duckAmount();
        if (const auto weapon = csgo::Entity::from(retSpoofGadgets->client, entity.getActiveWeapon()); weapon.getPOD() != nullptr) {
            if (const auto weaponData = weapon.getWeaponData())
                update.maxSpeed = entity.isScoped() ? weaponData->maxSpeedAlt : weaponData->maxSpeed;
        }
        enemyUpdates[i].add(update, memory.globalVars->intervalPerTick);
    }
}

void Misc::heldBack(const held_shots::Moment& moment) noexcept
{
    if (!miscConfig.eventLog || !localPlayer)
        return;
    const auto target = csgo::Entity::from(retSpoofGadgets->client, clientInterfaces.getEntityList().getEntity(moment.target));
    if (target.getPOD() == nullptr)
        return;
    const auto player = localPlayer.get();
    heldShots.add(moment, { (target.getAbsOrigin() - player.getAbsOrigin()).length(), player.velocity().length2D(), target.velocity().length2D(), target.health(), player.isScoped() },
        memory.globalVars->realtime, memory.globalVars->intervalPerTick);
}

void Misc::logHeldShots() noexcept
{
    while (const auto held = heldShots.next(memory.globalVars->realtime)) {
        if (!miscConfig.eventLog)
            continue;
        char buffer[192];
        std::snprintf(buffer, sizeof(buffer), "Didn't shoot at %s in %.2f s -> ", nameOf(held->target).c_str(), held->last - held->start + memory.globalVars->intervalPerTick);
        std::string line = buffer + held->text();
        std::snprintf(buffer, sizeof(buffer), " | distance %.0f, me: speed %.0f%s | target: %d hp, speed %.0f", held->situation.distance, held->situation.speed, held->situation.scoped ? ", scoped" : "", held->situation.health, held->situation.theirSpeed);
        appendShotLog(line + buffer);
    }
}

void Misc::logRound() noexcept
{
    if (!miscConfig.eventLog)
        return;
    if (!roundTotals.empty())
        appendShotLog("Round over: " + totalsText(roundTotals));
    mapTotals += std::exchange(roundTotals, { });
}

void Misc::logMapTotals() noexcept
{
    mapTotals += std::exchange(roundTotals, { });
    if (miscConfig.eventLog && !mapTotals.empty())
        appendShotLog("Total on " + loggedMap + ": " + totalsText(mapTotals));
    mapTotals = { };
}

float Misc::ping() const noexcept
{
    const auto netChannel = engineInterfaces.getEngine().getNetworkChannel();
    if (!netChannel)
        return 0.0f;
    const auto channel = csgo::NetworkChannel::from(retSpoofGadgets->client, netChannel);
    return channel.getLatency(0) + channel.getLatency(1);
}

// How old the packets are at most which somebody can shoot at, with a high or faked ping
static constexpr float oldestSeen = 0.4f;

// What we and somebody who shot at us did. shotTime is when we heard of it. The server had a packet from our ping ago
// then, and what they saw was older by their ping and their interpolation. Those aren't known, so the packets they may
// have shot at are listed with their age.
std::string Misc::situation(int enemy, float shotTime, const AntiAim& antiAim) const noexcept
{
    if (!localPlayer)
        return "";

    const auto player = localPlayer.get();
    char buffer[256];
    std::snprintf(buffer, sizeof(buffer), " | me: %d hp, speed %.0f%s%s%s", player.health(), player.velocity().length2D(), player.isOnGround() ? "" : ", in air",
        player.flags() & 2 ? ", ducking" : "", player.isScoped() ? ", scoped" : "");
    std::string result = buffer;
    if (const auto weapon = csgo::Entity::from(retSpoofGadgets->client, player.getActiveWeapon()); weapon.getPOD() != nullptr && weapon.isGun()) {
        if (const float ourShot = memory.globalVars->serverTime() - weapon.lastShotTime(); ourShot >= 0.0f && ourShot < 1.0f) {
            std::snprintf(buffer, sizeof(buffer), ", shot %.0f ms ago", ourShot * 1000.0f);
            result += buffer;
        }
    }
    if (autoPeekState.active)
        result += autoPeekState.returning ? ", auto peek going back" : ", auto peek";

    const float latency = ping();
    const auto entity = csgo::Entity::from(retSpoofGadgets->client, clientInterfaces.getEntityList().getEntity(enemy));
    const bool known = entity.getPOD() != nullptr && !entity.getNetworkable().isDormant();
    if (!antiAim.isEnabled()) {
        result += " | anti-aim: off";
    } else {
        result += " | anti-aim, packets they may have shot at (view away from them, body from the view, + is left, s speed, m most the body can turn, d duck in %, a in air, w head turned to a wall, b body in front of the head, h how much of the head the enemy we turned to could hit in %):";
        const auto looks = antiAim.looksBetween(shotTime - latency - oldestSeen, shotTime - latency);
        constexpr std::size_t most = 13;
        for (std::size_t i = 0; i < looks.size() && i < most; ++i) {
            const auto& look = looks[i];
            std::snprintf(buffer, sizeof(buffer), "%s %.0f ms ", i ? "," : "", (shotTime - latency - look.time) * 1000.0f);
            result += buffer;
            if (!look.faked) {
                result += "real angles";
            } else if (known) { // a view of 0 faces them, 180 is the back
                std::snprintf(buffer, sizeof(buffer), "%+.0f %+.0f", ServerBody::wrap(look.viewYaw - (entity.getAbsOrigin() - look.feet).toAngle().y), look.bodyOffset);
                result += buffer;
            } else {
                std::snprintf(buffer, sizeof(buffer), "? %+.0f", look.bodyOffset);
                result += buffer;
            }
            std::snprintf(buffer, sizeof(buffer), " s%.0f m%.0f", look.speed, look.limit);
            result += buffer;
            if (look.duck > 0.0f) {
                std::snprintf(buffer, sizeof(buffer), " d%.0f", look.duck * 100.0f);
                result += buffer;
            }
            if (look.inAir)
                result += " a";
            if (look.behindWall)
                result += " w";
            if (look.behindBody)
                result += " b";
            if (look.headShown >= 0.0f) {
                std::snprintf(buffer, sizeof(buffer), " h%.0f", look.headShown * 100.0f);
                result += buffer;
            }
        }
    }
    if (const std::string_view keys = antiAim.keysInUse(); !keys.empty())
        result += " (" + std::string{ keys } + ")";

    result += " | they:";
    if (known) {
        std::snprintf(buffer, sizeof(buffer), " distance %.0f, eyes %+.0f from the height of ours, speed %.0f%s", (entity.getAbsOrigin() - player.getAbsOrigin()).length(), entity.getEyePosition().z - player.getEyePosition().z, entity.velocity().length2D(), entity.isScoped() ? ", scoped" : "");
        result += buffer;
    } else {
        result += " not seen by us";
    }
    if (const auto cheat = cheatOf(enemy); !cheat.empty())
        result += ", uses " + cheat;
    std::snprintf(buffer, sizeof(buffer), " | ping %.0f ms", latency * 1000.0f);
    return result + buffer;
}

static constexpr const char* hitgroupNames[]{ "generic", "head", "chest", "stomach", "left arm", "right arm", "left leg", "right leg" };

[[nodiscard]] static const char* hitgroupName(int hitgroup) noexcept
{
    return hitgroup >= 1 && hitgroup < static_cast<int>(std::size(hitgroupNames)) ? hitgroupNames[hitgroup] : "body";
}

// grenades, fire and knives
[[nodiscard]] static bool isBullet(std::string_view weapon) noexcept
{
    return weapon != "hegrenade" && weapon != "inferno" && weapon != "molotov" && weapon != "flashbang" && weapon != "smokegrenade" && weapon != "decoy" && weapon.find("knife") == std::string_view::npos && weapon != "bayonet";
}

void Misc::logDamageTaken(const csgo::GameEvent& event, const AntiAim& antiAim) noexcept
{
    if (!miscConfig.eventLog || !localPlayer)
        return;

    const auto engine = engineInterfaces.getEngine();
    if (event.getInt("userid") != localPlayer.get().getUserId(engine))
        return;
    const int attacker = engine.getPlayerForUserID(event.getInt("attacker"));
    if (attacker <= 0 || attacker == localPlayer.get().getNetworkable().index())
        return; // fell down or hurt ourselves

    const std::string weapon = event.getString("weapon");
    const int hitgroup = event.getInt("hitgroup");
    const auto time = memory.globalVars->realtime;
    if (isBullet(weapon)) {
        if (incomingShots.hurt(attacker, time)) {
            ++roundTotals.shotsAtUs;
            ++roundTotals.hitsAtUs;
            roundTotals.headsAtUs += hitgroup == 1;
        }
    }
    char buffer[128];
    std::snprintf(buffer, sizeof(buffer), " for %d (%s) with %s, %d hp left", event.getInt("dmg_health"), hitgroupName(hitgroup), weapon.c_str(), event.getInt("health"));
    appendShotLog("Hit by " + nameOf(attacker) + buffer + situation(attacker, time, antiAim));
}

void Misc::watchPeek(float work, float search, bool outOfTime, bool stopped, bool cornerLeftOut) noexcept
{
    static lag_watch::Peek peek;
    const auto netChannel = engineInterfaces.getEngine().getNetworkChannel();
    if (!miscConfig.eventLog || !localPlayer || !netChannel) {
        peek = { };
        return;
    }
    // Where this command leads: EnginePrediction has already moved us. Before that, the game smooths the position for the screen.
    const auto origin = localPlayer.get().getAbsOrigin();
    const auto velocity = localPlayer.get().velocity();
    const char* const key = !autoPeekState.active ? nullptr : backtrackPeekHeld() ? "backtrack peek" : "auto peek";
    if (const auto line = peek.update(key, { memory.globalVars->realtime, memory.globalVars->intervalPerTick, work, search, origin.x, origin.y, velocity.x, velocity.y, netChannel->chokedPackets, outOfTime, stopped, cornerLeftOut }))
        appendShotLog(*line);
}

void Misc::logIncomingShots(AntiAim& antiAim) noexcept
{
    logCheats();
    if (miscConfig.eventLog) {
        if (const auto pose = antiAim.newPoseText(); !pose.empty())
            appendShotLog(pose);
    }
    while (const auto shot = incomingShots.nextMiss(memory.globalVars->realtime)) {
        if (!miscConfig.eventLog)
            continue;
        char buffer[128];
        ++roundTotals.shotsAtUs;
        std::snprintf(buffer, sizeof(buffer), " shot at us and missed, about %.0fu or more beside the head%s", shot->beside, shot->stopped ? ", it hit something before us" : "");
        appendShotLog(nameOf(shot->shooter) + buffer + situation(shot->shooter, shot->time, antiAim));
    }
}

// Keeps the enemy where the shot was aimed at. time: of the update it was aimed at, below 0 if at what is on the screen
static int freezeEnemy(const ClientInterfaces& clientInterfaces, const Memory& memory, Backtrack& backtrack, int index, float time, const csgo::Vector& from, const csgo::Vector& aimPoint) noexcept
{
    const auto player = csgo::Entity::from(retSpoofGadgets->client, clientInterfaces.getEntityList().getEntity(index));
    if (!shotReplaySettings().wanted() || index <= 0 || player.getPOD() == nullptr)
        return 0;

    static std::array<csgo::matrix3x4, ShotReplay::maxBones> onScreen; // main thread only
    const csgo::matrix3x4* bones = nullptr;
    if (const auto records = backtrack.getRecords(index); records && time >= 0.0f) {
        const auto record = std::ranges::find_if(*records, [&](const auto& r) { return std::abs(r.simulationTime - time) < memory.globalVars->intervalPerTick * 0.5f; });
        if (record != records->end())
            bones = record->matrix;
    }
    if (!bones && player.setupBones(onScreen.data(), static_cast<int>(onScreen.size()), 0x7FF00, memory.globalVars->currenttime))
        bones = onScreen.data();
    return shotReplay.fired(from, aimPoint, memory.globalVars->realtime, player.getRenderable().getModel(), bones);
}

void Misc::updateShotDebug(const csgo::UserCmd* cmd, bool aimed, Backtrack& backtrack) noexcept
{
    const auto aim = std::exchange(currentAim, std::nullopt);
    logMemoryUse();
    if (!needsShotEvents() || !localPlayer)
        return;

    const auto engine = engineInterfaces.getEngine();
    if (const char* const map = engine.getLevelName(); map && loggedMap != map) {
        loggedMap = map;
        int width = 0, height = 0;
        engine.getScreenSize(width, height);
        char buffer[256];
        const auto number = [this](const char* name) {
            const auto variable = interfaces.getCvar().findVar(name);
            return variable ? csgo::ConVar::from(retSpoofGadgets->client, variable).getFloat() : -1.0f;
        };
        std::snprintf(buffer, sizeof(buffer), "Map: %s, %d player slots, %.0f tick, %dx%d | sv_maxunlag %.2f, no spread %.0f, commands in a packet %.0f, friendly fire %.0f", map, engine.getMaxClients(), 1.0f / memory.globalVars->intervalPerTick, width, height,
            number(csgo::sv_maxunlag), number("weapon_accuracy_nospread"), number("sv_maxusrcmdprocessticks"), number("mp_friendlyfire"));
        appendShotLog(buffer);
    }

    while (const auto miss = shotTracker.nextMiss(memory.globalVars->realtime)) {
        shotReplay.answer(miss->replay, ShotReplay::Result::Missed);
        logMiss(*miss);
    }
    logHeldShots();

    if (!aimed || !aim || !(cmd->buttons & csgo::UserCmd::IN_ATTACK))
        return;

    const auto player = localPlayer.get();
    const auto weapon = csgo::Entity::from(retSpoofGadgets->client, player.getActiveWeapon());
    if (weapon.getPOD() == nullptr || weapon.nextPrimaryAttack() > memory.globalVars->serverTime())
        return; // held down between two shots
    if (Aimbot::freezePeriod(memory))
        return; // the server doesn't fire

    // with fewer frames than ticks several commands are made before the prediction knows about the shot
    static float lastShotTime = 0.0f;
    static csgo::EntityPOD* lastWeapon = nullptr;
    const float sinceLastShot = memory.globalVars->serverTime() - lastShotTime;
    const auto shotWeaponData = weapon.getWeaponData();
    if (lastWeapon == weapon.getPOD() && shotWeaponData && sinceLastShot >= 0.0f && sinceLastShot < shotWeaponData->cycletime * 0.9f)
        return;
    lastShotTime = memory.globalVars->serverTime();
    lastWeapon = weapon.getPOD();

    shot_tracker::Shot shot;
    shot.target = aim->target;
    shot.fireTime = memory.globalVars->realtime;
    shot.eyePosition = player.getEyePosition();
    shot.aimPoint = aim->point;
    shot.resolverOffset = aim->resolverOffset;
    shot.record = aim->record;
    if (const auto resolved = resolvedPlayer(shot.target); resolved && shot.record)
        shot.recordSide = resolved->drawnSide(aim->poseTime);
    shot.body = aim->body;
    shot.sidePoses = aim->sidePoses;

    const auto punch = player.getAimPunch();
    const auto error = Aimbot::calculateRelativeAngle(shot.eyePosition, shot.aimPoint, cmd->viewangles + punch);
    const float errorDegrees = std::hypot(error.x, error.y);
    shot.aimError = shot.aimDistance() * std::tan(Helpers::deg2rad((std::min)(errorDegrees, 89.0f)));

    float targetSpeed = 0.0f;
    int targetHealth = 0;
    float theirShot = -1.0f; // seconds since they fired
    if (const auto target = csgo::Entity::from(retSpoofGadgets->client, clientInterfaces.getEntityList().getEntity(aim->target)); target.getPOD() != nullptr) {
        targetSpeed = target.velocity().length2D();
        targetHealth = target.health();
        if (const auto theirWeapon = csgo::Entity::from(retSpoofGadgets->client, target.getActiveWeapon()); theirWeapon.getPOD() != nullptr && theirWeapon.isGun())
            theirShot = memory.globalVars->serverTime() - theirWeapon.lastShotTime();
    }

    const auto netChannel = engine.getNetworkChannel();
    if (netChannel) {
        const auto channel = csgo::NetworkChannel::from(retSpoofGadgets->client, netChannel);
        shot.latency = channel.getLatency(0) + channel.getLatency(1);
    }
    static constexpr const char* hitboxNames[]{ "head", "neck", "pelvis", "stomach", "lower chest", "chest", "upper chest", "right thigh", "left thigh",
        "right calf", "left calf", "right foot", "left foot", "right hand", "left hand", "right upper arm", "right forearm", "left upper arm", "left forearm" };
    static_assert(std::size(hitboxNames) == static_cast<std::size_t>(Hitbox::Max));
    char buffer[512];
    std::snprintf(buffer, sizeof(buffer),
        " | %s, settings of \"%s\", aimed at %s, damage %.0f, hit chance %.0f%%, over all sides %.0f%%, distance %.0f, fov %.1f, aim off by %.2f deg, inaccuracy %.3f, resolver %+.0f"
        " | me: %d hp, speed %.0f%s%s%s | target: %d hp, speed %.0f | backtrack %d ticks, choked %d, ping %d ms, %.0f fps",
        weaponConfigNames[getWeaponIndex(weapon.itemDefinitionIndex())], weaponConfigNames[aim->weaponIndex],
        aim->hitbox >= 0 && aim->hitbox < static_cast<int>(std::size(hitboxNames)) ? hitboxNames[aim->hitbox] : "?", aim->damage, aim->hitChance, aim->overall, shot.aimDistance(), aim->fov, errorDegrees, weapon.getInaccuracy(), shot.resolverOffset,
        player.health(), player.velocity().length2D(), player.isOnGround() ? "" : ", in air", cmd->buttons & csgo::UserCmd::IN_DUCK ? ", ducking" : "", player.isScoped() ? ", scoped" : "",
        targetHealth, targetSpeed, memory.globalVars->tickCount - cmd->tickCount, netChannel ? netChannel->chokedPackets : 0, GameData::getNetOutgoingLatency(),
        memory.globalVars->absoluteFrameTime > 0.0f ? 1.0f / memory.globalVars->absoluteFrameTime : 0.0f);
    shot.details = buffer;
    if (aim->lookedUp) {
        std::snprintf(buffer, sizeof(buffer), " | at the moment they looked up to shoot, pitch %+.0f", aim->lookedUpPitch);
        shot.details += buffer;
    }
    if (const float time = aim->poseTime >= 0.0f ? aim->poseTime : aim->exactTime; time >= 0.0f) {
        const auto window = backtrack.window(engine, memory, time);
        std::snprintf(buffer, sizeof(buffer), " | age %.0f ms, latency %.0f + %.0f, window left %.0f, on screen %.0f", window.age * 1000.0f, window.latencyToServer * 1000.0f, window.latencyToUs * 1000.0f, window.left * 1000.0f, window.leftOnScreen * 1000.0f);
        shot.details += buffer;
    }
    shot.clockTurnedBack = backtrack.clockTurnedBack(shot.target);
    if (shot.clockTurnedBack)
        shot.details += aim->record ? " | they turned their clock back, shot at an older position" : " | they turned their clock back";
    if (theirShot >= 0.0f && theirShot < 1.0f) {
        std::snprintf(buffer, sizeof(buffer), " | they shot %.0f ms ago", theirShot * 1000.0f);
        shot.details += buffer;
    }
    if (const auto cheat = cheatOf(shot.target); !cheat.empty())
        shot.details += " | they use " + cheat;
    std::string keys;
    for (const auto& [held, name] : { std::pair{ aim->bodyOnly, "body aim" }, { aim->overrideDamage, "damage override" }, { autoPeekState.active && !backtrackPeekHeld(), "auto peek" }, { autoPeekState.active && backtrackPeekHeld(), "backtrack peek" }, { fakeCrouching(), "fake crouch" } }) {
        if (held)
            keys += (keys.empty() ? " | keys: " : ", ") + std::string{ name };
    }
    shot.details += keys;
    if (const auto resolved = resolvedPlayer(shot.target)) {
        std::snprintf(buffer, sizeof(buffer), " | sides right %.0f%%, none %.0f%%, left %.0f%% | stays %.0f%%, switches when shot at %.0f%%, hit %.0f%%, missed %.0f%%, follows the view %.0f%%", resolved->probability[0] * 100.0f, resolved->probability[1] * 100.0f, resolved->probability[2] * 100.0f,
            resolved->believed[resolver::Stays] * 100.0f, resolved->believed[resolver::SwitchesWhenShotAt] * 100.0f, resolved->believed[resolver::SwitchesWhenHit] * 100.0f,
            resolved->believed[resolver::SwitchesWhenMissed] * 100.0f, resolved->believed[resolver::FollowsView] * 100.0f);
        shot.details += buffer;
        // what could be seen of them before this shot, to find out later what each sign is worth
        const auto signs = resolved->signs();
        const auto sideName = [](int side) { return side > 0 ? "left" : side < 0 ? "right" : "-"; };
        std::snprintf(buffer, sizeof(buffer), " | signs: lower body %s, wall %s %.0fu, view jump %+.0f%s, shot %d at them, %d results from before",
            sideName(signs.lowerBody), sideName(signs.hidden), signs.hiddenDistance, signs.viewJump, resolved->viewInMiddle() ? ", view in the middle of three or more places" : "", resolved->shotsFired() + 1, resolved->resultsFromBefore());
        shot.details += buffer;
        if (signs.legs) {
            const auto& all = everybodysSigns;
            std::snprintf(buffer, sizeof(buffer), ", legs %s %.1fs ago (weight %.2f, so far right when we aimed there %d of %d, when we aimed elsewhere we were right %d of %d)",
                sideName(signs.legs), signs.legsAge, player_profiles::legsWeight(all), all.legs.agreed, all.legs.agreed + all.legs.against, all.legsOther.agreed, all.legsOther.agreed + all.legsOther.against);
            shot.details += buffer;
        }
        if (!shot.record) { // at an old position the body was where it was back then
            shot.signs = signs;
            shot.resolverSide = resolved->side;
        }
        // the bullet has to get to them and their answer to us; their ping isn't known, so take it to be like ours
        resolverPlayers[shot.target].shotFired(shot.fireTime, shot.fireTime + shot.latency * 2.0f + 0.03f, aim->poseTime);
    }
    if (miscConfig.eventLog && shot.target > 0 && shot.target < static_cast<int>(enemyUpdates.size())) {
        if (const auto held = heldShots.fired(shot.target, shot.fireTime))
            shot.details += " | not earlier because: " + held->text();
        if (const auto target = csgo::Entity::from(retSpoofGadgets->client, clientInterfaces.getEntityList().getEntity(shot.target)); target.getPOD() != nullptr) {
            // the time the server goes back to for this command
            const float time = aim->poseTime >= 0.0f ? aim->poseTime : aim->exactTime >= 0.0f ? aim->exactTime : aim->serverTime;
            shot.details += enemyUpdates[shot.target].text(time, (player.getAbsOrigin() - target.getAbsOrigin()).toAngle().y, memory.globalVars->intervalPerTick);
        }
    }
    shot.replay = freezeEnemy(clientInterfaces, memory, backtrack, shot.target, aim->poseTime >= 0.0f ? aim->poseTime : aim->exactTime, shot.eyePosition, shot.aimPoint);
    shotTracker.fired(std::move(shot));
}

void Misc::logMiss(const shot_tracker::Shot& shot) noexcept
{
    const auto name = nameOf(shot.target);
    char buffer[256];
    const auto reason = shot_tracker::missReason(shot);
    ++roundTotals.shots;
    ++(reason == shot_tracker::MissReason::Resolver ? roundTotals.resolver : reason == shot_tracker::MissReason::Spread ? roundTotals.spread : roundTotals.otherMisses);
    if (reason != shot_tracker::MissReason::AimNotOnTarget && reason != shot_tracker::MissReason::Blocked && resolvedPlayer(shot.target)) {
        const auto fits = shot.resolverFits(0);
        learnFromShot(shot.target, { resolver::fitOfMiss(fits[0]), resolver::fitOfMiss(fits[1]), resolver::fitOfMiss(fits[2]) }, shot.fireTime, false);
        countSigns(shot, fits);
    }
    if (const auto profile = profileOf(shot.target)) {
        ++profile->shots;
        profilesChanged = true;
    }

    switch (reason) {
    case shot_tracker::MissReason::AimNotOnTarget:
        std::snprintf(buffer, sizeof(buffer), "Missed %s -> aim was not on the target yet (%.0fu beside it)", name.c_str(), shot.aimError);
        break;
    case shot_tracker::MissReason::Blocked:
        std::snprintf(buffer, sizeof(buffer), "Missed %s -> blocked at %.0fu (target %.0fu)", name.c_str(), shot.impactDistance, shot.aimDistance());
        break;
    case shot_tracker::MissReason::Spread:
        std::snprintf(buffer, sizeof(buffer), "Missed %s -> spread (%.1fu beside the target)", name.c_str(), shot.missDistance);
        break;
    case shot_tracker::MissReason::ClockTurnedBack:
        std::snprintf(buffer, sizeof(buffer), "Missed %s -> their clock was turned back (%.1fu beside the aim point)", name.c_str(), shot.missDistance);
        break;
    case shot_tracker::MissReason::Resolver:
        if (resolvedPlayer(shot.target))
            std::snprintf(buffer, sizeof(buffer), "Missed %s -> resolver (offset %+.0f deg, %.1fu beside the aim point)", name.c_str(), shot.resolverOffset, shot.missDistance);
        else
            std::snprintf(buffer, sizeof(buffer), "Missed %s -> they were somewhere else (%.1fu beside the aim point)", name.c_str(), shot.missDistance);
        break;
    }
    logEvent(buffer, shot.details);
}

void Misc::shotDebugOnHurt(const csgo::GameEvent& event, Backtrack& backtrack) noexcept
{
    if (!needsShotEvents() || !localPlayer)
        return;

    auto engine = engineInterfaces.getEngine();
    if (event.getInt("attacker") != localPlayer.get().getUserId(engine))
        return;

    const int victim = engine.getPlayerForUserID(event.getInt("userid"));
    if (victim == localPlayer.get().getNetworkable().index())
        return;

    const auto name = nameOf(victim);
    const int hitgroup = event.getInt("hitgroup");

    char buffer[256];
    std::snprintf(buffer, sizeof(buffer), "Hit %s for %d (%s)", name.c_str(), event.getInt("dmg_health"), hitgroupName(hitgroup));

    const std::string_view weapon = event.getString("weapon");
    std::string details = " | " + std::string{ weapon } + ", " + std::to_string(event.getInt("health")) + " hp left";

    if (isBullet(weapon)) { // the others do damage on their own while a shot is on its way
        const auto shot = shotTracker.hurt(memory.globalVars->realtime);
        if (shot) {
            shotReplay.answer(shot->replay, ShotReplay::Result::Hit);
            if (shot->timesHurt == 1) {
                ++roundTotals.shots;
                ++roundTotals.hits;
                roundTotals.heads += hitgroup == 1;
            }
            if (const auto profile = profileOf(victim)) {
                ++profile->shots;
                ++profile->hits;
                profile->heads += hitgroup == 1;
                profilesChanged = true;
            }
            details += shot->details;
            if (shot->target == victim && resolvedPlayer(victim)) {
                const auto fits = shot->resolverFits(hitgroup);
                learnFromShot(victim, fits, shot->fireTime, true);
                countSigns(*shot, fits);
                if (shot->hitUnexpectedPart(hitgroup == 1))
                    details += " | the body was turned differently";
            }
        }
    }
    logEvent(buffer, details);
}

void Misc::shotDebugOnImpact(const csgo::GameEvent& event, const AntiAim& antiAim) noexcept
{
    if (!needsShotEvents() || !localPlayer)
        return;

    const csgo::Vector position{ event.getFloat("x"), event.getFloat("y"), event.getFloat("z") };
    if (event.getInt("userid") == localPlayer.get().getUserId(engineInterfaces.getEngine())) {
        if (const auto shot = shotTracker.impact(position, memory.globalVars->realtime))
            shotReplay.impact(shot->replay, position);
        return;
    }

    if (!miscConfig.eventLog || !localPlayer.get().isAlive())
        return;
    const int shooter = engineInterfaces.getEngine().getPlayerForUserID(event.getInt("userid"));
    const auto entity = csgo::Entity::from(retSpoofGadgets->client, clientInterfaces.getEntityList().getEntity(shooter));
    if (shooter <= 0 || entity.getPOD() == nullptr || entity.getNetworkable().isDormant() || !entity.isOtherEnemy(memory, localPlayer.get()))
        return;

    // moving, we were somewhere else when they shot: take the closest of the places they may have seen us at
    const auto from = entity.getEyePosition();
    const float now = memory.globalVars->realtime;
    auto closest = incoming_shots::pathOf(from, position, localPlayer.get().getAbsOrigin(), localPlayer.get().getEyePosition());
    for (const auto& look : antiAim.looksBetween(now - ping() - oldestSeen, now)) {
        if (const auto path = incoming_shots::pathOf(from, position, look.feet, look.head); path && (!closest || path->besideHead < closest->besideHead))
            closest = path;
    }
    if (closest)
        incomingShots.impact(shooter, *closest, now);
}

void Misc::shotDebugOnDeath(const csgo::GameEvent& event) noexcept
{
    auto engine = engineInterfaces.getEngine();
    const int victim = engine.getPlayerForUserID(event.getInt("userid"));
    shotTracker.targetDied(victim);

    if (!localPlayer)
        return;
    const int attacker = engine.getPlayerForUserID(event.getInt("attacker"));
    const int me = localPlayer.get().getNetworkable().index();
    if (attacker == me && victim != me)
        ++roundTotals.kills;
    if (victim == me)
        ++roundTotals.deaths;
    if (miscConfig.eventLog && victim == me) {
        std::string how;
        for (const auto& [name, text] : { std::pair{ "headshot", "headshot" }, { "noscope", "not scoped" }, { "thrusmoke", "through smoke" }, { "attackerblind", "they were flashed" } }) {
            if (event.getInt(name))
                how += std::string{ ", " } + text;
        }
        if (event.getInt("penetrated"))
            how += ", through a wall";
        if (attacker > 0 && attacker != me) { // could we have been faster?
            const auto look = Aimbot::lastLookAt(attacker);
            const float ago = memory.globalVars->realtime - look.time;
            char buffer[256];
            if (look.time <= 0.0f || ago < 0.0f || ago > 5.0f)
                std::snprintf(buffer, sizeof(buffer), " | the aimbot didn't look at them");
            else
                std::snprintf(buffer, sizeof(buffer), " | the aimbot looked at them %.0f ms ago%s: %s (needs %.0f), wall %.0fu", ago * 1000.0f, look.finished ? "" : ", but not at every wall", look.hittable ? "could be hit" : "nothing to hit", look.needed, look.wall);
            how += buffer;
            if (look.time > 0.0f && look.damageTime > 0.0f && memory.globalVars->realtime - look.damageTime >= 0.0f && memory.globalVars->realtime - look.damageTime < 1.0f) {
                std::snprintf(buffer, sizeof(buffer), ", any damage %.0f ms ago: head %.0f, body %.0f", (memory.globalVars->realtime - look.damageTime) * 1000.0f, look.headDamage, look.bodyDamage);
                how += buffer;
            }
        }
        appendShotLog(attacker > 0 && attacker != me ? "Killed by " + nameOf(attacker) + " with " + event.getString("weapon") + how : "Died without an enemy"); // the hit is in the line before
    }

    if (!miscConfig.playerProfiles)
        return;
    if (attacker == me && victim != me) {
        if (const auto profile = profileOf(victim)) {
            ++profile->kills;
            profilesChanged = true;
        }
    } else if (victim == me && attacker != me) {
        if (const auto profile = profileOf(attacker)) {
            ++profile->deaths;
            profilesChanged = true;
        }
    }
}

[[nodiscard]] static std::filesystem::path profilesPath() noexcept
{
#if IS_WIN32()
    return std::filesystem::path{ UserDocumentsFolderPath{ }.get() } / "nori_players.json"; // the configs folder only has configs
#else
    return { };
#endif
}

static void readProfiles() noexcept
{
    const auto path = profilesPath();
    std::ifstream in{ path };
    if (path.empty())
        return;
    if (!in.good()) {
        // it is there but another program has it open: writing ours would delete everything in it
        std::error_code ec;
        profileFileBlocked = std::filesystem::exists(path, ec);
        return;
    }
    const auto file = json::parse(in, nullptr, false);
    in.close();
    if (!file.is_object()) { // keep it, so it can be repaired
        std::error_code ec;
        std::filesystem::rename(path, path.parent_path() / "nori_players_broken.json", ec);
        return;
    }

    for (const auto& [key, j] : file.items()) {
        const auto id = std::strtoull(key.c_str(), nullptr, 10);
        if (!id || !j.is_object())
            continue;
        profilesFromFile[id] = player_profiles::fromJson(j);
    }
}

static void waitForProfileThread() noexcept
{
    if (profileThread.joinable())
        profileThread.join();
}

template <typename Work>
static void runProfileThread(Work work) noexcept
{
    waitForProfileThread(); // only called when it isn't busy
    profileThreadBusy = true;
    profileThread = std::thread{ [work = std::move(work)]() mutable {
        work();
        profileThreadBusy = false;
    } };
}

// Starts to load the first time. True once they are there
static bool profilesReady() noexcept
{
    if (profilesLoaded)
        return true;
    if (!profilesLoading) {
        static std::chrono::steady_clock::time_point nextTry{ }; // another program may have the file open for a while
        if (const auto now = std::chrono::steady_clock::now(); now < nextTry)
            return false;
        else
            nextTry = now + std::chrono::seconds{ 5 };
        profilesLoading = true;
        runProfileThread(readProfiles);
        return false;
    }
    if (profileThreadBusy)
        return false;
    waitForProfileThread();
    if (profileFileBlocked.exchange(false)) { // try again
        profilesLoading = false;
        return false;
    }
    profiles = std::move(profilesFromFile);
    profilesFromFile = { };
    everybodysSigns = player_profiles::together(profiles);
    profilesLoaded = true;
    return true;
}

static void writeProfiles(const player_profiles::Profiles& profiles) noexcept
{
    const auto path = profilesPath();
    json file = json::object();
    for (const auto& [id, profile] : profiles)
        file[std::to_string(id)] = player_profiles::toJson(profile);

    // first next to it, so a crash can't leave half a file
    auto temporary = path;
#if IS_WIN32()
    temporary += '.' + std::to_string(GetCurrentProcessId()); // another copy of the game may save at the same time
#endif
    temporary += ".tmp";
    std::ofstream out{ temporary };
    out << file.dump(1, ' ', false, json::error_handler_t::replace); // names can have broken characters
    out.close();
    std::error_code ec;
    if (!out.fail())
        std::filesystem::rename(temporary, path, ec);
    if (out.fail() || ec)
        std::filesystem::remove(temporary, ec);
}

void Misc::saveProfiles(bool unloading) noexcept
{
    if (unloading) // the thread must not run any more when our code is gone
        waitForProfileThread();
    if (!profilesChanged || !profilesLoaded || profileThreadBusy || profilesPath().empty()) // if it is busy, the next time
        return;
    profilesChanged = false;
    profilesSavedAt = memory.globalVars->realtime;

    constexpr std::size_t mostPlayers = 20000;
    if (profiles.size() > mostPlayers) {
        profilesHere = { };
        player_profiles::forgetOldest(profiles, mostPlayers - mostPlayers / 10);
    }
    runProfileThread([copy = profiles] { writeProfiles(copy); });
    if (unloading)
        waitForProfileThread();
}

// nullptr for bots, ourselves and if the option is off
player_profiles::Profile* Misc::profileOf(int entityIndex) noexcept
{
    if (!miscConfig.playerProfiles || entityIndex < 1 || entityIndex >= static_cast<int>(profilesHere.size()) || !localPlayer || entityIndex == localPlayer.get().getNetworkable().index())
        return nullptr;

    csgo::PlayerInfo info;
    if (!engineInterfaces.getEngine().getPlayerInfo(entityIndex, info) || info.fakeplayer || info.hltv || !info.xuid)
        return nullptr;
    if (profilesHere[entityIndex] && profileUserIds[entityIndex] == info.userId)
        return profilesHere[entityIndex];

    if (!profilesReady())
        return nullptr;
    auto& profile = profiles[info.xuid];
    const auto now = static_cast<std::int64_t>(std::time(nullptr));
    if (now - profile.lastSeen > 600) // not after a reconnect
        ++profile.matches;
    profile.lastSeen = now;
    profile.name = info.name;
    profilesHere[entityIndex] = &profile; // stays valid, only erase() moves it
    profileUserIds[entityIndex] = info.userId;
    profileWatchers[entityIndex] = { }; // it was about whoever had this slot before
    profilesChanged = true;
    return &profile;
}

void Misc::logChangedSettings(int player) noexcept
{
    const auto profile = profileOf(player);
    if (!profile)
        return;
    const auto& watcher = profileWatchers[player];
    logEvent((profile->name + " changed their anti-aim: " + player_profiles::describe(watcher.look) + ", "
        + player_profiles::nameOf(player_profiles::habitOf(watcher.habits(*profile)))).c_str(), "");
}

// Counts in their profile whether the signs we saw before the shot were right. For the legs it decides how much they count.
void Misc::countSigns(const shot_tracker::Shot& shot, const resolver::Sides& fits) noexcept
{
    if (!shot.signs)
        return;
    if (const auto profile = profileOf(shot.target); profile && player_profiles::count(profile->signs, *shot.signs, shot.resolverSide, fits)) {
        player_profiles::count(everybodysSigns, *shot.signs, shot.resolverSide, fits);
        profilesChanged = true;
    }
}

void Misc::learnFromShot(int player, const resolver::Sides& fits, float fireTime, bool hit) noexcept
{
    resolverPlayers[player].shotResult(fits, fireTime, hit);
    auto& watcher = profileWatchers[player];
    const auto profile = profileOf(player);
    if (!profile || !watcher.known)
        return;

    // a different habit with the same look: they only changed the side
    const bool hadSetup = watcher.current >= 0;
    if (player_profiles::remember(*profile, watcher.look, resolverPlayers[player].habits(), resolverPlayers[player].newResults(), watcher.settled(), static_cast<std::int64_t>(std::time(nullptr)), watcher.current) && hadSetup)
        logChangedSettings(player);
    profilesChanged = true;
}

void Misc::updateProfiles() noexcept
{
    if (unhook)
        return; // already saved

    static float nextUpdate = 0.0f;
    const auto time = memory.globalVars->realtime;
    if (time < nextUpdate && nextUpdate - time < 2.0f)
        return;
    nextUpdate = time + 1.0f;

    if (forgetProfiles && (profilesReady() || !profilesLoading) && !profileThreadBusy) {
        forgetProfiles = false;
        profilesHere = { };
        profileWatchers = { };
        profiles.clear();
        everybodysSigns = { };
        {
            GameData::Lock lock;
            cheat_revealer::players.forget();
        }
        profilesChanged = true;
        saveProfiles();
    }

    std::vector<ProfileRow> rows;
    if (miscConfig.playerProfiles && localPlayer) {
        const auto now = static_cast<std::int64_t>(std::time(nullptr));
        for (int i = 1; i <= engineInterfaces.getEngine().getMaxClients() && i < static_cast<int>(profilesHere.size()); ++i) {
            const auto profile = profileOf(i);
            if (!profile)
                continue;
            profile->lastSeen = now;
            const auto before = std::pair{ profile->antiAim, profile->cheat };
            const bool enemy = resolverUserIds[i] == profileUserIds[i];
            const auto& watched = enemy ? resolverPlayers[i] : watchedTeammates[i];
            if ((enemy || watchedUserIds[i] == profileUserIds[i]) && watched.updates >= 32)
                profile->antiAim = watched.active;
            {
                GameData::Lock lock;
                if (miscConfig.cheatRevealer)
                    cheat_revealer::players.remember(i, profileUserIds[i], profile->cheat);
                if (const auto cheat = cheat_revealer::players.cheatOf(i, profileUserIds[i]); cheat && cheat != cheat_revealer::unknownCheat)
                    profile->cheat = cheat;
            }

            const auto& watcher = profileWatchers[i];
            std::string habit = profile->antiAim ? "anti-aim" : "no anti-aim";
            if (profile->antiAim && watcher.known) {
                habit = player_profiles::describe(watcher.look) + ", " + player_profiles::nameOf(player_profiles::habitOf(watcher.habits(*profile)));
            }

            const int learned = player_profiles::learnedSetups(*profile);
            char numbers[128];
            std::snprintf(numbers, sizeof(numbers), "K/D %d/%d, hit %d of %d, met %dx, %d setup%s learned", profile->kills, profile->deaths, profile->hits, profile->shots, profile->matches, learned, learned == 1 ? "" : "s");
            rows.push_back({ profile->name, (profile->cheat.empty() ? "" : profile->cheat + ", ") + habit, numbers });
            if (before != std::pair{ profile->antiAim, profile->cheat }) // when they were seen last is not worth a write
                profilesChanged = true;
        }

        // the copy for the thread takes a moment with thousands of players, so only while it can't hurt
        if (profilesChanged && !localPlayer.get().isAlive() && std::abs(time - profilesSavedAt) > 60.0f)
            saveProfiles();
    }

    GameData::Lock lock;
    profileRows = std::move(rows);
}

// While the menu or the scoreboard is open
void Misc::profileList() noexcept
{
    if (!miscConfig.playerProfiles || (!gui->isOpen() && !scoreboardOpen))
        return;

    GameData::Lock lock;
    if (profileRows.empty() && !gui->isOpen())
        return;

    if (miscConfig.playerProfilesPos != ImVec2{}) {
        ImGui::SetNextWindowPos(miscConfig.playerProfilesPos);
        miscConfig.playerProfilesPos = {};
    }
    ImGui::SetNextWindowSizeConstraints({ 180.0f, 0.0f }, { 600.0f, 600.0f });
    beginHudWindow("Player profiles", "player profiles", ImGuiWindowFlags_AlwaysAutoResize);
    constexpr std::size_t mostShown = 4; // everybody would cover half of the screen
    for (std::size_t i = 0; i < (std::min)(profileRows.size(), mostShown); ++i) {
        const auto& row = profileRows[i];
        ImGui::TextUnformatted(row.name.c_str());
        ImGui::SameLine();
        ImGui::TextDisabled("%s", row.habit.c_str());
        ImGui::TextDisabled("  %s", row.numbers.c_str());
    }
    if (profileRows.empty())
        ImGui::TextDisabled("No players here");
    ImGui::End();
}

void Misc::drawEventLog(ImDrawList* drawList) noexcept
{
    if (!miscConfig.eventLog || !drawList || !memory.globalVars)
        return;

    const auto entries = [] {
        GameData::Lock lock;
        return eventLogEntries;
    }();

    const float now = memory.globalVars->realtime;
    const ImVec2 display = ImGui::GetIO().DisplaySize;
    float y = display.y * 0.40f;

    for (const auto& entry : entries) {
        const float age = now - entry.time;
        if (age < 0.0f || age > 6.0f)
            continue;
        const int alpha = age < 4.0f ? 255 : static_cast<int>(255.0f * (6.0f - age) / 2.0f);
        if (alpha <= 1)
            continue;

        const ImVec2 textSize = ImGui::CalcTextSize(entry.text.c_str());
        if (y + textSize.y > display.y - 4.0f)
            break;

        // right side, growing downward, newest at the bottom
        const ImVec2 textPos{ display.x - textSize.x - 16.0f, y };
        drawList->AddRectFilled(ImVec2{ textPos.x - 8.0f, y - 2.0f }, ImVec2{ display.x - 8.0f, y + textSize.y + 2.0f }, rice::grey(18, alpha * 7 / 10));
        drawList->AddLine(ImVec2{ display.x - 8.0f, y - 2.0f }, ImVec2{ display.x - 8.0f, y + textSize.y + 2.0f }, rice::grey(214, alpha), 2.0f);
        drawList->AddText(textPos, rice::grey(214, alpha), entry.text.c_str());
        y += textSize.y + 4.0f;
    }
}

bool Misc::fakeCrouching() const noexcept
{
    return miscConfig.fakeCrouch && (!miscConfig.fakeCrouchKey.isSet() || miscConfig.fakeCrouchKey.isDown())
        && localPlayer && localPlayer.get().isAlive() && (localPlayer.get().flags() & 1);
}

float Misc::fakeCrouchViewOffset(const csgo::Vector& eyes) const noexcept
{
    constexpr float standing = 64.0f, crouched = 46.0f;
    if (!fakeCrouching())
        return 0.0f;
    const float offset = std::clamp(localPlayer.get().getAbsOrigin().z + standing - eyes.z, 0.0f, standing - crouched);
    if (offset <= 0.0f)
        return 0.0f;

    // stay below a low ceiling
    csgo::Trace trace;
    engineInterfaces.engineTrace().traceRay({ eyes, eyes + csgo::Vector{ 0.0f, 0.0f, offset }, 6.0f }, 0x400B, WorldFilter{ clientInterfaces, memory.globalVars->maxClients }, trace);
    return offset * trace.fraction;
}

void Misc::fakeCrouch(csgo::UserCmd* cmd) noexcept
{
    if (!fakeCrouching())
        return;

    const auto netChannel = engineInterfaces.getEngine().getNetworkChannel();
    if (!netChannel)
        return;

    // classic fake duck: toggle IN_DUCK inside the choke window, the server only processes the ducked tail command
    cmd->buttons |= csgo::UserCmd::IN_BULLRUSH;
    if (netChannel->chokedPackets >= fake_lag::most / 2)
        cmd->buttons |= csgo::UserCmd::IN_DUCK;
    else
        cmd->buttons &= ~csgo::UserCmd::IN_DUCK;
}

void Misc::antiAfkKick(csgo::UserCmd* cmd) noexcept
{
    if (miscConfig.antiAfkKick && cmd->commandNumber % 2)
        cmd->buttons |= 1 << 27;
}

void Misc::fixAnimationLOD(csgo::FrameStage stage) noexcept
{
#if IS_WIN32()
    // the resolver needs enemies outside of the view to be animated as well
    if ((miscConfig.fixAnimationLOD || miscConfig.resolver) && stage == csgo::FrameStage::RENDER_START) {
        if (!localPlayer)
            return;

        for (int i = 1; i <= engineInterfaces.getEngine().getMaxClients(); i++) {
            const auto entity = csgo::Entity::from(retSpoofGadgets->client, clientInterfaces.getEntityList().getEntity(i));
            if (entity.getPOD() == nullptr || entity.getPOD() == localPlayer.get().getPOD() || entity.getNetworkable().isDormant() || !entity.isAlive()) continue;
            *reinterpret_cast<int*>(std::uintptr_t(entity.getPOD()) + 0xA28) = 0;
            *reinterpret_cast<int*>(std::uintptr_t(entity.getPOD()) + 0xA30) = memory.globalVars->framecount;
        }
    }
#endif
}

// The game only asks listLeavesInBoxHook() again about players who move. The others have to be put in place again when
// the chams change, or they would show up late.
void Misc::updatePlayersBehindWalls(const Chams& chams, csgo::FrameStage stage) noexcept
{
#if IS_WIN32()
    static std::array<bool, 65> shown{ };
    if (stage != csgo::FrameStage::RENDER_START || !localPlayer)
        return;

    for (int i = 1; i <= engineInterfaces.getEngine().getMaxClients() && i < static_cast<int>(shown.size()); ++i) {
        const auto player = csgo::Entity::from(retSpoofGadgets->client, clientInterfaces.getEntityList().getEntity(i));
        if (player.getPOD() == nullptr || player.getNetworkable().isDormant()) {
            shown[i] = false;
            continue;
        }

        if (const bool show = miscConfig.disableModelOcclusion && chams.showThroughWalls(player); std::exchange(shown[i], show) != show)
            clientInterfaces.getLeafSystem().putInPlaceAgain(player.getRenderable());
    }
#endif
}

void Misc::autoPistol(csgo::UserCmd* cmd) noexcept
{
    if (miscConfig.autoPistol && localPlayer) {
        const auto activeWeapon = csgo::Entity::from(retSpoofGadgets->client, localPlayer.get().getActiveWeapon());
        if (activeWeapon.getPOD() != nullptr && activeWeapon.isPistol() && activeWeapon.nextPrimaryAttack() > memory.globalVars->serverTime()) {
            if (activeWeapon.itemDefinitionIndex() == WeaponId::Revolver)
                cmd->buttons &= ~csgo::UserCmd::IN_ATTACK2;
            else
                cmd->buttons &= ~csgo::UserCmd::IN_ATTACK;
        }
    }
}

void Misc::autoReload(csgo::UserCmd* cmd) noexcept
{
    if (miscConfig.autoReload && localPlayer) {
        const auto activeWeapon = csgo::Entity::from(retSpoofGadgets->client, localPlayer.get().getActiveWeapon());
        if (activeWeapon.getPOD() != nullptr && getWeaponIndex(activeWeapon.itemDefinitionIndex()) && !activeWeapon.clip())
            cmd->buttons &= ~(csgo::UserCmd::IN_ATTACK | csgo::UserCmd::IN_ATTACK2);
    }
}

void Misc::revealRanks(csgo::UserCmd* cmd) noexcept
{
    if (miscConfig.revealRanks && cmd->buttons & csgo::UserCmd::IN_SCORE)
        clientInterfaces.getClient().dispatchUserMessage(50, 0, 0, nullptr);
}

void Misc::autoStrafe(csgo::UserCmd* cmd) noexcept
{
    if (!localPlayer || !localPlayer.get().isAlive() || !miscConfig.autoStrafe)
        return;

    if (localPlayer.get().moveType() == MoveType::NOCLIP || localPlayer.get().moveType() == MoveType::LADDER)
        return;

    if (localPlayer.get().isOnGround())
        return;

    // WASD direction relative to the view: W = 0, A = +90 (left), S = 180, D = -90
    const float keyForward = cmd->forwardmove;
    const float keySide = cmd->sidemove;
    const bool hasKeys = keyForward != 0.0f || keySide != 0.0f;

    const float cameraYaw = cmd->viewangles.y; // real camera yaw (before aimbot / anti-aim)

    const auto velocity = localPlayer.get().velocity();
    const float speed = velocity.length2D();

    if (!hasKeys && speed <= 30.0f)
        return; // nothing to steer to or from

    const float keyYaw = hasKeys ? Helpers::rad2deg(std::atan2(-keySide, keyForward)) : 0.0f;
    const float targetYaw = cameraYaw + keyYaw;

    float wishYaw;
    if (speed <= 30.0f) {
        wishYaw = targetYaw; // starting: push straight at the target
    } else {
        const float velocityYaw = Helpers::rad2deg(std::atan2(velocity.y, velocity.x));
        float diff = targetYaw - velocityYaw;
        while (diff > 180.0f)
            diff -= 360.0f;
        while (diff < -180.0f)
            diff += 360.0f;

        // push to the side the target lies on, ~90 degrees off the velocity
        // One tick can add this much speed, but only while the speed along the push is below 30. Pushing exactly so
        // that it reaches 30 gains the most: 90 degrees if the push is strong enough, else a bit more forward.
        float idealAngle = std::clamp(miscConfig.autoStrafeAngle, 30.0f, 90.0f);
        if (idealAngle == 90.0f) {
            static const auto airAccelerate = interfaces.getCvar().findVar(csgo::sv_airaccelerate);
            const auto weapon = csgo::Entity::from(retSpoofGadgets->client, localPlayer.get().getActiveWeapon());
            const auto weaponData = weapon.getPOD() ? weapon.getWeaponData() : nullptr;
            const float maxSpeed = weaponData ? (localPlayer.get().isScoped() ? weaponData->maxSpeedAlt : weaponData->maxSpeed) : 250.0f;
            const float push = airAccelerate ? csgo::ConVar::from(retSpoofGadgets->client, airAccelerate).getFloat() * maxSpeed * memory.globalVars->intervalPerTick : 30.0f;
            idealAngle = Helpers::rad2deg(std::acos(std::clamp((30.0f - push) / speed, 0.0f, 1.0f)));
        }
        wishYaw = velocityYaw + (diff > 0.0f ? idealAngle : -idealAngle);
    }

    // convert the world wish direction into movement input in the real view frame;
    // the movement fix after aimbot / anti-aim re-frames it for the sent angle
    float rel = wishYaw - cameraYaw;
    while (rel > 180.0f)
        rel -= 360.0f;
    while (rel < -180.0f)
        rel += 360.0f;

    cmd->forwardmove = std::cos(Helpers::deg2rad(rel)) * 450.0f;
    cmd->sidemove = -std::sin(Helpers::deg2rad(rel)) * 450.0f;
}

void Misc::removeCrouchCooldown(csgo::UserCmd* cmd) noexcept
{
    if (miscConfig.fastDuck)
        cmd->buttons |= csgo::UserCmd::IN_BULLRUSH;
}

void Misc::moonwalk(csgo::UserCmd* cmd) noexcept
{
    if (miscConfig.moonwalk && localPlayer && localPlayer.get().moveType() != MoveType::LADDER)
        cmd->buttons ^= csgo::UserCmd::IN_FORWARD | csgo::UserCmd::IN_BACK | csgo::UserCmd::IN_MOVELEFT | csgo::UserCmd::IN_MOVERIGHT;
}

void Misc::playHitSound(const csgo::GameEvent& event) noexcept
{
    if (!miscConfig.hitSound)
        return;

    if (!localPlayer)
        return;

    if (const auto localUserId = localPlayer.get().getUserId(engineInterfaces.getEngine()); event.getInt("attacker") != localUserId || event.getInt("userid") == localUserId)
        return;

    static constexpr std::array hitSounds{
        "play physics/metal/metal_solid_impact_bullet2",
        "play buttons/arena_switch_press_02",
        "play training/timer_bell",
        "play physics/glass/glass_impact_bullet1"
    };

    if (static_cast<std::size_t>(miscConfig.hitSound - 1) < hitSounds.size())
        engineInterfaces.getEngine().clientCmdUnrestricted(hitSounds[miscConfig.hitSound - 1]);
    else if (miscConfig.hitSound == 5)
        engineInterfaces.getEngine().clientCmdUnrestricted(("play " + consoleSafe(miscConfig.customHitSound)).c_str());
}

void Misc::killSound(const csgo::GameEvent& event) noexcept
{
    if (!miscConfig.killSound)
        return;

    if (!localPlayer || !localPlayer.get().isAlive())
        return;

    if (const auto localUserId = localPlayer.get().getUserId(engineInterfaces.getEngine()); event.getInt("attacker") != localUserId || event.getInt("userid") == localUserId)
        return;

    static constexpr std::array killSounds{
        "play physics/metal/metal_solid_impact_bullet2",
        "play buttons/arena_switch_press_02",
        "play training/timer_bell",
        "play physics/glass/glass_impact_bullet1"
    };

    if (static_cast<std::size_t>(miscConfig.killSound - 1) < killSounds.size())
        engineInterfaces.getEngine().clientCmdUnrestricted(killSounds[miscConfig.killSound - 1]);
    else if (miscConfig.killSound == 5)
        engineInterfaces.getEngine().clientCmdUnrestricted(("play " + consoleSafe(miscConfig.customKillSound)).c_str());
}

void Misc::purchaseList(const csgo::GameEvent* event) noexcept
{
    static std::mutex mtx;
    std::scoped_lock _{ mtx };

    struct PlayerPurchases {
        int totalCost;
        std::unordered_map<std::string, int> items;
    };

    static std::unordered_map<int, PlayerPurchases> playerPurchases;
    static std::unordered_map<std::string, int> purchaseTotal;
    static int totalCost;

    static auto freezeEnd = 0.0f;

    if (event) {
        switch (fnv::hashRuntime(event->getName())) {
        case fnv::hash("item_purchase"): {
            if (const auto player = csgo::Entity::from(retSpoofGadgets->client, clientInterfaces.getEntityList().getEntity(engineInterfaces.getEngine().getPlayerForUserID(event->getInt("userid")))); player.getPOD() != nullptr && localPlayer && localPlayer.get().isOtherEnemy(memory, player)) {
                if (const auto definition = csgo::EconItemDefinition::from(retSpoofGadgets->client, csgo::ItemSchema::from(retSpoofGadgets->client, memory.itemSystem().getItemSchema()).getItemDefinitionByName(event->getString("weapon"))); definition.getPOD() != nullptr) {
                    auto& purchase = playerPurchases[player.handle()];
                    if (const auto weaponInfo = memory.weaponSystem.getWeaponInfo(definition.getWeaponId())) {
                        purchase.totalCost += weaponInfo->price;
                        totalCost += weaponInfo->price;
                    }
                    const std::string weapon = interfaces.getLocalize().findAsUTF8(definition.getItemBaseName());
                    ++purchaseTotal[weapon];
                    ++purchase.items[weapon];
                }
            }
            break;
        }
        case fnv::hash("round_start"):
            freezeEnd = 0.0f;
            playerPurchases.clear();
            purchaseTotal.clear();
            totalCost = 0;
            break;
        case fnv::hash("round_freeze_end"):
            freezeEnd = memory.globalVars->realtime;
            break;
        }
    } else {
        if (!miscConfig.purchaseList.enabled)
            return;

        if (static const auto mp_buytime = interfaces.getCvar().findVar(csgo::mp_buytime); (!engineInterfaces.getEngine().isInGame() || freezeEnd != 0.0f && memory.globalVars->realtime > freezeEnd + (!miscConfig.purchaseList.onlyDuringFreezeTime ? csgo::ConVar::from(retSpoofGadgets->client, mp_buytime).getFloat() : 0.0f) || playerPurchases.empty() || purchaseTotal.empty()) && !gui->isOpen())
            return;

        ImGui::SetNextWindowSize({ 200.0f, 200.0f }, ImGuiCond_Once);

        beginHudWindow("Purchases", miscConfig.purchaseList.noTitleBar ? nullptr : "purchases");

        if (miscConfig.purchaseList.mode == PurchaseList::Details) {
            GameData::Lock lock;

            StringBuilderStorage<500> stringBuilderStorage;
            for (const auto& [handle, purchases] : playerPurchases) {
                auto stringBuilder = stringBuilderStorage.builder();

                bool printedFirst = false;
                for (const auto& purchasedItem : purchases.items) {
                    if (printedFirst)
                        stringBuilder.put(", ");

                    if (purchasedItem.second > 1)
                        stringBuilder.put(purchasedItem.second, "x ");
                    stringBuilder.put(purchasedItem.first);
                    printedFirst = true;
                }

                if (const auto player = GameData::playerByHandle(handle)) {
                    if (miscConfig.purchaseList.showPrices)
                        ImGui::TextWrapped("%s $%d: %s", player->name.c_str(), purchases.totalCost, stringBuilder.cstring());
                    else
                        ImGui::TextWrapped("%s: %s", player->name.c_str(), stringBuilder.cstring());
                }
            }
        } else if (miscConfig.purchaseList.mode == PurchaseList::Summary) {
            for (const auto& purchase : purchaseTotal)
                ImGui::TextWrapped("%d x %s", purchase.second, purchase.first.c_str());

            if (miscConfig.purchaseList.showPrices && totalCost > 0) {
                ImGui::Separator();
                ImGui::TextWrapped("Total: $%d", totalCost);
            }
        }
        ImGui::End();
    }
}

void Misc::oppositeHandKnife(csgo::FrameStage stage) noexcept
{
    if (stage != csgo::FrameStage::RENDER_START && stage != csgo::FrameStage::RENDER_END)
        return;

    static const auto cl_righthand = csgo::ConVar::from(retSpoofGadgets->client, interfaces.getCvar().findVar(csgo::cl_righthand));
    static bool flipped = false;

    // the game saves this setting, so it always has to go back
    if (std::exchange(flipped, false))
        cl_righthand.setValue(!cl_righthand.getInt());

    if (stage == csgo::FrameStage::RENDER_START && miscConfig.oppositeHandKnife && localPlayer) {
        if (const auto activeWeapon = csgo::Entity::from(retSpoofGadgets->client, localPlayer.get().getActiveWeapon()); activeWeapon.getPOD() != nullptr) {
            if (const auto classId = activeWeapon.getNetworkable().getClientClass()->classId; classId == ClassId::Knife || classId == ClassId::KnifeGG) {
                cl_righthand.setValue(!cl_righthand.getInt());
                flipped = true;
            }
        }
    }
}

static std::vector<std::uint64_t> reportedPlayers;
static int reportbotRound;

static void generateReportString(StringBuilder& builder)
{
    if (miscConfig.reportbot.textAbuse)
        builder.put("textabuse,");
    if (miscConfig.reportbot.griefing)
        builder.put("grief,");
    if (miscConfig.reportbot.wallhack)
        builder.put("wallhack,");
    if (miscConfig.reportbot.aimbot)
        builder.put("aimbot,");
    if (miscConfig.reportbot.other)
        builder.put("speedhack,");
}

[[nodiscard]] static bool isPlayerReported(std::uint64_t xuid)
{
    return std::ranges::find(std::as_const(reportedPlayers), xuid) != reportedPlayers.cend();
}

[[nodiscard]] static std::vector<std::uint64_t> getXuidsOfCandidatesToBeReported(const csgo::Engine& engine, const ClientInterfaces& clientInterfaces, const OtherInterfaces& interfaces, const Memory& memory)
{
    std::vector<std::uint64_t> xuids;

    for (int i = 1; i <= engine.getMaxClients(); ++i) {
        const auto entity = csgo::Entity::from(retSpoofGadgets->client, clientInterfaces.getEntityList().getEntity(i));
        if (entity.getPOD() == 0 || entity.getPOD() == localPlayer.get().getPOD())
            continue;

        if (miscConfig.reportbot.target != 2 && (localPlayer.get().isOtherEnemy(memory, entity) ? miscConfig.reportbot.target != 0 : miscConfig.reportbot.target != 1))
            continue;

        if (csgo::PlayerInfo playerInfo; engine.getPlayerInfo(i, playerInfo) && !playerInfo.fakeplayer)
            xuids.push_back(playerInfo.xuid);
    }

    return xuids;
}

void Misc::runReportbot() noexcept
{
    if (!miscConfig.reportbot.enabled)
        return;

    if (!localPlayer)
        return;

    static auto lastReportTime = 0.0f;

    if (lastReportTime + miscConfig.reportbot.delay > memory.globalVars->realtime)
        return;

    if (reportbotRound >= miscConfig.reportbot.rounds)
        return;

    StringBuilderStorage<100> stringBuilderStorage;
    for (const auto& xuid : getXuidsOfCandidatesToBeReported(engineInterfaces.getEngine(), clientInterfaces, interfaces, memory)) {
        if (isPlayerReported(xuid))
            continue;

        auto stringBuilder = stringBuilderStorage.builder();
        generateReportString(stringBuilder);
        if (const auto report = stringBuilder.cstring(); report[0] != '\0') {
            submitReport(LINUX_ARGS(nullptr,) std::to_string(xuid).c_str(), report);
            lastReportTime = memory.globalVars->realtime;
            reportedPlayers.push_back(xuid);
            return;
        }
    }

    reportedPlayers.clear();
    ++reportbotRound;
}

void Misc::resetReportbot() noexcept
{
    reportbotRound = 0;
    reportedPlayers.clear();
}

void Misc::preserveKillfeed(bool roundStart) noexcept
{
    if (!miscConfig.preserveKillfeed.enabled)
        return;

    static auto nextUpdate = 0.0f;

    if (roundStart) {
        nextUpdate = memory.globalVars->realtime + 10.0f;
        return;
    }

    if (nextUpdate > memory.globalVars->realtime)
        return;

    nextUpdate = memory.globalVars->realtime + 2.0f;

    const auto deathNotice = std::uintptr_t(memory.findHudElement(memory.hud, "CCSGO_HudDeathNotice"));
    if (!deathNotice)
        return;

    const auto deathNoticePanel = csgo::UIPanel::from(retSpoofGadgets->client, (*(csgo::UIPanelPOD**)(*reinterpret_cast<std::uintptr_t*>(deathNotice WIN32_LINUX(-20 + 88, -32 + 128)) + sizeof(std::uintptr_t))));

    const auto childPanelCount = deathNoticePanel.getChildCount();

    for (int i = 0; i < childPanelCount; ++i) {
        const auto childPointer = deathNoticePanel.getChild(i);
        if (!childPointer)
            continue;

        const auto child = csgo::UIPanel::from(retSpoofGadgets->client, childPointer);
        if (child.hasClass("DeathNotice_Killer") && (!miscConfig.preserveKillfeed.onlyHeadshots || child.hasClass("DeathNoticeHeadShot")))
            child.setAttributeFloat("SpawnTime", memory.globalVars->currenttime);
    }
}

void Misc::voteRevealer(const csgo::GameEvent& event) noexcept
{
    if (!miscConfig.revealVotes)
        return;

    const auto entity = csgo::Entity::from(retSpoofGadgets->client, clientInterfaces.getEntityList().getEntity(event.getInt("entityid")));
    if (entity.getPOD() == nullptr || !entity.isPlayer())
        return;
    
    const auto votedYes = event.getInt("vote_option") == 0;
    const auto isLocal = localPlayer && entity.getPOD() == localPlayer.get().getPOD();
    const char color = votedYes ? '\x06' : '\x07';

    csgo::HudChat::from(retSpoofGadgets->client, memory.clientMode->hudChat).printf(0, " \x0C\u2022Nori\u2022 %c%s\x01 voted %c%s\x01", isLocal ? '\x01' : color, isLocal ? "You" : entity.getPlayerName(interfaces, memory).c_str(), color, votedYes ? "Yes" : "No");
}

void Misc::onVoteStart(const void* data, int size) noexcept
{
    if (!miscConfig.revealVotes)
        return;

    constexpr auto voteName = [](int index) {
        switch (index) {
        case 0: return "Kick";
        case 1: return "Change Level";
        case 6: return "Surrender";
        case 13: return "Start TimeOut";
        default: return "";
        }
    };

    const auto reader = ProtobufReader{ static_cast<const std::uint8_t*>(data), size };
    const auto entityIndex = reader.readInt32(2);

    const auto entity = csgo::Entity::from(retSpoofGadgets->client, clientInterfaces.getEntityList().getEntity(entityIndex));
    if (entity.getPOD() == nullptr || !entity.isPlayer())
        return;

    const auto isLocal = localPlayer && entity.getPOD() == localPlayer.get().getPOD();

    const auto voteType = reader.readInt32(3);
    csgo::HudChat::from(retSpoofGadgets->client, memory.clientMode->hudChat).printf(0, " \x0C\u2022Nori\u2022 %c%s\x01 call vote (\x06%s\x01)", isLocal ? '\x01' : '\x06', isLocal ? "You" : entity.getPlayerName(interfaces, memory).c_str(), voteName(voteType));
}

void Misc::onVotePass() noexcept
{
    if (miscConfig.revealVotes)
        csgo::HudChat::from(retSpoofGadgets->client, memory.clientMode->hudChat).printf(0, " \x0C\u2022Nori\u2022\x01 Vote\x06 PASSED");
}

void Misc::onVoteFailed() noexcept
{
    if (miscConfig.revealVotes)
        csgo::HudChat::from(retSpoofGadgets->client, memory.clientMode->hudChat).printf(0, " \x0C\u2022Nori\u2022\x01 Vote\x07 FAILED");
}

void Misc::drawOffscreenEnemies(ImDrawList* drawList) noexcept
{
    if (!miscConfig.offscreenEnemies.enabled)
        return;

    const auto yaw = Helpers::deg2rad(engineInterfaces.getEngine().getViewAngles().y);

    GameData::Lock lock;
    for (auto& player : GameData::players()) {
        if ((player.dormant && player.fadingAlpha(memory) == 0.0f) || !player.alive || !player.enemy || player.inViewFrustum)
            continue;

        const auto positionDiff = GameData::local().origin - player.origin;

        auto x = std::cos(yaw) * positionDiff.y - std::sin(yaw) * positionDiff.x;
        auto y = std::cos(yaw) * positionDiff.x + std::sin(yaw) * positionDiff.y;
        if (const auto len = std::sqrt(x * x + y * y); len != 0.0f) {
            x /= len;
            y /= len;
        }

        constexpr auto avatarRadius = 13.0f;
        constexpr auto triangleSize = 10.0f;

        const auto pos = ImGui::GetIO().DisplaySize / 2 + ImVec2{ x, y } * 200;
        const auto trianglePos = pos + ImVec2{ x, y } * (avatarRadius + (miscConfig.offscreenEnemies.healthBar.enabled ? 5 : 3));

        Helpers::setAlphaFactor(player.fadingAlpha(memory));
        const auto white = Helpers::calculateColor(255, 255, 255, 255);
        const auto background = Helpers::calculateColor(0, 0, 0, 80);
        const auto color = Helpers::calculateColor(memory.globalVars->realtime, miscConfig.offscreenEnemies.asColor4());
        const auto healthBarColor = miscConfig.offscreenEnemies.healthBar.type == HealthBar::HealthBased ? Helpers::healthColor(std::clamp(player.health / 100.0f, 0.0f, 1.0f)) : Helpers::calculateColor(memory.globalVars->realtime, miscConfig.offscreenEnemies.healthBar.asColor4());
        Helpers::setAlphaFactor(1.0f);

        const ImVec2 trianglePoints[]{
            trianglePos + ImVec2{  0.4f * y, -0.4f * x } * triangleSize,
            trianglePos + ImVec2{  1.0f * x,  1.0f * y } * triangleSize,
            trianglePos + ImVec2{ -0.4f * y,  0.4f * x } * triangleSize
        };

        drawList->AddConvexPolyFilled(trianglePoints, 3, color);
        drawList->AddCircleFilled(pos, avatarRadius + 1, white & IM_COL32_A_MASK, 40);

        const auto texture = player.getAvatarTexture();

        const bool pushTextureId = drawList->_TextureIdStack.empty() || texture != drawList->_TextureIdStack.back();
        if (pushTextureId)
            drawList->PushTextureID(texture);

        const int vertStartIdx = drawList->VtxBuffer.Size;
        drawList->AddCircleFilled(pos, avatarRadius, white, 40);
        const int vertEndIdx = drawList->VtxBuffer.Size;
        ImGui::ShadeVertsLinearUV(drawList, vertStartIdx, vertEndIdx, pos - ImVec2{ avatarRadius, avatarRadius }, pos + ImVec2{ avatarRadius, avatarRadius }, { 0, 0 }, { 1, 1 }, true);

        if (pushTextureId)
            drawList->PopTextureID();

        if (miscConfig.offscreenEnemies.healthBar.enabled) {
            const auto radius = avatarRadius + 2;
            const auto healthFraction = std::clamp(player.health / 100.0f, 0.0f, 1.0f);

            drawList->AddCircle(pos, radius, background, 40, 3.0f);

            const int vertStartIdx = drawList->VtxBuffer.Size;
            if (healthFraction == 1.0f) { // sometimes PathArcTo is missing one top pixel when drawing a full circle, so draw it with AddCircle
                drawList->AddCircle(pos, radius, healthBarColor, 40, 2.0f);
            } else {
                constexpr float pi = std::numbers::pi_v<float>;
                drawList->PathArcTo(pos, radius - 0.5f, pi / 2 - pi * healthFraction, pi / 2 + pi * healthFraction, 40);
                drawList->PathStroke(healthBarColor, false, 2.0f);
            }
            const int vertEndIdx = drawList->VtxBuffer.Size;

            if (miscConfig.offscreenEnemies.healthBar.type == HealthBar::Gradient)
                ImGui::ShadeVertsLinearColorGradientKeepAlpha(drawList, vertStartIdx, vertEndIdx, pos - ImVec2{ 0.0f, radius }, pos + ImVec2{ 0.0f, radius }, rice::green, rice::red);
        }
    }
}

void Misc::autoAccept(const char* soundEntry) noexcept
{
    if (!miscConfig.autoAccept)
        return;

    if (std::strcmp(soundEntry, "UIPanorama.popup_accept_match_beep"))
        return;

    if (const auto idx = memory.registeredPanoramaEvents->find(memory.makePanoramaSymbol("MatchAssistedAccept")); idx != -1) {
        if (const auto eventPtr = FunctionInvoker{ retSpoofGadgets->client, memory.registeredPanoramaEvents->memory[idx].value.makeEvent }(nullptr))
            csgo::UIEngine::from(retSpoofGadgets->client, interfaces.getPanoramaUIEngine().accessUIEngine()).dispatchEvent(eventPtr);
    }

#if IS_WIN32()
    auto window = FindWindowW(L"Valve001", NULL);
    FLASHWINFO flash{ sizeof(FLASHWINFO), window, FLASHW_TRAY | FLASHW_TIMERNOFG, 0, 0 };
    FlashWindowEx(&flash);
    ShowWindow(window, SW_RESTORE);
#endif
}

bool Misc::isPlayingDemoHook(ReturnAddress returnAddress, std::uintptr_t frameAddress) const
{
    return miscConfig.revealMoney && returnAddress == demoOrHLTV && *reinterpret_cast<std::uintptr_t*>(frameAddress + WIN32_LINUX(8, 24)) == money;
}

const csgo::DemoPlaybackParameters* Misc::getDemoPlaybackParametersHook(ReturnAddress returnAddress, const csgo::DemoPlaybackParameters& demoPlaybackParameters) const
{
    if (miscConfig.revealSuspect && returnAddress != demoFileEndReached) {
        static csgo::DemoPlaybackParameters customParams;
        customParams = demoPlaybackParameters;
        customParams.anonymousPlayerIdentity = false;
        return &customParams;
    }

    return &demoPlaybackParameters;
}

std::optional<std::pair<csgo::Vector, csgo::Vector>> Misc::listLeavesInBoxHook(const Chams& chams, ReturnAddress returnAddress, std::uintptr_t frameAddress) const
{
    if (!miscConfig.disableModelOcclusion || returnAddress != insertIntoTree)
        return {};

    const auto info = *reinterpret_cast<csgo::RenderableInfo**>(frameAddress + WIN32_LINUX(0x18, 0x10 + 0x948));
    if (!info || !info->renderable)
        return {};

    struct Dummy : GameClass<Dummy, Dummy> {};
    const auto ent = Dummy::from(retSpoofGadgets->client, reinterpret_cast<Dummy*>(std::uintptr_t(info->renderable) - sizeof(std::uintptr_t))).call<csgo::EntityPOD*, WIN32_LINUX(7, 8)>();
    if (!ent)
        return {};
    // drawing everybody behind walls costs a lot of frames, so only those who can be seen through them
    if (const auto entity = csgo::Entity::from(retSpoofGadgets->client, ent); !entity.isPlayer() || !chams.showThroughWalls(entity))
        return {};

    constexpr float maxCoord = 16384.0f;
    constexpr float minCoord = -maxCoord;
    constexpr csgo::Vector min{ minCoord, minCoord, minCoord };
    constexpr csgo::Vector max{ maxCoord, maxCoord, maxCoord };
    return std::pair{ min, max };
}

bool Misc::hidesChatMessage(csgo::UserMessageType type, int size, const void* data)
{
    using enum csgo::UserMessageType;
    if (!miscConfig.hideSpamChat || unhook || (type != SayText && type != SayText2) || !data || size <= 0)
        return false;

    const ProtobufReader reader{ static_cast<const std::uint8_t*>(data), size };
    const int sender = reader.readInt32(1);
    if (sender < 1 || (localPlayer && localPlayer.get().getNetworkable().index() == sender)) // the server, or us
        return false;

    const auto first = [](const std::vector<std::string>& texts, std::size_t index) { return index < texts.size() ? texts[index] : std::string{ }; };
    const auto name = first(reader.readRepeatedString(type == SayText2 ? 3 : 2), 0);
    const auto written = type == SayText2 ? first(reader.readRepeatedString(4), 1) : std::string{ };
    const auto text = chat_filter::writtenText(name, written);
    static chat_filter::Filter filter;
    return !text.empty() && filter.isSpam(sender, text, memory.globalVars->realtime);
}

void Misc::dispatchUserMessageHook(csgo::UserMessageType type, int size, const void* data)
{
    switch (type) {
    using enum csgo::UserMessageType;
    case VoteStart: return onVoteStart(data, size);
    case VotePass: return onVotePass();
    case VoteFailed: return onVoteFailed();
    default: break;
    }
}

void Misc::updateEventListeners(bool forceRemove) noexcept
{
    static DefaultEventListener listener;
    static bool listenerRegistered = false;

    const bool wanted = miscConfig.purchaseList.enabled && !forceRemove;
    if (wanted && !listenerRegistered) {
        engineInterfaces.getGameEventManager(memory.getEventDescriptor).addListener(&listener, csgo::item_purchase);
        listenerRegistered = true;
    } else if (!wanted && listenerRegistered) {
        engineInterfaces.getGameEventManager(memory.getEventDescriptor).removeListener(&listener);
        listenerRegistered = false;
    }
}

void Misc::updateInput() noexcept
{

}

static bool windowOpen = false;

void Misc::menuBarItem() noexcept
{
    if (ImGui::MenuItem("Misc")) {
        windowOpen = true;
        ImGui::SetWindowFocus("Misc");
        ImGui::SetWindowPos("Misc", { 100.0f, 100.0f });
    }
}

void Misc::tabItem(Visuals& visuals, inventory_changer::InventoryChanger& inventoryChanger, Glow& glow) noexcept
{
    if (ImGui::BeginTabItem("Misc")) {
        drawGUI(visuals, inventoryChanger, glow, true);
        ImGui::EndTabItem();
    }
}

void Misc::drawAccuracyGUI(Config& config, int weaponIndex) noexcept
{
    rice::toggle("Auto stop", &miscConfig.autoStop);
    rice::toggle("Early stop", &miscConfig.earlyStop);
    rice::toggle("Recoil control", &config.aimbot[weaponIndex].recoilControl);
    if (config.aimbot[weaponIndex].recoilControl) {
        rice::row("RCS scale");
        ImGui::SliderFloat("##RCS scale", &config.aimbot[weaponIndex].recoilControlScale, 0.0f, 100.0f, "%.0f%%");
    }
    rice::toggle("Resolver", &miscConfig.resolver);
}

void Misc::drawFakeLagGUI() noexcept
{
    rice::beginGroup("Fake lag", 1);
    rice::toggle("Enabled", &miscConfig.fakeLag);
    if (miscConfig.fakeLag) {
        rice::row("Mode");
        ImGui::Combo("##Mode", &miscConfig.fakeLagMode, "Static\0Adaptive\0Random\0");
        rice::row("Limit");
        ImGui::SliderInt("##Limit", &miscConfig.fakeLagLimit, 1, 14);
    }
    rice::endGroup();
}

void Misc::drawKnifebotGUI() noexcept
{
    rice::beginGroup("Knifebot", 1);
    rice::toggle("Enabled", &miscConfig.knifebot);
    if (miscConfig.knifebot) {
        rice::row("Mode");
        ImGui::Combo("##knifebotMode", &miscConfig.knifebotMode, "Trigger\0Assist\0");
    }
    rice::endGroup();
}

void Misc::drawMainGUI() noexcept
{
    rice::beginColumns();

    rice::beginGroup("Movement", 0);
    rice::toggle("Bunny hop", &miscConfig.bunnyHop);
    rice::toggle("Auto strafe", &miscConfig.autoStrafe);
    if (miscConfig.autoStrafe) {
        rice::row("Strafe angle");
        ImGui::SliderFloat("##Strafe angle", &miscConfig.autoStrafeAngle, 30.0f, 90.0f, miscConfig.autoStrafeAngle < 90.0f ? "%.0f deg" : "auto");
    }
    rice::toggle("Edge Jump", &miscConfig.edgejump);
    ImGui::hotkeyBeside("Edge Jump Key", miscConfig.edgejumpkey);
    rice::toggle("Slowwalk", &miscConfig.slowwalk);
    ImGui::hotkeyBeside("Slowwalk Key", miscConfig.slowwalkKey);
    rice::toggle("Auto peek", &miscConfig.autoPeek);
    ImGui::hotkeyBeside("Auto peek key", miscConfig.autoPeekKey);
    rice::toggle("Backtrack peek", &miscConfig.backtrackPeek);
    ImGui::hotkeyBeside("Backtrack peek key", miscConfig.backtrackPeekKey);
    rice::toggle("Fake crouch", &miscConfig.fakeCrouch);
    ImGui::hotkeyBeside("Fake crouch key", miscConfig.fakeCrouchKey);
    rice::toggle("Fast duck", &miscConfig.fastDuck);
    rice::toggle("Fast Stop", &miscConfig.fastStop);
    rice::toggle("Moonwalk", &miscConfig.moonwalk);
    rice::toggle("Fix movement", &miscConfig.fixMovement);
    rice::endGroup();

    rice::beginGroup("Weapons", 0);
    rice::toggle("Auto pistol", &miscConfig.autoPistol);
    rice::toggle("Auto reload", &miscConfig.autoReload);
    rice::toggle("Quick reload", &miscConfig.quickReload);
    rice::toggle("Prepare revolver", &miscConfig.prepareRevolver);
    ImGui::hotkeyBeside("Prepare revolver Key", miscConfig.prepareRevolverKey);
    rice::toggle("Fast plant", &miscConfig.fastPlant);
    rice::toggle("Opposite Hand Knife", &miscConfig.oppositeHandKnife);
    rice::endGroup();

    rice::beginGroup("Autobuy", 0);
    rice::toggle("Enabled", &miscConfig.autobuy.enabled);
    rice::row("Main weapon");
    ImGui::Combo("##Autobuy main weapon", &miscConfig.autobuy.primary, "None\0SSG 08\0AWP\0Auto sniper\0Rifle\0");
    rice::row("Pistol");
    ImGui::Combo("##Autobuy pistol", &miscConfig.autobuy.pistol, "None\0Deagle\0Dual Berettas\0Five-SeveN / Tec-9\0P250\0");
    rice::toggle("Armor", &miscConfig.autobuy.armor);
    rice::toggle("Molotov", &miscConfig.autobuy.fire);
    rice::toggle("HE grenade", &miscConfig.autobuy.heGrenade);
    rice::toggle("Smoke", &miscConfig.autobuy.smoke);
    rice::toggle("Flashbang", &miscConfig.autobuy.flashbang);
    rice::toggle("Defuse kit", &miscConfig.autobuy.defuseKit);
    rice::toggle("Zeus", &miscConfig.autobuy.zeus);
    rice::endGroup();
    rice::beginGroup("Grenades", 0);
    rice::toggle("Auto nade", &miscConfig.autoNade);
    ImGui::hotkeyBeside("Auto nade key", miscConfig.autoNadeKey);
    if (miscConfig.autoNade) {
        rice::toggle("Use HE", &miscConfig.autoNadeHe);
        rice::toggle("Use molotov", &miscConfig.autoNadeFire);
        rice::row("HE min damage");
        ImGui::SliderInt("##Auto nade min damage", &miscConfig.autoNadeMinDamage, 10, 90);
        miscConfig.autoNadeMinDamage = std::clamp(miscConfig.autoNadeMinDamage, 10, 90);
    }
    rice::toggle("Grenade Prediction", &miscConfig.nadePredict);
    rice::toggle("Super toss", &miscConfig.superToss);
    rice::toggle("Grenade warning", &miscConfig.grenadeWarning);
    rice::endGroup();

    rice::beginGroup("Clan tag", 0);
    rice::toggle("Custom clantag", &miscConfig.customClanTag);
    rice::row("Text");
    ImGui::InputText("##Clan tag", miscConfig.clanTag, sizeof(miscConfig.clanTag));
    rice::row("Animation");
    ImGui::Combo("##Clan tag animation", &miscConfig.clanTagAnimation, "None\0Scroll\0Typewriter\0Decode\0Wave\0Blink\0Own frames\0");
    if (miscConfig.clanTagAnimation != 0) {
        rice::row("Seconds per step");
        ImGui::SliderFloat("##Clan tag speed", &miscConfig.clanTagSpeed, 0.2f, 2.0f, "%.1f");
        miscConfig.clanTagSpeed = std::clamp(miscConfig.clanTagSpeed, 0.2f, 2.0f);
    }
    if (clan_tag::Animation{ miscConfig.clanTagAnimation } == clan_tag::Animation::OwnFrames) {
        rice::label("One frame per line, up to 15 letters");
        ImGui::InputTextMultiline("##Clan tag frames", &miscConfig.clanTagFrames, { -1.0f, 90.0f });
    }
    if (miscConfig.customClanTag) {
        rice::row("Preview");
        const auto preview = clan_tag::frame(clan_tag::Animation{ miscConfig.clanTagAnimation }, miscConfig.clanTag, miscConfig.clanTagFrames, static_cast<unsigned>(memory.globalVars->realtime / miscConfig.clanTagSpeed));
        ImGui::TextUnformatted(preview.c_str());
    }
    rice::toggle("Clock tag", &miscConfig.clocktag);
    rice::endGroup();

    rice::beginGroup("Information", 1);
    rice::toggle("Radar hack", &miscConfig.radarHack);
    rice::toggle("Reveal ranks", &miscConfig.revealRanks);
    rice::toggle("Reveal money", &miscConfig.revealMoney);
    rice::toggle("Reveal suspect", &miscConfig.revealSuspect);
    rice::toggle("Reveal votes", &miscConfig.revealVotes);
    rice::endGroup();

    rice::beginGroup("Chat and name", 1);
    rice::toggle("Kill message", &miscConfig.killMessage);
    rice::row("Message");
    ImGui::InputText("##Kill message", &miscConfig.killMessageString);
    rice::toggle("Hide spam chat", &miscConfig.hideSpamChat);
    rice::toggle("Name stealer", &miscConfig.nameStealer);
    rice::row("Fake ban color");
    ImGui::Combo("##Fake ban color", &miscConfig.banColor, "White\0Red\0Purple\0Green\0Light green\0Turquoise\0Light red\0Gray\0Yellow\0Gray 2\0Light blue\0Gray/Purple\0Blue\0Pink\0Dark orange\0Orange\0");
    rice::row("Fake ban text");
    ImGui::InputText("##Fake ban text", &miscConfig.banText);
    if (rice::button("Setup fake ban"))
        fakeBan(true);
    rice::endGroup();

    rice::beginGroup("Other", 1);
    ImGui::hotkeyRow("Menu Key", miscConfig.menuKey);
    rice::toggle("Anti AFK kick", &miscConfig.antiAfkKick);
    rice::toggle("Auto accept", &miscConfig.autoAccept);
    rice::toggle("Reportbot", &miscConfig.reportbot.enabled);
    ImGui::PushID("Reportbot");
    if (rice::gear())
        ImGui::OpenPopup("");

    if (ImGui::BeginPopup("")) {
        ImGui::PushItemWidth(80.0f);
        ImGui::Combo("Target", &miscConfig.reportbot.target, "Enemies\0Allies\0All\0");
        rice::help("Target");
        ImGui::InputInt("Delay (s)", &miscConfig.reportbot.delay);
        rice::help("Delay (s)");
        miscConfig.reportbot.delay = (std::max)(miscConfig.reportbot.delay, 1);
        ImGui::InputInt("Rounds", &miscConfig.reportbot.rounds);
        rice::help("Rounds");
        miscConfig.reportbot.rounds = (std::max)(miscConfig.reportbot.rounds, 1);
        ImGui::PopItemWidth();
        ImGui::Checkbox("Abusive Communications", &miscConfig.reportbot.textAbuse);
        rice::help("Abusive Communications");
        ImGui::Checkbox("Griefing", &miscConfig.reportbot.griefing);
        rice::help("Griefing");
        ImGui::Checkbox("Wall Hacking", &miscConfig.reportbot.wallhack);
        rice::help("Wall Hacking");
        ImGui::Checkbox("Aim Hacking", &miscConfig.reportbot.aimbot);
        rice::help("Aim Hacking");
        ImGui::Checkbox("Other Hacking", &miscConfig.reportbot.other);
        rice::help("Other Hacking");
        if (ImGui::Button("Reset"))
            Misc::resetReportbot();
        rice::help("Reset");
        ImGui::EndPopup();
    }
    ImGui::PopID();
    rice::toggle("Fix animation LOD", &miscConfig.fixAnimationLOD);
    rice::toggle("Fix tablet signal", &miscConfig.fixTabletSignal);
    rice::toggle("Disable model occlusion", &miscConfig.disableModelOcclusion);
    rice::row("Max angle delta");
    ImGui::SliderFloat("##Max angle delta", &miscConfig.maxAngleDelta, 0.0f, 255.0f, "%.2f");
    if (rice::button("Unhook"))
        unhook = true;
    rice::endGroup();

    rice::endColumns();
}

void Misc::drawInterfaceGUI() noexcept
{
    rice::beginColumns();

    rice::beginGroup("Windows", 0);
    rice::toggle("HUD", &miscConfig.watermark.enabled);
    ImGui::PushID("HUD");
    if (rice::gear())
        ImGui::OpenPopup("");

    if (ImGui::BeginPopup("")) {
        ImGui::Checkbox("Player name", &miscConfig.watermark.showName);
        rice::help("Player name");
        ImGui::SameLine();
        ImGui::Checkbox("FPS", &miscConfig.watermark.showFps);
        rice::help("FPS");
        ImGui::SameLine();
        ImGui::Checkbox("Ping", &miscConfig.watermark.showPing);
        rice::help("Ping");
        ImGui::Checkbox("Clock", &miscConfig.watermark.showTime);
        rice::help("Clock");
        ImGui::SameLine();
        ImGui::Checkbox("Keybinds", &miscConfig.watermark.showBinds);
        rice::help("Keybinds");
        ImGui::Separator();
        ImGuiCustom::colorPicker("Accent", miscConfig.watermark.accent.color.data());
        ImGui::SliderFloat("Opacity", &miscConfig.watermark.opacity, 0.0f, 1.0f, "%.2f");
        rice::help("Opacity");
        ImGui::TextDisabled("Drag the panels while the menu is open.");
        ImGui::EndPopup();
    }
    ImGui::PopID();
    rice::toggle("Spectator list", &miscConfig.spectatorList.enabled);
    ImGui::PushID("Spectator list");
    if (rice::gear())
        ImGui::OpenPopup("");

    if (ImGui::BeginPopup("")) {
        ImGui::Checkbox("No Title Bar", &miscConfig.spectatorList.noTitleBar);
        rice::help("No Title Bar");
        ImGui::EndPopup();
    }
    ImGui::PopID();
    rice::toggle("Cheat revealer", &miscConfig.cheatRevealer);
    rice::toggle("Player profiles", &miscConfig.playerProfiles);
    ImGui::PushID("Player profiles");
    if (rice::gear())
        ImGui::OpenPopup("");
    if (ImGui::BeginPopup("")) {
        if (ImGui::Button("Forget everybody")) {
            forgetProfiles = true;
            ImGui::CloseCurrentPopup();
        }
        rice::help("Forget everybody");
        ImGui::EndPopup();
    }
    ImGui::PopID();
    rice::toggle("Show others I use Nori", &miscConfig.cheatSignature);
    rice::toggle("Purchase List", &miscConfig.purchaseList.enabled);
    ImGui::PushID("Purchase List");
    if (rice::gear())
        ImGui::OpenPopup("");

    if (ImGui::BeginPopup("")) {
        ImGui::SetNextItemWidth(75.0f);
        ImGui::Combo("Mode", &miscConfig.purchaseList.mode, "Details\0Summary\0");
        rice::help("Mode");
        ImGui::Checkbox("Only During Freeze Time", &miscConfig.purchaseList.onlyDuringFreezeTime);
        rice::help("Only During Freeze Time");
        ImGui::Checkbox("Show Prices", &miscConfig.purchaseList.showPrices);
        rice::help("Show Prices");
        ImGui::Checkbox("No Title Bar", &miscConfig.purchaseList.noTitleBar);
        rice::help("No Title Bar");
        ImGui::EndPopup();
    }
    ImGui::PopID();
    ImGuiCustom::colorPicker("Bomb timer", miscConfig.bombTimer);
    rice::toggle("Event log", &miscConfig.eventLog);
    rice::endGroup();

    rice::beginGroup("Crosshair", 0);
    ImGuiCustom::colorPicker("Noscope crosshair", miscConfig.noscopeCrosshair.asColorToggle());
    ImGuiCustom::colorPicker("Recoil crosshair", miscConfig.recoilCrosshair.asColorToggle());
    rice::endGroup();

    rice::beginGroup("Game HUD", 1);
    rice::toggle("Preserve Killfeed", &miscConfig.preserveKillfeed.enabled);
    ImGui::PushID("Preserve Killfeed");
    if (rice::gear())
        ImGui::OpenPopup("");

    if (ImGui::BeginPopup("")) {
        ImGui::Checkbox("Only Headshots", &miscConfig.preserveKillfeed.onlyHeadshots);
        rice::help("Only Headshots");
        ImGui::EndPopup();
    }
    ImGui::PopID();
    rice::toggle("Disable HUD blur", &miscConfig.disablePanoramablur);
    rice::row("Aspect Ratio");
    ImGui::SliderFloat("##Aspect Ratio", &miscConfig.aspectratio, 0.0f, 5.0f, "%.2f");
    rice::endGroup();

    rice::beginGroup("Enemies", 1);
    ImGuiCustom::colorPicker("Offscreen Enemies", miscConfig.offscreenEnemies.asColor4(), &miscConfig.offscreenEnemies.enabled);
    ImGui::PushID("Offscreen Enemies");
    if (rice::gear())
        ImGui::OpenPopup("");

    if (ImGui::BeginPopup("")) {
        ImGui::Checkbox("Health Bar", &miscConfig.offscreenEnemies.healthBar.enabled);
        rice::help("Health Bar");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(95.0f);
        ImGui::Combo("Type", &miscConfig.offscreenEnemies.healthBar.type, "Gradient\0Solid\0Health-based\0");
        rice::help("Type");
        if (miscConfig.offscreenEnemies.healthBar.type == HealthBar::Solid) {
            ImGui::SameLine();
            ImGuiCustom::colorPicker("Color", miscConfig.offscreenEnemies.healthBar.asColor4());
        }
        ImGui::EndPopup();
    }
    ImGui::PopID();
    rice::endGroup();

    rice::beginGroup("Sounds", 1);
    rice::row("Hit Sound");
    ImGui::Combo("##Hit Sound", &miscConfig.hitSound, "None\0Metal\0Gamesense\0Bell\0Glass\0Custom\0");
    if (miscConfig.hitSound == 5) {
        rice::row("Hit Sound filename");
        ImGui::InputText("##Hit Sound filename", &miscConfig.customHitSound);
    }
    rice::row("Kill Sound");
    ImGui::Combo("##Kill Sound", &miscConfig.killSound, "None\0Metal\0Gamesense\0Bell\0Glass\0Custom\0");
    if (miscConfig.killSound == 5) {
        rice::row("Kill Sound filename");
        ImGui::InputText("##Kill Sound filename", &miscConfig.customKillSound);
    }
    rice::endGroup();

    rice::endColumns();
}

void Misc::drawGUI(Visuals& visuals, inventory_changer::InventoryChanger& inventoryChanger, Glow& glow, bool contentOnly) noexcept
{
    if (!contentOnly) {
        if (!windowOpen)
            return;
        ImGui::SetNextWindowSize({ 720.0f, 0.0f });
        ImGui::Begin("Misc", &windowOpen, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize
            | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    }
    drawMainGUI();
    drawInterfaceGUI();

    if (!contentOnly)
        ImGui::End();
}

static void from_json(const json& j, ImVec2& v)
{
    read(j, "X", v.x);
    read(j, "Y", v.y);
}

namespace autobuy
{

using ::to_json; // for bool and int

static void from_json(const json& j, Settings& s)
{
    read(j, "Enabled", s.enabled);
    read(j, "Main weapon", s.primary);
    read(j, "Pistol", s.pistol);
    read(j, "Armor", s.armor);
    read(j, "Molotov", s.fire);
    read(j, "HE grenade", s.heGrenade);
    read(j, "Smoke", s.smoke);
    read(j, "Flashbang", s.flashbang);
    read(j, "Defuse kit", s.defuseKit);
    read(j, "Zeus", s.zeus);
}

static void to_json(json& j, const Settings& o, const Settings& dummy = {})
{
    WRITE("Enabled", enabled);
    WRITE("Main weapon", primary);
    WRITE("Pistol", pistol);
    WRITE("Armor", armor);
    WRITE("Molotov", fire);
    WRITE("HE grenade", heGrenade);
    WRITE("Smoke", smoke);
    WRITE("Flashbang", flashbang);
    WRITE("Defuse kit", defuseKit);
    WRITE("Zeus", zeus);
}

}

static void from_json(const json& j, PurchaseList& pl)
{
    read(j, "Enabled", pl.enabled);
    read(j, "Only During Freeze Time", pl.onlyDuringFreezeTime);
    read(j, "Show Prices", pl.showPrices);
    read(j, "No Title Bar", pl.noTitleBar);
    read(j, "Mode", pl.mode);
}

static void from_json(const json& j, OffscreenEnemies& o)
{
    from_json(j, static_cast<ColorToggle&>(o));

    read<value_t::object>(j, "Health Bar", o.healthBar);
}

static void from_json(const json& j, MiscConfig::SpectatorList& sl)
{
    read(j, "Enabled", sl.enabled);
    read(j, "No Title Bar", sl.noTitleBar);
    read<value_t::object>(j, "Pos", sl.pos);
    read<value_t::object>(j, "Size", sl.size);
}

static void from_json(const json& j, MiscConfig::Watermark& o)
{
    read(j, "Enabled", o.enabled);
    read(j, "Show name", o.showName);
    read(j, "Show fps", o.showFps);
    read(j, "Show ping", o.showPing);
    read(j, "Show time", o.showTime);
    read(j, "Show keybinds", o.showBinds);
    read(j, "Opacity", o.opacity);
    read<value_t::object>(j, "Accent", o.accent);
    read<value_t::object>(j, "Pos", o.pos);
    read<value_t::object>(j, "Keybinds Pos", o.bindsPos);
}

static void from_json(const json& j, PreserveKillfeed& o)
{
    read(j, "Enabled", o.enabled);
    read(j, "Only Headshots", o.onlyHeadshots);
}

static void from_json(const json& j, MiscConfig& m)
{
    read(j, "Menu key", m.menuKey);
    read(j, "Anti AFK kick", m.antiAfkKick);
    read(j, "Auto strafe", m.autoStrafe);
    read(j, "Auto strafe angle", m.autoStrafeAngle);
    read(j, "Auto stop", m.autoStop);
    read(j, "Early stop", m.earlyStop);
    read(j, "Fake lag", m.fakeLag);
    read(j, "Fake lag mode", m.fakeLagMode);
    read(j, "Fake lag limit", m.fakeLagLimit);
    read(j, "Fake crouch", m.fakeCrouch);
    read(j, "Fake crouch key", m.fakeCrouchKey);
    read(j, "Resolver", m.resolver);
    read(j, "Event log", m.eventLog);
    read(j, "Bunny hop", m.bunnyHop);
    read(j, "Custom clan tag", m.customClanTag);
    read(j, "Clock tag", m.clocktag);
    read(j, "Clan tag", m.clanTag, sizeof(m.clanTag));
    if (bool animated = false; !j.contains("Clan tag animation")) { // up to v0.9.26 it could only scroll
        read(j, "Animated clan tag", animated);
        if (animated)
            m.clanTagAnimation = static_cast<int>(clan_tag::Animation::Scroll);
    }
    read(j, "Clan tag animation", m.clanTagAnimation);
    m.clanTagAnimation = std::clamp(m.clanTagAnimation, 0, static_cast<int>(clan_tag::Animation::OwnFrames));
    read(j, "Clan tag speed", m.clanTagSpeed);
    m.clanTagSpeed = std::clamp(m.clanTagSpeed, 0.2f, 2.0f);
    read<value_t::string>(j, "Clan tag frames", m.clanTagFrames);
    read(j, "Fast duck", m.fastDuck);
    read(j, "Moonwalk", m.moonwalk);
    read(j, "Edge Jump", m.edgejump);
    read(j, "Edge Jump Key", m.edgejumpkey);
    read(j, "Slowwalk", m.slowwalk);
    read(j, "Slowwalk key", m.slowwalkKey);
    read(j, "Auto peek", m.autoPeek);
    read(j, "Auto peek key", m.autoPeekKey);
    read(j, "Backtrack peek", m.backtrackPeek);
    read(j, "Backtrack peek key", m.backtrackPeekKey);
    read<value_t::object>(j, "Noscope crosshair", m.noscopeCrosshair);
    read<value_t::object>(j, "Recoil crosshair", m.recoilCrosshair);
    read(j, "Auto pistol", m.autoPistol);
    read(j, "Auto reload", m.autoReload);
    read(j, "Auto accept", m.autoAccept);
    read(j, "Radar hack", m.radarHack);
    read(j, "Reveal ranks", m.revealRanks);
    read(j, "Reveal money", m.revealMoney);
    read(j, "Reveal suspect", m.revealSuspect);
    read(j, "Reveal votes", m.revealVotes);
    read<value_t::object>(j, "Spectator list", m.spectatorList);
    read(j, "Cheat revealer", m.cheatRevealer);
    read(j, "Cheat signature", m.cheatSignature);
    read(j, "Player profiles", m.playerProfiles);
    read<value_t::object>(j, "Player profiles pos", m.playerProfilesPos);
    read<value_t::object>(j, "Watermark", m.watermark);
    read<value_t::object>(j, "Offscreen Enemies", m.offscreenEnemies);
    read(j, "Fix animation LOD", m.fixAnimationLOD);
    read(j, "Fix movement", m.fixMovement);
    read(j, "Recoil control", m.recoilControl);
    read(j, "Recoil control scale", m.recoilControlScale);
    read(j, "Knifebot", m.knifebot);
    read(j, "Knifebot mode", m.knifebotMode);
    read(j, "Disable model occlusion", m.disableModelOcclusion);
    read(j, "Aspect Ratio", m.aspectratio);
    read(j, "Kill message", m.killMessage);
    read<value_t::string>(j, "Kill message string", m.killMessageString);
    read(j, "Name stealer", m.nameStealer);
    read(j, "Hide spam chat", m.hideSpamChat);
    read(j, "Disable HUD blur", m.disablePanoramablur);
    read(j, "Ban color", m.banColor);
    read<value_t::string>(j, "Ban text", m.banText);
    read(j, "Fast plant", m.fastPlant);
    read(j, "Fast Stop", m.fastStop);
    read<value_t::object>(j, "Bomb timer", m.bombTimer);
    read(j, "Quick reload", m.quickReload);
    read(j, "Prepare revolver", m.prepareRevolver);
    read(j, "Prepare revolver key", m.prepareRevolverKey);
    read(j, "Hit sound", m.hitSound);
    read(j, "Quick healthshot key", m.quickHealthshotKey);
    read(j, "Grenade predict", m.nadePredict);
    read(j, "Super toss", m.superToss);
    read(j, "Auto nade", m.autoNade);
    read(j, "Auto nade key", m.autoNadeKey);
    read(j, "Auto nade HE", m.autoNadeHe);
    read(j, "Auto nade molotov", m.autoNadeFire);
    read(j, "Auto nade min damage", m.autoNadeMinDamage);
    read(j, "Grenade warning", m.grenadeWarning);
    read(j, "Fix tablet signal", m.fixTabletSignal);
    read(j, "Max angle delta", m.maxAngleDelta);
    read(j, "Fix tablet signal", m.fixTabletSignal);
    read<value_t::string>(j, "Custom Hit Sound", m.customHitSound);
    read(j, "Kill sound", m.killSound);
    read<value_t::string>(j, "Custom Kill Sound", m.customKillSound);
    read<value_t::object>(j, "Purchase List", m.purchaseList);
    read<value_t::object>(j, "Autobuy", m.autobuy);
    read<value_t::object>(j, "Reportbot", m.reportbot);
    read(j, "Opposite Hand Knife", m.oppositeHandKnife);
    read<value_t::object>(j, "Preserve Killfeed", m.preserveKillfeed);
}

static void from_json(const json& j, MiscConfig::Reportbot& r)
{
    read(j, "Enabled", r.enabled);
    read(j, "Target", r.target);
    read(j, "Delay", r.delay);
    read(j, "Rounds", r.rounds);
    read(j, "Abusive Communications", r.textAbuse);
    read(j, "Griefing", r.griefing);
    read(j, "Wall Hacking", r.wallhack);
    read(j, "Aim Hacking", r.aimbot);
    read(j, "Other Hacking", r.other);
}

static void to_json(json& j, const MiscConfig::Reportbot& o, const MiscConfig::Reportbot& dummy = {})
{
    WRITE("Enabled", enabled);
    WRITE("Target", target);
    WRITE("Delay", delay);
    WRITE("Rounds", rounds);
    WRITE("Abusive Communications", textAbuse);
    WRITE("Griefing", griefing);
    WRITE("Wall Hacking", wallhack);
    WRITE("Aim Hacking", aimbot);
    WRITE("Other Hacking", other);
}

static void to_json(json& j, const PurchaseList& o, const PurchaseList& dummy = {})
{
    WRITE("Enabled", enabled);
    WRITE("Only During Freeze Time", onlyDuringFreezeTime);
    WRITE("Show Prices", showPrices);
    WRITE("No Title Bar", noTitleBar);
    WRITE("Mode", mode);
}

static void to_json(json& j, const ImVec2& o, const ImVec2& dummy = {})
{
    WRITE("X", x);
    WRITE("Y", y);
}

static void to_json(json& j, const OffscreenEnemies& o, const OffscreenEnemies& dummy = {})
{
    to_json(j, static_cast<const ColorToggle&>(o), dummy);

    WRITE("Health Bar", healthBar);
}

static void to_json(json& j, const MiscConfig::SpectatorList& o, const MiscConfig::SpectatorList& dummy = {})
{
    WRITE("Enabled", enabled);
    WRITE("No Title Bar", noTitleBar);

    if (const auto window = ImGui::FindWindowByName("Spectator list")) {
        j["Pos"] = window->Pos;
        j["Size"] = window->SizeFull;
    }
}

static void to_json(json& j, const MiscConfig::Watermark& o, const MiscConfig::Watermark& dummy = {})
{
    WRITE("Enabled", enabled);
    WRITE("Show name", showName);
    WRITE("Show fps", showFps);
    WRITE("Show ping", showPing);
    WRITE("Show time", showTime);
    WRITE("Show keybinds", showBinds);
    WRITE("Opacity", opacity);
    WRITE("Accent", accent);
    WRITE("Pos", pos);
    WRITE("Keybinds Pos", bindsPos);
}

static void to_json(json& j, const PreserveKillfeed& o, const PreserveKillfeed& dummy = {})
{
    WRITE("Enabled", enabled);
    WRITE("Only Headshots", onlyHeadshots);
}

static void to_json(json& j, const MiscConfig& o)
{
    const MiscConfig dummy;

    WRITE("Menu key", menuKey);
    WRITE("Anti AFK kick", antiAfkKick);
    WRITE("Auto strafe", autoStrafe);
    WRITE("Auto strafe angle", autoStrafeAngle);
    WRITE("Auto stop", autoStop);
    WRITE("Early stop", earlyStop);
    WRITE("Fake lag", fakeLag);
    WRITE("Fake lag mode", fakeLagMode);
    WRITE("Fake lag limit", fakeLagLimit);
    WRITE("Fake crouch", fakeCrouch);
    WRITE("Fake crouch key", fakeCrouchKey);
    WRITE("Resolver", resolver);
    WRITE("Event log", eventLog);
    WRITE("Bunny hop", bunnyHop);
    WRITE("Custom clan tag", customClanTag);
    WRITE("Clock tag", clocktag);

    if (o.clanTag[0])
        j["Clan tag"] = o.clanTag;

    WRITE("Clan tag animation", clanTagAnimation);
    WRITE("Clan tag speed", clanTagSpeed);
    WRITE("Clan tag frames", clanTagFrames);
    WRITE("Fast duck", fastDuck);
    WRITE("Moonwalk", moonwalk);
    WRITE("Edge Jump", edgejump);
    WRITE("Edge Jump Key", edgejumpkey);
    WRITE("Slowwalk", slowwalk);
    WRITE("Slowwalk key", slowwalkKey);
    WRITE("Auto peek", autoPeek);
    WRITE("Auto peek key", autoPeekKey);
    WRITE("Backtrack peek", backtrackPeek);
    WRITE("Backtrack peek key", backtrackPeekKey);
    WRITE("Noscope crosshair", noscopeCrosshair);
    WRITE("Recoil crosshair", recoilCrosshair);
    WRITE("Auto pistol", autoPistol);
    WRITE("Auto reload", autoReload);
    WRITE("Auto accept", autoAccept);
    WRITE("Radar hack", radarHack);
    WRITE("Reveal ranks", revealRanks);
    WRITE("Reveal money", revealMoney);
    WRITE("Reveal suspect", revealSuspect);
    WRITE("Reveal votes", revealVotes);
    WRITE("Spectator list", spectatorList);
    WRITE("Cheat revealer", cheatRevealer);
    WRITE("Cheat signature", cheatSignature);
    WRITE("Player profiles", playerProfiles);
    if (const auto window = ImGui::FindWindowByName("Player profiles"))
        j["Player profiles pos"] = window->Pos;
    WRITE("Watermark", watermark);
    WRITE("Offscreen Enemies", offscreenEnemies);
    WRITE("Fix animation LOD", fixAnimationLOD);
    WRITE("Fix movement", fixMovement);
    WRITE("Recoil control", recoilControl);
    WRITE("Recoil control scale", recoilControlScale);
    WRITE("Knifebot", knifebot);
    WRITE("Knifebot mode", knifebotMode);
    WRITE("Disable model occlusion", disableModelOcclusion);
    WRITE("Aspect Ratio", aspectratio);
    WRITE("Kill message", killMessage);
    WRITE("Kill message string", killMessageString);
    WRITE("Name stealer", nameStealer);
    WRITE("Hide spam chat", hideSpamChat);
    WRITE("Disable HUD blur", disablePanoramablur);
    WRITE("Ban color", banColor);
    WRITE("Ban text", banText);
    WRITE("Fast plant", fastPlant);
    WRITE("Fast Stop", fastStop);
    WRITE("Bomb timer", bombTimer);
    WRITE("Quick reload", quickReload);
    WRITE("Prepare revolver", prepareRevolver);
    WRITE("Prepare revolver key", prepareRevolverKey);
    WRITE("Hit sound", hitSound);
    WRITE("Quick healthshot key", quickHealthshotKey);
    WRITE("Grenade predict", nadePredict);
    WRITE("Super toss", superToss);
    WRITE("Auto nade", autoNade);
    WRITE("Auto nade key", autoNadeKey);
    WRITE("Auto nade HE", autoNadeHe);
    WRITE("Auto nade molotov", autoNadeFire);
    WRITE("Auto nade min damage", autoNadeMinDamage);
    WRITE("Grenade warning", grenadeWarning);
    WRITE("Fix tablet signal", fixTabletSignal);
    WRITE("Max angle delta", maxAngleDelta);
    WRITE("Fix tablet signal", fixTabletSignal);
    WRITE("Custom Hit Sound", customHitSound);
    WRITE("Kill sound", killSound);
    WRITE("Custom Kill Sound", customKillSound);
    WRITE("Purchase List", purchaseList);
    WRITE("Autobuy", autobuy);
    WRITE("Reportbot", reportbot);
    WRITE("Opposite Hand Knife", oppositeHandKnife);
    WRITE("Preserve Killfeed", preserveKillfeed);
}

json Misc::toJson() noexcept
{
    json j;
    to_json(j, miscConfig);
    return j;
}

void Misc::fromJson(const json& j) noexcept
{
    from_json(j, miscConfig);
}

void Misc::useThemeColors() noexcept
{
    miscConfig.watermark.accent.recolor(theme::text);
    miscConfig.noscopeCrosshair.asColorToggle().asColor4().recolor(theme::text);
    miscConfig.recoilCrosshair.asColorToggle().asColor4().recolor(theme::text);
    miscConfig.offscreenEnemies.asColor4().recolor(theme::red);
    miscConfig.offscreenEnemies.healthBar.asColor4().recolor(theme::text);
    miscConfig.bombTimer.asColor3() = ColorToggle3{ theme::text }.asColor3();
}

void Misc::resetConfig() noexcept
{
    miscConfig = {};
}
