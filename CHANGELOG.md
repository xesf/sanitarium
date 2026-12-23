# Changelog

All notable changes to this project are listed here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and the project
uses [semantic versioning](https://semver.org/). The version of a build is
in the `VERSION` file, and `sanitarium --version` prints it.

## [Unreleased]

## [0.1.2] - 2026-12-23

This version changes the wide view's art for the puzzles. The art itself is
not in the packages: make your extension pack again to get it.

### Fixed
- The wheel puzzle in chapter 5: with an extension art pack, the rain
  falls on the new sides too, and not only on the original picture.

### Changed
- The VCR puzzle's black plug: its cable goes on into the wide view with
  the right width, light and shadow, over a desk of one grain. This needs
  this version of the game and an extension pack made again.
- `tools/outpaint.py` makes better sides for eight screens: the wheel,
  tic-tac-toe, the pipes, the fisherman's panel, the morgue door, the
  Maze's title and the last scene, and for the first time the Gauntlet's
  title. Make your extension pack again to get them.

## [0.1.1] - 2026-12-22

### Added
- iPhone and iPad, iOS 15 and later: an `.ipa` to install with AltStore
  or Sideloadly. It ran in Apple's simulator only, not yet on a device.
- An on-screen keyboard for the names of saves on touch screens.
- A package for the PlayStation Vita and PS TV (homebrew needed). It plays
  in an emulator, but nobody has tried it on a real Vita yet.

### Changed
- The view that you choose (4:3, wide, HD) is saved at once, and not only
  when you quit.
- The Android packages are signed with one permanent key, so later
  releases install over this one and keep the saves. Version 0.1.0 had
  another key: remove it before you install this version.
- The speech and sounds already heard are freed at each change of scene,
  so a long session no longer uses more and more memory.

## [0.1.0] - 2026-12-22

The first release. An automatic playthrough finishes all nine chapters
with the GOG release, and with the Enhanced release in English. Nobody
has compared a whole playthrough with the original game yet, so please
report what looks wrong. You need your own copy of the game.

### The game
- Every routine of the original program is reimplemented, or left out for
  a stated reason: the scenes, scripts, conversations, puzzles, fights,
  movies, menus, sound and saves. Saves use the original's format.
- Bugs that break the original game are fixed. `docs/bugs.md` lists them.
  One of them is new here: leaving a conversation in the moment an
  animation starts no longer locks the game.

### Added to the original
- The whole game plays with a gamepad, with no mouse pointer. Touch
  works too.
- Click or tap a place to walk there, stairs included. Click twice to
  run.
- A wide view, 16:10 or 16:9, next to the original 4:3 one. F2 or Select
  switches the view during the game, the movies and the menus.
- HD graphics and movies, from packs that you make from your own copy of
  the game. The README explains how.
- Quick save and quick load, captions for the opening lines, a remappable
  keyboard, and movie views with or without the original's black lines.
- Debug tools: a menu, overlays, a walkthrough checklist, and a mode that
  plays a chapter by itself.

### Releases of the game
- The CD and GOG releases play in full.
- The Enhanced release plays with its movies and sound, in English,
  German and French. In German and French, the automatic playthrough
  finishes seven of the nine chapters. The other two stop because of the
  test, as far as we know, and not because of the game.
- The Legacy release is recognised, but it is not tested, and its movies
  do not play.

### Platforms
- macOS 11 and later, on Apple and Intel Macs.
- Windows 7 and later, 64 and 32 bit. The programs start on Windows, but
  the game has been played only under Wine.
- Linux x86_64, including the Steam Deck.
- Android 8 and later.

### Known problems
- The programs are not signed with a developer account, so macOS and
  Windows warn about them. The README in each package says what to do.
- The Android package is signed with a key made for this one build.
  Android will not install a later release over it: you have to remove
  the app first, which deletes its saves.

[Unreleased]: https://github.com/xesf/sanitarium/compare/v0.1.2...HEAD
[0.1.2]: https://github.com/xesf/sanitarium/compare/v0.1.1...v0.1.2
[0.1.1]: https://github.com/xesf/sanitarium/compare/v0.1.0...v0.1.1
[0.1.0]: https://github.com/xesf/sanitarium/releases/tag/v0.1.0
