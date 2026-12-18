#!/usr/bin/env python3
"""Generates Lantern Grove's sprite atlases (Sprite Slicer JSON + PNG) and sound effects.

Run from anywhere: python3 tools/make_assets.py. Everything is written into resources/.
The pixel art is defined below as text grids, one character per pixel (see PALETTE)."""
import json, math, os, random, struct, wave, zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SPRITES = os.path.join(ROOT, "resources", "sprites")
SOUNDS = os.path.join(ROOT, "resources", "sounds")

PALETTE = {
    ".": None,
    "k": (24, 18, 36), "K": (52, 40, 70),           # outline, shadow
    "c": (68, 92, 140), "C": (96, 128, 186),        # cloak
    "s": (236, 196, 160),                           # skin
    "y": (255, 214, 92), "Y": (255, 246, 196), "o": (240, 132, 40), "r": (200, 64, 40),  # flame
    "g": (46, 102, 62), "G": (74, 150, 82), "h": (122, 194, 104),   # foliage
    "b": (92, 60, 40), "B": (130, 88, 56),          # bark / wood
    "d": (34, 54, 44), "D": (44, 70, 54), "e": (56, 86, 62),       # grass floor
    "p": (96, 84, 72), "P": (128, 114, 96), "q": (156, 142, 120),  # stone
    "w": (20, 14, 40), "W": (60, 40, 100), "v": (140, 90, 220), "V": (220, 190, 255),  # wisp
    "R": (220, 40, 60), "m": (120, 20, 40),          # heart
    "x": (255, 255, 255), "z": (40, 36, 56),
}

def grid(text):
    rows = [r for r in text.strip("\n").split("\n")]
    return [r.strip() for r in rows]

SPR = {}

def add(name, text):
    g = grid(text)
    w = max(len(r) for r in g)
    SPR[name] = [r.ljust(w, ".") for r in g]

# ---- Keeper (player), 16x16 ----
KEEPER_BODY = """
......kkkk......
.....kCCCCk.....
....kCCccCCk....
....kCkssKCk....
....kCsksksk....
....kCssssCk....
...kcCCssCCck...
..kccCCCCCCcck..
..kcCCcCCcCCck..
..kcCCcCCcCCcky.
..kccCCCCCCcckYy
...kccCCCCcck.yo
...kcccccccck...
....kKk..kKk....
....kkk..kkk....
................
"""
add("keeper_idle_0", KEEPER_BODY)
add("keeper_idle_1", "\n".join(["................"] + grid(KEEPER_BODY)[:-1]))
walk_a = grid(KEEPER_BODY)
walk_b = list(walk_a)
walk_a[13] = "....kKk...kKk..."; walk_a[14] = "....kkk...kkk..."
walk_b[13] = "...kKk..kKk....."; walk_b[14] = "...kkk..kkk....."
add("keeper_walk_0", "\n".join(walk_a))
add("keeper_walk_1", KEEPER_BODY)
add("keeper_walk_2", "\n".join(walk_b))
add("keeper_walk_3", KEEPER_BODY)
hurt = [r.replace("C", "x").replace("c", "V") for r in grid(KEEPER_BODY)]
add("keeper_hurt", "\n".join(hurt))

# ---- Shadow wisp (enemy), 16x16 ----
WISP = """
................
......wwww......
....wwWWWWww....
...wWWvvvvWWw...
..wWvvvvvvvvWw..
..wWvVVvvVVvWw..
.wWvvVxvvVxvvWw.
.wWvvvvvvvvvvWw.
.wWvvvvwwvvvvWw.
.wWWvvvvvvvvWWw.
..wWWvvvvvvWWw..
..wwWWWWWWWWww..
..w.wWw.wWw.w...
....w.w..w.w....
................
................
"""
add("wisp_0", WISP)
w1 = grid(WISP); w1[12] = "...w.wWw.wWw.w.."; w1[13] = ".....w.w..w.w..."
add("wisp_1", "\n".join(w1))
w2 = grid(WISP); w2[12] = "..ww.wW..Ww.ww.."; w2[13] = "...w..w..w..w..."
add("wisp_2", "\n".join(w2))
add("wisp_hit", "\n".join(r.replace("v", "V").replace("W", "x") for r in grid(WISP)))

# ---- Ember pickup, 8x8 (padded to 16x16 for centering) ----
def pad16(text):
    g = grid(text); h = len(g); w = len(g[0])
    top = (16 - h) // 2; left = (16 - w) // 2
    rows = ["." * 16] * top + ["." * left + r + "." * (16 - w - left) for r in g]
    rows += ["." * 16] * (16 - len(rows))
    return "\n".join(rows)
EMBER = ["""
...y....
..yYy...
..yYyy..
.yYYYoy.
.yYYYoy.
.oyYyoo.
..ooor..
...rr...
""", """
....y...
...yYy..
..yYYy..
.yYYYoy.
.yYYYyo.
.oyYyoo.
..ooor..
...rr...
""", """
...y....
...yy...
..yYYy..
.yYYYyo.
.oYYYoy.
.oyYyoo.
..oorr..
...rr...
"""]
for i, e in enumerate(EMBER):
    add("ember_%d" % i, pad16(e))

# ---- Shrine, 16x24 ----
SHRINE = """
................
......qqqq......
.....qPPPPq.....
....qP....Pq....
....qP.{}.Pq....
....qP.{}.Pq....
....qP....Pq....
.....qPPPPq.....
......pPPp......
......pPPp......
......pPPp......
......pPPp......
.....pPPPPp.....
....pPqqqqPp....
...pPPPPPPPPp...
...pppppppppp...
"""
add("shrine_dark", SHRINE.replace("{", "z").replace("}", "z"))
add("shrine_lit_0", SHRINE.replace("{", "y").replace("}", "o").replace("....qP.", "....qPy", 1))
add("shrine_lit_1", SHRINE.replace("{", "Y").replace("}", "y"))

# ---- Tree (16x24), rock, bush ----
add("tree", """
......gggg......
....ggGGGGgg....
...gGGhhGGGGg...
..gGGhhGGGGGGg..
..gGhhGGGGgGGg..
.gGGGGGGGgGGGGg.
.gGGgGGGGGGGgGg.
.gGGGGGgGGGGGGg.
..gGGGGGGGGgGg..
..ggGgGGGGGGgg..
...gggGGGGggg...
.....gggggg.....
.......bB.......
.......bB.......
......bbBB......
.....bb..Bb.....
""")
add("rock", """
................
................
................
................
................
.....kkkkk......
....kPqqqPkk....
...kPqqPPPPPk...
..kPqPPPPPPpPk..
..kPPPPPPPpppk..
..kpPPPPPpppppk.
..kppPPppppppk..
...kkpppppppk...
.....kkkkkkk....
................
................
""")
add("bush", """
................
................
................
................
.....gggg.......
...ggGGGGgg.....
..gGGhhGGGGgg...
.gGGhGGGGGhGGg..
.gGGGGGgGGGGGg..
.gGgGGGGGGGgGg..
..gGGGGGGgGGg...
...gggggggggg...
................
................
................
................
""")

# ---- Floor tiles 16x16 ----
def noise_tile(base, accents, seed, density=0.18):
    rnd = random.Random(seed)
    rows = []
    for y in range(16):
        r = ""
        for x in range(16):
            r += rnd.choice(accents) if rnd.random() < density else base
        rows.append(r)
    return "\n".join(rows)
add("grass_0", noise_tile("d", "De", 1))
add("grass_1", noise_tile("d", "DDeG", 2, 0.22))
add("path_0", noise_tile("p", "PK", 3, 0.25))
add("ruin_floor", "\n".join(
    ("".join("K" if (x % 8 == 0 or y % 8 == 0) else ("P" if (x * 7 + y * 3) % 11 == 0 else "p") for x in range(16)))
    for y in range(16)))
add("ruin_wall", "\n".join(
    ("".join("k" if (y % 5 == 4 or (x + (y // 5) * 4) % 8 == 0) else ("q" if y % 5 == 0 else "P") for x in range(16)))
    for y in range(16)))

# ---- Gate 32x16, closed / open ----
GATE_CLOSED = """
..kkkkkkkkkkkkkkkkkkkkkkkkkkkk..
.kqqqqqqqqqqqqqqqqqqqqqqqqqqqqk.
.kqPPPPPPPPPPPPPPPPPPPPPPPPPPqk.
.kqPkBkBkBkBkBkBkBkBkBkBkBkBPqk.
.kqPkBkBkBkBkBkBkBkBkBkBkBkBPqk.
.kqPkBkBkBkBkBkBkBkBkBkBkBkBPqk.
.kqPkBkBkBkBkBkBkBkBkBkBkBkBPqk.
.kqPkBkBkBkBkByyBkBkBkBkBkBkPqk.
.kqPkBkBkBkBkByyBkBkBkBkBkBkPqk.
.kqPkBkBkBkBkBkBkBkBkBkBkBkBPqk.
.kqPkBkBkBkBkBkBkBkBkBkBkBkBPqk.
.kqPkBkBkBkBkBkBkBkBkBkBkBkBPqk.
.kqPkBkBkBkBkBkBkBkBkBkBkBkBPqk.
.kqPkBkBkBkBkBkBkBkBkBkBkBkBPqk.
.kqPPPPPPPPPPPPPPPPPPPPPPPPPPqk.
.kkkkkkkkkkkkkkkkkkkkkkkkkkkkkk.
"""
add("gate_closed", GATE_CLOSED)
add("gate_open", "\n".join(
    (r[:4] + "." * 24 + r[28:]) if 3 <= i <= 13 else r for i, r in enumerate(grid(GATE_CLOSED))))

# ---- HUD ----
add("heart_full", """
.kk.kk..
kRRkRRk.
kRxRRRk.
kRRRRRk.
.kRRRk..
..kRk...
...k....
........
""")
add("heart_empty", """
.kk.kk..
kzzkzzk.
kzzzzzk.
kzzzzzk.
.kzzzk..
..kzk...
...k....
........
""")
add("ember_icon", EMBER[0])
add("panel", """
kkkkkkkkkkkk
kzzzzzzzzzzk
kzKKKKKKKKzk
kzKKKKKKKKzk
kzKKKKKKKKzk
kzKKKKKKKKzk
kzKKKKKKKKzk
kzKKKKKKKKzk
kzKKKKKKKKzk
kzKKKKKKKKzk
kzzzzzzzzzzk
kkkkkkkkkkkk
""")

# ---- Burst ring (lantern flare), 32x32, 3 frames ----
def ring(radius, thickness, colors):
    rows = []
    for y in range(32):
        r = ""
        for x in range(32):
            d = math.hypot(x - 15.5, y - 15.5)
            if abs(d - radius) < thickness:
                r += colors[0] if abs(d - radius) < thickness * 0.5 else colors[1]
            else:
                r += "."
        rows.append(r)
    return "\n".join(rows)
add("burst_0", ring(6, 2.0, "Yy"))
add("burst_1", ring(10, 2.0, "yo"))
add("burst_2", ring(14, 1.6, "or"))

# ---- Font, 5x7 glyphs ----
FONT = {
 "A": ".###.|#...#|#...#|#####|#...#|#...#|#...#", "B": "####.|#...#|####.|#...#|#...#|#...#|####.",
 "C": ".###.|#...#|#....|#....|#....|#...#|.###.", "D": "####.|#...#|#...#|#...#|#...#|#...#|####.",
 "E": "#####|#....|####.|#....|#....|#....|#####", "F": "#####|#....|####.|#....|#....|#....|#....",
 "G": ".###.|#...#|#....|#.###|#...#|#...#|.####", "H": "#...#|#...#|#####|#...#|#...#|#...#|#...#",
 "I": "#####|..#..|..#..|..#..|..#..|..#..|#####", "J": "..###|...#.|...#.|...#.|#..#.|#..#.|.##..",
 "K": "#...#|#..#.|###..|#..#.|#...#|#...#|#...#", "L": "#....|#....|#....|#....|#....|#....|#####",
 "M": "#...#|##.##|#.#.#|#.#.#|#...#|#...#|#...#", "N": "#...#|##..#|#.#.#|#..##|#...#|#...#|#...#",
 "O": ".###.|#...#|#...#|#...#|#...#|#...#|.###.", "P": "####.|#...#|#...#|####.|#....|#....|#....",
 "Q": ".###.|#...#|#...#|#...#|#.#.#|#..#.|.##.#", "R": "####.|#...#|#...#|####.|#.#..|#..#.|#...#",
 "S": ".####|#....|.###.|....#|....#|#...#|.###.", "T": "#####|..#..|..#..|..#..|..#..|..#..|..#..",
 "U": "#...#|#...#|#...#|#...#|#...#|#...#|.###.", "V": "#...#|#...#|#...#|#...#|.#.#.|.#.#.|..#..",
 "W": "#...#|#...#|#...#|#.#.#|#.#.#|##.##|#...#", "X": "#...#|.#.#.|..#..|..#..|.#.#.|#...#|#...#",
 "Y": "#...#|.#.#.|..#..|..#..|..#..|..#..|..#..", "Z": "#####|....#|...#.|..#..|.#...|#....|#####",
 "0": ".###.|#..##|#.#.#|#.#.#|##..#|#...#|.###.", "1": "..#..|.##..|..#..|..#..|..#..|..#..|.###.",
 "2": ".###.|#...#|....#|..##.|.#...|#....|#####", "3": "####.|....#|..##.|....#|....#|#...#|.###.",
 "4": "...#.|..##.|.#.#.|#..#.|#####|...#.|...#.", "5": "#####|#....|####.|....#|....#|#...#|.###.",
 "6": ".###.|#....|####.|#...#|#...#|#...#|.###.", "7": "#####|....#|...#.|..#..|..#..|..#..|..#..",
 "8": ".###.|#...#|.###.|#...#|#...#|#...#|.###.", "9": ".###.|#...#|#...#|.####|....#|....#|.###.",
 ".": ".....|.....|.....|.....|.....|.##..|.##..", "!": "..#..|..#..|..#..|..#..|..#..|.....|..#..",
 ":": ".....|.##..|.##..|.....|.##..|.##..|.....", "-": ".....|.....|.....|.###.|.....|.....|.....",
 "/": "....#|...#.|...#.|..#..|.#...|.#...|#....", "x": ".....|.....|#...#|.#.#.|..#..|.#.#.|#...#",
 "?": ".###.|#...#|....#|..##.|..#..|.....|..#..", ">": ".#...|..#..|...#.|....#|...#.|..#..|.#...",
 "'": "..#..|..#..|.#...|.....|.....|.....|.....", ",": ".....|.....|.....|.....|.##..|..#..|.#...",
}
FONT_NAMES = {".": "dot", "!": "bang", ":": "colon", "-": "dash", "/": "slash", "x": "times", "?": "question", ">": "arrow", "'": "quote", ",": "comma"}

# ---- PNG + atlas writing ----
def write_png(path, width, height, pixels):
    raw = b"".join(b"\x00" + bytes(pixels[y * width * 4:(y + 1) * width * 4]) for y in range(height))
    def chunk(kind, data):
        c = kind + data
        return struct.pack(">I", len(data)) + c + struct.pack(">I", zlib.crc32(c) & 0xffffffff)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(png)

def pack(name, sprites, animations, color_of, width=256, borders=None):
    """sprites: list of (name, rows). Shelf packing with 1px spacing."""
    x = y = shelf = 0
    placed = []
    for sname, rows in sprites:
        w, h = len(rows[0]), len(rows)
        if x + w > width:
            x, y, shelf = 0, y + shelf + 1, 0
        placed.append((sname, rows, x, y))
        x += w + 1
        shelf = max(shelf, h)
    height = y + shelf
    height = 1 << (height - 1).bit_length()
    pixels = bytearray(width * height * 4)
    meta_sprites = {}
    for i, (sname, rows, px, py) in enumerate(placed):
        for ry, row in enumerate(rows):
            for rx, ch in enumerate(row):
                col = color_of(ch)
                if col is None:
                    continue
                o = ((py + ry) * width + px + rx) * 4
                pixels[o:o + 4] = bytes(list(col) + [255])
        sid = "sprite_%03d" % (i + 1)
        entry = {"id": sid, "name": sname, "x": px, "y": py, "width": len(rows[0]), "height": len(rows),
                 "rotated": False, "trimmed": False, "trimX": 0, "trimY": 0,
                 "sourceWidth": len(rows[0]), "sourceHeight": len(rows), "sourceX": 0, "sourceY": 0}
        if borders and sname in borders:
            entry["border"] = borders[sname]
        meta_sprites[sid] = entry
    ids = {v["name"]: k for k, v in meta_sprites.items()}
    anims = {}
    for i, (aname, frames, frame_ms, loop) in enumerate(animations):
        anims[aname] = {"id": "anim_%03d" % (i + 1), "name": aname, "loop": loop, "reverse": False, "speed": 1,
                        "totalDuration": frame_ms * len(frames),
                        "frames": [{"sprite": ids[f], "duration": frame_ms} for f in frames]}
    write_png(os.path.join(SPRITES, name + ".png"), width, height, pixels)
    atlas = {"meta": {"app": "Sprite Slicer", "version": "1.0", "image": name + ".png", "format": "RGBA8888",
                      "width": width, "height": height, "spriteCount": len(meta_sprites), "animationCount": len(anims)},
             "sprites": meta_sprites, "animations": anims}
    with open(os.path.join(SPRITES, name + ".json"), "w") as f:
        json.dump(atlas, f, indent=1)

def main():
    os.makedirs(SPRITES, exist_ok=True)
    os.makedirs(SOUNDS, exist_ok=True)
    pack("grove", list(SPR.items()), [
        ("Idle", ["keeper_idle_0", "keeper_idle_1"], 450, True),
        ("Walk", ["keeper_walk_0", "keeper_walk_1", "keeper_walk_2", "keeper_walk_3"], 120, True),
        ("Hurt", ["keeper_hurt", "keeper_idle_0"], 80, True),
        ("Wisp", ["wisp_0", "wisp_1", "wisp_2", "wisp_1"], 140, True),
        ("WispHit", ["wisp_hit", "wisp_0"], 60, True),
        ("Ember", ["ember_0", "ember_1", "ember_2", "ember_1"], 110, True),
        ("ShrineLit", ["shrine_lit_0", "shrine_lit_1"], 180, True),
        ("Burst", ["burst_0", "burst_1", "burst_2"], 70, False),
    ], lambda ch: PALETTE[ch], borders={"panel": {"left": 3, "top": 3, "right": 3, "bottom": 3}})
    glyphs = []
    for ch, rows in FONT.items():
        glyphs.append(("glyph_" + FONT_NAMES.get(ch, ch), rows.split("|")))
    pack("font", glyphs, [], lambda ch: None if ch == "." else (255, 255, 255), width=128)
    make_sounds()

# ---- Sounds (16-bit mono WAV) ----
RATE = 22050
def write_wav(name, samples):
    with wave.open(os.path.join(SOUNDS, name + ".wav"), "wb") as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(RATE)
        w.writeframes(b"".join(struct.pack("<h", max(-32767, min(32767, int(s * 32767)))) for s in samples))

def tone(freq_fn, seconds, wave_fn=lambda p: math.sin(p), env=lambda t: 1.0, volume=0.5):
    out, phase = [], 0.0
    n = int(seconds * RATE)
    for i in range(n):
        t = i / RATE
        phase += 2 * math.pi * freq_fn(t) / RATE
        out.append(wave_fn(phase) * env(t / seconds) * volume)
    return out

def square(p):
    return 1.0 if math.sin(p) >= 0 else -1.0

def make_sounds():
    write_wav("pickup", tone(lambda t: 660 + 1400 * t, 0.16, square, lambda u: (1 - u) ** 2, 0.25))
    rnd = random.Random(7)
    write_wav("hurt", [(rnd.random() * 2 - 1) * (1 - i / 6000) ** 2 * 0.5 + 0.25 * square(i * 2 * math.pi * (220 - i * 0.02) / RATE) * (1 - i / 6000)
                       for i in range(6000)])
    write_wav("burst", [((rnd.random() * 2 - 1) * 0.35 + 0.3 * math.sin(i * 2 * math.pi * (180 + i * 0.05) / RATE)) * math.sin(math.pi * i / 7000)
                        for i in range(7000)])
    chord = [0.0] * int(1.2 * RATE)
    for k, f in enumerate([392, 494, 587, 784]):
        start = int(k * 0.09 * RATE)
        part = tone(lambda t, f=f: f, 1.2 - k * 0.09, lambda p: math.sin(p) + 0.3 * math.sin(2 * p), lambda u: (1 - u) ** 1.5, 0.16)
        for i, s in enumerate(part):
            chord[start + i] += s
    write_wav("shrine", chord)
    write_wav("wisp", tone(lambda t: 300 - 200 * t, 0.25, square, lambda u: (1 - u), 0.18))
    write_wav("gate", tone(lambda t: 110 + 30 * math.sin(t * 40), 0.6, square, lambda u: (1 - u) ** 0.5, 0.2))
    write_wav("select", tone(lambda t: 880, 0.06, square, lambda u: 1 - u, 0.2))
    # Music: a slow minor arpeggio loop (16 s)
    notes = [57, 60, 64, 67, 64, 60, 55, 59, 62, 67, 62, 59, 53, 57, 60, 65, 60, 57, 52, 56, 59, 64, 59, 56]
    beat = 16.0 / len(notes)
    music = []
    for n in notes:
        f = 440 * 2 ** ((n - 69) / 12)
        music += tone(lambda t, f=f: f, beat, lambda p: 0.6 * math.sin(p) + 0.25 * math.sin(2 * p) + 0.1 * math.sin(3 * p),
                      lambda u: min(1, u * 20) * (1 - u) ** 0.7, 0.22)
    bass_len = len(music)
    for i in range(bass_len):
        t = i / RATE
        root = [45, 43, 41, 40][int(t / 4) % 4]
        music[i] += 0.12 * math.sin(2 * math.pi * 440 * 2 ** ((root - 69) / 12) * t)
    write_wav("music_grove", music)

if __name__ == "__main__":
    main()
