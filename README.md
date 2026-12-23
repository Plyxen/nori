# osiris-hv

CS:GO legacy (1.38.8.1) internal build for Windows 32-bit csgo.exe.

## For your friend (loader + updater in one exe)

1. Put `OsirisLoader.exe` in a folder (e.g. C:\osiris).
2. Put a `token.txt` next to it: a GitHub **fine-grained PAT** for this repo with **Contents: Read-only** (repo is private, the loader uses the token only to read the latest release).
   (Alternatively the repo owner can add the friend as a collaborator on this private repo and the friend makes their own token.)
3. Double-click `OsirisLoader.exe`:
   - checks GitHub Releases for the latest `Osiris_v*.dll` asset, downloads it as `Osiris.dll` when the release tag differs from `current.txt`;
   - waits for `csgo.exe`, then injects `Osiris.dll` into it.

In-game: INSERT opens the menu. Presets in `Documents\Osiris\*.json`. Session log: `shotlog.txt` next to the DLL.

## Build

Open `Osiris.sln` (VS2022, x86 Release, toolset v143) or:
```
MSBuild Osiris.sln -p:Configuration=Release -p:Platform=x86 -p:PlatformToolset=v143 -p:TargetName=Osiris_v092 -m
```
Loader: `csc /optimize+ /platform:x86 /out:OsirisLoader.exe OsirisLoader.cs`

Releases: attach the built DLL as `Osiris_v<version>.dll` on a new tag (e.g. `v0.9.2`); the loader picks the newest release automatically.
