#pragma once

#include <array>
#include <optional>

#include "../Memory.h"

#include "Chams/ChamsCategory.h"
#include "Chams/ChamsLayer.h"
#include "Chams/ChamsMaterial.h"
#include "Chams/ChamsMaterials.h"
#include "Chams/ChamsMaterialFactory.h"
#include <CSGO/matrix3x4.h>
#include <Helpers/KeyValuesFactory.h>
#include <Interfaces/ClientInterfaces.h>
#include <Interfaces/EngineInterfaces.h>
#include <Interfaces/OtherInterfaces.h>

#include <ConfigStructs.h>

namespace csgo
{

struct Entity;
struct ModelRenderInfo;
struct StudioRender;
struct MaterialPOD;

}

class Backtrack;
class ModelRenderHooks;

class Chams {
public:
    Chams(const ClientInterfaces& clientInterfaces, const EngineInterfaces& engineInterfaces, const OtherInterfaces& interfaces, const Memory& memory, const ClientPatternFinder& clientPatternFinder)
        : clientInterfaces{ clientInterfaces }, engineInterfaces{ engineInterfaces }, interfaces{ interfaces }, memory{ memory }, materials{ ChamsMaterialFactory{ ChamsMaterialKeyValuesFactory{ createKeyValuesFactory(retSpoofGadgets->client, clientPatternFinder) }, interfaces.getMaterialSystem() } }
    {
    }

    bool render(Backtrack& backtrack, void*, void*, const csgo::ModelRenderInfo&, csgo::matrix3x4*) noexcept;
    // The own body the way others see it without a resolver, drawn see-through beside the real one. Call for every frame,
    // after the game has animated us. yaw: of the view we send, nothing if there is no fake body to show.
    void updateFakeBody(std::optional<float> yaw) noexcept;
    void renderFakeBody(void* ctx, void* state, const csgo::ModelRenderInfo& info, csgo::matrix3x4* customBoneToWorld) noexcept; // call after our own model is drawn
    void renderShotReplay(void* ctx, void* state, const csgo::ModelRenderInfo& info, csgo::matrix3x4* customBoneToWorld) noexcept; // also after a player's or corpse's model is drawn
    void updateInput() noexcept;
    [[nodiscard]] bool showThroughWalls(const csgo::Entity& player) const noexcept;

    void setModelRenderHooks(const ModelRenderHooks* modelRenderHooks) noexcept
    {
        this->modelRenderHooks = modelRenderHooks;
    }

    static constexpr auto numberOfCategories = 9;

    struct ChamsCategoryMaterials {
        std::array<ChamsLayer, 7> materials;

        template <typename Configurator>
        void configure(Configurator& configurator)
        {       
            configurator("Materials", materials);
        } 
    };

    std::array<ChamsCategoryMaterials, numberOfCategories> chamsMaterials;
    KeyBindToggle toggleKey;
    KeyBind holdKey;

    template <typename Configurator>
    void configure(Configurator& configurator)
    {
        for (std::size_t i = 0; i < chamsMaterials.size(); ++i)
            configurator(toString(static_cast<ChamsCategory>(i)).data(), chamsMaterials[i]);

        configurator("Toggle Key", toggleKey);
        configurator("Hold Key", holdKey);
    }

    void useThemeColors() noexcept;
    void useAllyLook() noexcept;

private:
    [[nodiscard]] bool keysAllow() const noexcept;
    [[nodiscard]] bool isOn(ChamsCategory category) const noexcept;
    [[nodiscard]] ChamsCategory categoryOf(const csgo::Entity& player) const noexcept;
    void renderPlayer(Backtrack& backtrack, const csgo::Entity& player) noexcept;
    void renderWeapons() noexcept;
    void renderHands() noexcept;
    void renderSleeves() noexcept;

    bool appliedChams;
    void* ctx;
    void* state;
    const csgo::ModelRenderInfo* info;
    csgo::matrix3x4* customBoneToWorld;

    std::array<csgo::matrix3x4, 256> fakeBody;
    csgo::Vector fakeBodyOrigin{ };
    bool fakeBodyKnown = false;

    void applyChams(const std::array<ChamsLayer, 7>& chams, int health = 0, csgo::matrix3x4* customMatrix = nullptr) noexcept;
    
    ClientInterfaces clientInterfaces;
    EngineInterfaces engineInterfaces;
    OtherInterfaces interfaces;
    const Memory& memory;
    ChamsMaterials materials;
    const ModelRenderHooks* modelRenderHooks = nullptr;
};
