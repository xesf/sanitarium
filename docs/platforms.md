# Platforms

The engine is plain C99 and uses only the C library. Each platform has a
backend in `src/platforms/` that implements `src/platform.h` with the
libraries that come with that system. There is no SDL and no third party
code.

A backend provides:

- a window or screen that shows an 8 bit frame with a 256 colour palette,
  keeping its shape (4:3, 16:10, 16:9);
- events: keys, typed text, mouse, touch, focus;
- the state of up to four gamepads, polled each frame;
- a millisecond clock;
- audio output (planned): one stream of 16 bit samples that the engine
  mixes itself;
- the data folder and the save folder;
- an error message box.

Smacker video, the WAV decoding and the mixing are done in the engine, so
a backend does not have to decode anything.

| Platform | Backend | System libraries | Status |
|---|---|---|---|
| macOS | `macos.m` | AppKit, CoreGraphics, GameController; CoreAudio planned | runs the viewer |
| Linux, Steam Deck | `linux.c` | X11, ALSA, evdev for pads | planned |
| Windows 7 and later | `windows.c` | Win32, GDI, XInput, WASAPI or waveOut | planned |
| iOS, iPadOS | `ios.m` | UIKit, CoreGraphics, GameController, CoreAudio | planned |
| Android | `android.c` | NativeActivity, AInput, AAudio | planned |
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
