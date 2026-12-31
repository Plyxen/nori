#pragma once

#include <optional>
#include <array>
#include <string>
#include <vector>

#include <CSGO/Vector.h>

#include "../JsonForward.h"
#include "BulletMath.h"
#include "CheatRevealer.h"
#include "HeldShots.h"
#include "PlayerProfiles.h"
#include "ResolverLogic.h"
#include "../Memory.h"
#include <InventoryChanger/InventoryChanger.h>
#include <Platform/Macros/IsPlatform.h>
#include <Interfaces/ClientInterfaces.h>
#include <Interfaces/OtherInterfaces.h>
#include <RetSpoof/FunctionInvoker.h>
#include <CSGO/Functions.h>
#include <MemorySearch/BytePatternLiteral.h>
#include <MemorySearch/PatternFinder.h>
#include <BytePatterns/ClientPatternFinder.h>
#include <BytePatterns/EnginePatternFinder.h>

namespace csgo { enum class FrameStage; }
namespace csgo { enum class UserMessageType; }
namespace csgo { struct Vector; }
namespace csgo { struct GameEvent; }
namespace csgo { struct PlayerInfo; }

class AntiAim;
class GameEvent;
struct ImDrawList;
class EngineInterfaces;
class Chams;
class Glow;
class Visuals;
class Backtrack;
class Config;
struct DemoPlaybackParameters;

bool needsShotEvents() noexcept;

namespace shot_tracker { struct Shot; }

class KeyBind;

class Misc {
public:
    // what the aimbot aimed at, for the shot log
    struct AimInfo {
        int target = 0;
        csgo::Vector point{ };
        float resolverOffset = 0.0f;
        bool record = false; // at an old position of the player
        float poseTime = -1.0f; // ... from the update with this simulation time
        int hitbox = -1;
        float damage = 0.0f;
        float hitChance = -1.0f; // -1 if it was not calculated
        float overall = 0.0f;    // the same roughly over all sides their body can be on
        bool lookedUp = false;   // at the moment they looked up to shoot, an old position
        float lookedUpPitch = 0.0f; // ... of the pose we have from then
        float fov = 0.0f;
        std::vector<bullet_math::Capsule> body{ }; // the target's hitboxes
        std::array<std::vector<bullet_math::BodyPart>, 3> sidePoses{ }; // see resolver::Sides
        int weaponIndex = 0; // the settings used, see weaponConfigNames
        bool bodyOnly = false; // the key for it was held
        bool overrideDamage = false; // ... this one as well
        float exactTime = -1.0f; // the update aimed at if they jitter, see Pose
        float serverTime = -1.0f; // what the server goes back to otherwise
    };

    Misc(const ClientInterfaces& clientInterfaces, const EngineInterfaces& engineInterfaces, const OtherInterfaces& otherInterfaces, const Memory& memory, const ClientPatternFinder& clientPatternFinder, const EnginePatternFinder& enginePatternFinder);

    bool isRadarHackOn() noexcept;
    bool isMenuKeyPressed() noexcept;
    float maxAngleDelta() noexcept;
    float aspectRatio() noexcept;

    void edgejump(csgo::UserCmd* cmd) noexcept;
    void slowwalk(csgo::UserCmd* cmd) noexcept;
    [[nodiscard]] bool crouchesInGame(const KeyBind& key) const noexcept;
    // call after everything that may shoot or change the movement; viewYaw is the one the movement is relative to
    // backtrackSpot: where an old position of somebody can be hit from, aiming: the aimbot has a target already
    void autoPeek(csgo::UserCmd* cmd, float viewYaw, const std::optional<csgo::Vector>& backtrackSpot, bool aiming) noexcept;
    [[nodiscard]] bool backtrackPeekHeld() const noexcept;
    [[nodiscard]] bool autoPeeking() const noexcept;
    // the safe place to step out from, if the key for it is held and it is time to
    [[nodiscard]] std::optional<csgo::Vector> backtrackPeekStart() const noexcept;
    void drawAutoPeek(ImDrawList* drawList) noexcept;
    // The direction in which a peek leaves the cover, with length 1, or 0 while it isn't known. nullopt without a peek key
    [[nodiscard]] std::optional<csgo::Vector> peekWay() const noexcept;
    void updateClanTag(bool unhooking = false) noexcept;
    void spectatorList() noexcept;
    void cheatsInScoreboard(const csgo::UserCmd* cmd) noexcept;
    void removeCheatsFromScoreboard() noexcept;
    void sendCheatSignature() noexcept;
    void updateProfiles() noexcept;
    void profileList() noexcept;
    void saveProfiles(bool unloading = false) noexcept;
    void voiceMessage(const csgo::VoiceData& message) noexcept;
    void noscopeCrosshair(ImDrawList* drawlist) noexcept;
    void recoilCrosshair(ImDrawList* drawList) noexcept;
    void watermark(const Config& config) noexcept;
    void prepareRevolver(csgo::UserCmd*) noexcept;
    // the attack button is only down to cock it, nothing is fired
    [[nodiscard]] bool isCockingRevolver() const noexcept;
    void fastPlant(csgo::UserCmd*) noexcept;
    void fastStop(csgo::UserCmd*) noexcept;
    void drawBombTimer() noexcept;
    void stealNames() noexcept;
    void disablePanoramablur() noexcept;
    void quickReload(csgo::UserCmd*) noexcept;
    bool changeName(bool, const char*, float) noexcept;
    void bunnyHop(csgo::UserCmd*) noexcept;
    void fakeBan(bool = false) noexcept;
    void nadePredict() noexcept;
    [[nodiscard]] bool isThrowingGrenade() noexcept;
    bool superToss(csgo::UserCmd* cmd) noexcept;
    // true if the view angles are the ones a grenade needs that leaves the hand now
    bool autoNade(csgo::UserCmd* cmd) noexcept;
    void drawAutoNade(ImDrawList* drawList) const noexcept; // what it does, below the crosshair
    void updateGrenadeWarnings() noexcept;
    void drawGrenadeWarnings(ImDrawList* drawList) noexcept;
    void fixTabletSignal() noexcept;
    void killMessage(const csgo::GameEvent& event) noexcept;
    bool fixMovement(csgo::UserCmd* cmd, float yaw, bool force = false) noexcept; // returns true if the movement refers to the angles of the command now
    void recoilControl(csgo::UserCmd* cmd, Config& config) noexcept;
    void autoStop(csgo::UserCmd* cmd, float viewYaw, bool aiming = false) noexcept;
    void slowDown(csgo::UserCmd* cmd, float viewYaw) noexcept;
    [[nodiscard]] bool earlyStopEnabled() const noexcept;
    void fakeLag(const csgo::UserCmd* cmd, bool& sendPacket) noexcept;
    void fakeCrouch(csgo::UserCmd* cmd) noexcept;
    [[nodiscard]] bool fakeCrouching() const noexcept;
    // how far to raise the camera, so that the view stays where it is while the body bobs
    [[nodiscard]] float fakeCrouchViewOffset(const csgo::Vector& eyes) const noexcept;
    void runResolver(Backtrack& backtrack, csgo::FrameStage stage) noexcept;
    float resolverOffset(int entityIndex) noexcept;
    // null if there is nothing to resolve
    const resolver::Player* resolvedPlayer(int entityIndex) const noexcept;
    void resetResolver() noexcept;
    void autobuy() noexcept;
    void autobuyRoundStarted() noexcept;
    void forgetSlots() noexcept;
    void drawAccuracyGUI(Config& config, int weaponIndex) noexcept;
    void drawFakeLagGUI() noexcept;
    void drawKnifebotGUI() noexcept;
    bool eventLogEnabled() noexcept;
    void logEvent(std::string text, const std::string& details = { }) noexcept;
    static void writeToLog(const std::string& text) noexcept; // file only
    [[nodiscard]] static bool logNeedsSettings() noexcept; // true once after a new day began in the log
    void shotDebugAim(const AimInfo& aim) noexcept;
    void updateShotDebug(const csgo::UserCmd* cmd, bool aimed, Backtrack& backtrack) noexcept;
    void shotDebugOnHurt(const csgo::GameEvent& event, Backtrack& backtrack) noexcept;
    void shotDebugOnImpact(const csgo::GameEvent& event, const AntiAim& antiAim) noexcept;
    void shotDebugOnDeath(const csgo::GameEvent& event) noexcept;
    // these are only for the shot log
    void logDamageTaken(const csgo::GameEvent& event, const AntiAim& antiAim) noexcept;
    // What Nori needs for the commands while an auto peek key is held, work and search in ms. Call for every command, at the end.
    void watchPeek(float work, float search, bool outOfTime, bool stopped, bool cornerLeftOut) noexcept;
    void logIncomingShots(const AntiAim& antiAim) noexcept; // the ones that missed us, call for every command
    void logRound() noexcept;
    void recordEnemyUpdates(csgo::FrameStage stage) noexcept;
    void heldBack(const held_shots::Moment& moment) noexcept; // the aimbot could have fired and didn't
    void logMapTotals() noexcept;
    void drawEventLog(ImDrawList* drawList) noexcept;
    void knifebot(csgo::UserCmd* cmd, const csgo::EngineTrace& engineTrace) noexcept;
    void antiAfkKick(csgo::UserCmd* cmd) noexcept;
    void fixAnimationLOD(csgo::FrameStage stage) noexcept;
    void updatePlayersBehindWalls(const Chams& chams, csgo::FrameStage stage) noexcept;
    void autoPistol(csgo::UserCmd* cmd) noexcept;
    void autoReload(csgo::UserCmd* cmd) noexcept;
    void revealRanks(csgo::UserCmd* cmd) noexcept;
    void autoStrafe(csgo::UserCmd* cmd) noexcept;
    void removeCrouchCooldown(csgo::UserCmd* cmd) noexcept;
    void moonwalk(csgo::UserCmd* cmd) noexcept;
    void playHitSound(const csgo::GameEvent& event) noexcept;
    void killSound(const csgo::GameEvent& event) noexcept;
    void purchaseList(const csgo::GameEvent* event = nullptr) noexcept;
    void oppositeHandKnife(csgo::FrameStage stage) noexcept;
    void runReportbot() noexcept;
    void resetReportbot() noexcept;
    void preserveKillfeed(bool roundStart = false) noexcept;
    void voteRevealer(const csgo::GameEvent& event) noexcept;
    void drawOffscreenEnemies(ImDrawList* drawList) noexcept;
    void autoAccept(const char* soundEntry) noexcept;

    bool isPlayingDemoHook(ReturnAddress returnAddress, std::uintptr_t frameAddress) const;
    const csgo::DemoPlaybackParameters* getDemoPlaybackParametersHook(ReturnAddress returnAddress, const csgo::DemoPlaybackParameters& demoPlaybackParameters) const;
    std::optional<std::pair<csgo::Vector, csgo::Vector>> listLeavesInBoxHook(const Chams& chams, ReturnAddress returnAddress, std::uintptr_t frameAddress) const;
    [[nodiscard]] bool hidesChatMessage(csgo::UserMessageType type, int size, const void* data);
    void dispatchUserMessageHook(csgo::UserMessageType type, int size, const void* data);

    void updateEventListeners(bool forceRemove = false) noexcept;
    void updateInput() noexcept;

    // GUI
    void menuBarItem() noexcept;
    void tabItem(Visuals& visuals, inventory_changer::InventoryChanger& inventoryChanger, Glow& glow) noexcept;
    void drawGUI(Visuals& visuals, inventory_changer::InventoryChanger& inventoryChanger, Glow& glow, bool contentOnly) noexcept;
    void drawMainGUI() noexcept;
    void drawInterfaceGUI() noexcept;

    // Config
    json toJson() noexcept;
    void fromJson(const json& j) noexcept;
    void resetConfig() noexcept;
    void useThemeColors() noexcept;

    bool unhook = false; // stays set, everything ends with it

private:
    void logMiss(const shot_tracker::Shot& shot) noexcept;
    void logCheats() noexcept;
    void logHeldShots() noexcept;
    const char* unknownVoiceMessage(int index, const csgo::PlayerInfo& info, const cheat_revealer::VoiceMessage& message) noexcept;
    [[nodiscard]] std::string nameOf(int entityIndex) const noexcept;
    [[nodiscard]] float ping() const noexcept; // seconds, there and back
    void lookForAntiAim(int entityIndex, const csgo::Entity& entity, const resolver::Player& player) noexcept; // call for every update they sent
    [[nodiscard]] std::string cheatOf(int entityIndex) const noexcept; // for the shot log, "" if nothing is known
    [[nodiscard]] std::string situation(int enemy, float shotTime, const AntiAim& antiAim) const noexcept;
    void logChangedSettings(int player) noexcept;
    void watchSettings(int entityIndex, resolver::Player& player) noexcept;
    void watchTeammate(int entityIndex, const csgo::Entity& entity) noexcept;
    void learnFromShot(int player, const resolver::Sides& fits, float fireTime, bool hit) noexcept;
    void countSigns(const shot_tracker::Shot& shot, const resolver::Sides& fits) noexcept;
    player_profiles::Profile* profileOf(int entityIndex) noexcept;
    void onVoteStart(const void* data, int size) noexcept;
    void onVotePass() noexcept;
    void onVoteFailed() noexcept;

    ClientInterfaces clientInterfaces;
    EngineInterfaces engineInterfaces;
    OtherInterfaces interfaces;
    const Memory& memory;
    bool runHudScript(const std::string& script) noexcept;
    void updateScoreboard(const std::string& cheats) noexcept;

    ReturnAddress demoOrHLTV;
    std::uintptr_t money;
    ReturnAddress insertIntoTree;
    ReturnAddress demoFileEndReached;
    FunctionInvoker<csgo::SendClanTag> setClanTag;
    FunctionInvoker<csgo::SubmitReport> submitReport;
};
