#define IMGUI_DEFINE_MATH_OPERATORS
#include "imgui.h"
#include "imgui_internal.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <string>
#include <vector>

struct Hud {
    bool enabled = true;
    bool showName = true;
    bool showFps = true;
    bool showPing = true;
    bool showTime = true;
    bool showBinds = true;
    float opacity = 0.55f;
    ImVec2 pos{ 14.0f, 14.0f };
    ImVec2 bindsPos{ 14.0f, 52.0f };
};

static bool menuOpen = false;

static void watermark(Hud& hud, const std::vector<std::pair<std::string, std::string>>& rows)
{
    if (!hud.enabled)
        return;

    const ImU32 accent = ImGui::ColorConvertFloat4ToU32(ImVec4{ 0.30f, 0.65f, 1.0f, 1.0f });
    const int panelAlpha = static_cast<int>(std::clamp(hud.opacity, 0.0f, 1.0f) * 255.0f);
    const ImU32 accentFade = (accent & ~IM_COL32_A_MASK) | (60u << IM_COL32_A_SHIFT);

    static float frameRate{ 1.0f };
    frameRate = 0.9f * frameRate + 0.1f * (1.0f / 60.0f);

    struct HudToken {
        std::string text;
        ImU32 color;
        float spaceBefore;
    };

    std::vector<HudToken> tokens;
    tokens.push_back({ "OSIRIS", accent, 0.0f });

    const auto addSegment = [&tokens](std::string text, ImU32 color) noexcept {
        if (text.empty())
            return;
        tokens.push_back({ "|", IM_COL32(255, 255, 255, 60), 8.0f });
        tokens.push_back({ std::move(text), color, 8.0f });
    };

    constexpr ImU32 textColor = IM_COL32(240, 244, 248, 240);

    if (hud.showName)
        addSegment("Pota", textColor);

    if (hud.showFps)
        addSegment(std::to_string(frameRate > 0.0f ? static_cast<int>(1.0f / frameRate) : 0) + " FPS", textColor);

    if (hud.showPing)
        addSegment(std::to_string(12) + " ms", textColor);

    if (hud.showTime) {
        const std::time_t now = std::time(nullptr);
        std::tm tm{};
        localtime_s(&tm, &now);
        char buffer[16];
        std::snprintf(buffer, sizeof(buffer), "%02d:%02d:%02d", tm.tm_hour, tm.tm_min, tm.tm_sec);
        addSegment(buffer, textColor);
    }

    constexpr float padX = 10.0f;
    constexpr float padY = 5.0f;
    constexpr float dotDiameter = 8.0f;
    constexpr float dotGap = 7.0f;
    constexpr float rounding = 6.0f;
    const float lineH = ImGui::GetTextLineHeight();

    float contentW = dotDiameter + dotGap;
    for (const auto& token : tokens)
        contentW += token.spaceBefore + ImGui::CalcTextSize(token.text.c_str()).x;

    const float panelW = contentW + padX * 2.0f;
    const float panelH = lineH + padY * 2.0f;

    ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_AlwaysAutoResize
        | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNav;
    if (!menuOpen)
        flags |= ImGuiWindowFlags_NoInputs;

    static ImVec2 lastBarPos{ -1.0f, -1.0f };
    if (hud.pos.x != lastBarPos.x || hud.pos.y != lastBarPos.y)
        ImGui::SetNextWindowPos(hud.pos, ImGuiCond_Always);

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{ padX, padY });
    ImGui::Begin("##osiris_hud_bar", nullptr, flags);
    ImGui::PopStyleVar();

    const ImVec2 winPos = ImGui::GetWindowPos();
    ImGui::Dummy(ImVec2{ contentW, lineH });
    hud.pos = winPos;
    lastBarPos = winPos;

    ImDrawList* const dl = ImGui::GetWindowDrawList();

    dl->AddRectFilled(winPos + ImVec2{ 1.0f, 2.0f }, winPos + ImVec2{ panelW + 1.0f, panelH + 2.0f }, IM_COL32(0, 0, 0, panelAlpha / 2), rounding);
    dl->AddRectFilled(winPos, winPos + ImVec2{ panelW, panelH }, IM_COL32(10, 12, 16, panelAlpha), rounding);
    dl->AddRectFilled(winPos + ImVec2{ 1.0f, 1.0f }, winPos + ImVec2{ 4.0f, panelH - 1.0f }, accent, 2.0f, ImDrawFlags_RoundCornersLeft);
    dl->AddRect(winPos, winPos + ImVec2{ panelW, panelH }, IM_COL32(255, 255, 255, 24), rounding);

    const ImVec2 dotCenter{ winPos.x + padX + dotDiameter * 0.5f, winPos.y + panelH * 0.5f };
    dl->AddCircleFilled(dotCenter, dotDiameter * 0.5f + 3.0f, accentFade, 16);
    dl->AddCircleFilled(dotCenter, dotDiameter * 0.5f, accent, 16);

    float textX = winPos.x + padX + dotDiameter + dotGap;
    const float textY = winPos.y + padY;
    for (const auto& token : tokens) {
        textX += token.spaceBefore;
        dl->AddText(ImVec2{ textX + 1.0f, textY + 1.0f }, IM_COL32(0, 0, 0, 180), token.text.c_str());
        dl->AddText(ImVec2{ textX, textY }, token.color, token.text.c_str());
        textX += ImGui::CalcTextSize(token.text.c_str()).x;
    }

    ImGui::End();

    if (!hud.showBinds)
        return;

    if (rows.empty())
        return;

    float namesW = 0.0f;
    float keysW = 0.0f;
    for (const auto& row : rows) {
        namesW = (std::max)(namesW, ImGui::CalcTextSize(row.first.c_str()).x);
        keysW = (std::max)(keysW, ImGui::CalcTextSize(row.second.c_str()).x);
    }

    const float rowH = lineH + 4.0f;
    const float chipW = keysW + 12.0f;
    const float bindsContentW = dotDiameter + dotGap + namesW + 14.0f + chipW;
    const float bindsContentH = rows.size() * rowH;
    const float bindsW = bindsContentW + padX * 2.0f;
    const float bindsH = bindsContentH + padY * 2.0f;

    static ImVec2 lastBindsPos{ -1.0f, -1.0f };
    if (hud.bindsPos.x != lastBindsPos.x || hud.bindsPos.y != lastBindsPos.y)
        ImGui::SetNextWindowPos(hud.bindsPos, ImGuiCond_Always);

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{ padX, padY });
    ImGui::Begin("##osiris_hud_binds", nullptr, flags);
    ImGui::PopStyleVar();

    const ImVec2 pos = ImGui::GetWindowPos();
    ImGui::Dummy(ImVec2{ bindsContentW, bindsContentH });
    hud.bindsPos = pos;
    lastBindsPos = pos;

    ImDrawList* const bl = ImGui::GetWindowDrawList();

    bl->AddRectFilled(pos + ImVec2{ 1.0f, 2.0f }, pos + ImVec2{ bindsW + 1.0f, bindsH + 2.0f }, IM_COL32(0, 0, 0, panelAlpha / 2), rounding);
    bl->AddRectFilled(pos, pos + ImVec2{ bindsW, bindsH }, IM_COL32(10, 12, 16, panelAlpha), rounding);
    bl->AddRect(pos, pos + ImVec2{ bindsW, bindsH }, IM_COL32(255, 255, 255, 24), rounding);

    float rowY = pos.y + padY;
    const float nameX = pos.x + padX + dotDiameter + dotGap;
    for (const auto& row : rows) {
        bl->AddCircleFilled(ImVec2{ pos.x + padX + 4.0f, rowY + lineH * 0.5f }, 2.2f, accent, 12);
        bl->AddText(ImVec2{ nameX + 1.0f, rowY + 1.0f }, IM_COL32(0, 0, 0, 180), row.first.c_str());
        bl->AddText(ImVec2{ nameX, rowY }, textColor, row.first.c_str());

        const float chipX = pos.x + bindsW - padX - chipW;
        bl->AddRectFilled(ImVec2{ chipX, rowY - 1.5f }, ImVec2{ chipX + chipW, rowY + lineH + 1.5f }, accentFade, 3.0f);
        bl->AddRect(ImVec2{ chipX, rowY - 1.5f }, ImVec2{ chipX + chipW, rowY + lineH + 1.5f }, accent, 3.0f);
        bl->AddText(ImVec2{ chipX + 6.0f, rowY }, accent, row.second.c_str());
        rowY += rowH;
    }

    ImGui::End();
}

int main()
{
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    io.DisplaySize = ImVec2(1920.0f, 1440.0f);
    io.DeltaTime = 1.0f / 60.0f;

    unsigned char* pixels = nullptr;
    int w = 0, h = 0;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &w, &h);
    io.Fonts->TexID = (void*)1;
    io.MousePos = ImVec2(100.0f, 100.0f);

    Hud hud;
    std::vector<std::pair<std::string, std::string>> rows;
    for (int frame = 0; frame < 600; ++frame) {
        if (frame == 200) rows = { {"Aimbot", "ON"}, {"Triggerbot", "ON"}, {"Backtrack", "ON"}, {"Anti-aim", "ON"}, {"ESP", "F7"}, {"Edge Jump", "SPACE"} };
        if (frame == 400) menuOpen = true;
        ImGui::NewFrame();
        watermark(hud, rows);
        ImGui::EndFrame();
        ImGui::Render();
        if (frame % 100 == 0)
            printf("frame %d ok (rows=%zu, open=%d)\n", frame, rows.size(), menuOpen ? 1 : 0);
    }
    printf("test finished cleanly\n");
    return 0;
}
