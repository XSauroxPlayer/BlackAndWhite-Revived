# Black & White Revived

*[Leggi in italiano](README.it.md)*

[![Support me on Ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/xsauroxplayer)

![The intro at sunset, 21:9 at 3440x1440](docs/screenshot.png)

**Black & White** (Lionhead Studios, 2001), the god game, running on Windows 10 and 11 at the resolution of your
monitor, in widescreen too. This is the Italian edition, version 1.3 with the unofficial patch 1.42.

The game was made for DirectDraw and Direct3D 7. This project gives it a new `ddraw.dll`: DirectDraw and Direct3D 7
written on top of Direct3D 9, so the game draws at any size with today's graphics cards. The game's exe is unchanged
on disk; Windows loads the DLL with it, so you start the game as always.

## Play

1. Download `BlackAndWhite-Revived.zip` from the [Releases](../../releases) page and unzip it.
2. Run `Black and White\runblack.exe`.

You don't need to install anything, no CD and no administrator rights. The game runs in a borderless full-screen
window at your monitor's resolution, without changing the screen mode. Profiles, saves and settings stay in the game
folder; nothing is written to the Windows registry.

## What it fixes

- **Graphics.** The new `ddraw.dll` implements what the game uses from DirectDraw 7 and Direct3D 7, compressed (DXT)
  textures included, and draws it with Direct3D 9.
- **Resolution and widescreen.** The game draws its 3D at the monitor's size, 3440x1440 on an ultrawide monitor.
  Menus and texts keep their size in pixels, so on a large monitor they are small.
- **Full screen.** A borderless window over the monitor, without changing the screen mode.
- **Registry.** The game keeps its settings and player profiles in the Windows registry; the port keeps them in
  `registry.ini` in the game folder. The display settings come from `BlackAndWhiteRevived.ini`, so the game's
  `Setup.exe` is not needed.
- **No installer.** The game folder is built from an installed copy, without the copy protection's driver
  (`secdrv.sys`), which Windows 10/11 refuses to load.
- **Texts.** The start menu and a few multiplayer labels, added by a patch, were in English: they are translated.
- **A crash when quitting**, which the port's renderer itself caused, is gone.

Multiplayer and the online services (the real weather, the creature upload) need Lionhead's servers, which are gone.

## Settings

`BlackAndWhiteRevived.ini`, next to the game (open it with Notepad):

| Section | Key | Values (default first) | Effect |
| --- | --- | --- | --- |
| `[display]` | `mode` | `fullscreen`, `window` | fullscreen is a borderless window over the monitor |
| `[display]` | `width`, `height` | `0`, *pixels* | size the game draws at; 0 = the monitor (in a window: 3/4 of it) |
| `[display]` | `vsync` | `1`, `0` | wait for the monitor's refresh |
| `[display]` | `stretch` | `0`, `1` | 1 = fill the screen instead of keeping the picture's shape |
| `[display]` | `renderer` | `d3d9`, `system` | the port's renderer, or Windows' own Direct3D 7 (for comparison; on Windows 11 it may show only black) |
| `[port]` | `log` | `1`, `0`, `2` | `BlackAndWhiteRevived.log`: 0 none, 1 start-up and problems, 2 everything |

The game's own options (detail, sound, controls) are in its Options menu.

## Building

Needs Python 3 (with `pefile`; `capstone` for `tools\disasm.py` only), 7-Zip and Visual Studio 2022 with C++. The game
is not in this repository: `tools\build.py` takes a ZIP of an installed Black & White (its `runblack.exe` must be
the 1.42-patched one, MD5 `44dcf02750625f0775126dca687c4a1d`) or the installed folder itself, and by default looks
for `black-and-white.zip` in the project folder.

```
powershell -ExecutionPolicy Bypass -File tools/make_dist.ps1 -Src "path\to\black-and-white.zip"
```

It runs `build.bat` (the DLL) and `tools\build.py` (the game folder: the files the game needs, LHLogR.dll's registry
import pointed at our DLL, the patch's texts translated), then writes `dist\Black and White\` and
`dist\BlackAndWhite-Revived.zip`. For development, `python tools\build.py` makes `game\` and `build.bat` puts the DLL
in it.

| Path | Contents |
| --- | --- |
| `wrapper\src\` | the `ddraw.dll` sources (C): `dd7_ddraw.c` / `dd7_device.c` DirectDraw and Direct3D 7, `gpu9.c` Direct3D 9, `registry.c` the registry in an ini, `game.c` the game's settings and window |
| `wrapper\BlackAndWhiteRevived.ini` | the default settings |
| `tools\` | `build.py`, `make_dist.ps1`, `run_test.ps1` (automated test runs), `disasm.py`, `ghidra\` export script |
| `NOTES.md` | how the game and the port work, and the findings behind each fix |

## Testing

`tools\run_test.ps1` starts the game, sends keys and mouse clicks at given seconds, saves screenshots and the
renderer's frames, closes it and prints what happened. By default a run stays in the background, so the computer remains usable: the game's window is never activated and
stays behind the others, the game is silent and does not move the pointer, dialog boxes are accepted, and keys go
to the window as messages. `-Foreground` runs the game as a player gets it, with real input (don't use the computer
meanwhile); screenshots (`-Shots`) and mouse clicks need it.
To the main menu, in the background:

```
powershell -File tools/run_test.ps1 -Seconds 45 -Frames 5
```

From the start, past the profile, into the in-engine intro (in the foreground, 3440x1440 monitor):

```
powershell -File tools/run_test.ps1 -Foreground -Seconds 100 -Frames 8 -Keys "10:ENTER 28:CLICK@1580,832"
```

Environment variables read by `ddraw.dll`:

| Variable | Effect |
| --- | --- |
| `BWR_TEST_BACKGROUND=1` | the background test mode above (`wrapper\src\background.c`) |
| `BWR_LOG_LEVEL=n` | log level, overrides `[port] log` |
| `BWR_FRAMES=s`, `BWR_FRAMES_DIR=folder` | save the picture the game shows every s seconds as BMP |

## License

The code in this repository is under the [MIT License](LICENSE). Black & White and its data belong to their rights
holders.

## Support

This project is free. If it is useful to you, you can [buy me a coffee on Ko-fi](https://ko-fi.com/xsauroxplayer).
