#pragma once

#include <cstddef>

#include <Platform/Macros/IsPlatform.h>
#include <Utils/CharUtils.h>
#include <Utils/Pad.h>

namespace win
{

struct ListEntry {
    ListEntry* fLink;
    ListEntry* bLink;
};

struct PebLdrData {
#if IS_WIN32()
    PAD(0xC);
#elif IS_WIN64()
    PAD(0x10);
#endif
    ListEntry inLoadOrderModuleList;
};

struct Peb {
#if IS_WIN32()
    PAD(0xC);
#elif IS_WIN64()
    PAD(0x18);
#endif
    PebLdrData* ldr;
};

struct UnicodeString {
    unsigned short length;
    unsigned short maximumLength;
    wchar_t* buffer;

    [[nodiscard]] unsigned short lengthInChars() const noexcept
    {
        return length / sizeof(wchar_t);
    }

    [[nodiscard]] bool equalsCaseInsensitive(const char* otherString) const noexcept
    {
        for (std::size_t i = 0; i < lengthInChars(); ++i) {
            if (utils::toUpper(buffer[i]) != utils::toUpper(otherString[i]) || otherString[i] == '\0')
                return false;
        }
        return true;
    }
};

// Windows 8 and later
struct LdrDdagNode {
    ListEntry modules;
    void* serviceTagList;
    unsigned long loadCount;
};

struct LdrDataTableEntry {
    ListEntry inLoadOrderLinks;
    ListEntry inMemoryOrderLinks;
    ListEntry inInitializationOrderLinks;
    void* dllBase;
    void* entryPoint;
    unsigned long sizeOfImage;
    UnicodeString fullDllName;
    UnicodeString baseDllName;
    unsigned long flags;
    unsigned short obsoleteLoadCount;
    unsigned short tlsIndex;
    ListEntry hashLinks;
    unsigned long timeDateStamp;
    void* entryPointActivationContext;
    void* lock;
    LdrDdagNode* ddagNode;
    ListEntry nodeModuleLink;
};

#if IS_WIN32()
static_assert(offsetof(LdrDataTableEntry, ddagNode) == 0x50 && offsetof(LdrDdagNode, loadCount) == 0xC);
#elif IS_WIN64()
static_assert(offsetof(LdrDataTableEntry, ddagNode) == 0x98 && offsetof(LdrDdagNode, loadCount) == 0x18);
#endif

}
