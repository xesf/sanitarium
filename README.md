# sanitarium

A reimplementation of the Sanitarium engine (DreamForge, 1998) in C99.
It runs the game from its original data files, on macOS, Windows, Linux
(the Steam Deck), Android, iPhone and iPad. There is also a package for
the PlayStation Vita, not yet tried on a real one.

| ![The tower](docs/screenshots/tower.jpg) | ![The town](docs/screenshots/town.jpg) |
|---|---|
| ![The circus](docs/screenshots/circus.jpg) | ![The laboratory](docs/screenshots/lab.jpg) |

These pictures show the wide view with an [HD pack](#make-your-own-hd-pack).

The repository has no game data and no part of the original program. You
need your own copy of the game, for example the GOG release.

The work is based on our own reverse engineering of `sntrm.exe`, the
Windows release. We rebuild each function from the disassembly, and the C
code names the original address in a comment. We use no code from other
projects (see [Credits](#credits)).

> Status: every routine of the original program is reimplemented, or left
> out for a [stated reason](docs/discarded.txt). An automatic playthrough
> finishes all nine chapters on the GOG release and on the Enhanced
> release in English. Nobody has compared a whole playthrough with the
> original yet. See [docs/roadmap.md](docs/roadmap.md).

## What it does

- **Faithful.** The game plays like the original. We fix the bugs that
  break the original game, and list them in [docs/bugs.md](docs/bugs.md).
- **Gamepad.** You can play the whole game with a gamepad and no
  emulated mouse pointer. The game finds the hotspots near the player,
  and you choose between them with the shoulder buttons. Mouse, keyboard
  and touch also work. See [docs/controls.md](docs/controls.md).
- **Wide view.** Scenes show more of their background, in 16:10 or 16:9.
  You can switch to the original 4:3 view while the game runs. See
  [docs/widescreen.md](docs/widescreen.md).
- **HD.** With an HD pack that you make from your own copy, the game
  shows its art and movies at twice their size.
- **Portable.** Plain C99 with no third party libraries. Each platform
  has a small backend that uses only what comes with the system. See
  [docs/platforms.md](docs/platforms.md).

| The original 4:3 view | The wide view |
|---|---|
| ![The 4:3 view](docs/screenshots/view-classic.png) | ![The wide view](docs/screenshots/view-wide.png) |

![A talk](docs/screenshots/talk.jpg)

### Puzzles in the wide view

The puzzles were drawn for a 640 x 480 screen, so the wide view has
nothing to show at their sides. An optional art pack,
`data/Extension.pak`, fills them:

| Without the art pack | With it |
|---|---|
| ![The lock, with black sides](docs/screenshots/puzzle-lock-original.jpg) | ![The lock, extended](docs/screenshots/puzzle-lock.jpg) |

| Tic-tac-toe | The VCR |
|---|---|
| ![Tic-tac-toe](docs/screenshots/puzzle-tictactoe.jpg) | ![The VCR](docs/screenshots/puzzle-vcr.jpg) |

| The clock | The wheel |
|---|---|
| ![The clock](docs/screenshots/puzzle-clock.jpg) | ![The wheel](docs/screenshots/puzzle-wheel.jpg) |

An image model draws the new sides, on your own computer, and the
original picture in the middle stays as it is. The pack is not included.
To make one, see [docs/widescreen.md](docs/widescreen.md).

## Download

[The releases](https://github.com/xesf/sanitarium/releases) have programs
for macOS, Windows, Linux (the Steam Deck), Android, iPhone and iPad, and
PlayStation Vita. Each has a README with the steps for that system, except
Android: see [docs/platforms.md](docs/platforms.md).
[CHANGELOG.md](CHANGELOG.md) lists what changed.

The iPhone, iPad and Vita versions have run only in a simulator and an
emulator, not yet on a real device.

The programs contain no game data. Continue with
[Add the game data](#add-the-game-data).

## Build

**macOS.** You need the Xcode command line tools. `make` writes the
`sanitarium` program to the repository's folder. `make app` makes
`build/macos/Sanitarium.app`.

```sh
make
```

**Windows 7 and later.** You need mingw-w64, on any system (on macOS,
`brew install mingw-w64`). The program is one file.

```sh
make windows      # build/windows/sanitarium.exe (64 bit)
make windows32    # build/windows/sanitarium-x86.exe
```

The program starts on Windows, but the game has been played only under
Wine so far.

**Linux, the Steam Deck, Android, iPhone, iPad and PlayStation Vita.** See
[docs/platforms.md](docs/platforms.md).

If `data/` holds the game, the Windows and Android builds cut their icon
from the game's art. Before you give a build to someone else, use our own
icon: `WINDOWS_ICON=default make windows`, or
`ANDROID_ICON=default make android`.

## Add the game data

Copy the game's files into `data/`:

```
data/RES.000 ... RES.018, RES.104, RES.204, RES.304
data/SCN.005 ... SCN.017
data/SNTRM.DAT
data/vids.cap
data/Music/MUS.005 ...
data/Vids/*.smk
```

The engine finds file names in upper or lower case.

You can also use the folder where a release is installed, with no copy.
The engine finds the files inside it and tells which release it is:

```sh
./sanitarium --data="$HOME/Games/Sanitarium GOG"
SANITARIUM_DATA_DIR="/path/to/Sanitarium Enhanced" ./sanitarium
```

| Release | Its files | What plays |
|---|---|---|
| CD, GOG | `Data/` | everything |
| Enhanced | `Sanitarium_Data/StreamingAssets/data/en/` | everything; the sound comes from the Unity files, so use the whole install folder |
| Legacy | `Data/EN/` | not tested: our copy is damaged; its movies (Ogg Theora) are skipped |

For Enhanced in German or French, give `--language=de` or
`--language=fr`, or set `Language=de` under `[Port]` in `config.ini`. See
[docs/releases.md](docs/releases.md).

## Play

```sh
./sanitarium
```

| Action | Keyboard | Mouse | Gamepad |
|---|---|---|---|
| Walk | arrows | right button, held | left stick, d-pad |
| Use the focused hotspot, or what is under the pointer | E, Return, Space | left click | A |
| Next or previous hotspot | R or Q, Tab | | R1 or L1 |
| Inventory | I | left click on Max | Y |
| Put away, back | Backspace, Escape | right click | B |
| Switch the view: 4:3, wide, wide in HD | F2 | | Select |
| Full screen | F11, Alt+Return, Cmd+Ctrl+F | | |
| Screenshot | F12 | | |
| Menu | Escape | | Start |
| Quick save or quick load | F5 or F9 | | |

The whole list is in [docs/controls.md](docs/controls.md).

Saves and settings are in the save folder:

| System | Save folder |
|---|---|
| macOS | `~/Library/Application Support/Sanitarium` |
| Windows | `%APPDATA%\Sanitarium` |
| Linux | `~/.local/share/Sanitarium` |
| PlayStation Vita | `ux0:data/sanitarium/saves` |

To use another folder, set `SANITARIUM_SAVE_DIR`. Saves use the original
game's format. Settings are in `config.ini`, and the command line
overrides them.

## Make your own HD pack

![Without the HD pack, and with it](docs/screenshots/hd-compare.png)

*Left: the original pixels at twice their size. Right: the HD pack.*

The HD pack is not included, because it is made from the game's art. You
make it on your own computer, from your own copy of the game. The tools
send nothing over the network. Do not share the pack or its cache.

You need:

- The CD or GOG release, copied into `data/`. The pack's palettes were
  chosen for this release.
- Python 3.
- A GPU: an Apple one, or an NVIDIA one with CUDA. The tools also run on
  the processor, but much more slowly. We have tested Apple GPUs and the
  processor, not NVIDIA.
- Free disk space: 5 GB for the graphics, and 7 GB more for the movies.

### The graphics

1. Install the Python packages in an environment of their own:

   ```sh
   python3 -m venv .venv-outpaint
   .venv-outpaint/bin/pip install torch spandrel opencv-python pillow numpy
   ```

   On Windows, the programs are in `.venv-outpaint\Scripts\`. For an
   NVIDIA GPU, install the `torch` build that <https://pytorch.org>
   gives for your version of CUDA.

2. Download the model, Real-ESRGAN x4plus (64 MB):

   ```sh
   mkdir -p backup/models
   curl -L -o backup/models/RealESRGAN_x4plus.pth \
     https://github.com/xinntao/Real-ESRGAN/releases/download/v0.1.0/RealESRGAN_x4plus.pth
   ```

3. Make the pack:

   ```sh
   PY=.venv-outpaint/bin/python
   $PY tools/hd_pack.py inventory    # lists the graphics and their palettes
   $PY tools/hd_pack.py run          # upscales them
   $PY tools/hd_pack.py build        # writes data/HD.pak
   $PY tools/hd_pack.py check        # reads the pack back
   ```

   `check` ends with `0 problems`.

The `run` step takes about 50 minutes on an Apple M5 Pro. You can stop
it: the next `run` continues where it stopped. To choose the hardware
yourself, add `--device cuda`, `--device mps` or `--device cpu`. On the
processor of the same computer, a small sample suggests about 18 hours.

To see the result before you upscale everything, make a pack with only
the first scene's background, in a separate folder:

```sh
$PY tools/hd_pack.py inventory --cache build/hd-try
$PY tools/hd_pack.py run --cache build/hd-try --only 80050000
$PY tools/hd_pack.py build --cache build/hd-try --out build/try.pak
SANITARIUM_HD=build/try.pak ./sanitarium --scene=5 --hd
```

### The movies

The movie tool exports the frames with the game, so build the game first.
It needs the same Python packages and model.

```sh
$PY tools/hd_movies.py run      # all 40 movies; --movies 1,3 for some
$PY tools/hd_movies.py build    # writes data/HDMovies/
$PY tools/hd_movies.py check
```

All 40 movies take about 4.6 hours on an Apple M5 Pro. A movie with no HD
file plays from the original.

### Use the pack

The game turns HD on by itself when it finds `data/HD.pak`. F2 or Select
switches between the views, and "HD Art" in the menu's settings turns HD
on or off. `--hd` and `--no-hd` do the same from the command line.

[docs/hd.md](docs/hd.md) describes the file formats, how each frame is
made, and why we chose this model.

## Debug tools

Start the game with `--debug`, then press F1, or hold Select and press
Start.

| The debug menu | Areas, actors and hotspots |
|---|---|
| ![The debug menu](docs/screenshots/debug-menu.png) | ![The overlays](docs/screenshots/debug-overlays.png) |

From the menu you can go to any scene, set a game flag, run a script,
play a movie or a talk, step one frame at a time, and trace the scripts.
The overlays show where you can walk (green), what you can use (yellow),
and the actors.

![The walkthrough checklist](docs/screenshots/debug-walkthrough.png)

F3 opens the walkthrough checklist, which marks each step of a chapter
as you complete it. "Autoplay this chapter" plays the chapter by itself
and writes a log. See [docs/walkthrough.md](docs/walkthrough.md).

These options help with development:

```sh
./sanitarium --scene=6                    # go straight into a scene
./sanitarium --scene=6 --aspect=16:9      # 16:9 output (the default is 16:10)
./sanitarium --scene=6 --shot=out.ppm     # write one frame to a file, with no window
./sanitarium --debug --overlay=areas,actors,hotspots,fps
./sanitarium --debug --walkthrough=1 --shot=out.ppm --mute   # play chapter 1 with no window
SAN_DEBUG=1 ./sanitarium                  # print what the engine loads
make shots                                # every scene and menu screen, in build/shots
```

With `--debug`, WASD or the right stick moves the camera, and Page Up and
Page Down change the scene.

## Documentation

| Document | Contents |
|---|---|
| [controls.md](docs/controls.md) | every control, and how the hotspot focus works |
| [platforms.md](docs/platforms.md) | building and installing on each system |
| [releases.md](docs/releases.md) | the CD, GOG, Legacy and Enhanced releases |
| [widescreen.md](docs/widescreen.md) | the wide view, and the art for the sides of fixed screens |
| [hd.md](docs/hd.md), [hd-engine.md](docs/hd-engine.md) | the HD pack, and how the engine draws it |
| [bugs.md](docs/bugs.md) | the original game's bugs |
| [progress.md](docs/progress.md), [roadmap.md](docs/roadmap.md) | what is done, and what is left |
| [NOTES.md](NOTES.md) | what we learned about the program and its files |

## License

GPL version 3 or later. See [LICENSE](LICENSE). The license covers our
code and documents. The game, its art and its text belong to their
owners; the screenshots are here only to show the program.

## Credits

- Sanitarium by DreamForge Intertainment, published by ASC Games (1998).
- The ScummVM team's Asylum engine is a separate implementation of the
  same game. We do not use its code. Where its authors found and fixed a
  bug of the original game, we credit them in the code next to our own
  fix.
- Real-ESRGAN by Xintao Wang and others makes the HD pack's images. It is
  not part of this repository.
