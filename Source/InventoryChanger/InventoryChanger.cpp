#include <algorithm>
#include <cassert>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

#include <range/v3/algorithm/search.hpp>
#include <range/v3/algorithm/sort.hpp>
#include <range/v3/view/split.hpp>
#include <range/v3/view/zip.hpp>

#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_FAILURE_STRINGS
#define STBI_NO_STDIO
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

#include <imgui/imgui.h>
#define IMGUI_DEFINE_MATH_OPERATORS
#include <imgui/imgui_internal.h>
#include <imgui/imgui_stdlib.h>
#include "InventoryChanger.h"
#include "../ProtobufReader.h"
#include "../RiceTheme.h"
#include "../Texture.h"

#include <nlohmann/json.hpp>

#include <CSGO/PODs/ConVar.h>
#include <CSGO/Constants/ClassId.h>
#include <CSGO/Client.h>
#include <CSGO/ClientClass.h>
#include <CSGO/ConVar.h>
#include <CSGO/Cvar.h>
#include <CSGO/EconItemView.h>
#include <CSGO/Entity.h>
#include <CSGO/EntityList.h>
#include <CSGO/FileSystem.h>
#include <CSGO/Constants/ConVarNames.h>
#include <CSGO/Constants/FrameStage.h>
#include <CSGO/GameEvent.h>
#include <CSGO/GlobalVars.h>
#include <CSGO/ItemSchema.h>
#include <CSGO/LocalPlayer.h>
#include <CSGO/MemAlloc.h>
#include <CSGO/ModelInfo.h>
#include <CSGO/Panorama.h>
#include <CSGO/PlayerResource.h>
#include <CSGO/WeaponId.h>
#include <CSGO/PanoramaMarshallHelper.h>
#include <CSGO/CSPlayerInventory.h>
#include "../Helpers.h"

#include "GameItems/Lookup.h"
#include "Inventory/Item.h"
#include "Inventory/Structs.h"
#include "Backend/Loadout.h"
#include "Backend/BackendSimulator.h"
#include "ItemGenerator/ItemGenerator.h"
#include "Backend/Response/ResponseHandler.h"
#include "Backend/Request/RequestBuilder.h"
#include "GameIntegration/CrateLoot.h"
#include "GameIntegration/Inventory.h"
#include "GameIntegration/Items.h"
#include "../Hooks.h"
#include "WeaponNames.h"

#include <SortFilter.h>

#include <Interfaces/ClientInterfaces.h>
#include <Interfaces/OtherInterfaces.h>

#if IS_WIN32()
static csgo::EntityPOD* createGloves(const ClientInterfaces& clientInterfaces, csgo::MemAllocPOD* memAlloc) noexcept
{
    static const auto createWearable = [&clientInterfaces] {
        std::uintptr_t createWearableFn = 0;
        for (auto clientClass = clientInterfaces.getClient().getAllClasses(); clientClass; clientClass = clientClass->next) {
            if (clientClass->classId == ClassId::EconWearable) {
                createWearableFn = std::uintptr_t(clientClass->createFunction);
                break;
            }
        }
        return createWearableFn;
    }();

    const auto sizeOfEconWearable = *reinterpret_cast<std::uint32_t*>(std::uintptr_t(createWearable) + 39);

    const auto econWearable = csgo::MemAlloc::from(retSpoofGadgets->client, memAlloc).allocAligned(sizeOfEconWearable, 16);
    if (!econWearable)
        return nullptr;

    std::memset(econWearable, 0, sizeOfEconWearable);

    const auto econWearableConstructor = SafeAddress{ reinterpret_cast<std::byte*>(createWearable) + 61 }.abs().as<std::uintptr_t>();
    retSpoofGadgets->client.invokeThiscall<void>(std::uintptr_t(econWearable), econWearableConstructor);

    csgo::Entity::from(retSpoofGadgets->client, static_cast<csgo::EntityPOD*>(econWearable)).initializeAsClientEntity(nullptr, false);
    return static_cast<csgo::EntityPOD*>(econWearable);
}

#else
static csgo::EntityPOD* createGlove(const ClientInterfaces& clientInterfaces, int entry, int serial) noexcept
{
    static const auto createWearable = [&clientInterfaces]{
        std::add_pointer_t<csgo::EntityPOD* CDECL_CONV(int, int)> createWearableFn = nullptr;
        for (auto clientClass = clientInterfaces.getClient().getAllClasses(); clientClass; clientClass = clientClass->next) {
            if (clientClass->classId == ClassId::EconWearable) {
                createWearableFn = clientClass->createFunction;
                break;
            }
        }
        return createWearableFn;
    }();

    if (!createWearable)
        return nullptr;

    if (const auto wearable = createWearable(entry, serial))
        return reinterpret_cast<csgo::EntityPOD*>(std::uintptr_t(wearable) - 2 * sizeof(std::uintptr_t));
    return nullptr;
}
#endif

static std::optional<std::list<inventory_changer::inventory::Item>::const_iterator> getItemFromLoadout(const inventory_changer::backend::Loadout& loadout, csgo::Team team, std::uint8_t slot)
{
    switch (team) {
    case csgo::Team::None: return loadout.getItemInSlotNoTeam(slot);
    case csgo::Team::CT: return loadout.getItemInSlotCT(slot);
    case csgo::Team::TT: return loadout.getItemInSlotTT(slot);
    default: return {};
    }
}

// Without the item server the game has no list to put our items in, and they all get the ID 0.
// Then the paint is written on the weapon itself.
enum class PaintChange {
    None,
    Counter, // only the StatTrak counter, the materials can stay
    Paint
};

static PaintChange applyPaintWithoutItemServer(const inventory_changer::game_items::Storage& gameItemStorage, const inventory_changer::inventory::Item& item, const csgo::Entity& weapon) noexcept
{
    if (!item.gameItem().isSkin() && !item.gameItem().isGloves())
        return PaintChange::None;

    const auto paintKit = gameItemStorage.getPaintKit(item.gameItem()).id;
    auto seed = 1;
    auto wear = 0.0f;
    auto statTrak = -1;
    if (const auto skin = get<inventory_changer::inventory::Skin>(item)) {
        seed = skin->seed;
        wear = skin->wear;
        statTrak = skin->statTrak;
    } else if (const auto gloves = get<inventory_changer::inventory::Gloves>(item)) {
        seed = gloves->seed;
        wear = gloves->wear;
    }

    auto change = PaintChange::None;
    if (weapon.fallbackPaintKit() != paintKit || weapon.fallbackSeed() != seed || weapon.fallbackWear() != wear || (weapon.fallbackStatTrak() > -1) != (statTrak > -1))
        change = PaintChange::Paint;
    else if (weapon.fallbackStatTrak() != statTrak)
        change = PaintChange::Counter;

    constexpr auto noItem = std::uint32_t(-1); // makes the game use the fallback values
    weapon.itemIDHigh() = noItem;
    weapon.fallbackPaintKit() = paintKit;
    weapon.fallbackSeed() = seed;
    weapon.fallbackWear() = wear;
    weapon.fallbackStatTrak() = statTrak;
    if (item.gameItem().isSkin() && !Helpers::isKnife(weapon.itemDefinitionIndex())) {
        if (statTrak > -1)
            weapon.entityQuality() = 9;
        else if (weapon.entityQuality() == 9)
            weapon.entityQuality() = 4;
    }
    return change;
}

// The game adds the StatTrak counter to the attributes of the weapon, but never takes it away again.
static void removeStatTrakAttributes(const csgo::EconItemViewPOD& itemView) noexcept
{
    constexpr auto killEater = 80;
    constexpr auto killEaterScoreType = 81;

    auto& attributes = itemView.attributes();
    if (!attributes.memory)
        return;

    auto kept = 0;
    for (int i = 0; i < attributes.size; ++i) {
        if (attributes[i].definitionIndex == killEater || attributes[i].definitionIndex == killEaterScoreType)
            continue;
        if (kept != i)
            attributes[kept] = attributes[i];
        ++kept;
    }
    attributes.size = kept;
}

struct PaintedWeapon {
    WeaponId weaponID;
    int paintKit;
    int seed;
    float wear;
    bool statTrak;

    bool operator==(const PaintedWeapon&) const = default;
};

// The server sends the values of a new weapon more than once and overwrites ours each time.
// Its materials are still the painted ones then, so they don't have to be built again.
static bool alreadyPainted(const csgo::Entity& weapon) noexcept
{
    static std::unordered_map<int, PaintedWeapon> paintedWeapons;
    if (paintedWeapons.size() > 512)
        paintedWeapons.clear();

    const PaintedWeapon paint{ weapon.itemDefinitionIndex(), weapon.fallbackPaintKit(), weapon.fallbackSeed(), weapon.fallbackWear(), weapon.fallbackStatTrak() > -1 };
    const auto [it, isNew] = paintedWeapons.try_emplace(weapon.handle(), paint);
    const auto isSame = !isNew && it->second == paint;
    it->second = paint;
    return isSame && weapon.econItemView().customMaterials().size > 0;
}

static void updatePaint(const csgo::Entity& weapon, PaintChange change) noexcept
{
    if (change == PaintChange::None)
        return;

    if (change == PaintChange::Paint) {
        if (alreadyPainted(weapon))
            return;

        // FIXME: This leaks game memory
        weapon.econItemView().visualDataProcessors().size = 0;
        weapon.econItemView().customMaterials().size = 0;
        //
#if IS_WIN32()
        weapon.customMaterialsBuilt() = false; // otherwise a weapon that is already held stays without paint
#endif
        if (weapon.fallbackStatTrak() < 0)
            removeStatTrakAttributes(weapon.econItemView());
    }

    weapon.getNetworkable().postDataUpdate(0);
}

static void applyGloves(const EngineInterfaces& engineInterfaces, const ClientInterfaces& clientInterfaces, const OtherInterfaces& interfaces, const Memory& memory, const inventory_changer::backend::BackendSimulator& backend, const inventory_changer::game_items::Storage& gameItemStorage, const csgo::CSPlayerInventory& localInventory, const csgo::Entity& local) noexcept
{
    const auto optionalItem = getItemFromLoadout(backend.getLoadout(), local.getTeamNumber(), 41);
    if (!optionalItem.has_value())
        return;

    const auto& item = *optionalItem;
    const auto itemID = backend.getItemID(item);
    if (!itemID.has_value())
        return;

    const auto wearables = local.wearables();
    static int gloveHandle = 0;

    auto glovePtr = clientInterfaces.getEntityList().getEntityFromHandle(wearables[0]);
    if (!glovePtr)
        glovePtr = clientInterfaces.getEntityList().getEntityFromHandle(gloveHandle);

    if (!glovePtr) {
#if IS_WIN32()
        glovePtr = createGloves(clientInterfaces, memory.memAlloc);
#else
        constexpr auto NUM_ENT_ENTRIES = 8192;
        glovePtr = createGlove(clientInterfaces, NUM_ENT_ENTRIES - 1, -1);
#endif
    }

    if (!glovePtr)
        return;

    const auto glove = csgo::Entity::from(retSpoofGadgets->client, glovePtr);
    wearables[0] = gloveHandle = glove.handle();
    glove.accountID() = localInventory.getAccountID();
    glove.entityQuality() = 3;
    local.body() = 1;

    bool dataUpdated = false;
    if (auto& definitionIndex = glove.itemDefinitionIndex(); definitionIndex != item->gameItem().getWeaponID()) {
        definitionIndex = item->gameItem().getWeaponID();

        if (const auto def = csgo::ItemSchema::from(retSpoofGadgets->client, memory.itemSystem().getItemSchema()).getItemDefinitionInterface(item->gameItem().getWeaponID()))
            glove.setModelIndex(engineInterfaces.getModelInfo().getModelIndex(csgo::EconItemDefinition::from(retSpoofGadgets->client, def).getWorldDisplayModel()));

        dataUpdated = true;
    }

    if (static_cast<csgo::ItemId>(*itemID) == 0) {
        dataUpdated |= applyPaintWithoutItemServer(gameItemStorage, *item, glove) != PaintChange::None;
    } else if (glove.itemID() != static_cast<csgo::ItemId>(*itemID)) {
        glove.itemIDHigh() = std::uint32_t(static_cast<csgo::ItemId>(*itemID) >> 32);
        glove.itemIDLow() = std::uint32_t(static_cast<csgo::ItemId>(*itemID) & 0xFFFFFFFF);
        dataUpdated = true;
    }

    glove.initialized() = true;
    memory.equipWearable(glove.getPOD(), local.getPOD());

    if (dataUpdated) {
        // FIXME: This leaks game memory
        glove.econItemView().visualDataProcessors().size = 0;
        glove.econItemView().customMaterials().size = 0;
        //

        glove.getNetworkable().postDataUpdate(0);
        glove.getNetworkable().onDataChanged(0);
    }
}

static void applyKnife(const EngineInterfaces& engineInterfaces, const ClientInterfaces& clientInterfaces, const OtherInterfaces& interfaces, const Memory& memory, const inventory_changer::backend::BackendSimulator& backend, const inventory_changer::game_items::Storage& gameItemStorage, const csgo::CSPlayerInventory& localInventory, const csgo::Entity& local) noexcept
{
    const auto localXuid = local.getSteamId(engineInterfaces.getEngine());

    const auto optionalItem = getItemFromLoadout(backend.getLoadout(), local.getTeamNumber(), 0);
    if (!optionalItem.has_value())
        return;

    const auto& item = *optionalItem;
    const auto itemID = backend.getItemID(item);
    if (!itemID.has_value())
        return;

    for (auto& weapons = local.weapons(); auto weaponHandle : weapons) {
        if (weaponHandle == -1)
            continue;

        const auto weapon = csgo::Entity::from(retSpoofGadgets->client, clientInterfaces.getEntityList().getEntityFromHandle(weaponHandle));
        if (weapon.getPOD() == nullptr)
            continue;

        auto& definitionIndex = weapon.itemDefinitionIndex();
        if (!Helpers::isKnife(definitionIndex))
            continue;

        if (weapon.originalOwnerXuid() != localXuid)
            continue;

        weapon.accountID() = localInventory.getAccountID();
        weapon.itemIDHigh() = std::uint32_t(static_cast<csgo::ItemId>(*itemID) >> 32);
        weapon.itemIDLow() = std::uint32_t(static_cast<csgo::ItemId>(*itemID) & 0xFFFFFFFF);
        weapon.entityQuality() = 3;

        if (definitionIndex != item->gameItem().getWeaponID()) {
            definitionIndex = item->gameItem().getWeaponID();

            if (const auto def = csgo::ItemSchema::from(retSpoofGadgets->client, memory.itemSystem().getItemSchema()).getItemDefinitionInterface(item->gameItem().getWeaponID())) {
                weapon.setModelIndex(engineInterfaces.getModelInfo().getModelIndex(csgo::EconItemDefinition::from(retSpoofGadgets->client, def).getPlayerDisplayModel()));
                weapon.getNetworkable().preDataUpdate(0);
            }
        }

        if (static_cast<csgo::ItemId>(*itemID) == 0)
            updatePaint(weapon, applyPaintWithoutItemServer(gameItemStorage, *item, weapon));
    }

    const auto viewModel = csgo::Entity::from(retSpoofGadgets->client, clientInterfaces.getEntityList().getEntityFromHandle(local.viewModel()));
    if (viewModel.getPOD() == nullptr)
        return;

    const auto viewModelWeapon = csgo::Entity::from(retSpoofGadgets->client, clientInterfaces.getEntityList().getEntityFromHandle(viewModel.weapon()));
    if (viewModelWeapon.getPOD() == nullptr)
        return;

    const auto def = csgo::ItemSchema::from(retSpoofGadgets->client, memory.itemSystem().getItemSchema()).getItemDefinitionInterface(viewModelWeapon.itemDefinitionIndex());
    if (!def)
        return;

    viewModel.modelIndex() = engineInterfaces.getModelInfo().getModelIndex(csgo::EconItemDefinition::from(retSpoofGadgets->client, def).getPlayerDisplayModel());

    const auto worldModel = csgo::Entity::from(retSpoofGadgets->client, clientInterfaces.getEntityList().getEntityFromHandle(viewModelWeapon.weaponWorldModel()));
    if (worldModel.getPOD() == nullptr)
        return;

    worldModel.modelIndex() = engineInterfaces.getModelInfo().getModelIndex(csgo::EconItemDefinition::from(retSpoofGadgets->client, def).getWorldDisplayModel());
}

// Without the item server the game always hands out the default weapon of a slot, and servers give weapons directly.
// So a weapon that isn't the equipped one of its slot gets the newest skin made for it.
static std::optional<std::list<inventory_changer::inventory::Item>::const_iterator> findSkinForWeapon(const inventory_changer::backend::BackendSimulator& backend, WeaponId weaponID) noexcept
{
    const auto& inventory = backend.getInventory();
    for (auto it = inventory.cend(); it != inventory.cbegin();) {
        --it;
        if (it->gameItem().isSkin() && it->gameItem().getWeaponID() == weaponID && backend.getItemID(it) == inventory_changer::ItemId{})
            return it;
    }
    return {};
}

static std::optional<std::list<inventory_changer::inventory::Item>::const_iterator> getWeaponSkin(const inventory_changer::backend::BackendSimulator& backend, csgo::Team team, std::uint8_t loadoutSlot, WeaponId weaponID) noexcept
{
    if (const auto item = getItemFromLoadout(backend.getLoadout(), team, loadoutSlot); item.has_value() && (*item)->gameItem().getWeaponID() == weaponID)
        return item;
    return findSkinForWeapon(backend, weaponID);
}

// The skin a weapon was painted with without the item server.
static std::optional<std::list<inventory_changer::inventory::Item>::const_iterator> findPaintedSkin(const inventory_changer::InventoryChanger& inventoryChanger, const csgo::Entity& weapon) noexcept
{
    const auto& inventory = inventoryChanger.getBackend().getInventory();
    for (auto it = inventory.cend(); it != inventory.cbegin();) {
        --it;
        if (!it->gameItem().isSkin() || it->gameItem().getWeaponID() != weapon.itemDefinitionIndex() || inventoryChanger.getBackend().getItemID(it) != inventory_changer::ItemId{})
            continue;
        const auto skin = get<inventory_changer::inventory::Skin>(*it);
        if (skin && inventoryChanger.getGameItemLookup().getStorage().getPaintKit(it->gameItem()).id == weapon.fallbackPaintKit()
            && skin->seed == weapon.fallbackSeed() && skin->wear == weapon.fallbackWear() && skin->statTrak == weapon.fallbackStatTrak())
            return it;
    }
    return {};
}

static void applyWeapons(const inventory_changer::InventoryChanger& inventoryChanger, const csgo::Engine& engine, const ClientInterfaces& clientInterfaces, const OtherInterfaces& interfaces, const Memory& memory, const csgo::CSPlayerInventory& localInventory, const csgo::Entity& local) noexcept
{
    const auto localTeam = local.getTeamNumber();
    const auto localXuid = local.getSteamId(engine);
    const auto itemSchema = csgo::ItemSchema::from(retSpoofGadgets->client, memory.itemSystem().getItemSchema());

    const auto highestEntityIndex = clientInterfaces.getEntityList().getHighestEntityIndex();
    for (int i = memory.globalVars->maxClients + 1; i <= highestEntityIndex; ++i) {
        const auto entity = csgo::Entity::from(retSpoofGadgets->client, clientInterfaces.getEntityList().getEntity(i));
        if (entity.getPOD() == nullptr || !entity.isWeapon())
            continue;

        const auto weapon = entity;
        if (weapon.originalOwnerXuid() != localXuid)
            continue;

        const auto& definitionIndex = weapon.itemDefinitionIndex();
        if (Helpers::isKnife(definitionIndex))
            continue;

        const auto def = itemSchema.getItemDefinitionInterface(definitionIndex);
        if (!def)
            continue;

        const auto loadoutSlot = csgo::EconItemDefinition::from(retSpoofGadgets->client, def).getLoadoutSlot(localTeam);
        const auto optionalItem = getWeaponSkin(inventoryChanger.getBackend(), localTeam, loadoutSlot, definitionIndex);
        if (!optionalItem.has_value())
            continue;

        const auto& item = *optionalItem;

        const auto itemID = inventoryChanger.getBackend().getItemID(item);
        if (!itemID.has_value())
            continue;

        weapon.accountID() = localInventory.getAccountID();
        weapon.itemIDHigh() = std::uint32_t(static_cast<csgo::ItemId>(*itemID) >> 32);
        weapon.itemIDLow() = std::uint32_t(static_cast<csgo::ItemId>(*itemID) & 0xFFFFFFFF);
        if (static_cast<csgo::ItemId>(*itemID) == 0)
            updatePaint(weapon, applyPaintWithoutItemServer(inventoryChanger.getGameItemLookup().getStorage(), *item, weapon));
    }
}

static void onPostDataUpdateStart(const inventory_changer::InventoryChanger& inventoryChanger, const EngineInterfaces& engineInterfaces, const ClientInterfaces& clientInterfaces, const OtherInterfaces& interfaces, const Memory& memory, int localHandle) noexcept
{
    const auto local = csgo::Entity::from(retSpoofGadgets->client, clientInterfaces.getEntityList().getEntityFromHandle(localHandle));
    if (local.getPOD() == nullptr)
        return;

    const auto localInventory = csgo::CSPlayerInventory::from(retSpoofGadgets->client, memory.inventoryManager.getLocalInventory());
    if (localInventory.getPOD() == nullptr)
        return;

    applyKnife(engineInterfaces, clientInterfaces, interfaces, memory, inventoryChanger.getBackend(), inventoryChanger.getGameItemLookup().getStorage(), localInventory, local);
    applyWeapons(inventoryChanger, engineInterfaces.getEngine(), clientInterfaces, interfaces, memory, localInventory, local);
}

static bool hudUpdateRequired{ false };

static void updateHud(const Memory& memory) noexcept
{
    if (auto hud_weapons = memory.findHudElement(memory.hud, "CCSGO_HudWeaponSelection") - WIN32_LINUX(0x28, 62)) {
        for (int i = 0; i < *(hud_weapons + WIN32_LINUX(32, 52)); i++)
            i = memory.clearHudWeapon(hud_weapons, i);
    }
    hudUpdateRequired = false;
}

static void applyMusicKit(const Memory& memory, const inventory_changer::backend::BackendSimulator& backend) noexcept
{
    if (!localPlayer)
        return;

    const auto pr = *memory.playerResource;
    if (pr == nullptr)
        return;

    const auto optionalItem = backend.getLoadout().getItemInSlotNoTeam(54);
    if (!optionalItem.has_value())
        return;

    const auto& item = *optionalItem;
    if (!item->gameItem().isMusic())
        return;

    pr->musicID()[localPlayer.get().getNetworkable().index()] = backend.getGameItemLookup().getStorage().getMusicKit(item->gameItem()).id;
}

static void applyPlayerAgent(const inventory_changer::InventoryChanger& inventoryChanger, const csgo::ModelInfo& modelInfo, const ClientInterfaces& clientInterfaces, const OtherInterfaces& interfaces, const Memory& memory) noexcept
{
    if (!localPlayer)
        return;

    const auto optionalItem = getItemFromLoadout(inventoryChanger.getBackend().getLoadout(), localPlayer.get().getTeamNumber(), 38);
    if (!optionalItem.has_value())
        return;

    const auto item = *optionalItem;
    if (!item->gameItem().isAgent())
        return;

    const auto def = csgo::ItemSchema::from(retSpoofGadgets->client, memory.itemSystem().getItemSchema()).getItemDefinitionInterface(item->gameItem().getWeaponID());
    if (!def)
        return;

    const auto model = csgo::EconItemDefinition::from(retSpoofGadgets->client, def).getPlayerDisplayModel();
    if (!model)
        return;

    if (const auto agent = get<inventory_changer::inventory::Agent>(*item)) {
        for (std::size_t i = 0; i < agent->patches.size(); ++i) {
            if (const auto& patch = agent->patches[i]; patch.patchID != 0)
                localPlayer.get().playerPatchIndices()[i] = patch.patchID;
        }
    }

    const auto idx = modelInfo.getModelIndex(model);
    localPlayer.get().setModelIndex(idx);

    if (const auto ragdoll = csgo::Entity::from(retSpoofGadgets->client, clientInterfaces.getEntityList().getEntityFromHandle(localPlayer.get().ragdoll())); ragdoll.getPOD() != nullptr)
        ragdoll.setModelIndex(idx);
}

static void applyMedal(const Memory& memory, const inventory_changer::backend::Loadout& loadout) noexcept
{
    if (!localPlayer)
        return;

    const auto pr = *memory.playerResource;
    if (!pr)
        return;

    const auto optionalItem = loadout.getItemInSlotNoTeam(55);
    if (!optionalItem.has_value())
        return;

    const auto& item = *optionalItem;
    if (!item->gameItem().isCollectible() && !item->gameItem().isServiceMedal() && !item->gameItem().isTournamentCoin())
        return;

    pr->activeCoinRank()[localPlayer.get().getNetworkable().index()] = static_cast<int>(item->gameItem().getWeaponID());
}

struct EquipRequest {
    std::chrono::steady_clock::time_point time;
    std::uint64_t itemID;
    WeaponId weaponID;
    std::uint8_t counter = 0;
};
static std::vector<EquipRequest> equipRequests;

static void simulateItemUpdate(const Memory& memory, const EconItemViewFunctions& econItemViewFunctions, std::uint64_t itemID)
{
    const auto localInventory = csgo::CSPlayerInventory::from(retSpoofGadgets->client, memory.inventoryManager.getLocalInventory());
    if (localInventory.getPOD() == nullptr)
        return;

    if (const auto view = csgo::EconItemView::from(retSpoofGadgets->client, memory.findOrCreateEconItemViewForItemID(itemID), econItemViewFunctions); view.getPOD() != nullptr) {
        if (const auto soc = view.getSOCData())
            localInventory.soUpdated(localInventory.getSOID(), (csgo::SharedObjectPOD*)soc, 4);
    }
}

static void processEquipRequests(const Memory& memory, const EconItemViewFunctions& econItemViewFunctions)
{
    const auto now = std::chrono::steady_clock::now();
    for (auto it = equipRequests.begin(); it != equipRequests.end();) {
        if (now - it->time >= std::chrono::milliseconds{ 500 }) {
            if (it->counter == 0)
                simulateItemUpdate(memory, econItemViewFunctions, it->itemID);
            it = equipRequests.erase(it);
        } else {
            ++it;
        }
    }
}

[[nodiscard]] static bool isLocalPlayerMVP(const csgo::Engine& engine, const csgo::GameEvent& event)
{
    return localPlayer && localPlayer.get().getUserId(engine) == event.getInt("userid");
}

static bool windowOpen = false;

void inventory_changer::InventoryChanger::menuBarItem() noexcept
{
    if (ImGui::MenuItem("Skins")) {
        windowOpen = true;
        ImGui::SetWindowFocus("Skins");
        ImGui::SetWindowPos("Skins", { 100.0f, 100.0f });
    }
}

void inventory_changer::InventoryChanger::tabItem(const Memory& memory) noexcept
{
    if (ImGui::BeginTabItem("Skins")) {
        drawGUI(memory, true);
        ImGui::EndTabItem();
    }
}

static ImTextureID getItemIconTexture(const OtherInterfaces& interfaces, std::string_view iconpath) noexcept;

namespace
{

using inventory_changer::backend::BackendSimulator;
using inventory_changer::backend::ItemIterator;
using inventory_changer::backend::Loadout;

// Who can wear an item: each team on its own, or everybody at once (music kits and medals)
struct Side {
    const char* name;
    csgo::Team team;
};

constexpr Side counterTerrorists{ "ct", csgo::Team::CT };
constexpr Side terrorists{ "t", csgo::Team::TT };
constexpr Side bothTeams[]{ counterTerrorists, terrorists };
constexpr Side noTeam[]{ { "on", csgo::Team::None } };

[[nodiscard]] bool isWeaponSkin(const inventory_changer::game_items::Item& item) noexcept
{
    return item.isSkin() && !Helpers::isKnife(item.getWeaponID());
}

[[nodiscard]] std::span<const Side> getSides(const inventory_changer::game_items::Item& item) noexcept
{
    if (item.isGloves() || item.isAgent())
        return bothTeams;
    if (item.isMusic() || item.isCollectible() || item.isServiceMedal() || item.isTournamentCoin())
        return noTeam;
    if (!item.isSkin())
        return {};

    switch (item.getWeaponID()) {
    case WeaponId::Hkp2000:
    case WeaponId::Usp_s:
    case WeaponId::Fiveseven:
    case WeaponId::Mag7:
    case WeaponId::Mp9:
    case WeaponId::Famas:
    case WeaponId::M4A1:
    case WeaponId::M4a1_s:
    case WeaponId::Aug:
    case WeaponId::Scar20:
        return std::span{ bothTeams }.first(1);
    case WeaponId::Glock:
    case WeaponId::Tec9:
    case WeaponId::Sawedoff:
    case WeaponId::Mac10:
    case WeaponId::GalilAr:
    case WeaponId::Ak47:
    case WeaponId::Sg553:
    case WeaponId::G3SG1:
        return std::span{ bothTeams }.last(1);
    default:
        return bothTeams;
    }
}

[[nodiscard]] std::optional<Loadout::Slot> getSlot(const Memory& memory, const inventory_changer::game_items::Item& item, csgo::Team team) noexcept
{
    if (item.isGloves())
        return Loadout::Slot{ 41 };
    if (item.isAgent())
        return Loadout::Slot{ 38 };
    if (item.isMusic())
        return Loadout::Slot{ 54 };
    if (item.isCollectible() || item.isServiceMedal() || item.isTournamentCoin())
        return Loadout::Slot{ 55 };
    if (!item.isSkin())
        return {};
    if (Helpers::isKnife(item.getWeaponID()))
        return Loadout::Slot{ 0 };

    const auto def = csgo::ItemSchema::from(retSpoofGadgets->client, memory.itemSystem().getItemSchema()).getItemDefinitionInterface(item.getWeaponID());
    if (!def)
        return {};
    const auto slot = csgo::EconItemDefinition::from(retSpoofGadgets->client, def).getLoadoutSlot(team);
    return slot > 0 && slot < 0xFF ? std::make_optional(static_cast<Loadout::Slot>(slot)) : std::nullopt;
}

// what findSkinForWeapon() finds, for all weapons at once: the list asks for every item in every frame
using NewestSkins = std::unordered_map<WeaponId, ItemIterator>;

[[nodiscard]] NewestSkins findNewestSkins(const BackendSimulator& backend)
{
    NewestSkins newest;
    const auto& inventory = backend.getInventory();
    for (auto it = inventory.begin(); it != inventory.end(); ++it) {
        if (it->gameItem().isSkin() && backend.getItemID(it) == inventory_changer::ItemId{})
            newest.insert_or_assign(it->gameItem().getWeaponID(), it);
    }
    return newest;
}

[[nodiscard]] bool isWorn(const BackendSimulator& backend, const Memory& memory, const NewestSkins& newestSkins, ItemIterator item, csgo::Team team) noexcept
{
    const auto& gameItem = item->gameItem();
    const auto slot = getSlot(memory, gameItem, team);
    if (!slot.has_value())
        return false;
    const auto inSlot = getItemFromLoadout(backend.getLoadout(), team, *slot);
    if (!isWeaponSkin(gameItem) || (inSlot.has_value() && (*inSlot)->gameItem().getWeaponID() == gameItem.getWeaponID()))
        return inSlot == item;
    const auto newest = newestSkins.find(gameItem.getWeaponID()); // see getWeaponSkin()
    return newest != newestSkins.end() && newest->second == item;
}

// The item could be gone by the time a change of the menu is made
// and after a load another one could be at the same address
[[nodiscard]] std::optional<ItemIterator> findItem(const BackendSimulator& backend, const inventory_changer::inventory::Item* item, const inventory_changer::game_items::Item* gameItem)
{
    const auto& inventory = backend.getInventory();
    const auto it = std::ranges::find_if(inventory, [item, gameItem](const auto& other) { return &other == item && &other.gameItem() == gameItem; });
    return it != inventory.end() ? std::optional<ItemIterator>{ it } : std::nullopt;
}

ItemIterator addItem(BackendSimulator& backend, const inventory_changer::game_items::Item& gameItem)
{
    return backend.getInventoryHandler().addItem(inventory_changer::inventory::Item{ gameItem, backend.getItemGenerator().createDefaultItemProperties(gameItem) }, true);
}

void wear(BackendSimulator& backend, const Memory& memory, ItemIterator item, csgo::Team team)
{
    const auto& gameItem = item->gameItem();
    const auto slot = getSlot(memory, gameItem, team);
    if (!slot.has_value())
        return;

    const auto loadout = backend.getLoadoutHandler();
    if (isWeaponSkin(gameItem)) {
        // The newest skin is used where another weapon has the slot, see findSkinForWeapon().
        // The other team keeps the skin it has.
        const auto otherTeam = team == csgo::Team::CT ? csgo::Team::TT : csgo::Team::CT;
        const bool bothCanBuy = getSides(gameItem).size() == 2;
        if (const auto otherSlot = getSlot(memory, gameItem, otherTeam); otherSlot.has_value()) {
            const auto inOtherSlot = getItemFromLoadout(backend.getLoadout(), otherTeam, *otherSlot);
            const bool sameWeapon = inOtherSlot.has_value() && (*inOtherSlot)->gameItem().getWeaponID() == gameItem.getWeaponID();
            if (!bothCanBuy && sameWeapon)
                loadout.equipItem(item, *otherSlot, otherTeam); // a picked up one looks the same
            else if (const auto newest = findSkinForWeapon(backend, gameItem.getWeaponID()); bothCanBuy && !inOtherSlot.has_value() && newest.has_value())
                loadout.equipItem(*newest, *otherSlot, otherTeam);
        }
        if (backend.getItemID(item) == inventory_changer::ItemId{})
            backend.getInventoryHandler().moveItemToFront(item);
    }
    loadout.equipItem(item, *slot, team);
}

enum class Category {
    All,
    Used,
    Knives,
    Gloves,
    Pistols,
    Smgs,
    Rifles,
    Heavy,
    Agents,
    Other
};

constexpr const char* categoryNames[]{ "all", "in use", "knives", "gloves", "pistols", "smgs", "rifles", "heavy", "agents", "other" };

[[nodiscard]] Category getCategory(const inventory_changer::game_items::Item& item) noexcept
{
    if (item.isGloves())
        return Category::Gloves;
    if (item.isAgent())
        return Category::Agents;
    if (item.isSkin()) {
        if (Helpers::isKnife(item.getWeaponID()))
            return Category::Knives;
        switch (getWeaponClass(item.getWeaponID())) {
        case 35: return Category::Pistols;
        case 36: return Category::Heavy;
        case 37: return Category::Smgs;
        case 38: return Category::Rifles;
        }
    }
    return Category::Other;
}

[[nodiscard]] ImU32 getRarityColor(EconRarity rarity) noexcept
{
    constexpr auto rarityColors = std::to_array<ImU32>({
        IM_COL32(106,  97,  85, 255),
        IM_COL32(176, 195, 217, 255),
        IM_COL32( 94, 152, 217, 255),
        IM_COL32( 75, 105, 255, 255),
        IM_COL32(136,  71, 255, 255),
        IM_COL32(211,  44, 230, 255),
        IM_COL32(235,  75,  75, 255),
        IM_COL32(228, 174,  57, 255)
    });
    return rarityColors[static_cast<std::size_t>(rarity) < rarityColors.size() ? static_cast<std::size_t>(rarity) : 0];
}

constexpr auto rowHeight = 34.0f;

[[nodiscard]] float buttonWidth(const char* text) noexcept
{
    return ImGui::CalcTextSize(text, nullptr, true).x + ImGui::GetStyle().FramePadding.x * 2.0f;
}

// Rarity, picture and name. The buttons are drawn over it, placeInRow() puts them at a distance from the right end.
void drawItemRow(const OtherInterfaces& interfaces, const Memory& memory, const inventory_changer::game_items::Storage& storage, const inventory_changer::game_items::Item& item) noexcept
{
    const auto pos = ImGui::GetCursorScreenPos();
    const auto end = pos + ImVec2{ ImGui::GetContentRegionAvail().x, rowHeight };
    const auto drawList = ImGui::GetWindowDrawList();

    if (ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) && ImGui::IsMouseHoveringRect(pos, end))
        drawList->AddRectFilled(pos, end, ImGui::GetColorU32(ImGuiCol_HeaderHovered), 2.0f);
    drawList->AddRectFilled(pos + ImVec2{ 0.0f, 6.0f }, ImVec2{ pos.x + 2.0f, end.y - 6.0f }, getRarityColor(item.getRarity()));

    const auto iconMin = pos + ImVec2{ 10.0f, 3.0f };
    const auto iconMax = iconMin + ImVec2{ 37.0f, 28.0f };
    if (const auto icon = getItemIconTexture(interfaces, item.getIconPath())) {
        drawList->AddImage(icon, iconMin, iconMax);
        if (ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(iconMin, iconMax)) {
            ImGui::BeginTooltip();
            ImGui::Image(icon, ImVec2{ 200.0f, 150.0f });
            ImGui::EndTooltip();
        }
    }

    const std::string name{ inventory_changer::WeaponNames::instance(interfaces, memory).getWeaponName(item.getWeaponID()) };
    const auto& paint = getItemName(storage, item).forDisplay;
    const ImVec2 textPos{ iconMax.x + 12.0f, pos.y + (rowHeight - ImGui::GetTextLineHeight()) * 0.5f };
    drawList->AddText(textPos, ImGui::GetColorU32(ImGuiCol_TextDisabled), name.c_str());
    drawList->AddText(ImVec2{ textPos.x + (name.empty() ? 0.0f : ImGui::CalcTextSize(name.c_str()).x + ImGui::CalcTextSize("  ").x), textPos.y }, ImGui::GetColorU32(ImGuiCol_Text), paint.data(), paint.data() + paint.size());

    ImGui::Dummy(ImVec2{ 0.0f, rowHeight });
}

void placeInRow(const ImVec2& row, float width, float fromRight) noexcept
{
    ImGui::SetCursorScreenPos(ImVec2{ row.x + width - fromRight, row.y + (rowHeight - ImGui::GetFrameHeight()) * 0.5f });
}

}

namespace inventory_changer
{

[[nodiscard]] InventoryChangerReturnAddresses createInventoryChangerReturnAddresses(const ClientPatternFinder& clientPatternFinder)
{
    return InventoryChangerReturnAddresses{
        .setStickerToolSlotGetArgAsNumber = clientPatternFinder.setStickerToolSlotGetArgAsNumber(),
        .wearItemStickerGetArgAsString = clientPatternFinder.wearItemStickerGetArgAsString(),
        .setNameToolStringGetArgAsString = clientPatternFinder.setNameToolStringGetArgAsString(),
        .clearCustomNameGetArgAsString = clientPatternFinder.clearCustomNameGetArgAsString(),
        .deleteItemGetArgAsString = clientPatternFinder.deleteItemGetArgAsString(),
        .setStatTrakSwapToolItemsGetArgAsString = clientPatternFinder.setStatTrakSwapToolItemsGetArgAsString(),
        .acknowledgeNewItemByItemIDGetArgAsString = clientPatternFinder.acknowledgeNewItemByItemIDGetArgAsString(),
        .setItemAttributeValueAsyncGetArgAsString = clientPatternFinder.setItemAttributeValueAsyncGetArgAsString(),
        .setMyPredictionUsingItemIdGetNumArgs = clientPatternFinder.setMyPredictionUsingItemIdGetNumArgs(),
        .getMyPredictionTeamIDGetArgAsString = clientPatternFinder.getMyPredictionTeamIDGetArgAsString(),
        .setInventorySortAndFiltersGetArgAsString = clientPatternFinder.setInventorySortAndFiltersGetArgAsString(),
        .getInventoryCountSetResultInt = clientPatternFinder.getInventoryCountSetResultInt(),
        .performItemCasketTransactionGetArgAsString = clientPatternFinder.performItemCasketTransactionGetArgAsString(),
        .useToolGetArgAsString = clientPatternFinder.useToolGetArgAsString()
    };
}

struct NameComparator {
    NameComparator(const game_items::Storage& gameItemStorage, const WeaponNames& weaponNames)
        : gameItemStorage{ gameItemStorage }, weaponNames{ weaponNames } {}

    [[nodiscard]] bool operator()(const game_items::Item& a, const game_items::Item& b) const
    {
         if (a.getWeaponID() == b.getWeaponID())
            return getItemName(gameItemStorage, a).forSearch < getItemName(gameItemStorage, b).forSearch;
        const auto comp = weaponNames.getWeaponNameUpper(a.getWeaponID()).compare(weaponNames.getWeaponNameUpper(b.getWeaponID()));
        if (comp == 0)
            return a.getWeaponID() < b.getWeaponID();
        return comp < 0;
    }

private:
    const game_items::Storage& gameItemStorage;
    const WeaponNames& weaponNames;
};

void InventoryChanger::scheduleHudUpdate() noexcept
{
    fullUpdateWanted = true;
}

InventoryChanger::Lock InventoryChanger::lockForMenu() const
{
    return Lock{ sync->items, std::chrono::milliseconds{ 20 } };
}

void InventoryChanger::changeLater(std::function<void()> change)
{
    const std::scoped_lock lock{ sync->pending };
    sync->changes.push_back(std::move(change));
}

void InventoryChanger::applyChanges()
{
    std::vector<std::function<void()>> changes;
    {
        const std::scoped_lock lock{ sync->pending };
        changes.swap(sync->changes);
    }
    if (changes.empty())
        return;

    const auto lock = lockForGame();
    for (const auto& change : changes)
        change();
    ++sync->changeCount;
}

void InventoryChanger::drawGUI(const Memory& memory, bool contentOnly)
{
    if (!contentOnly) {
        if (!windowOpen)
            return;
        ImGui::SetNextWindowSize({ 700.0f, 400.0f });
        if (!ImGui::Begin("Skins", &windowOpen, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
            ImGui::End();
            return;
        }
    }

    const auto lock = lockForMenu();
    if (!lock.owns_lock()) {
        ImGui::TextDisabled("One moment..");
        if (!contentOnly)
            ImGui::End();
        return;
    }

    static std::string filter;
    static std::wstring filterUpper;
    static bool isInAddMode = false;
    static auto category = Category::All;

    const auto& gameItemStorage = getGameItemLookup().getStorage();
    const auto& weaponNames = inventory_changer::WeaponNames::instance(otherInterfaces, memory);
    const auto& style = ImGui::GetStyle();

    bool filterChanged = false;
    const auto switchTo = [&filterChanged](bool addMode) {
        filterChanged = isInAddMode != addMode;
        isInAddMode = addMode;
        if (addMode && category == Category::Used)
            category = Category::All;
    };

    if (rice::chip(("my skins (" + std::to_string(backend.getInventory().size()) + ")###my skins").c_str(), !isInAddMode))
        switchTo(false);
    rice::help("my skins", "skins");
    ImGui::SameLine();
    if (rice::chip("add skins", isInAddMode))
        switchTo(true);
    rice::help("add skins", "skins");
    ImGui::SameLine();
    const char* const button = isInAddMode ? "Add all in list" : "Refresh";
    ImGui::SetNextItemWidth(-(buttonWidth(button) + style.ItemSpacing.x));
    if (ImGui::InputTextWithHint("##search", isInAddMode ? "search skins, knives, gloves, agents, music kits.." : "search your skins", &filter)) {
        filterUpper = Helpers::ToUpperConverter{}.toUpper(Helpers::toWideString(filter));
        filterChanged = true;
    }
    rice::help("search", "skins");
    ImGui::SameLine();
    const bool buttonClicked = ImGui::Button(button);
    rice::help(button, "skins");

    for (int i = 0; i < IM_ARRAYSIZE(categoryNames); ++i) {
        if (isInAddMode && static_cast<Category>(i) == Category::Used)
            continue;
        if (i > 0)
            rice::nextChip(categoryNames[i]);
        if (rice::chip(categoryNames[i], static_cast<int>(category) == i)) {
            category = static_cast<Category>(i);
            filterChanged = true;
        }
        rice::help("category", "skins");
    }

    const auto passesFilter = [&gameItemStorage, &weaponNames](const game_items::Item& item) {
        if (category != Category::All && category != Category::Used && getCategory(item) != category)
            return false;
        for (const auto word : ranges::views::split(filterUpper, L' ')) {
            if (word.empty())
                continue; // after a space
            if (ranges::search(weaponNames.getWeaponNameUpper(item.getWeaponID()), word).empty() && ranges::search(getItemName(gameItemStorage, item).forSearch, word).empty())
                return false;
        }
        return true;
    };

    if (isInAddMode) {
        static SortFilter gameItemList{ gameItemStorage.getItems() };
        static std::vector<int> toAddCount(gameItemList.totalItemCount(), 1);
        static std::vector<std::pair<std::size_t, const game_items::Item*>> shown;

        if (static bool sorted = false; !sorted) {
            gameItemList.sort(inventory_changer::NameComparator{ gameItemStorage, weaponNames });
            sorted = true;
            filterChanged = true;
        }
        if (filterChanged) {
            gameItemList.filter(passesFilter);
            shown.clear();
            for (const auto& [i, gameItem] : gameItemList.getItems())
                shown.emplace_back(i, &gameItem);
        }

        if (buttonClicked) {
            changeLater([this, items = shown] {
                for (const auto& [_, gameItem] : items)
                    addItem(backend, *gameItem);
                scheduleHudUpdate();
            });
        }

        if (ImGui::BeginChild("##scrollarea", ImVec2{ 0.0f, 0.0f })) {
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2{ style.ItemSpacing.x, 0.0f });
            ImGuiListClipper clipper;
            clipper.Begin(static_cast<int>(shown.size()), rowHeight);
            while (clipper.Step()) {
                for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
                    const auto& [i, gameItem] = shown[row];
                    ImGui::PushID(static_cast<int>(i));
                    const auto pos = ImGui::GetCursorScreenPos();
                    const auto width = ImGui::GetContentRegionAvail().x;
                    drawItemRow(otherInterfaces, memory, gameItemStorage, *gameItem);
                    const auto next = ImGui::GetCursorScreenPos();

                    const auto addWidth = buttonWidth("Add") + 6.0f;
                    placeInRow(pos, width, addWidth + 86.0f);
                    ImGui::SetNextItemWidth(80.0f);
                    ImGui::InputInt("##count", &toAddCount[i]);
                    rice::help("count", "skins");
                    toAddCount[i] = (std::clamp)(toAddCount[i], 1, 1000);

                    placeInRow(pos, width, addWidth);
                    if (ImGui::Button("Add")) {
                        changeLater([this, &memory, gameItem = gameItem, count = toAddCount[i]] {
                            for (int j = 1; j < count; ++j)
                                addItem(backend, *gameItem);
                            const auto added = addItem(backend, *gameItem);
                            for (const auto& side : getSides(*gameItem))
                                wear(backend, memory, added, side.team);
                            scheduleHudUpdate();
                        });
                        toAddCount[i] = 1;
                    }
                    rice::help(getSides(*gameItem).empty() ? "Add only" : "Add", "skins");

                    ImGui::SetCursorScreenPos(next);
                    ImGui::PopID();
                }
            }
            ImGui::PopStyleVar();
        }
        ImGui::EndChild();
    } else {
        if (buttonClicked)
            changeLater([this] { scheduleHudUpdate(); });

        const auto& inventory = backend.getInventory();
        const auto newestSkins = findNewestSkins(backend);
        static std::vector<ItemIterator> shown; // only valid in this frame
        shown.clear();
        for (auto it = inventory.begin(); it != inventory.end(); ++it) {
            if (it->getState() != inventory::Item::State::Default || !passesFilter(it->gameItem()))
                continue;
            if (category == Category::Used && std::ranges::none_of(getSides(it->gameItem()), [&](const auto& side) { return isWorn(backend, memory, newestSkins, it, side.team); }))
                continue;
            shown.push_back(it);
        }
        // by name, so that the rows stay where they are when another skin is worn. Too slow for a whole game's worth of skins.
        if (shown.size() <= 2000) {
            std::ranges::stable_sort(shown, [comparator = NameComparator{ gameItemStorage, weaponNames }](ItemIterator a, ItemIterator b) {
                const auto categoryA = getCategory(a->gameItem()), categoryB = getCategory(b->gameItem());
                if (categoryA != categoryB)
                    return categoryA < categoryB;
                if (comparator(a->gameItem(), b->gameItem()))
                    return true;
                if (comparator(b->gameItem(), a->gameItem()))
                    return false;
                return std::less{}(std::to_address(a), std::to_address(b));
            });
        }

        std::optional<ItemIterator> toDelete, toWear;
        auto wearTeam = csgo::Team::None;
        bool takeOff = false;

        if (ImGui::BeginChild("##scrollarea2", ImVec2{ 0.0f, 0.0f })) {
            if (shown.empty())
                ImGui::TextDisabled(inventory.empty() ? "No skins yet, choose some under \"add skins\"." : "Nothing found.");

            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2{ style.ItemSpacing.x, 0.0f });
            ImGuiListClipper clipper;
            clipper.Begin(static_cast<int>(shown.size()), rowHeight);
            while (clipper.Step()) {
                for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
                    const auto item = shown[row];
                    const auto& gameItem = item->gameItem();
                    ImGui::PushID(std::to_address(item));
                    const auto pos = ImGui::GetCursorScreenPos();
                    const auto width = ImGui::GetContentRegionAvail().x;
                    drawItemRow(otherInterfaces, memory, gameItemStorage, gameItem);
                    const auto next = ImGui::GetCursorScreenPos();

                    const auto deleteWidth = buttonWidth("Delete") + 6.0f;
                    placeInRow(pos, width, deleteWidth);
                    if (ImGui::Button("Delete"))
                        toDelete = item;
                    rice::help("Delete skin", "skins");

                    const auto terroristsAt = deleteWidth + 14.0f + buttonWidth("t");
                    const auto counterTerroristsAt = terroristsAt + 6.0f + buttonWidth("ct");
                    for (const auto& side : getSides(gameItem)) {
                        const bool worn = isWorn(backend, memory, newestSkins, item, side.team);
                        placeInRow(pos, width, side.team == csgo::Team::TT ? terroristsAt : counterTerroristsAt);
                        const bool clicked = rice::chip(side.name, worn);
                        // a weapon always has the newest skin made for it, unless another one is chosen
                        const bool canTakeOff = !isWeaponSkin(gameItem);
                        if (clicked && (!worn || canTakeOff)) {
                            toWear = item;
                            wearTeam = side.team;
                            takeOff = worn;
                        }
                        rice::tip(!worn ? "Not worn, click to wear it" : canTakeOff ? "Worn, click to take it off" : "Worn. Click another skin of this weapon to change it.");
                    }

                    ImGui::SetCursorScreenPos(next);
                    ImGui::PopID();
                }
            }
            ImGui::PopStyleVar();
        }
        ImGui::EndChild();

        if (toDelete.has_value()) {
            changeLater([this, wanted = std::to_address(*toDelete), gameItem = &(*toDelete)->gameItem()] {
                if (const auto item = findItem(backend, wanted, gameItem); item.has_value()) {
                    backend.getItemRemovalHandler()(*item);
                    scheduleHudUpdate();
                }
            });
        } else if (toWear.has_value()) {
            changeLater([this, &memory, wanted = std::to_address(*toWear), gameItem = &(*toWear)->gameItem(), wearTeam, takeOff] {
                const auto item = findItem(backend, wanted, gameItem);
                if (!item.has_value())
                    return;
                if (takeOff)
                    backend.getLoadoutHandler().unequipItem(*item, wearTeam);
                else
                    wear(backend, memory, *item, wearTeam);
                scheduleHudUpdate();
            });
        }
    }

    if (!contentOnly)
        ImGui::End();
}

}

[[nodiscard]] static bool isDefaultKnifeNameLocalizationString(std::string_view string) noexcept
{
    return string == "#SFUI_WPNHUD_Knife" || string == "#SFUI_WPNHUD_Knife_T";
}

static void appendProtobufString(std::string_view string, std::vector<char>& buffer) noexcept
{
    assert(string.length() < 128);
    buffer.push_back(0x1A);
    buffer.push_back(static_cast<char>(string.length()));
    std::ranges::copy(string, std::back_inserter(buffer));
}

[[nodiscard]] static std::vector<char> buildTextUserMessage(int destination, std::string_view string1, std::string_view string2, std::string_view string3 = {}) noexcept
{
    std::vector<char> buffer{ 0x8, static_cast<char>(destination) };
    appendProtobufString(string1, buffer);
    appendProtobufString(string2, buffer);
    appendProtobufString(string3, buffer);
    // game client expects text protobuf to contain 5 strings
    appendProtobufString("", buffer);
    appendProtobufString("", buffer);
    return buffer;
}

static std::uint64_t stringToUint64(std::string_view str) noexcept
{
    std::uint64_t result = 0;
    std::from_chars(str.data(), str.data() + str.size(), result);
    return result;
}

struct Icon {
    Texture texture;
    int lastReferencedFrame = 0;
};

static std::unordered_map<std::string, Icon> iconTextures;

static ImTextureID getItemIconTexture(const OtherInterfaces& interfaces, std::string_view iconpath) noexcept
{
    if (iconpath.empty())
        return 0;

    auto& icon = iconTextures[std::string{ iconpath }];
    if (!icon.texture.get()) {
        static int frameCount = 0;
        static float timeSpentThisFrame = 0.0f;
        static int loadedThisFrame = 0;

        if (frameCount != ImGui::GetFrameCount()) {
            frameCount = ImGui::GetFrameCount();
            timeSpentThisFrame = 0.0f;
            // memory->debugMsg("LOADED %d ICONS\n", loadedThisFrame);
            loadedThisFrame = 0;
        }

        if (timeSpentThisFrame > 0.01f)
            return 0;

        ++loadedThisFrame;

        const auto start = std::chrono::steady_clock::now();

        auto handle = interfaces.getBaseFileSystem().open(("resource/flash/" + std::string{ iconpath } + (iconpath.find("status_icons") != std::string_view::npos ? "" : "_large") + ".png").c_str(), "r", "GAME");
        if (!handle)
            handle = interfaces.getBaseFileSystem().open(("resource/flash/" + std::string{ iconpath } + ".png").c_str(), "r", "GAME");

        assert(handle);
        if (handle) {
            if (const auto size = interfaces.getBaseFileSystem().size(handle); size > 0) {
                const auto buffer = std::make_unique<std::uint8_t[]>(size);
                if (interfaces.getBaseFileSystem().read(buffer.get(), size, handle) > 0) {
                    int width, height;
                    stbi_set_flip_vertically_on_load_thread(false);

                    if (const auto data = stbi_load_from_memory((const stbi_uc*)buffer.get(), size, &width, &height, nullptr, STBI_rgb_alpha)) {
                        icon.texture.init(width, height, data);
                        stbi_image_free(data);
                    } else {
                        assert(false);
                    }
                }
            }
            interfaces.getBaseFileSystem().close(handle);
        }

        const auto end = std::chrono::steady_clock::now();
        timeSpentThisFrame += std::chrono::duration<float>(end - start).count();
    }
    icon.lastReferencedFrame = ImGui::GetFrameCount();
    return icon.texture.get();
}

void inventory_changer::InventoryChanger::clearItemIconTextures() noexcept
{
    iconTextures.clear();
}

void inventory_changer::InventoryChanger::clearUnusedItemIconTextures() noexcept
{
    constexpr auto maxIcons = 30;
    const auto frameCount = ImGui::GetFrameCount();
    while (iconTextures.size() > maxIcons) {
        const auto oldestIcon = std::ranges::min_element(iconTextures, {}, [](const auto& icon) { return icon.second.lastReferencedFrame; });
        if (oldestIcon->second.lastReferencedFrame == frameCount)
            break;

        iconTextures.erase(oldestIcon);
    }
}

static int remapKnifeAnim(WeaponId weaponID, const int sequence, Helpers::RandomGenerator& randomGenerator) noexcept
{
    enum Sequence
    {
        SEQUENCE_DEFAULT_DRAW = 0,
        SEQUENCE_DEFAULT_IDLE1 = 1,
        SEQUENCE_DEFAULT_IDLE2 = 2,
        SEQUENCE_DEFAULT_LIGHT_MISS1 = 3,
        SEQUENCE_DEFAULT_LIGHT_MISS2 = 4,
        SEQUENCE_DEFAULT_HEAVY_MISS1 = 9,
        SEQUENCE_DEFAULT_HEAVY_HIT1 = 10,
        SEQUENCE_DEFAULT_HEAVY_BACKSTAB = 11,
        SEQUENCE_DEFAULT_LOOKAT01 = 12,

        SEQUENCE_BUTTERFLY_DRAW = 0,
        SEQUENCE_BUTTERFLY_DRAW2 = 1,
        SEQUENCE_BUTTERFLY_LOOKAT01 = 13,
        SEQUENCE_BUTTERFLY_LOOKAT03 = 15,

        SEQUENCE_FALCHION_IDLE1 = 1,
        SEQUENCE_FALCHION_HEAVY_MISS1 = 8,
        SEQUENCE_FALCHION_HEAVY_MISS1_NOFLIP = 9,
        SEQUENCE_FALCHION_LOOKAT01 = 12,
        SEQUENCE_FALCHION_LOOKAT02 = 13,

        SEQUENCE_DAGGERS_IDLE1 = 1,
        SEQUENCE_DAGGERS_LIGHT_MISS1 = 2,
        SEQUENCE_DAGGERS_LIGHT_MISS5 = 6,
        SEQUENCE_DAGGERS_HEAVY_MISS2 = 11,
        SEQUENCE_DAGGERS_HEAVY_MISS1 = 12,

        SEQUENCE_BOWIE_IDLE1 = 1,
    };

    switch (weaponID) {
    case WeaponId::Butterfly:
        switch (sequence) {
        case SEQUENCE_DEFAULT_DRAW:
            return randomGenerator(std::uniform_int_distribution<>{ SEQUENCE_BUTTERFLY_DRAW, SEQUENCE_BUTTERFLY_DRAW2 });
        case SEQUENCE_DEFAULT_LOOKAT01:
            return randomGenerator(std::uniform_int_distribution<>{ SEQUENCE_BUTTERFLY_LOOKAT01, SEQUENCE_BUTTERFLY_LOOKAT03 });
        default:
            return sequence + 1;
        }
    case WeaponId::Falchion:
        switch (sequence) {
        case SEQUENCE_DEFAULT_DRAW:
        case SEQUENCE_DEFAULT_IDLE1:
        case SEQUENCE_DEFAULT_HEAVY_HIT1:
        case SEQUENCE_DEFAULT_HEAVY_BACKSTAB:
            return sequence;
        case SEQUENCE_DEFAULT_HEAVY_MISS1:
            return randomGenerator(std::uniform_int_distribution<>{ SEQUENCE_FALCHION_HEAVY_MISS1, SEQUENCE_FALCHION_HEAVY_MISS1_NOFLIP });
        case SEQUENCE_DEFAULT_LOOKAT01:
            return randomGenerator(std::uniform_int_distribution<>{ SEQUENCE_FALCHION_LOOKAT01, SEQUENCE_FALCHION_LOOKAT02 });
        default:
            return sequence - 1;
        }
    case WeaponId::Daggers:
        switch (sequence) {
        case SEQUENCE_DEFAULT_IDLE2:
            return SEQUENCE_DAGGERS_IDLE1;
        case SEQUENCE_DEFAULT_LIGHT_MISS1:
        case SEQUENCE_DEFAULT_LIGHT_MISS2:
            return randomGenerator(std::uniform_int_distribution<>{ SEQUENCE_DAGGERS_LIGHT_MISS1, SEQUENCE_DAGGERS_LIGHT_MISS5 });
        case SEQUENCE_DEFAULT_HEAVY_MISS1:
            return randomGenerator(std::uniform_int_distribution<>{ SEQUENCE_DAGGERS_HEAVY_MISS2, SEQUENCE_DAGGERS_HEAVY_MISS1 });
        case SEQUENCE_DEFAULT_HEAVY_HIT1:
        case SEQUENCE_DEFAULT_HEAVY_BACKSTAB:
        case SEQUENCE_DEFAULT_LOOKAT01:
            return sequence + 3;
        case SEQUENCE_DEFAULT_DRAW:
        case SEQUENCE_DEFAULT_IDLE1:
            return sequence;
        default:
            return sequence + 2;
        }
    case WeaponId::Bowie:
        switch (sequence) {
        case SEQUENCE_DEFAULT_DRAW:
        case SEQUENCE_DEFAULT_IDLE1:
            return sequence;
        case SEQUENCE_DEFAULT_IDLE2:
            return SEQUENCE_BOWIE_IDLE1;
        default:
            return sequence - 1;
        }
    case WeaponId::Ursus:
    case WeaponId::SkeletonKnife:
    case WeaponId::NomadKnife:
    case WeaponId::Paracord:
    case WeaponId::SurvivalKnife:
        switch (sequence) {
        case SEQUENCE_DEFAULT_DRAW:
            return randomGenerator(std::uniform_int_distribution<>{ SEQUENCE_BUTTERFLY_DRAW, SEQUENCE_BUTTERFLY_DRAW2 });
        case SEQUENCE_DEFAULT_LOOKAT01:
            return randomGenerator(std::uniform_int_distribution<>{ SEQUENCE_BUTTERFLY_LOOKAT01, Sequence(14) });
        default:
            return sequence + 1;
        }
    case WeaponId::Stiletto:
        switch (sequence) {
        case SEQUENCE_DEFAULT_LOOKAT01:
            return randomGenerator(std::uniform_int_distribution<>{ 12, 13 });
        }
    case WeaponId::Talon:
        switch (sequence) {
        case SEQUENCE_DEFAULT_LOOKAT01:
            return randomGenerator(std::uniform_int_distribution<>{ 14, 15 });
        }
    default:
        return sequence;
    }
}

namespace inventory_changer
{

void InventoryChanger::onSoUpdated(const csgo::SharedObject& object) noexcept
{
    if (object.getTypeID() == 43 /* = k_EEconTypeDefaultEquippedDefinitionInstanceClient */) {
        WeaponId& weaponID = *reinterpret_cast<WeaponId*>(std::uintptr_t(object.getPOD()) + WIN32_LINUX(0x10, 0x1C));
        if (const auto it = std::ranges::find(equipRequests, weaponID, &EquipRequest::weaponID); it != equipRequests.end()) {
            ++it->counter;
            weaponID = WeaponId{};
        }
    }
}

void InventoryChanger::run(const Memory& memory, csgo::FrameStage stage) noexcept
{
    if (sync->stopped)
        return;

    static int localPlayerHandle = -1;

    if (localPlayer)
        localPlayerHandle = localPlayer.get().handle();

    if (stage == csgo::FrameStage::NET_UPDATE_POSTDATAUPDATE_START) {
        onPostDataUpdateStart(*this, engineInterfaces, clientInterfaces, otherInterfaces, memory, localPlayerHandle);
        if (hudUpdateRequired && localPlayer && !localPlayer.get().getNetworkable().isDormant())
            updateHud(memory);
    }

    if (stage != csgo::FrameStage::RENDER_START)
        return;

    applyChanges();

    const auto localInventory = csgo::CSPlayerInventory::from(retSpoofGadgets->client, memory.inventoryManager.getLocalInventory());
    if (localInventory.getPOD() == nullptr)
        return;

    if (localPlayer)
        applyGloves(engineInterfaces, clientInterfaces, otherInterfaces, memory, backend, getGameItemLookup().getStorage(), localInventory, localPlayer.get());

    applyMusicKit(memory, backend);
    applyPlayerAgent(*this, engineInterfaces.getModelInfo(), clientInterfaces, otherInterfaces, memory);
    applyMedal(memory, backend.getLoadout());

    processEquipRequests(memory, gameInventory.getEconItemViewFunctions());
    if (backend.hasPendingResponses()) {
        const auto lock = lockForGame();
        backend.run(gameInventory, std::chrono::milliseconds{ 300 });
    }

    // New items can be worn once their responses are through. The game has to load everything again after that,
    // what you already hold would get the paint of the old model and the gloves over the default ones.
    if (fullUpdateWanted && !backend.hasPendingResponses()) {
        fullUpdateWanted = false;
        otherInterfaces.getCvar().findVar(csgo::cl_fullupdate)->changeCallback();
        hudUpdateRequired = true;
    }
}

InventoryChanger createInventoryChanger(const EngineInterfaces& engineInterfaces, const ClientInterfaces& clientInterfaces, const OtherInterfaces& interfaces, const Memory& memory, const ClientPatternFinder& clientPatternFinder, Helpers::RandomGenerator& randomGenerator)
{
    auto itemSchema = csgo::ItemSchema::from(retSpoofGadgets->client, memory.itemSystem().getItemSchema());
    game_integration::Items items{ itemSchema, interfaces.getLocalize() };
    auto storage = game_integration::createGameItemStorage(interfaces, items);
    storage.compress();
    auto gameItemLookup = game_items::Lookup{ std::move(storage) };

    game_integration::CrateLoot gameLoot{ itemSchema, gameItemLookup };
    game_items::CrateLoot crateLoot;
    gameLoot.getLoot(crateLoot);
    crateLoot.compress();
    auto crateLootLookup = game_items::CrateLootLookup{ std::move(crateLoot) };

    return InventoryChanger{ engineInterfaces, clientInterfaces, interfaces, memory, std::move(gameItemLookup), std::move(crateLootLookup), clientPatternFinder, randomGenerator };
}

void InventoryChanger::getArgAsNumberHook(int number, ReturnAddress returnAddress)
{
    if (returnAddress == returnAddresses.setStickerToolSlotGetArgAsNumber)
        requestBuilderParams.stickerSlot = static_cast<std::uint8_t>(number);
}

void InventoryChanger::onRoundMVP(const csgo::GameEvent& event)
{
    if (!isLocalPlayerMVP(engineInterfaces.getEngine(), event))
        return;

    const auto optionalItem = backend.getLoadout().getItemInSlotNoTeam(54);
    if (!optionalItem.has_value())
        return;

    const auto& item = *optionalItem;
    const auto music = get<inventory_changer::inventory::Music>(*item);
    if (!music)
        return;

    if (music->statTrak > -1) {
        const auto lock = lockForGame();
        event.setInt("musickitmvps", music->statTrak + 1);
        backend.getItemModificationHandler().updateStatTrak(item, music->statTrak + 1);
    }
}

void InventoryChanger::updateStatTrak(const csgo::GameEvent& event)
{
    if (!localPlayer)
        return;

    if (const auto localUserId = localPlayer.get().getUserId(engineInterfaces.getEngine()); event.getInt("attacker") != localUserId || event.getInt("userid") == localUserId)
        return;

    const auto weapon = csgo::Entity::from(retSpoofGadgets->client, localPlayer.get().getActiveWeapon());
    if (weapon.getPOD() == nullptr)
        return;

    auto optionalItem = backend.itemFromID(ItemId{ weapon.itemID() });
    if (!optionalItem.has_value() || (*optionalItem)->gameItem().getWeaponID() != weapon.itemDefinitionIndex())
        optionalItem = findPaintedSkin(*this, weapon);
    if (!optionalItem.has_value())
        return;

    const auto item = *optionalItem;
    const auto skin = get<inventory::Skin>(*item);
    if (!skin)
        return;

    if (skin->statTrak > -1) {
        const auto lock = lockForGame();
        backend.getItemModificationHandler().updateStatTrak(item, skin->statTrak + 1);
    }
}

void InventoryChanger::overrideHudIcon(const Memory& memory, const csgo::GameEvent& event)
{
    if (!localPlayer)
        return;

    if (event.getInt("attacker") != localPlayer.get().getUserId(engineInterfaces.getEngine()))
        return;

    if (const auto weapon = std::string_view{ event.getString("weapon") }; weapon != "knife" && weapon != "knife_t")
        return;

    const auto optionalItem = getItemFromLoadout(backend.getLoadout(), localPlayer.get().getTeamNumber(), 0);
    if (!optionalItem.has_value())
        return;

    const auto& item = *optionalItem;

    if (const auto def = csgo::ItemSchema::from(retSpoofGadgets->client, memory.itemSystem().getItemSchema()).getItemDefinitionInterface(item->gameItem().getWeaponID())) {
        if (const auto defName = csgo::EconItemDefinition::from(retSpoofGadgets->client, def).getDefinitionName(); defName && std::string_view{ defName }.starts_with("weapon_"))
            event.setString("weapon", defName + 7);
    }
}

[[nodiscard]] constexpr std::string_view removePrefix(std::string_view str, std::string_view prefix)
{
    assert(str.starts_with(prefix));
    str.remove_prefix(prefix.length());
    return str;
}

[[nodiscard]] csgo::Tournament extractTournamentFromString(std::string_view s)
{
    if (!s.starts_with("tournament:"))
        return csgo::Tournament{};

    return static_cast<csgo::Tournament>(stringToUint64(removePrefix(s, "tournament:")));
}

void InventoryChanger::getArgAsStringHook(const PanoramaMarshallHelperHooks& panoramaMarshallHelperHooks, const Memory& memory, const char* string, ReturnAddress returnAddress, void* params)
{
    const auto lock = lockForGame();
    if (returnAddress == returnAddresses.useToolGetArgAsString) {
        const auto toolItemID = stringToUint64(string);
        const auto destItemIdString = panoramaMarshallHelperHooks.getOriginalGetArgAsString()(memory.panoramaMarshallHelper, params, 1);
        if (destItemIdString)
            getRequestBuilder().useToolOn(ItemId{ toolItemID }, ItemId{ stringToUint64(destItemIdString) });
    } else if (returnAddress == returnAddresses.wearItemStickerGetArgAsString) {
        const auto slot = (std::uint8_t)panoramaMarshallHelperHooks.getOriginalGetArgAsNumber()(memory.panoramaMarshallHelper, params, 1);
        getRequestBuilder().wearStickerOf(ItemId{ stringToUint64(string) }, slot);
    } else if (returnAddress == returnAddresses.setNameToolStringGetArgAsString) {
        requestBuilderParams.nameTag = string;
    } else if (returnAddress == returnAddresses.clearCustomNameGetArgAsString) {
        getRequestBuilder().removeNameTagFrom(ItemId{ stringToUint64(string) });
    } else if (returnAddress == returnAddresses.deleteItemGetArgAsString) {
        if (const auto itOptional = backend.itemFromID(ItemId{ stringToUint64(string) }); itOptional.has_value())
            backend.getItemRemovalHandler()(*itOptional);
    } else if (returnAddress == returnAddresses.acknowledgeNewItemByItemIDGetArgAsString) {
        acknowledgeItem(memory, stringToUint64(string));
    } else if (returnAddress == returnAddresses.setStatTrakSwapToolItemsGetArgAsString) {
        const auto swapItem1 = ItemId{ stringToUint64(string) };
        const auto swapItem2String = panoramaMarshallHelperHooks.getOriginalGetArgAsString()(memory.panoramaMarshallHelper, params, 1);
        if (swapItem2String) {
            requestBuilderParams.statTrakSwapItemID1 = swapItem1;
            requestBuilderParams.statTrakSwapItemID2 = ItemId{ stringToUint64(swapItem2String) };
        }
    } else if (returnAddress == returnAddresses.setItemAttributeValueAsyncGetArgAsString) {
        if (const auto itOptional = backend.itemFromID(ItemId{ stringToUint64(string) }); itOptional.has_value() && (*itOptional)->gameItem().isTournamentCoin()) {
            const auto attribute = panoramaMarshallHelperHooks.getOriginalGetArgAsString()(memory.panoramaMarshallHelper, params, 1);
            if (attribute && std::strcmp(attribute, "sticker slot 0 id") == 0) {
                const auto graffitiID = (int)panoramaMarshallHelperHooks.getOriginalGetArgAsNumber()(memory.panoramaMarshallHelper, params, 2);
                backend.getItemModificationHandler().selectTeamGraffiti(*itOptional, static_cast<std::uint16_t>(graffitiID));
            }
        }
    } else if (returnAddress == returnAddresses.getMyPredictionTeamIDGetArgAsString) {
        const auto tournament = extractTournamentFromString(string);
        if (tournament == csgo::Tournament{})
            return;

        const auto groupId = (std::uint16_t)panoramaMarshallHelperHooks.getOriginalGetArgAsNumber()(memory.panoramaMarshallHelper, params, 1);
        const auto pickInGroupIndex = (std::uint8_t)panoramaMarshallHelperHooks.getOriginalGetArgAsNumber()(memory.panoramaMarshallHelper, params, 2);
        panoramaMarshallHelperHooks.getOriginalSetResultInt()(memory.panoramaMarshallHelper, params, static_cast<int>(backend.getPickEm().getPickedTeam({ tournament, groupId, pickInGroupIndex })));
    } else if (returnAddress == returnAddresses.setInventorySortAndFiltersGetArgAsString) {
        panoramaCodeInXrayScanner = (std::strcmp(string, "xraymachine") == 0);
    } else if (returnAddress == returnAddresses.performItemCasketTransactionGetArgAsString) {
        const auto operation = (int)panoramaMarshallHelperHooks.getOriginalGetArgAsNumber()(memory.panoramaMarshallHelper, params, 0);
        const auto storageUnitItemIdString = panoramaMarshallHelperHooks.getOriginalGetArgAsString()(memory.panoramaMarshallHelper, params, 1);

        if (operation == 1) {
            getRequestBuilder().addToStorageUnit(ItemId{ stringToUint64(string) }, ItemId{ stringToUint64(storageUnitItemIdString) });
        } else if (operation == -1) {
            getRequestBuilder().removeFromStorageUnit(ItemId{ stringToUint64(string) }, ItemId{ stringToUint64(storageUnitItemIdString) });
        } else if (operation == 0) {
            getRequestBuilder().loadStorageUnitContents(ItemId{ stringToUint64(storageUnitItemIdString) });
        }
    }
}

void InventoryChanger::getNumArgsHook(const PanoramaMarshallHelperHooks& panoramaMarshallHelperHooks, csgo::PanoramaMarshallHelperPOD* panoramaMarshallHelper, unsigned numberOfArgs, ReturnAddress returnAddress, void* params)
{
    if (returnAddress != returnAddresses.setMyPredictionUsingItemIdGetNumArgs)
        return;

    if (numberOfArgs <= 1 || (numberOfArgs - 1) % 3 != 0)
        return;

    const char* tournamentStr = panoramaMarshallHelperHooks.getOriginalGetArgAsString()(panoramaMarshallHelper, params, 0);
    if (!tournamentStr)
        return;

    const auto tournament = extractTournamentFromString(tournamentStr);
    if (tournament == csgo::Tournament{})
        return;

    for (unsigned i = 1; i < numberOfArgs; i += 3) {
        const auto groupId = (std::uint16_t)panoramaMarshallHelperHooks.getOriginalGetArgAsNumber()(panoramaMarshallHelper, params, i);
        const auto pickInGroupIndex = (std::uint8_t)panoramaMarshallHelperHooks.getOriginalGetArgAsNumber()(panoramaMarshallHelper, params, i + 1);
        const char* stickerItemID = panoramaMarshallHelperHooks.getOriginalGetArgAsString()(panoramaMarshallHelper, params, i + 2);

        if (!stickerItemID)
            continue;

        placePickEmPick(tournament, groupId, pickInGroupIndex, static_cast<csgo::StickerId>((stringToUint64(stickerItemID) >> 16) & 0xFFFF));
    }
}

int InventoryChanger::setResultIntHook(ReturnAddress returnAddress, [[maybe_unused]] void* params, int result)
{
    if (returnAddress == returnAddresses.getInventoryCountSetResultInt && panoramaCodeInXrayScanner && !backend.isInXRayScan()) {
        return 0;
    }
    return result;
}

[[nodiscard]] constexpr bool isWeaponDropNoticeString(std::string_view string) noexcept
{
    return string == "#SFUI_Notice_CannotDropWeapon" || string == "#SFUI_Notice_YouDroppedWeapon";
}

[[nodiscard]] constexpr bool isKillAwardString(std::string_view string) noexcept
{
    return string == "#Player_Cash_Award_Killed_Enemy" ||
           string == "#Player_Point_Award_Killed_Enemy" ||
           string == "#Player_Point_Award_Killed_Enemy_Plural";
}

void InventoryChanger::onUserTextMsg(const Memory& memory, const void*& data, int& size)
{
    if (!localPlayer)
        return;

    const auto optionalItem = getItemFromLoadout(backend.getLoadout(), localPlayer.get().getTeamNumber(), 0);
    if (!optionalItem.has_value())
        return;

    const auto& item = *optionalItem;

    constexpr auto HUD_PRINTTALK = 3;
    constexpr auto HUD_PRINTCENTER = 4;
    // https://github.com/SteamDatabase/Protobufs/blob/017f1710737b7026cdd6d7e602f96a66dddb7b2e/csgo/cstrike15_usermessages.proto#L128-L131

    const auto reader = ProtobufReader{ static_cast<const std::uint8_t*>(data), size };

    if (reader.readInt32(1) == HUD_PRINTCENTER) {
        const auto strings = reader.readRepeatedString(3);
        if (strings.size() < 2)
            return;

        if (!isWeaponDropNoticeString(strings[0]))
            return;

        if (!isDefaultKnifeNameLocalizationString(strings[1]))
            return;

        const auto itemSchema = memory.itemSystem().getItemSchema();
        if (!itemSchema)
            return;

        const auto def = csgo::ItemSchema::from(retSpoofGadgets->client, itemSchema).getItemDefinitionInterface(item->gameItem().getWeaponID());
        if (!def)
            return;

        userTextMsgBuffer = buildTextUserMessage(HUD_PRINTCENTER, strings[0], csgo::EconItemDefinition::from(retSpoofGadgets->client, def).getItemBaseName());
        data = userTextMsgBuffer.data();
        size = static_cast<int>(userTextMsgBuffer.size());
    } else if (reader.readInt32(1) == HUD_PRINTTALK) {
        const auto strings = reader.readRepeatedString(3);
        if (strings.size() < 3)
            return;

        if (!isKillAwardString(strings[0]))
            return;

        if (!isDefaultKnifeNameLocalizationString(strings[2]))
            return;

        const auto itemSchema = memory.itemSystem().getItemSchema();
        if (!itemSchema)
            return;

        const auto def = csgo::ItemSchema::from(retSpoofGadgets->client, itemSchema).getItemDefinitionInterface(item->gameItem().getWeaponID());
        if (!def)
            return;

        userTextMsgBuffer = buildTextUserMessage(HUD_PRINTTALK, strings[0], strings[1], csgo::EconItemDefinition::from(retSpoofGadgets->client, def).getItemBaseName());
        data = userTextMsgBuffer.data();
        size = static_cast<int>(userTextMsgBuffer.size());
    }
}

void InventoryChanger::onItemEquip(csgo::Team team, int slot, std::uint64_t& itemID)
{
    const auto lock = lockForGame();
    if (const auto itemOptional = backend.itemFromID(ItemId{ itemID }); itemOptional.has_value()) {
        const auto& itemIterator = *itemOptional;

        if (slot != 0xFFFF) {
            backend.getLoadoutHandler().markItemEquipped(itemIterator, static_cast<backend::Loadout::Slot>(slot), team);
            equipRequests.push_back({ std::chrono::steady_clock::now(), itemID, itemIterator->gameItem().getWeaponID() });
        } else {
            // unequip
        }

        itemID = (std::uint64_t(0xF) << 60) | static_cast<short>(itemIterator->gameItem().getWeaponID());
    }
}

void InventoryChanger::acknowledgeItem(const Memory& memory, std::uint64_t itemID)
{
    if (!backend.itemFromID(ItemId{ itemID }).has_value())
        return;

    const auto localInventory = csgo::CSPlayerInventory::from(retSpoofGadgets->client, memory.inventoryManager.getLocalInventory());
    if (localInventory.getPOD() == nullptr)
        return;

    if (const auto view = csgo::EconItemView::from(retSpoofGadgets->client, memory.findOrCreateEconItemViewForItemID(itemID), gameInventory.getEconItemViewFunctions()); view.getPOD() != nullptr) {
        if (const auto soc = view.getSOCData()) {
            if (const auto baseTypeCache = getItemBaseTypeCache(localInventory, memory.createBaseTypeCache)) {
                soc->inventory = baseTypeCache->getHighestIDs().second + 1;
                localInventory.soUpdated(localInventory.getSOID(), (csgo::SharedObjectPOD*)soc, 4);
            }
        }
    }
}

void InventoryChanger::fixKnifeAnimation(const csgo::Entity& viewModelWeapon, long& sequence, Helpers::RandomGenerator& randomGenerator)
{
    if (!localPlayer)
        return;

    if (!Helpers::isKnife(viewModelWeapon.itemDefinitionIndex()))
        return;

    if (const auto optionalItem = getItemFromLoadout(backend.getLoadout(), localPlayer.get().getTeamNumber(), 0); !optionalItem.has_value())
        return;

    sequence = remapKnifeAnim(viewModelWeapon.itemDefinitionIndex(), sequence, randomGenerator);
}

void InventoryChanger::reset(const Memory& memory)
{
    const auto lock = lockForGame();
    clearInventory(backend);
    backend.getPickEmHandler().clearPicks();
    backend.run(gameInventory, std::chrono::milliseconds{ 0 });
}

void InventoryChanger::stop(const Memory& memory)
{
    const auto lock = lockForGame();
    if (sync->stopped.exchange(true))
        return;
    {
        const std::scoped_lock pendingLock{ sync->pending };
        sync->changes.clear();
    }
    reset(memory);
}

void InventoryChanger::placePickEmPick(csgo::Tournament tournament, std::uint16_t group, std::uint8_t indexInGroup, csgo::StickerId stickerID)
{
    const auto sticker = getGameItemLookup().findSticker(stickerID);
    if (!sticker || !sticker->isSticker())
        return;

    const auto tournamentTeam = getGameItemLookup().getStorage().getStickerKit(*sticker).tournamentTeam;
    const auto lock = lockForGame();
    backend.getPickEmHandler().pickSticker(backend::PickEm::PickPosition{ tournament, group, indexInGroup }, tournamentTeam);
}

}
