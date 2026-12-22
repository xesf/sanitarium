# sanitarium

A reimplementation of the Sanitarium engine (DreamForge, 1998) in C99.
It runs the game from its original data files.

The work is based on our own reverse engineering of `sntrm.exe`, the
Windows release. Each function is rebuilt from the disassembly, and the C
code names the original address in a comment. No code from other projects
is used (see [Credits](#credits)).

The repository has no game data and no part of the original program. You
need your own copy of the game, for example the GOG release.

> Status: the game starts as the original does (the logo, the menu, a
> new game or a saved one) and its thirteen chapters run, with the
> keyboard, mouse or a gamepad. It has not been played through from
> start to end yet. See [docs/roadmap.md](docs/roadmap.md).

## Goals

- **Faithful.** It plays like the original, including the original bugs
  that matter to the game, and fixes the ones that break it.
- **Modern controls.** You can play the whole game with a gamepad and no
  emulated mouse pointer. The game finds the hotspots near the player, and
  you choose between them with the shoulder buttons. Mouse, keyboard and
  touch also work. See [docs/controls.md](docs/controls.md).
- **Widescreen.** The game starts wide (16:10, or 16:9), and you can switch
  to the original 4:3 picture, with black bars, while the game runs. Scrolling scenes show more of their background.
  Fixed 640 x 480 screens get extension art on the sides, which is
  shipped separately from the game data. See
  [docs/widescreen.md](docs/widescreen.md).
- **HD.** With an HD pack that you make from your own copy of the game,
  the game shows at twice its size in true colour. Without it, the
  game is as before. See [docs/hd-engine.md](docs/hd-engine.md).
- **Portable.** Plain C99 with no third party libraries. Each platform
  has a small backend that uses only what comes with the system. See
  [docs/platforms.md](docs/platforms.md).

## Build on macOS

You need the Xcode command line tools.

```sh
make
```

The build writes the `sanitarium` executable to the repository root.

## Build for Windows

You need mingw-w64, on any system (on macOS, `brew install mingw-w64`).

```sh
make windows      # build/windows/sanitarium.exe (64 bit)
make windows32    # build/windows/sanitarium-x86.exe
```

The program is one file and needs Windows 7 or later. It finds the GOG
release where its installer put it. You can also put the program in the
game's folder, or next to a `data` folder. See
[docs/platforms.md](docs/platforms.md) for Windows, Linux (the Steam
Deck) and Android.

## Add the game data

Copy the game's files into `data/`:

```
data/RES.000 ... RES.018, RES.104, RES.204, RES.304
data/SCN.005 ... SCN.017
data/SNTRM.DAT
data/Music/MUS.005 ...
data/Vids/*.smk
```

The engine finds file names in upper or lower case. To use another
folder, give `--data=<folder>` or set `SANITARIUM_DATA_DIR`.

You can also point it at the folder where a release is installed, with
no copy. The engine finds the files inside it and tells the release
from them:

```sh
SANITARIUM_DATA_DIR="$HOME/Games/Sanitarium GOG" ./sanitarium   # finds Data/
./sanitarium --data="/path/to/Sanitarium Enhanced"              # finds Sanitarium_Data/StreamingAssets/data/en/
```

| Release | Its files | Movies |
|---|---|---|
| CD, GOG | `Data/` | Smacker: play |
| Legacy | `Data/EN/` | Ogg Theora: skipped for now |
| Enhanced | `Sanitarium_Data/StreamingAssets/data/en/` | WebM (VP8): play, with sound (Vorbis, from the Unity assets) |

For Enhanced in German or French, set `Language=de` (or `fr`) under
`[Port]` in `config.ini`, or give `--language=de`. The HD pack, the
extension pack and `HDMovies/` go in the folder you point at, or next
to the game's files. `SAN_DEBUG=1` prints the release that was found.
See [docs/releases.md](docs/releases.md).

## Run

```sh
./sanitarium                 # the game: the logo, then the menu (or a new game)
./sanitarium --scene=6       # straight into a scene, for development
./sanitarium --scene=6 --aspect=16:9   # 16:9 output (default 16:10)
./sanitarium --scene=6 --letterbox     # start in the original 4:3 view
./sanitarium --scene=17 --shot=out.ppm   # one frame to a file, no window
make shots                   # every scene and menu screen, 4:3 view, 16:10 and 16:9, in build/shots
```

Controls (the whole list is in `docs/controls.md`):

| Action | Keyboard | Mouse | Gamepad |
|---|---|---|---|
| Walk Max | arrows | right button, held | left stick, d-pad |
| Use the focused hotspot / what is under the pointer | E, Return, Space | left click | A |
| Next / previous hotspot | R / Q, Tab | | R1 / L1 |
| Inventory | I | left click on Max | Y |
| Put away, back | Backspace, Escape | right click | B |
| View: 4:3, wide, wide in HD | F2 | | Select |
| Full screen | F11, Alt+Return, Cmd+Ctrl+F | | |
| Screenshot | F12 | | |
| Debug menu (with `--debug`) | F1 | | Select + Start |
| Menu | Escape | | Start |
| Quick save / quick load | F5 / F9 | | |

`--debug` also gives the free camera (WASD, right stick) and Page Up /
Page Down for the previous and next scene.

`SAN_DEBUG=1` prints what the engine loads.

### Saves and settings

Saves and settings live in the save folder: `~/Library/Application
Support/Sanitarium` on macOS, `%APPDATA%\Sanitarium` on Windows, or `SANITARIUM_SAVE_DIR` when it is set. Saves
are `SAVES/SAVE00.SAV` .. `SAVE25.SAV`, in the original game's format
(slot 25 is the quick save). Settings are in `config.ini`, which the
command line overrides.

Until the game's menu exists, the debug menu (`--debug`, F1) saves and
loads. `--load=<slot>` starts from a save.

## License

GPL version 3 or later. See [LICENSE](LICENSE).

## Credits

- Sanitarium by DreamForge Intertainment, published by ASC Games (1998).
- The ScummVM team's Asylum engine is a separate implementation of the
  same game. We do not use its code. Where its authors found and fixed a
  bug of the original game, we credit them in the code next to our own
  fix.
