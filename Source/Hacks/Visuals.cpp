#include <array>
#include <cstring>
#include <string_view>
#include <utility>
#include <vector>

#include <imgui/imgui.h>
#define IMGUI_DEFINE_MATH_OPERATORS
#include <imgui/imgui_internal.h>

#include "SettingOverride.h"
#include "../ConfigStructs.h"
#include <fnv.h>
#include "../GameData.h"
#include "../Helpers.h"
#include "../Memory.h"
#include "../imguiCustom.h"
#include "../RiceTheme.h"
#include "Visuals.h"
#include "Misc.h"
#include "ShotReplay.h"
#include "WorldFilter.h"

#include <CSGO/PODs/ConVar.h>
#include <CSGO/ConVar.h>
#include <CSGO/Cvar.h>
#include <CSGO/Engine.h>
#include <CSGO/Entity.h>
#include <CSGO/EntityList.h>
#include <CSGO/Constants/ConVarNames.h>
#include <CSGO/Constants/FrameStage.h>
#include <CSGO/Constants/GameEventNames.h>
#include <CSGO/GameEvent.h>
#include <CSGO/GlobalVars.h>
#include <CSGO/Input.h>
#include <CSGO/LocalPlayer.h>
#include <CSGO/Material.h>
#include <CSGO/MaterialSystem.h>
#include <CSGO/ViewRender.h>
#include <CSGO/ViewRenderBeams.h>

#include "../GlobalContext.h"
#include <Interfaces/ClientInterfaces.h>
#include <Config/LoadConfigurator.h>
#include <Config/ResetConfigurator.h>
#include <Config/SaveConfigurator.h>

#include <BytePatterns/ClientPatternFinder.h>

struct VisualsConfig {
    KeyBindToggle zoomKey;
    bool thirdperson{ false };
    KeyBindToggle thirdpersonKey;
    static constexpr int minThirdpersonDistance = 30, maxThirdpersonDistance = 500;
    int thirdpersonDistance{ 150 };
    bool thirdpersonAA{ false };
    int viewmodelFov{ 0 };
    int fov{ 0 };
    int farZ{ 0 };
    int flashReduction{ 0 };
    float brightness{ 0.0f };
    ColorToggle3 world;
    ColorToggle3 sky;
    ColorToggle3 fog{ theme::rgb(24, 24, 26) };
    int fogDistance{ 3500 };
    float fogDensity{ 0.8f };
    bool deagleSpinner{ false };
    int screenEffect{ 0 };
    int hitEffect{ 0 };
    float hitEffectTime{ 0.6f };
    int hitMarker{ 0 };
    float hitMarkerTime{ 0.6f };
    ColorToggle molotovHull{ theme::rgb(222, 127, 137, 0.3f) };
    ShotReplaySettings shotReplay;
} visualsConfig;

const ShotReplaySettings& shotReplaySettings() noexcept
{
    return visualsConfig.shotReplay;
}

static void from_json(const json& j, VisualsConfig& v)
{
    read(j, "Zoom key", v.zoomKey);
    read(j, "Thirdperson", v.thirdperson);
    read(j, "Thirdperson key", v.thirdpersonKey);
    read(j, "Thirdperson distance", v.thirdpersonDistance);
    v.thirdpersonDistance = std::clamp(v.thirdpersonDistance, v.minThirdpersonDistance, v.maxThirdpersonDistance);
    read(j, "Thirdperson AA", v.thirdpersonAA);
    read(j, "Viewmodel FOV", v.viewmodelFov);
    read(j, "FOV", v.fov);
    read(j, "Far Z", v.farZ);
    read(j, "Flash reduction", v.flashReduction);
    read(j, "Brightness", v.brightness);
    read<value_t::object>(j, "World", v.world);
    read<value_t::object>(j, "Sky", v.sky);
    read<value_t::object>(j, "Fog", v.fog);
    read(j, "Fog distance", v.fogDistance);
    read(j, "Fog density", v.fogDensity);
    read(j, "Deagle spinner", v.deagleSpinner);
    read(j, "Screen effect", v.screenEffect);
    read(j, "Hit effect", v.hitEffect);
    read(j, "Hit effect time", v.hitEffectTime);
    read(j, "Hit marker", v.hitMarker);
    read(j, "Hit marker time", v.hitMarkerTime);
    read<value_t::object>(j, "Molotov Hull", v.molotovHull);
    read<value_t::object>(j, "Frozen enemy", v.shotReplay.body);
    read<value_t::object>(j, "Shot line", v.shotReplay.line);
    read<value_t::object>(j, "Hit cross", v.shotReplay.cross);
    read(j, "Frozen time", v.shotReplay.time);
    v.shotReplay.time = std::clamp(v.shotReplay.time, 0.5f, 5.0f);
}

static void to_json(json& j, VisualsConfig& o)
{
    const VisualsConfig dummy;

    WRITE("Zoom key", zoomKey);
    WRITE("Thirdperson", thirdperson);
    WRITE("Thirdperson key", thirdpersonKey);
    WRITE("Thirdperson distance", thirdpersonDistance);
    WRITE("Thirdperson AA", thirdpersonAA);
    WRITE("Viewmodel FOV", viewmodelFov);
    WRITE("FOV", fov);
    WRITE("Far Z", farZ);
    WRITE("Flash reduction", flashReduction);
    WRITE("Brightness", brightness);
    WRITE("World", world);
    WRITE("Sky", sky);
    WRITE("Fog", fog);
    WRITE("Fog distance", fogDistance);
    WRITE("Fog density", fogDensity);
    WRITE("Deagle spinner", deagleSpinner);
    WRITE("Screen effect", screenEffect);
    WRITE("Hit effect", hitEffect);
    WRITE("Hit effect time", hitEffectTime);
    WRITE("Hit marker", hitMarker);
    WRITE("Hit marker time", hitMarkerTime);
    WRITE("Molotov Hull", molotovHull);
    WRITE("Frozen enemy", shotReplay.body);
    WRITE("Shot line", shotReplay.line);
    WRITE("Hit cross", shotReplay.cross);
    WRITE("Frozen time", shotReplay.time);
}

Visuals::Visuals(const Memory& memory, OtherInterfaces interfaces, ClientInterfaces clientInterfaces, EngineInterfaces engineInterfaces, const ClientPatternFinder& clientPatternFinder, const EnginePatternFinder& enginePatternFinder)
    : memory{ memory },
    interfaces{ interfaces },
    clientInterfaces{ clientInterfaces },
    engineInterfaces{ engineInterfaces },
    skyboxChanger{ interfaces.getCvar(), FunctionInvoker<csgo::R_LoadNamedSkys>{ retSpoofGadgets->engine, enginePatternFinder.loadNamedSkys() } },
    postProcessingDisabler{ clientPatternFinder.disablePostProcessing() },
    scopeOverlayRemover{ clientPatternFinder.scopeDust(), clientPatternFinder.scopeArc(), clientPatternFinder.vignette() },
    bulletTracers{ csgo::ViewRenderBeams::from(retSpoofGadgets->client, clientPatternFinder.viewRenderBeams()), clientInterfaces.getEntityList(), engineInterfaces.getEngine(), memory.globalVars },
    cameraThink{ clientPatternFinder.cameraThink() }
#if IS_WIN32()
    , maxFlashAlphaProxy{ retSpoofGadgets->client, clientPatternFinder.maxFlashAlphaProxy() }
#endif
{
#if IS_WIN32()
    scopeOverlayRemover.setLines(clientPatternFinder.scopeSharpLines(), clientPatternFinder.scopeBlurredLines());
#endif
    ResetConfigurator configurator;
    configure(configurator);
}

bool Visuals::isZoomOn() noexcept
{
    return zoom;
}

bool Visuals::overridesScopeZoom() const noexcept
{
    if (!noScopeZoom || !localPlayer || !localPlayer.get().isAlive())
        return false;
    // also while unscoping, when the game is still easing the FOV back; the Zoom key keeps its own FOV
    return localPlayer.get().isScoped() || !(zoom && visualsConfig.zoomKey.isToggled());
}

bool Visuals::isDeagleSpinnerOn() noexcept
{
    return visualsConfig.deagleSpinner;
}

bool Visuals::shouldRemoveFog() noexcept
{
    return noFog && !visualsConfig.fog.enabled;
}

float Visuals::viewModelFov() noexcept
{
    return static_cast<float>(visualsConfig.viewmodelFov);
}

float Visuals::fov() noexcept
{
    return static_cast<float>(visualsConfig.fov);
}

float Visuals::farZ() noexcept
{
    return static_cast<float>(visualsConfig.farZ);
}

void Visuals::inverseRagdollGravity(bool unhooking) noexcept
{
    static const auto ragdollGravity = interfaces.getCvar().findVar(csgo::cl_ragdoll_gravity);
    static SettingOverride<int> setting;
    setting.update(csgo::ConVar::from(retSpoofGadgets->client, ragdollGravity), inverseRagdollGravity_ && !unhooking, -600);
}

// Models with clouds that some maps, like Dust II, Mirage and Nuke, put in front of the skybox
[[nodiscard]] static bool isSkyDome(std::string_view materialName) noexcept
{
    if (!materialName.starts_with("models/props/"))
        return false;
    constexpr std::array parts{ std::string_view{ "/sky_" }, std::string_view{ "skydome" }, std::string_view{ "/dome001" }, std::string_view{ "clouds" } };
    return std::ranges::any_of(parts, [materialName](std::string_view part) { return materialName.find(part) != materialName.npos; });
}

void Visuals::colorWorld(bool unhooking) noexcept
{
    constexpr std::tuple white{ 1.0f, 1.0f, 1.0f };
    const auto colorOf = [&](const ColorToggle3& setting) -> std::tuple<float, float, float> {
        const auto& color = setting.asColor3();
        if (unhooking || !setting.enabled)
            return white;
        if (color.rainbow)
            return rainbowColor(memory.globalVars->realtime, color.rainbowSpeed);
        return { color.color[0], color.color[1], color.color[2] };
    };

    // a rainbow is another color every frame, and going through all materials takes a while
    const auto isRainbow = [](const ColorToggle3& setting) { return setting.enabled && setting.asColor3().rainbow; };
    const float time = memory.globalVars->realtime;
    if (static float nextRainbow = 0.0f; !unhooking && (isRainbow(visualsConfig.world) || isRainbow(visualsConfig.sky))) {
        if (time < nextRainbow && nextRainbow - time < 1.0f)
            return;
        nextRainbow = time + 0.1f;
    }

    const std::tuple wanted{ colorOf(visualsConfig.world), colorOf(visualsConfig.sky), skyboxChanger.enabled && !unhooking };
    static std::tuple applied{ white, white, false };
    static float nextRepeat = 0.0f;

    // Colors stay on the materials. Again from time to time, because the game loads new ones.
    if (wanted == applied && (wanted == std::tuple{ white, white, false } || (time < nextRepeat && nextRepeat - time < 2.0f)))
        return;
    nextRepeat = time + 1.0f;

    const auto& [world, sky, hideDomes] = wanted;
    const bool changeWorld = world != white || std::get<0>(applied) != white;
    const bool changeSky = sky != white || std::get<1>(applied) != white;
    const bool changeDomes = hideDomes || std::get<2>(applied);

    // otherwise the game draws most props in one go and leaves out their color
    if (changeWorld) {
        if (static const auto drawSpecificProp = interfaces.getCvar().findVar(csgo::r_DrawSpecificStaticProp))
            csgo::ConVar::from(retSpoofGadgets->client, drawSpecificProp).setValue(world != white ? 0 : -1);
    }

    for (short h = interfaces.getMaterialSystem().firstMaterial(); h != interfaces.getMaterialSystem().invalidMaterial(); h = interfaces.getMaterialSystem().nextMaterial(h)) {
        const auto mat = csgo::Material::from(retSpoofGadgets->client, interfaces.getMaterialSystem().getMaterial(h));

        if (mat.getPOD() == nullptr || !mat.isPrecached())
            continue;

        const std::string_view textureGroup = mat.getTextureGroupName();

        if (textureGroup.starts_with("SkyBox")) {
            if (changeSky)
                mat.colorModulate(sky);
        } else if (const bool isWorld = textureGroup.starts_with("World"), isProp = textureGroup.starts_with("StaticProp"); !isWorld && !isProp) {
            continue;
        } else if (isProp && isSkyDome(mat.getName())) {
            if (changeSky)
                mat.colorModulate(sky);
            if (changeDomes)
                mat.setMaterialVarFlag(MaterialVarFlag::NO_DRAW, hideDomes);
        } else if (changeWorld) {
            mat.colorModulate(world);
        }
    }
    applied = wanted;
}

void Visuals::updateFog(bool unhooking) noexcept
{
    const auto& color = visualsConfig.fog.asColor3();
    const bool enabled = visualsConfig.fog.enabled && !unhooking;
    std::tuple<float, float, float> rgb{ color.color[0], color.color[1], color.color[2] };
    if (color.rainbow)
        rgb = rainbowColor(memory.globalVars->realtime, color.rainbowSpeed);

    const std::tuple wanted{ enabled, rgb, visualsConfig.fogDistance, visualsConfig.fogDensity };
    static std::remove_const_t<decltype(wanted)> applied{};
    static int calls = 0;
    // the game resets these variables when sv_cheats goes off, so write them again from time to time
    const bool refresh = enabled && ++calls % 32 == 0;
    if (!refresh && enabled == std::get<0>(applied) && (!enabled || wanted == applied))
        return;
    applied = wanted;

    const auto set = [this](const char* name, auto value) noexcept {
        if (const auto cvar = interfaces.getCvar().findVar(name))
            csgo::ConVar::from(retSpoofGadgets->client, cvar).setValue(value);
    };

    const auto& [red, green, blue] = rgb;
    const auto text = enabled ? std::to_string(static_cast<int>(red * 255.0f)) + ' ' + std::to_string(static_cast<int>(green * 255.0f)) + ' ' + std::to_string(static_cast<int>(blue * 255.0f)) : std::string{ "-1 -1 -1" };
    for (const auto name : { csgo::fog_color, csgo::fog_colorskybox })
        set(name, text.c_str());
    for (const auto name : { csgo::fog_start, csgo::fog_startskybox })
        set(name, enabled ? 0.0f : -1.0f);
    for (const auto name : { csgo::fog_end, csgo::fog_endskybox })
        set(name, enabled ? static_cast<float>(visualsConfig.fogDistance) : -1.0f);
    for (const auto name : { csgo::fog_maxdensity, csgo::fog_maxdensityskybox })
        set(name, enabled ? visualsConfig.fogDensity : -1.0f);
    set(csgo::fog_override, enabled ? 1 : 0);
}

void Visuals::modifySmoke(csgo::FrameStage stage) noexcept
{
    if (stage != csgo::FrameStage::RENDER_START && stage != csgo::FrameStage::RENDER_END)
        return;

    static bool changed = false;
    if (stage == csgo::FrameStage::RENDER_START && (noSmoke || wireframeSmoke))
        changed = true;
    else if (!std::exchange(changed, false))
        return;

    static constexpr std::array smokeMaterials{
        "particle/vistasmokev1/vistasmokev1_emods",
        "particle/vistasmokev1/vistasmokev1_emods_impactdust",
        "particle/vistasmokev1/vistasmokev1_fire",
        "particle/vistasmokev1/vistasmokev1_smokegrenade"
    };

    for (const auto mat : smokeMaterials) {
        const auto material = csgo::Material::from(retSpoofGadgets->client, interfaces.getMaterialSystem().findMaterial(mat));
        material.setMaterialVarFlag(MaterialVarFlag::NO_DRAW, stage == csgo::FrameStage::RENDER_START && noSmoke);
        material.setMaterialVarFlag(MaterialVarFlag::WIREFRAME, stage == csgo::FrameStage::RENDER_START && wireframeSmoke);
    }
}

void Visuals::thirdperson() noexcept
{
    if (!visualsConfig.thirdperson)
        return;

    memory.input->isCameraInThirdPerson = (!visualsConfig.thirdpersonKey.isSet() || visualsConfig.thirdpersonKey.isToggled()) && localPlayer && localPlayer.get().isAlive();
}

// The game moves the camera to its own distance every frame, so ours has to be set after that and before it is used.
void Visuals::placeThirdpersonCamera() noexcept
{
    if (!thirdpersonActive() || !memory.input->isCameraInThirdPerson)
        return;

    auto& camera = memory.input->cameraOffset; // pitch, yaw, distance
    const auto eyes = localPlayer.get().getEyePosition();
    const auto distance = static_cast<float>(visualsConfig.thirdpersonDistance);
    const auto behind = eyes - csgo::Vector::fromAngle(csgo::Vector{ camera.x, camera.y, 0.0f }) * distance;

    // stay in front of walls
    csgo::Trace trace;
    engineInterfaces.engineTrace().traceRay({ eyes, behind, 6.0f }, 0x400B, WorldFilter{ clientInterfaces, memory.globalVars->maxClients }, trace);
    camera.z = distance * trace.fraction;
}

bool Visuals::thirdpersonActive() noexcept
{
    return visualsConfig.thirdperson && (!visualsConfig.thirdpersonKey.isSet() || visualsConfig.thirdpersonKey.isToggled()) && localPlayer && localPlayer.get().isAlive();
}

bool Visuals::thirdpersonAA() const noexcept
{
    return visualsConfig.thirdpersonAA;
}

void Visuals::removeVisualRecoil(csgo::FrameStage stage) noexcept
{
    if (!localPlayer || !localPlayer.get().isAlive())
        return;

    static csgo::Vector aimPunch;
    static csgo::Vector viewPunch;

    if (stage == csgo::FrameStage::RENDER_START) {
        aimPunch = localPlayer.get().aimPunchAngle();
        viewPunch = localPlayer.get().viewPunchAngle();

        if (noAimPunch)
            localPlayer.get().aimPunchAngle() = csgo::Vector{ };

        if (noViewPunch)
            localPlayer.get().viewPunchAngle() = csgo::Vector{ };

    } else if (stage == csgo::FrameStage::RENDER_END) {
        localPlayer.get().aimPunchAngle() = aimPunch;
        localPlayer.get().viewPunchAngle() = viewPunch;
    }
}

void Visuals::removeCrosshair(csgo::FrameStage stage) noexcept
{
    // The game saves this setting with the player's config, so it is only off while a frame is drawn.
    static const auto crosshair = csgo::ConVar::from(retSpoofGadgets->client, interfaces.getCvar().findVar(csgo::crosshair));
    static int hiddenValue = 0;

    if (crosshair.getPOD() == nullptr)
        return;

    if (stage == csgo::FrameStage::RENDER_START) {
        if (noCrosshair && hiddenValue == 0) {
            if (hiddenValue = crosshair.getInt(); hiddenValue != 0)
                crosshair.setValue(0);
        }
    } else if (hiddenValue != 0) {
        crosshair.setValue(hiddenValue);
        hiddenValue = 0;
    }
}

void Visuals::removeBlur(csgo::FrameStage stage) noexcept
{
    if (stage != csgo::FrameStage::RENDER_START && stage != csgo::FrameStage::RENDER_END)
        return;

    static auto blur = csgo::Material::from(retSpoofGadgets->client, interfaces.getMaterialSystem().findMaterial("dev/scope_bluroverlay"));
    blur.setMaterialVarFlag(MaterialVarFlag::NO_DRAW, stage == csgo::FrameStage::RENDER_START && noBlur);
}

void Visuals::updateBrightness(bool unhooking) noexcept
{
    static const auto brightness = interfaces.getCvar().findVar(csgo::mat_force_tonemap_scale);
    static SettingOverride<float> setting;
    setting.update(csgo::ConVar::from(retSpoofGadgets->client, brightness), visualsConfig.brightness != 0.0f && !unhooking, visualsConfig.brightness);
}

void Visuals::removeGrass(csgo::FrameStage stage) noexcept
{
    if (stage != csgo::FrameStage::RENDER_START && stage != csgo::FrameStage::RENDER_END)
        return;

    auto getGrassMaterialName = [this]() noexcept -> const char* {
        switch (fnv::hashRuntime(engineInterfaces.getEngine().getLevelName())) {
        case fnv::hash("dz_blacksite"): return "detail/detailsprites_survival";
        case fnv::hash("dz_sirocco"): return "detail/dust_massive_detail_sprites";
        case fnv::hash("coop_autumn"): return "detail/autumn_detail_sprites";
        case fnv::hash("dz_frostbite"): return "ski/detail/detailsprites_overgrown_ski";
        // dz_junglety has been removed in 7/23/2020 patch
        // case fnv::hash("dz_junglety"): return "detail/tropical_grass";
        default: return nullptr;
        }
    };

    if (const auto grassMaterialName = getGrassMaterialName())
        csgo::Material::from(retSpoofGadgets->client, interfaces.getMaterialSystem().findMaterial(grassMaterialName)).setMaterialVarFlag(MaterialVarFlag::NO_DRAW, stage == csgo::FrameStage::RENDER_START && noGrass);
}

void Visuals::remove3dSky(bool unhooking) noexcept
{
    static const auto sky = interfaces.getCvar().findVar(csgo::r_3dsky);
    static SettingOverride<int> setting;
    setting.update(csgo::ConVar::from(retSpoofGadgets->client, sky), no3dSky && !unhooking, 0);
}

void Visuals::removeShadows(bool inGame) noexcept
{
    // Turning the shadows on again makes the game reload the whole map, it stands still for several seconds.
    // So that waits until the map is over, and doesn't happen when unhooking.
    static const auto shadows = interfaces.getCvar().findVar(csgo::cl_csm_enabled);
    if (!shadows)
        return;
    const auto setting = csgo::ConVar::from(retSpoofGadgets->client, shadows);
    static bool removed = false;
    if (noShadows) {
        if (inGame && setting.getInt() != 0)
            setting.setValue(0);
        removed = true; // also if an earlier copy has set it, players can't do it themselves
    } else if (removed && !inGame) {
        setting.setValue(1);
        removed = false;
    }
}

void Visuals::applyZoom(csgo::FrameStage stage) noexcept
{
    if (zoom && localPlayer) {
        if (stage == csgo::FrameStage::RENDER_START && (localPlayer.get().fov() == 90 || localPlayer.get().fovStart() == 90)) {
            if (visualsConfig.zoomKey.isToggled()) {
                localPlayer.get().fov() = 40;
                localPlayer.get().fovStart() = 40;
            }
        }
    }
}

#if IS_WIN32()
#undef xor
#define DRAW_SCREEN_EFFECT(material, memory, engine) \
{ \
    const auto drawFunction = memory.drawScreenEffectMaterial; \
    int w, h; \
    engine.getScreenSize(w, h); \
    __asm { \
        __asm push h \
        __asm push w \
        __asm push 0 \
        __asm xor edx, edx \
        __asm mov ecx, material \
        __asm call drawFunction \
        __asm add esp, 12 \
    } \
}

#else
#define DRAW_SCREEN_EFFECT(material, memory, engine) \
{ \
    int w, h; \
    engine.getScreenSize(w, h); \
    reinterpret_cast<void(*)(csgo::MaterialPOD*, int, int, int, int)>(memory.drawScreenEffectMaterial)(material, 0, 0, w, h); \
}
#endif

void Visuals::applyScreenEffects() noexcept
{
    if (!visualsConfig.screenEffect)
        return;

    const auto material = csgo::Material::from(retSpoofGadgets->client, interfaces.getMaterialSystem().findMaterial([] {
        constexpr std::array effects{
            "effects/dronecam",
            "effects/underwater_overlay",
            "effects/healthboost",
            "effects/dangerzone_screen"
        };

        if (visualsConfig.screenEffect <= 2 || static_cast<std::size_t>(visualsConfig.screenEffect - 2) >= effects.size())
            return effects[0];
        return effects[visualsConfig.screenEffect - 2];
    }()));

    if (visualsConfig.screenEffect == 1)
        csgo::MaterialVar::from(retSpoofGadgets->client, material.findVar("$c0_x")).setValue(0.0f);
    else if (visualsConfig.screenEffect == 2)
        csgo::MaterialVar::from(retSpoofGadgets->client, material.findVar("$c0_x")).setValue(0.1f);
    else if (visualsConfig.screenEffect >= 4)
        csgo::MaterialVar::from(retSpoofGadgets->client, material.findVar("$c0_x")).setValue(1.0f);

#if IS_WIN32()
    const auto pod = material.getPOD();
    const auto engine = engineInterfaces.getEngine();
    DRAW_SCREEN_EFFECT(pod, memory, engine)
#endif
}

void Visuals::hitEffect(const csgo::GameEvent* event) noexcept
{
    if (visualsConfig.hitEffect && localPlayer) {
        static float lastHitTime = 0.0f;

        if (event && engineInterfaces.getEngine().getPlayerForUserID(event->getInt("attacker")) == localPlayer.get().getNetworkable().index()) {
            lastHitTime = memory.globalVars->realtime;
            return;
        }

        if (lastHitTime + visualsConfig.hitEffectTime >= memory.globalVars->realtime) {
            constexpr auto getEffectMaterial = [] {
                static constexpr const char* effects[]{
                "effects/dronecam",
                "effects/underwater_overlay",
                "effects/healthboost",
                "effects/dangerzone_screen"
                };

                if (visualsConfig.hitEffect <= 2)
                    return effects[0];
                return effects[(std::min)(static_cast<std::size_t>(visualsConfig.hitEffect) - 2, std::size(effects) - 1)];
            };

           
            auto material = csgo::Material::from(retSpoofGadgets->client, interfaces.getMaterialSystem().findMaterial(getEffectMaterial()));
            if (visualsConfig.hitEffect == 1)
                csgo::MaterialVar::from(retSpoofGadgets->client, material.findVar("$c0_x")).setValue(0.0f);
            else if (visualsConfig.hitEffect == 2)
                csgo::MaterialVar::from(retSpoofGadgets->client, material.findVar("$c0_x")).setValue(0.1f);
            else if (visualsConfig.hitEffect >= 4)
                csgo::MaterialVar::from(retSpoofGadgets->client, material.findVar("$c0_x")).setValue(1.0f);

#if IS_WIN32()
            const auto pod = material.getPOD();
            const auto engine = engineInterfaces.getEngine();
            DRAW_SCREEN_EFFECT(pod, memory, engine)
#endif
        }
    }
}

void Visuals::hitMarker(const csgo::GameEvent* event, ImDrawList* drawList) noexcept
{
    if (visualsConfig.hitMarker == 0)
        return;

    static float lastHitTime = 0.0f;

    if (event) {
        if (localPlayer && event->getInt("attacker") == localPlayer.get().getUserId(engineInterfaces.getEngine()))
            lastHitTime = memory.globalVars->realtime;
        return;
    }

    if (lastHitTime + visualsConfig.hitMarkerTime < memory.globalVars->realtime)
        return;

    switch (visualsConfig.hitMarker) {
    case 1:
        const ImVec2 mid = ImGui::GetIO().DisplaySize / 2.0f;
        const float timeLeft = lastHitTime + visualsConfig.hitMarkerTime - memory.globalVars->realtime;
        const float alpha = std::clamp(timeLeft / (std::max)(visualsConfig.hitMarkerTime * 0.5f, 0.01f), 0.0f, 1.0f); // fades out over the second half
        for (const auto& [color, thickness] : { std::pair{ rice::grey(18, static_cast<int>(200 * alpha)), 3.5f }, std::pair{ rice::grey(235, static_cast<int>(255 * alpha)), 1.5f } }) {
            for (const auto& direction : { ImVec2{ -1.0f, -1.0f }, ImVec2{ 1.0f, -1.0f }, ImVec2{ 1.0f, 1.0f }, ImVec2{ -1.0f, 1.0f } })
                drawList->AddLine(mid + direction * 4.0f, mid + direction * 10.0f, color, thickness);
        }
        break;
    }
}

void Visuals::drawShotReplay(ImDrawList* drawList) noexcept
{
    const auto& settings = visualsConfig.shotReplay;
    if (!settings.line.enabled && !settings.cross.enabled)
        return;

    const auto now = memory.globalVars->realtime;
    const auto colorOf = [now](const ColorToggle& setting, float strength) noexcept {
        auto color = setting.asColor4();
        color.color[3] *= strength;
        return Helpers::calculateColor(now, color);
    };

    GameData::Lock lock;
    for (const auto& shot : shotReplay.shots()) {
        const float strength = ShotReplay::strength(shot, now, settings.time);
        if (strength <= 0.0f)
            continue;

        ImVec2 start, end;
        if (settings.line.enabled) {
            // from just below the eyes, or our own line would only be a point
            if (const auto line = shot_line::inFront(shot.from - csgo::Vector{ 0.0f, 0.0f, 3.0f }, shot.to, [](const csgo::Vector& point) noexcept { ImVec2 ignored; return Helpers::worldToScreen(point, ignored); });
                line && Helpers::worldToScreen(line->first, start) && Helpers::worldToScreen(line->second, end)) {
                drawList->AddLine(start, end, colorOf(settings.line, strength * 0.25f), 4.0f);
                drawList->AddLine(start, end, colorOf(settings.line, strength * 0.9f), 1.0f);
            }
        }

        if (ImVec2 mid; settings.cross.enabled && shot.result == ShotReplay::Result::Hit && Helpers::worldToScreen(shot.hitPoint, mid)) {
            for (const auto& [color, thickness] : { std::pair{ rice::grey(18, static_cast<int>(200 * strength)), 3.5f }, std::pair{ colorOf(settings.cross, strength), 1.5f } }) {
                for (const auto& direction : { ImVec2{ -1.0f, -1.0f }, ImVec2{ 1.0f, -1.0f }, ImVec2{ 1.0f, 1.0f }, ImVec2{ -1.0f, 1.0f } })
                    drawList->AddLine(mid + direction * 3.0f, mid + direction * 7.0f, color, thickness);
            }
        }
    }
}

void Visuals::disablePostProcessing(csgo::FrameStage stage) noexcept
{
    postProcessingDisabler.run(stage);
}

void Visuals::reduceFlashEffect(bool unhooking) noexcept
{
    static bool reduced = false;
    const float reduction = unhooking ? 0.0f : static_cast<float>(visualsConfig.flashReduction);
    if (localPlayer && (reduction != 0.0f || reduced)) {
        reduced = reduction != 0.0f; // once more when it is turned off, to put back the full flash
#if IS_WIN32()
        if (maxFlashAlphaProxy) {
            csgo::recvProxyData data;
            data.recvProp = nullptr;
            data.value._float = 255.0f - reduction * 2.55f;
            maxFlashAlphaProxy(&data, localPlayer.get().getPOD(), nullptr);
        }
#else
        localPlayer.get().flashMaxAlpha() = 255.0f - reduction * 2.55f;
#endif
    }
}

bool Visuals::removeHands(const char* modelName) noexcept
{
    return noHands && std::strstr(modelName, "arms") && !std::strstr(modelName, "sleeve");
}

bool Visuals::removeSleeves(const char* modelName) noexcept
{
    return noSleeves && std::strstr(modelName, "sleeve");
}

bool Visuals::removeWeapons(const char* modelName) noexcept
{
    return noWeapons && std::strstr(modelName, "models/weapons/v_")
        && !std::strstr(modelName, "arms") && !std::strstr(modelName, "tablet")
        && !std::strstr(modelName, "parachute") && !std::strstr(modelName, "fists");
}

void Visuals::skybox(csgo::FrameStage stage) noexcept
{
    skyboxChanger.run(stage);
}

void Visuals::bulletTracer(const csgo::GameEvent& event) noexcept
{
    bulletTracers.onBulletImpact(event);
}

void Visuals::drawMolotovHull(ImDrawList* drawList) noexcept
{
    if (!visualsConfig.molotovHull.enabled)
        return;

    GameData::Lock lock;

    const auto color = Helpers::calculateColor(memory.globalVars->realtime, visualsConfig.molotovHull.asColor4());

    static const auto flameCircumference = [] {
        std::array<csgo::Vector, 72> points;
        for (std::size_t i = 0; i < points.size(); ++i) {
            constexpr auto flameRadius = 60.0f; // https://github.com/perilouswithadollarsign/cstrike15_src/blob/f82112a2388b841d72cb62ca48ab1846dfcc11c8/game/server/cstrike15/Effects/inferno.cpp#L889
            points[i] = csgo::Vector{ flameRadius * std::cos(Helpers::deg2rad(i * (360.0f / points.size()))),
                                flameRadius * std::sin(Helpers::deg2rad(i * (360.0f / points.size()))),
                                0.0f };
        }
        return points;
    }();

    for (const auto& molotov : GameData::infernos()) {
        for (const auto& pos : molotov.points) {
            std::array<ImVec2, flameCircumference.size()> screenPoints;
            std::size_t count = 0;

            for (const auto& point : flameCircumference) {
                if (Helpers::worldToScreen(pos + point, screenPoints[count]))
                    ++count;
            }

            if (count < 1)
                continue;

            std::swap(screenPoints[0], *std::min_element(screenPoints.begin(), screenPoints.begin() + count, [](const auto& a, const auto& b) { return a.y < b.y || (a.y == b.y && a.x < b.x); }));

            constexpr auto orientation = [](const ImVec2& a, const ImVec2& b, const ImVec2& c) {
                return (b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y);
            };

            std::sort(screenPoints.begin() + 1, screenPoints.begin() + count, [&](const auto& a, const auto& b) { return orientation(screenPoints[0], a, b) > 0.0f; });
            drawList->AddConvexPolyFilled(screenPoints.data(), count, color);
        }
    }
}

void Visuals::setDrawColorHook(ReturnAddress hookReturnAddress, int& alpha) const noexcept
{
    scopeOverlayRemover.setDrawColorHook(hookReturnAddress, alpha);
}

void Visuals::updateColorCorrectionWeightsHook() const noexcept
{
    colorCorrection.run(memory.clientMode);
    scopeOverlayRemover.updateColorCorrectionWeightsHook();
}

bool Visuals::svCheatsGetBoolHook(ReturnAddress hookReturnAddress) const noexcept
{
    return visualsConfig.thirdperson && hookReturnAddress == cameraThink;
}

bool Visuals::renderSmokeOverlayHook() const noexcept
{
    if (noSmoke || wireframeSmoke) {
        memory.viewRender->smokeOverlayAmount = 0.0f;
        return true;
    }
    return false;
}

void Visuals::updateEventListeners(bool forceRemove) noexcept
{
    static DefaultEventListener listener;
    static bool listenerRegistered = false;

    const bool wanted = (bulletTracers.enabled || needsShotEvents()) && !forceRemove;
    if (wanted && !listenerRegistered) {
        engineInterfaces.getGameEventManager(memory.getEventDescriptor).addListener(&listener, csgo::bullet_impact);
        listenerRegistered = true;
    } else if (!wanted && listenerRegistered) {
        engineInterfaces.getGameEventManager(memory.getEventDescriptor).removeListener(&listener);
        listenerRegistered = false;
    }
}

void Visuals::updateInput() noexcept
{
    visualsConfig.thirdpersonKey.handleToggle();
    visualsConfig.zoomKey.handleToggle();
}

static bool windowOpen = false;

void Visuals::menuBarItem() noexcept
{
    if (ImGui::MenuItem("Visuals")) {
        windowOpen = true;
        ImGui::SetWindowFocus("Visuals");
        ImGui::SetWindowPos("Visuals", { 100.0f, 100.0f });
    }
}

void Visuals::tabItem() noexcept
{
    if (ImGui::BeginTabItem("Visuals")) {
        drawGUI(true);
        ImGui::EndTabItem();
    }
}

void Visuals::drawWorldGUI() noexcept
{
    rice::beginColumns();

    rice::beginGroup("World", 0);
    ImGuiCustom::colorPicker("World color", visualsConfig.world);
    ImGuiCustom::colorPicker("Sky color", visualsConfig.sky);
    ImGuiCustom::colorPicker("Fog", visualsConfig.fog);
    if (visualsConfig.fog.enabled) {
        rice::row("Fog distance");
        ImGui::SliderInt("##Fog distance", &visualsConfig.fogDistance, 500, 10000, "%d");
        rice::row("Fog density");
        ImGui::SliderFloat("##Fog density", &visualsConfig.fogDensity, 0.0f, 1.0f, "%.2f");
    }
    rice::toggle("Skybox", &skyboxChanger.enabled);
    rice::beside((std::min)(226.0f, ImGui::GetWindowContentRegionWidth() - 96.0f)); // keeps clear of the label in a narrow window
    ImGui::Combo("##Skybox", &skyboxChanger.skybox, SkyboxChanger::skyboxList.data(), SkyboxChanger::skyboxList.size());
    rice::row("Brightness");
    ImGui::SliderFloat("##Brightness", &visualsConfig.brightness, 0.0f, 1.0f, "%.2f");
    rice::row("Far Z");
    ImGui::SliderInt("##Far Z", &visualsConfig.farZ, 0, 2000, "%d");
    rice::toggle("Color correction", &colorCorrection.enabled);
    if (rice::gear())
        ImGui::OpenPopup("##popup");

    if (ImGui::BeginPopup("##popup")) {
        ImGui::VSliderFloat("##1", { 54.0f, 160.0f }, &colorCorrection.blue, 0.0f, 1.0f, "Blue\n%.3f"); rice::help("Color slider"); ImGui::SameLine();
        ImGui::VSliderFloat("##2", { 54.0f, 160.0f }, &colorCorrection.red, 0.0f, 1.0f, "Red\n%.3f"); rice::help("Color slider"); ImGui::SameLine();
        ImGui::VSliderFloat("##3", { 54.0f, 160.0f }, &colorCorrection.mono, 0.0f, 1.0f, "Mono\n%.3f"); rice::help("Color slider"); ImGui::SameLine();
        ImGui::VSliderFloat("##4", { 54.0f, 160.0f }, &colorCorrection.saturation, 0.0f, 1.0f, "Sat\n%.3f"); rice::help("Color slider"); ImGui::SameLine();
        ImGui::VSliderFloat("##5", { 54.0f, 160.0f }, &colorCorrection.ghost, 0.0f, 1.0f, "Ghost\n%.3f"); rice::help("Color slider"); ImGui::SameLine();
        ImGui::VSliderFloat("##6", { 54.0f, 160.0f }, &colorCorrection.green, 0.0f, 1.0f, "Green\n%.3f"); rice::help("Color slider"); ImGui::SameLine();
        ImGui::VSliderFloat("##7", { 54.0f, 160.0f }, &colorCorrection.yellow, 0.0f, 1.0f, "Yellow\n%.3f"); rice::help("Color slider"); ImGui::SameLine();
        ImGui::EndPopup();
    }
    rice::endGroup();

    rice::beginGroup("Effects", 0);
    ImGuiCustom::colorPicker("Bullet Tracers", bulletTracers.color.color.data(), &bulletTracers.color.color[3], nullptr, nullptr, &bulletTracers.enabled);
    ImGuiCustom::colorPicker("Molotov Hull", visualsConfig.molotovHull);
    rice::toggle("Wireframe smoke", &wireframeSmoke);
    rice::toggle("Inverse ragdoll gravity", &inverseRagdollGravity_);
    rice::endGroup();

    rice::beginGroup("Removals", 1);
    rice::toggle("No fog", &noFog);
    rice::toggle("No smoke", &noSmoke);
    rice::toggle("No grass", &noGrass);
    rice::toggle("No shadows", &noShadows);
    rice::toggle("No 3d sky", &no3dSky);
    rice::toggle("No blur", &noBlur);
    rice::toggle("Disable post-processing", &postProcessingDisabler.enabled);
    rice::endGroup();

    rice::endColumns();
}

void Visuals::drawViewGUI() noexcept
{
    rice::beginColumns();

    rice::beginGroup("Camera", 0);
    rice::row("FOV");
    ImGui::SliderInt("##FOV", &visualsConfig.fov, -60, 60, "%d");
    rice::toggle("Zoom", &zoom);
    ImGui::hotkeyBeside("Zoom Key", visualsConfig.zoomKey);
    rice::toggle("Thirdperson", &visualsConfig.thirdperson);
    ImGui::hotkeyBeside("Thirdperson Key", visualsConfig.thirdpersonKey);
    rice::row("Distance");
    ImGui::SliderInt("##Distance", &visualsConfig.thirdpersonDistance, visualsConfig.minThirdpersonDistance, visualsConfig.maxThirdpersonDistance, "%d");
    rice::toggle("Thirdperson AA", &visualsConfig.thirdpersonAA);
    rice::endGroup();

    rice::beginGroup("Viewmodel", 0);
    rice::row("Viewmodel FOV");
    ImGui::SliderInt("##Viewmodel FOV", &visualsConfig.viewmodelFov, -60, 60, "%d");
    rice::toggle("No hands", &noHands);
    rice::toggle("No sleeves", &noSleeves);
    rice::toggle("No weapons", &noWeapons);
    rice::toggle("Deagle spinner", &visualsConfig.deagleSpinner);
    rice::endGroup();

    rice::beginGroup("Removals", 1);
    rice::toggle("No aim punch", &noAimPunch);
    rice::toggle("No view punch", &noViewPunch);
    rice::toggle("No scope overlay", &scopeOverlayRemover.enabled);
    rice::toggle("No scope lines", &scopeOverlayRemover.hideLines);
    rice::toggle("No scope zoom", &noScopeZoom);
    rice::toggle("No crosshair", &noCrosshair);
    rice::row("Flash reduction");
    ImGui::SliderInt("##Flash reduction", &visualsConfig.flashReduction, 0, 100, "%d%%");
    rice::endGroup();

    rice::beginGroup("Hit feedback", 1);
    ImGuiCustom::colorPicker("Frozen enemy", visualsConfig.shotReplay.body);
    ImGuiCustom::colorPicker("Shot line", visualsConfig.shotReplay.line);
    ImGuiCustom::colorPicker("Hit cross", visualsConfig.shotReplay.cross);
    rice::row("Frozen time");
    ImGui::SliderFloat("##Frozen time", &visualsConfig.shotReplay.time, 0.5f, 5.0f, "%.1fs");
    rice::row("Hit marker");
    ImGui::Combo("##Hit marker", &visualsConfig.hitMarker, "None\0Default (Cross)\0");
    rice::row("Hit marker time");
    ImGui::SliderFloat("##Hit marker time", &visualsConfig.hitMarkerTime, 0.1f, 1.5f, "%.2fs");
    rice::row("Hit effect");
    ImGui::Combo("##Hit effect", &visualsConfig.hitEffect, "None\0Drone cam\0Drone cam with noise\0Underwater\0Healthboost\0Dangerzone\0");
    rice::row("Hit effect time");
    ImGui::SliderFloat("##Hit effect time", &visualsConfig.hitEffectTime, 0.1f, 1.5f, "%.2fs");
    rice::endGroup();

    rice::beginGroup("Screen", 1);
    rice::row("Screen effect");
    ImGui::Combo("##Screen effect", &visualsConfig.screenEffect, "None\0Drone cam\0Drone cam with noise\0Underwater\0Healthboost\0Dangerzone\0");
    rice::endGroup();

    rice::endColumns();
}

void Visuals::drawGUI(bool contentOnly) noexcept
{
    if (!contentOnly) {
        if (!windowOpen)
            return;
        ImGui::SetNextWindowSize({ 720.0f, 0.0f });
        ImGui::Begin("Visuals", &windowOpen, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize
            | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    }
    drawWorldGUI();
    drawViewGUI();

    if (!contentOnly)
        ImGui::End();
}

json Visuals::toJson() noexcept
{
    // old way
    json j;
    to_json(j, visualsConfig);
    
    // new way
    SaveConfigurator saveConfigurator;
    configure(saveConfigurator);
    if (const auto saveJson = saveConfigurator.getJson(); saveJson.is_object())
        j.update(saveJson);

    return j;
}

void Visuals::fromJson(const json& j) noexcept
{
    from_json(j, visualsConfig);

    LoadConfigurator configurator{ j };
    configure(configurator);
}

void Visuals::useThemeColors() noexcept
{
    bulletTracers.color.recolor(theme::text);
    visualsConfig.molotovHull.asColor4().recolor(theme::red);
    visualsConfig.shotReplay.body.asColor4().recolor(theme::strong);
    visualsConfig.shotReplay.line.asColor4().recolor(theme::strong);
    visualsConfig.shotReplay.cross.asColor4().recolor(theme::red);
}

void Visuals::useDarkWorld() noexcept
{
    const auto turnOn = [](ColorToggle3& setting, float grey) noexcept {
        setting = {};
        setting.enabled = true;
        setting.asColor3().color = { grey, grey, grey };
    };
    turnOn(visualsConfig.world, 0.3f);
    turnOn(visualsConfig.sky, 0.2f);
    visualsConfig.fog = VisualsConfig{}.fog;
    visualsConfig.fog.enabled = true;
    visualsConfig.fogDistance = VisualsConfig{}.fogDistance;
    visualsConfig.fogDensity = VisualsConfig{}.fogDensity;
}

void Visuals::resetConfig() noexcept
{
    visualsConfig = {};
    ResetConfigurator resetConfigurator;
    configure(resetConfigurator);
}
