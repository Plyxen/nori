#include "GlobalContext.h"

#if IS_WIN32()
#include <imgui/imgui_impl_dx9.h>
#include <imgui/imgui_impl_win32.h>
#else
#include <imgui/imgui_impl_sdl.h>
#include <imgui/imgui_impl_opengl3.h>

#include "SdlFunctions.h"
#endif

#include "EventListener.h"
#include "GameData.h"
#include "GUI.h"
#include "Hooks.h"
#include "InventoryChanger/InventoryChanger.h"
#include "Memory.h"
#include "Hacks/Aimbot.h"
#include "Hacks/Backtrack.h"
#include "Hacks/Chams.h"
#include "Hacks/EnginePrediction.h"
#include "Hacks/Glow.h"
#include "Hacks/Misc.h"
#include "Hacks/Sound.h"
#include "Hacks/StreamProofESP.h"
#include "Hacks/Triggerbot.h"
#include "Hacks/Visuals.h"
#include "CSGO/ClientClass.h"
#include "CSGO/Constants/ClassId.h"
#include "CSGO/Constants/FrameStage.h"
#include "CSGO/Constants/GameEventNames.h"
#include "CSGO/Constants/UserMessages.h"
#include "CSGO/Engine.h"
#include "CSGO/Entity.h"
#include "CSGO/EntityList.h"
#include "CSGO/GlobalVars.h"
#include "CSGO/InputSystem.h"
#include "CSGO/LocalPlayer.h"
#include "CSGO/ModelRender.h"
#include "CSGO/Recv.h"
#include "CSGO/SoundEmitter.h"
#include "CSGO/SoundInfo.h"
#include "CSGO/StudioRender.h"
#include "CSGO/Surface.h"
#include "CSGO/UserCmd.h"
#include "CSGO/ViewSetup.h"
#include "CSGO/PODs/RenderableInfo.h"

#include "Interfaces/ClientInterfaces.h"

#include "Platform/DynamicLibrary.h"

#if IS_LINUX()

int pollEvent(SDL_Event* event) noexcept;

#endif

#if IS_WIN32() || IS_WIN64()

// the window of this process, another copy of the game may be running
[[nodiscard]] static HWND findGameWindow() noexcept
{
    HWND window = nullptr;
    while ((window = FindWindowExW(nullptr, window, L"Valve001", nullptr)) != nullptr) {
        DWORD processId = 0;
        GetWindowThreadProcessId(window, &processId);
        if (processId == GetCurrentProcessId())
            break;
    }
    return window;
}

#endif

#if IS_WIN32() || IS_WIN64()
GlobalContext::GlobalContext(HMODULE moduleHandle)
    : moduleHandle{ moduleHandle }
#elif IS_LINUX()
GlobalContext::GlobalContext()
#endif
{
    const DynamicLibrary clientDLL{ csgo::CLIENT_DLL };
    const DynamicLibrary engineDLL{ csgo::ENGINE_DLL };

    PatternNotFoundHandler patternNotFoundHandler;
    retSpoofGadgets.emplace(PatternFinder{ clientDLL.getCodeSection().raw(), patternNotFoundHandler }, PatternFinder{ engineDLL.getCodeSection().raw(), patternNotFoundHandler });
}

#if IS_LINUX()
int GlobalContext::pollEventHook(SDL_Event* event)
{
    const auto result = pollEvent(event);

    if (state == GlobalContextState::Initialized) {
        if (result && ImGui_ImplSDL2_ProcessEvent(event) && gui->isOpen())
            event->type = 0;
    } else if (state == GlobalContextState::NotInitialized) {
        state = GlobalContextState::Initializing;
        ImGui::CreateContext();
        state = initialize() ? GlobalContextState::Initialized : GlobalContextState::Failed;
    }
    
    return result;
}

void GlobalContext::swapWindowHook(SDL_Window* window)
{
    [[maybe_unused]] static const auto _ = ImGui_ImplSDL2_InitForOpenGL(window, nullptr);

    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplSDL2_NewFrame(window);

    renderFrame();

    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

    GameData::clearUnusedAvatars();
    features->inventoryChanger.clearUnusedItemIconTextures();

    hooks->swapWindow(window);
    unhookIfRequested();
}

#endif

void GlobalContext::renderFrame()
{
    ImGui::NewFrame();

    if (const auto& displaySize = ImGui::GetIO().DisplaySize; displaySize.x > 0.0f && displaySize.y > 0.0f) {
        StreamProofESP::render(*memory, *config);
        features->misc.purchaseList();
        features->misc.noscopeCrosshair(ImGui::GetBackgroundDrawList());
        features->misc.recoilCrosshair(ImGui::GetBackgroundDrawList());
        features->misc.drawOffscreenEnemies(ImGui::GetBackgroundDrawList());
        features->misc.drawBombTimer();
        features->misc.drawAutoPeek(ImGui::GetBackgroundDrawList());
        features->misc.drawAutoNade(ImGui::GetBackgroundDrawList());
        features->antiAim.drawManualYaw(ImGui::GetBackgroundDrawList());
        features->misc.drawGrenadeWarnings(ImGui::GetBackgroundDrawList());
        features->misc.spectatorList();
        features->misc.profileList();
        features->visuals.drawShotReplay(ImGui::GetBackgroundDrawList());
        features->visuals.hitMarker(nullptr, ImGui::GetBackgroundDrawList());
        features->visuals.drawMolotovHull(ImGui::GetBackgroundDrawList());
        features->misc.watermark(*config);
        features->misc.drawEventLog(ImGui::GetBackgroundDrawList());

        features->aimbot.updateInput(*config);
        features->antiAim.updateInput();
        features->visuals.updateInput();
        StreamProofESP::updateInput(*config);
        features->misc.updateInput();
        Triggerbot::updateInput(*config);
        features->chams.updateInput();
        features->glow.updateInput();

        const bool menuWasOpen = gui->isOpen();
        gui->handleToggle(features->misc, getOtherInterfaces());
        // once a second, but not while a slider is being moved
        if (static double nextLook = 0.0; menuWasOpen && (!gui->isOpen() || (ImGui::GetTime() >= nextLook && !ImGui::IsAnyItemActive()))) {
            nextLook = ImGui::GetTime() + 1.0;
            config->logChangedSettings();
        }
        if (Misc::logNeedsSettings())
            config->logSettings();

        if (gui->isOpen())
            gui->render(*hooks, getEngineInterfaces(), ClientInterfaces{ retSpoofGadgets->client, *clientInterfaces }, getOtherInterfaces(), *memory, *config);
    }

    ImGui::EndFrame();
    ImGui::Render();
}

// Runs after the frame is finished, so nothing still uses the menu or the hooks when they go away
void GlobalContext::unhookIfRequested() noexcept
{
    if (!features->misc.unhook || uninstalled)
        return;

    // The main thread takes the listeners off first (see removeListenersIfUnhooking), it stops doing so while a map loads
    static int framesWaited = 0;
    if (!listenersRemoved && ++framesWaited < 200)
        return;

    uninstalled = true;
    hooks->uninstall(features->misc, features->glow, features->visuals, features->inventoryChanger);
}

// The game fires events on the main thread, while the menu and the end of a frame may run on the render thread.
// Listeners taken off there could be called or added again at the same time, and then be called after the unload.
bool GlobalContext::removeListenersIfUnhooking() noexcept
{
    if (!features->misc.unhook)
        return false;

    if (!listenersRemoved) {
        features->misc.updateEventListeners(true);
        features->visuals.updateEventListeners(true);
        gameEventListener->remove();
        // these belong to the main thread as well
        features->misc.removeCheatsFromScoreboard();
        features->misc.updateClanTag(true);
        // settings of the game get their old values back
        features->misc.disablePanoramablur();
        features->misc.nadePredict();
        features->visuals.inverseRagdollGravity(true);
        features->visuals.updateBrightness(true);
        features->visuals.remove3dSky(true);
        features->visuals.reduceFlashEffect(true);
        features->misc.saveProfiles(true);
        features->misc.logMapTotals();
        features->inventoryChanger.stop(*memory);
        listenersRemoved = true;
    }
    return true;
}

void GlobalContext::enable()
{
#if IS_WIN32() || IS_WIN64()
    windowProcedureHook.emplace(findGameWindow());
#elif IS_LINUX()
    SdlFunctions sdlFunctions{ DynamicLibrary{ "libSDL2-2.0.so.0" } };
    pollEvent = *reinterpret_cast<decltype(pollEvent)*>(sdlFunctions.pollEvent);
    *reinterpret_cast<decltype(::pollEvent)**>(sdlFunctions.pollEvent) = ::pollEvent;
#endif
}

bool GlobalContext::initialize()
{
    const DynamicLibrary clientDll{ csgo::CLIENT_DLL };
    clientInterfaces = createClientInterfacesPODs(InterfaceFinderWithLog{ InterfaceFinder{ clientDll, retSpoofGadgets->client } });
    const DynamicLibrary engineDll{ csgo::ENGINE_DLL };
    engineInterfacesPODs = createEngineInterfacesPODs(InterfaceFinderWithLog{ InterfaceFinder{ engineDll, retSpoofGadgets->client } });

    interfaces.emplace();
    PatternNotFoundHandler patternNotFoundHandler;
    const PatternFinder clientPatternFinder{ clientDll.getCodeSection().raw(), patternNotFoundHandler };
    const PatternFinder enginePatternFinder{ engineDll.getCodeSection().raw(), patternNotFoundHandler };

    memory.emplace(ClientPatternFinder{ clientPatternFinder }, EnginePatternFinder{ enginePatternFinder }, std::get<csgo::ClientPOD*>(*clientInterfaces), *retSpoofGadgets);

    if (PatternNotFoundHandler::anyMissing())
        return false;

    hooks.emplace(
#if IS_LINUX()
        pollEvent,
#endif
        *memory, std::get<csgo::ClientPOD*>(*clientInterfaces), getEngineInterfaces(), getOtherInterfaces(), clientDll, engineDll, DynamicLibrary{ csgo::VSTDLIB_DLL }, DynamicLibrary{ csgo::VGUIMATSURFACE_DLL });

    Netvars::init(ClientInterfaces{ retSpoofGadgets->client, *clientInterfaces }.getClient());
    gameEventListener.emplace(getEngineInterfaces().getGameEventManager(memory->getEventDescriptor));

    randomGenerator.emplace();
    features.emplace(createFeatures(*memory, ClientInterfaces{ retSpoofGadgets->client, *clientInterfaces }, getEngineInterfaces(), getOtherInterfaces(), ClientPatternFinder{ clientPatternFinder }, EnginePatternFinder{ enginePatternFinder }, *randomGenerator));
    gui.emplace(); // sets the default look, so it has to come before the config loads the saved one
    config.emplace(*features, *memory);
    features->chams.setModelRenderHooks(&hooks->modelRenderHooks);

    gui->updateColors(*config);
    if (PatternNotFoundHandler::anyMissing())
        return false;
    hooks->install();
    return true;
}
