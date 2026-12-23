#pragma once

#include <array>

// Names of the entries of Config::aimbot and Config::triggerbot, see getWeaponIndex() and getWeaponClass()
inline constexpr std::array<const char*, 40> weaponConfigNames{
    "All",
    "Glock-18", "P2000", "USP-S", "Dual Berettas", "P250", "Tec-9", "Five-Seven", "CZ-75", "Desert Eagle", "Revolver",
    "Nova", "XM1014", "Sawed-off", "MAG-7", "M249", "Negev",
    "MAC-10", "MP9", "MP7", "MP5-SD", "UMP-45", "P90", "PP-Bizon",
    "Galil AR", "FAMAS", "AK-47", "M4A4", "M4A1-S", "SSG 08", "SG 553", "AUG", "AWP", "G3SG1", "SCAR-20",
    "All pistols", "All heavy", "All SMGs", "All rifles", "Zeus x27"
};
