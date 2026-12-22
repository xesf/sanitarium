# Releases

What differs between the releases we have, from comparing their files
(backup/Games, never published), and how the engine reads each one
(`src/release.c`).

| | GOG | Legacy | Enhanced |
|---|---|---|---|
| Executable | `sntrm.exe` (the original) | `Asylum.exe` (SDL2, its own engine) | `Sanitarium.exe` (Unity, IL2CPP) |
| Data folder | `Data/` | `Data/EN/` | `Sanitarium_Data/StreamingAssets/data/en/` (+ `de/`, `fr/`) |
| Names | upper case | upper case, `res.002` lower | `res.*` lower, `SCN.*` upper |
| Movies | Smacker (`.smk`) | Ogg Theora (`.ogv`, `.OGV`) | WebM (`StreamingAssets/vids/movNNN.webm`) |
| Music | `RES.104/204/304` | as GOG, plus an MP3 soundtrack | no `res.1xx-3xx`: elsewhere (Unity assets?) |
| Extras | | manual (PDF), soundtrack | Unity bundles: gallery, manual, `npc-01..07`, localization tables |

## Legacy

Same scene and resource files as GOG, except:

- `RES.000` (the text pack) is empty (0 bytes) in our copy. Check the
  copy before reading anything into it.
- `res.002` is 13 021 286 bytes, GOG's 13 733 398.

## Enhanced

The original files are there, changed:

- `SCN.005`, `007`, `009`, `010`, `013`, `014`, `016`, `017`: as GOG.
- `SCN.006` (chapter 2): only script 66 differs. Three
  `SET_GAME_FLAG 129` lines are added, and the lines after them move
  down by one each.
- `SCN.011` script 49 and `SCN.015` script 36: GOG has `RETURN` before
  `SHOW_CURSOR`, so the cursor stays hidden; Enhanced swaps them, which
  fixes an original bug. `SCN.011` script 49 also walks to point 7, not 8.
- `SCN.008` (+8100 bytes) and `SCN.012` (-7096 bytes, one script record
  less): larger edits, not yet read.
- `res.000` (the text) is 1711 bytes larger, and `SNTRM.DAT` (the
  encounters) differs at the same size.
- `res.001`, `res.005` .. `res.018` are 10 to 80 % smaller, and `res.002`
  .. `res.004` are almost empty: graphics or sound may have moved into
  the Unity assets, or been recompressed. Not yet read.

So the new dialogue seen in chapter 2 is most likely in the edited
original data (text in `res.000`, encounters in `SNTRM.DAT`, scripts),
which this engine reads already. The Unity bundles named `npc-01` ..
`npc-07` may hold its speech or portraits; to be checked before writing
a reader for Unity's format.

The fixes in Enhanced's scripts are worth knowing for GOG play too: the
hidden cursor of `SCN.011` script 49 and `SCN.015` script 36 is an
original bug (see the roadmap's "Original bugs").

## Detection

`release.c` runs before the first data file is read. Engine modules ask
it for every data path (`release_find`, `release_movie`,
`release_find_addon`) and never build one themselves.

1. **The root.** This is `SANITARIUM_DATA_DIR` (or `--data=`). Without
   it, the engine tries the platform's candidates in order: the
   backend's folders, then `data/`, then the current folder. It takes
   the first that holds the game.
2. **The game's files.** The engine looks under the root, in this order:
   the root itself (a flattened copy), `Data/`, `Data/EN/`,
   `Sanitarium_Data/StreamingAssets/data/en/` (and the same path from
   `Sanitarium_Data/`, `StreamingAssets/` or `data/`). The first folder
   with `RES.001` and `SCN.005` (not empty) is used.
3. **The movies.** The engine looks in `Vids/` beside the files, then
   in `../../vids` (Enhanced's `StreamingAssets/vids`), then in the
   root's `Vids/` or `Sanitarium_Data/StreamingAssets/vids/`. The name
   of movie 1 gives the format: `MOV001.SMK`, `MOV001_SMK.ogv` or
   `mov001.webm`.
4. **The release.** In order of weight:
   - the executable in the root or up to four folders above the files
     (`sntrm.exe` for CD or GOG, `Asylum.exe` for Legacy,
     `Sanitarium.exe` for Enhanced);
   - the movies' format;
   - the layout (`StreamingAssets/data` for Enhanced, `Data/EN` for
     Legacy);
   - for a flattened Enhanced copy: `res.001` in lower case and no
     speech pack.

   With no sign at all, the release is "unknown" and the engine reads it
   as CD.

Names are matched without regard to case (`platform_find_file`). The
name on disk is preferred, so the case can be told apart also on
macOS. A file of 0 bytes counts as missing.

`release_require` stops the game when `RES.001`, `SCN.005` or `RES.000`
is missing. The message names the file and the folder. For an empty
file, it says that the copy is incomplete.

`SAN_DEBUG=1` prints the release found, what told it apart, and the
folders it uses.

### What the engine records (`struct release`)

| Field | CD / GOG | Legacy | Enhanced |
|---|---|---|---|
| `data` (RES, SCN, SNTRM.DAT, vids.cap) | `Data/` | `Data/EN/` | `.../StreamingAssets/data/en/` |
| `dirs[MUSIC]` | `Data/Music/` | `Data/EN/Music/` | none |
| `dirs[MOVIES]` | `Data/Vids/` | `Data/EN/Vids/` | `.../StreamingAssets/vids/` |
| `movies`, `movie_pattern` | Smacker, `MOV%03d.SMK` | Theora, `MOV%03d_SMK.ogv` | WebM, `mov%03d.webm` |
| `language_dir` | | | `../de/` or `../fr/` with `Language=` |
| quirks | | `MOVIE_PARTS` (movie 0 is `MOV000_0/1/2_SMK.ogv`), `EMPTY_FILES` in our copy | `NO_MUSIC`, `NO_SPEECH`, `LANGUAGE_DIRS` |

### The language

The language is `[Port] Language=` in `config.ini` (`en` by default, or
`de` or `fr`), or `--language=`. It only picks a folder; nothing is
translated. When the files' folder is `en`, the engine reads the
language's sibling folder first for RES, SCN, SNTRM.DAT and vids.cap,
and falls back to `en`. Enhanced's `de/` and `fr/` hold only `res.000`,
`res.017`, `SCN.017`, `SNTRM.DAT` and `vids.cap`. A missing folder falls
back to English, with a message.

### Add-ons

`HD.pak`, `Extension.pak` and `HDMovies/` (`release_find_addon`) are
looked for in the root, then next to the game's files. With a
flattened copy, both are `data/`, as before. With an install folder,
put them in that folder or next to its files (for example `Sanitarium
GOG/` or `Sanitarium GOG/Data/`). The engine does not take them from
the repository's `data/` then. They were made from one release's
files, so they stay with it. `SANITARIUM_HD` and
`SANITARIUM_EXTENSION` still name a file directly.

## What plays

| | CD / GOG | Legacy (our copy) | Enhanced |
|---|---|---|---|
| Detected as | CD / GOG (`sntrm.exe`, Smacker movies) | Legacy (`Asylum.exe`, Ogg Theora movies, `Data/EN`) | Enhanced (`Sanitarium.exe`, WebM movies, `StreamingAssets/data`) |
| Scenes | all, the same shots as `data/` | stops at startup: `RES.000` is empty | scene 6 is the same shot as GOG's; scene 5 too, except that Max's first line is already gone at 3 s (no speech to time it) |
| Text | yes | no (empty `RES.000`) | yes, `res.000` (also `de`, `fr`) |
| Speech | yes | | no: `res.004` is 117 KB and there is no `RES.104` |
| Sound effects | yes | | many missing: "not a sound" for entries of `res.003`, `res.005`, `res.006` (they moved out of the packs) |
| Music | yes | | no: no `Music/` |
| Movies | yes | skipped (no Theora decoder yet) | yes, silent (see "Enhanced's movies") |
| Walkthrough 1 | passes (install folder) | | passes |

A movie whose format has no decoder (Legacy's Ogg Theora) is skipped in
`movie_open` (`movie.c`): one message for each format, then no picture,
no sound and no captions. The game goes on as if the player had skipped
the movie.

## Enhanced's movies

`StreamingAssets/vids/movNNN.webm`: the same 40 movies as GOG's SMKs,
640 x 320 at 15 frames a second, VP8 in WebM (by Lavf), with no sound
track. They play through the same movie layer as the SMKs.

- **Reading.** `webm.c` reads the Matroska file (EBML header, Info,
  Tracks, then the Clusters one element at a time; laced blocks,
  BlockGroups, and Clusters of unknown size are read too, though these
  files have none). `vp8.c` is a VP8 decoder written from RFC 6386. Both
  are our own: no library.
- **Accuracy.** VP8 decoding is exact. All 25 227 frames of the 40 files
  were decoded and compared with ffmpeg's decoding (YUV 4:2:0, an MD5
  per frame): every frame is the same, the largest difference is 0.
- **Timing and captions.** A frame's time (whole ms in the file) is
  turned into the original's frame number, round(time / 66.67 ms), which
  is what vids.cap counts. The frame counts are the SMKs', except
  MOV000 (the ASC logo, no captions): 477 frames (31.8 s) against 582
  (38.8 s).
- **Caption texts.** Enhanced's `res.000` numbers the captions
  differently: from 0x4B5 it holds two entries more (a caption of MOV029
  cut in three) and from 0x4D2 one more (an empty one, which MOV039's
  captions skip). Its own `vids.cap` counts them. `movie.c` has a table
  of each movie's first caption for Enhanced (`de` and `fr` number them
  the same). The engine's own texts and a few graphics move as
  well: the menu, the scene titles, the credits, the talks' keywords,
  chapter 5's rain; `text_own` (`text.c`) follows them in English,
  German and French.
- **Walkthroughs on Enhanced.** Chapters 1, 3, 5, 7 and 9 pass; 2, 4, 6
  and 8 stop at a step (`--walkthrough=N`). Not looked into yet: the
  release's silent sounds, which change every wait on a line, are the
  first suspect.
- **The picture.** The decoder gives YUV, turned into true colour with
  BT.601 at video levels. The views (fit, original, lines, fill), the
  in-game bars and the captions are the same as for the SMKs. The
  picture is a whole 640 x 320 one (not line doubled), so the original
  view shows it without black lines.
  - With the HD mode, `hd_set_picture` shows it, as for the HD movies.
  - Without it, the screen is 8 bit. Each frame gets a palette of its
    own: the 20 static colours that every SMK palette keeps (0 .. 9 and
    246 .. 255, which the captions' font draws with), and 236 colours
    for the picture, by median cut. This was chosen over drawing a 32
    bit picture on the 8 bit screen because it leaves the 8 bit path
    (the views, the captions, the see-through caption box, the shots)
    as it is, like a Smacker movie with a new palette each frame; `make
    shots` stays byte-identical.
- **Sound.** The files have none. GOG's SMK of the same movie has it,
  but releases are not mixed, so Enhanced's movies play silent, said
  once on stderr. Enhanced's sound is somewhere in its Unity assets, not
  yet read.
- **HD movies** (`HDMovies/`) were made from the SMKs. They stay a GOG
  feature and are not used with WebM.
- **Speed**, on an Apple M5 Pro (one core, `-O2`): decoding 1.55 ms a
  frame on average, 4.2 ms at most (a key frame); with the colour
  conversion, the 8 bit palette and the drawing, 2.4 ms a frame (the
  SMK takes 0.8 ms). The budget at 15 frames a second is 66.7 ms. The
  Steam Deck's Zen 2 core is about 2.5 to 3 times slower: about 4 to 5
  ms to decode, 12 ms at most, and 6 to 8 ms a frame in all.

### Our Legacy copy is damaged

The copy in backup/ is not a good copy of the release. It has 58 files
of 0 bytes: `RES.000`, `RES.304`, every `Music/MUS.*`, most of `Vids/`,
and `Vids/palette`. Every file larger than 16 MiB differs from GOG's
from byte 16 777 216 on, with the same size. The files below that size
(`SCN.*`, `SNTRM.DAT`, `vids.cap`, `RES.018`) are the same as GOG's. The
earlier note that `res.002` is smaller may come from the same damage.
Legacy must be tested again from a good copy. Until then, the engine
stops on the empty `RES.000` with an error that names it; it has no
fallback, because no other release's text is known to match Legacy's
scripts.

## Next: the decoders

- **Legacy (Ogg Theora with Vorbis):** an Ogg page reader; a Theora
  decoder (YCbCr 4:2:0, DCT, our own) to RGB; a Vorbis decoder for the
  sound; movie 0 played as its three parts in order. The captions'
  frames are Smacker frames. They need the Theora frame rate, or a
  timing in ms, to stay in step.
- **Enhanced (WebM):** done (see "Enhanced's movies"). Its movies'
  sound is not in the files; it would come from the Unity assets.
- Theora gives true-colour frames, as VP8 does: it plugs into
  `movie_open` (`movie.c`) as a third decoder behind the same calls,
  and takes the 8 bit palette and HD paths the WebM movies use.
- Enhanced's sound effects, speech and music are not in its packs.
  Find where they went (Unity assets) before writing a reader.
