#pragma once

#include <Windows.h>

#include "Win.h"

class PebLdr {
public:
    explicit PebLdr(win::PebLdrData* ldr)
        : ldr{ ldr }
    {
    }

    [[nodiscard]] HMODULE getModuleHandle(const char* moduleName) const noexcept
    {
        const auto head = getInLoadOrderModuleListHead();
        for (auto currentLink = head->fLink; currentLink != head; currentLink = currentLink->fLink) {
            const auto& entry = *CONTAINING_RECORD(currentLink, win::LdrDataTableEntry, inLoadOrderLinks);

            if (entry.baseDllName.equalsCaseInsensitive(moduleName))
                return HMODULE(entry.dllBase);
        }
        return {};
    }

    // How many times the module has been loaded without being freed, 0 if unknown
    [[nodiscard]] unsigned long getLoadCount(HMODULE module) const noexcept
    {
        const auto head = getInLoadOrderModuleListHead();
        for (auto currentLink = head->fLink; currentLink != head; currentLink = currentLink->fLink) {
            const auto& entry = *CONTAINING_RECORD(currentLink, win::LdrDataTableEntry, inLoadOrderLinks);
            if (HMODULE(entry.dllBase) != module)
                continue;

            // the node links back to its module, which tells this layout from the one Windows 7 uses
            if (entry.ddagNode && entry.nodeModuleLink.fLink == &entry.ddagNode->modules && entry.ddagNode->modules.fLink == &entry.nodeModuleLink)
                return entry.ddagNode->loadCount;
            return 0;
        }
        return 0;
    }

private:
    [[nodiscard]] win::ListEntry* getInLoadOrderModuleListHead() const noexcept
    {
        return &ldr->inLoadOrderModuleList;
    }

    win::PebLdrData* ldr;
};
