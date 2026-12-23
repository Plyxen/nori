#!/usr/bin/env python3
"""Generates Osiris CS:GO-legacy config presets into %USERPROFILE%\\Documents\\Osiris.

Values follow community Osiris configs (skireton's HVH cfg, danielkrupinski/Osiris issue #2318
"my rage config", legit presets from r/Csgohacks) adapted to this build's schema
(including the custom Anti-aim section, ESP Distance, HUD/Watermark and distance-aware ESP).
"""
import json, os

OUT = os.path.join(os.path.expanduser("~"), "Documents", "Osiris")
os.makedirs(OUT, exist_ok=True)


def col(hexstr, alpha=1.0):
    return {"Color": hexstr, "Alpha": alpha, "Rainbow": False, "Rainbow Speed": 0.6}


def ctoggle(hexstr, alpha=1.0, enabled=True):
    return {**col(hexstr, alpha), "Enabled": enabled}


def ctoggle_thickness(hexstr, alpha=1.0, enabled=True, thickness=1.0):
    return {**ctoggle(hexstr, alpha, enabled), "Thickness": thickness}


def aimbot_entry(**kw):
    e = {
        "Enabled": True,
        "Aimlock": False,
        "Silent": True,
        "Friendly fire": False,
        "Visible only": False,
        "Scoped only": False,
        "Ignore flash": True,
        "Ignore smoke": True,
        "Auto shot": False,
        "Auto scope": False,
        "Fov": 255.0,
        "Smooth": 1.0,
        "Bone": 2,               # 2 -> head bone (8), nearest-enemy scan disabled
        "Max aim inaccuracy": 1.0,
        "Max shot inaccuracy": 1.0,
        "Min damage": 1,
        "Killshot": False,
        "Between shots": True,
        "Recoil control": True,
        "Recoil control scale": 100.0,
    }
    e.update(kw)
    return e


def triggerbot_entry(**kw):
    e = {
        "Enabled": True,
        "Friendly fire": False,
        "Scoped only": False,
        "Ignore flash": True,
        "Ignore smoke": True,
        "Hitgroup": 0,
        "Shot delay": 0,
        "Min damage": 1,
        "Killshot": False,
        "Burst Time": 0.0,
    }
    e.update(kw)
    return e


def esp_enemy():
    return {
        "Enabled": True,
        "Snapline": {**ctoggle_thickness("#ffffff", 0.5, True), "Type": 0},
        "Box": {**ctoggle_thickness("#ff3b3b", 1.0, True), "Type": 1,
                "Scale": [0.25, 0.25, 0.25],
                "Fill": ctoggle("#ff3b3b", 0.2, False)},
        "Name": ctoggle("#ffffff", 1.0, True),
        "Text Cull Distance": 0.0,
        "Weapon": ctoggle("#ffd27d", 1.0, True),
        "Distance": ctoggle("#cfd8e3", 1.0, True),
        "Health Bar": {**ctoggle("#ffffff", 1.0, True), "Type": 0},
        "Skeleton": ctoggle_thickness("#ffffff", 0.85, True, 1.0),
    }


def esp_weapon():
    return {
        "Enabled": True,
        "Box": {**ctoggle_thickness("#4da6ff", 0.9, True), "Type": 1,
                "Scale": [0.25, 0.25, 0.25],
                "Fill": ctoggle("#4da6ff", 0.2, False)},
        "Name": ctoggle("#bfe1ff", 1.0, True),
        "Text Cull Distance": 0.0,
    }


def chams_layer(hexstr, ignorez=False, health=False, material="Flat"):
    return {
        "Enabled": True,
        "Ignore-Z": ignorez,
        "Material": material,
        "Health based": health,
        "Blinking": False,
        "Wireframe": False,
        "Cover": False,
        "Color": col(hexstr, 1.0),
    }


def chams_section():
    return {
        "Enemies": {"Materials": [
            chams_layer("#b04dff", ignorez=True),
            chams_layer("#ffffff", ignorez=False, health=True),
            {}, {}, {}, {}, {},
        ]},
        "Backtrack": {"Materials": [
            chams_layer("#00c8ff", ignorez=True),
            {}, {}, {}, {}, {}, {},
        ]},
    }


def watermark_section():
    return {
        "Enabled": True,
        "Show name": True,
        "Show fps": True,
        "Show ping": True,
        "Show time": True,
        "Show keybinds": True,
        "Opacity": 0.55,
        "Accent": col("#4da6ff", 1.0),
        "Pos": {"X": 14.0, "Y": 14.0},
        "Keybinds Pos": {"X": 14.0, "Y": 52.0},
    }


def misc_section():
    return {
        "Auto strafe": True,
        "Auto strafe angle": 90.0,
        "Fake crouch": True,
        "Fake crouch key": "LCTRL",
        "Auto stop": True,
        "Resolver": True,
        "Event log": True,
        "Stream proof": True,
        "Fake lag": False,
        "Fake lag mode": 0,
        "Fake lag limit": 6,
        "Bunny hop": True,
        "Edge Jump": True,
        "Edge Jump Key": "SPACE",
        "Fix movement": True,
        "Recoil control": True,
        "Recoil control scale": 100.0,
        "Max angle delta": 255.0,
        "Radar hack": True,
        "Reveal ranks": True,
        "Reveal money": True,
        "Reveal suspect": True,
        "Reveal votes": True,
        "Fix animation LOD": True,
        "Disable model occlusion": True,
        "Disable HUD blur": True,
        "Grenade predict": True,
        "Fast plant": True,
        "Quick reload": True,
        "Auto accept": True,
        "Noscope crosshair": {"Enabled": True, "Color": "#ffffff", "Alpha": 1.0, "Rainbow": False, "Rainbow Speed": 0.6, "Thickness": 1.0},
        "Knifebot": True,
        "Knifebot mode": 1,
        "Prepare revolver": True,
        "Hit sound": 2,
        "Watermark": watermark_section(),
    }


def visuals_section():
    return {
        "Scope Overlay Remover": {"Enabled": True},
        "No scope zoom": True,
        "Thirdperson AA": True,
        "No fog": True,
        "No 3d sky": True,
        "No aim punch": True,
        "No view punch": True,
        "No smoke": True,
        "No shadows": True,
        "No blur": True,
        "No grass": True,
        "Flash reduction": 100,
    }


def backpack(aimbot, triggerbot):
    return {"Aimbot": aimbot + [{} for _ in range(39)],
            "Triggerbot": triggerbot + [{} for _ in range(39)]}


HVH_AA = {"Enabled": True, "Show direction": True, "Pitch": 1, "Yaw": 2, "Yaw offset": 90.0, "Spinbot": False, "Spin speed": 35.0}
SPIN_AA = {"Enabled": True, "Show direction": True, "Pitch": 1, "Yaw": 2, "Yaw offset": 90.0, "Spinbot": True, "Spin speed": 45.0}
BACK_AA = {"Enabled": True, "Show direction": True, "Pitch": 1, "Yaw": 0, "Yaw offset": 180.0, "Spinbot": False, "Spin speed": 35.0}

files = {}

files["default.json"] = files["HvH.json"] = {
    **backpack([aimbot_entry()], [triggerbot_entry()]),
    "ESP": {"Enemies": {"All": esp_enemy()}, "Weapons": {"All": esp_weapon()}},
    "Chams": chams_section(),
    "Visuals": visuals_section(),
    "Misc": misc_section(),
    "Anti-aim": HVH_AA,
}

files["Spinbot.json"] = {
    **backpack([aimbot_entry()], [triggerbot_entry()]),
    "ESP": {"Enemies": {"All": esp_enemy()}, "Weapons": {"All": esp_weapon()}},
    "Chams": chams_section(),
    "Visuals": visuals_section(),
    "Misc": misc_section(),
    "Anti-aim": SPIN_AA,
}

# Rage: head-only silent aim + auto-shot + head triggerbot + full backtrack + backward AA
# (adapted from danielkrupinski/Osiris issue #2318 "My rage config")
files["Rage.json"] = {
    **backpack(
        [aimbot_entry(**{"Auto shot": True, "Between shots": True})],
        [triggerbot_entry(**{"Hitgroup": 1})],
    ),
    "Backtrack": {"Enabled": True, "Ignore smoke": True, "Recoil based fov": False, "Time limit": 200},
    "ESP": {"Enemies": {"All": esp_enemy()}, "Weapons": {"All": esp_weapon()}},
    "Chams": chams_section(),
    "Visuals": visuals_section(),
    "Misc": misc_section(),
    "Anti-aim": BACK_AA,
}

# Legit: low-fov smoothed aimbot, no wallhack / AA / triggerbot
files["Legit.json"] = {
    **backpack(
        [aimbot_entry(**{
            "Silent": False, "Visible only": True, "Fov": 4.0, "Smooth": 5.0, "Bone": 0,
            "Ignore smoke": False, "Max aim inaccuracy": 0.5, "Max shot inaccuracy": 0.5,
        })],
        [{"Enabled": False}],
    ),
    "Visuals": {"Flash reduction": 100, "No aim punch": True, "No view punch": True},
    "Misc": {
        "Bunny hop": True, "Auto strafe": True, "Auto strafe angle": 90.0, "Fake crouch": True, "Fake crouch key": "LCTRL", "Auto stop": True, "Resolver": True, "Event log": True, "Stream proof": True, "Fake lag": False, "Knifebot": True, "Knifebot mode": 1, "Fix movement": True,
        "Recoil control": True, "Recoil control scale": 100.0, "Max angle delta": 255.0,
        "Radar hack": True, "Reveal ranks": True, "Reveal money": True, "Fix animation LOD": True,
        "Disable HUD blur": True, "Grenade predict": True, "Auto accept": True,
        "Hit sound": 2, "Watermark": watermark_section(),
    },
}

for name, cfg in files.items():
    path = os.path.join(OUT, name)
    with open(path, "w", encoding="utf-8") as f:
        json.dump(cfg, f, indent=2)
    print("wrote", path, os.path.getsize(path), "bytes")
