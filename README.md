# Nori

CS:GO legacy (1.38.8.1) internal build — rice UI theme, Windows 32-bit csgo.exe.

## For your friend (loader + updater in one exe)

1. Download [`NoriLoader.exe`](Loader/NoriLoader.exe) from the `Loader` folder of this repo.
2. Double-click `NoriLoader.exe`: checks GitHub Releases for the newest `Nori_v*.dll`, downloads it as `Nori.dll` when the release tag changed (`current.txt`), waits until `csgo.exe` has reached the main menu and injects it. It can be started before or after the game. `NoriLoader.exe --check` only shows what it sees.
3. In-game: INSERT opens the menu (rice UI). Configs are saved in `Documents\Nori`; make one on the Configs page. One named `default.json` is loaded at startup.
4. Ready-made configs are in the [`Configs`](Configs) folder (also attached to the release). Put them into `Documents\Nori` and load one on the Configs page:
   - `Nori HvH`: aimbot, resolver, backtrack and desync anti-aim
   - `Nori Rage`: the same without anti-aim
   - `Nori Legit`: small field of view, smooth aim, only visible enemies, no automatic shots

## Build

Open `Osiris.sln` (VS2022, x86 Release, toolset v143) or:
```
MSBuild Osiris.sln -p:Configuration=Release -p:Platform=x86 -p:PlatformToolset=v143 -p:TargetName=Nori_v094 -m
```
Loader: `csc /optimize+ /platform:x86 /out:NoriLoader.exe NoriLoader.cs` (in Loader/)

Releases: attach the built DLL as `Nori_v<version>.dll` on a new tag (e.g. `v0.9.4`); the loader picks the newest release automatically.
