#pragma once

#include <string>

// What to buy at the start of a round, and when. No game code in here.
namespace autobuy
{

enum class Primary { None, Scout, Awp, AutoSniper, Rifle };
enum class Pistol { None, Deagle, Dualies, FiveSevenTec9, P250 };

struct Settings {
    bool enabled = false;
    int primary = static_cast<int>(Primary::Scout);
    int pistol = static_cast<int>(Pistol::Deagle);
    bool armor = true;
    bool fire = true;
    bool heGrenade = true;
    bool smoke = true;
    bool flashbang = true;
    bool defuseKit = true;
    bool zeus = false;
};

// Still there from the last round. Another main weapon would only throw it away.
struct Owned {
    bool primary = false;
    bool pistol = false; // not the one everybody starts with
    bool armor = false;  // with a helmet, nothing missing
    bool fire = false;
    bool heGrenade = false;
    bool smoke = false;
    bool flashbang = false;
    bool defuseKit = false;
    bool zeus = false;
};

// Console commands, the most important ones first, as the game refuses the rest when the money runs out
[[nodiscard]] inline std::string commands(const Settings& settings, const Owned& owned, bool counterTerrorist)
{
    std::string result;
    const auto buy = [&result](bool wanted, const char* item) {
        if (wanted && *item)
            result += (result.empty() ? "buy " : ";buy ") + std::string{ item };
    };

    const auto primary = [&]() noexcept -> const char* {
        switch (Primary{ settings.primary }) {
        case Primary::Scout: return "ssg08";
        case Primary::Awp: return "awp";
        case Primary::AutoSniper: return counterTerrorist ? "scar20" : "g3sg1";
        case Primary::Rifle: return counterTerrorist ? "m4a1" : "ak47";
        default: return "";
        }
    }();
    const auto pistol = [&]() noexcept -> const char* {
        switch (Pistol{ settings.pistol }) {
        case Pistol::Deagle: return "deagle";
        case Pistol::Dualies: return "elite";
        case Pistol::FiveSevenTec9: return counterTerrorist ? "fiveseven" : "tec9";
        case Pistol::P250: return "p250";
        default: return "";
        }
    }();

    buy(!owned.primary, primary);
    buy(settings.armor && !owned.armor, "vesthelm");
    buy(!owned.pistol, pistol);
    buy(settings.fire && !owned.fire, counterTerrorist ? "incgrenade" : "molotov");
    buy(settings.heGrenade && !owned.heGrenade, "hegrenade");
    buy(settings.smoke && !owned.smoke, "smokegrenade");
    buy(settings.flashbang && !owned.flashbang, "flashbang");
    buy(settings.defuseKit && counterTerrorist && !owned.defuseKit, "defuser");
    buy(settings.zeus && !owned.zeus, "taser");
    return result;
}

// Once for every round and every time we come back to life
class Timer {
public:
    void roundStarted() noexcept { waiting = true; since = -1.0f; }

    // time: a clock that may start again. Call for every command, returns true when it is time to buy.
    [[nodiscard]] bool update(bool alive, bool inBuyZone, float time) noexcept
    {
        if (alive && !wasAlive)
            roundStarted();
        wasAlive = alive;
        if (!alive || !waiting)
            return false;
        if (since < 0.0f || time < since)
            since = time;

        // The weapons of the last round are gone by then. Some servers let everybody buy everywhere, so ask in any case.
        const float passed = time - since;
        if (passed < 0.25f || (!inBuyZone && passed < 2.0f))
            return false;
        waiting = false;
        return true;
    }

private:
    bool waiting = false;
    bool wasAlive = false;
    float since = -1.0f;
};

}
