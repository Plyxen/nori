#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <string_view>
#include <system_error>

#ifdef _WIN32
#include <Windows.h>
#include <ShlObj.h>
#endif

#include "MenuHelp.h"
#include "RiceTheme.h"
#include "imgui/imgui_internal.h"
#include "imgui/imgui_stdlib.h"

namespace
{
    ImVec4 white(float alpha) noexcept { return ImVec4{ 1.0f, 1.0f, 1.0f, alpha }; }
    ImVec4 solid(float value, float alpha = 1.0f) noexcept { return ImVec4{ value, value, value, alpha }; }

    float textWidth(const std::string& text) noexcept { return ImGui::CalcTextSize(text.c_str()).x; }

    // the font has one weight, so headings are drawn twice
    void addBoldText(ImDrawList* drawList, const ImVec2& pos, ImU32 color, const char* text) noexcept
    {
        drawList->AddText(pos, color, text);
        drawList->AddText(ImVec2{ pos.x + 1.0f, pos.y }, color, text);
    }

    // a ridge of small firs falling from left to right
    void addRidge(ImDrawList* drawList, const ImVec2& min, const ImVec2& max, float start, float end, float treeHeight, ImU32 color) noexcept
    {
        const float width = max.x - min.x;
        const float height = max.y - min.y;
        const float step = treeHeight * 0.42f;
        const auto groundAt = [&](float x) noexcept {
            const float t = x / width;
            return min.y + height * (start + (end - start) * t) + std::sin(t * 9.0f) * height * 0.012f;
        };

        for (float x = 0.0f; x < width; x += step) {
            const float next = (std::min)(x + step, width);
            const ImVec2 quad[]{ { min.x + x, groundAt(x) }, { min.x + next, groundAt(next) }, { min.x + next, max.y }, { min.x + x, max.y } };
            drawList->AddRectFilled(ImVec2{ quad[0].x, (std::max)(quad[0].y, quad[1].y) }, quad[2], color);

            const float noise = std::fabs(std::sin(x * 12.9898f + treeHeight) * 43758.547f);
            const float tall = treeHeight * (0.5f + (noise - std::floor(noise)) * 0.7f);
            const float center = min.x + x + step * 0.5f;
            const float base = (std::max)(quad[0].y, quad[1].y);
            drawList->AddTriangleFilled(ImVec2{ center, base - tall }, ImVec2{ center + step * 0.75f, base }, ImVec2{ center - step * 0.75f, base }, color);
        }
    }

    void addBackdrop(ImDrawList* drawList, const ImVec2& min, const ImVec2& max) noexcept
    {
        const float middle = min.y + (max.y - min.y) * 0.62f;
        drawList->PushClipRect(min, max, true);
        drawList->AddRectFilledMultiColor(min, ImVec2{ max.x, middle }, rice::grey(28, 248), rice::grey(46, 248), rice::grey(33, 248), rice::grey(22, 248));
        drawList->AddRectFilledMultiColor(ImVec2{ min.x, middle }, max, rice::grey(22, 248), rice::grey(33, 248), rice::grey(15, 248), rice::grey(13, 248));
        addRidge(drawList, min, max, 0.60f, 0.86f, 34.0f, rice::grey(23));
        addRidge(drawList, min, max, 0.76f, 0.95f, 46.0f, rice::grey(16));
        drawList->PopClipRect();
    }

    // the picture fills the window like a desktop wallpaper, shaded the way the themes shade it
    void addWallpaper(ImDrawList* drawList, const ImVec2& min, const ImVec2& max, ImTextureID texture, const ImVec2& textureSize) noexcept
    {
        const float windowAspect = (max.x - min.x) / (max.y - min.y);
        const float textureAspect = textureSize.x / textureSize.y;
        ImVec2 uv0{ 0.0f, 0.0f };
        ImVec2 uv1{ 1.0f, 1.0f };
        if (windowAspect > textureAspect) {
            const float cut = (1.0f - textureAspect / windowAspect) * 0.5f;
            uv0.y = cut;
            uv1.y = 1.0f - cut;
        } else {
            const float cut = (1.0f - windowAspect / textureAspect) * 0.5f;
            uv0.x = cut;
            uv1.x = 1.0f - cut;
        }
        drawList->AddImage(texture, min, max, uv0, uv1);
        drawList->AddRectFilled(min, max, IM_COL32(0, 0, 0, 128));
        drawList->AddRectFilledMultiColor(min, ImVec2{ (min.x + max.x) * 0.5f, max.y }, IM_COL32(0, 0, 0, 110), IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 110));
    }

    void addPanel(ImDrawList* drawList, const ImVec2& pos, const ImVec2& size, int alpha) noexcept
    {
        const ImVec2 end{ pos.x + size.x, pos.y + size.y };
        drawList->AddRectFilled(pos, end, rice::grey(18, alpha), rice::corners);
        drawList->AddRect(pos, end, rice::border, rice::corners);
    }

    constexpr float titleHeight = 34.0f;
    constexpr float statusHeight = 26.0f;
    constexpr float sidebarWidth = 170.0f;
    constexpr float columnGap = 14.0f;
    constexpr float groupGap = 12.0f;
    constexpr float groupPad = 12.0f;
    constexpr float switchWidth = 28.0f;
    constexpr float rowGap = 6.0f;

    struct {
        ImVec2 start;
        float width = 0.0f;
        float y[2]{ };
        int column = 0;
        const char* title = nullptr;
        ImGuiWindow* host = nullptr;
        ImGuiWindow* group = nullptr;
        bool visible = false;
        ImVec2 row;
        float rowRight = 0.0f;
    } layout;

    struct Setting {
        int page;
        std::string group;
        std::string label; // empty for the group itself

        bool operator==(const Setting&) const = default;
    };

    constexpr int settleFrames = 8;   // groups need a few frames to get their final height
    constexpr float glowTime = 1.6f;

    struct {
        std::string query;
        std::string indexedQuery;
        std::vector<Setting> index;
        bool indexing = false;
        bool enterPressed = false;
        int page = 0; // the one being drawn

        Setting target{ -1, { }, { } }; // the setting a result was clicked for
        int scrollFrames = 0;
        float glow = 0.0f;
    } search;

    void jumpTo(const Setting& setting) noexcept
    {
        search.target = setting;
        search.scrollFrames = settleFrames;
        search.glow = glowTime;
        search.query.clear();
    }

    constexpr double helpDelay = 0.35;

    struct {
        const char* text = nullptr; // under the mouse
        double since = 0.0;
        int frame = 0;
    } hovered;

    // call it in every frame in which the mouse is on something with this text
    void showHelp(const char* text) noexcept
    {
        if (!text || search.indexing)
            return;
        const int frame = ImGui::GetFrameCount();
        if (hovered.text != text || hovered.frame < frame - 1) {
            hovered.text = text;
            hovered.since = ImGui::GetTime();
        }
        hovered.frame = frame;
        if (ImGui::GetTime() - hovered.since < helpDelay)
            return;

        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{ 10.0f, 8.0f });
        ImGui::SetNextWindowBgAlpha(1.0f);
        ImGui::BeginTooltip();
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 26.0f);
        ImGui::TextUnformatted(text);
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
        ImGui::PopStyleVar();
    }

    // called for every group and every row of a group
    void noteSetting(const char* label, const ImVec2& min, float right, float height) noexcept
    {
        if (search.indexing) {
            Setting setting{ search.page, layout.title, std::string{ label, ImGui::FindRenderedTextEnd(label) } };
            if ((label[0] == '\0' || !setting.label.empty()) && std::find(search.index.begin(), search.index.end(), setting) == search.index.end())
                search.index.push_back(std::move(setting));
            return;
        }

        // the lists in a group are windows of their own
        if (ImGui::IsWindowHovered(label[0] == '\0' ? ImGuiHoveredFlags_ChildWindows : ImGuiHoveredFlags_None) && ImGui::IsMouseHoveringRect(min, ImVec2{ right, min.y + height }))
            showHelp(menu_help::find(layout.title, std::string_view{ label, ImGui::FindRenderedTextEnd(label) }));

        if (search.glow <= 0.0f || search.target.page != search.page || search.target.group != layout.title || search.target.label != label)
            return;
        if (search.scrollFrames > 0 && layout.host)
            ImGui::SetScrollFromPosY(layout.host, min.y - layout.host->Pos.y, 0.35f);
        const int alpha = static_cast<int>(110.0f * (std::min)(search.glow, 1.0f));
        ImGui::GetWindowDrawList()->AddRectFilled(min, ImVec2{ right, min.y + height }, rice::grey(255, alpha), 2.0f);
    }

    // lower case, letters and digits only, so "noscope" finds "No scope lines"
    std::string simplify(std::string_view text)
    {
        std::string result;
        for (const char c : text) {
            const auto byte = static_cast<unsigned char>(c);
            if (byte >= 0x80 || std::isalnum(byte))
                result += static_cast<char>(byte >= 0x80 ? byte : std::tolower(byte));
        }
        return result;
    }

    // short names people type that aren't in the labels
    std::string_view expand(std::string_view word) noexcept
    {
        constexpr std::pair<std::string_view, std::string_view> aliases[]{
            { "bhop", "bunnyhop" }, { "rcs", "recoil" }, { "aa", "antiaim" }, { "nade", "grenade" }, { "nades", "grenade" }, { "xhair", "crosshair" },
            { "wh", "esp" }, { "wallhack", "esp" }, { "fakeduck", "fakecrouch" }, { "tp", "thirdperson" }, { "inventory", "skins" }, { "molly", "molotov" }
        };
        for (const auto& [shortName, name] : aliases) {
            if (word == shortName)
                return name;
        }
        return word;
    }

    std::vector<std::string> queryWords()
    {
        std::vector<std::string> words;
        std::string_view rest{ search.query };
        while (!rest.empty()) {
            const auto end = (std::min)(rest.find(' '), rest.size());
            if (const auto word = simplify(rest.substr(0, end)); !word.empty())
                words.emplace_back(expand(word));
            rest.remove_prefix((std::min)(end + 1, rest.size()));
        }
        return words;
    }

    void beginRow() noexcept
    {
        layout.row = ImGui::GetCursorScreenPos();
        layout.rowRight = layout.row.x + ImGui::GetContentRegionAvail().x;
    }

    void addRowLabel(const char* text) noexcept
    {
        noteSetting(text, layout.row, layout.rowRight, ImGui::GetFrameHeight());
        ImGui::RenderText(ImVec2{ layout.row.x, layout.row.y + ImGui::GetStyle().FramePadding.y }, text);
    }

    constexpr float hudPadX = 10.0f;
    constexpr float hudPadY = 5.0f;
    constexpr const char* hudName = "nori";
}

std::string rice::lower(const char* text)
{
    std::string result{ text };
    std::ranges::transform(result, result.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }); // the rest may be UTF-8
    return result;
}

void rice::applyTheme() noexcept
{
    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();

    style.WindowRounding = corners;
    style.ChildRounding = 0.0f;
    style.FrameRounding = 2.0f;
    style.PopupRounding = corners;
    style.ScrollbarRounding = 0.0f;
    style.GrabRounding = 1.0f;
    style.TabRounding = 2.0f;
    style.WindowBorderSize = 1.0f;
    style.ChildBorderSize = 1.0f;
    style.FrameBorderSize = 1.0f;
    style.PopupBorderSize = 1.0f;
    style.WindowPadding = ImVec2{ 10.0f, 10.0f };
    style.FramePadding = ImVec2{ 8.0f, 4.0f };
    style.ItemSpacing = ImVec2{ 8.0f, 6.0f };
    style.ItemInnerSpacing = ImVec2{ 6.0f, 5.0f };
    style.CellPadding = ImVec2{ 6.0f, 4.0f };
    style.IndentSpacing = 16.0f;
    style.ScrollbarSize = 8.0f;
    style.GrabMinSize = 9.0f;

    auto& colors = style.Colors;
    colors[ImGuiCol_Text] = solid(0.84f);
    colors[ImGuiCol_TextDisabled] = solid(0.50f);
    colors[ImGuiCol_WindowBg] = solid(0.07f, 0.96f);
    colors[ImGuiCol_ChildBg] = white(0.0f);
    colors[ImGuiCol_PopupBg] = solid(0.08f, 0.97f);
    colors[ImGuiCol_Border] = white(0.14f);
    colors[ImGuiCol_BorderShadow] = white(0.0f);
    colors[ImGuiCol_FrameBg] = white(0.04f);
    colors[ImGuiCol_FrameBgHovered] = white(0.08f);
    colors[ImGuiCol_FrameBgActive] = white(0.14f);
    colors[ImGuiCol_TitleBg] = solid(0.08f, 0.96f);
    colors[ImGuiCol_TitleBgActive] = solid(0.12f, 0.96f);
    colors[ImGuiCol_TitleBgCollapsed] = solid(0.08f, 0.96f);
    colors[ImGuiCol_MenuBarBg] = solid(0.08f, 0.96f);
    colors[ImGuiCol_ScrollbarBg] = white(0.0f);
    colors[ImGuiCol_ScrollbarGrab] = white(0.14f);
    colors[ImGuiCol_ScrollbarGrabHovered] = white(0.28f);
    colors[ImGuiCol_ScrollbarGrabActive] = white(0.45f);
    colors[ImGuiCol_CheckMark] = solid(0.92f);
    colors[ImGuiCol_SliderGrab] = white(0.30f); // see-through, the value is drawn under it
    colors[ImGuiCol_SliderGrabActive] = white(0.45f);
    colors[ImGuiCol_Button] = white(0.08f);
    colors[ImGuiCol_ButtonHovered] = white(0.16f);
    colors[ImGuiCol_ButtonActive] = white(0.30f);
    colors[ImGuiCol_Header] = white(0.14f);
    colors[ImGuiCol_HeaderHovered] = white(0.10f);
    colors[ImGuiCol_HeaderActive] = white(0.24f);
    colors[ImGuiCol_Separator] = white(0.12f);
    colors[ImGuiCol_SeparatorHovered] = white(0.35f);
    colors[ImGuiCol_SeparatorActive] = white(0.60f);
    colors[ImGuiCol_ResizeGrip] = white(0.0f);
    colors[ImGuiCol_ResizeGripHovered] = white(0.25f);
    colors[ImGuiCol_ResizeGripActive] = white(0.45f);
    colors[ImGuiCol_Tab] = white(0.04f);
    colors[ImGuiCol_TabHovered] = white(0.16f);
    colors[ImGuiCol_TabActive] = white(0.24f);
    colors[ImGuiCol_TabUnfocused] = white(0.04f);
    colors[ImGuiCol_TabUnfocusedActive] = white(0.14f);
    colors[ImGuiCol_PlotLines] = solid(0.84f);
    colors[ImGuiCol_PlotLinesHovered] = solid(0.98f);
    colors[ImGuiCol_PlotHistogram] = solid(0.84f);
    colors[ImGuiCol_PlotHistogramHovered] = solid(0.98f);
    colors[ImGuiCol_TableHeaderBg] = solid(0.11f);
    colors[ImGuiCol_TableBorderStrong] = white(0.14f);
    colors[ImGuiCol_TableBorderLight] = white(0.08f);
    colors[ImGuiCol_TableRowBgAlt] = white(0.03f);
    colors[ImGuiCol_TextSelectedBg] = white(0.25f);
    colors[ImGuiCol_DragDropTarget] = solid(0.92f);
    colors[ImGuiCol_NavHighlight] = white(0.60f);
    colors[ImGuiCol_NavWindowingHighlight] = white(0.70f);
    colors[ImGuiCol_NavWindowingDimBg] = ImVec4{ 0.0f, 0.0f, 0.0f, 0.40f };
    colors[ImGuiCol_ModalWindowDimBg] = ImVec4{ 0.0f, 0.0f, 0.0f, 0.55f };
}

ImFont* rice::addFonts(float size, const ImWchar* glyphRanges) noexcept
{
    std::filesystem::path fontsDir;
#ifdef _WIN32
    if (PWSTR folder; SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Fonts, 0, nullptr, &folder))) {
        fontsDir = folder;
        CoTaskMemFree(folder);
    }
#endif
    if (fontsDir.empty())
        return nullptr;

    ImFontAtlas* const atlas = ImGui::GetIO().Fonts;
    ImFontConfig cfg;
    cfg.SizePixels = size;

    const auto add = [&](const char* fileName, const ImWchar* ranges) -> ImFont* {
        const auto file = fontsDir / fileName;
        std::error_code error;
        if (!std::filesystem::exists(file, error))
            return nullptr;
        return atlas->AddFontFromFileTTF(file.string().c_str(), size, &cfg, ranges);
    };

    ImFont* font = nullptr;
    for (const char* name : { "Iosevka-Regular.ttf", "consola.ttf", "CascadiaMono.ttf" }) {
        if ((font = add(name, glyphRanges)))
            break;
    }

    // Tahoma fills in the scripts the monospace fonts don't have, so player names still read
    cfg.MergeMode = font != nullptr;
    ImFont* const fallback = add("tahoma.ttf", glyphRanges);
    if (!font)
        font = fallback;
    if (!font)
        return nullptr;

    cfg.MergeMode = true;
    static constexpr ImWchar star[]{ 0x2605, 0x2605, 0 };
    add("seguisym.ttf", star);
    return font;
}

void rice::beginShell(const Page* pages, int pageCount, int& currentPage, const Pictures& pictures) noexcept
{
    ImGui::SetNextWindowSize(ImVec2{ 980.0f, 660.0f }, ImGuiCond_FirstUseEver);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{ 0.0f, 0.0f });
    ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, ImVec2{ 820.0f, 420.0f });
    ImGui::Begin(brand::name, nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoBackground);
    ImGui::PopStyleVar();

    const ImVec2 pos = ImGui::GetWindowPos();
    const ImVec2 size = ImGui::GetWindowSize();
    const ImVec2 end{ pos.x + size.x, pos.y + size.y };
    const float lineHeight = ImGui::GetTextLineHeight();
    const float paneHeight = size.y - titleHeight - statusHeight;
    ImDrawList* const drawList = ImGui::GetWindowDrawList();

    if (pictures.wallpaper)
        addWallpaper(drawList, pos, end, pictures.wallpaper, pictures.wallpaperSize);
    else
        addBackdrop(drawList, pos, end);
    drawList->AddRect(pos, end, border);
    drawList->AddLine(ImVec2{ pos.x, pos.y + titleHeight }, ImVec2{ end.x, pos.y + titleHeight }, line);
    drawList->AddLine(ImVec2{ pos.x, end.y - statusHeight }, ImVec2{ end.x, end.y - statusHeight }, line);
    drawList->AddLine(ImVec2{ pos.x + sidebarWidth, pos.y + titleHeight }, ImVec2{ pos.x + sidebarWidth, end.y - statusHeight }, line);

    const float titleY = pos.y + (titleHeight - lineHeight) * 0.5f;
    search.page = currentPage;
    search.scrollFrames = (std::max)(search.scrollFrames - 1, 0);
    search.glow = (std::max)(search.glow - ImGui::GetIO().DeltaTime, 0.0f);

    float titleX = pos.x + 14.0f;
    if (pictures.logoMark) {
        constexpr float markSize = 18.0f;
        const ImVec2 mark{ std::floor(pos.x) + 12.0f, std::floor(pos.y) + (titleHeight - markSize) * 0.5f };
        drawList->AddImage(pictures.logoMark, mark, ImVec2{ mark.x + markSize, mark.y + markSize });
        titleX = mark.x + markSize + 9.0f;
    }
    addBoldText(drawList, ImVec2{ titleX, titleY }, fgStrong, "nori");
    const std::string file = "~/.config/nori/" + lower(pages[currentPage].name) + ".conf";
    drawList->AddText(ImVec2{ titleX + textWidth("nori") + 12.0f, titleY }, fgFaint, file.c_str());

    constexpr float searchWidth = 260.0f;
    constexpr float clearWidth = 24.0f;
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2{ 8.0f, 3.0f });
    ImGui::SetCursorPos(ImVec2{ size.x - searchWidth - 10.0f, std::floor((titleHeight - lineHeight) * 0.5f) - 3.0f });
    if (!search.query.empty()) {
        const ImVec2 box = ImGui::GetCursorPos();
        ImGui::SetCursorPos(ImVec2{ box.x + searchWidth - clearWidth, box.y });
        if (ImGui::Button("x##clear search", ImVec2{ clearWidth, 0.0f }))
            search.query.clear();
        ImGui::SetCursorPos(box);
    }
    ImGui::SetNextItemWidth(search.query.empty() ? searchWidth : searchWidth - clearWidth - 4.0f);
#ifdef _WIN32
    if (ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed('F', false))
        ImGui::SetKeyboardFocusHere();
#endif
    search.enterPressed = ImGui::InputTextWithHint("##search", "search settings (ctrl+f)", &search.query, ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::PopStyleVar();

    ImGui::SetCursorPos(ImVec2{ 1.0f, titleHeight + 1.0f });
    ImGui::BeginChild("##sidebar", ImVec2{ sidebarWidth - 1.0f, paneHeight - 1.0f }, false);
    {
        ImDrawList* const sidebar = ImGui::GetWindowDrawList();
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2{ 0.0f, 0.0f });
        for (int i = 0; i < pageCount; ++i) {
            if (pages[i].section) {
                ImGui::Dummy(ImVec2{ 0.0f, 34.0f });
                const ImVec2 below = ImGui::GetCursorScreenPos();
                const float y = below.y - lineHeight - 5.0f;
                sidebar->AddLine(ImVec2{ below.x + 12.0f, y + lineHeight * 0.5f }, ImVec2{ below.x + 22.0f, y + lineHeight * 0.5f }, fgFaint);
                sidebar->AddText(ImVec2{ below.x + 29.0f, y }, fgFaint, pages[i].section);
            }

            const ImVec2 row = ImGui::GetCursorScreenPos();
            const ImVec2 rowSize{ ImGui::GetContentRegionAvail().x, 27.0f };
            const ImVec2 rowEnd{ row.x + rowSize.x, row.y + rowSize.y };

            if (ImGui::InvisibleButton(pages[i].name, rowSize)) {
                currentPage = i;
                search.page = i;
                search.query.clear();
            }
            const bool selected = currentPage == i && !rice::searching();
            const bool hovered = ImGui::IsItemHovered();
            if (selected)
                sidebar->AddRectFilled(row, rowEnd, bar);
            else if (hovered)
                sidebar->AddRectFilled(row, rowEnd, hover);
            if (!selected)
                rice::help(pages[i].name, "page");

            const float textY = row.y + (rowSize.y - lineHeight) * 0.5f;
            const std::string number = std::to_string(i + 1);
            const float numberX = row.x + 13.0f + textWidth("00") - textWidth(number);
            sidebar->AddText(ImVec2{ numberX, textY }, selected ? grey(80) : fgFaint, number.c_str());
            sidebar->AddText(ImVec2{ row.x + 13.0f + textWidth("00") + 10.0f, textY }, selected ? ink : hovered ? fgStrong : fgDim, lower(pages[i].name).c_str());
        }
        ImGui::PopStyleVar();

        // the logo in the free space under the pages, if the window is tall enough
        constexpr float logoSize = 96.0f;
        constexpr float logoGap = 18.0f;
        if (const float left = ImGui::GetContentRegionAvail().y; pictures.logo && left >= logoSize + logoGap * 2.0f) {
            const ImVec2 below = ImGui::GetCursorScreenPos();
            const ImVec2 logo{ std::floor(below.x + (sidebarWidth - 1.0f - logoSize) * 0.5f), std::floor(below.y + left - logoSize - logoGap) };
            sidebar->AddImage(pictures.logo, logo, ImVec2{ logo.x + logoSize, logo.y + logoSize }, ImVec2{ 0.0f, 0.0f }, ImVec2{ 1.0f, 1.0f }, grey(255, 120));
        }
    }
    ImGui::EndChild();
    ImGui::PopStyleVar(); // window padding

    ImGui::SetCursorPos(ImVec2{ sidebarWidth + 1.0f, titleHeight + 1.0f });
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{ 20.0f, 14.0f });
    ImGui::BeginChild("##content", ImVec2{ size.x - sidebarWidth - 2.0f, paneHeight - 1.0f }, false, ImGuiWindowFlags_AlwaysUseWindowPadding);
    ImGui::PopStyleVar();

    const ImVec2 heading = ImGui::GetCursorScreenPos();
    ImDrawList* const content = ImGui::GetWindowDrawList();
    content->AddText(heading, fgFaint, "#");
    addBoldText(content, ImVec2{ heading.x + textWidth("# "), heading.y }, fgStrong, searching() ? "search" : lower(pages[currentPage].name).c_str());
    ImGui::Dummy(ImVec2{ 0.0f, lineHeight + 6.0f });
}

void rice::endShell(const char* pageName, const char* version) noexcept
{
    ImGui::EndChild();

    const ImVec2 pos = ImGui::GetWindowPos();
    const ImVec2 size = ImGui::GetWindowSize();
    const float top = pos.y + size.y - statusHeight + 1.0f;
    const float textY = top + (statusHeight - 1.0f - ImGui::GetTextLineHeight()) * 0.5f;
    ImDrawList* const drawList = ImGui::GetWindowDrawList();

    // the light block at the left end of the status line, like a vim mode
    const float blockWidth = textWidth(brand::title) + 24.0f;
    drawList->AddRectFilled(ImVec2{ pos.x + 1.0f, top }, ImVec2{ pos.x + blockWidth, pos.y + size.y - 1.0f }, bar);
    drawList->AddText(ImVec2{ pos.x + 12.0f, textY }, ink, brand::title);

    const std::string left = lower(pageName) + "   " + version;
    drawList->AddText(ImVec2{ pos.x + blockWidth + 12.0f, textY }, fgDim, left.c_str());

    const std::string right = std::to_string(static_cast<int>(ImGui::GetIO().Framerate + 0.5f)) + " fps";
    drawList->AddText(ImVec2{ pos.x + size.x - textWidth(right) - 18.0f, textY }, fgDim, right.c_str());

    ImGui::End();
}

bool rice::searching() noexcept
{
    return !search.query.empty();
}

bool rice::searchNeedsIndex() noexcept
{
    // again on every change of the text: some rows only exist while another setting is on
    if (search.query == search.indexedQuery)
        return false;
    search.indexedQuery = search.query;
    if (search.query.empty())
        return false;
    search.index.clear();
    return true;
}

void rice::beginIndexPage(int page) noexcept
{
    search.indexing = true;
    search.page = page;
    ImGui::SetNextWindowPos(ImVec2{ -20000.0f, -20000.0f });
    ImGui::SetNextWindowSize(ImVec2{ 800.0f, 600.0f });
    ImGui::Begin("##search index", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImGui::PushID(page);
}

void rice::endIndexPage() noexcept
{
    ImGui::PopID();
    ImGui::End();
    search.indexing = false;
}

void rice::drawSearchResults(const Page* pages, int pageCount, int& currentPage) noexcept
{
    struct Result {
        int rank;
        const Setting* setting;
    };
    std::vector<Setting> pageEntries;
    for (int i = 0; i < pageCount; ++i)
        pageEntries.push_back({ i, { }, { } });

    const auto words = queryWords();
    const auto contains = [&words](const std::string& text) noexcept {
        return std::all_of(words.begin(), words.end(), [&text](const auto& word) { return text.find(word) != std::string::npos; });
    };

    std::vector<Result> results;
    const auto addIfFound = [&](const Setting& setting) {
        const auto page = simplify(pages[setting.page].name);
        const auto group = simplify(setting.group);
        const auto label = simplify(setting.label);
        const auto& name = setting.group.empty() ? page : setting.label.empty() ? group : label;
        if (contains(name))
            results.push_back({ name.starts_with(words.front()) ? 0 : 1, &setting });
        else if (!setting.label.empty() && contains(page + '|' + group + '|' + label))
            results.push_back({ 2, &setting });
    };
    if (!words.empty()) {
        std::for_each(pageEntries.begin(), pageEntries.end(), addIfFound);
        std::for_each(search.index.begin(), search.index.end(), addIfFound);
    }
    std::stable_sort(results.begin(), results.end(), [](const Result& a, const Result& b) { return a.rank < b.rank; });

    if (results.empty()) {
        if (search.query == search.indexedQuery) // the index is a frame behind the text
            ImGui::TextDisabled("Nothing found.");
        return;
    }

    ImDrawList* const drawList = ImGui::GetWindowDrawList();
    const float lineHeight = ImGui::GetTextLineHeight();
    const Setting* chosen = nullptr;

    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2{ 0.0f, 0.0f });
    for (std::size_t i = 0; i < results.size(); ++i) {
        const Setting& setting = *results[i].setting;
        const ImVec2 row = ImGui::GetCursorScreenPos();
        const ImVec2 rowSize{ (std::max)(ImGui::GetContentRegionAvail().x, 1.0f), 27.0f };
        const ImVec2 rowEnd{ row.x + rowSize.x, row.y + rowSize.y };

        ImGui::PushID(static_cast<int>(i));
        if (ImGui::InvisibleButton("##result", rowSize) || (i == 0 && search.enterPressed))
            chosen = &setting;
        ImGui::PopID();
        if (ImGui::IsItemHovered())
            drawList->AddRectFilled(row, rowEnd, hover);
        if (setting.group.empty())
            help(pages[setting.page].name, "page");
        else
            help(setting.label.c_str(), setting.group.c_str());
        if (i == 0) // the one Enter opens
            drawList->AddRect(row, rowEnd, line);

        std::string path;
        if (!setting.group.empty()) {
            path = lower(pages[setting.page].name);
            if (!setting.label.empty())
                path += " / " + lower(setting.group.c_str());
        } else {
            path = "page";
        }

        const char* const name = setting.group.empty() ? pages[setting.page].name : setting.label.empty() ? setting.group.c_str() : setting.label.c_str();
        const float textY = row.y + std::floor((rowSize.y - lineHeight) * 0.5f);
        drawList->AddText(ImVec2{ row.x + 10.0f, textY }, results[i].rank < 2 ? fgStrong : fgDim, name);
        drawList->AddText(ImVec2{ rowEnd.x - textWidth(path) - 10.0f, textY }, fgFaint, path.c_str());
    }
    ImGui::PopStyleVar();

    if (chosen) {
        currentPage = chosen->page;
        jumpTo(*chosen);
    }
}

void rice::beginColumns() noexcept
{
    layout.host = ImGui::GetCurrentWindow();
    layout.start = ImGui::GetCursorScreenPos();
    layout.width = std::floor((ImGui::GetContentRegionAvail().x - columnGap) * 0.5f);
    layout.y[0] = layout.y[1] = layout.start.y;
}

void rice::beginGroup(const char* title, int column) noexcept
{
    layout.column = column;
    layout.title = title;

    // content height of the previous frame
    const float height = layout.host->StateStorage.GetFloat(ImGui::GetID(title), 100.0f);
    const ImVec2 pos{ layout.start.x + column * (layout.width + columnGap), layout.y[column] };
    ImGui::SetCursorScreenPos(ImVec2{ pos.x + groupPad, pos.y + ImGui::GetTextLineHeight() + 7.0f });
    layout.visible = ImGui::BeginChild(title, ImVec2{ layout.width - groupPad * 2.0f, height }, false, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    layout.group = ImGui::GetCurrentWindow();
    noteSetting("", ImGui::GetCursorScreenPos(), pos.x + layout.width - groupPad, height);
}

void rice::endGroup() noexcept
{
    const ImGuiWindow* const window = layout.group;
    const float contentHeight = (std::max)(window->DC.CursorPos.y - window->DC.CursorStartPos.y - ImGui::GetStyle().ItemSpacing.y, 4.0f);
    const float shownHeight = window->Size.y;
    ImGui::EndChild();
    layout.group = nullptr;

    // a group that is scrolled out of view skips its widgets and can't be measured
    if (layout.visible)
        layout.host->StateStorage.SetFloat(ImGui::GetID(layout.title), contentHeight);

    const float lineHeight = ImGui::GetTextLineHeight();
    float& y = layout.y[layout.column];
    const float left = layout.start.x + layout.column * (layout.width + columnGap);
    const float right = left + layout.width;
    const float top = y + std::floor(lineHeight * 0.5f);
    const float bottom = y + lineHeight + 7.0f + shownHeight + 10.0f;

    // the title sits in the top line of the frame, like the shelves in steam-rice
    ImDrawList* const drawList = layout.host->DrawList;
    drawList->AddRectFilled(ImVec2{ left, top }, ImVec2{ right, bottom }, IM_COL32(0, 0, 0, 70));
    const float titleX = left + 14.0f;
    const float titleEnd = titleX + textWidth(layout.title) + 1.0f;
    drawList->AddLine(ImVec2{ left, top }, ImVec2{ titleX - 6.0f, top }, border);
    drawList->AddLine(ImVec2{ titleEnd + 6.0f, top }, ImVec2{ right, top }, border);
    drawList->AddLine(ImVec2{ left, top }, ImVec2{ left, bottom }, border);
    drawList->AddLine(ImVec2{ right, top }, ImVec2{ right, bottom }, border);
    drawList->AddLine(ImVec2{ left, bottom }, ImVec2{ right, bottom }, border);
    addBoldText(drawList, ImVec2{ titleX, y }, fgStrong, layout.title);

    y = bottom + groupGap;
}

void rice::endColumns() noexcept
{
    ImGui::SetCursorScreenPos(layout.start);
    ImGui::Dummy(ImVec2{ layout.width * 2.0f + columnGap, (std::max)(layout.y[0], layout.y[1]) - layout.start.y });
    layout.host = nullptr;
}

bool rice::inGroup() noexcept
{
    return layout.group && ImGui::GetCurrentWindow() == layout.group;
}

bool rice::toggle(const char* label, bool* value) noexcept
{
    if (!inGroup())
        return ImGui::Checkbox(label, value);

    beginRow();
    const float height = ImGui::GetFrameHeight();
    const bool pressed = ImGui::InvisibleButton(label, ImVec2{ (std::max)(layout.rowRight - layout.row.x, 1.0f), height }, ImGuiButtonFlags_AllowItemOverlap);
    ImGui::SetItemAllowOverlap(); // hotkeys and colours can sit on the same row
    const bool hovered = ImGui::IsItemHovered();
    if (pressed)
        *value = !*value;

    addRowLabel(label);

    constexpr float switchHeight = 14.0f;
    ImDrawList* const drawList = ImGui::GetWindowDrawList();
    const ImVec2 min{ layout.rowRight - switchWidth, layout.row.y + std::floor((height - switchHeight) * 0.5f) };
    const ImVec2 max{ layout.rowRight, min.y + switchHeight };
    drawList->AddRectFilled(min, max, *value ? bar : grey(255, hovered ? 26 : 10), 2.0f);
    drawList->AddRect(min, max, *value ? bar : grey(255, hovered ? 110 : 60), 2.0f);
    const float knobX = *value ? max.x - 13.0f : min.x + 3.0f;
    drawList->AddRectFilled(ImVec2{ knobX, min.y + 3.0f }, ImVec2{ knobX + 10.0f, max.y - 3.0f }, *value ? ink : fgFaint, 1.0f);

    layout.rowRight = min.x - rowGap;
    return pressed;
}

void rice::label(const char* text) noexcept
{
    beginRow();
    ImGui::Dummy(ImVec2{ 1.0f, ImGui::GetFrameHeight() });
    addRowLabel(text);
}

void rice::row(const char* text) noexcept
{
    label(text);
    beside(std::floor((layout.rowRight - layout.row.x) * 0.5f));
}

void rice::beside(float width) noexcept
{
    ImGui::SameLine();
    ImGui::SetCursorScreenPos(ImVec2{ layout.rowRight - width, layout.row.y });
    ImGui::SetNextItemWidth(width);
    layout.rowRight -= width + rowGap;
}

bool rice::button(const char* label, float height) noexcept
{
    if (inGroup()) {
        beginRow();
        noteSetting(label, layout.row, layout.rowRight, height > 0.0f ? height : ImGui::GetFrameHeight());
    }
    return ImGui::Button(label, ImVec2{ -1.0f, height });
}

bool rice::gear() noexcept
{
    constexpr float width = 38.0f;
    beside(width);
    return ImGui::Button("...", ImVec2{ width, 0.0f });
}

bool rice::chip(const char* label, bool on) noexcept
{
    if (on) {
        ImGui::PushStyleColor(ImGuiCol_Button, bar);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, grey(235));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, grey(255));
        ImGui::PushStyleColor(ImGuiCol_Text, ink);
    }
    const bool clicked = ImGui::Button(label);
    if (on)
        ImGui::PopStyleColor(4);
    return clicked;
}

void rice::nextChip(const char* label) noexcept
{
    const ImGuiStyle& style = ImGui::GetStyle();
    const float right = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
    const float width = ImGui::CalcTextSize(label, nullptr, true).x + style.FramePadding.x * 2.0f;
    if (ImGui::GetItemRectMax().x + rowGap + width <= right)
        ImGui::SameLine(0.0f, rowGap);
}

void rice::help(const char* name, const char* group) noexcept
{
    if (ImGui::IsItemHovered())
        showHelp(menu_help::find(group, name));
}

void rice::tip(const char* text) noexcept
{
    if (ImGui::IsItemHovered())
        showHelp(text);
}

void rice::hudTitle(const char* title) noexcept
{
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const float left = ImGui::GetWindowPos().x;
    const float lineY = pos.y + ImGui::GetTextLineHeight() + 4.0f;
    ImDrawList* const drawList = ImGui::GetWindowDrawList();

    // the colors of the menu, which can be another one than ours
    drawList->AddText(pos, ImGui::GetColorU32(ImGuiCol_TextDisabled), "#");
    addBoldText(drawList, ImVec2{ pos.x + textWidth("# "), pos.y }, ImGui::GetColorU32(ImGuiCol_Text), title);
    drawList->PushClipRectFullScreen();
    drawList->AddLine(ImVec2{ left + 1.0f, lineY }, ImVec2{ left + ImGui::GetWindowWidth() - 1.0f, lineY }, ImGui::GetColorU32(ImGuiCol_Border));
    drawList->PopClipRect();
    ImGui::Dummy(ImVec2{ textWidth("# ") + textWidth(title) + 1.0f, ImGui::GetTextLineHeight() + 6.0f });
}

ImVec2 rice::statusBarSize(const std::vector<std::string>& segments) noexcept
{
    float width = textWidth(hudName) + hudPadX * 2.0f;
    for (const auto& segment : segments)
        width += textWidth(segment) + hudPadX * 2.0f;
    return ImVec2{ width, ImGui::GetTextLineHeight() + hudPadY * 2.0f };
}

void rice::drawStatusBar(ImDrawList* drawList, const ImVec2& pos, const std::vector<std::string>& segments, ImU32 accent, int alpha) noexcept
{
    const ImVec2 size = statusBarSize(segments);
    addPanel(drawList, pos, size, alpha);

    float x = pos.x + textWidth(hudName) + hudPadX * 2.0f;
    drawList->AddRectFilled(pos, ImVec2{ x, pos.y + size.y }, accent, corners, ImDrawFlags_RoundCornersLeft);
    drawList->AddText(ImVec2{ pos.x + hudPadX, pos.y + hudPadY }, ink, hudName);

    for (std::size_t i = 0; i < segments.size(); ++i) {
        if (i > 0)
            drawList->AddLine(ImVec2{ x, pos.y + 1.0f }, ImVec2{ x, pos.y + size.y - 1.0f }, line);
        drawList->AddText(ImVec2{ x + hudPadX, pos.y + hudPadY }, fg, segments[i].c_str());
        x += textWidth(segments[i]) + hudPadX * 2.0f;
    }
}

ImVec2 rice::keybindsSize(const std::vector<KeyRow>& rows) noexcept
{
    float nameWidth = textWidth("# keybinds");
    float keyWidth = 0.0f;
    for (const auto& row : rows) {
        nameWidth = (std::max)(nameWidth, textWidth(row.name));
        keyWidth = (std::max)(keyWidth, textWidth("[" + row.key + "]"));
    }
    const float rowHeight = ImGui::GetTextLineHeight() + 4.0f;
    return ImVec2{ nameWidth + 24.0f + keyWidth + hudPadX * 2.0f, (rows.size() + 1) * rowHeight + 7.0f + hudPadY * 2.0f };
}

void rice::drawKeybinds(ImDrawList* drawList, const ImVec2& pos, const std::vector<KeyRow>& rows, ImU32 accent, int alpha) noexcept
{
    const ImVec2 size = keybindsSize(rows);
    const float rowHeight = ImGui::GetTextLineHeight() + 4.0f;
    addPanel(drawList, pos, size, alpha);

    float y = pos.y + hudPadY;
    drawList->AddText(ImVec2{ pos.x + hudPadX, y }, fgFaint, "#");
    addBoldText(drawList, ImVec2{ pos.x + hudPadX + textWidth("# "), y }, fgStrong, "keybinds");
    y += rowHeight + 1.0f;
    drawList->AddLine(ImVec2{ pos.x + 1.0f, y }, ImVec2{ pos.x + size.x - 1.0f, y }, line);
    y += 6.0f;

    for (const auto& row : rows) {
        const std::string key = "[" + row.key + "]";
        drawList->AddText(ImVec2{ pos.x + hudPadX, y }, fg, row.name.c_str());
        drawList->AddText(ImVec2{ pos.x + size.x - hudPadX - textWidth(key), y }, accent, key.c_str());
        y += rowHeight;
    }
}
