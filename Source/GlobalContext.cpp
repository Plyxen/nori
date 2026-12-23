#include "GlobalContext.h"

#if IS_WIN32()
#include <imgui/imgui_impl_dx9.h>
#include <imgui/imgui_impl_win32.h>
#else
#include <imgui/imgui_impl_sdl.h>
#include <imgui/imgui_impl_opengl3.h>

#include "SdlFunctions.h"
#endif
#include "StreamProofOverlay.h"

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
        initialize();
        state = GlobalContextState::Initialized;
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

static StreamProofOverlay* streamProofOverlay = nullptr;
bool g_streamProofOverlayFrame = false;

void cleanupStreamProofOverlay() noexcept
{
    if (streamProofOverlay) {
        streamProofOverlay->shutdown();
        delete streamProofOverlay;
        streamProofOverlay = nullptr;
    }
}

void GlobalContext::renderFrame()
{
    ImGui::NewFrame();

    if (const auto& displaySize = ImGui::GetIO().DisplaySize; displaySize.x > 0.0f && displaySize.y > 0.0f) {
        const bool streamProof = features && config && features->misc.streamProofEnabled();

        if (streamProof && !streamProofOverlay) {
            streamProofOverlay = new StreamProofOverlay();
            if (!streamProofOverlay->initialize()) {
                delete streamProofOverlay;
                streamProofOverlay = nullptr;
            }
        }
        if (!streamProof && streamProofOverlay)
            cleanupStreamProofOverlay();

        // overlay lifecycle is tied to being in a map: destroy it outside the game (map load/transition)
        // so the extra D3D device is never touched while the game re-creates its own device
        const bool inGame = getEngineInterfaces().getEngine().isInGame();
        if (streamProof && !inGame && streamProofOverlay)
            cleanupStreamProofOverlay();

        const bool overlayActive = streamProof && inGame && streamProofOverlay && streamProofOverlay->isReady();

        const auto drawOverlay = [&]() {
            StreamProofESP::render(*memory, *config);
            features->misc.purchaseList();
            features->misc.noscopeCrosshair(ImGui::GetBackgroundDrawList());
            features->misc.recoilCrosshair(ImGui::GetBackgroundDrawList());
            features->misc.drawOffscreenEnemies(ImGui::GetBackgroundDrawList());
            features->misc.drawBombTimer();
            features->misc.drawGrenadeWarnings(ImGui::GetBackgroundDrawList());
            features->misc.spectatorList();
            features->visuals.hitMarker(nullptr, ImGui::GetBackgroundDrawList());
            features->visuals.drawMolotovHull(ImGui::GetBackgroundDrawList());
            features->misc.watermark(*config);
            features->misc.drawEventLog(ImGui::GetBackgroundDrawList());
            features->antiAim.drawVisuals(ImGui::GetBackgroundDrawList(), ClientInterfaces{ retSpoofGadgets->client, *clientInterfaces }, getEngineInterfaces(), *memory);
        };

        if (overlayActive) {
            // stream proof: draw the whole overlay on the capture-excluded window, keep the game frame clean.
            // The second Present + fullscreen DWM colorkey composition is the main frame-time cost, so cap the
            // overlay redraw rate (~70 fps) instead of presenting it every game frame (kills the 1% lows).
            static ULONGLONG lastOverlayPresent{ 0 };
            const ULONGLONG now = GetTickCount64();
            if (now - lastOverlayPresent >= 14) {
                lastOverlayPresent = now;
                const ImGuiIO gameIo = ImGui::GetIO();
                if (streamProofOverlay->beginFrame(gameIo)) {
                    drawOverlay();
                    if (gui->isOpen())
                        gui->render(*hooks, getEngineInterfaces(), ClientInterfaces{ retSpoofGadgets->client, *clientInterfaces }, getOtherInterfaces(), *memory, *config);
                    streamProofOverlay->endFrame();
                } else {
                    cleanupStreamProofOverlay(); // resize/transition: rebuild the overlay device fresh next frame
                }
            }
        } else if (!streamProof) {
            drawOverlay();
        }

        features->aimbot.updateInput(*config);
        features->visuals.updateInput();
        StreamProofESP::updateInput(*config);
        features->misc.updateInput();
        Triggerbot::updateInput(*config);
        features->chams.updateInput();
        features->glow.updateInput();

        const bool menuWasOpen = gui->isOpen();
        gui->handleToggle(features->misc, getOtherInterfaces());
        if (menuWasOpen && !gui->isOpen())
            config->logSettings();

        if (gui->isOpen() && !overlayActive)
            gui->render(*hooks, getEngineInterfaces(), ClientInterfaces{ retSpoofGadgets->client, *clientInterfaces }, getOtherInterfaces(), *memory, *config);
    }

    ImGui::EndFrame();
    ImGui::Render();
}

// Runs after the frame is finished, so nothing still uses the menu or the hooks when they go away
void GlobalContext::unhookIfRequested() noexcept
{
    if (!features->misc.unhook)
        return;
    features->misc.unhook = false;
    hooks->uninstall(features->misc, features->glow, features->visuals, features->inventoryChanger);
}

void GlobalContext::enable()
{
#if IS_WIN32() || IS_WIN64()
    windowProcedureHook.emplace(FindWindowW(L"Valve001", nullptr));
#elif IS_LINUX()
    SdlFunctions sdlFunctions{ DynamicLibrary{ "libSDL2-2.0.so.0" } };
    pollEvent = *reinterpret_cast<decltype(pollEvent)*>(sdlFunctions.pollEvent);
    *reinterpret_cast<decltype(::pollEvent)**>(sdlFunctions.pollEvent) = ::pollEvent;
#endif
}

void GlobalContext::initialize()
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
    config.emplace(*features, getOtherInterfaces(), *memory);
    features->chams.setModelRenderHooks(&hooks->modelRenderHooks);

    gui->updateColors(*config);
    hooks->install();
}
