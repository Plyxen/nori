#pragma once

#include <algorithm>
#include <cmath>

#include "imgui/imgui.h"

// A filled arrow above a player's head, pointing down. Unlike a box or a name it can be told from a distance.
namespace team_marker
{
    // tip: where the arrow points. distance: in units, shrinks only a little so that it stays easy to see.
    // Returns how much room it takes above the tip.
    inline float draw(ImDrawList& list, const ImVec2& tip, float distance, ImU32 color, ImU32 outline) noexcept
    {
        const float half = std::floor(std::clamp(10.0f - distance / 500.0f, 6.0f, 10.0f));
        const float height = half + 1.0f;
        const float x = std::floor(tip.x) + 0.5f;
        const float y = std::floor(tip.y) - 2.0f;

        // clockwise, or the smooth edges would be drawn inside
        list.AddTriangleFilled({ x - half - 3.0f, y - height - 1.5f }, { x + half + 3.0f, y - height - 1.5f }, { x, y + 2.0f }, outline);
        list.AddTriangleFilled({ x - half, y - height }, { x + half, y - height }, { x, y }, color);
        return height + 5.0f;
    }
}
