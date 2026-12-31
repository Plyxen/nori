#pragma once

#include <string>
#include <vector>

#include "imgui/imgui.h"
#include "Brand.h"

// The look of discord-rice / steam-rice: greyscale, tiled panes split by 1px lines, monospace,
// a solid light bar for the selection. Drawing only, no feature logic in here.
namespace rice
{
    constexpr ImU32 grey(int value, int alpha = 255) noexcept { return IM_COL32(value, value, value, alpha); }

    constexpr ImU32 ink = grey(20);       // text on light bars
    constexpr ImU32 fgStrong = grey(235); // headings
    constexpr ImU32 fg = grey(214);       // text
    constexpr ImU32 fgDim = grey(163);
    constexpr ImU32 fgFaint = grey(128);
    inline const ImU32 bar = brand::bar; // selected row
    constexpr ImU32 line = grey(255, 31); // between panes
    constexpr ImU32 border = grey(255, 51);
    constexpr ImU32 hover = grey(255, 15);
    constexpr ImU32 red = IM_COL32(222, 127, 137, 255);
    constexpr ImU32 green = IM_COL32(114, 187, 142, 255);
    constexpr ImU32 yellow = IM_COL32(222, 196, 127, 255);
    constexpr float corners = 3.0f;

    void applyTheme() noexcept;

    // Iosevka if it is installed, otherwise Consolas or Cascadia Mono. Returns nullptr if none could be loaded.
    ImFont* addFonts(float size, const ImWchar* glyphRanges) noexcept;

    [[nodiscard]] std::string lower(const char* text); // the menu writes names in lower case

    // main window: title bar, sidebar with sections, content pane, status line.
    // A page with a section name starts that section. Every picture may be missing, without a wallpaper a drawn forest is used.
    struct Page {
        const char* section;
        const char* name;
    };
    struct Pictures {
        ImTextureID wallpaper;
        ImVec2 wallpaperSize;
        ImTextureID logo;     // 96x96
        ImTextureID logoMark; // 18x18
    };
    void beginShell(const Page* pages, int pageCount, int& currentPage, const Pictures& pictures) noexcept;
    void endShell(const char* pageName, const char* version) noexcept;

    // Search box in the title bar. Settings are found by drawing every page once, out of sight, and noting its rows,
    // so new settings show up on their own. Draw the results instead of the page while searching() is true.
    [[nodiscard]] bool searchNeedsIndex() noexcept;
    void beginIndexPage(int page) noexcept;
    void endIndexPage() noexcept;
    [[nodiscard]] bool searching() noexcept;
    void drawSearchResults(const Page* pages, int pageCount, int& currentPage) noexcept;

    // Two columns of titled group boxes, each as tall as its content.
    void beginColumns() noexcept;
    void beginGroup(const char* title, int column) noexcept;
    void endGroup() noexcept;
    void endColumns() noexcept;
    [[nodiscard]] bool inGroup() noexcept;

    // Rows inside a group: label on the left, control on the right.
    bool toggle(const char* label, bool* value) noexcept; // a plain checkbox outside of groups, e.g. in popups
    void label(const char* text) noexcept;                // only the label; add controls with beside()
    void row(const char* text) noexcept;                  // label, then the next widget fills the right half
    void beside(float width) noexcept;                    // the next widget goes on the same row, left of what is there
    bool button(const char* label, float height = 0.0f) noexcept; // as wide as the group
    bool gear() noexcept;                                 // "..." button on the same row

    // A small button that is filled with the light color of the selection while it is on. Several of them go next to each other.
    bool chip(const char* label, bool on) noexcept;
    void nextChip(const char* label) noexcept; // on the same line if there is room for this one, otherwise on the next

    // What a setting does, shown when the mouse rests on it. The texts are in MenuHelp.h and rows of a group find theirs on
    // their own. For everything else call one of these after the widget.
    void help(const char* name, const char* group = "") noexcept;
    void tip(const char* text) noexcept;

    // The heading of a HUD window without a title bar: "# title" and a line under it
    void hudTitle(const char* title) noexcept;

    // HUD pieces. They draw into the current window at `pos`; the size functions tell how big to make it.
    ImVec2 statusBarSize(const std::vector<std::string>& segments) noexcept;
    void drawStatusBar(ImDrawList* drawList, const ImVec2& pos, const std::vector<std::string>& segments, ImU32 accent, int alpha) noexcept;

    struct KeyRow {
        std::string name;
        std::string key;
    };
    ImVec2 keybindsSize(const std::vector<KeyRow>& rows) noexcept;
    void drawKeybinds(ImDrawList* drawList, const ImVec2& pos, const std::vector<KeyRow>& rows, ImU32 accent, int alpha) noexcept;
}
