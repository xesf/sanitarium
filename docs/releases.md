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
| Speech | `RES.104/204/304` | as GOG | in the Unity assets (`res.004` has its places) |
| Music | `Music/MUS.005` .. `017` | as GOG, plus an MP3 soundtrack | in the Unity assets (`res.002` has its places) |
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
- `SCN.008` (+8100 bytes): the scripts are the same. Five walkable areas
  are added, `blocking_larry`, `blocking_yoyo1` and `2`,
  `blocking_zippy1` and `2`: ground to go round the three clowns who
  wander in narrow ways.
- `SCN.012` (-7096 bytes, one script record less): scripts 66, 132 and
  153 are rewritten, 152 is gone, and those after it move up by one.
- `SCN.015` scripts 33 to 38 (a blow at each tentacle): all lose the
  `RETURN` before `SHOW_CURSOR`, as script 36 above.
- `res.000` (the text) is 1711 bytes larger, and `SNTRM.DAT` (the
  encounters) differs at the same size.
- `res.001`, `res.005` .. `res.018` are 10 to 80 % smaller, and `res.002`
  .. `res.004` are almost empty: every sound is an empty RIFF file of 44
  bytes there. The sounds are in the Unity assets (see "Enhanced's
  sounds").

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
     `Sanitarium.exe` with `Sanitarium_Data/` beside it for Enhanced:
     our own program on Windows has the same name);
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
| `unity`, `unity_player` (the sounds) | | | `Sanitarium_Data/`, `UnityPlayer.dll` |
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
| Scenes | all, the same shots as `data/` | stops at startup: `RES.000` is empty | all (see "Walkthroughs on Enhanced") |
| Text | yes | no (empty `RES.000`) | yes, `res.000` (also `de`, `fr`) |
| Speech | yes | | yes, from the Unity assets (English, German, French) |
| Sound effects | yes | | yes, from the Unity assets |
| Music | yes | | yes, from the Unity assets |
| Movies | yes | skipped (no Theora decoder yet) | yes, with their sound |
| Walkthroughs | all nine pass | | all nine pass (English) |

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
- **Walkthroughs on Enhanced.** All nine chapters pass in English
  (`--walkthrough=N`). Before the sounds were read, four stopped. Chapter
  8 needs the sounds: its gongs ask which of them still sound. In 4, a
  talk left in the one frame an animation starts locked the game, in the
  original too (docs/bugs.md; fixed). In 2 and 6 the autoplay left a
  talk before its first line, which silent lines had moved. In German and
  French seven pass; chapter 5 needs that language's own words for the
  code, and chapter 2 runs out of the autoplay's time in a talk or among
  the crows.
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
- **Sound.** The files have none; each movie's is a clip in the Unity
  assets (see "Enhanced's sounds"). It is handed to the mixer by the
  frames' time, half a second ahead.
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

## Enhanced's sounds

The packs keep their numbering, and Unity's audio clips have the same
one. `resource.c` meets an empty sound and asks `clip.c` for the real
one, which it gets as the RIFF file it was in 1998, so the mixer and the
scripts that wait for a sound's end need no change.

- **Tables** (`unity.c`). `Sanitarium_Data/sharedassets*.assets` are
  Unity's serialized files. The objects `audioData_EN`, `_DE` and `_FR`
  say which clip is entry `index` of pack `pack`; `movieData_EN`, `_DE`
  and `_FR` give each movie's sound by its number. A pointer may lead
  into another file: the German and French tables use the English file's
  clips for packs 2 and 7 to 16. An entry that a language does not have
  is read in English (one: pack 17, entry 0x78, which the German and
  French `res.017` do not have either).
- **Music** is pack 2 in the tables, with GOG's 28 entry numbers over all
  of `MUS.005` .. `017`; `res.002` has their places.
- **Banks** (`fsb.c`). A clip is an FMOD bank (FSB5) with one sound:
  Vorbis, or 16 bit PCM for a few.
- **Vorbis** (`vorbis.c`), a decoder written from the Vorbis I
  specification. The banks leave out the setup headers and name them by
  their CRC-32; the three in use are in the install's own
  `UnityPlayer.dll`, where `clip.c` finds them by their first bytes and
  their CRC. They are not in this repository.
- **Files needed.** The install folder has everything. With a copy of the
  data folder alone the game says once that it plays silent. Lines then
  end at once, and chapter 8 cannot be finished: its gongs are a puzzle
  about which of them still sound. To use a copy, put
  `sharedassets1.assets`, `sharedassets1.resource` and `UnityPlayer.dll`
  beside the data too (and `sharedassets2` to `4` for German or French).
- **Long sounds.** The first 2 s are decoded when a sound is asked for,
  then 250 ms a frame, into a buffer of its whole length. The music's
  buffers are freed with pack 2, at each chapter.
- **Not used:** `Sanload1`, `radio_tune` and `mechanical_button`, which
  belong to Enhanced's own menu.

Checked:

- Every table entry leads to a clip with the entry's own number as its
  name, in the three languages (3 677 sounds and 40 movies each). Every
  empty sound in the packs has a clip, and no clip is without a place.
- Every clip of the three languages decodes to its stated length. All
  Vorbis clips were rebuilt as Ogg files and decoded with ffmpeg: no
  sample differs by more than 1 (at most 0.52 before rounding). PCM is
  the same.
- Every English sound was compared with GOG's at the same entry (packs 1
  to 18, the three speech packs, all `MUS.*`): each one is the same
  recording (correlation 0.99 on median, 0.80 at worst), with no shift
  (at most 2 ms, in some speech). The 40 movie
  sounds match the SMKs' (0.99 and up) with no shift, but for
  `MOV000`, which is 7 s shorter: its sound is GOG's from 5.0 s on.
- The decoder, the bank reader and the table reader ran over all clips,
  and the decoder over damaged packets and setup headers, with
  AddressSanitizer and UBSan.
- Nobody has listened to it yet.

Speed, on an Apple M5 Pro: the tables and the search in
`UnityPlayer.dll` 13 ms, once; a setup header 1 ms, once; decoding about
12 000 times faster than playing (3 minutes in 22 ms). At most 0.7 ms
when a sound starts and 0.3 ms a frame after that; the Steam Deck is
about 3 times slower.

## Next: the decoders

- **Legacy (Ogg Theora with Vorbis):** an Ogg page reader; a Theora
  decoder (YCbCr 4:2:0, DCT, our own) to RGB; `vorbis.c` for the sound;
  movie 0 played as its three parts in order. The captions' frames are Smacker frames. They need the Theora frame rate, or a
  timing in ms, to stay in step.
- **Enhanced (WebM):** done (see "Enhanced's movies").
- Theora gives true-colour frames, as VP8 does: it plugs into
  `movie_open` (`movie.c`) as a third decoder behind the same calls,
  and takes the 8 bit palette and HD paths the WebM movies use.
