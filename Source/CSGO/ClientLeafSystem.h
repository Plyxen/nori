#pragma once

#include <cstdint>

#include "Entity.h"
#include "PODs/RenderableInfo.h"
#include "VirtualMethod.h"

#include <Platform/Macros/IsPlatform.h>

namespace csgo
{

struct ClientLeafSystemPOD;

// Knows in which parts of the map everything that is drawn is
struct ClientLeafSystem : GameClass<ClientLeafSystem, ClientLeafSystemPOD> {
#if IS_WIN32()
    // The game does this by itself when something moves to another place
    void putInPlaceAgain(const Renderable& renderable) const noexcept
    {
        const unsigned handle = renderable.renderHandle();
        const auto infos = *reinterpret_cast<RenderableInfo**>(getThis() + 0x24);
        const auto count = *reinterpret_cast<int*>(getThis() + 0x28);
        if (!infos || static_cast<int>(handle) >= count || infos[handle].renderable != reinterpret_cast<std::uintptr_t>(renderable.getPOD()))
            return;

        infos[handle].mins.x -= 1.0f; // it is skipped if it would get to the same place
        renderableChanged(handle);
    }

private:
    VIRTUAL_METHOD(void, renderableChanged, 15, (unsigned handle), (handle))
#endif
};

}
