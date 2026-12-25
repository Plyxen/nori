#pragma once

#include <cstddef>
#include <cstdint>

#include "../Vector.h"

#include <Platform/Macros/IsPlatform.h>

namespace csgo
{

struct RenderableInfo {
    std::uintptr_t renderable;
    std::byte pad[18];
    std::uint16_t flags;
    std::uint16_t flags2;
#if IS_WIN32()
    Vector mins, maxs; // where it was put in place
    std::byte pad2[28];
#endif
};

#if IS_WIN32()
static_assert(sizeof(RenderableInfo) == 0x50);
#endif

}
