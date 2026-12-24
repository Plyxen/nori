#pragma once

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

// The text shown in the clan tag at every step of its animation. No game code in here, so it can be tested on its own.
namespace clan_tag
{

enum class Animation {
    None,
    Scroll,
    Typewriter,
    Decode,
    Wave,
    Blink,
    OwnFrames
};

constexpr std::size_t maxLength = 15; // bytes, longer tags are cut by the game

// Splits into characters, so that a letter like "ő" is never cut in half
[[nodiscard]] inline std::vector<std::string> characters(std::string_view text)
{
    std::vector<std::string> result;
    for (const char c : text) {
        if (result.empty() || (static_cast<unsigned char>(c) & 0xC0) != 0x80)
            result.emplace_back();
        result.back() += c;
    }
    return result;
}

[[nodiscard]] inline std::string join(const std::vector<std::string>& characters, std::size_t count)
{
    std::string result;
    for (std::size_t i = 0; i < count && i < characters.size() && result.length() + characters[i].length() <= maxLength; ++i)
        result += characters[i];
    return result;
}

[[nodiscard]] inline std::vector<std::string> lines(std::string_view text)
{
    std::vector<std::string> result;
    while (!text.empty()) {
        const auto end = text.find('\n');
        auto line = text.substr(0, end);
        if (line.ends_with('\r'))
            line.remove_suffix(1);
        const auto parts = characters(line);
        result.push_back(join(parts, parts.size()));
        if (end == text.npos)
            break;
        text.remove_prefix(end + 1);
    }
    return result;
}

[[nodiscard]] inline std::string frame(Animation animation, std::string_view text, std::string_view ownFrames, unsigned step)
{
    auto letters = characters(text);
    const auto count = static_cast<unsigned>(letters.size());
    constexpr unsigned hold = 6;

    if (animation == Animation::OwnFrames) {
        const auto frames = lines(ownFrames);
        return frames.empty() ? join(letters, count) : frames[step % frames.size()];
    }

    if (count == 0)
        return {};

    switch (animation) {
    case Animation::Scroll:
        if (letters.front() != " " && letters.back() != " ")
            letters.emplace_back(" ");
        std::rotate(letters.begin(), letters.begin() + step % letters.size(), letters.end());
        return join(letters, letters.size());
    case Animation::Typewriter: {
        // "", "n", "no", ... "nori" for a while, then back
        const auto position = step % (2 * count + hold);
        if (position <= count)
            return join(letters, position);
        return join(letters, position < count + hold ? count : 2 * count + hold - position);
    }
    case Animation::Decode: {
        constexpr std::string_view noise{ "#$%&*+=?/<>01" };
        const auto fixed = step % (count + hold);
        for (unsigned i = fixed; i < count; ++i) {
            if (letters[i] != " ")
                letters[i] = noise[(step * 7 + i * 5 + step * i) % noise.length()];
        }
        return join(letters, count);
    }
    case Animation::Wave: {
        const auto position = step % (count + 2);
        for (unsigned i = 0; i < count; ++i) {
            if (auto& letter = letters[i]; letter.length() == 1) {
                if (letter[0] >= 'A' && letter[0] <= 'Z')
                    letter[0] += 'a' - 'A';
                if (i == position && letter[0] >= 'a' && letter[0] <= 'z')
                    letter[0] -= 'a' - 'A';
            }
        }
        return join(letters, count);
    }
    case Animation::Blink:
        return step % 4 == 3 ? std::string{} : join(letters, count);
    default:
        return join(letters, count);
    }
}

}
