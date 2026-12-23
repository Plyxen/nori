#pragma once

#include <Windows.h>

#include "PebLdr.h"
#include "WindowsPlatformApi.h"

// Frees the module this code runs from and ends the thread.
// Injecting the DLL again while it is loaded only raises its load count, so a single FreeLibrary
// would leave it in the game, with the file locked, until the game is closed.
[[noreturn]] inline void unloadModuleAndExitThread(HMODULE module) noexcept
{
    constexpr auto pinned = 0xFFFFFFFFul;
    if (const auto loadCount = PebLdr{ WindowsPlatformApi::getPeb()->ldr }.getLoadCount(module); loadCount != pinned) {
        for (auto i = loadCount; i > 1; --i)
            FreeLibrary(module);
    }
    FreeLibraryAndExitThread(module, 0);
}
