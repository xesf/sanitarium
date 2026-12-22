# Platforms

The engine is plain C99 and uses only the C library. Each platform has a
backend in `src/platforms/` that implements `src/platform.h` with the
libraries that come with that system. There is no SDL and no third party
code.

A backend provides:

- a window or screen that shows an 8 bit frame with a 256 colour palette,
  keeping its shape (4:3, 16:10, 16:9);
- the display's size, where the output should follow its shape (a
  handheld's or phone's screen; 0 x 0 on desktops);
- events: keys, typed text, mouse, touch, focus;
- the state of up to four gamepads, polled each frame;
- a millisecond clock;
- audio output: one stream of 16 bit stereo samples that the engine
  mixes itself;
- the data folder and the save folder;
- an error message box.

Smacker video, the WAV decoding and the mixing are done in the engine, so
a backend does not have to decode anything.

| Platform | Backend | System libraries | Status |
|---|---|---|---|
| macOS | `macos.m`, `apple.m` | AppKit, CoreGraphics, GameController, AudioToolbox | runs the game |
| Linux, Steam Deck | `linux.c`, `linux_pads.c` | X11 with XShm, ALSA, evdev for pads | runs the game (see below) |
| Windows 7 and later | `windows.c`, `windows_sound.c`, `windows_files.c` | Win32, GDI, XInput, WASAPI or waveOut | runs the game under Wine; not yet tried on Windows (see below) |
| iOS, iPadOS 15 and later | `ios.m`, `apple.m` | UIKit, Metal, GameController, AVFoundation, AudioToolbox | runs the game in the simulator; not yet tried on a device (see below) |
| Android | `android.c` | NativeActivity, AInput, ANativeWindow, AAudio | runs the game (see below) |
| PlayStation Vita, PS TV | `vita.c`, `vita_core.c` | SceDisplay, SceCtrl, SceTouch, SceAudio, newlib | plays in the Vita3K emulator; not yet tried on a real Vita (see below) |
| Web | `web.c` | Emscripten with the browser's Canvas, Gamepad and Web Audio | planned |

The order follows [aitd](../../aitd), which has the same structure.

## Adding a platform

1. Write `src/platforms/<name>.c` (or `.m`). Start from `macos.m` and keep
   its sections: state, keys, view, events, gamepads, time, files.
2. `files.c` holds what every host shares: the data folders, paths
   without regard to case, the save folder. POSIX systems add `posix.c`
   and then only provide `backend_data_dir_candidates` and
   `backend_user_data_dir` (`src/platforms/backend.h`). A system that
   does not scale the frame itself can use `scale.c`.
3. Add a target to the `Makefile`. It builds `$(ENGINE_SRC)` from
   `sources.mk` together with the backend.
4. Check the frame against `--shot` output from macOS: the same scene,
   aspect and camera must give the same pixels.

## Packages and releases

`sh platforms/dist.sh [macos] [linux] [windows] [android] [ios] [vita]`
builds the packages into `dist/`, always with our own icon.
`.github/workflows/build.yml` runs it on GitHub for each push. To publish
a release:

1. Set the version in `VERSION`.
2. In `CHANGELOG.md`, move what is under "Unreleased" to a section with
   the version and the date, and add its link at the end.
3. Run the checks that need the game: `make shots`, and
   `--walkthrough=1` to `9`.
4. Commit and push. Wait until the build passes.
5. Tag and push the tag: `git tag v0.1.0 && git push origin v0.1.0`.

The tag's build makes the GitHub release, with the packages, their
SHA-256 sums and the changelog's section.

Android installs a release over an earlier one only when the same key
signed both. For that, put a keystore in the repository's secrets
(`ANDROID_KEYSTORE_BASE64`, `ANDROID_KEYSTORE_PASS`,
`ANDROID_KEY_ALIAS`). Without them each build has a new key.

On macOS, the app looks for the game's data inside the app, next to it,
and in `~/Library/Application Support/Sanitarium/data`.

## Linux and the Steam Deck

`src/platforms/linux.c` (X11, ALSA, the program's `main`) and
`src/platforms/linux_pads.c` (evdev), with `platforms/linux/` (the
Dockerfile, `build.sh`, the launcher `sanitarium.sh`). An x86_64 program
linked against the system's glibc, libX11, libXext and libasound.

- Video: an X11 window. The 8 bit frame goes through the palette into an
  image the window's size, scaled by area (`scale.c`: each window pixel
  is the average of what it covers) keeping its shape, with black bars,
  in shared memory (XShm) when the X server allows it, else
  with XPutImage. `platform_display_size` is the X screen's size, so the
  Deck's 1280 x 800 gives the 16:10 view; F2 (or Select) still switches
  to the 4:3 view with bars.
- Full screen (`_NET_WM_STATE_FULLSCREEN`) from the start when the screen
  is 1280 x 800 or `SteamDeck` is set (Steam sets it on the Deck), or
  with `--fullscreen`; `--window` keeps a window. F11 and Alt+Return
  switch. In Game Mode gamescope shows the window full screen anyway.
- Input: the keys as on macOS (XLookupKeysym), the mouse and wheel, the
  window's close button. Gamepads from `/dev/input/event*`: every device
  with absolute axes and the south button, up to four, looked for again
  every 2 s (plugging in, Steam starting its virtual pad). The X-box
  layout as on macOS and Android: A B X Y, LB RB, the triggers (`ABS_Z`,
  `ABS_RZ`, pressed past half), the sticks, the d-pad as a hat, Back is
  Select, Start. Pads count only while the window has the keyboard. The
  stick dead zone is the engine's (`input.c`).
- Sound: ALSA's `default` device (PipeWire's ALSA plugin on SteamOS),
  16 bit stereo at the mixer's rate, written from a thread in buffers of
  1024 frames. Without a device the game runs silent.
- Files: the game data in `data/` next to the program (or the folder in
  `SANITARIUM_DATA_DIR`, or `--data=`: a copy of the files or a
  release's install folder, see `releases.md`); saves and settings in
  `$XDG_DATA_HOME/Sanitarium`, else `~/.local/share/Sanitarium`.

### Building

Any host with Docker (also an arm64 Mac: the container runs as
linux/amd64) builds it in Debian 12, whose glibc 2.36 is older than
SteamOS 3's:

```sh
make linux          # build/linux/sanitarium
```

The first run builds the image `sanitarium-linux` from
`platforms/linux/Dockerfile`. Only the sources go into the container,
read-only. On a Linux machine with gcc and the headers (`libx11-dev
libxext-dev libasound2-dev`), plain `make` builds `./sanitarium`.

### On the Steam Deck

1. Turn on SSH, once: in Desktop Mode open Konsole, set a password for
   the `deck` user with `passwd`, then run
   `sudo systemctl enable --now sshd`.
2. Give the Deck a host name in `~/.ssh/config` on your computer, for
   example:

   ```
   Host xesfdeck
       HostName xesfdeck      # or the Deck's IP address
       User deck
   ```

   `ssh-copy-id xesfdeck` saves typing the password each time.
3. Copy the program and its launcher to `~/Games/sanitarium/`, and the
   first time the game data too (`data/`, about 2.1 GB with
   `Extension.pak`):

   ```sh
   make deck-install DECK=xesfdeck DATA=1    # later: without DATA=1
   ```

4. For Game Mode, in Desktop Mode open Steam, choose *Games > Add a
   Non-Steam Game to My Library*, *Browse*, and pick
   `/home/deck/Games/sanitarium/sanitarium.sh` (show all file types).
5. In Game Mode, in the game's controller settings, choose the
   *Gamepad* layout (not *Keyboard (WASD) and Mouse*), so Steam Input
   shows the game an X-box pad.

The launcher starts the game from its folder and writes its output to
`~/Games/sanitarium/sanitarium.log`. The game starts in the 16:10 view,
full screen. In Desktop Mode it can also run from Konsole or the file
manager.

## Windows

`src/platforms/windows.c` (the window, input, the program's `main`),
`windows_sound.c`, `windows_files.c` and `windows_compat.h`, with
`platforms/windows/` (the resources: icon, manifest, version). For
Windows 7 and later.

- Video: the frame is scaled by area (`scale.c`, as on Linux) into a
  32 bit DIB the window's size, with black bars, and copied with BitBlt.
  The manifest asks for per-monitor DPI awareness, so the system does not
  stretch the window; it starts at twice the game's size, more on a dense
  screen, when that fits.
- Full screen: a borderless window over the monitor that the window is
  on. F11 and Alt+Return switch; `--fullscreen` starts so and `--window`
  does not.
- Input: keys by the keyboard's layout, typed text for the saves' names,
  the mouse and wheel, and touch (`WM_POINTER`, Windows 8 and later; on
  Windows 7 the system turns a tap into a click).
- Gamepads: up to four, through XInput, loaded when the program runs
  (`xinput1_4.dll`, else `1_3`, else `9_1_0`); without it the game runs
  without gamepads. They count only while the window has the focus.
  PlayStation, Switch and other pads that do not speak XInput need Steam
  Input: add the game to Steam as a non-Steam game and choose the
  *Gamepad* layout.
- Sound: WASAPI in shared mode, else waveOut (`SANITARIUM_AUDIO=waveout`
  asks for it, `none` for no sound). The sound follows the system's
  default device. Without a device, or with one that stops, the game
  goes on in silence by the clock and tries again every 3 s.
- Files: paths are UTF-8 inside the engine. `windows_compat.h`, which the
  Makefile includes before every file of this build, sends `fopen`,
  `getenv`, `mkdir`, `remove` and `setenv` to `windows_files.c`, which
  calls the system's wide versions; the engine's code has no sign of it.
  A path may have up to 260 characters, the system's limit.
- The game's data is looked for in the program's folder, `data\` in it,
  the GOG release's folder (`path` under
  `HKLM\SOFTWARE\WOW6432Node\GOG.com\Games\1207658811`),
  `C:\GOG Games\Sanitarium`, and `GOG.com\Sanitarium` and
  `GOG Galaxy\Games\Sanitarium` in Program Files (x86); then in `data\`
  and the current folder. `--data=` and `SANITARIUM_DATA_DIR` come before
  all of them.
- Saves and settings are in `%APPDATA%\Sanitarium`, or in
  `SANITARIUM_SAVE_DIR`.
- The program opens no console. Started from one, it writes its messages
  there; the prompt does not wait for it (`start /wait sanitarium.exe
  ...` does). Output sent to a file or a pipe works as usual.

### Building for Windows

```sh
brew install mingw-w64      # macOS; Debian: apt install gcc-mingw-w64
make windows                # build/windows/sanitarium.exe, x86_64
make windows32              # build/windows/sanitarium-x86.exe, i686
```

Each is one file that uses only DLLs that Windows 7 has. The C library is
`msvcrt.dll`: some builds of mingw-w64 use the newer UCRT by default,
which Windows 7 lacks, and the Makefile asks for the older one.

The icon is ours (`platforms/windows/sanitarium.ico`, drawn by
`python3 tools/windows_icon.py default`). When `data/` holds the game, it
is cut from the game's art instead, into `build/` only: a program to give
to others is built with `WINDOWS_ICON=default`.

### Checked

There was no Windows machine: all of this ran under Wine 11 (macOS) and
Wine 8 (Debian, in a virtual X screen).

- The 78 frames of `make shots`, 64 and 32 bit, are the same bytes as on
  macOS; so are five frames with `--hd`, frames of Enhanced, the 883
  frames of its first movie, and an HD pack padded past 2 GB. The nine
  walkthroughs pass.
- In a window: keys, a click, a walk, typing and saving a name with an
  accent, full screen both ways, resizing, closing, the error box, a
  movie. Gamepads with a stand-in `xinput1_4.dll`, and with no XInput.
- Sound: both ways out, a new default device, and a sound server that
  stops and comes back.
- A present of 1536 x 960 into 1920 x 1080: 7.6 ms (64 bit) and 11.2 ms
  (32 bit) on an Apple M5 Pro, which translates the x86 code. The world's
  frame is 55 ms.
- Not checked: Windows itself, real gamepads and sound cards, touch,
  monitors of different densities, several monitors.

## Android

`src/platforms/android.c` with `platforms/android/` (manifest, CMake
list, `build.sh`, the launcher icon, see below). A NativeActivity with no Java code,
built with the SDK's NDK, aapt2 and apksigner, without Gradle; Android
8.0 (API 26) or later.

- Video: the 8 bit frame expanded to 32 bit and scaled, keeping its
  shape, into the window's buffer. The output follows the screen: on a
  4:3 screen (1280 x 960 handhelds) the 4:3 view fills it, and the wide
  view (the toggle) is letterboxed; a wider screen gets 16:10 or 16:9.
- Input: a gamepad, or a handheld's built-in controls, is pad 0 (buttons,
  d-pad or hat, both sticks, triggers); the touch screen gives touches
  (one finger clicks, a second finger makes it a right click); a
  keyboard's keys, and Back is Escape (Cancel, the menu, Skip).
- Sound: one stereo AAudio stream at the mixer's rate, paused while the
  app is in the background.
- Files: the game data in the app's folder on shared storage,
  `Android/data/io.github.xesf.sanitarium/files/` (the files of the
  game's folder, as in `data/`: RES.*, SCN.*, Vids/, Music/, SNTRM.DAT,
  vids.cap; about 2.1 GB for GOG). The same folder on an SD card,
  `/storage/<card>/Android/data/io.github.xesf.sanitarium/files/`, is
  looked at first: with the HD pack and movies the game needs about
  5.8 GB. Saves and settings in the app's private folder
  (`files/Sanitarium/`).
- The screen stays on, landscape only, full screen.

Build, install and copy the data, with the device connected and USB
debugging on (the Android SDK with an NDK, build-tools, a platform and
CMake, and a JDK; set `ANDROID_HOME` if the SDK is not in
`~/Library/Android/sdk`):

```sh
ABIS=arm64-v8a make android      # build/android/sanitarium.apk; all ABIs without ABIS
make android-install
make android-data                # data/ to the device (2.1 GB: a few minutes)
```

To an SD card: Android 11 and later keep adb out of `Android/data/` on
removable storage, so the files go in as the app itself, which needs a
debuggable APK:

```sh
ANDROID_DEBUGGABLE=1 ABIS=arm64-v8a make android-install
sh platforms/android/push_card.sh data        # the first card; or: data <card>
```

`push_card.sh` skips files that are already there at the right size.

With more than one device, name one with `ADB_SERIAL=<serial>`. Without
a release key (see the top of `build.sh`) the APK is signed with a debug
key made in `build/android/`.

### The launcher icon

`platforms/android/res/` holds an adaptive icon (background and
foreground layers, 108 dp) with the older single icons (`ic_launcher`,
`ic_launcher_round`, 48 dp) for every density, all written by
`tools/android_icon.py` (standard library only):

- **Default** (committed): `python3 tools/android_icon.py default`. An
  original design drawn from shapes: a dark head wrapped in bandages,
  one amber eye glowing through the gap, a red crack, cell bars on a
  sepia glow behind. It holds no art of the game.
- **From your game data**, the default when `data/` holds the game
  (never committed): the face round the glowing
  eyes on the main menu's background (RES.001 entry 0x00, frame 1, with
  the palette 0x11; the crop is 150 x 150 round (312, 232), clear of the
  menu's icons). It is written to `build/android/res-icon/` and goes
  only into the APK:

  ```sh
  ABIS=arm64-v8a make android-install
  ```

  `ANDROID_ICON_DATA=<folder>` reads another data folder, and
  `ANDROID_ICON=default` keeps the drawn icon even with data there.

A launcher may keep the icon it cached for the same version code until it
restarts (the AYA launcher does). The version code ends in the commit
count (MAJOR*10000 + MINOR*100 + PATCH, times 100000, plus the count), so
each new build is newer and the launcher shows the new icon.

## iPhone and iPad

`src/platforms/ios.m`, with `apple.m` (the gamepads and the sound, shared
with macOS), `scale.c` for the picture's place, and `platforms/ios/`
(Info.plist, the icons). iOS and iPadOS 15 or later, landscape only, with
no storyboard and no Xcode project.

- Threads: UIKit has the main thread and the engine a thread of its own,
  started when the game's files are there. While the app is not active,
  that thread waits in its next platform call: no work, nothing sent to
  the GPU, no sound, and the game's clock stands still. A save or a load
  under way finishes first; the app asks the system for the time.
- Video: a Metal layer. The 8 bit frame goes through the palette into a
  texture, the HD frame as it is, and the shader scales it by area, as
  `scale.c` does, with black bars. The picture stays clear of the notch.
  iPhones get the wide view. On a 4:3 iPad the 4:3 view fills the height,
  with the wide one letterboxed. (11-inch iPads are a little wider than
  4:3, so narrow bars stay at the sides.) The shader is compiled when the
  game starts, so the build does not need Xcode's Metal toolchain.
- Input: touches as on Android, and the Menu button (`controls.md`),
  which sends `PLATFORM_EVENT_BACK` and `PLATFORM_EVENT_VIEW`. Hardware
  keyboards. MFi, Xbox and PlayStation gamepads, as on macOS.
- Sound: an AudioQueue in the "ambient" category: the silent switch
  silences the game, and the player's own music goes on. It starts again
  after a call, a change of headphones or a restart of the system's sound
  server.
- Files: the game in the app's Documents folder, which the Files app
  shows as On My iPhone > Sanitarium: the files themselves, or a folder
  with them (`data`, or an install folder, see `releases.md`; the first
  five folders are looked at). Without them the app says what to copy and
  where, with a button to look again. Saves and settings are in
  Library/Application Support/Sanitarium, which the Files app does not
  show; deleting the app deletes them.
- The icons are our own drawing (`python3 tools/ios_icon.py`), whatever
  is in `data/`.

### Building for iPhone and iPad

On a Mac with Xcode. When the command line tools are the ones selected,
the Makefile uses /Applications/Xcode.app without changing that.

```sh
make ios          # build/ios/sanitarium.ipa, arm64, not signed
make ios-sim      # build/ios-sim/Payload/Sanitarium.app, for the simulator
```

iOS runs only signed apps. AltStore and Sideloadly sign the `.ipa` with
your Apple ID when they install it (`platforms/ios/README.txt`). In the
simulator, the engine's options work, and the data can come from the Mac:

```sh
xcrun simctl install booted build/ios-sim/Payload/Sanitarium.app
SIMCTL_CHILD_SANITARIUM_DATA_DIR=$PWD/data \
    xcrun simctl launch --console-pty booted io.github.xesf.sanitarium --scene=6
```

To test the sound without hearing it, on iOS and macOS, set
`SANITARIUM_AUDIO=silent` and `SAN_DEBUG=1`: the queue runs at volume 0,
and the log shows how many buffers it asked for and their loudest sample.
(`--mute` opens no sound output at all.)

### Checked on iOS

There was no device: all of this ran in the simulator with iOS 27, on an
iPhone 16 and an 11-inch iPad Air, with real touches sent by XCTest.

- The screen without data, and the start after the data arrived; the
  opening movies, scenes with and without HD, a walk, a run, two fingers,
  a conversation, the inventory ring, the menu, the view toggle, typing a
  save's name, saving, loading, a key of a hardware keyboard.
- Background and back: the app uses almost no processor time there, and
  the game goes on where it was.
- The sound, at volume 0: the samples are not all zero, and it comes back
  after the background, and after an interruption, a route change and a
  sound server restart that the test sent. Nobody has listened to it.
- Not checked: a real iPhone or iPad, older versions of iOS, gamepads,
  how it sounds, real calls and headphones, the speed and the battery.

## PlayStation Vita and PS TV

`src/platforms/vita.c` with `platforms/vita/` (CMake list, LiveArea
pictures, the package's README), for a Vita or PS TV that runs homebrew.
The parts that need no Vita are in `src/platforms/vita_core.c`, and
`make vita-test` checks them on your computer.

```sh
make vita           # build/vita/sanitarium.vpk, title ID SANI00001
make vita-test
```

[VitaSDK](https://vitasdk.org) is looked for in `~/vitasdk`, or where
`VITASDK` says. The backend uses only the SDK's system libraries and
newlib. The LiveArea pictures are our own drawing
(`python3 tools/vita_art.py`), with a palette of 8 bits, as the system
asks.

- Video: 960 x 544. The 16:9 view (854 x 480) becomes 960 x 539; Select
  switches to the 4:3 view with bars. The frame is scaled by area, as in
  `scale.c`, with NEON on a thread of its own, into one of two buffers
  that change at the blank. A frame that did not change is not scaled
  again. The GPU is not used: it needs compiled shaders, and only Sony's
  compiler makes them. The display's own scaler takes only four sizes, and
  the game's is not one of them.
- Input: see `controls.md`. The front panel gives touches, as on Android.
  On a PS TV, up to four controllers.
- Sound: the background music port, at the mixer's 44100 Hz, from a
  thread of its own. If that port does not open, the main port at 48000
  Hz. If the port fails, the game goes on by the clock and tries again
  every 3 s.
- Files: `ux0:data/sanitarium/`, then the same folder on `uma0:`,
  `imc0:`, `ur0:` and `xmc0:`: the game's files, or a release's install
  folder. The package asks for no special rights, so the system may keep
  the devices after `ux0:` closed to it. Saves and settings are in
  `ux0:data/sanitarium/saves/`. Without the game's files, a message says
  what to copy.
- Files are read through a buffer of 32 KB (newlib's own is 1 KB, a
  system call each).
- Memory: a heap of 192 MB. The resources loaded during a chapter take 24
  to 87 MB in the walkthroughs. The speech and the common sounds are freed
  at each change of scene (`sound_release_unused`); before that, the
  speech of the nine walkthroughs together took 134 MB.
- HD: off. The pack is not opened, so the menu does not show HD Art,
  whatever `config.ini` says. The HD frame would be 1708 x 960, more than
  the screen has.
- After the Vita sleeps or shows another application, the game's clock
  goes on where it was, held buttons are let go, and the processor is set
  to 444 MHz again.
- `ux0:data/sanitarium/options.txt` holds options for tests, one a line as
  on the command line. With it, the program's messages go to `log.txt`
  beside it. `--debug` and `--overlay=fps` show the frame rate.

### Checked

There was no Vita. The package ran in Vita3K (Linux, no firmware
installed):

- The 78 frames of `make shots` are the same bytes as on macOS. The
  walkthroughs of chapters 1, 5 and 9 pass, with the same log as on macOS.
- In the emulator's window: the movie, the menu, walking with the pad and
  by touch, the hotspots, the remark, the view, the message without the
  game's files.
- Sound, measured and not heard: a movie's sound written to a file by the
  emulator, compared with FFmpeg's decoding of the same movie. No gap and
  no drift, on both ports.

Estimated for a Cortex-A9 at 444 MHz, from the instructions and cache
misses that Valgrind counts, and for the scaler from LLVM's model of that
processor (`llvm-mca`): 4 to 14 ms for a pass of the game's loop (it
aims at 16 ms, and the world moves every 55 ms), about 20 ms for a frame
of a movie (they are 67 ms apart), 17 ms or more to scale a frame on the
second core, and 6 % of the third core for the sound. An estimate like
this can be wrong by a factor of two.

Only a real Vita can tell: the speed, the loading times from a memory
card, sleep and waking, the sound port, the touch panel, the devices other
than `ux0:`, a PS TV with its controllers, and the LiveArea.
