# Nori

CS:GO legacy (1.38.8.1) internal build — rice UI theme, Windows 32-bit csgo.exe.

## For your friend (loader + updater in one exe)

1. Download `NoriLoader.exe` from the latest release (or the `Nori_v0.9.4.zip` which includes it + instructions).
2. Double-click `NoriLoader.exe`: checks GitHub Releases for the newest `Nori_v*.dll`, downloads it as `Nori.dll` when the release tag changed (`current.txt`), waits for `csgo.exe` and injects it.
3. In-game: INSERT opens the menu (rice UI). Presets in `Documents\Nori\*.json` (auto-created on first run).

## Build

Open `Osiris.sln` (VS2022, x86 Release, toolset v143) or:
```
MSBuild Osiris.sln -p:Configuration=Release -p:Platform=x86 -p:PlatformToolset=v143 -p:TargetName=Nori_v094 -m
```
Loader: `csc /optimize+ /platform:x86 /out:NoriLoader.exe NoriLoader.cs` (in Loader/)

Releases: attach the built DLL as `Nori_v<version>.dll` on a new tag (e.g. `v0.9.4`); the loader picks the newest release automatically.
