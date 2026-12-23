#pragma once

#include <MemorySearch/PatternFinder.h>
#include <MemorySearch/BytePatternLiteral.h>
#include <Platform/Macros/IsPlatform.h>
#include <Utils/ReturnAddress.h>

class ScopeOverlayRemover {
public:
    bool enabled;
    bool hideLines;

    ScopeOverlayRemover(ReturnAddress scopeDust, ReturnAddress scopeArc, float* vignette)
        : scopeDust{ scopeDust }, scopeArc{ scopeArc }, vignette{ vignette }
    {
    }

    void setDrawColorHook(ReturnAddress hookReturnAddress, int& alpha) const noexcept
    {
        if (enabled && (hookReturnAddress == scopeDust || hookReturnAddress == scopeArc))
            alpha = 0;
#if IS_WIN32()
        if (hideLines && (hookReturnAddress == sharpLines || hookReturnAddress == blurredLines))
            alpha = 0;
#endif
    }

#if IS_WIN32()
    void setLines(ReturnAddress sharp, ReturnAddress blurred) noexcept
    {
        sharpLines = sharp;
        blurredLines = blurred;
    }
#endif

    void updateColorCorrectionWeightsHook() const noexcept
    {
        if (enabled && vignette)
            *vignette = 0.0f;
    }

    template <typename Configurator>
    void configure(Configurator& configurator)
    {
        configurator("Enabled", enabled).def(false);
        configurator("Hide lines", hideLines).def(false);
    }

private:
    ReturnAddress scopeDust;
    ReturnAddress scopeArc;
#if IS_WIN32()
    ReturnAddress sharpLines{ nullptr };
    ReturnAddress blurredLines{ nullptr };
#endif
    float* vignette;
};
