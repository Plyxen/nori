#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <iterator>
#include <string>
#include <string_view>
#include <unordered_map>

// Finds the messages scripts write into the chat after every kill: "1", "?", "ez" and advertising. No game code in here.
namespace chat_filter
{

// The text in small letters, without colors and invisible characters, and with letters from the alphabets for mathematics as normal ones
[[nodiscard]] inline std::u32string plain(std::string_view text)
{
    std::u32string result;
    for (std::size_t i = 0; i < text.length();) {
        const auto first = static_cast<unsigned char>(text[i++]);
        const int more = first >= 0xF0 ? 3 : first >= 0xE0 ? 2 : first >= 0xC0 ? 1 : 0;
        char32_t c = more == 3 ? first & 0x07 : more == 2 ? first & 0x0F : more == 1 ? first & 0x1F : first;
        for (int k = 0; k < more && i < text.length() && (static_cast<unsigned char>(text[i]) & 0xC0) == 0x80; ++k)
            c = c << 6 | (static_cast<unsigned char>(text[i++]) & 0x3F);

        if (c < 0x20 || c == 0x7F || (c >= 0x200B && c <= 0x200F) || (c >= 0x202A && c <= 0x202E) || (c >= 0x2060 && c <= 0x206F) || (c >= 0xFE00 && c <= 0xFE0F) || c == 0xFEFF || c >= 0xE0000)
            continue;
        if (c >= 0x1D400 && c <= 0x1D6A3) // 13 alphabets for mathematics
            c = U'a' + (c - 0x1D400) % 26;
        else if (c >= 0xFF01 && c <= 0xFF5E) // wide letters
            c = c - 0xFF01 + U'!';
        if (c >= U'A' && c <= U'Z')
            c += U'a' - U'A';
        else if (c >= 0x410 && c <= 0x42F) // Cyrillic
            c += 0x20;
        else if (c == 0xA0 || c == 0x3000)
            c = U' ';
        if (c != U' ' || (!result.empty() && result.back() != U' '))
            result += c;
    }
    if (!result.empty() && result.back() == U' ')
        result.pop_back();
    return result;
}

[[nodiscard]] inline bool isKillSpam(const std::u32string& text) noexcept
{
    // the last four are Cyrillic: e, ez, izi and chmo
    constexpr std::array<std::u32string_view, 14> words{ U"e", U"ez", U"ezz", U"ezzz", U"izi", U"iq", U"l", U"nn", U"sit", U"owned", U"\u0435", U"\u0435\u0437", U"\u0438\u0437\u0438", U"\u0447\u043C\u043E" };
    constexpr std::u32string_view signs{ U"1?!.," };
    std::u32string_view rest{ text };
    while (!rest.empty()) {
        const auto end = (std::min)(rest.find(U' '), rest.length());
        auto word = rest.substr(0, end);
        word.remove_prefix((std::min)(word.find_first_not_of(signs), word.length()));
        word = word.substr(0, word.find_last_not_of(signs) + 1);
        if (!word.empty() && std::find(words.begin(), words.end(), word) == words.end())
            return false;
        rest.remove_prefix((std::min)(end + 1, rest.length()));
    }
    return true; // also if there is nothing to see in it
}

[[nodiscard]] inline bool isAdvertising(const std::u32string& text)
{
    std::u32string letters; // they put spaces between them
    std::copy_if(text.begin(), text.end(), std::back_inserter(letters), [](char32_t c) { return c != U' '; });
    for (const std::u32string_view sign : { U".lua", U"t.me/", U"discord.gg", U"discord.com", U"dsc.gg", U"neverlose.cc", U"gamesense.pub", U"skeet.cc" }) {
        if (letters.find(sign) != letters.npos)
            return true;
    }
    return false;
}

// What somebody wrote, "" if it is no chat message. name and written are from the message of the game, some servers put
// everything into the name instead: "[tag] player: text"
[[nodiscard]] constexpr std::string_view writtenText(std::string_view name, std::string_view written) noexcept
{
    if (name.starts_with('#'))
        return name.starts_with("#Cstrike_Chat") ? written : std::string_view{ };
    if (!written.empty())
        return written;
    const auto colon = name.rfind(": ");
    return colon != name.npos ? name.substr(colon + 2) : std::string_view{ };
}

class Filter {
public:
    // sender: anything that stays the same for a player. time: seconds, a clock that may start again
    [[nodiscard]] bool isSpam(int sender, std::string_view message, float time)
    {
        const auto text = plain(message);
        if (isKillSpam(text) || isAdvertising(text))
            return true;

        // The same long text again is from a list of a script. Short ones like "yes" people do write twice.
        if (text.length() < 4)
            return false;
        auto& last = seen[sender];
        for (auto& [old, when] : last) {
            if (old == text) {
                const bool again = time >= when && time - when < repeatTime;
                when = time;
                return again;
            }
        }
        *std::min_element(last.begin(), last.end(), [](const Seen& a, const Seen& b) { return a.time < b.time; }) = { text, time };
        return false;
    }

private:
    static constexpr float repeatTime = 300.0f;

    struct Seen {
        std::u32string text;
        float time = -1.0f;
    };
    std::unordered_map<int, std::array<Seen, 12>> seen;
};

}
