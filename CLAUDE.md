# sanitarium

A C99 reimplementation of Sanitarium (`sntrm.exe`), structured like
`../aitd`. Read README.md, NOTES.md and docs/ first.

## Rules

- C99 only (`-std=c99 -pedantic`). No third party code, no SDL. A backend
  uses only its system's libraries. Use `SAN_STATIC_ASSERT`, not
  `_Static_assert`.
- Reverse from our IDA export (`decomp/ida/sntrm.c`; split it with
  `python3 tools/ida_split.py`, then read `build/ida/<Name>_<ADDR>.c`).
  The binary is `backup/Games/Sanitarium GOG/sntrm.exe` and the IDB is
  `backup/Reverse/sntrm/sntrm.idb`.
- ScummVM's Asylum engine is not a source. It may be read only to learn
  about a bug of the original. A fix that it inspired credits it in a
  comment.
- Above each reimplemented routine: `/* sntrm.exe 0x<ADDR> <IDA name> */`.
  Names are `module_function` in snake case.
- Read data files with `rd_u16` / `rd_u32` from `sanitarium.h`, never by
  casting to a struct. Check every offset against the data, and note in
  NOTES.md what was checked.
- The engine sees only actions (`input.h`), never keys or pad buttons.
  Every feature must work with a gamepad, with no emulated pointer.
- The output follows the display's shape: wide on desktops (16:10
  default, or 16:9), where the toggle switches the view between wide and
  4:3 with bars, never the output's shape; on a 4:3 handheld the 4:3 view
  fills the output and the wide view is letterboxed
  (`platform_display_size`).
- Each chapter's own code (`Spec_`, `Reaction_`) goes in
  `src/chapters/chapterN.c`, each puzzle in `src/puzzles/<name>.c`;
  the engine reaches them only through `chapter.h` and `puzzle.h`.
- Fixed 640 x 480 screens draw at `g_screen.origin_x`. Extension art
  holds only new pixels (docs/widescreen.md).
- `data/`, `backup/` and `decomp/` are never published.
- No bare numbers for ids, flags, statuses and offsets; names next to
  their owner (engine flags in `game.h`, a chapter's own ids and flags
  at the top of its file). Name by game meaning, else the original's
  name or the scene's, else the number and a comment; never guess.
  Large coordinate and layout tables stay numeric.
- Progress: after reimplementing or dropping routines, run
  `python3 tools/progress.py` (it rewrites docs/progress.md). A routine
  that the new design makes useless goes into docs/discarded.txt with
  the reason; nothing is dropped silently.

## Check

```sh
make && make shots    # no warnings; every scene renders in the 4:3 view, 16:10 and 16:9
```
