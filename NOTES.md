# Black & White: porting notes

Black & White (Lionhead Studios, 2001), the god game. The port starts from Force Commander Revived's renderer
(DirectDraw 7 / Direct3D 7 on Direct3D 9Ex) and Red Ace Squadron Revived's registry in an ini.

## The version

| File | Facts |
| --- | --- |
| `runblack.exe` | version 1.3 as left by the unofficial patch 1.42 (bwfiles.com, 2019); PE time stamp 0x3d0ecf82, MD5 44dcf02750625f0775126dca687c4a1d, image base 0x400000 |
| `country.txt` | `IT`: the Italian edition (texts in `Scripts\InfoScript2.txt`, UTF-16 LE) |
| source | a ZIP of an installed game (`black-and-white.zip`, folder `Black-and-White` inside), 978 files after `tools\build.py` |

The patched exe needs no CD: it opens its files in the game folder first and falls back to `%c:\...` on the CD letter
only when a file is missing. The installed copy holds everything, movies included (`Data\logo.bik`, `pre_intro.bik`,
`INTRO.bik`).

Left out by `tools\build.py`: SafeDisc's driver and helper (`secdrv.sys`, `drvmgt.dll`, unused by the patched exe),
the patch's `d3dim.dll` / `d3dim700.dll` (wrappers against a VRAM overflow, useless with our renderer), the patch's
registry tool `Setup.exe`, EA's registration (`ereg`), uninstall and autorun files, logs, and the whole `Profiles`
folder (the previous owner's player profile and the patch's backups).

## Modules and imports

`runblack.exe` imports, in this order: WSOCK32, KERNEL32, USER32, GDI32, comdlg32, ADVAPI32, SHELL32, IFC22,
**LHLogR**, **LHaudiodllR**, **LHMultiplayerR**, LHDialogLib (MFC42D / MSVCRTD, debug runtimes shipped with the
game), **DDRAW**, WINMM, wearasr, DSETUP (ordinal 11), IMM32, binkw32, ole32, COMCTL32, DINPUT (DirectInputCreateA
0x700, GUID_SysMouse, non-exclusive foreground).

Windows initialises the DLLs in that order, so LHLogR, LHaudiodllR and LHMultiplayerR run their start-up code before
any `ddraw.dll`: see Registry.

## Registry

All the keys are under `HKCU\Software\Lionhead Studios Ltd` (LHLogR's `LHRegistrySetCurrentKey`: 0 and 1 → HKCU,
2 → HKLM):

| Key | Values |
| --- | --- |
| `Black & White` | `GameDir` (FUN_0078e8c0, `RegistryRetrieveString` after `LHRegistrySetCurrentKey(1)`) |
| `Black & White\BWSetup` | the display: `FullScreen` (default 1), `ScreenW` / `ScreenH` (default 800x600, made even), `ScreenD` (default 16), `VSync`, `DDrawGuid`, `D3DeviceGuid`, `HardwareTnL` (ignored, forced on), `MaxAGP`, `MaxVRAM`, `detailidx`, `ResetDisplay`, `CacheBusyTextures`, `DebugInfo`; the online services `PingServer`, `UseInternetWeatherSystem`, `WeatherSystemServer*` |
| `Black & White\LHVersion\<lib>` | version blocks each Lionhead library writes when it starts |
| `Black & White\LHMultiplayer\Profiles\<name>` | the player profiles (name stored with `_` between letters) |
| `LHLog` | LHLogR's own settings |

FUN_00642d80 reads the display values (`RegistryRetrieveULong` on `...\Black & White\BWSetup`, string at 0x9caff8)
and calls the screen set-up FUN_007ddc40 with them; `FullScreen` = 1 calls FUN_007dd0d0(1) first.

LHLogR reads a value by **enumerating** the key with `RegEnumValueA` (name buffer 0x80) and comparing names; on
`ERROR_MORE_DATA` it retries the same index with a larger data buffer and the same name length. An emulation that
changes `*lpcchValueName` on `ERROR_MORE_DATA` breaks the retry: the game then reads none of its settings.

**The port:** `registry.c` keeps the whole tree in `game\registry.ini` and hooks the Reg* imports of every module of
the game folder (also those loaded later, through LoadLibraryA/ExA hooks). The hooks are installed in our DllMain,
which runs after LHLogR's and the audio / multiplayer DLLs' start-up, and those already wrote their `LHVersion` and
`LHLog` keys into the real registry. `tools\build.py` therefore changes LHLogR.dll's import of `ADVAPI32.dll` into
`ddraw.dll` (same length, the name is followed by zeros; MD5 checked before and after), and `ddraw.def` exports the
six Reg* functions LHLogR uses (plus the others of `registry.c`). LHLogR now depends on our DLL, so Windows starts
ours first. Checked: a run with no Lionhead key in the registry creates none.

`game.c` writes the display values into `BWSetup` at every start, from `BlackAndWhiteRevived.ini`: `FullScreen`,
`ScreenW` / `ScreenH` (0 = the monitor, or 3/4 of it in a window), `ScreenD` = 32, `VSync`, and `GameDir`.

## Display set-up

- The window: class `LIONHEAD`, created by FUN_007dba90 (816x659, style 0x00cf0000); `game.c` captures it through a
  CreateWindowExA hook. FUN_007dd0d0(1) turns it into a popup for full screen.
- FUN_007ddc40 → FUN_007ddcb0: `DirectDrawCreateEx`, `SetCooperativeLevel` 8 (normal) then 0x13 (exclusive, full
  screen, allow reboot), `SetDisplayMode(ScreenW, ScreenH, ScreenD)`, a primary with one back buffer (caps 0x2218), a
  Z buffer and a HAL device. In a window: a primary (caps 0x200), an off-screen 3D target (0x6040) and a clipper.
- Right after, at 0x7ddf18, it locks the primary and divides `pitch * 8` by the bit count of the returned format: a
  Lock that fails gives a division by zero at 0x7ddf34.
- FUN_007dec80 asks the DirectDraw object for **IDirectDraw2** (IID at 0x9a5960) and calls `GetAvailableVidMem` on it
  without checking the result.
- The device's identifier (`GetDeviceIdentifier`, vtable 0x6c) is checked in FUN_007dd160 / 210 / 2a0 for vendor and
  device quirks.

**The port:** the renderer keeps the desktop's mode. `SetDisplayMode` records the size, and full screen becomes a
borderless window over the monitor (`cover_monitor` in `dd7_ddraw.c`, which also shows and activates it: with
Windows' DirectDraw the exclusive mode did that). The picture is scaled to the window keeping its shape
(`[display] stretch=1` fills it). The primary is real memory: `Lock` works and `Unlock` presents it. IDirectDraw2 is
a small interface on the same object (`dd2_*`).

## Textures

- FUN_0087f980 loads texture files that start with "DDS " and a DDSURFACEDESC2; FUN_0087f6d0 creates a system memory
  texture (caps 0x1800) in **DXT1** (or DXT3), locks it and copies `dwLinearSize` bytes (offset 0x10 of the locked
  description) from the file after the 0x80-byte header. A failing CreateSurface left those textures black (rocks
  and stones, for one).
- **The port:** FOURCC DXT1..5 surfaces. Memory is kept as rows of 4x4 blocks, `Lock` / `GetSurfaceDesc` report
  `DDSD_LINEARSIZE`, the GPU copy is a D3D9 DXT texture (every Direct3D 9 card decodes them), `Blt` copies between
  equal DXT surfaces and decompresses DXT into RGB surfaces. `EnumTextureFormats` lists DXT1, DXT3 and DXT5.
- When saving, the game blits an X1R5G5B5 picture into a DXT1 surface and copies parts of DXT1 surfaces (the save's
  thumbnail, probably): not supported yet, logged once, no visible effect found.

## Other findings

- **Sun flare:** FUN_0086bd00 locks the Z buffer (flags 0x811, from 0x86bea2) and reads the D16 value under the sun
  (< 65000 = hidden) to dim the lens flare. Our depth buffer lives on the GPU and cannot be locked; the test is then
  skipped and the flare is never hidden by the land.
- **IDirect3DTexture2:** after creating a video memory texture (FUN_0085deb0, IID at 0x9a5660) the game queries it
  and stores the result; no use of it found, the null result does no harm.
- **Quitting:** the game releases the back buffer it got from `GetAttachedSurface` one time more than it added a
  reference, then the primary. With DirectDraw a flip chain's back buffer dies with its primary; our renderer freed
  it at the extra Release and again with the primary (crash at exit, after the save was written). Fixed: the back
  buffer has an owner and is freed with it.
- **Texts:** an official patch added 12 strings in `Scripts\InfoScriptPatch2.txt` (the start menu "Please choose
  from one of the following options", multiplayer lobby labels) that the Italian edition left in English.
  `tools\build.py` translates them in place, in the file's UTF-16 LE.
- **Windows' renderer** (`renderer=system`): d3dim700.dll imports six internal functions from "ddraw.dll"
  (AcquireDDThreadLock, ReleaseDDThreadLock, DDInternalLock, DDInternalUnlock, D3DParseUnknownCommand,
  CompleteCreateSysmemSurface) and Windows binds them to the ddraw.dll already loaded, ours: `main.c` forwards them
  to the system DLL. On the test PC (Windows 11 26300) the game then runs with a black screen and no sound.
- **Online:** `UseInternetWeatherSystem` = 1 makes the game ask weather.bwgame.com for the real weather; the server
  is gone, the game carries on.

## Testing notes

- `tools\run_test.ps1` focuses the game before sending input (an Alt tap gives our process the right to call
  SetForegroundWindow); without it the keys go to the terminal.
- The game ignores WM_CLOSE: to test quitting, use its menu.
- Coordinates for `CLICK@x,y` at 3440x1440: the start menu's OK at 1580,832.
- The intro movie (`Data\INTRO.bik`, 640x360, 66 s) opens with white and grey clouds with dark spheres: frames
  that look like a negative are the movie itself (checked against frames decoded with ffmpeg).
