#!/usr/bin/env python3
"""Generate every Raven Keep asset from one description of the table.

Outputs (into the directory given as argv[1]):
  bankNN.bin   ROM data banks (collision map, flipper maps, graphics)
  gen.h/gen.c  small tables and constants compiled into the program
  preview.png  the table art, for a human to look at
"""
import math
import sys
from pathlib import Path

from PIL import Image, ImageDraw

OUT = Path(sys.argv[1])
OUT.mkdir(parents=True, exist_ok=True)

W, H = 160, 256
KEEP_H = 120               # rows 0..119 are the upper level
BALL_R = 3.5
NDIR = 48                  # directions used for collision normals
MAT_WALL, MAT_RUBBER, MAT_SLING, MAT_GATE = 0, 1, 2, 3

# ---------------------------------------------------------------- palettes
FLOOR = (18, 14, 34)
DETAIL = (34, 29, 62)
def pal(c2, c3):
    return [FLOOR, DETAIL, c2, c3]

BG_PALS = [
    pal((122, 118, 150), (226, 226, 242)),   # 0 stone
    pal((224, 160, 40), (255, 240, 168)),    # 1 gold
    pal((200, 40, 62), (255, 188, 168)),     # 2 crimson
    pal((56, 138, 232), (200, 238, 255)),    # 3 azure
    pal((48, 162, 88), (198, 248, 190)),     # 4 moss
    pal((158, 78, 208), (238, 204, 255)),    # 5 violet
    pal((58, 52, 88), (96, 90, 128)),        # 6 unlit lamp
    [(0, 0, 0), (70, 46, 10), (232, 176, 40), (255, 255, 255)],  # 7 HUD/text
]
P_STONE, P_GOLD, P_RED, P_BLUE, P_GREEN, P_VIOLET, P_DIM, P_HUD = range(8)

OBJ_PALS = [
    [(0, 0, 0), (60, 64, 80), (168, 176, 200), (255, 255, 255)],   # 0 ball
    [(0, 0, 0), (84, 12, 24), (224, 60, 60), (255, 232, 150)],     # 1 flipper
    [(0, 0, 0), (30, 70, 190), (90, 190, 255), (230, 252, 255)],   # 2 ward
    [(0, 0, 0), (84, 52, 0), (240, 180, 40), (255, 255, 210)],     # 3 gold ball
]

def color(p, i):
    return BG_PALS[p][i]

# ---------------------------------------------------------------- geometry
# (points, half_width, material)
walls = []
def wall(pts, hw=1.0, mat=MAT_WALL):
    walls.append((pts, hw, mat))

# Keep (upper level)
wall([(4, 82), (4, 40), (8, 22), (20, 9), (38, 3), (114, 3), (132, 9),
      (146, 22), (155, 40), (155, 82)])
wall([(4, 82), (50, 101)])
wall([(155, 82), (102, 101)])

# Yard (lower level): roof, shooter lane
wall([(5, 256), (5, 146), (8, 134), (14, 126), (24, 122), (134, 122),
      (146, 125), (153, 132), (157, 142), (157, 256)])
wall([(147, 150), (147, 256)])
# one-way corner: lets the launched ball out, mirrors the top-left curve
wall([(147, 150), (147, 146), (144, 134), (138, 126), (128, 122)], 0.8, MAT_GATE)
wall([(148, 251), (156, 251)])                   # plunger stop
# dividers between stair mouths and the barbican
wall([(32, 132), (32, 142)], 1.5, MAT_RUBBER)
wall([(120, 132), (120, 142)], 1.5, MAT_RUBBER)
# barbican tower (inside of the loop)
wall([(60, 122), (60, 136), (66, 142), (86, 142), (92, 136), (92, 122)])
# lane guides (mirror images about x = 76)
def mirror(pts):
    return [(152 - x, y) for x, y in pts]

guide = [(17, 196), (17, 218), (50, 235)]
wall(guide)
wall(mirror(guide))
for m in (lambda p: p, mirror):
    wall(m([(35, 196), (35, 212), (46, 221)]), 1.0, MAT_RUBBER)
    wall(m([(35, 196), (46, 221)]), 1.2, MAT_SLING)

BUMPER = (76, 38, 8)
WELL = (76, 164)
DUNGEON = (137, 25)
MAGNETS = [(28, 188), (124, 188)]
PIVOTS = [(53, 103), (99, 103), (53, 237), (99, 237)]   # keep L/R, yard L/R

# drop targets as tile coordinates, three per bank
BANKS = [
    # the yard banks stand against the side walls, clear of the stair shots
    [(1, 19), (1, 20), (1, 21)],       # 0 west  (yard)
    [(17, 19), (17, 20), (17, 21)],    # 1 east  (yard)
    [(4, 5), (3, 6), (2, 7)],          # 2 tower (keep)
    [(6, 2), (7, 2), (8, 2)],          # 3 north (keep)
]

# lamps: name -> (tile x, tile y, palette, glyph)
LAMPS = [
    ("PEN_WEST", 5, 22, P_RED, "flag"),
    ("PEN_EAST", 13, 22, P_RED, "flag"),
    ("PEN_TOWER", 5, 7, P_BLUE, "flag"),
    ("PEN_NORTH", 7, 4, P_BLUE, "flag"),
    ("MULT2", 7, 25, P_GOLD, "2"),
    ("MULT3", 8, 25, P_GOLD, "3"),
    ("MULT4", 10, 25, P_GOLD, "4"),
    ("MULT5", 11, 25, P_GOLD, "5"),
    ("WARD_L", 3, 23, P_BLUE, "rune"),
    ("WARD_R", 15, 23, P_BLUE, "rune"),
    ("CELL1", 15, 5, P_VIOLET, "cell"),
    ("CELL2", 16, 5, P_VIOLET, "cell"),
    ("CELL3", 17, 5, P_VIOLET, "cell"),
    ("LOCK", 16, 6, P_GREEN, "up"),
    ("SPIN", 2, 18, P_GOLD, "star"),
    ("EB_STAIR", 3, 18, P_GREEN, "plus"),
    ("EB_LOOP", 9, 18, P_GREEN, "plus"),
    ("SIEGE", 9, 24, P_VIOLET, "up"),
    ("LAST_L", 1, 29, P_RED, "skull"),
    ("LAST_R", 17, 29, P_RED, "skull"),
    ("IN_L", 3, 27, P_GOLD, "down"),
    ("IN_R", 15, 27, P_GOLD, "down"),
    ("ARW_W", 2, 17, P_GOLD, "up"),
    ("ARW_E", 16, 17, P_GOLD, "up"),
    ("WIND", 1, 18, P_STONE, "mill"),     # animated windmill, not a lamp
]

# ---------------------------------------------------------------- font
FONT5 = {
    "A": "01110 10001 10001 11111 10001 10001 10001",
    "B": "11110 10001 11110 10001 10001 10001 11110",
    "C": "01110 10001 10000 10000 10000 10001 01110",
    "D": "11110 10001 10001 10001 10001 10001 11110",
    "E": "11111 10000 11110 10000 10000 10000 11111",
    "F": "11111 10000 11110 10000 10000 10000 10000",
    "G": "01110 10001 10000 10111 10001 10001 01111",
    "H": "10001 10001 11111 10001 10001 10001 10001",
    "I": "01110 00100 00100 00100 00100 00100 01110",
    "J": "00111 00010 00010 00010 00010 10010 01100",
    "K": "10001 10010 11100 10010 10010 10001 10001",
    "L": "10000 10000 10000 10000 10000 10000 11111",
    "M": "10001 11011 10101 10101 10001 10001 10001",
    "N": "10001 11001 10101 10011 10001 10001 10001",
    "O": "01110 10001 10001 10001 10001 10001 01110",
    "P": "11110 10001 10001 11110 10000 10000 10000",
    "Q": "01110 10001 10001 10001 10101 10010 01101",
    "R": "11110 10001 10001 11110 10100 10010 10001",
    "S": "01111 10000 01110 00001 00001 00001 11110",
    "T": "11111 00100 00100 00100 00100 00100 00100",
    "U": "10001 10001 10001 10001 10001 10001 01110",
    "V": "10001 10001 10001 10001 01010 01010 00100",
    "W": "10001 10001 10001 10101 10101 11011 10001",
    "X": "10001 01010 00100 00100 01010 10001 10001",
    "Y": "10001 01010 00100 00100 00100 00100 00100",
    "Z": "11111 00010 00100 01000 10000 10000 11111",
    "0": "01110 10011 10101 10101 11001 10001 01110",
    "1": "00100 01100 00100 00100 00100 00100 01110",
    "2": "01110 10001 00001 00110 01000 10000 11111",
    "3": "11110 00001 01110 00001 00001 10001 01110",
    "4": "00010 00110 01010 10010 11111 00010 00010",
    "5": "11111 10000 11110 00001 00001 10001 01110",
    "6": "01110 10000 11110 10001 10001 10001 01110",
    "7": "11111 00001 00010 00100 01000 01000 01000",
    "8": "01110 10001 01110 10001 10001 10001 01110",
    "9": "01110 10001 10001 01111 00001 00001 01110",
    "!": "00100 00100 00100 00100 00100 00000 00100",
    "?": "01110 10001 00010 00100 00100 00000 00100",
    "-": "00000 00000 00000 11111 00000 00000 00000",
    "+": "00000 00100 00100 11111 00100 00100 00000",
    ".": "00000 00000 00000 00000 00000 00000 00100",
    ",": "00000 00000 00000 00000 00100 00100 01000",
    ":": "00000 00100 00000 00000 00000 00100 00000",
}

def draw_text(img, x, y, s, fg, shadow=None, scale=1):
    d = ImageDraw.Draw(img)
    for i, ch in enumerate(s):
        rows = FONT5.get(ch)
        if not rows:
            continue
        for ry, row in enumerate(rows.split()):
            for rx, bit in enumerate(row):
                if bit == "1":
                    px = x + (i * 8 + rx + 1) * scale
                    py = y + ry * scale
                    if shadow:
                        d.rectangle([px + scale, py + scale,
                                     px + 2 * scale - 1, py + 2 * scale - 1],
                                    fill=shadow)
                    d.rectangle([px, py, px + scale - 1, py + scale - 1], fill=fg)

# ---------------------------------------------------------------- table art
def draw_floor(img):
    d = ImageDraw.Draw(img)
    for y in range(img.height):
        for x in range(img.width):
            row = y // 16
            if y % 16 == 0 or (x + (8 if row & 1 else 0)) % 32 == 0:
                if (x + y) % 3 != 0:
                    d.point((x, y), fill=DETAIL)

def thick_line(d, pts, width, fill):
    d.line(pts, fill=fill, width=width, joint="curve")

LAMP_GLYPHS = {
    "flag": "00000000 01100000 01111100 01111110 01111100 01000000 01000000 00000000",
    "rune": "00111100 01011010 10011001 10111101 10011001 01011010 00111100 00000000",
    "cell": "01111110 11010111 11010111 11111111 11010111 11010111 11010111 00000000",
    "up":   "00011000 00111100 01111110 11011011 00011000 00011000 00011000 00000000",
    "down": "00011000 00011000 00011000 11011011 01111110 00111100 00011000 00000000",
    "star": "00010000 00010000 11111110 00111000 01101100 01000100 00000000 00000000",
    "plus": "00111000 00111000 11111110 11111110 11111110 00111000 00111000 00000000",
    "skull": "00111100 01111110 01011010 01111110 00111100 00100100 00000000 00000000",
}

def lamp_tile(glyph, p):
    img = Image.new("RGB", (8, 8), FLOOR)
    if glyph == "mill":
        return mill_tile(0)
    d = ImageDraw.Draw(img)
    if glyph in "2345":
        rows = FONT5[glyph].split()
        for ry, row in enumerate(rows):
            for rx, bit in enumerate(row):
                if bit == "1":
                    d.point((rx + 1, ry), fill=color(p, 3 if ry < 3 else 2))
        d.line([1, 7, 5, 7], fill=color(p, 2))
        return img
    for ry, row in enumerate(LAMP_GLYPHS[glyph].split()):
        for rx, bit in enumerate(row):
            if bit == "1":
                d.point((rx, ry), fill=color(p, 3 if ry < 3 else 2))
    return img

def mill_tile(phase):
    img = Image.new("RGB", (8, 8), FLOOR)
    d = ImageDraw.Draw(img)
    if phase == 0:
        d.line([0, 0, 7, 7], fill=color(P_STONE, 3))
        d.line([0, 7, 7, 0], fill=color(P_STONE, 3))
    else:
        d.line([3, 0, 3, 7], fill=color(P_STONE, 2))
        d.line([0, 3, 7, 3], fill=color(P_STONE, 2))
    d.rectangle([3, 3, 4, 4], fill=color(P_STONE, 3))
    return img

def target_tile(p, up):
    img = Image.new("RGB", (8, 8), FLOOR)
    d = ImageDraw.Draw(img)
    if up:
        d.polygon([(0, 0), (7, 0), (7, 3), (4, 7), (3, 7), (0, 3)],
                  fill=color(p, 2), outline=color(p, 3))
        d.line([3, 2, 4, 2], fill=color(p, 3))
        d.line([3, 3, 4, 3], fill=color(p, 3))
    else:
        d.rectangle([1, 3, 6, 4], fill=DETAIL)
    return img

def table_art():
    img = Image.new("RGB", (W, H), FLOOR)
    draw_floor(img)
    d = ImageDraw.Draw(img)
    s2, s3 = color(P_STONE, 2), color(P_STONE, 3)

    # seam between the two levels: a row of battlements
    for x in range(0, W, 8):
        d.rectangle([x, 116, x + 3, 119], fill=s2)
    d.rectangle([52, 112, 99, 119], fill=FLOOR)   # keep drain opening

    for pts, hw, mat in walls:
        if mat == MAT_GATE:
            thick_line(d, pts, 1, color(P_STONE, 2))
        elif mat == MAT_WALL:
            thick_line(d, pts, 3, s2)
            thick_line(d, pts, 1, s3)
        elif mat == MAT_RUBBER:
            thick_line(d, pts, 3, color(P_STONE, 3))
        else:
            thick_line(d, pts, 3, color(P_GOLD, 2))

    # fill the slingshots and the barbican tower
    for m in (lambda p: p, mirror):
        d.polygon(m([(36, 200), (36, 211), (43, 218)]), fill=color(P_RED, 2))
    d.polygon([(62, 123), (90, 123), (90, 135), (85, 140), (67, 140), (62, 135)],
              fill=color(P_RED, 2))
    d.rectangle([72, 126, 80, 134], fill=color(P_RED, 3))
    d.rectangle([75, 129, 77, 134], fill=color(P_RED, 2))

    # stair mouths: arches and wire rails
    def arch(cx, y, p):
        d.arc([cx - 9, y, cx + 9, y + 16], 180, 360, fill=color(p, 2), width=2)
        d.line([cx - 9, y + 8, cx - 9, y + 13], fill=color(p, 2), width=2)
        d.line([cx + 8, y + 8, cx + 8, y + 13], fill=color(p, 2), width=2)
        for yy in range(y + 4, y + 14, 3):
            d.line([cx - 5, yy, cx + 4, yy], fill=color(p, 3))
    arch(21, 126, P_GOLD)
    arch(131, 126, P_GOLD)
    # barbican mouths
    for cx in (46, 104):
        d.arc([cx - 8, 125, cx + 8, 141], 180, 360, fill=color(P_BLUE, 2), width=2)
        d.point((cx, 130), fill=color(P_BLUE, 3))
        d.line([cx - 3, 132, cx, 129], fill=color(P_BLUE, 3))
        d.line([cx + 3, 132, cx, 129], fill=color(P_BLUE, 3))

    # wire ramps arriving in the keep
    for x0, x1 in ((6, 18), (141, 153)):
        for yy in range(66, 80, 3):
            d.line([x0, yy, x1, yy], fill=color(P_GOLD, 2))

    # The Well
    wx, wy = WELL
    d.ellipse([wx - 7, wy - 7, wx + 6, wy + 6], outline=color(P_VIOLET, 2), width=2)
    d.ellipse([wx - 3, wy - 3, wx + 2, wy + 2], fill=(0, 0, 0))

    # Dungeon door
    dx, dy = DUNGEON
    d.rectangle([dx - 8, dy - 8, dx + 6, dy + 6], outline=color(P_VIOLET, 2), width=1)
    for xx in range(dx - 5, dx + 6, 3):
        d.line([xx, dy - 7, xx, dy + 5], fill=color(P_VIOLET, 3))

    # Warhorn bumper
    bx, by, br = BUMPER
    d.ellipse([bx - br, by - br, bx + br - 1, by + br - 1], fill=color(P_GOLD, 2),
              outline=color(P_GOLD, 3))
    d.ellipse([bx - 4, by - 4, bx + 3, by + 3], fill=FLOOR, outline=color(P_GOLD, 3))

    # heraldry in open floor
    for cx, cy in ((76, 74), (76, 216)):
        d.polygon([(cx - 10, cy - 10), (cx + 9, cy - 10), (cx + 9, cy),
                   (cx, cy + 10), (cx - 1, cy + 10), (cx - 10, cy)], outline=DETAIL)
        raven(d, cx - 8, cy - 7, DETAIL)
    draw_text(img, 52, 172, "RAVEN", color(P_DIM, 3))
    draw_text(img, 60, 182, "KEEP", color(P_DIM, 3))

    # shooter lane chevrons
    for yy in range(168, 240, 24):
        d.line([149, yy + 4, 152, yy], fill=color(P_GOLD, 2))
        d.line([155, yy + 4, 152, yy], fill=color(P_GOLD, 2))
    return img

RAVEN = [
    "................",
    ".....XXX........",
    "....XX.XX.......",
    "..XXXXXXXX......",
    "......XXXXXX....",
    ".....XXXXXXXXX..",
    ".....XXXXXXXXXXX",
    "......XXXXXX..XX",
    ".......XXXX.....",
    ".......X..X.....",
    "......XX.XX.....",
]

def raven(d, x, y, fill, scale=1):
    for ry, row in enumerate(RAVEN):
        for rx, ch in enumerate(row):
            if ch == "X":
                d.rectangle([x + rx * scale, y + ry * scale,
                             x + rx * scale + scale - 1,
                             y + ry * scale + scale - 1], fill=fill)

# ---------------------------------------------------------------- title art
def title_art():
    img = Image.new("RGB", (160, 144), FLOOR)
    d = ImageDraw.Draw(img)
    for x, y in ((12, 10), (140, 18), (30, 44), (122, 50), (150, 70), (8, 66),
                 (48, 8), (108, 6)):
        d.point((x, y), fill=color(P_STONE, 3))
    s2, s3 = color(P_STONE, 2), color(P_STONE, 3)
    # keep silhouette
    def tower(x, y, w, h):
        d.rectangle([x, y, x + w - 1, y + h - 1], fill=s2)
        for xx in range(x, x + w, 8):
            d.rectangle([xx, y - 4, xx + 3, y - 1], fill=s2)
        for yy in range(y + 6, y + h - 4, 12):
            d.rectangle([x + w // 2 - 2, yy, x + w // 2 + 1, yy + 5], fill=FLOOR)
    tower(24, 56, 24, 56)
    tower(112, 56, 24, 56)
    tower(56, 72, 48, 40)
    d.pieslice([70, 90, 89, 109], 180, 360, fill=FLOOR)
    d.rectangle([70, 100, 89, 111], fill=FLOOR)
    for xx in range(72, 90, 4):
        d.line([xx, 92, xx, 111], fill=DETAIL)
    d.rectangle([0, 112, 159, 113], fill=s3)
    raven(d, 64, 40, color(P_VIOLET, 2), 2)
    draw_text(img, 36, 8, "RAVEN", color(P_GOLD, 3), color(P_GOLD, 2), 2)
    draw_text(img, 48, 26, "KEEP", color(P_GOLD, 3), color(P_GOLD, 2), 2)
    draw_text(img, 36, 120, "PRESS START", color(P_HUD, 3))
    return img

# ---------------------------------------------------------------- tile conversion
class TileSet:
    def __init__(self, limit):
        self.tiles = []
        self.index = {}
        self.limit = limit
        self.error = 0

    def add(self, data):
        """Return (tile number, flip bits) for 64 colour indices."""
        for flip, bits in ((0, 0), (1, 0x20), (2, 0x40), (3, 0x60)):
            key = bytes(data[(7 - y if flip & 2 else y) * 8 +
                             (7 - x if flip & 1 else x)]
                        for y in range(8) for x in range(8))
            if key in self.index:
                return self.index[key], bits
        n = len(self.tiles)
        if n >= self.limit:
            raise SystemExit("too many tiles")
        self.tiles.append(bytes(data))
        self.index[bytes(data)] = n
        return n, 0

def dist2(a, b):
    return sum((p - q) ** 2 for p, q in zip(a, b))

def quantise(img, forced=None):
    px = [img.getpixel((x, y)) for y in range(8) for x in range(8)]
    best = None
    for p in ([forced] if forced is not None else range(8)):
        idx, err = [], 0
        for c in px:
            e, i = min((dist2(c, BG_PALS[p][i]), i) for i in range(4))
            idx.append(i)
            err += e
        if best is None or err < best[0]:
            best = (err, p, idx)
    return best[1], best[2], best[0]

def encode_2bpp(idx):
    out = bytearray()
    for y in range(8):
        lo = hi = 0
        for x in range(8):
            v = idx[y * 8 + x]
            lo |= (v & 1) << (7 - x)
            hi |= (v >> 1) << (7 - x)
        out += bytes((lo, hi))
    return bytes(out)

def convert(ts, img, forced=None):
    p, idx, err = quantise(img, forced)
    ts.error += err
    n, flips = ts.add(idx)
    # tiles past 255 live in VRAM bank 1
    return n & 0xFF, p | flips | (0x08 if n > 255 else 0)

def convert_map(ts, img, forced=None):
    tmap, attr = [], []
    for ty in range(img.height // 8):
        for tx in range(img.width // 8):
            t, a = convert(ts, img.crop((tx * 8, ty * 8, tx * 8 + 8, ty * 8 + 8)),
                           (forced or {}).get((tx, ty)))
            tmap.append(t)
            attr.append(a)
    return tmap, attr

# ---------------------------------------------------------------- collision
def seg_dist(px, py, ax, ay, bx, by):
    vx, vy = bx - ax, by - ay
    l2 = vx * vx + vy * vy
    t = 0.0 if l2 == 0 else max(0.0, min(1.0, ((px - ax) * vx + (py - ay) * vy) / l2))
    cx, cy = ax + t * vx, ay + t * vy
    return math.hypot(px - cx, py - cy), cx, cy, t

def direction(dx, dy):
    if dx == 0 and dy == 0:
        dy = -1
    return int(round(math.atan2(dy, dx) / (2 * math.pi) * NDIR)) % NDIR

def collision_map():
    grid = bytearray(256 * H)
    depth = [99.0] * (W * H)
    segs = []
    for pts, hw, mat in walls:
        for a, b in zip(pts, pts[1:]):
            segs.append((a, b, hw, mat))
    for (ax, ay), (bx, by), hw, mat in segs:
        reach = BALL_R + hw
        for y in range(max(0, int(min(ay, by) - reach - 1)),
                       min(H, int(max(ay, by) + reach + 2))):
            for x in range(max(0, int(min(ax, bx) - reach - 1)),
                           min(W, int(max(ax, bx) + reach + 2))):
                d, cx, cy, _ = seg_dist(x + .5, y + .5, ax, ay, bx, by)
                pen = d - hw
                if pen < BALL_R and pen < depth[y * W + x]:
                    depth[y * W + x] = pen
                    grid[y * 256 + x] = (mat << 6) | (direction(x + .5 - cx, y + .5 - cy) + 1)
    return grid

def circle_table(radius, size):
    half = size // 2
    out = []
    for dy in range(-half, half):
        for dx in range(-half, half):
            x, y = dx + .5, dy + .5
            out.append(direction(x, y) + 1 if math.hypot(x, y) < radius else 0)
    return out

# ---------------------------------------------------------------- flippers
FL_LEN = 19.5
FL_R0, FL_R1 = 2.6, 1.7
FL_ANGLES = [-30, -20, -10, 0, 10, 20, 30]   # degrees above horizontal
FL_W, FL_H, FL_OX, FL_OY = 40, 40, 8, 20

def flipper_field(deg):
    """For the left flipper: per ball position, (normal+1, distance along)."""
    a = math.radians(deg)
    ux, uy = math.cos(a), -math.sin(a)       # along the flipper
    nx, ny = uy, -ux                          # perpendicular, pointing up
    if ny > 0:
        nx, ny = -nx, -ny
    out = bytearray()
    for gy in range(FL_H):
        for gx in range(FL_W):
            x, y = gx - FL_OX + .5, gy - FL_OY + .5
            t = max(0.0, min(1.0, (x * ux + y * uy) / FL_LEN))
            cx, cy = t * FL_LEN * ux, t * FL_LEN * uy
            d = math.hypot(x - cx, y - cy)
            if d >= BALL_R + FL_R0 + (FL_R1 - FL_R0) * t:
                out += b"\0\0"
                continue
            side = x * nx + y * ny
            if 0.02 < t < 0.98 and side > -2.0:
                # treat slightly-sunk balls as above, so a rising flipper
                # never lets one slip underneath
                n = direction(nx, ny)
            else:
                n = direction(x - cx, y - cy)
            out += bytes((n + 1, int(round(t * FL_LEN))))
    return out

def flipper_sprite(deg):
    """8x16 sprites (3 wide) for the left flipper; returns (tiles, y offset)."""
    a = math.radians(deg)
    tipx, tipy = FL_LEN * math.cos(a), -FL_LEN * math.sin(a)
    top = int(math.floor(min(0, tipy) - 3))
    pix = [[0] * 24 for _ in range(16)]
    for row in range(16):
        for col in range(24):
            x, y = col - 3 + .5, top + row + .5
            l2 = tipx * tipx + tipy * tipy
            t = max(0.0, min(1.0, (x * tipx + y * tipy) / l2))
            d = math.hypot(x - t * tipx, y - t * tipy)
            r = FL_R0 + (FL_R1 - FL_R0) * t + .3
            if d < r:
                if d > r - 1.1:
                    pix[row][col] = 1
                else:
                    above = y < t * tipy
                    pix[row][col] = 3 if above else 2
            if math.hypot(x, y) < 1.2:
                pix[row][col] = 1
    tiles = []
    for s in range(3):
        for half in range(2):
            idx = [pix[half * 8 + y][s * 8 + x] for y in range(8) for x in range(8)]
            tiles.append(encode_2bpp(idx))
    return tiles, top

def art_tile(rows):
    lut = {".": 0, "1": 1, "2": 2, "3": 3}
    return encode_2bpp([lut[c] for r in rows for c in r])

BALL_ART = [
    "..111...",
    ".13321..",
    "1332221.",
    "1322221.",
    "1222221.",
    ".12221..",
    "..111...",
    "........",
]
SPARK_ART = [
    "3......3",
    ".2....2.",
    "..1..1..",
    "........",
    "........",
    "..1..1..",
    ".2....2.",
    "3......3",
]

# ---------------------------------------------------------------- emit
def c_array(name, ctype, values, per_line=16):
    body = ",\n".join("  " + ", ".join(str(v) for v in values[i:i + per_line])
                      for i in range(0, len(values), per_line))
    return f"const {ctype} {name}[{len(values)}] = {{\n{body}\n}};\n"

def main():
    banks = {}
    grid = collision_map()
    for i in range(4):
        banks[2 + i] = bytes(grid[i * 0x4000:(i + 1) * 0x4000])

    fields = [flipper_field(a) for a in FL_ANGLES]
    banks[6] = b"".join(fields[:5])
    banks[7] = b"".join(fields[5:])

    # ---- table graphics
    art = table_art()
    forced = {}
    lamp_entries = []
    for i, (name, tx, ty, p, glyph) in enumerate(LAMPS):
        art.paste(lamp_tile(glyph, p), (tx * 8, ty * 8))
        forced[(tx, ty)] = P_STONE if glyph == "mill" else p
    for b, bank in enumerate(BANKS):
        p = P_GOLD if b < 2 else P_BLUE
        for tx, ty in bank:
            art.paste(target_tile(p, True), (tx * 8, ty * 8))
            forced[(tx, ty)] = p
    art.resize((W * 3, H * 3), Image.NEAREST).save(OUT / "preview.png")

    ts = TileSet(512)
    # fixed tiles first so the program knows their numbers
    blank, _ = ts.add([0] * 64)
    font_chars = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789!?-+.,:"
    for ch in font_chars[1:]:
        g = Image.new("RGB", (8, 8), (0, 0, 0))
        draw_text(g, 0, 0, ch, (255, 255, 255))
        ts.add(quantise(g, P_HUD)[1])
    assert len(ts.tiles) == len(font_chars), "font glyphs must be distinct"

    specials = []
    for p, up in ((P_GOLD, True), (P_BLUE, True), (P_GOLD, False)):
        specials.append(convert(ts, target_tile(p, up), p))
    for phase in (0, 1):
        specials.append(convert(ts, mill_tile(phase), P_STONE))

    tmap, attr = convert_map(ts, art, forced)
    for name, tx, ty, p, glyph in LAMPS:
        i = ty * 20 + tx
        lamp_entries.append((tx, ty, tmap[i], attr[i]))

    title_ts = TileSet(384)
    title_map, title_attr = convert_map(title_ts, title_art())
    # The title screen shares the font, so its tiles start after it.
    title_base = len(font_chars)
    for i in range(len(title_map)):
        n = title_map[i] + (256 if title_attr[i] & 8 else 0) + title_base
        title_map[i] = n & 0xFF
        title_attr[i] = (title_attr[i] & ~8) | (8 if n > 255 else 0)

    def tile_bytes(tiles):
        return b"".join(encode_2bpp(t) for t in tiles)

    # sprites: ball, spark, then 7 flipper frames of 6 tiles
    sprites = bytearray()
    sprites += art_tile(BALL_ART) + bytes(16)
    sprites += art_tile(SPARK_ART) + bytes(16)
    fl_tops = []
    for a in FL_ANGLES:
        tiles, top = flipper_sprite(a)
        sprites += b"".join(tiles)
        fl_tops.append(top)

    def pad_map(m):
        """20 wide -> 32 wide, as the hardware background map is."""
        out = bytearray()
        for row in range(len(m) // 20):
            out += bytes(m[row * 20:row * 20 + 20]) + bytes(12)
        return bytes(out)

    gfx = bytearray()
    offs = {}
    def put(name, data):
        offs[name] = (len(gfx), len(data))
        gfx.extend(data)

    put("BG_TILES0", tile_bytes(ts.tiles[:256]))
    put("BG_TILES1", tile_bytes(ts.tiles[256:]))
    put("MAP", pad_map(tmap))
    put("ATTR", pad_map(attr))
    put("TITLE_TILES", tile_bytes(title_ts.tiles))
    put("TITLE_MAP", pad_map(title_map))
    put("TITLE_ATTR", pad_map(title_attr))
    put("SPRITES", bytes(sprites))
    if len(gfx) > 0x4000:
        raise SystemExit(f"graphics bank overflow: {len(gfx)}")
    banks[8] = bytes(gfx)

    for n, data in banks.items():
        (OUT / f"bank{n:02d}.bin").write_bytes(data)

    def rgb555(c):
        r, g, b = (v >> 3 for v in c)
        return r | (g << 5) | (b << 10)

    h = ["/* generated by tools/gen.py - do not edit */", "#pragma once",
         "#include <stdint.h>", ""]
    c = ["/* generated by tools/gen.py - do not edit */", '#include "gen.h"', ""]

    def define(name, value):
        h.append(f"#define {name} {value}")

    for name, (off, size) in offs.items():
        define(f"GFX_{name}", f"0x{0x4000 + off:04X}u")
        define(f"GFX_{name}_LEN", f"{size}u")
    define("NDIR", NDIR)
    define("BUMPER_X", BUMPER[0]); define("BUMPER_Y", BUMPER[1])
    define("WELL_X", WELL[0]); define("WELL_Y", WELL[1])
    define("DUNGEON_X", DUNGEON[0]); define("DUNGEON_Y", DUNGEON[1])
    define("FL_W", FL_W); define("FL_H", FL_H)
    define("FL_OX", FL_OX); define("FL_OY", FL_OY)
    define("FL_FRAMES", len(FL_ANGLES))
    define("KEEP_H", KEEP_H)
    define("TILE_TARGET_GOLD", specials[0][0]); define("ATTR_TARGET_GOLD", specials[0][1])
    define("TILE_TARGET_BLUE", specials[1][0]); define("ATTR_TARGET_BLUE", specials[1][1])
    define("TILE_TARGET_DOWN", specials[2][0]); define("ATTR_TARGET_DOWN", specials[2][1])
    define("TILE_MILL0", specials[3][0]); define("ATTR_MILL0", specials[3][1])
    define("TILE_MILL1", specials[4][0]); define("ATTR_MILL1", specials[4][1])
    define("P_DIM", P_DIM); define("P_HUD", P_HUD)
    for i, (name, *_rest) in enumerate(LAMPS):
        define(f"LAMP_{name}", i)
    define("LAMP_COUNT", len(LAMPS))

    def table(name, ctype, values, per_line=16):
        h.append(f"extern const {ctype} {name}[{len(values)}];")
        c.append(c_array(name, ctype, values, per_line))

    table("lamp_tx", "uint8_t", [e[0] for e in lamp_entries])
    table("lamp_ty", "uint8_t", [e[1] for e in lamp_entries])
    table("lamp_attr", "uint8_t", [e[3] for e in lamp_entries])
    table("target_tx", "uint8_t", [t[0] for bank in BANKS for t in bank])
    table("target_ty", "uint8_t", [t[1] for bank in BANKS for t in bank])
    # box around each bank inside which a ball can touch one of its targets
    xs = [[t[0] * 8 + 4 for t in bank] for bank in BANKS]
    ys = [[t[1] * 8 + 4 for t in bank] for bank in BANKS]
    table("bank_x", "uint8_t", [min(v) - 8 for v in xs])
    table("bank_w", "uint8_t", [max(v) - min(v) + 16 for v in xs])
    table("bank_y", "uint8_t", [min(v) - 8 for v in ys])
    table("bank_h", "uint8_t", [max(v) - min(v) + 16 for v in ys])
    table("magnet_x", "uint8_t", [m[0] for m in MAGNETS])
    table("magnet_y", "uint8_t", [m[1] for m in MAGNETS])
    table("pivot_x", "uint8_t", [p[0] for p in PIVOTS])
    table("pivot_y", "uint8_t", [p[1] for p in PIVOTS])
    table("fl_top", "int8_t", fl_tops)
    table("dir_x", "int8_t",
          [int(round(64 * math.cos(2 * math.pi * i / NDIR))) for i in range(NDIR)])
    table("dir_y", "int8_t",
          [int(round(64 * math.sin(2 * math.pi * i / NDIR))) for i in range(NDIR)])
    table("circ_target", "uint8_t", circle_table(7.5, 16))
    table("circ_ball", "uint8_t", circle_table(7.0, 16))
    table("circ_bumper", "uint8_t", circle_table(BUMPER[2] + BALL_R, 24), 24)
    # square-channel period values for C2 upwards
    table("note_freq", "uint16_t",
          [max(0, int(round(2048 - 131072 / (65.406 * 2 ** (i / 12)))))
           for i in range(60)], 12)
    table("bg_palettes", "uint16_t", [rgb555(c_) for p in BG_PALS for c_ in p], 4)
    table("obj_palettes", "uint16_t", [rgb555(c_) for p in OBJ_PALS for c_ in p], 4)

    (OUT / "gen.h").write_text("\n".join(h) + "\n")
    (OUT / "gen.c").write_text("\n".join(c) + "\n")
    print(f"table tiles: {len(ts.tiles)}, title tiles: {len(title_ts.tiles)}, "
          f"colour error: {ts.error}/{title_ts.error}, graphics bytes: {len(gfx)}")

main()
