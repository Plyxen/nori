#include "../RiceTheme.h"
#include <algorithm>
#include <array>
#include <optional>

#include "Aimbot.h"
#include "Backtrack.h"
#include "BacktrackWindow.h"
#include "../ConfigStructs.h"
#include "../Memory.h"
#include <CSGO/Cvar.h>
#include <CSGO/ConVar.h>
#include <CSGO/Engine.h>
#include <CSGO/Entity.h>
#include <CSGO/EntityList.h>
#include <CSGO/Constants/ConVarNames.h>
#include <CSGO/Constants/FrameStage.h>
#include <CSGO/GlobalVars.h>
#include <CSGO/LocalPlayer.h>
#include <CSGO/NetworkChannel.h>
#include <CSGO/UserCmd.h>

#include <Interfaces/ClientInterfaces.h>
#include <Interfaces/OtherInterfaces.h>
#include <Config/ResetConfigurator.h>

static auto timeToTicks(const Memory& memory, float time) noexcept
{
    return static_cast<int>(0.5f + time / memory.globalVars->intervalPerTick);
}

Backtrack::Backtrack(const csgo::Cvar& cvar) : cvars{
        .updateRate = csgo::ConVar::from(retSpoofGadgets->client, cvar.findVar(csgo::cl_updaterate)),
        .minUpdateRate = csgo::ConVar::from(retSpoofGadgets->client, cvar.findVar(csgo::sv_minupdaterate)),
        .maxUpdateRate = csgo::ConVar::from(retSpoofGadgets->client, cvar.findVar(csgo::sv_maxupdaterate)),
        .interp = csgo::ConVar::from(retSpoofGadgets->client, cvar.findVar(csgo::cl_interp)),
        .interpRatio = csgo::ConVar::from(retSpoofGadgets->client, cvar.findVar(csgo::cl_interp_ratio)),
        .minInterpRatio = csgo::ConVar::from(retSpoofGadgets->client, cvar.findVar(csgo::sv_client_min_interp_ratio)),
        .maxInterpRatio = csgo::ConVar::from(retSpoofGadgets->client, cvar.findVar(csgo::sv_client_max_interp_ratio)),
        .maxUnlag = csgo::ConVar::from(retSpoofGadgets->client, cvar.findVar(csgo::sv_maxunlag)) }
{
    ResetConfigurator configurator;
    configure(configurator);
}

void Backtrack::update(const EngineInterfaces& engineInterfaces, const ClientInterfaces& clientInterfaces, const OtherInterfaces& interfaces, const Memory& memory, csgo::FrameStage stage) noexcept
{
    if (stage == csgo::FrameStage::NET_UPDATE_END)
        newestPacket = static_cast<float>(memory.globalVars->tickCount) * memory.globalVars->intervalPerTick;

    if (stage == csgo::FrameStage::RENDER_START) {
        drawnAt = memory.globalVars->currenttime;
        const bool watching = enabled && localPlayer; // the clocks also while we are dead: theirs go on
        const bool alive = watching && localPlayer.get().isAlive();
        if (!alive) {
            for (auto& record : records)
                record.clear();
            for (auto& updates : notDrawnYet)
                updates.clear();
            lagJumps = { };
            paces = { };
        }
        if (!watching) {
            clocks = { };
            return;
        }

        for (int i = 1; i <= engineInterfaces.getEngine().getMaxClients(); i++) {
            const auto entity = csgo::Entity::from(retSpoofGadgets->client, clientInterfaces.getEntityList().getEntity(i));
            if (entity.getPOD() == nullptr || entity.getPOD() == localPlayer.get().getPOD() || entity.getNetworkable().isDormant() || !entity.isAlive() || !entity.isOtherEnemy(memory, localPlayer.get())) {
                records[i].clear();
                notDrawnYet[i].clear();
                lagJumps[i].reset();
                clocks[i].outOfSight();
                paces[i].reset();
                continue;
            }

            auto& updates = notDrawnYet[i];
            auto& clock = clocks[i];
            const bool isNew = clock.isNew(entity.simulationTime());
            if (!alive)
                continue;
            if (isNew) {
                const auto origin = entity.origin();
                const bool stored = !clock.behind();
                paces[i].add(entity.simulationTime(), origin.x, origin.y, origin.z);
                const auto way = window(engineInterfaces.getEngine(), memory, entity.simulationTime());
                const float moving = (std::max)(paces[i].unitsPerSecond(), entity.velocity().length()) * (way.latencyToServer + way.latencyToUs + 2.0f * memory.globalVars->intervalPerTick);
                if (stored ? lagJumps[i].add(entity.simulationTime(), origin.x, origin.y, origin.z) : lagJumps[i].outOfReach(origin.x, origin.y, origin.z, moving)) {
                    records[i].clear();
                    updates.clear();
                }
                if (clock.caughtUp())
                    lagJumps[i].onlyOnce();
                if (stored)
                    updates.push_back({ origin, entity.simulationTime() });
            }

            // The body moves on until it is drawn as it was in the update. Before that the head can be somewhere else.
            const float drawnTime = memory.globalVars->currenttime - getLerp();
            std::optional<Update> drawn;
            while (!updates.empty() && (updates.front().simulationTime <= drawnTime || updates.size() > 32)) {
                drawn = updates.front();
                updates.pop_front();
            }
            if (!drawn)
                continue;

            Record record{ };
            record.origin = drawn->origin;
            record.simulationTime = drawn->simulationTime;
            record.eyePitch = std::remainder(entity.eyeAngles().x, 360.0f); // up can also come as 271

            if (!entity.setupBones(record.matrix, 256, 0x7FF00, memory.globalVars->currenttime))
                continue;

            // the frame is a little later than the update
            const auto behind = record.origin - entity.getAbsOrigin();
            for (auto& bone : record.matrix)
                bone.move(behind);

            records[i].push_front(record);

            while (records[i].size() > 1 && record.simulationTime - records[i].back().simulationTime > static_cast<float>(timeLimit) / 1000.0f)
                records[i].pop_back();

            if (auto invalid = std::find_if(std::cbegin(records[i]), std::cend(records[i]), [&memory, &engineInterfaces, this](const Record & rec) { return window(engineInterfaces.getEngine(), memory, rec.simulationTime).leftOnScreen < 0.0f; }); // originAt() needs them longer than valid() allows
                invalid != std::cend(records[i]))
                records[i].erase(invalid, std::cend(records[i]));
        }
    }
}

float Backtrack::getLerp() noexcept
{
    auto ratio = std::clamp(cvars.interpRatio.getFloat(), cvars.minInterpRatio.getFloat(), cvars.maxInterpRatio.getFloat());
    // the server keeps the rate we ask for within its limits
    float rate = cvars.updateRate.getFloat();
    if (cvars.minUpdateRate.getPOD() != nullptr && cvars.maxUpdateRate.getPOD() != nullptr)
        rate = (std::max)(cvars.minUpdateRate.getFloat(), (std::min)(rate, cvars.maxUpdateRate.getFloat()));
    return (std::max)(cvars.interp.getFloat(), ratio / (std::max)(rate, 1.0f));
}

void Backtrack::run(const ClientInterfaces& clientInterfaces, const EngineInterfaces& engineInterfaces, const OtherInterfaces& interfaces, const Memory& memory, csgo::UserCmd* cmd) noexcept
{
    if (!enabled)
        return;

    if (!(cmd->buttons & csgo::UserCmd::IN_ATTACK))
        return;

    if (!localPlayer)
        return;

    auto localPlayerEyePosition = localPlayer.get().getEyePosition();

    auto bestFov{ 255.f };
    csgo::EntityPOD* bestTarget{ };
    int bestTargetIndex{ };
    csgo::Vector bestTargetOrigin{ };
    int bestRecord{ };

    const auto aimPunch = localPlayer.get().getAimPunch();

    for (int i = 1; i <= engineInterfaces.getEngine().getMaxClients(); i++) {
        const auto entity = csgo::Entity::from(retSpoofGadgets->client, clientInterfaces.getEntityList().getEntity(i));
        if (entity.getPOD() == nullptr || entity.getPOD() == localPlayer.get().getPOD() || entity.getNetworkable().isDormant() || !entity.isAlive()
            || !entity.isOtherEnemy(memory, localPlayer.get()))
            continue;

        const auto& origin = entity.getAbsOrigin();

        auto angle = Aimbot::calculateRelativeAngle(localPlayerEyePosition, origin, cmd->viewangles + (recoilBasedFov ? aimPunch : csgo::Vector{ }));
        auto fov = std::hypotf(angle.x, angle.y);
        if (fov < bestFov) {
            bestFov = fov;
            bestTarget = entity.getPOD();
            bestTargetIndex = i;
            bestTargetOrigin = origin;
        }
    }

    if (bestTarget) {
        if (records[bestTargetIndex].empty() || (!ignoreSmoke && memory.lineGoesThroughSmoke(localPlayer.get().getEyePosition(), bestTargetOrigin, 1)))
            return;

        bestFov = 255.f;

        for (size_t i = 0; i < records[bestTargetIndex].size(); i++) {
            const auto& record = records[bestTargetIndex][i];
            if (!valid(engineInterfaces.getEngine(), memory, record.simulationTime))
                continue;

            // how close the crosshair is to the body, from the feet to the head
            constexpr int headBone = 8, steps = 8;
            const auto feetToHead = record.matrix[headBone].origin() - record.origin;
            for (int step = 1; step <= steps; ++step) {
                const auto angle = Aimbot::calculateRelativeAngle(localPlayerEyePosition, record.origin + feetToHead * (static_cast<float>(step) / steps), cmd->viewangles + (recoilBasedFov ? aimPunch : csgo::Vector{ }));
                const auto fov = std::hypotf(angle.x, angle.y);
                if (fov < bestFov) {
                    bestFov = fov;
                    bestRecord = static_cast<int>(i);
                }
            }
        }
    }

    if (bestRecord) {
        const auto& record = records[bestTargetIndex][bestRecord];
        memory.setAbsOrigin(bestTarget, record.origin);
        cmd->tickCount = commandTick(memory, record.simulationTime);
    }
}

int Backtrack::commandTick(const Memory& memory, float simulationTime) noexcept
{
    return timeToTicks(memory, simulationTime + getLerp());
}

int Backtrack::drawnTick(const Memory& memory) const noexcept
{
    return timeToTicks(memory, drawnAt);
}

float Backtrack::drawnTime() noexcept
{
    return drawnAt - getLerp();
}

float Backtrack::targetTime(const Memory& memory, float drawnAt) noexcept
{
    return static_cast<float>(timeToTicks(memory, drawnAt) - timeToTicks(memory, getLerp())) * memory.globalVars->intervalPerTick;
}

std::deque<Backtrack::Record>* Backtrack::getRecords(std::size_t index) noexcept
{
    if (!enabled)
        return nullptr;
    return &records[index];
}

std::optional<csgo::Vector> Backtrack::originAt(std::size_t index, float simulationTime) const noexcept
{
    const auto find = [simulationTime](const auto& updates) noexcept {
        const auto update = std::find_if(updates.begin(), updates.end(), [simulationTime](const auto& u) { return u.simulationTime == simulationTime; });
        return update != updates.end() ? std::optional{ update->origin } : std::nullopt;
    };
    if (!enabled)
        return std::nullopt;
    const auto drawn = find(records[index]);
    return drawn ? drawn : find(notDrawnYet[index]);
}

bool Backtrack::valid(const csgo::Engine& engine, const Memory& memory, float simtime) noexcept
{
    return window(engine, memory, simtime).left >= backtrack_window::margin;
}

bool Backtrack::validOnScreen(const csgo::Engine& engine, const Memory& memory, float simtime) noexcept
{
    return window(engine, memory, simtime).leftOnScreen >= backtrack_window::marginOnScreen;
}

Backtrack::Window Backtrack::window(const csgo::Engine& engine, const Memory& memory, float simtime) noexcept
{
    const auto network = engine.getNetworkChannel();
    if (!network)
        return { };

    const auto channel = csgo::NetworkChannel::from(retSpoofGadgets->client, network);
    Window window;
    window.age = memory.globalVars->serverTime() - simtime;
    window.latencyToServer = channel.getLatency(0);
    window.latencyToUs = channel.getLatency(1);
    const float lerp = getLerp(), maxUnlag = cvars.maxUnlag.getFloat();
    window.left = backtrack_window::left(window.age, window.latencyToServer, window.latencyToUs, lerp, maxUnlag);
    window.leftOnScreen = backtrack_window::leftOnScreen(window.age, window.latencyToServer, window.latencyToUs, lerp, maxUnlag);
    return window;
}

void Backtrack::menuBarItem() noexcept
{
    if (ImGui::MenuItem("Backtrack")) {
        backtrackWindowOpen = true;
        ImGui::SetWindowFocus("Backtrack");
        ImGui::SetWindowPos("Backtrack", { 100.0f, 100.0f });
    }
}

void Backtrack::tabItem() noexcept
{
    if (ImGui::BeginTabItem("Backtrack")) {
        drawGUI(true);
        ImGui::EndTabItem();
    }
}

void Backtrack::drawGroup() noexcept
{
    rice::beginGroup("Backtrack", 1);
    rice::toggle("Enabled", &enabled);
    rice::row("Time limit");
    ImGui::SliderInt("##Time limit", &timeLimit, 1, 200, "%d ms");
    rice::toggle("Ignore smoke", &ignoreSmoke);
    rice::toggle("Recoil based fov", &recoilBasedFov);
    rice::endGroup();
}

void Backtrack::drawGUI(bool contentOnly) noexcept
{
    if (!contentOnly) {
        if (!backtrackWindowOpen)
            return;
        ImGui::SetNextWindowSize({ 720.0f, 0.0f });
        ImGui::Begin("Backtrack", &backtrackWindowOpen, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    }
    rice::beginColumns();

    drawGroup();

    rice::endColumns();

    if (!contentOnly)
        ImGui::End();
}
