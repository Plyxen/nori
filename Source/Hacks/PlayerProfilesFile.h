#pragma once

#include <string>
#include <type_traits>
#include <utility>

#include "nlohmann/json.hpp"

#include "PlayerProfiles.h"

// How a profile is written to nori_players.json and read back. No game access in here.
// Files of older versions have to stay readable: a key that is missing leaves the value as it is in a new profile.
namespace player_profiles
{

[[nodiscard]] inline Profile fromJson(const nlohmann::json& j)
{
    using json = nlohmann::json;
    const auto number = [](const json& j, const char* key, auto& value) {
        if (const auto it = j.find(key); it != j.end() && it->is_number())
            value = it->template get<std::remove_reference_t<decltype(value)>>();
    };
    const auto text = [](const json& j, const char* key, std::string& value) {
        if (const auto it = j.find(key); it != j.end() && it->is_string())
            value = it->template get<std::string>();
    };

    Profile profile;
    if (!j.is_object())
        return profile;
    text(j, "Name", profile.name);
    text(j, "Cheat", profile.cheat);
    number(j, "Last seen", profile.lastSeen);
    number(j, "Matches", profile.matches);
    if (const auto it = j.find("Anti-aim"); it != j.end() && it->is_boolean())
        profile.antiAim = it->get<bool>();
    number(j, "Shots", profile.shots);
    number(j, "Hits", profile.hits);
    number(j, "Heads", profile.heads);
    number(j, "Kills", profile.kills);
    number(j, "Deaths", profile.deaths);
    // six numbers: agreed and against for the lower body, the hidden side and the view jump
    if (const auto signs = j.find("Signs"); signs != j.end() && signs->is_array() && signs->size() == 6) {
        int* const counts[]{ &profile.signs.lowerBody.agreed, &profile.signs.lowerBody.against, &profile.signs.hidden.agreed,
            &profile.signs.hidden.against, &profile.signs.viewJump.agreed, &profile.signs.viewJump.against };
        for (std::size_t i = 0; i < 6; ++i) {
            if ((*signs)[i].is_number_integer())
                *counts[i] = (*signs)[i].get<int>();
        }
    }
    // agreed and against when the legs named the side we shot at, and when they named the other one
    if (const auto legs = j.find("Legs"); legs != j.end() && legs->is_array() && legs->size() == 4) {
        int* const counts[]{ &profile.signs.legs.agreed, &profile.signs.legs.against, &profile.signs.legsOther.agreed, &profile.signs.legsOther.against };
        for (std::size_t i = 0; i < 4; ++i) {
            if ((*legs)[i].is_number_integer())
                *counts[i] = (*legs)[i].get<int>();
        }
    }
    if (const auto setups = j.find("Setups"); setups != j.end() && setups->is_array()) {
        for (const auto& s : *setups) {
            if (!s.is_object())
                continue;
            Setup setup;
            number(s, "Pitch", setup.look.pitch);
            number(s, "Jitter", setup.look.jitter);
            number(s, "Held ticks", setup.look.held);
            number(s, "Breaks lower body", setup.look.bodyBreak);
            number(s, "Right", setup.habits.sides[0]);
            number(s, "None", setup.habits.sides[1]);
            number(s, "Left", setup.habits.sides[2]);
            number(s, "Switches", setup.habits.switching);
            number(s, "Switches when hit", setup.habits.switchingWhenHit);
            number(s, "Switches when missed", setup.habits.switchingWhenMissed);
            number(s, "Follows view", setup.habits.followingView);
            number(s, "View right", setup.habits.viewSides[0]);
            number(s, "View none", setup.habits.viewSides[1]);
            number(s, "View left", setup.habits.viewSides[2]);
            number(s, "Middle right", setup.habits.viewMiddle[0]);
            number(s, "Middle none", setup.habits.viewMiddle[1]);
            number(s, "Middle left", setup.habits.viewMiddle[2]);
            number(s, "Results", setup.habits.results);
            number(s, "Uses", setup.uses);
            number(s, "Last seen", setup.lastSeen);
            profile.setups.push_back(setup);
        }
    }
    return checked(std::move(profile));
}

[[nodiscard]] inline nlohmann::json toJson(const Profile& profile)
{
    using json = nlohmann::json;
    json setups = json::array();
    for (const auto& setup : profile.setups) {
        setups.push_back({
            { "Pitch", setup.look.pitch }, { "Jitter", setup.look.jitter }, { "Held ticks", setup.look.held }, { "Breaks lower body", setup.look.bodyBreak },
            { "Right", setup.habits.sides[0] }, { "None", setup.habits.sides[1] }, { "Left", setup.habits.sides[2] }, { "Switches", setup.habits.switching },
            { "Switches when hit", setup.habits.switchingWhenHit }, { "Switches when missed", setup.habits.switchingWhenMissed }, { "Follows view", setup.habits.followingView },
            { "View right", setup.habits.viewSides[0] }, { "View none", setup.habits.viewSides[1] }, { "View left", setup.habits.viewSides[2] },
            { "Middle right", setup.habits.viewMiddle[0] }, { "Middle none", setup.habits.viewMiddle[1] }, { "Middle left", setup.habits.viewMiddle[2] },
            { "Results", setup.habits.results }, { "Uses", setup.uses }, { "Last seen", setup.lastSeen }
        });
    }
    json j = {
        { "Name", profile.name }, { "Cheat", profile.cheat }, { "Last seen", profile.lastSeen }, { "Matches", profile.matches },
        { "Anti-aim", profile.antiAim }, { "Shots", profile.shots }, { "Hits", profile.hits }, { "Heads", profile.heads },
        { "Kills", profile.kills }, { "Deaths", profile.deaths }, { "Setups", std::move(setups) }
    };
    // most players are never shot at: nothing is written for them, so the file doesn't grow
    if (!profile.signs.empty()) {
        j["Signs"] = json::array({ profile.signs.lowerBody.agreed, profile.signs.lowerBody.against, profile.signs.hidden.agreed,
            profile.signs.hidden.against, profile.signs.viewJump.agreed, profile.signs.viewJump.against });
    }
    if (profile.signs.anyLegs()) // on its own, so older versions can still read the rest
        j["Legs"] = json::array({ profile.signs.legs.agreed, profile.signs.legs.against, profile.signs.legsOther.agreed, profile.signs.legsOther.against });
    return j;
}

}
