# Osiris (csgo branch) built for CS:GO legacy 1.38.8.1

Source: https://github.com/danielkrupinski/Osiris (branch `csgo`, GPL-3.0).
Target: the installed `csgo legacy` client (PatchVersion 1.38.8.1, client 1575, Oct 2023).

## Build

- VS2022 Community, MSVC 14.44 (v143 toolset). The project file says v142; override it:

```
"C:/Program Files/Microsoft Visual Studio/2022/Community/MSBuild/Current/Bin/MSBuild.exe" Osiris.sln ^
  -p:Configuration=Release -p:Platform=x86 -p:PlatformToolset=v143 -m
```

- Output: `Release/Osiris.dll` (Win32 DLL, ~1.47 MB). Copied here as `Osiris.dll`.
- Inject with `inject.py` (64-bit Python → 32-bit target; resolves LoadLibraryW in the
  target's own kernel32 export table and CreateRemoteThread's it with the DLL path).

## Patch — Steam overlay renderer pattern (2026-12 Steam update)

Osiris hooks D3D9 Present/Reset through Steam's `GameOverlayRenderer.dll` globals, found
by byte patterns in its .text. The 2024-era `present` pattern no longer matches the
current (Dec 2026) `GameOverlayRenderer.dll`, so init aborted with a
"Failed to find pattern" message box and took the game down with it.

`Source/Memory.h`:

- old: `8B 4D ? A1 ? ? ? ? 51 FF` (add 4)
- new: `FF 75 18 A1 ? ? ? ? FF 75 14 FF 75 10 FF 75 0C 53 FF D0` (add 4)

The match is the non-overlay branch of the Present thunk in GameOverlayRenderer.dll
(code `push [ebp+18h]; mov eax, [gPresent]; push [ebp+14h]; push [ebp+10h]; push [ebp+0Ch];
push ebx; call eax`). The A1 imm32 at match+4 is `0x1011CC30` — the global holding the
original Present pointer. The `reset` pattern (`E8 ? ? ? ? A1 ? ? ? ? 57 53 C7`, add 6)
still matches unchanged (global `0x1011CC2C`).

Checks done on the current Steam DLL: new present pattern matches exactly once
(RVA 0x6A66E); reset matches once. All 67 client patterns, 8 engine patterns and the
ret-spoof patterns still match the installed client.dll / engine.dll.

Note: Osiris's own globals shift between builds; if Steam ships a new
GameOverlayRenderer.dll and the present pattern breaks again, re-check `GameOverlayRenderer.dll`
around the Present thunk (function ending `ret 14h`, five pushes before `call eax`
through a global in .data).
