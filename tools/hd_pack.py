#!/usr/bin/env python3
"""Makes the HD pack (data/HD.pak): every still graphic of the game at 2x,
upscaled on the owner's computer from the owner's data. See docs/hd.md.

    tools/hd_pack.py inventory [--data data] [--cache backup/hd-cache]
        Lists every graphic and frame, decides each graphic's palette and
        writes CACHE/inventory.json. Prints the numbers, the palette
        decisions that were not obvious and what is skipped.

    tools/hd_pack.py run --models MODELS [--cache ...] [--only ID,...]
        Upscales every frame of the inventory into CACHE/frames/, one PNG
        a frame. A frame already there is not done again, so a stopped
        run goes on where it was. Progress goes to stdout and to
        CACHE/run.log.

    tools/hd_pack.py build [--cache ...] [--out data/HD.pak]
        Writes the pack from the cache (QOI images, the format below).

    tools/hd_pack.py check [--out data/HD.pak] [--sample N]
        Parses a pack, decodes N of its images back and checks their size,
        and compares them with the cache when it is there.

    tools/hd_pack.py sheets --out-dir DIR [--cache ...] [--random N]
        1:1 sheets of a few graphics (original at 2x nearest beside the
        HD frame) to check by eye.

Pack format (little endian):
    header, 16 bytes: "SANH", u32 version (2), u32 entry count, u32 scale (2)
    entries, 28 bytes each, sorted by (resource id, frame, palette):
        u32 resource id, u32 frame, u16 width, u16 height (the original
        frame's size times the scale), u32 palette resource id, u32 flags
        (bit 0: has alpha), u32 offset (from the start of the file),
        u32 size
    data: one QOI image (qoiformat.org) per entry, RGB or RGBA.

Needs numpy, pillow, opencv, torch and spandrel (the .venv-outpaint venv)
for `run`; `inventory`, `build` and `check` need only numpy and pillow.
"""

import argparse
import hashlib
import io
import json
import os
import random
import struct
import sys
import time

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from android_icon import read_pack  # noqa: E402

# ---------------------------------------------------------------------------
# Game data, read as src/graphic.c and src/scene.c do.

D3GR_FLAGS = 0x04
D3GR_FRAME_BASE = 0x08
D3GR_PALETTE = 0x0C
D3GR_FRAME_COUNT = 0x18
D3GR_HEADER_SIZE = 0x1C
FRAME_X = 0x08
FRAME_HEIGHT = 0x0C
FRAME_HEADER_SIZE = 16
GRAPHIC_FLAG_PALETTE = 0x2000
GRAPHIC_FLAG_HOTSPOTS = 0x1000     # cursors

# scene.h
SCENE_FIRST, SCENE_LAST = 5, 17
SCN_WORLD = 6 + 8                  # "DFISCN", then the block's size and count
WS_BACKGROUND = 0x1C
WS_CURSORS = 0x20
WS_FONT1, WS_FONT2, WS_FONT3 = 0x54, 0x58, 0x5C
WS_PALETTE = 0x60
WS_ENCOUNTER_ARROWS = 0x74
WS_ENCOUNTER_FRAME = 0x7C
WS_ACTION_COUNT = 0x90
WS_OBJECT_COUNT = 0x94
WS_ACTOR_COUNT = 0xB4
WS_RESOURCES = 0x128
WS_RESOURCE_COUNT = (0x2B8 - 0x128) // 4
WS_TITLE_GRAPHIC = 0x2B8
WS_TITLE_PALETTE = 0x2BC
WS_OBJECTS = 0x6EC
OBJECT_RECORD_SIZE = 0x6A8
OBJ_RESOURCE = 0x04
OBJ_RANDOM_IDS = 0x68C
WS_ACTORS = 0xA6D6C
ACTOR_RECORD_SIZE = 0x9A4
ACTOR_RESOURCE = 0x08
ACTOR_GRAPHICS = 0x654
ACTOR_GRAPHIC_COUNT = 55
WS_ITEM_ICONS_LIT = 0xD6A48
WS_ITEM_ICONS = 0xD6A88
WS_ITEM_CURSORS = 0xD6AC8
WS_ITEM_CURSORS_ACTIVE = 0xD6B08
ITEMS = 16
WS_ACTIONS = 0xD6B4C
ACTION_RECORD_SIZE = 180
ACTION_PALETTE = 0x98
# world.c, Scene_changePlayer 666: in chapter 2 (scene 6) the creature's
# fonts are the scene's graphics 35 .. 37 and its cursors 20 .. 30.
CREATURE_SCENE = 6
CREATURE_FONTS = (35, 36, 37)
CREATURE_CURSORS = range(20, 31)

# menu.c, movie.c, viewer.c
PACK_MENU = 1
PACK_COMMON = 18
MENU_PALETTE = 0x80010011
CREDITS_PALETTE = 0x8001001A
END_PALETTE = 0x8001001F
# The graphics of pack 1 by the screen that shows them.
MENU_GRAPHICS = {0x80010000: MENU_PALETTE, 0x80010001: MENU_PALETTE}
MENU_GRAPHICS.update({0x80010004 + i: MENU_PALETTE for i in range(12)})
MENU_GRAPHICS.update({0x80010017: CREDITS_PALETTE, 0x80010018: CREDITS_PALETTE,
                      0x80010021: END_PALETTE})
RAIN_TILE = 0x8001003A             # world.c: chapter 5's rain, and the wheel's
RAIN_SCENE = 9
# Pack 18: InsertCD's screens, one a CD (0x41B7xx: image cd + 0x80120007,
# palette cd + 0x8012000A), and the scene titles' progress spinner
# (viewer.c), shown with each title's palette, alike: scene 5's.
SCREEN_GRAPHICS = {0x80120008: 0x8012000B, 0x80120009: 0x8012000C, 0x8012000A: 0x8012000D,
                   0x80120011: 0x800500CD}
# Palettes that only dim or light another for a moment: never a
# graphic's own. The writings' flickering light (writings.c
# G_PALETTE_DIM, scene 11's graphic 6; G_PALETTE is graphic 10).
VARIANT_PALETTES = {0x800B011B}
# Drawn opaque though smaller than a screen (screen_draw_opaque).
OPAQUE = {0x80120011}
# Game_startGame's cursor (Cursor_set 0x8012000E) and its two siblings,
# which have no hotspot table.
CURSORS = {0x8012000E, 0x8012000F, 0x80120010}
MENU_GRAPHICS.update(SCREEN_GRAPHICS)
DRAWN_IN_SCENE = {"background", "object", "actor", "item", "encounter"}

FONT_MIN_FRAMES = 200              # fonts have a frame a character (256)
FONT_MAX_SIZE = 32

# A frame this large is a screen or a background, drawn opaque.
SCREEN_W, SCREEN_H = 640, 480
SCALE = 2

_packs = {}


def rid_pack(rid):
    return (rid >> 16) & 0xFF


def resource(rid):
    pack, index = rid_pack(rid), rid & 0xFFFF
    if pack not in _packs:
        path = os.path.join(DATA, "RES.%03d" % pack)
        _packs[pack] = read_pack(path) if os.path.exists(path) else []
    p = _packs[pack]
    return p[index] if index < len(p) else None


def u32(b, o):
    return struct.unpack_from("<I", b, o)[0]


def is_graphic(rid):
    g = resource(rid)
    return g is not None and g[:4] == b"D3GR"


def graphic_flags(g):
    return u32(g, D3GR_FLAGS)


def frame_count(g):
    return struct.unpack_from("<H", g, D3GR_FRAME_COUNT)[0]


def frame_header(g, index):
    o = u32(g, D3GR_FRAME_BASE) + u32(g, D3GR_HEADER_SIZE + 4 * index)
    x, y = struct.unpack_from("<hh", g, o + FRAME_X)
    h, w = struct.unpack_from("<HH", g, o + FRAME_HEIGHT)
    return o, x, y, w, h


def frame(rid, index):
    """(x, y, indices as an h x w uint8 array) of a D3GR frame."""
    g = resource(rid)
    o, x, y, w, h = frame_header(g, index)
    px = np.frombuffer(g, np.uint8, w * h, o + FRAME_HEADER_SIZE).reshape(h, w)
    return x, y, px


def palette(rid):
    """As graphic_palette over black: 6 bit values times 4, black at 0,
    white at 255."""
    g = resource(rid)
    o = u32(g, D3GR_PALETTE)
    count, first = struct.unpack_from("<HB", g, o)
    pal = np.zeros((256, 3), np.uint8)
    pal[first:first + count] = np.frombuffer(g, np.uint8, 3 * count, o + 4).reshape(count, 3) * 4
    pal[0] = 0
    pal[255] = 255
    return pal


def world(scene):
    path = os.path.join(DATA, "SCN.%03d" % scene)
    return open(path, "rb").read()[SCN_WORLD:] if os.path.exists(path) else None


def all_graphics():
    """Every D3GR resource id, in pack order."""
    out = []
    for f in sorted(os.listdir(DATA)):
        if not f.upper().startswith("RES."):
            continue
        pack = int(f[4:])
        # Only each entry's first bytes: the speech packs are 300 MB.
        with open(os.path.join(DATA, f), "rb") as fp:
            n = struct.unpack("<I", fp.read(4))[0]
            offs = struct.unpack("<%dI" % n, fp.read(4 * n))
            for i, o in enumerate(offs):
                if o:
                    fp.seek(o)
                    if fp.read(4) == b"D3GR":
                        out.append(0x80000000 | pack << 16 | i)
    return out

# ---------------------------------------------------------------------------
# Inventory: what each graphic is and the palette it is shown with.


def scene_references(scene):
    """{rid: set of roles} for one scene file."""
    w = world(scene)
    refs = {}

    def add(rid, role):
        if rid and rid & 0x80000000 and is_graphic(rid):
            refs.setdefault(rid, set()).add(role)

    add(u32(w, WS_BACKGROUND), "background")
    for o in range(WS_CURSORS, WS_FONT1, 4):
        add(u32(w, o), "cursor")
    for o in (WS_FONT1, WS_FONT2, WS_FONT3):
        add(u32(w, o), "font")
    for i in range(2):
        add(u32(w, WS_ENCOUNTER_ARROWS + 4 * i), "encounter")
    add(u32(w, WS_ENCOUNTER_FRAME), "encounter")
    add(u32(w, WS_TITLE_GRAPHIC), "title")
    for i in range(u32(w, WS_OBJECT_COUNT)):
        o = WS_OBJECTS + i * OBJECT_RECORD_SIZE
        add(u32(w, o + OBJ_RESOURCE), "object")
        for k in range(5):
            add(u32(w, o + OBJ_RANDOM_IDS + 4 * k), "object")
    for i in range(u32(w, WS_ACTOR_COUNT)):
        o = WS_ACTORS + i * ACTOR_RECORD_SIZE
        add(u32(w, o + ACTOR_RESOURCE), "actor")
        for k in range(ACTOR_GRAPHIC_COUNT):
            add(u32(w, o + ACTOR_GRAPHICS + 4 * k), "actor")
    for k in range(1, ITEMS + 1):
        add(u32(w, WS_ITEM_ICONS + 4 * k), "item")
        add(u32(w, WS_ITEM_ICONS_LIT + 4 * k), "item")
        add(u32(w, WS_ITEM_CURSORS + 4 * k), "cursor")
        add(u32(w, WS_ITEM_CURSORS_ACTIVE + 4 * k), "cursor")
    for k in range(WS_RESOURCE_COUNT):
        role = "resource"
        if scene == CREATURE_SCENE:
            role = "font" if k in CREATURE_FONTS else "cursor" if k in CREATURE_CURSORS else role
        add(u32(w, WS_RESOURCES + 4 * k), role)
    palettes = {"scene": u32(w, WS_PALETTE), "title": u32(w, WS_TITLE_PALETTE), "other": set()}
    for i in range(u32(w, WS_ACTION_COUNT)):
        p = u32(w, WS_ACTIONS + i * ACTION_RECORD_SIZE + ACTION_PALETTE)
        if p and is_graphic(p):
            palettes["other"].add(p)
    for k in range(WS_RESOURCE_COUNT):
        p = u32(w, WS_RESOURCES + 4 * k)
        if p and p & 0x80000000 and is_graphic(p) and graphic_flags(resource(p)) & GRAPHIC_FLAG_PALETTE:
            palettes["other"].add(p)
    return refs, palettes


def roughness(rid, pal, frames):
    """How noisy the graphic looks under `pal`: the mean colour change
    between neighbouring pixels over the mean change between random
    pixels. The right palette gives smooth pictures (a low value); a wrong
    one scatters neighbouring indexes over unrelated colours."""
    rng = np.random.default_rng(1)
    num = den = 0.0
    p = pal.astype(np.int32)
    for k in frames:
        _, _, px = frame(rid, k)
        if px.size < 16:
            continue
        c = p[px]
        keep = px != 0
        for a, b, ka, kb in ((c[:, 1:], c[:, :-1], keep[:, 1:], keep[:, :-1]),
                             (c[1:], c[:-1], keep[1:], keep[:-1])):
            m = ka & kb
            num += np.abs(a - b).sum(axis=-1)[m].sum()
            den += m.sum()
    if den == 0:
        return None
    # Random pairs of opaque pixels for the scale.
    allc = []
    for k in frames:
        _, _, px = frame(rid, k)
        allc.append(p[px[px != 0]])
    allc = np.concatenate(allc) if allc else np.zeros((0, 3))
    if len(allc) < 16:
        return None
    i = rng.integers(0, len(allc), 4096)
    j = rng.integers(0, len(allc), 4096)
    spread = np.abs(allc[i] - allc[j]).sum(axis=-1).mean()
    return float(num / den / spread) if spread > 0 else None


def describe(g):
    count = frame_count(g)
    w, h = max((frame_header(g, k)[3:5] for k in range(count)), key=lambda s: s[0] * s[1])
    return "%d frame%s, %dx%d" % (count, "" if count == 1 else "s", w, h)


def sample_frames(g, n=6):
    count = frame_count(g)
    if count <= n:
        return list(range(count))
    return sorted(set(int(round(k * (count - 1) / (n - 1))) for k in range(n)))


# How much rougher than the best candidate the expected palette may look
# and still be kept. Palettes of one scene are often variants of each
# other (light and dark areas), which score alike.
KEEP_EXPECTED = 1.15
AMBIGUOUS = 1.05


def cmd_inventory(args):
    graphics = all_graphics()
    scenes = {}
    refs = {}                       # rid -> {scene: roles}
    for s in range(SCENE_FIRST, SCENE_LAST + 1):
        if world(s) is None:
            continue
        r, pals = scene_references(s)
        scenes[s] = pals
        for rid, roles in r.items():
            refs.setdefault(rid, {})[s] = roles
    scene_pals = {s: p["scene"] for s, p in scenes.items()}
    title_pals = {s: p["title"] for s, p in scenes.items()}
    pack_pals = {}
    for rid in graphics:
        if graphic_flags(resource(rid)) & GRAPHIC_FLAG_PALETTE:
            pack_pals.setdefault(rid_pack(rid), []).append(rid)

    inv = []
    stats = {"graphics": len(graphics), "frames": 0, "pixels": 0}
    skipped = {}
    notes = []
    for n, rid in enumerate(graphics):
        g = resource(rid)
        fl = graphic_flags(g)
        count = frame_count(g)
        sizes = [frame_header(g, k)[3:5] for k in range(count)]
        stats["frames"] += count
        stats["pixels"] += sum(w * h for w, h in sizes)
        roles = set().union(*refs.get(rid, {}).values()) if rid in refs else set()
        pack = rid_pack(rid)
        reason = None
        if fl & GRAPHIC_FLAG_PALETTE and count == 0:
            reason = "palette"
        elif fl & GRAPHIC_FLAG_HOTSPOTS or roles == {"cursor"} or rid in CURSORS:
            reason = "cursor"
        elif "font" in roles or (count >= FONT_MIN_FRAMES and sizes
                                 and max(max(s) for s in sizes) <= FONT_MAX_SIZE):
            reason = "font"
        elif count == 0 or all(w * h == 0 for w, h in sizes):
            reason = "empty"
        if reason:
            skipped.setdefault(reason, [0, 0, 0])
            skipped[reason][0] += 1
            skipped[reason][1] += count
            skipped[reason][2] += sum(w * h for w, h in sizes)
            continue

        # The palette that shows the graphic, from what draws it: the
        # scene's for its background, objects, actors, items and dialogue
        # boxes; the title's for its title; the menu's screens.
        expected, why, sure = None, "", False
        users = sorted(refs.get(rid, {}))
        if rid in MENU_GRAPHICS:
            expected, why, sure = MENU_GRAPHICS[rid], "screen", True
        elif rid == RAIN_TILE:
            expected, why, sure = scene_pals.get(RAIN_SCENE), "rain, scene %d" % RAIN_SCENE, True
        elif users:
            s = pack if pack in users else users[0]
            if refs[rid][s] == {"title"}:
                expected, why, sure = title_pals[s], "title of scene %d" % s, True
            elif refs[rid][s] & DRAWN_IN_SCENE:
                expected, why, sure = scene_pals[s], "scene %d (%s)" % (
                    s, ",".join(sorted(refs[rid][s] & DRAWN_IN_SCENE))), True
        if expected is None and pack in scene_pals:
            expected, why = scene_pals[pack], "scene %d's pack" % pack

        chosen, how = expected, why
        score, close = {}, []
        if not sure:
            # The scene's own graphics (puzzles, portraits) and the
            # graphics nothing names: the smoothest of the palettes they
            # may be shown with. A scene's title palette is left out: its
            # sepia ramp makes any picture look smooth.
            cands = set(pack_pals.get(pack, []))
            for s in users or ([pack] if pack in scenes else []):
                cands |= {scenes[s]["scene"]} | scenes[s]["other"]
            if pack in scenes:
                cands -= set(title_pals.values())
            else:
                cands |= set(scene_pals.values()) | set(title_pals.values())
            if expected:
                cands.add(expected)
            cands = sorted(c for c in cands - VARIANT_PALETTES if c and is_graphic(c)
                           and graphic_flags(resource(c)) & GRAPHIC_FLAG_PALETTE)
            score = {c: roughness(rid, palette(c), sample_frames(g)) for c in cands}
            score = {c: v for c, v in score.items() if v is not None}
            if score:
                best = min(score, key=score.get)
                if expected is None or expected not in score:
                    chosen, how = best, "smoothest"
                elif score[expected] > KEEP_EXPECTED * score[best]:
                    chosen, how = best, "smoothest"
                # Runners-up of another layout that score about as well.
                close = [c for c in score if c != chosen and score[c] <= AMBIGUOUS * score[chosen]
                         and not similar_palettes(c, chosen)]
        if chosen is None:
            skipped.setdefault("no palette", [0, 0, 0])
            skipped["no palette"][0] += 1
            notes.append("%08X: no palette found, skipped" % rid)
            continue
        if len({scene_pals[s] for s in users if refs[rid][s] & DRAWN_IN_SCENE}) > 1:
            notes.append("%08X: shown in scenes %s with palettes %s; %08X taken" % (
                rid, users, " ".join("%08X" % scene_pals[s] for s in users), chosen))
        opaque = any(w >= SCREEN_W and h >= SCREEN_H for w, h in sizes) \
            or bool(roles & {"background", "title"}) or rid in OPAQUE
        inv.append({"id": rid, "palette": chosen, "how": how, "frames": count,
                    "opaque": opaque, "roles": sorted(roles), "scenes": users})
        if not sure and score:
            inv[-1].update(expected=expected, why=why, close=close,
                           score={"%08X" % c: round(v, 3) for c, v in score.items()})
        if n % 200 == 0:
            print("  %d / %d" % (n, len(graphics)), file=sys.stderr, flush=True)

    by_neighbours(inv, notes)
    seen_palettes(inv, notes, args.palettes)
    os.makedirs(args.cache, exist_ok=True)
    json.dump({"graphics": inv, "stats": stats, "skipped": skipped, "notes": notes},
              open(os.path.join(args.cache, "inventory.json"), "w"), indent=1)
    kept_frames = sum(e["frames"] * len(palettes_of(e)) for e in inv)
    kept_px = sum(len(palettes_of(e)) * sum(w * h for w, h in (frame_header(resource(e["id"]), k)[3:5]
                                                              for k in range(e["frames"]))) for e in inv)
    print("All RES files: %d graphics, %d frames, %.1f Mpx" % (
        stats["graphics"], stats["frames"], stats["pixels"] / 1e6))
    for r, (gc, fc, px) in sorted(skipped.items()):
        print("  skipped, %-10s %4d graphics, %6d frames, %.1f Mpx" % (r, gc, fc, px / 1e6))
    print("To upscale: %d graphics, %d frames, %.1f Mpx (%d opaque graphics; %d under several palettes)" % (
        len(inv), kept_frames, kept_px / 1e6, sum(e["opaque"] for e in inv), sum("extra" in e for e in inv)))
    hows = {}
    for e in inv:
        k = e["how"].split(";")[0].split(" (")[0]
        k = "scene" if k.startswith("scene") else k
        k = "title" if k.startswith("title") else k
        hows[k] = hows.get(k, 0) + 1
    print("Palettes by:", ", ".join("%s %d" % kv for kv in sorted(hows.items())))
    print("\n".join(notes))


def seen_palettes(inv, notes, path):
    """The palette each graphic is really shown under, where the game
    shows it under another than the one above: PALETTES_FILE, made by
    `usage` from the walkthroughs. A scene's script (scene 12's cave,
    0x800C018F, and its village, 0x800C0014) or its chapter's code (scene
    13's three players, 0x800D019D .. 9F, over the scene's 0x800D0014,
    which is never shown) changes the palette, and areas fade to theirs.

    A line may name several palettes: the graphic is shown under each,
    and they are no effect of one another (scene 13's players), so the
    pack has an image under each ("extra"), the first being the main
    one. "found" keeps the palette found above, for `usage`."""
    if not path or not os.path.exists(path):
        return
    table = {}
    for line in open(path):
        line = line.split("#")[0].split()
        if len(line) >= 2:
            table[int(line[0], 16)] = [int(x, 16) for x in line[1:]]
    n = extra = 0
    for e in inv:
        e["found"] = e["palette"]
        p = table.get(e["id"])
        if p is None:
            continue
        if p[0] != e["palette"]:
            e["palette"], e["how"] = p[0], "seen under it (%s)" % os.path.basename(path)
            n += 1
        if len(p) > 1:
            e["extra"] = p[1:]
            extra += 1
    notes.append("%d graphics take the palette they are seen under, %d also others (%s)" % (n, extra, path))


def palettes_of(e):
    """The palettes the pack has images of graphic e under: the main one
    first."""
    return [e["palette"]] + e.get("extra", [])


# The engine's limit (src/hd.c FIT_REJECT): an image is drawn when the
# palette shown is an affine map of its own within this RMS, over the
# palette's entries.
FIT_REJECT = 12.0
_fits = {}


def palette_fit(a, b):
    """The RMS error of the best affine map from palette a to palette b,
    over a's entries, as the engine fits it."""
    if a == b:
        return 0.0
    if (a, b) not in _fits:
        g = resource(a)
        count, first = struct.unpack_from("<HB", g, u32(g, D3GR_PALETTE))
        use = np.zeros(256, bool)
        use[first:first + count] = True
        use[0] = use[255] = True
        pa, pb = palette(a)[use].astype(float), palette(b)[use].astype(float)
        m = np.hstack([pa, np.ones((len(pa), 1))])
        x, *_ = np.linalg.lstsq(m, pb, rcond=None)
        _fits[(a, b)] = float(np.sqrt(((m @ x - pb) ** 2).mean()))
    return _fits[(a, b)]


# A palette a graphic is drawn under that its main one cannot be mapped
# onto gets an image of its own past this share of the graphic's pixels.
EXTRA_SHARE = 0.01
# Palettes the game swaps between in one place, any of which may show
# what one of them shows: scene 13's three players (chapter9.c palette(),
# WS_RESOURCES 0..2). A graphic taken under two takes all.
SWAPPED_PALETTES = [(0x800D019D, 0x800D019E, 0x800D019F)]


def cmd_usage(args):
    """PALETTES_FILE from usage logs (SANITARIUM_HD_USAGE, src/hd.c): lines
    "id palette pixels" (hex, hex, decimal), the pixels of each graphic
    drawn while each palette was the last loaded or faded to, over a
    run. Each graphic takes the palette under which the engine can draw
    it for the most pixels. Then, while the palettes it is drawn under
    that none taken maps onto (fit past FIT_REJECT) hold more than
    EXTRA_SHARE of its pixels, the one that covers most of them is taken
    too: the pack has an image under each. Only the graphics whose
    palettes are not the one inventory finds are written."""
    inv = {e["id"]: e for e in json.load(open(os.path.join(args.cache, "inventory.json")))["graphics"]}
    seen = {}
    for path in args.logs:
        # c<N>.log is the walkthrough of chapter N: only its own scenes
        # count, not the next scene it idles in at the end.
        packs = WALKTHROUGH_SCENES.get(os.path.basename(path).split(".")[0])
        for line in open(path):
            rid, pal, n = line.split()
            rid, pal = int(rid, 16), int(pal, 16)
            if packs is None or rid_pack(rid) in packs:
                seen.setdefault(rid, {})
                seen[rid][pal] = seen[rid].get(pal, 0) + int(n)
    out = []

    def is_palette(p):
        return p and p & 0x80000000 and is_graphic(p) and graphic_flags(resource(p)) & GRAPHIC_FLAG_PALETTE
    for rid, counts in sorted(seen.items()):
        e = inv.get(rid)
        if e is None:
            continue
        counts = {p: n for p, n in counts.items() if is_palette(p)}
        total = sum(counts.values())
        if not total:
            continue
        found = e.get("found", e["palette"])
        cands = set(counts) | {found}

        def cover(c, among):
            return sum(n for p, n in among.items() if palette_fit(c, p) <= FIT_REJECT)
        best = max(cands, key=lambda c: (cover(c, counts), c == found))
        if cover(best, counts) <= cover(found, counts):
            best = found
        taken = [best]
        while True:
            left = {p: n for p, n in counts.items() if all(palette_fit(c, p) > FIT_REJECT for c in taken)}
            if sum(left.values()) <= EXTRA_SHARE * total:
                break
            taken.append(max(left, key=lambda c: (cover(c, left), -c)))
        for group in SWAPPED_PALETTES:
            if len(set(taken) & set(group)) >= 2:
                taken += [p for p in group if p not in taken]
        if taken != [found]:
            seen_as = ", ".join("%08X %.0f%%" % (p, 100.0 * n / total)
                                for p, n in sorted(counts.items(), key=lambda kv: -kv[1])[:4])
            out.append("%s  # was %08X; drawn under %s" % (
                " ".join("%08X" % x for x in [rid] + taken), found, seen_as))
    with open(args.palettes, "w") as f:
        f.write("# The palette each graphic is seen under, where it is not the one\n"
                "# tools/hd_pack.py inventory finds (tools/hd_pack.py usage, docs/hd.md).\n")
        f.write("\n".join(out) + "\n")
    print("%s: %d graphics, %d with images under several palettes" % (
        args.palettes, len(out), sum(1 for x in out if len(x.split("#")[0].split()) > 2)))


# The scenes of each chapter of the walkthroughs (docs/walkthrough.md).
WALKTHROUGH_SCENES = {"c1": [5], "c2": [6], "c3": [7], "c4": [8, 15, 14], "c5": [9], "c6": [10],
                      "c7": [11], "c8": [12], "c9": [16, 13, 17]}


def by_neighbours(inv, notes):
    """A puzzle's graphics lie together in its scene's pack, its background
    first, then its palette. A graphic whose candidates score alike takes
    the palette of the graphic before it in the pack that was decided
    clearly, when that palette scores nearly as well as its best."""
    decided = [e for e in inv if "score" in e]
    clear = [e for e in decided if not e["close"]]
    for e in decided:
        g = resource(e["id"])
        if e["close"]:
            before = [c for c in clear if rid_pack(c["id"]) == rid_pack(e["id"]) and c["id"] < e["id"]]
            best = min(e["score"].values())
            if before:
                pick = before[-1]
                v = e["score"].get("%08X" % pick["palette"])
                if v is not None and v <= KEEP_EXPECTED * best and pick["palette"] != e["palette"]:
                    e["palette"], e["how"] = pick["palette"], "like %08X before it" % pick["id"]
            notes.append("%08X (%s): ambiguous, %s; took %08X (%s)" % (
                e["id"], describe(g), ", ".join("%s %.3f" % kv for kv in sorted(e["score"].items())),
                e["palette"], e["how"]))
        elif e["palette"] != e["expected"] and e["expected"]:
            notes.append("%08X (%s): %08X (%.3f) over %08X (%.3f, %s)" % (
                e["id"], describe(g), e["palette"], e["score"]["%08X" % e["palette"]], e["expected"],
                e["score"].get("%08X" % e["expected"], 0), e["why"]))


_similar = {}


def similar_palettes(a, b):
    """Whether two palettes are variants of one (the same colours, lighter
    or darker): their colours correlate index by index."""
    key = (min(a, b), max(a, b))
    if key not in _similar:
        pa, pb = palette(a).astype(float).ravel(), palette(b).astype(float).ravel()
        _similar[key] = bool(np.corrcoef(pa, pb)[0, 1] > 0.9) if pa.std() and pb.std() else False
    return _similar[key]

# ---------------------------------------------------------------------------
# Upscaling (the pilot's recommendation, tools/upscale_pilot.py).

TILE = 512                  # input pixels; large images go in tiles
OVERLAP = 32                # feathered overlap between tiles
PAD = 8                     # context around a frame, cut off afterwards
MODEL_FILE = "RealESRGAN_x4plus.pth"
TONE_SIGMA = 1.5
NEAR_BLACK = 40             # shadow colours: every channel below this
SHADOW_MIN_PIXELS = 8       # a checker this small is detail, not shadow
SHADOW_ALPHA = 0.5
SHADOW_REACH = 12
SHADOW_HOLES = 3            # transparent neighbours of a checker pixel

_model = None


def pick_device(name="auto"):
    """The torch device: an NVIDIA GPU (cuda), an Apple one (mps), else
    the processor."""
    import torch
    if name != "auto":
        return name
    if torch.cuda.is_available():
        return "cuda"
    return "mps" if torch.backends.mps.is_available() else "cpu"


def load_model(models, device="auto"):
    global _model
    if _model is None:
        import spandrel
        import torch
        m = spandrel.ModelLoader().load_from_file(os.path.join(models, MODEL_FILE))
        device = pick_device(device)
        m.to(torch.device(device)).eval()
        # Half precision: 1.6 times faster on MPS; it changes the 4x
        # output by 0.06 levels on average (tower background). A
        # processor is slower with it.
        if device != "cpu":
            m.model.half()
        print("upscaling on %s" % device, flush=True)
        _model = m
    return _model


def model_4x(m, x):
    """The model on a 1 x 3 x h x w float tensor in 0..1, on its device
    and in its precision; h x w x 3 floats back, at 4x."""
    import torch
    p = next(m.model.parameters())
    with torch.no_grad():
        return m.model(x.to(p.device, p.dtype)).float().clamp(0, 1).cpu()[0].permute(1, 2, 0).numpy()


def run_model(m, rgb):
    """The model on an RGB image, in tiles with feathered overlap; float
    result at 4x."""
    import torch
    h, w, _ = rgb.shape
    s = m.scale
    x = torch.from_numpy(rgb.astype(np.float32) / 255).permute(2, 0, 1)[None]

    def model(t):
        return model_4x(m, t)
    if h <= TILE and w <= TILE:
        return model(x)
    out = np.zeros((h * s, w * s, 3), np.float32)
    weight = np.zeros((h * s, w * s, 1), np.float32)
    step = TILE - 2 * OVERLAP

    def starts(n):
        if n <= TILE:
            return [0]
        r = list(range(0, n - TILE + 1, step))
        if r[-1] + TILE < n:
            r.append(n - TILE)
        return r
    for ty in starts(h):
        for tx in starts(w):
            th, tw = min(TILE, h - ty), min(TILE, w - tx)
            y = model(x[:, :, ty:ty + th, tx:tx + tw])
            # Weights ramp up over the overlap from each tile edge that
            # meets another tile, so the seams blend away.
            wy = np.ones(th * s, np.float32)
            wx = np.ones(tw * s, np.float32)
            ramp = (np.arange(OVERLAP * s, dtype=np.float32) + 0.5) / (OVERLAP * s)
            if ty > 0:
                wy[:OVERLAP * s] = ramp
            if ty + th < h:
                wy[-OVERLAP * s:] = np.minimum(wy[-OVERLAP * s:], ramp[::-1])
            if tx > 0:
                wx[:OVERLAP * s] = ramp
            if tx + tw < w:
                wx[-OVERLAP * s:] = np.minimum(wx[-OVERLAP * s:], ramp[::-1])
            wt = np.outer(wy, wx)[:, :, None]
            out[ty * s:(ty + th) * s, tx * s:(tx + tw) * s] += y * wt
            weight[ty * s:(ty + th) * s, tx * s:(tx + tw) * s] += wt
    return out / weight


def upscale2(m, rgb):
    """RGB to 2x: the model at 4x, then an area filter down to 2x."""
    import cv2
    h, w, _ = rgb.shape
    y = run_model(m, rgb)
    return cv2.resize(y, (SCALE * w, SCALE * h), interpolation=cv2.INTER_AREA) * 255


def tone_restore(up, orig):
    """Puts the original's low frequencies back: the blurred original minus
    the blurred output (both at 1x), upscaled and added. Fixes the darker
    shadows and the colour drift of the model, keeps its detail. Float in
    and out."""
    import cv2
    h, w, _ = orig.shape
    down = cv2.resize(up, (w, h), interpolation=cv2.INTER_AREA)
    delta = cv2.GaussianBlur(orig.astype(np.float32), (0, 0), TONE_SIGMA) \
        - cv2.GaussianBlur(down, (0, 0), TONE_SIGMA)
    return up + cv2.resize(delta, (SCALE * w, SCALE * h), interpolation=cv2.INTER_CUBIC)


def edge_extend(rgb, known, rounds=12):
    """Fills the pixels not `known` with the colours of the nearest known
    ones, so the model sees no key colour at a sprite's outline."""
    import cv2
    img = rgb.astype(np.float32)
    k = known.astype(np.float32)
    for _ in range(rounds):
        if k.min() > 0:
            break
        n = cv2.blur(k, (3, 3), borderType=cv2.BORDER_CONSTANT)
        s = cv2.blur(img * k[:, :, None], (3, 3), borderType=cv2.BORDER_CONSTANT)
        grow = (k == 0) & (n > 0)
        img[grow] = s[grow] / n[grow][:, None]
        k[grow] = 1
    if k.max() > 0:
        img[k == 0] = img[k > 0].mean(axis=0)
    return img


def shadow_pixels(px, pal):
    """A sprite's shadow. The game draws shadows as a checker of an opaque
    near-black index (Max's 254, RGB 8, 12, 12), solid in places (between
    the legs); the engine has no shadow index of its own. The checker's
    pixels are found first: near-black, with at least SHADOW_HOLES of
    their four neighbours transparent, in groups (diagonally connected) of SHADOW_MIN_PIXELS or
    more. The shadow is then every pixel of the checker's indexes within
    SHADOW_REACH pixels of the checker: its solid parts, not the dark
    detail of the body further up."""
    import cv2
    p = np.pad(px, 1)
    c = p[1:-1, 1:-1]
    dark = (pal[:, 0] < NEAR_BLACK) & (pal[:, 1] < NEAR_BLACK) & (pal[:, 2] < NEAR_BLACK)
    dark[0] = False
    # Three of four: the dither is not always a perfect checker (pairs
    # of pixels one above the other in Grimwall's).
    holes = (p[:-2, 1:-1] == 0).astype(np.uint8) + (p[2:, 1:-1] == 0) + (p[1:-1, :-2] == 0) + (p[1:-1, 2:] == 0)
    iso = dark[c] & (holes >= SHADOW_HOLES)
    if iso.sum() < SHADOW_MIN_PIXELS:
        return np.zeros_like(iso)
    n, lab, st, _ = cv2.connectedComponentsWithStats(iso.astype(np.uint8), connectivity=8)
    big = np.zeros(n, bool)
    big[1:] = st[1:, cv2.CC_STAT_AREA] >= SHADOW_MIN_PIXELS
    seeds = big[lab]
    if not seeds.any():
        return seeds
    # Grown from the checker through its own indexes, SHADOW_REACH steps.
    same = np.isin(px, np.unique(px[seeds])).astype(np.uint8)
    out = seeds.astype(np.uint8)
    for _ in range(SHADOW_REACH):
        grown = cv2.dilate(out, np.ones((3, 3), np.uint8)) & same
        if (grown == out).all():
            break
        out = grown
    return out > 0


def process_frame(m, px, pal, opaque):
    """One frame to (2x RGB or RGBA uint8, has alpha)."""
    import cv2
    h, w = px.shape
    rgb = pal[px]
    if opaque or not (px == 0).any():
        src = cv2.copyMakeBorder(rgb, PAD, PAD, PAD, PAD, cv2.BORDER_REFLECT_101) \
            if min(h, w) > PAD else cv2.copyMakeBorder(rgb, PAD, PAD, PAD, PAD, cv2.BORDER_REPLICATE)
        up = upscale2(m, src)
        up = tone_restore(up, src)[SCALE * PAD:SCALE * (PAD + h), SCALE * PAD:SCALE * (PAD + w)]
        return up.round().clip(0, 255).astype(np.uint8), False

    shadow = shadow_pixels(px, pal)
    body = (px != 0) & ~shadow
    if not body.any() and not shadow.any():
        return np.zeros((SCALE * h, SCALE * w, 4), np.uint8), True
    known = np.pad(body, PAD)
    src = edge_extend(np.pad(rgb, ((PAD, PAD), (PAD, PAD), (0, 0))), known)
    up = upscale2(m, src.round().clip(0, 255).astype(np.uint8))
    up = tone_restore(up, src)[SCALE * PAD:SCALE * (PAD + h), SCALE * PAD:SCALE * (PAD + w)]

    # The outline: Lanczos, then contrast x2 around 0.5, a soft 1 px edge.
    a = cv2.resize(np.pad(body, PAD).astype(np.float32), (SCALE * (w + 2 * PAD), SCALE * (h + 2 * PAD)),
                   interpolation=cv2.INTER_LANCZOS4)
    a = np.clip((a - 0.5) * 2 + 0.5, 0, 1)[SCALE * PAD:SCALE * (PAD + h), SCALE * PAD:SCALE * (PAD + w)]
    if shadow.any():
        # The checker closed into one area, upscaled and softened: black
        # at half alpha under the body.
        closed = cv2.morphologyEx(np.pad(shadow, PAD).astype(np.uint8), cv2.MORPH_CLOSE,
                                  np.ones((3, 3), np.uint8)).astype(np.float32)
        s = cv2.resize(closed, (SCALE * (w + 2 * PAD), SCALE * (h + 2 * PAD)), interpolation=cv2.INTER_LINEAR)
        s = cv2.GaussianBlur(s, (0, 0), 1.0)
        s = np.clip(s, 0, 1)[SCALE * PAD:SCALE * (PAD + h), SCALE * PAD:SCALE * (PAD + w)] * SHADOW_ALPHA
        out_a = a + s * (1 - a)
        up = up * (a / np.maximum(out_a, 1e-6))[:, :, None]
        a = out_a
    up = np.where(a[:, :, None] > 0, up, 0)
    alpha = (a * 255).round().astype(np.uint8)
    rgba = np.dstack([up.round().clip(0, 255).astype(np.uint8), alpha])
    rgba[alpha == 0, :3] = 0
    return rgba, True


def cache_path(cache, rid, k, pal):
    return os.path.join(cache, "frames", "%08X" % rid, "%04d_%08X.png" % (k, pal))


def cmd_run(args):
    import torch
    from PIL import Image
    inv = json.load(open(os.path.join(args.cache, "inventory.json")))["graphics"]
    if args.only:
        only = {int(x, 16) for x in args.only.split(",")}
        inv = [e for e in inv if e["id"] in only]
    todo = []
    for e in inv:
        g = resource(e["id"])
        for pal in palettes_of(e):
            for k in range(e["frames"]):
                w, h = frame_header(g, k)[3:5]
                if w and h:
                    todo.append((e, k, pal, w * h))
    total_px = sum(t[3] for t in todo)
    m = load_model(args.models, args.device)
    log = open(os.path.join(args.cache, "run.log"), "a")
    done_px = new_px = 0
    seen = {}               # identical frames are done once
    t0 = time.time()
    last = 0
    for n, (e, k, pal_id, npx) in enumerate(todo):
        path = cache_path(args.cache, e["id"], k, pal_id)
        done_px += npx
        if os.path.exists(path):
            continue
        _, _, px = frame(e["id"], k)
        pal = palette(pal_id)
        key = hashlib.sha1(px.tobytes() + bytes(px.shape[0].to_bytes(2, "little")) + pal.tobytes()
                           + bytes([e["opaque"]])).hexdigest()
        os.makedirs(os.path.dirname(path), exist_ok=True)
        if key in seen and os.path.exists(seen[key]):
            import shutil
            shutil.copyfile(seen[key], path + ".tmp")
        else:
            img, _ = process_frame(m, px, pal, e["opaque"])
            Image.fromarray(img).save(path + ".tmp", "PNG", compress_level=1)
            new_px += npx
        os.replace(path + ".tmp", path)
        seen[key] = path
        now = time.time()
        if now - last > 30 or n == len(todo) - 1:
            last = now
            rate = new_px / max(now - t0, 1e-6)
            eta = (total_px - done_px) / rate if rate else 0
            msg = "%s %d/%d frames, %.1f/%.1f Mpx, %.2f s/Mpx, eta %.0f min (%08X)" % (
                time.strftime("%H:%M:%S"), n + 1, len(todo), done_px / 1e6, total_px / 1e6,
                1e6 / rate if rate else 0, eta / 60, e["id"])
            print(msg, flush=True)
            log.write(msg + "\n")
            log.flush()
            if torch.backends.mps.is_available():
                torch.mps.empty_cache()
    msg = "done: %d frames, %.1f Mpx in %.1f min" % (len(todo), total_px / 1e6, (time.time() - t0) / 60)
    print(msg)
    log.write(msg + "\n")

# ---------------------------------------------------------------------------
# QOI (qoiformat.org), vectorised with numpy.

QOI_OP_INDEX, QOI_OP_DIFF, QOI_OP_LUMA, QOI_OP_RUN = 0x00, 0x40, 0x80, 0xC0
QOI_OP_RGB, QOI_OP_RGBA = 0xFE, 0xFF
QOI_END = b"\0\0\0\0\0\0\0\1"


def qoi_encode(img):
    """A QOI file of an h x w x 3 or 4 uint8 image. Every decision of the
    reference encoder depends only on the previous pixel and on the last
    pixel seen with each hash, so it is made for all pixels at once."""
    h, w, ch = img.shape
    n = h * w
    px = img.reshape(n, ch).astype(np.int32)
    if ch == 3:
        px = np.hstack([px, np.full((n, 1), 255, np.int32)])
    prev = np.vstack([[0, 0, 0, 255], px[:-1]])
    same = (px == prev).all(axis=1)

    # Runs: each maximal stretch of `same`, cut into chunks of 62.
    starts = same & ~np.concatenate([[False], same[:-1]])
    run_pos = np.arange(n) - np.maximum.accumulate(np.where(starts, np.arange(n), 0))
    run_end = same & ~np.concatenate([same[1:], [False]])
    chunk_end = same & ((run_pos % 62 == 61) | run_end)
    run_len = run_pos % 62 + 1

    # The index: the last earlier pixel with the same hash. A run at the
    # very start repeats the decoder's initial pixel, which the reference
    # encoder never puts in the index (and some decoders do not either):
    # those pixels count for no hash.
    hsh = (px[:, 0] * 3 + px[:, 1] * 5 + px[:, 2] * 7 + px[:, 3] * 11) % 64
    leading = np.logical_and.accumulate(same)
    order = np.argsort(np.where(leading, -1 - np.arange(n), hsh), kind="stable")
    hs = np.where(leading, -1 - np.arange(n), hsh)[order]
    before = np.full(n, -1)
    has = np.concatenate([[False], hs[1:] == hs[:-1]])
    before[order[has]] = order[np.nonzero(has)[0] - 1]
    in_index = (before >= 0) & (px[np.maximum(before, 0)] == px).all(axis=1)

    d = (px - prev + 128) % 256 - 128          # wrap-around differences
    dr, dg, db = d[:, 0], d[:, 1], d[:, 2]
    a_same = d[:, 3] == 0
    diff = a_same & (dr >= -2) & (dr <= 1) & (dg >= -2) & (dg <= 1) & (db >= -2) & (db <= 1)
    drg, dbg = dr - dg, db - dg
    luma = a_same & (dg >= -32) & (dg <= 31) & (drg >= -8) & (drg <= 7) & (dbg >= -8) & (dbg <= 7)

    op = np.zeros(n, np.int8)       # 0 none, 1 run, 2 index, 3 diff, 4 luma, 5 rgb, 6 rgba
    rest = ~same
    op[chunk_end] = 1
    for code, mask in ((2, in_index), (3, diff), (4, luma), (5, a_same), (6, np.ones(n, bool))):
        sel = rest & mask
        op[sel] = code
        rest &= ~mask
    size = np.array([0, 1, 1, 1, 2, 4, 5], np.int64)[op]
    at = np.concatenate([[0], np.cumsum(size)[:-1]])
    body = np.zeros(int(size.sum()), np.uint8)
    u = px.astype(np.uint8)

    s = op == 1
    body[at[s]] = QOI_OP_RUN | (run_len[s] - 1)
    s = op == 2
    body[at[s]] = QOI_OP_INDEX | hsh[s]
    s = op == 3
    body[at[s]] = QOI_OP_DIFF | (dr[s] + 2) << 4 | (dg[s] + 2) << 2 | (db[s] + 2)
    s = op == 4
    body[at[s]] = QOI_OP_LUMA | (dg[s] + 32)
    body[at[s] + 1] = (drg[s] + 8) << 4 | (dbg[s] + 8)
    s = op == 5
    body[at[s]] = QOI_OP_RGB
    for c in range(3):
        body[at[s] + 1 + c] = u[s, c]
    s = op == 6
    body[at[s]] = QOI_OP_RGBA
    for c in range(4):
        body[at[s] + 1 + c] = u[s, c]
    header = b"qoif" + struct.pack(">IIBB", w, h, ch, 0)
    return header + body.tobytes() + QOI_END


def qoi_decode(data):
    """A plain QOI decoder (as the spec's), for `check`."""
    assert data[:4] == b"qoif", "not QOI"
    w, h, ch, _ = struct.unpack_from(">IIBB", data, 4)
    out = bytearray(w * h * 4)
    index = [(0, 0, 0, 0)] * 64
    r, g, b, a = 0, 0, 0, 255
    p = 14
    run = 0
    end = len(data) - len(QOI_END)
    for i in range(w * h):
        if run:
            run -= 1
        elif p < end:
            b1 = data[p]
            p += 1
            if b1 == QOI_OP_RGB:
                r, g, b = data[p], data[p + 1], data[p + 2]
                p += 3
            elif b1 == QOI_OP_RGBA:
                r, g, b, a = data[p], data[p + 1], data[p + 2], data[p + 3]
                p += 4
            elif b1 & 0xC0 == QOI_OP_INDEX:
                r, g, b, a = index[b1]
            elif b1 & 0xC0 == QOI_OP_DIFF:
                r = (r + (b1 >> 4 & 3) - 2) & 255
                g = (g + (b1 >> 2 & 3) - 2) & 255
                b = (b + (b1 & 3) - 2) & 255
            elif b1 & 0xC0 == QOI_OP_LUMA:
                b2 = data[p]
                p += 1
                vg = (b1 & 0x3F) - 32
                r = (r + vg - 8 + (b2 >> 4 & 15)) & 255
                g = (g + vg) & 255
                b = (b + vg - 8 + (b2 & 15)) & 255
            else:
                run = b1 & 0x3F
            index[(r * 3 + g * 5 + b * 7 + a * 11) % 64] = (r, g, b, a)
        out[4 * i:4 * i + 4] = bytes((r, g, b, a))
    assert data[end:] == QOI_END, "no end marker"
    img = np.frombuffer(bytes(out), np.uint8).reshape(h, w, 4)
    return img if ch == 4 else img[:, :, :3]

# ---------------------------------------------------------------------------
# The pack.

MAGIC = b"SANH"
VERSION = 2                 # several entries a frame, one per palette
VERSION_ONE = 1             # one entry a frame, still read
HEADER = struct.Struct("<4sIII")
ENTRY = struct.Struct("<IIHHIIII")
FLAG_ALPHA = 1


def cmd_build(args):
    from PIL import Image
    inv = json.load(open(os.path.join(args.cache, "inventory.json")))["graphics"]
    entries = []
    missing = 0
    for e in inv:
        g = resource(e["id"])
        for pal in palettes_of(e):
            for k in range(e["frames"]):
                w, h = frame_header(g, k)[3:5]
                if not (w and h):
                    continue
                path = cache_path(args.cache, e["id"], k, pal)
                if not os.path.exists(path):
                    missing += 1
                    continue
                entries.append((e["id"], k, pal, w, h, path))
    entries.sort()          # by id, frame, palette
    tmp = args.out + ".tmp"
    t0 = time.time()
    with open(tmp, "wb") as f:
        f.write(HEADER.pack(MAGIC, VERSION, len(entries), SCALE))
        table = HEADER.size
        f.write(b"\0" * (ENTRY.size * len(entries)))
        rows = []
        for n, (rid, k, pal, w, h, path) in enumerate(entries):
            img = np.array(Image.open(path))
            assert img.shape[:2] == (SCALE * h, SCALE * w), path
            alpha = img.shape[2] == 4
            if alpha and (img[:, :, 3] == 255).all():
                img, alpha = img[:, :, :3], False
            q = qoi_encode(img)
            rows.append(ENTRY.pack(rid, k, SCALE * w, SCALE * h, pal, FLAG_ALPHA if alpha else 0, f.tell(), len(q)))
            f.write(q)
            if n % 2000 == 0:
                print("%d / %d, %.0f MB" % (n, len(entries), f.tell() / 1e6), flush=True)
        f.seek(table)
        f.write(b"".join(rows))
        size = f.seek(0, 2)
    os.replace(tmp, args.out)
    print("%s: %d images, %.1f MB, %d frames missing from the cache, %.1f min" % (
        args.out, len(entries), size / 1e6, missing, (time.time() - t0) / 60))


def read_index(path):
    data = open(path, "rb").read()
    magic, version, count, scale = HEADER.unpack_from(data, 0)
    assert magic == MAGIC, "not an HD pack"
    assert version in (VERSION, VERSION_ONE), "version %d" % version
    rows = [ENTRY.unpack_from(data, HEADER.size + i * ENTRY.size) for i in range(count)]
    return data, version, scale, rows


def cmd_check(args):
    from PIL import Image
    data, version, scale, rows = read_index(args.out)
    problems = 0
    keys = [(r[0], r[1]) + ((r[4],) if version != VERSION_ONE else ()) for r in rows]
    if keys != sorted(keys) or len(set(keys)) != len(keys):
        print("entries not sorted or repeated")
        problems += 1
    end = HEADER.size + ENTRY.size * len(rows)
    for rid, k, w, h, pal, flags, off, size in rows:
        if off < end or off + size > len(data) or data[off:off + 4] != b"qoif":
            print("%08X %d: bad offset or data" % (rid, k))
            problems += 1
            continue
        qw, qh, ch = struct.unpack_from(">IIB", data, off + 4)
        if (qw, qh) != (w, h) or ch != (4 if flags & FLAG_ALPHA else 3):
            print("%08X %d: QOI %dx%dx%d, entry %dx%d flags %d" % (rid, k, qw, qh, ch, w, h, flags))
            problems += 1
        g = resource(rid)
        if g is not None and k < frame_count(g):
            fw, fh = frame_header(g, k)[3:5]
            if (fw * scale, fh * scale) != (w, h):
                print("%08X %d: %dx%d, the frame is %dx%d" % (rid, k, w, h, fw, fh))
                problems += 1
    pillow_qoi = "QOI" in Image.registered_extensions().values()
    rng = random.Random(args.seed)
    small = [r for r in rows if r[2] * r[3] <= 300 * 300]
    sample = rng.sample(small, min(args.sample, len(small)))
    sample += [max(rows, key=lambda r: r[2] * r[3])]
    for rid, k, w, h, pal, flags, off, size in sample:
        img = qoi_decode(data[off:off + size])
        ok = img.shape == (h, w, 4 if flags & FLAG_ALPHA else 3)
        if ok and pillow_qoi:
            # A second, independent decoder.
            ok = np.array_equal(np.array(Image.open(io.BytesIO(data[off:off + size]))), img)
        path = cache_path(args.cache, rid, k, pal)
        if ok and os.path.exists(path):
            ref = np.array(Image.open(path))
            if ref.shape[2] == 4 and not flags & FLAG_ALPHA:
                ref = ref[:, :, :3]
            ok = np.array_equal(ref, img)
        if not ok:
            print("%08X %d: decodes wrong" % (rid, k))
            problems += 1
    alpha = sum(1 for r in rows if r[5] & FLAG_ALPHA)
    frames = len({(r[0], r[1]) for r in rows})
    print("%s: version %d, scale %d, %d images (%d with alpha) of %d frames, %d graphics, %.1f MB, "
          "%.0f Mpx; %d decoded back%s; %d problems" % (
              args.out, version, scale, len(rows), alpha, frames, len({r[0] for r in rows}),
              len(data) / 1e6, sum(r[2] * r[3] for r in rows) / 1e6, len(sample),
              " (also by Pillow)" if pillow_qoi else "", problems))
    return 1 if problems else 0

# ---------------------------------------------------------------------------
# Sheets to check by eye.


def cmd_sheets(args):
    from PIL import Image, ImageDraw
    inv = {e["id"]: e for e in json.load(open(os.path.join(args.cache, "inventory.json")))["graphics"]}
    os.makedirs(args.out_dir, exist_ok=True)
    rng = random.Random(args.seed)
    ids = [int(x, 16) for x in args.ids.split(",")] if args.ids else []
    ids += rng.sample(sorted(inv), args.random)
    bg = (args.bg, args.bg, args.bg)
    for rid, pal_id in [(r, p) for r in ids for p in palettes_of(inv[r])]:
        e = inv[rid]
        pal = palette(pal_id)
        frames = list(range(e["frames"]))
        if len(frames) > args.max_frames:
            frames = frames[::(len(frames) + args.max_frames - 1) // args.max_frames]
        tiles = []
        for k in frames:
            path = cache_path(args.cache, rid, k, pal_id)
            if not os.path.exists(path):
                continue
            _, _, px = frame(rid, k)
            hd = Image.open(path).convert("RGBA")
            orig = Image.fromarray(np.dstack([pal[px], np.where(px == 0, 0, 255).astype(np.uint8)])
                                   if not e["opaque"] else np.dstack([pal[px], np.full(px.shape, 255, np.uint8)]))
            orig = orig.resize(hd.size, Image.NEAREST)
            pair = Image.new("RGB", (hd.width * 2 + 8, hd.height), bg)
            pair.paste(orig, (0, 0), orig)
            pair.paste(hd, (hd.width + 8, 0), hd)
            tiles.append(pair)
        if not tiles:
            continue
        # Large images alone; small ones in rows.
        width = max(min(sum(t.width + 8 for t in tiles), 2400), max(t.width for t in tiles))
        rows, row, x = [], [], 0
        for t in tiles:
            if row and x + t.width > width:
                rows.append(row)
                row, x = [], 0
            row.append(t)
            x += t.width + 8
        rows.append(row)
        hgt = sum(max(t.height for t in r) + 8 for r in rows) + 30
        sheet = Image.new("RGB", (width, hgt), (60, 60, 60))
        y = 30
        for r in rows:
            x = 0
            for t in r:
                sheet.paste(t, (x, y))
                x += t.width + 8
            y += max(t.height for t in r) + 8
        ImageDraw.Draw(sheet).text((6, 8), "%08X, palette %08X (%s), frames %s; left original 2x nearest, "
                                   "right HD, 1:1" % (rid, pal_id, e["how"], frames if len(frames) < 12
                                                      else "%d of %d" % (len(frames), e["frames"])),
                                   fill=(240, 240, 240))
        name = "%08X.png" % rid if pal_id == e["palette"] else "%08X_%08X.png" % (rid, pal_id)
        sheet.save(os.path.join(args.out_dir, name))
        print(name)


def main():
    global DATA
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("command", choices=("inventory", "run", "build", "check", "sheets", "usage"))
    p.add_argument("logs", nargs="*", help="usage: the usage logs")
    p.add_argument("--palettes", default=os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                                      "hd_palettes.txt"),
                   help="the palettes graphics are seen under (made by usage)")
    p.add_argument("--data", default="data")
    p.add_argument("--cache", default="backup/hd-cache")
    p.add_argument("--models", default="backup/models")
    p.add_argument("--out", default="data/HD.pak")
    p.add_argument("--device", default="auto", help="run: auto, cuda, mps or cpu")
    p.add_argument("--only", help="resource ids in hex, comma separated")
    p.add_argument("--sample", type=int, default=40)
    p.add_argument("--seed", type=int, default=1)
    p.add_argument("--out-dir")
    p.add_argument("--ids", help="sheets: resource ids in hex, comma separated")
    p.add_argument("--random", type=int, default=0)
    p.add_argument("--max-frames", type=int, default=12)
    p.add_argument("--bg", type=int, default=128, help="sheets: grey behind sprites")
    args = p.parse_args()
    DATA = args.data
    r = {"inventory": cmd_inventory, "run": cmd_run, "build": cmd_build, "check": cmd_check,
         "sheets": cmd_sheets, "usage": cmd_usage}[args.command](args)
    sys.exit(r or 0)


if __name__ == "__main__":
    main()
