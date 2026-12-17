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
| macOS | `macos.m` | AppKit, CoreGraphics, GameController, AudioToolbox | runs the game |
| Linux, Steam Deck | `linux.c` | X11, ALSA, evdev for pads | planned |
| Windows 7 and later | `windows.c` | Win32, GDI, XInput, WASAPI or waveOut | planned |
| iOS, iPadOS | `ios.m` | UIKit, CoreGraphics, GameController, CoreAudio | planned |
| Android | `android.c` | NativeActivity, AInput, ANativeWindow, AAudio | runs the game (see below) |
| Web | `web.c` | Emscripten with the browser's Canvas, Gamepad and Web Audio | planned |

The order follows [aitd](../../aitd), which has the same structure.

## Adding a platform

1. Write `src/platforms/<name>.c` (or `.m`). Start from `macos.m` and keep
   its sections: state, keys, view, events, gamepads, time, files.
2. POSIX systems can use `posix.c` for the files and folders. They then
   only provide `backend_data_dir_candidates` and
   `backend_user_data_dir` (`src/platforms/backend.h`).
3. Add a target to the `Makefile`. It builds `$(ENGINE_SRC)` from
   `sources.mk` together with the backend.
4. Check the frame against `--shot` output from macOS: the same scene,
   aspect and camera must give the same pixels.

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
  vids.cap; about 2.1 GB for GOG). Saves and settings in the app's
  private folder (`files/Sanitarium/`).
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
