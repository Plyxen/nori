#include <algorithm>
#include <cstring>
#include <deque>
#include <memory>
#include <string>
#include <string_view>
#include <tuple>
#include <unordered_map>

#include "Chams.h"
#include "ShotReplay.h"
#include "../Config.h"
#include "../Helpers.h"
#include "../Hooks.h"
#include "../Memory.h"
#include "Backtrack.h"
#include "../InputUtil.h"
#include <CSGO/Constants/ClassId.h>
#include <CSGO/ClientClass.h>
#include <CSGO/Entity.h>
#include <CSGO/EntityList.h>
#include <CSGO/GlobalVars.h>
#include <CSGO/LocalPlayer.h>
#include <CSGO/Material.h>
#include <CSGO/MaterialSystem.h>
#include <CSGO/ModelRender.h>
#include <CSGO/StudioRender.h>
#include <CSGO/KeyValues.h>
#include <CSGO/Utils.h>

#include <Interfaces/ClientInterfaces.h>
#include <Interfaces/OtherInterfaces.h>

#include <Helpers/KeyValuesFactory.h>
#include "Chams/ChamsMaterialKeyValuesFactory.h"
#include "Chams/ChamsMaterial.h"

void Chams::updateInput() noexcept
{
    toggleKey.handleToggle();
}

bool Chams::keysAllow() const noexcept
{
    if (toggleKey.isSet())
        return toggleKey.isToggled() || holdKey.isDown();
    return !holdKey.isSet() || holdKey.isDown();
}

// Whether the player can be seen behind a wall, so the game has to draw them there
bool Chams::showThroughWalls(const csgo::Entity& player) const noexcept
{
    if (!localPlayer || !player.isAlive() || !keysAllow())
        return false;

    const auto category = categoryOf(player);
    // the place of the past can be in view while the player isn't
    return std::ranges::any_of(chamsMaterials[static_cast<std::size_t>(category)].materials, [](const ChamsLayer& layer) { return layer.enabled && layer.ignorez; })
        || (category == ChamsCategory::Enemies && isOn(ChamsCategory::Backtrack));
}

bool Chams::isOn(ChamsCategory category) const noexcept
{
    return std::ranges::any_of(chamsMaterials[static_cast<std::size_t>(category)].materials, [](const ChamsLayer& layer) { return layer.enabled; });
}

ChamsCategory Chams::categoryOf(const csgo::Entity& player) const noexcept
{
    if (const auto activeWeapon = csgo::Entity::from(retSpoofGadgets->client, player.getActiveWeapon()); activeWeapon.getPOD() != nullptr && activeWeapon.getNetworkable().getClientClass()->classId == ClassId::C4 && activeWeapon.c4StartedArming() && isOn(ChamsCategory::Planting))
        return ChamsCategory::Planting;
    if (player.isDefusing() && isOn(ChamsCategory::Defusing))
        return ChamsCategory::Defusing;
    if (player.getPOD() == localPlayer.get().getPOD())
        return ChamsCategory::LocalPlayer;
    return localPlayer.get().isOtherEnemy(memory, player) ? ChamsCategory::Enemies : ChamsCategory::Allies;
}

bool Chams::render(Backtrack& backtrack, void* ctx, void* state, const csgo::ModelRenderInfo& info, csgo::matrix3x4* customBoneToWorld) noexcept
{
    if (!keysAllow())
        return false;

    appliedChams = false;
    this->ctx = ctx;
    this->state = state;
    this->info = &info;
    this->customBoneToWorld = customBoneToWorld;

    if (std::string_view{ info.model->name }.starts_with("models/weapons/v_")) {
        // info.model->name + 17 -> small optimization, skip "models/weapons/v_"
        if (std::strstr(info.model->name + 17, "sleeve"))
            renderSleeves();
        else if (std::strstr(info.model->name + 17, "arms"))
            renderHands();
        else if (!std::strstr(info.model->name + 17, "tablet")
            && !std::strstr(info.model->name + 17, "parachute")
            && !std::strstr(info.model->name + 17, "fists"))
            renderWeapons();
    } else {
        const auto entity = csgo::Entity::from(retSpoofGadgets->client, clientInterfaces.getEntityList().getEntity(info.entityIndex));
        if (entity.getPOD() != nullptr && !entity.getNetworkable().isDormant() && entity.isPlayer())
            renderPlayer(backtrack, entity);
    }

    return appliedChams;
}

void Chams::updateFakeBody(std::optional<float> yaw) noexcept
{
    fakeBodyKnown = false;
    if (!yaw || !localPlayer || !localPlayer.get().isAlive())
        return;

    const auto player = localPlayer.get();
    fakeBodyKnown = player.setupBonesTurned(fakeBody.data(), static_cast<int>(fakeBody.size()), 0x7FF00, memory.globalVars->currenttime, *yaw, *yaw, *yaw);
    fakeBodyOrigin = player.getAbsOrigin();
}

void Chams::renderFakeBody(void* ctx, void* state, const csgo::ModelRenderInfo& info, csgo::matrix3x4* customBoneToWorld) noexcept
{
    if (!fakeBodyKnown || !localPlayer || info.entityIndex != localPlayer.get().getNetworkable().index())
        return;

    // the game may have moved us since the bones were set up
    const auto origin = localPlayer.get().getAbsOrigin();
    for (auto& bone : fakeBody)
        bone.move(origin - fakeBodyOrigin);
    fakeBodyOrigin = origin;

    std::array<ChamsLayer, 7> layers;
    layers[0].enabled = true;
    layers[0].material = ChamsMaterial::Flat;
    layers[0].color.recolor(theme::faint);
    layers[0].color.color[3] = 0.35f;

    this->ctx = ctx;
    this->state = state;
    this->info = &info;
    this->customBoneToWorld = customBoneToWorld;
    applyChams(layers, 0, fakeBody.data());
}

void Chams::renderShotReplay(void* ctx, void* state, const csgo::ModelRenderInfo& info, csgo::matrix3x4* customBoneToWorld) noexcept
{
    const auto& settings = shotReplaySettings();
    constexpr int depthOnly = 0x40000000 | 0x08000000; // the model is only drawn for its shadow
    if (!settings.body.enabled || (info.flags & depthOnly))
        return;

    shotReplay.drawBodies(info.model, memory.globalVars->framecount, memory.globalVars->realtime, settings.time, [&](csgo::matrix3x4* bones, float strength) {
        std::array<ChamsLayer, 7> layers; // see-through, with a glowing edge around it
        for (std::size_t i = 0; i < 2; ++i) {
            layers[i].enabled = true;
            layers[i].ignorez = true;
            layers[i].color = settings.body.asColor4();
        }
        layers[0].material = ChamsMaterial::Flat;
        layers[0].color.color[3] *= 0.3f * strength;
        layers[1].material = ChamsMaterial::Glow;
        for (std::size_t i = 0; i < 3; ++i) // it adds light, so it goes away by getting darker
            layers[1].color.color[i] *= strength;

        this->ctx = ctx;
        this->state = state;
        this->info = &info;
        this->customBoneToWorld = customBoneToWorld;
        applyChams(layers, 0, bones);
    });
}

void Chams::renderPlayer(Backtrack& backtrack, const csgo::Entity& player) noexcept
{
    if (!localPlayer)
        return;

    const auto health = player.health();

    const auto category = categoryOf(player);
    applyChams(chamsMaterials[static_cast<std::size_t>(category)].materials, health);

    if (category == ChamsCategory::Enemies && isOn(ChamsCategory::Backtrack)) {
        const auto records = backtrack.getRecords(player.getNetworkable().index());
        // the oldest one we would shoot at
        const auto oldest = records ? std::find_if(records->rbegin(), records->rend(), [&](const auto& record) { return backtrack.valid(engineInterfaces.getEngine(), memory, record.simulationTime); }) : std::deque<Backtrack::Record>::reverse_iterator{ };
        if (records && oldest != records->rend()) {
            if (!appliedChams)
                modelRenderHooks->getOriginalDrawModelExecute()(std::get<csgo::ModelRenderPOD*>(engineInterfaces.getPODs()), ctx, state, info, customBoneToWorld);
            applyChams(chamsMaterials[static_cast<std::size_t>(ChamsCategory::Backtrack)].materials, health, oldest->matrix);
            interfaces.getStudioRender().forcedMaterialOverride(nullptr);
        }
    }
}

void Chams::renderWeapons() noexcept
{
    if (!localPlayer || !localPlayer.get().isAlive() || localPlayer.get().isScoped())
        return;

    applyChams(chamsMaterials[static_cast<std::size_t>(ChamsCategory::Weapons)].materials, localPlayer.get().health());
}

void Chams::renderHands() noexcept
{
    if (!localPlayer || !localPlayer.get().isAlive())
        return;

    applyChams(chamsMaterials[static_cast<std::size_t>(ChamsCategory::Hands)].materials, localPlayer.get().health());
}

void Chams::renderSleeves() noexcept
{
    if (!localPlayer || !localPlayer.get().isAlive())
        return;

    applyChams(chamsMaterials[static_cast<std::size_t>(ChamsCategory::Sleeves)].materials, localPlayer.get().health());
}

void Chams::applyChams(const std::array<ChamsLayer, 7>& chams, int health, csgo::matrix3x4* customMatrix) noexcept
{
    for (const auto& cham : chams) {
        if (!cham.enabled || !cham.ignorez)
            continue;

        const auto material = materials.getMaterial(cham.material);
        if (material.getPOD() == nullptr)
            continue;
        
        float r, g, b;
        if (cham.healthBased && health) {
            Helpers::healthColor(std::clamp(health / 100.0f, 0.0f, 1.0f), r, g, b);
        } else if (cham.color.rainbow) {
            std::tie(r, g, b) = rainbowColor(memory.globalVars->realtime, cham.color.rainbowSpeed);
        } else {
            r = cham.color.color[0];
            g = cham.color.color[1];
            b = cham.color.color[2];
        }

        switch (cham.material) {
        using enum ChamsMaterial;
        case Glow:
        case Chrome:
        case Plastic:
        case Glass:
        case Crystal:
            csgo::MaterialVar::from(retSpoofGadgets->client, material.findVar("$envmaptint")).setVectorValue(r, g, b);
            break;
        default:
            material.colorModulate(r, g, b);
            break;
        }

        const auto pulse = cham.color.color[3] * (cham.blinking ? std::sin(memory.globalVars->currenttime * 5) * 0.5f + 0.5f : 1.0f);

        if (cham.material == ChamsMaterial::Glow)
            csgo::MaterialVar::from(retSpoofGadgets->client, material.findVar("$envmapfresnelminmaxexp")).setVecComponentValue(9.0f * (1.2f - pulse), 2);
        else
            material.alphaModulate(pulse);

        material.setMaterialVarFlag(MaterialVarFlag::IGNOREZ, true);
        material.setMaterialVarFlag(MaterialVarFlag::WIREFRAME, cham.wireframe);
        interfaces.getStudioRender().forcedMaterialOverride(material.getPOD());
        modelRenderHooks->getOriginalDrawModelExecute()(std::get<csgo::ModelRenderPOD*>(engineInterfaces.getPODs()), ctx, state, info, customMatrix ? customMatrix : customBoneToWorld);
        interfaces.getStudioRender().forcedMaterialOverride(nullptr);
    }

    for (const auto& cham : chams) {
        if (!cham.enabled || cham.ignorez)
            continue;

        const auto material = materials.getMaterial(cham.material);
        if (material.getPOD() == nullptr)
            continue;

        float r, g, b;
        if (cham.healthBased && health) {
            Helpers::healthColor(std::clamp(health / 100.0f, 0.0f, 1.0f), r, g, b);
        } else if (cham.color.rainbow) {
            std::tie(r, g, b) = rainbowColor(memory.globalVars->realtime, cham.color.rainbowSpeed);
        } else {
            r = cham.color.color[0];
            g = cham.color.color[1];
            b = cham.color.color[2];
        }

        switch (cham.material) {
            using enum ChamsMaterial;
        case Glow:
        case Chrome:
        case Plastic:
        case Glass:
        case Crystal:
            csgo::MaterialVar::from(retSpoofGadgets->client, material.findVar("$envmaptint")).setVectorValue(r, g, b);
            break;
        default:
            material.colorModulate(r, g, b);
            break;
        }

        const auto pulse = cham.color.color[3] * (cham.blinking ? std::sin(memory.globalVars->currenttime * 5) * 0.5f + 0.5f : 1.0f);

        if (cham.material == ChamsMaterial::Glow)
            csgo::MaterialVar::from(retSpoofGadgets->client, material.findVar("$envmapfresnelminmaxexp")).setVecComponentValue(9.0f * (1.2f - pulse), 2);
        else
            material.alphaModulate(pulse);

        if (cham.cover && !appliedChams)
            modelRenderHooks->getOriginalDrawModelExecute()(std::get<csgo::ModelRenderPOD*>(engineInterfaces.getPODs()), ctx, state, info, customMatrix ? customMatrix : customBoneToWorld);

        material.setMaterialVarFlag(MaterialVarFlag::IGNOREZ, false);
        material.setMaterialVarFlag(MaterialVarFlag::WIREFRAME, cham.wireframe);
        interfaces.getStudioRender().forcedMaterialOverride(material.getPOD());
        modelRenderHooks->getOriginalDrawModelExecute()(std::get<csgo::ModelRenderPOD*>(engineInterfaces.getPODs()), ctx, state, info, customMatrix ? customMatrix : customBoneToWorld);
        appliedChams = true;
    }
}

void Chams::useAllyLook() noexcept
{
    auto& layers = chamsMaterials[static_cast<std::size_t>(ChamsCategory::Allies)].materials;
    layers = {};

    layers[0].enabled = true; // through walls
    layers[0].ignorez = true;
    layers[0].material = ChamsMaterial::Flat;
    layers[0].color.recolor(theme::ally);
    layers[0].color.color[3] = 0.3f;

    layers[1].enabled = true;
    layers[1].color.recolor(theme::ally);
}

void Chams::useThemeColors() noexcept
{
    for (std::size_t i = 0; i < chamsMaterials.size(); ++i) {
        const auto color = [category = static_cast<ChamsCategory>(i)](bool throughWalls) noexcept {
            switch (category) {
            using enum ChamsCategory;
            case Enemies: return throughWalls ? theme::dim : theme::strong;
            case Allies: return theme::ally;
            case Planting: return theme::red;
            case Defusing: return theme::green;
            case Weapons: return theme::dim;
            case Backtrack: return theme::faint;
            default: return theme::text;
            }
        };
        for (auto& layer : chamsMaterials[i].materials)
            layer.color.recolor(color(layer.ignorez));
    }
}
