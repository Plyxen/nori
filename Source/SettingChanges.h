#pragma once

#include <cstdio>
#include <string>
#include <vector>

#include "nlohmann/json.hpp"

#include "JsonForward.h"

// Compares two saves of the settings for the shot log. Settings that have their default value aren't in a save.
namespace setting_changes
{

[[nodiscard]] inline std::string textOf(const json* value, const json* other)
{
    if (!value || value->is_null()) // nobody wants to look up the default of a switch
        return other && other->is_boolean() ? (other->get<bool>() ? "false" : "true") : "default";
    if (value->is_number_float()) {
        char buffer[32];
        std::snprintf(buffer, sizeof(buffer), "%.4g", value->get<double>());
        return buffer;
    }
    return value->dump(-1, ' ', false, json::error_handler_t::replace); // names typed by the user may not be valid UTF-8
}

inline void find(const json& before, const json& now, const std::string& name, std::vector<std::string>& changes)
{
    static const json nothing = json::object();
    const auto look = [&](const std::string& key, const json* a, const json* b) {
        if ((a && b && *a == *b) || key == "Pos" || key.ends_with(" Pos") || key.ends_with(" pos")) // where a window is doesn't matter
            return;
        const auto path = name.empty() ? key : name + " > " + key;
        if ((a && a->is_object()) || (b && b->is_object()))
            find(a && a->is_object() ? *a : nothing, b && b->is_object() ? *b : nothing, path, changes);
        else
            changes.push_back(path + ": " + textOf(a, b) + " -> " + textOf(b, a));
    };

    for (const auto& [key, value] : before.items())
        look(key, &value, now.contains(key) ? &now[key] : nullptr);
    for (const auto& [key, value] : now.items()) {
        if (!before.contains(key))
            look(key, nullptr, &value);
    }
}

[[nodiscard]] inline std::vector<std::string> between(const json& before, const json& now)
{
    std::vector<std::string> changes;
    find(before, now, "", changes);
    return changes;
}

}
