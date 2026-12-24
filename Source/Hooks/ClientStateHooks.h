#pragma once

#include <HookType.h>
#include <Platform/Macros/CallingConventions.h>
#include <Platform/Macros/PlatformSpecific.h>
#include <RetSpoof/FunctionInvoker.h>
#include <Utils/RefCountedHook.h>
#include <Vmt/VmtLengthCalculator.h>

namespace csgo { struct ClientState; struct VoiceData; }

class ClientStateHooks : public RefCountedHook<ClientStateHooks> {
public:
    explicit ClientStateHooks(const VmtLengthCalculator& vmtLengthCalculator, csgo::ClientState* clientState)
        : hookImpl{ vmtLengthCalculator }, clientState{ clientState }
    {
    }

    static void FASTCALL_CONV packetEnd(FASTCALL_THIS(csgo::ClientState* thisptr)) noexcept;
    static bool FASTCALL_CONV voiceData(FASTCALL_THIS(csgo::ClientState* thisptr), const csgo::VoiceData* message) noexcept;

private:
    void install()
    {
        hookImpl.install(*reinterpret_cast<std::uintptr_t**>(clientState));
        originalPacketEnd = hookImpl.hook(WIN32_LINUX(6, 7), &packetEnd);
#if IS_WIN32()
        originalVoiceData = hookImpl.hook(24, &voiceData);
#endif
    }

    void uninstall()
    {
        hookImpl.uninstall(*reinterpret_cast<std::uintptr_t**>(clientState));
    }

    [[nodiscard]] bool isInstalled() const noexcept
    {
        return hookImpl.isInstalled(*reinterpret_cast<std::uintptr_t**>(clientState));
    }

    friend RefCountedHook;

    HookType hookImpl;
    csgo::ClientState* clientState;

    void (THISCALL_CONV* originalPacketEnd)(csgo::ClientState* thisptr);
    bool (THISCALL_CONV* originalVoiceData)(csgo::ClientState* thisptr, const csgo::VoiceData* message);
};
