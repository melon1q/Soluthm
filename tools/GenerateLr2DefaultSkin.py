"""Generates the SevenMania default LR2 skin (7KEY play, FHD) from code.

Every picture is drawn here; no outside image or font file is copied. Glyphs use
Pillow's bundled default font (Aileron Regular). Run from the repository root:

    python -I tools/GenerateLr2DefaultSkin.py

It rewrites Assets/Skins/Lr2Default/Play/ (pictures and play_7.lr2skin). The skin
text is ASCII only, because the LR2 parser decodes skins as Windows-31J.
"""
from __future__ import annotations

import math
import pathlib
import sys

from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = pathlib.Path(__file__).resolve().parents[1]
OUT = ROOT / "Assets" / "Skins" / "Lr2Default" / "Play"

W, H = 1920, 1080

# ---------------------------------------------------------------- layout
# LR2 lane 0 is the scratch, 1-7 the keys (odd = white, even = blue).
LANE_LEFT = 96
SCRATCH_W, WHITE_W, BLUE_W = 120, 72, 58
LANE_W = [SCRATCH_W] + [WHITE_W if k % 2 else BLUE_W for k in range(1, 8)]
LANE_X = []
_x = LANE_LEFT
for _w in LANE_W:
    LANE_X.append(_x)
    _x += _w
FIELD_L, FIELD_R = LANE_LEFT, _x            # 96 .. 678
FIELD_W = FIELD_R - FIELD_L                 # 582
FIELD_CX = FIELD_L + FIELD_W // 2
NOTE_H = 20
JUDGE_Y = 860                               # note rectangle top; its bottom (880) is the timing point
FIELD_BOTTOM = JUDGE_Y + NOTE_H             # 880
KEY_TOP, KEY_BOTTOM = 884, 996
GAUGE_Y, GAUGE_SEG_W, GAUGE_STEP, GAUGE_H = 1014, 9, 10, 30
PROGRESS_X = FIELD_R + 10                   # song position track

BGA = (792, 48, 1024, 576)                  # x, y, w, h (16:9)
PANEL_TOP = 656

# Colours.
BG_TOP, BG_BOTTOM = (14, 17, 30), (6, 7, 12)
PANEL = (20, 24, 40, 230)
EDGE = (70, 86, 130)
ACCENT = (96, 196, 255)
WHITE_NOTE = (236, 242, 255)
BLUE_NOTE = (88, 168, 255)
SCRATCH_NOTE = (255, 86, 120)
LABEL = (150, 164, 200)


def font(size: int) -> ImageFont.FreeTypeFont:
    return ImageFont.load_default(size=size)


def rgba(c, a=255):
    return (c[0], c[1], c[2], a if len(c) == 3 else c[3])


def rounded(draw: ImageDraw.ImageDraw, box, radius, fill=None, outline=None, width=1):
    draw.rounded_rectangle(box, radius=radius, fill=fill, outline=outline, width=width)


def vertical_gradient(size, top, bottom):
    w, h = size
    img = Image.new("RGBA", size)
    px = img.load()
    for y in range(h):
        t = y / max(1, h - 1)
        c = tuple(int(top[i] + (bottom[i] - top[i]) * t) for i in range(len(top)))
        if len(c) == 3:
            c = c + (255,)
        for x in range(w):
            px[x, y] = c
    return img


def avoid_colour_key(img: Image.Image) -> Image.Image:
    """LR2 treats pure (0,255,0) as transparent; nudge any such pixel."""
    px = img.load()
    for y in range(img.height):
        for x in range(img.width):
            r, g, b, a = px[x, y]
            if (r, g, b) == (0, 255, 0):
                px[x, y] = (0, 254, 0, a)
    return img


def text_centered(draw, box, text, size, fill, stroke=0, stroke_fill=None):
    f = font(size)
    l, t, r, b = draw.textbbox((0, 0), text, font=f, stroke_width=stroke)
    x = box[0] + (box[2] - box[0] - (r - l)) / 2 - l
    y = box[1] + (box[3] - box[1] - (b - t)) / 2 - t
    draw.text((x, y), text, font=f, fill=fill, stroke_width=stroke, stroke_fill=stroke_fill)


def text_left(draw, xy, text, size, fill):
    draw.text(xy, text, font=font(size), fill=fill)


# ---------------------------------------------------------------- pictures
def make_background() -> Image.Image:
    img = vertical_gradient((W, H), BG_TOP, BG_BOTTOM)
    d = ImageDraw.Draw(img, "RGBA")
    # Soft accent glow behind the BGA.
    glow = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    gd = ImageDraw.Draw(glow)
    gd.ellipse((900, -200, 1900, 700), fill=(40, 90, 180, 70))
    img.alpha_composite(glow.filter(ImageFilter.GaussianBlur(120)))
    d = ImageDraw.Draw(img, "RGBA")

    # Playfield: lane backgrounds, separators, frame.
    rounded(d, (FIELD_L - 10, -20, FIELD_R + 10, KEY_BOTTOM + 6), 10, fill=(4, 5, 10, 255), outline=EDGE, width=2)
    for lane, (x, w) in enumerate(zip(LANE_X, LANE_W)):
        shade = (16, 14, 24) if lane == 0 else (12, 14, 22) if lane % 2 else (8, 10, 18)
        lane_img = vertical_gradient((w, FIELD_BOTTOM), (shade[0] // 2, shade[1] // 2, shade[2] // 2), shade)
        img.alpha_composite(lane_img, (x, 0))
    d = ImageDraw.Draw(img, "RGBA")
    for x in LANE_X[1:]:
        d.line((x, 0, x, FIELD_BOTTOM), fill=(48, 56, 84, 255), width=1)
    d.line((LANE_X[1] - 1, 0, LANE_X[1] - 1, FIELD_BOTTOM), fill=(90, 70, 110, 255), width=2)
    # Judge area tint just above the timing point.
    zone = vertical_gradient((FIELD_W, 120), (60, 110, 200, 0), (60, 110, 200, 60))
    img.alpha_composite(zone, (FIELD_L, FIELD_BOTTOM - 120))
    d = ImageDraw.Draw(img, "RGBA")

    # Key area: caps under every lane, a turntable well under the scratch.
    rounded(d, (FIELD_L, KEY_TOP, FIELD_R, KEY_BOTTOM), 6, fill=(18, 20, 32, 255))
    for lane, (x, w) in enumerate(zip(LANE_X, LANE_W)):
        if lane == 0:
            cx, cy = x + w // 2, (KEY_TOP + KEY_BOTTOM) // 2
            d.ellipse((cx - 50, cy - 50, cx + 50, cy + 50), fill=(10, 10, 16, 255), outline=(70, 70, 96), width=2)
            continue
        top = KEY_TOP + (14 if lane % 2 else 6)
        colour = (196, 202, 220) if lane % 2 else (40, 46, 70)
        rounded(d, (x + 6, top, x + w - 6, KEY_BOTTOM - 10), 6, fill=colour + (255,), outline=(90, 98, 130), width=1)

    # Gauge well and its label.
    gauge_w = 50 * GAUGE_STEP
    rounded(d, (FIELD_L - 4, GAUGE_Y - 6, FIELD_L + gauge_w + 4, GAUGE_Y + GAUGE_H + 6), 6, fill=(6, 7, 12, 255), outline=EDGE, width=1)
    text_left(d, (FIELD_L + gauge_w + 14 + 68, GAUGE_Y + 10), "%", 22, LABEL)

    # Song position track.
    rounded(d, (PROGRESS_X, 4, PROGRESS_X + 10, FIELD_BOTTOM), 5, fill=(10, 12, 20, 255), outline=(50, 60, 90), width=1)

    # BGA frame.
    bx, by, bw, bh = BGA
    rounded(d, (bx - 6, by - 6, bx + bw + 6, by + bh + 6), 8, fill=(0, 0, 0, 255), outline=EDGE, width=2)

    # Statistics panel.
    rounded(d, (bx - 6, PANEL_TOP, bx + bw + 6, 1040), 10, fill=PANEL, outline=EDGE, width=2)
    text_left(d, (bx + 24, PANEL_TOP + 18), "EX SCORE", 20, LABEL)
    text_left(d, (bx + 24, PANEL_TOP + 150), "RATE", 20, LABEL)
    text_left(d, (bx + 24 + 3 * 40 + 2, PANEL_TOP + 186), ".", 44, (220, 228, 255))
    text_left(d, (bx + 24 + 5 * 40 + 14, PANEL_TOP + 194), "%", 34, LABEL)
    text_left(d, (bx + 24, PANEL_TOP + 270), "MAX COMBO", 20, LABEL)
    names = [("PGREAT", (120, 230, 255)), ("GREAT", (255, 214, 90)), ("GOOD", (120, 230, 140)),
             ("BAD", (200, 140, 255)), ("POOR", (255, 110, 120))]
    for i, (name, colour) in enumerate(names):
        text_left(d, (bx + 380, PANEL_TOP + 26 + i * 64), name, 24, colour)
    text_left(d, (bx + 720, PANEL_TOP + 18), "BPM", 20, LABEL)
    text_left(d, (bx + 720, PANEL_TOP + 130), "TIME", 20, LABEL)
    text_left(d, (bx + 720 + 2 * 28 + 4, PANEL_TOP + 160), ":", 34, (220, 228, 255))
    text_left(d, (bx + 720, PANEL_TOP + 240), "REMAIN", 20, LABEL)
    text_left(d, (bx + 720 + 2 * 28 + 4, PANEL_TOP + 270), ":", 34, (220, 228, 255))
    d.line((bx + 350, PANEL_TOP + 20, bx + 350, 1020), fill=(50, 60, 90), width=1)
    d.line((bx + 690, PANEL_TOP + 20, bx + 690, 1020), fill=(50, 60, 90), width=1)

    # Brand mark.
    text_left(d, (W - 150, 1050), "SevenMania", 18, (80, 92, 128))
    return img.convert("RGBA")


def note_shape(w, h, colour, inner=None):
    img = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    rounded(d, (2, 1, w - 3, h - 2), 4, fill=rgba(colour))
    hi = inner or tuple(min(255, c + 50) for c in colour)
    d.rectangle((6, 4, w - 7, 6), fill=rgba(hi, 200))
    return img


def make_notes():
    """Row 0 tap, 1 LN start, 2 LN end, 3 LN body, 4 LN held body, 5 mine. Columns: scratch, white, blue."""
    widths = [SCRATCH_W, WHITE_W, BLUE_W]
    colours = [SCRATCH_NOTE, WHITE_NOTE, BLUE_NOTE]
    sheet_w = sum(widths)
    rows = 6
    sheet = Image.new("RGBA", (sheet_w, NOTE_H * rows), (0, 0, 0, 0))
    columns = []
    x = 0
    for w, colour in zip(widths, colours):
        columns.append(x)
        sheet.alpha_composite(note_shape(w, NOTE_H, colour), (x, 0))
        start = note_shape(w, NOTE_H, colour)
        ImageDraw.Draw(start).rectangle((4, NOTE_H - 5, w - 5, NOTE_H - 3), fill=(255, 255, 255, 230))
        sheet.alpha_composite(start, (x, NOTE_H))
        end = note_shape(w, NOTE_H, colour)
        ImageDraw.Draw(end).rectangle((4, 2, w - 5, 4), fill=(255, 255, 255, 230))
        sheet.alpha_composite(end, (x, NOTE_H * 2))
        body = Image.new("RGBA", (w, NOTE_H), (0, 0, 0, 0))
        ImageDraw.Draw(body).rectangle((8, 0, w - 9, NOTE_H - 1), fill=rgba(colour, 120))
        sheet.alpha_composite(body, (x, NOTE_H * 3))
        held = Image.new("RGBA", (w, NOTE_H), (0, 0, 0, 0))
        ImageDraw.Draw(held).rectangle((6, 0, w - 7, NOTE_H - 1), fill=rgba(tuple(min(255, c + 30) for c in colour), 220))
        sheet.alpha_composite(held, (x, NOTE_H * 4))
        mine = Image.new("RGBA", (w, NOTE_H), (0, 0, 0, 0))
        md = ImageDraw.Draw(mine)
        rounded(md, (2, 1, w - 3, NOTE_H - 2), 4, fill=(60, 10, 20, 255), outline=(255, 60, 60, 255), width=2)
        for sx in range(6, w - 6, 12):
            md.line((sx, NOTE_H - 4, sx + 8, 3), fill=(255, 90, 60, 255), width=2)
        sheet.alpha_composite(mine, (x, NOTE_H * 5))
        x += w
    return sheet, columns, widths


JUDGE_W, JUDGE_H = 300, 80
JUDGES = [  # LR2 NOWJUDGE index: 0 empty POOR, 1 POOR, 2 BAD, 3 GOOD, 4 GREAT, 5 PGREAT
    ("POOR", [(255, 90, 100), (200, 60, 70)]),
    ("POOR", [(255, 90, 100), (200, 60, 70)]),
    ("BAD", [(200, 140, 255), (160, 100, 230)]),
    ("GOOD", [(120, 235, 150), (90, 200, 120)]),
    ("GREAT", [(255, 220, 90), (255, 190, 60)]),
    ("GREAT", [(120, 235, 255), (255, 255, 255), (255, 210, 120)]),
]


def make_judges():
    """Each row is one judgement; frames go across (PGREAT has three)."""
    cols = 3
    sheet = Image.new("RGBA", (JUDGE_W * cols, JUDGE_H * len(JUDGES)), (0, 0, 0, 0))
    for row, (word, colours) in enumerate(JUDGES):
        for col in range(cols):
            colour = colours[col % len(colours)]
            cell = Image.new("RGBA", (JUDGE_W, JUDGE_H), (0, 0, 0, 0))
            d = ImageDraw.Draw(cell)
            label = ("P-" if row == 5 else "") + word
            text_centered(d, (0, 0, JUDGE_W, JUDGE_H), label, 56, rgba(colour), stroke=3, stroke_fill=(10, 12, 24, 255))
            sheet.alpha_composite(cell, (col * JUDGE_W, row * JUDGE_H))
    return sheet


DIGIT_SETS = {  # name: (cell w, cell h, font size, colour)
    "big": (40, 56, 54, (230, 236, 255)),
    "small": (28, 40, 38, (220, 228, 255)),
    "combo": (56, 72, 70, (255, 255, 255)),
    "gauge": (22, 30, 30, (220, 228, 255)),
}


def make_digits():
    rows = []
    sheet_w = max(w for w, *_ in DIGIT_SETS.values()) * 10
    sheet_h = sum(h for _, h, *_ in DIGIT_SETS.values())
    sheet = Image.new("RGBA", (sheet_w, sheet_h), (0, 0, 0, 0))
    y = 0
    for name, (w, h, size, colour) in DIGIT_SETS.items():
        for n in range(10):
            cell = Image.new("RGBA", (w, h), (0, 0, 0, 0))
            d = ImageDraw.Draw(cell)
            stroke = 3 if name == "combo" else 0
            text_centered(d, (0, 0, w, h), str(n), size, rgba(colour), stroke=stroke, stroke_fill=(20, 60, 120, 255))
            sheet.alpha_composite(cell, (n * w, y))
        rows.append((name, y))
        y += h
    return sheet, dict(rows)


BOMB_SIZE, BOMB_FRAMES = 200, 8


def make_bomb():
    sheet = Image.new("RGBA", (BOMB_SIZE * BOMB_FRAMES, BOMB_SIZE * 2), (0, 0, 0, 0))
    c = BOMB_SIZE / 2
    for row, tint in enumerate([(120, 200, 255), (255, 200, 120)]):  # 0 hit burst, 1 hold glow
        for f in range(BOMB_FRAMES):
            t = f / (BOMB_FRAMES - 1)
            cell = Image.new("RGBA", (BOMB_SIZE, BOMB_SIZE), (0, 0, 0, 0))
            d = ImageDraw.Draw(cell)
            if row == 0:
                r = 20 + 70 * t
                a = int(255 * (1 - t) ** 1.2)
                d.ellipse((c - r, c - r, c + r, c + r), outline=rgba(tint, a), width=max(2, int(10 * (1 - t)) + 2))
                for k in range(8):
                    ang = k * math.pi / 4 + t * 0.6
                    r0, r1 = 10 + 50 * t, 30 + 70 * t
                    d.line((c + r0 * math.cos(ang), c + r0 * math.sin(ang), c + r1 * math.cos(ang), c + r1 * math.sin(ang)),
                           fill=(255, 255, 255, a), width=3)
            else:
                pulse = 0.5 + 0.5 * math.sin(t * math.pi * 2)
                r = 34 + 10 * pulse
                d.ellipse((c - r, c - r, c + r, c + r), fill=rgba(tint, int(90 + 80 * pulse)))
            cell = cell.filter(ImageFilter.GaussianBlur(1.5))
            sheet.alpha_composite(cell, (f * BOMB_SIZE, row * BOMB_SIZE))
    return sheet


BEAM_H = 520


def make_beams():
    """Columns: scratch, white, blue beam."""
    widths = [SCRATCH_W, WHITE_W, BLUE_W]
    tints = [(255, 110, 140), (200, 220, 255), (110, 180, 255)]
    sheet = Image.new("RGBA", (sum(widths), BEAM_H), (0, 0, 0, 0))
    x = 0
    columns = []
    for w, tint in zip(widths, tints):
        columns.append(x)
        beam = vertical_gradient((w - 4, BEAM_H), tint + (0,), tint + (150,))
        sheet.alpha_composite(beam, (x + 2, 0))
        x += w
    return sheet, columns


def make_parts():
    """Small pieces packed in one sheet; returns the sheet and named rectangles."""
    sheet = Image.new("RGBA", (1040, 480), (0, 0, 0, 0))
    d = ImageDraw.Draw(sheet)
    rects = {}

    def place(name, img, x, y):
        sheet.alpha_composite(img, (x, y))
        rects[name] = (x, y, img.width, img.height)

    # Judge line.
    line = Image.new("RGBA", (FIELD_W, NOTE_H), (0, 0, 0, 0))
    ld = ImageDraw.Draw(line)
    ld.rectangle((0, NOTE_H - 6, FIELD_W - 1, NOTE_H - 3), fill=(255, 80, 110, 255))
    ld.rectangle((0, NOTE_H - 9, FIELD_W - 1, NOTE_H - 7), fill=(255, 140, 160, 120))
    place("judgeline", line, 0, 0)
    # Measure line.
    measure = Image.new("RGBA", (FIELD_W, 2), (150, 160, 200, 110))
    place("measure", measure, 0, 24)
    # Gauge cells: 0 red lit, 1 normal lit, 2 red dim, 3 normal dim.
    for i, colour in enumerate([(255, 70, 90, 255), (90, 200, 255, 255), (90, 30, 40, 255), (30, 60, 90, 255)]):
        cell = Image.new("RGBA", (GAUGE_SEG_W, GAUGE_H), (0, 0, 0, 0))
        ImageDraw.Draw(cell).rectangle((0, 0, GAUGE_SEG_W - 1, GAUGE_H - 1), fill=colour)
        sheet.alpha_composite(cell, (i * GAUGE_SEG_W, 40))
    rects["gauge"] = (0, 40, GAUGE_SEG_W * 4, GAUGE_H)
    # Song position marker.
    marker = Image.new("RGBA", (18, 26), (0, 0, 0, 0))
    rounded(ImageDraw.Draw(marker), (0, 0, 17, 25), 4, fill=rgba(ACCENT))
    place("progress", marker, 60, 40)
    # Pressed key caps: white, blue; scratch ring.
    for name, lane in (("key_white", 1), ("key_blue", 2)):
        w = LANE_W[lane]
        top = 14 if lane % 2 else 6
        cap = Image.new("RGBA", (w, KEY_BOTTOM - KEY_TOP), (0, 0, 0, 0))
        rounded(ImageDraw.Draw(cap), (6, top, w - 6, KEY_BOTTOM - KEY_TOP - 10), 6,
                fill=(120, 200, 255, 200) if lane % 2 else (60, 150, 255, 220))
        place(name, cap, 100 + (0 if lane == 1 else 80), 40)
    ring = Image.new("RGBA", (112, 112), (0, 0, 0, 0))
    ImageDraw.Draw(ring).ellipse((2, 2, 109, 109), outline=(255, 110, 140, 230), width=5)
    place("scratch_ring", ring, 260, 40)
    # Turntable disc.
    disc = Image.new("RGBA", (96, 96), (0, 0, 0, 0))
    dd = ImageDraw.Draw(disc)
    dd.ellipse((0, 0, 95, 95), fill=(36, 38, 56, 255), outline=(120, 124, 160, 255), width=2)
    dd.ellipse((36, 36, 59, 59), fill=(200, 205, 225, 255))
    dd.rectangle((44, 4, 51, 30), fill=rgba(ACCENT))
    place("disc", disc, 380, 40)
    # Black pixel for fades and shutters.
    place("black", Image.new("RGBA", (8, 8), (0, 0, 0, 255)), 490, 40)
    # Banners.
    for i, (word, colour) in enumerate([("READY", ACCENT), ("LOADING", LABEL), ("FULL COMBO", (255, 220, 90)),
                                        ("FAILED", (255, 90, 100)), ("NO BGA", (70, 80, 110))]):
        banner = Image.new("RGBA", (520, 90), (0, 0, 0, 0))
        text_centered(ImageDraw.Draw(banner), (0, 0, 520, 90), word, 64, rgba(colour), stroke=3, stroke_fill=(8, 10, 20, 255))
        place(word.lower().replace(" ", "_"), banner, (i % 2) * 520, 180 + (i // 2) * 92)
    # Loading bar fill.
    place("loadbar", Image.new("RGBA", (400, 6), rgba(ACCENT)), 520, 456)
    return sheet, rects


def make_cover():
    cover = vertical_gradient((FIELD_W, FIELD_BOTTOM), (10, 12, 22), (22, 26, 44))
    d = ImageDraw.Draw(cover)
    d.rectangle((0, FIELD_BOTTOM - 4, FIELD_W - 1, FIELD_BOTTOM - 1), fill=rgba(ACCENT))
    text_centered(d, (0, FIELD_BOTTOM - 70, FIELD_W, FIELD_BOTTOM - 10), "SevenMania", 34, (60, 72, 110, 255))
    return cover


# ---------------------------------------------------------------- skin text
class Skin:
    def __init__(self):
        self.lines: list[str] = []

    def raw(self, *parts):
        self.lines.append(",".join(str(p) for p in parts))

    def comment(self, text=""):
        self.lines.append("//" + text)

    def src(self, name, index, image, rect, div=(1, 1), cycle=0, timer=0, params=()):
        x, y, w, h = rect
        self.raw(f"#SRC_{name}", index, image, x, y, w, h, div[0], div[1], cycle, timer, *params)

    def dst(self, name, index, time, rect, a=255, rgb=(255, 255, 255), blend=0, filt=0, angle=0, center=0,
            loop=0, timer=0, ops=(0, 0, 0), acc=0, offset=None):
        x, y, w, h = rect
        fields = [f"#DST_{name}", index, time, x, y, w, h, acc, a, *rgb, blend, filt, angle, center, loop, timer, *ops]
        if offset:
            fields.append(offset)
        self.raw(*fields)


def build_skin(note_cols, beam_cols, digit_rows, parts):
    s = Skin()
    s.comment("SevenMania default LR2 skin: 7KEY play, 1920x1080.")
    s.comment("Generated by tools/GenerateLr2DefaultSkin.py. Edit the script, not this file.")
    s.raw("#INFORMATION", 0, "SevenMania Default (7KEYS)", "SevenMania")
    s.raw("#RESOLUTION", 2)
    s.raw("#ENDOFHEADER")
    s.comment()
    s.raw("#SCRATCHSIDE", 0, 0)
    s.raw("#STARTINPUT", 500)
    s.raw("#LOADSTART", 300)
    s.raw("#LOADEND", 1300)
    s.raw("#PLAYSTART", 1000)
    s.raw("#FADEOUT", 1000)
    s.raw("#CLOSE", 1500)
    s.comment()
    images = ["bg.png", "notes.png", "judge.png", "digits.png", "bomb.png", "beam.png", "parts.png", "cover.png"]
    for name in images:
        s.raw("#IMAGE", name)
    BG, NOTES, JUDGE, DIGITS, BOMB, BEAM, PARTS, COVER = range(len(images))
    P = parts

    s.comment("Background")
    s.src("IMAGE", 0, BG, (0, 0, W, H))
    s.dst("IMAGE", 0, 0, (0, 0, W, H))

    s.comment("BGA, with a placeholder when the chart has none (option 170)")
    bx, by, bw, bh = BGA
    s.src("IMAGE", 0, PARTS, P["no_bga"])
    s.dst("IMAGE", 0, 0, (bx + (bw - 520) // 2, by + (bh - 90) // 2, 520, 90), ops=(170, 0, 0))
    s.src("BGA", 0, 0, (0, 0, 0, 0))
    s.dst("BGA", 0, 0, (bx, by, bw, bh), filt=1)

    s.comment("Key beams: lit while held (timer 100+lane), fading after release (timer 120+lane)")
    for lane in range(8):
        col = 0 if lane == 0 else 1 if lane % 2 else 2
        w = LANE_W[lane]
        rect = (LANE_X[lane], FIELD_BOTTOM - BEAM_H, w, BEAM_H)
        s.src("IMAGE", 0, BEAM, (beam_cols[col], 0, w, BEAM_H))
        s.dst("IMAGE", 0, 0, rect, blend=2, timer=100 + lane)
        s.src("IMAGE", 0, BEAM, (beam_cols[col], 0, w, BEAM_H))
        s.dst("IMAGE", 0, 0, rect, blend=2, loop=-1, timer=120 + lane)
        s.dst("IMAGE", 0, 120, rect, a=0)

    s.comment("Measure line and judge line")
    s.src("LINE", 0, PARTS, P["measure"])
    s.dst("LINE", 0, 0, (FIELD_L, JUDGE_Y, FIELD_W, 2))
    s.src("JUDGELINE", 0, PARTS, P["judgeline"])
    s.dst("JUDGELINE", 0, 0, (FIELD_L, JUDGE_Y, FIELD_W, NOTE_H))

    s.comment("Notes: lane 0 scratch, 1-7 keys")
    for lane in range(8):
        col = 0 if lane == 0 else 1 if lane % 2 else 2
        x, w = note_cols[col], LANE_W[lane]
        s.src("NOTE", lane, NOTES, (x, 0, w, NOTE_H))
        s.src("LN_START", lane, NOTES, (x, NOTE_H, w, NOTE_H))
        s.src("LN_END", lane, NOTES, (x, NOTE_H * 2, w, NOTE_H))
        s.src("LN_BODY_ACTIVE", lane, NOTES, (x, NOTE_H * 4, w, NOTE_H))
        s.src("LN_BODY", lane, NOTES, (x, NOTE_H * 3, w, NOTE_H))
        s.src("MINE", lane, NOTES, (x, NOTE_H * 5, w, NOTE_H))
    for lane in range(8):
        s.dst("NOTE", lane, 0, (LANE_X[lane], JUDGE_Y, LANE_W[lane], NOTE_H))

    s.comment("Lane cover (slider 4), drawn after the notes so it hides them")
    s.raw("#SRC_SLIDER", 0, COVER, 0, 0, FIELD_W, FIELD_BOTTOM, 1, 1, 0, 0, 2, FIELD_BOTTOM, 4, 1)
    s.dst("SLIDER", 0, 0, (FIELD_L, -FIELD_BOTTOM, FIELD_W, FIELD_BOTTOM))

    s.comment("Pressed keys and turntable")
    for lane in range(1, 8):
        name = "key_white" if lane % 2 else "key_blue"
        x, y, w, h = P[name]
        s.src("IMAGE", 0, PARTS, P[name])
        s.dst("IMAGE", 0, 0, (LANE_X[lane], KEY_TOP, w, h), timer=100 + lane)
    disc = P["disc"]
    cx, cy = LANE_X[0] + SCRATCH_W // 2, (KEY_TOP + KEY_BOTTOM) // 2
    s.src("IMAGE", 0, PARTS, disc)
    s.dst("IMAGE", 0, 0, (cx - disc[2] // 2, cy - disc[3] // 2, disc[2], disc[3]), filt=1, offset=1)
    ring = P["scratch_ring"]
    s.src("IMAGE", 0, PARTS, ring)
    s.dst("IMAGE", 0, 0, (cx - ring[2] // 2, cy - ring[3] // 2, ring[2], ring[3]), blend=2, timer=100)

    s.comment("Bombs (timer 50+lane) and holds (timer 70+lane)")
    for lane in range(8):
        cx = LANE_X[lane] + LANE_W[lane] // 2
        rect = (cx - BOMB_SIZE // 2, FIELD_BOTTOM - BOMB_SIZE // 2, BOMB_SIZE, BOMB_SIZE)
        s.src("IMAGE", 0, BOMB, (0, 0, BOMB_SIZE * BOMB_FRAMES, BOMB_SIZE), div=(BOMB_FRAMES, 1), cycle=240, timer=50 + lane)
        s.dst("IMAGE", 0, 0, rect, blend=2, loop=-1, timer=50 + lane)
        s.dst("IMAGE", 0, 240, rect, blend=2)
        s.src("IMAGE", 0, BOMB, (0, BOMB_SIZE, BOMB_SIZE * BOMB_FRAMES, BOMB_SIZE), div=(BOMB_FRAMES, 1), cycle=400, timer=70 + lane)
        s.dst("IMAGE", 0, 0, rect, blend=2, timer=70 + lane)

    s.comment("Judgement (0 empty POOR, 1 POOR, 2 BAD, 3 GOOD, 4 GREAT, 5 PGREAT) and combo under it")
    jx, jy = FIELD_CX - JUDGE_W // 2, 520
    for index in range(6):
        frames = 3 if index == 5 else 2
        s.src("NOWJUDGE_1P", index, JUDGE, (0, JUDGE_H * index, JUDGE_W * frames, JUDGE_H), div=(frames, 1),
              cycle=60 * frames, params=(1,))
        s.dst("NOWJUDGE_1P", index, 0, (jx - 12, jy - 4, JUDGE_W + 24, JUDGE_H + 8), loop=-1, timer=46)
        s.dst("NOWJUDGE_1P", index, 60, (jx, jy, JUDGE_W, JUDGE_H))
        s.dst("NOWJUDGE_1P", index, 700, (jx, jy, JUDGE_W, JUDGE_H))
        s.dst("NOWJUDGE_1P", index, 900, (jx, jy, JUDGE_W, JUDGE_H), a=0)
    cw, ch = DIGIT_SETS["combo"][:2]
    for index in (3, 4, 5):
        s.src("NOWCOMBO_1P", index, DIGITS, (0, digit_rows["combo"], cw * 10, ch), div=(10, 1), params=(0, 1, 5))
        s.dst("NOWCOMBO_1P", index, 0, (JUDGE_W // 2, JUDGE_H + 4, cw, ch), loop=-1, timer=46)
        s.dst("NOWCOMBO_1P", index, 700, (JUDGE_W // 2, JUDGE_H + 4, cw, ch))
        s.dst("NOWCOMBO_1P", index, 900, (JUDGE_W // 2, JUDGE_H + 4, cw, ch), a=0)

    s.comment("Groove gauge: 50 cells, and its value (number 107)")
    s.src("GROOVEGAUGE", 0, PARTS, P["gauge"], div=(4, 1), params=(GAUGE_STEP, 0))
    s.dst("GROOVEGAUGE", 0, 0, (FIELD_L, GAUGE_Y, GAUGE_SEG_W, GAUGE_H))
    gw, gh = DIGIT_SETS["gauge"][:2]
    s.src("NUMBER", 0, DIGITS, (0, digit_rows["gauge"], gw * 10, gh), div=(10, 1), params=(107, 0, 3))
    s.dst("NUMBER", 0, 0, (FIELD_L + 50 * GAUGE_STEP + 14, GAUGE_Y + 8, gw, gh))

    s.comment("Song position (slider 6)")
    m = P["progress"]
    s.raw("#SRC_SLIDER", 0, PARTS, *m, 1, 1, 0, 0, 2, FIELD_BOTTOM - 4 - m[3], 6, 1)
    s.dst("SLIDER", 0, 0, (PROGRESS_X - 4, 4, m[2], m[3]))

    s.comment("Statistics")
    bigw, bigh = DIGIT_SETS["big"][:2]
    smw, smh = DIGIT_SETS["small"][:2]

    def number(ref, digits, x, y, kind="small", align=0, zero=0):
        w, h = DIGIT_SETS[kind][:2]
        s.src("NUMBER", 0, DIGITS, (0, digit_rows[kind], w * 10, h), div=(10, 1), params=(ref, align, digits, zero))
        s.dst("NUMBER", 0, 0, (x, y, w, h))

    px = bx + 24
    number(101, 5, px, PANEL_TOP + 50, "big")                       # EX score
    number(102, 3, px, PANEL_TOP + 182, "big")                      # rate, whole part
    number(103, 2, px + 3 * bigw + 14, PANEL_TOP + 182, "big", zero=1)  # rate, two decimals
    number(105, 5, px, PANEL_TOP + 302, "big")                      # max combo
    for i, ref in enumerate((110, 111, 112, 113, 114)):              # PGREAT .. POOR counts
        number(ref, 5, bx + 520, PANEL_TOP + 20 + i * 64)
    number(160, 3, bx + 720, PANEL_TOP + 50)                        # BPM
    number(161, 2, bx + 720, PANEL_TOP + 160)                       # elapsed minutes
    number(162, 2, bx + 720 + 2 * smw + 18, PANEL_TOP + 160, zero=1)
    number(163, 2, bx + 720, PANEL_TOP + 270)                       # remaining minutes
    number(164, 2, bx + 720 + 2 * smw + 18, PANEL_TOP + 270, zero=1)

    s.comment("Before the song: LOADING while loading (option 80), then READY (timer 40)")
    ld = P["loading"]
    s.src("IMAGE", 0, PARTS, ld)
    s.dst("IMAGE", 0, 0, (FIELD_CX - 260, 400, 520, 90), ops=(80, 0, 0))
    lb = P["loadbar"]
    s.src("BARGRAPH", 0, PARTS, lb, params=(2, 0))
    s.dst("BARGRAPH", 0, 0, (FIELD_CX - 200, 500, 400, 6), ops=(80, 0, 0))
    rd = P["ready"]
    s.src("IMAGE", 0, PARTS, rd)
    s.dst("IMAGE", 0, 0, (FIELD_CX - 260, 400, 520, 90), a=0, loop=-1, timer=40)
    s.dst("IMAGE", 0, 150, (FIELD_CX - 260, 400, 520, 90))
    s.dst("IMAGE", 0, 800, (FIELD_CX - 260, 400, 520, 90))
    s.dst("IMAGE", 0, 1000, (FIELD_CX - 260, 380, 520, 90), a=0)

    s.comment("Full combo (timer 48)")
    fc = P["full_combo"]
    s.src("IMAGE", 0, PARTS, fc)
    s.dst("IMAGE", 0, 0, (FIELD_CX - 260, 380, 520, 90), a=0, loop=-1, timer=48)
    s.dst("IMAGE", 0, 200, (FIELD_CX - 260, 380, 520, 90))
    s.dst("IMAGE", 0, 1800, (FIELD_CX - 260, 380, 520, 90))
    s.dst("IMAGE", 0, 2200, (FIELD_CX - 260, 380, 520, 90), a=0)

    s.comment("Failed: shutters close over the playfield (timer 3)")
    half = FIELD_BOTTOM // 2
    s.src("IMAGE", 0, PARTS, P["black"])
    s.dst("IMAGE", 0, 0, (FIELD_L, -half, FIELD_W, half), loop=1000, timer=3, acc=2)
    s.dst("IMAGE", 0, 1000, (FIELD_L, 0, FIELD_W, half))
    s.src("IMAGE", 0, PARTS, P["black"])
    s.dst("IMAGE", 0, 0, (FIELD_L, FIELD_BOTTOM, FIELD_W, half), loop=1000, timer=3, acc=2)
    s.dst("IMAGE", 0, 1000, (FIELD_L, half, FIELD_W, half))
    fl = P["failed"]
    s.src("IMAGE", 0, PARTS, fl)
    s.dst("IMAGE", 0, 0, (FIELD_CX - 260, half - 45, 520, 90), a=0, loop=1200, timer=3)
    s.dst("IMAGE", 0, 900, (FIELD_CX - 260, half - 45, 520, 90), a=0)
    s.dst("IMAGE", 0, 1200, (FIELD_CX - 260, half - 45, 520, 90))

    s.comment("End of the song: fade to black (timer 2)")
    s.src("IMAGE", 0, PARTS, P["black"])
    s.dst("IMAGE", 0, 0, (0, 0, W, H), a=0, loop=1000, timer=2)
    s.dst("IMAGE", 0, 1000, (0, 0, W, H))
    return "\r\n".join(s.lines) + "\r\n"


def main() -> int:
    OUT.mkdir(parents=True, exist_ok=True)
    notes, note_cols, _ = make_notes()
    beams, beam_cols = make_beams()
    digits, digit_rows = make_digits()
    parts, rects = make_parts()
    pictures = {
        "bg.png": make_background(),
        "notes.png": notes,
        "judge.png": make_judges(),
        "digits.png": digits,
        "bomb.png": make_bomb(),
        "beam.png": beams,
        "parts.png": parts,
        "cover.png": make_cover(),
    }
    for name, img in pictures.items():
        avoid_colour_key(img).save(OUT / name, optimize=True)
    skin = build_skin(note_cols, beam_cols, digit_rows, rects)
    skin.encode("ascii")  # The parser reads Windows-31J; keep the text plain ASCII.
    (OUT / "play_7.lr2skin").write_bytes(skin.encode("ascii"))
    print(f"wrote {len(pictures)} pictures and play_7.lr2skin to {OUT.relative_to(ROOT)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
