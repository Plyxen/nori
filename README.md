<img src="Loader/nori.png" alt="A torii in front of the moon, the logo of Nori" width="96">

# Nori

Internal build for CS:GO legacy (1.38.8.1, 32-bit `csgo.exe`), based on [Osiris](https://github.com/danielkrupinski/Osiris), with its own menu, resolver, anti-aim and aimbot.

It is meant for legacy community servers without VAC. Loading it on a server with VAC can get the account banned.

<img src="docs/menu-aimbot.png" alt="The aimbot page of the menu" width="780">

- [Pictures](#pictures)
- [Install](#install)
- [Configs](#configs)
- [HvH setup](#hvh-setup)
- [What the main features do](#what-the-main-features-do)
- [Files Nori saves](#files-nori-saves)
- [Something goes wrong](#something-goes-wrong)
- [Build](#build)

## Pictures

**The loader** finds the game by itself and updates Nori and itself.

| Ready | Loaded |
|---|---|
| <img src="docs/loader-ready.png" alt="The loader has found the game, the inject button is lit"> | <img src="docs/loader-loaded.png" alt="The loader after Nori was injected"> |

**The menu** has a search (`Ctrl+F`), and every setting says what it does when you rest the mouse on it.

| Help for a setting | Anti-aim |
|---|---|
| <img src="docs/menu-help.png" alt="A text next to the mouse explains the Aimlock setting"> | <img src="docs/menu-anti-aim.png" alt="The anti-aim page with the settings of Nori HvH"> |

| ESP | Skins |
|---|---|
| <img src="docs/menu-esp.png" alt="The ESP page"> | <img src="docs/menu-skins.png" alt="The skins page with the ready-made grey and black set"> |

## Install

1. Download [`NoriLoader.exe`](https://github.com/Plyxen/nori/releases/latest/download/NoriLoader.exe).
2. In Steam, right-click the game, open **Properties** and put `-insecure` at the start of the **launch options**, with a space after it. At the end it can get lost: Steam cuts them off after 256 characters. Without it the game refuses to load Nori. With it you can only join servers without VAC. If the game is already open, restart it.
3. Start the loader, before or after the game. It looks for the newest version in the [releases](https://github.com/Plyxen/nori/releases) and downloads it if it is new. The game shows up in the window on its own, press **inject** once it is ready. While it is open it looks for a new version every 5 minutes, **check for updates** (`F5`) looks right away. The loader updates itself the same way. `NoriLoader.exe --check` only prints what it sees. The two empty cards are free slots: click one to pick a DLL of your own or to save an `https://` link to one, **change** picks another one, `Del` clears the slot. A linked DLL is downloaded into the folder `slots` next to the loader, again at each start and with **check for updates**. Some cheats have to go in while the game starts, because they need a place in memory that the game uses later. Click **goes in** (`Tab`) to choose for each slot when that happens: at the **game start**, at the **main menu**, or **by hand** when you press inject. For the first two, press the button before you start the game and keep the loader open. The loader can't tell whether your DLLs are safe, so only use files and links you trust. One DLL at a time.
4. In the game, `INSERT` opens the menu. Rest the mouse on a setting to read what it does.

To load a new version, unhook Nori in the menu and press **inject** again. The game can stay open.

## Configs

Configs are saved in `Documents\Nori`. Make, load and save them on the **Configs** page of the menu. One named `default.json` is loaded at startup.

Skins are not part of a config. They have their own files in `Documents\Nori\Skins`, so you can use any skins with any config. On the **Skins** page one click on a name switches to those skins and leaves the cheat config as it is, and **Create** makes a new skin config from what you have now. The same buttons are under **Skins** on the **Configs** page. `add skins` lists everything in the game, and `ct` and `t` next to a skin choose which team wears it. Changes are kept only after **Save**. The skins named `default.json` are loaded at startup. Skins that older versions saved inside a config are copied to a file with the same name. A ready-made grey and black set is in [Configs/Skins/Rice.json](Configs/Skins/Rice.json): copy it to `Documents\Nori\Skins\default.json`. A knife, gloves or weapon you already hold change right away.

**Use theme colors for the visuals** (Configs > Style) gives ESP, chams, glow, tracers and the HUD of the loaded config the colors of the menu. Save the config to keep them.

**Clan tag** (Miscellaneous > Main) can scroll, type itself, decode, wave, blink or show your own frames, one per line.

Ready-made ones are in the [`Configs`](Configs) folder and, since v0.9.17, attached to the releases as `Nori_HvH.json`, `Nori_Rage.json` and `Nori_Legit.json`. Put them into `Documents\Nori` and load one in the menu:

| Config | For | What it uses |
|---|---|---|
| `Nori HvH` | playing against other cheats | aimbot, resolver, backtrack, desync anti-aim |
| `Nori Rage` | playing against people without anti-aim | the same without anti-aim |
| `Nori Legit` | looking normal | small field of view, smooth aim, only visible enemies, no automatic shots |

## HvH setup

1. Load `Nori HvH`.
2. Learn the keys, or change them in the menu:
   - `MOUSE5`, **Main > Movement > Auto peek**: hold it where you are safe and walk out. After a shot you run back.
   - `MOUSE4`, **Main > Movement > Backtrack peek**: for corners where both of you wait, like palace (behind the inner corner of the exit) against stairs on Mirage. Stand just behind the edge and hold the key. While the enemy looks out you walk up to the corner, still hidden. When they go back, you step out the rest (up to 24 units in all), shoot at where they were up to 0.2 seconds ago and go back. It prefers the head, but takes any shot that does at least 20 damage or kills. Stand far enough behind the edge that your arm doesn't stick out.
   - `Left Ctrl`, **Main > Movement > Slowwalk**: hold it to walk so slowly that you shoot nearly as well as standing. You walk upright and only crouch while you stand still or jump.
   - `MOUSE3`, **View > Camera > Thirdperson**: switches between first and third person. Your own model is red there and stands the way your anti-aim shows it to others, looking down with the back turned. The color is under **Chams > Local player**.
   - **Aimbot > Damage > Override** (no key yet): a lower min damage while you hold the key.
   - The body aim key in the same group (no key yet): no head and neck while you hold it.
3. The config is tuned for the scout (SSG 08). It waits a moment for the head instead of shooting at the body, because a body shot leaves the enemy alive. If you want faster but weaker shots, set **Wait for kill** to 0.
4. Leave **Player profiles** and **Event log** on. The more often you meet somebody, the better the resolver knows them.

## What the main features do

**Aimbot**
- **Best damage** picks the point that is worth most: how much it takes, whether it kills and how likely it is to hit.
- **Wait for kill** holds back a shot that doesn't kill for up to this many milliseconds, if the head may show up.
- **Hit chance** is how many of 100 bullets have to hit for at least the min damage before it shoots.
- **Auto stop** brakes for a shot, and **Early stop** does so shortly before an enemy comes into view.

**Resolver** (Aimbot > Accuracy)
- Works out which side an enemy keeps their body on, from what the game shows and from every hit and miss. Also finds out who switches sides when shot at. For somebody new it starts with what most players in your profiles do.
- Also learns if the side changes with a view that jitters, between two places or more, or after every hit or miss. Somebody whose view jitters is shot at exactly as they were in an update, because the server turns the body only partly between two of them.
- **Player profiles** (Interface > Windows) remember this for each player, with up to 8 anti-aim setups. If somebody changes their config, it goes on with what it knows about the new setup.

**Anti-aim**
- **Desync** turns the body away from where you seem to look. Shots, grenades and using things always keep the real angles.
- Side **Random** (used by `Nori HvH`, together with 40 degrees of **Yaw jitter**) puts the body somewhere else in every packet: left, middle or right while standing, left or right while moving. There is no pattern to learn, and the lower body gives nothing away.
- **Break lower body yaw** misleads resolvers that trust the lower body. With a fixed side, one that knows this trick can read the side from it, so use it with **Random**.
- **Switch side when shot at** changes the side after two of three bullets that come close. It has no effect with **Random**.
- **Avoid backstab** turns your front to an enemy with a knife who is close, on by default.
- **Body in front of head** (new, off by default) is for enemies below you while you stand or walk slowly: it stops the jitter and turns you so that your back is in front of your head, if a body shot wouldn't kill you anyway. The shot log shows how much of your head could be hit.
- **At targets** turns you to the enemy closest to your crosshair and stays with them if another one is about as close.
- Side **Auto** keeps the head behind cover if only one side is covered.

**Interface > Windows**
- **Cheat revealer** shows which cheat others use, in the scoreboard (Tab) and the ESP. It knows GameSense, Primordial, Fatality, Onetap, Pandora, ev0lve, Rifk7 and Plaguecheat if they share their ESP, and Nori. Neverlose leaves no clear mark, it is recognized when somebody's messages look like it.
- **Show others I use Nori** is off by default. The server can see it as well.

## Files Nori saves

Everything stays on your PC.

| File | What is in it |
|---|---|
| `Documents\Nori\*.json` | your configs |
| `Documents\Nori\Skins\*.json` | your skins |
| `Documents\nori_players.json` | player profiles: Steam ID, name, anti-aim setups, shots, kills, and how often the signs for the side of their body were right. Delete them with **Forget everybody** in the options of Player profiles |
| `logs\2026-12-25.txt` next to the DLL, one file for each day | every shot of yours, with the reason if it missed and the angles and fake lag in the packets of the enemy, why the aimbot did not shoot at somebody in sight, every hit you took and every shot that just missed you, with what your anti-aim did at that moment, who killed you, totals for every round and map, which cheat others use if it is known, and your settings with every change you make |

The last two have names of other players in them, so don't post them publicly.

## Something goes wrong

**The loader says "launch option missing" or "the game could not load Nori.dll".** Add `-insecure` to the start of the launch options of the game (step 2 of [Install](#install)) and restart it. If your options are long, check that the last ones are still there: Steam cuts them off after 256 characters. **copy the option** in the loader copies it. `-allow_third_party_software` is not enough, the game still blocks Nori with it. If the option is there and it still fails, look whether an antivirus blocks the file.

**Anything else:** please send the file of that day from the `logs` folder next to the DLL (or from `Documents\Nori\logs` if the DLL's folder can't be written to), say which version you use and what you did.

## Build

Open `Osiris.sln` with Visual Studio 2022 (Release, x86). The project file names toolset v142: if that one isn't installed, let Visual Studio retarget the project to v143, or build from the command line, where the toolset is given:

```
MSBuild Osiris.sln -p:Configuration=Release -p:Platform=x86 -p:PlatformToolset=v143 -p:TargetName=Nori_v0928 -m
```

The loader, in the `Loader` folder: `csc /optimize+ /platform:x86 /target:winexe /win32icon:nori.ico /resource:wallpaper.jpg /resource:iosevka-400.ttf /resource:iosevka-600.ttf /resource:logo.png /resource:mark.png /resource:kanji.png /resource:bowl.png /out:NoriLoader.exe NoriLoader.cs`

For a release, set the version in `Source/Version.h`, make a new tag such as `v0.9.31` and attach the DLL (`Nori_v0931.dll`), the configs and `NoriLoader.exe`. The loader takes the newest release by itself. If the loader changed, raise its version at the top of `NoriLoader.cs`: the ones already out there only replace themselves with a higher version.

## Credits

- [Osiris](https://github.com/danielkrupinski/Osiris) by Daniel Krupiński, [MIT License](LICENSE)
- [Iosevka](https://github.com/be5invis/Iosevka) by Renzhi Li, the font of the loader, [SIL Open Font License](Loader/LICENSE-Iosevka.txt)
- [voice-listener.lua](https://github.com/tickcount/voice-listener.lua) for what the voice messages of other cheats mean. Only the facts were used, not the code.
