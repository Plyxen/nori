#pragma once

class BytePattern;

struct PatternNotFoundHandler {
    void operator()(BytePattern pattern) const;

    // Something of the game could not be found, so the hooks must not be installed
    [[nodiscard]] static bool anyMissing() noexcept;
};
