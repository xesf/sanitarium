# Releases

What differs between the releases we have, from comparing their files
(backup/Games, never published). The engine is tested on GOG's data.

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
