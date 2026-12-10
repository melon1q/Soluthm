"""Generates the Soluthm default skin as beatoraja JSON skins (1920x1080).

Every picture is drawn here with Pillow's bundled font; nothing is copied from another skin.
Run from the repository root:

    python -I tools/GenerateBeatorajaDefaultSkin.py

It rewrites Assets/Skins/DefaultSkin/beatoraja/ (the .json skins and img/*.png).
The skins use only what src/skin/beatoraja/BeatorajaSkin.cpp converts (docs/BeatorajaSkinSupport.md):
panels and lamps are the reserved solid images -110/-111, numbers and notes come from the PNG sheets,
and every text uses the system font through the "text" objects.

Screens: play 7/5/14/10/9KEY (type 0-4), select (5), decide (6), result (7), skin select (9),
course result (15). Key config (8) is not generated: the game opens its own screen for it.
All beatoraja coordinates have a bottom-left origin; top() converts from the top-left layout used here.
"""
from __future__ import annotations

import contextlib
import json
import pathlib
import shutil

from PIL import Image, ImageDraw, ImageFont

ROOT = pathlib.Path(__file__).resolve().parents[1]
OUT = ROOT / "Assets" / "Skins" / "DefaultSkin" / "beatoraja"
IMG = OUT / "img"
W, H = 1920, 1080

# ------------------------------------------------------------------ palette
WHITE = (240, 240, 240)
BLUE = (88, 168, 255)
RED = (255, 86, 120)
YELLOW = (255, 214, 80)
GREEN = (96, 220, 120)
ACCENT = (225, 225, 225)  # no hue: only state colours (lamps, notes, judgements, gauge) carry colour
LIT = (78, 78, 78)        # a pressed or open button, and the chosen replay
LIT_EDGE = (190, 190, 190)
TEXT = (236, 236, 236)
DIM = (150, 150, 150)
PANEL = (16, 16, 16)
EDGE = (84, 84, 84)
JUDGE_COLORS = [(120, 230, 255), (255, 214, 80), (120, 224, 140), (110, 150, 255), (255, 96, 110), (170, 170, 190)]
JUDGE_NAMES = ["PGREAT", "GREAT", "GOOD", "BAD", "POOR", "MISS"]
LAMP_COLORS = [None, (170, 60, 60), (150, 90, 200), (190, 120, 230), (110, 220, 120), (90, 160, 255),
               (255, 110, 70), (255, 214, 80), (120, 240, 255), (255, 255, 255), (255, 170, 255)]
LEVEL_COLORS = [(190, 190, 200), (110, 230, 130), (110, 170, 255), (255, 214, 80), (255, 100, 100), (210, 120, 255),
                (190, 190, 200)]


def font(size: int) -> ImageFont.FreeTypeFont:
    return ImageFont.load_default(size=size)


def top(x: float, t: float, w: float, h: float) -> dict:
    """Top-left layout -> beatoraja destination frame (bottom-left origin)."""
    return {"x": x, "y": H - t - h, "w": w, "h": h}


# ------------------------------------------------------------------ pictures
def smooth(size, draw_fn, scale=4):
    """Draws at scale x, then shrinks: anti-aliased shapes without a vector library."""
    big = Image.new("RGBA", (size[0] * scale, size[1] * scale), (0, 0, 0, 0))
    draw_fn(ImageDraw.Draw(big), scale)
    return big.resize(size, Image.LANCZOS)


def shade(color, f):
    return tuple(max(0, min(255, int(c * f))) for c in color[:3])


def gradient_block(size, color, top_f=1.0, bottom_f=0.85, radius=3):
    w, h = size

    def paint(d, s):
        for y in range(h * s):
            t = y / max(1, h * s - 1)
            d.line([(0, y), (w * s, y)], fill=shade(color, top_f + (bottom_f - top_f) * t) + (255,))

    layer = smooth(size, paint, 1)
    mask = smooth(size, lambda d, s: d.rounded_rectangle([0, 0, w * s - 1, h * s - 1], radius * s, fill=(255, 255, 255, 255)))
    out = Image.new("RGBA", size, (0, 0, 0, 0))
    out.paste(layer, (0, 0), mask.getchannel("A"))
    edge = smooth(size, lambda d, s: d.rounded_rectangle([0, 0, w * s - 1, h * s - 1], radius * s,
                                                         outline=shade(color, 1.5) + (255,), width=s))
    return Image.alpha_composite(out, edge)


def make_background():
    # Plain black on every screen; the skin scales this 480x270 picture up, so it stays a few hundred bytes.
    Image.new("RGB", (480, 270), (0, 0, 0)).save(IMG / "bg.png", optimize=True)


def make_digits(name, cw, ch):
    sheet = Image.new("RGBA", (cw * 10, ch), (0, 0, 0, 0))
    f = font(int(ch * 0.86))
    d = ImageDraw.Draw(sheet)
    for i in range(10):
        d.text((i * cw + cw / 2, ch / 2), str(i), font=f, fill=(255, 255, 255, 255), anchor="mm")
    sheet.save(IMG / name, optimize=True)


def make_signed_digits(name, cw, ch):
    """24 cells: digits, a blank back zero and a blank sign (positive set), then the same with a minus (negative set)."""
    sheet = Image.new("RGBA", (cw * 24, ch), (0, 0, 0, 0))
    f = font(int(ch * 0.86))
    d = ImageDraw.Draw(sheet)
    for group in range(2):
        for i in range(10):
            d.text(((group * 12 + i) * cw + cw / 2, ch / 2), str(i), font=f, fill=(255, 255, 255, 255), anchor="mm")
    d.rectangle([23 * cw + cw * 0.2, ch / 2 - 1.5, 23 * cw + cw * 0.8, ch / 2 + 1.5], fill=(255, 255, 255, 255))
    sheet.save(IMG / name, optimize=True)


NOTE_COLORS = {"w": WHITE, "b": BLUE, "s": RED, "y": YELLOW, "g": GREEN}
NOTE_ORDER = ["w", "b", "s", "y", "g"]
NOTE_CELL_W, NOTE_H, BODY_H = 64, 24, 16


def make_notes():
    """Columns per colour: tap, long start, long end, long body, held long body. Then mine and a 4x4 marker."""
    sheet = Image.new("RGBA", (NOTE_CELL_W * (len(NOTE_ORDER) + 1), 112), (0, 0, 0, 0))
    for i, key in enumerate(NOTE_ORDER):
        color = NOTE_COLORS[key]
        x = i * NOTE_CELL_W
        sheet.paste(gradient_block((NOTE_CELL_W, NOTE_H), color), (x, 0))
        sheet.paste(gradient_block((NOTE_CELL_W, NOTE_H), shade(color, 0.8)), (x, NOTE_H))
        sheet.paste(gradient_block((NOTE_CELL_W, NOTE_H), shade(color, 0.8)), (x, NOTE_H * 2))
        for row, factor in ((72, 0.45), (88, 0.95)):
            body = Image.new("RGBA", (NOTE_CELL_W, BODY_H), shade(color, factor) + (255,))
            d = ImageDraw.Draw(body)
            d.rectangle([0, 0, 2, BODY_H], fill=shade(color, factor * 1.35) + (255,))
            d.rectangle([NOTE_CELL_W - 3, 0, NOTE_CELL_W, BODY_H], fill=shade(color, factor * 1.35) + (255,))
            sheet.paste(body, (x, row))
    mx = len(NOTE_ORDER) * NOTE_CELL_W
    mine = smooth((NOTE_CELL_W, NOTE_H), lambda d, s: (
        d.rounded_rectangle([0, 0, NOTE_CELL_W * s - 1, NOTE_H * s - 1], 5 * s, fill=(70, 12, 18, 255), outline=(255, 70, 70, 255), width=2 * s),
        [d.line([(k * s, NOTE_H * s), ((k + NOTE_H) * s, 0)], fill=(255, 70, 70, 255), width=2 * s) for k in range(-NOTE_H, NOTE_CELL_W, 12)]))
    sheet.paste(mine, (mx, 0))
    ImageDraw.Draw(sheet).rectangle([0, 104, 3, 107], fill=(255, 255, 255, 255))
    sheet.save(IMG / "notes.png", optimize=True)


JUDGE_W, JUDGE_H = 320, 64


def make_judge():
    sheet = Image.new("RGBA", (JUDGE_W, JUDGE_H * 6), (0, 0, 0, 0))
    f = font(52)
    d = ImageDraw.Draw(sheet)
    for i, (name, color) in enumerate(zip(JUDGE_NAMES, JUDGE_COLORS)):
        cy = i * JUDGE_H + JUDGE_H / 2
        d.text((JUDGE_W / 2 + 2, cy + 3), name, font=f, fill=(0, 0, 0, 150), anchor="mm", stroke_width=2, stroke_fill=(0, 0, 0, 150))
        d.text((JUDGE_W / 2, cy), name, font=f, fill=color + (255,), anchor="mm", stroke_width=1, stroke_fill=shade(color, 1.3) + (255,))
    sheet.save(IMG / "judge.png", optimize=True)


GAUGE_TILE = (12, 28)
# lit below the border, unlit below, lit above, unlit above, flash lit below
GAUGE_TILES = [(50, 150, 255), (30, 30, 30), (255, 64, 96), (62, 14, 26), (150, 205, 255)]


def make_gauge():
    sheet = Image.new("RGBA", (GAUGE_TILE[0] * len(GAUGE_TILES), GAUGE_TILE[1]), (0, 0, 0, 0))
    for i, color in enumerate(GAUGE_TILES):
        tile = Image.new("RGBA", GAUGE_TILE, color + (255,))
        ImageDraw.Draw(tile).rectangle([GAUGE_TILE[0] - 2, 0, GAUGE_TILE[0], GAUGE_TILE[1]], fill=(0, 0, 0, 120))
        sheet.paste(tile, (i * GAUGE_TILE[0], 0))
    sheet.save(IMG / "gauge.png", optimize=True)


BAR_W, BAR_H = 1060, 70
BAR_FRAMES = [(26, 26, 26), (46, 46, 46), (46, 46, 46), (46, 46, 46), (26, 26, 26), (46, 46, 46)]  # folders, tables and courses are lighter


def make_bars():
    sheet = Image.new("RGBA", (BAR_W, BAR_H * 6), (0, 0, 0, 0))
    for i, color in enumerate(BAR_FRAMES):
        def paint(d, s, color=color):
            d.rounded_rectangle([0, 0, BAR_W * s - 1, BAR_H * s - 1], 3 * s, fill=color + (240,), outline=shade(color, 2.0) + (255,), width=s)
        sheet.paste(smooth((BAR_W, BAR_H), paint), (0, i * BAR_H))
    sheet.save(IMG / "bars.png", optimize=True)


def make_glow():
    size = 128
    img = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    px = img.load()
    for y in range(size):
        for x in range(size):
            r = (((x - 63.5) ** 2 + (y - 63.5) ** 2) ** 0.5) / 64
            if r < 1:
                a = (1 - r) ** 1.6
                px[x, y] = (255, 255, 255, int(255 * a))
    img.save(IMG / "glow.png", optimize=True)


def make_beam():
    img = Image.new("RGBA", (16, 256), (0, 0, 0, 0))
    px = img.load()
    for y in range(256):
        a = int(255 * (y / 255) ** 1.4)  # fades out towards the top of the lane
        for x in range(16):
            px[x, y] = (255, 255, 255, a)
    img.save(IMG / "beam.png", optimize=True)


PILL_W, PILL_H = 208, 40
BUTTONS = {}  # name -> (x, y) in buttons.png
STATE_BUTTONS = {
    "mode": ("MODE", ["ALL", "5K", "7K", "10K", "14K", "PMS"]),
    "diff": ("DIFF", ["ALL", "BEGINNER", "NORMAL", "HYPER", "ANOTHER", "INSANE"]),
    "sort": ("SORT", ["TITLE", "ARTIST", "BPM", "LENGTH", "LEVEL", "LAMP", "SCORE"]),
    "gauge": ("GAUGE", ["ASSIST", "EASY", "NORMAL", "HARD", "EX-HARD", "HAZARD"]),
    "random": ("RAN", ["OFF", "MIRROR", "RANDOM", "R-RANDOM", "S-RANDOM", "SPIRAL", "H-RANDOM", "ALL-SCR", "RAND-EX", "S-RAND-EX"]),
}
# Option windows. The host opens panel 1 on START, 2 on SELECT, 3 on both, and on buttons 1-3 (a second press closes).
OPT_W, OPT_H = 480, 64  # the full-screen option windows use large pills, packed in options.png
PANEL_BTN = (136, 40)
ON_OFF = ["OFF", "ON"]
PANELS = {
    1: ("PLAY OPTION", "START", "OPTION", [
        ("arr1", "ARRANGE 1P", 42, STATE_BUTTONS["random"][1]),
        ("arr2", "ARRANGE 2P", 43, STATE_BUTTONS["random"][1]),
        ("dp", "DP OPTION", 54, ["OFF", "FLIP", "BATTLE", "L-ASSIST"]),
        ("gauge", "GAUGE", 40, STATE_BUTTONS["gauge"][1]),
        ("hsfix", "HS FIX", 55, ["OFF", "START", "MAX", "MAIN", "MIN", "CONSTANT"]),
        ("bga", "BGA", 72, ["OFF", "ON", "AUTOPLAY"]),
        ("cover", "LANE COVER", 330, ON_OFF),
        ("lift", "LIFT", 331, ON_OFF),
        ("hidden", "HIDDEN", 332, ON_OFF)]),
    2: ("GAUGE ASSIST", "SELECT", "ASSIST", [
        ("shift", "GAUGE SHIFT", 78, ["OFF", "CONTINUE", "TO GROOVE", "BEST CLEAR", "SELECT UNDER"]),
        ("floor", "SHIFT FLOOR", 341, ["ASSIST", "EASY", "NORMAL"]),
        ("judge", "AUTO JUDGE", 75, ["OFF", "SUGGEST", "REALTIME"])]),
}
# The four replay slots stay on the select screen: (label, button, op when empty, op when saved, op when chosen).
REPLAYS = [("BEST SCORE", 19, 196, 197, 1205), ("LATEST", 316, 1196, 1197, 1206), ("MIN MISS", 317, 1199, 1200, 1207),
           ("MAX COMBO", 318, 1202, 1203, 1208)]
REPLAY_W, REPLAY_H = 164, 36
# Panel 3 (START + SELECT, the 5 key) lists every option of panels 1 and 2, plus the judge timing.
PANEL3 = ("SUB OPTION", "START + SELECT", "SUB")
ACTION_BUTTONS = ["PLAY", "AUTO PLAY", "PRACTICE", "KEY CONFIG", "SKIN", "IR"]
TABS = [(170, "7KEY PLAY"), (171, "5KEY PLAY"), (172, "14KEY PLAY"), (173, "10KEY PLAY"), (174, "9KEY PLAY"),
        (175, "MUSIC SELECT"), (176, "DECIDE"), (177, "RESULT"), (178, "KEY CONFIG"), (179, "SKIN SELECT"), (185, "COURSE RESULT")]


def pill(w, h, label, value=None, fill=(28, 28, 28), edge=EDGE, text_color=TEXT, sizes=(15, 20)):
    def paint(d, s):
        d.rounded_rectangle([0, 0, w * s - 1, h * s - 1], 3 * s, fill=fill + (245,), outline=edge + (255,), width=s)
    img = smooth((w, h), paint)
    d = ImageDraw.Draw(img)
    if value is None:
        d.text((w / 2, h / 2), label, font=font(sizes[1]), fill=text_color + (255,), anchor="mm")
    else:
        pad = 14 if h < 50 else 24
        d.text((pad, h / 2), label, font=font(sizes[0]), fill=DIM + (255,), anchor="lm")
        d.text((w - pad, h / 2), value, font=font(sizes[1]), fill=text_color + (255,), anchor="rm")
    return img


def make_buttons():
    rows = []
    for name in ACTION_BUTTONS:
        rows.append((("action", name), pill(PILL_W - 38, PILL_H + 8, name)))
    for key, (prefix, values) in STATE_BUTTONS.items():
        for index, value in enumerate(values):
            rows.append((("state", key, index), pill(PILL_W, PILL_H, value)))
    for index, (label, *_rest) in enumerate(REPLAYS):
        rows.append((("replay", index, 1), pill(REPLAY_W, REPLAY_H, label)))
        rows.append((("replay", index, 2), pill(REPLAY_W, REPLAY_H, label, fill=LIT, edge=LIT_EDGE)))
        rows.append((("replay", index, 0), pill(REPLAY_W, REPLAY_H, label, fill=(18, 18, 18), edge=(50, 50, 50), text_color=(90, 90, 90))))
    for n, name in ((1, PANELS[1][2]), (2, PANELS[2][2]), (3, PANEL3[2])):
        rows.append((("panelbtn", n, 0), pill(*PANEL_BTN, name)))
        rows.append((("panelbtn", n, 1), pill(*PANEL_BTN, name, fill=LIT, edge=LIT_EDGE)))
    for ref, label in TABS:
        rows.append((("tab", ref, 0), pill(300, 44, label)))
        rows.append((("tab", ref, 1), pill(300, 44, label, fill=LIT, edge=LIT_EDGE)))
    columns = 4
    cell_w, cell_h = 312, 56
    sheet = Image.new("RGBA", (columns * cell_w, ((len(rows) + columns - 1) // columns) * cell_h), (0, 0, 0, 0))
    for n, (key, image) in enumerate(rows):
        x, y = (n % columns) * cell_w, (n // columns) * cell_h
        sheet.paste(image, (x, y))
        BUTTONS[key] = (x, y, image.size[0], image.size[1])
    sheet.save(IMG / "buttons.png", optimize=True)


OPTIONS = {}  # ("opt", name, value) / "judge" / "close" -> box in options.png


def make_options():
    """Large pills for the full-screen option windows, one per option value, in a single column."""
    rows = []
    for panel in PANELS.values():
        for name, label, _ref, values in panel[3]:
            for index, value in enumerate(values):
                rows.append((("opt", name, index), pill(OPT_W, OPT_H, label, value, sizes=(22, 30))))
    rows.append(("judge", pill(OPT_W, OPT_H, "JUDGE TIMING", "", sizes=(22, 30))))
    rows.append(("limit", pill(OPT_W, OPT_H, "ACCURACY LIMIT", "", sizes=(22, 30))))
    rows.append(("close", pill(OPT_W, OPT_H, "CLOSE", sizes=(22, 30))))
    sheet = Image.new("RGBA", (OPT_W, OPT_H * len(rows)), (0, 0, 0, 0))
    for n, (key, image) in enumerate(rows):
        sheet.paste(image, (0, n * OPT_H))
        OPTIONS[key] = (0, n * OPT_H, OPT_W, OPT_H)
    sheet.save(IMG / "options.png", optimize=True)


UI = {}


def make_ui():
    """Handles and the skin-select option pill."""
    sheet = Image.new("RGBA", (640, 140), (0, 0, 0, 0))
    handle = gradient_block((16, 40), ACCENT, 1.1, 0.7, 6)
    sheet.paste(handle, (0, 0))
    UI["handle"] = (0, 0, 16, 40)
    mark = gradient_block((16, 16), ACCENT, 1.1, 0.7, 5)
    sheet.paste(mark, (24, 0))
    UI["mark"] = (24, 0, 16, 16)
    option = pill(640, 60, "", fill=(28, 28, 28))
    d = ImageDraw.Draw(option)
    d.text((24, 30), "<", font=font(30), fill=ACCENT + (255,), anchor="lm")
    d.text((616, 30), ">", font=font(30), fill=ACCENT + (255,), anchor="rm")
    sheet.paste(option, (0, 60))
    UI["option"] = (0, 60, 640, 60)
    sheet.save(IMG / "ui.png", optimize=True)


# ------------------------------------------------------------------ skin builder
class Skin:
    def __init__(self, kind: int, name: str, **header):
        self.d = {"type": kind, "name": name, "author": "Soluthm", "w": W, "h": H, **header,
                  "source": [], "image": [], "imageset": [], "value": [], "text": [], "slider": [],
                  "graph": [], "destination": []}
        self.sheets: dict[str, int] = {}
        self.sizes: dict[str, tuple[int, int]] = {}

    def source(self, sheet: str) -> int:
        if sheet not in self.sheets:
            self.sheets[sheet] = len(self.sheets)
            self.sizes[sheet] = Image.open(IMG / sheet).size
            self.d["source"].append({"id": self.sheets[sheet], "path": f"img/{sheet}"})
        return self.sheets[sheet]

    def image(self, ident, sheet, box=None, **extra):
        self.source(sheet)
        x, y, w, h = box if box else (0, 0, *self.sizes[sheet])
        self.d["image"].append({"id": ident, "src": self.source(sheet), "x": x, "y": y, "w": w, "h": h, **extra})
        return ident

    def imageset(self, ident, ref, images, **extra):
        self.d["imageset"].append({"id": ident, "ref": ref, "images": images, **extra})
        return ident

    def value(self, ident, sheet, cell, ref=None, digit=4, align=0, cells=10, **extra):
        entry = {"id": ident, "src": self.source(sheet), "x": 0, "y": 0, "w": cell[0] * cells, "h": cell[1], "divx": cells,
                 "digit": digit, "align": align, **extra}
        if ref is not None:
            entry["ref"] = ref
        self.d["value"].append(entry)
        return ident

    def text(self, ident, size=0, ref=None, const=None, align=0, overflow=2, **extra):
        entry = {"id": ident, "size": size, "align": align, "overflow": overflow, **extra}
        if ref is not None:
            entry["ref"] = ref
        if const is not None:
            entry["constantText"] = const
        self.d["text"].append(entry)
        return ident

    def slider(self, ident, sheet, box, angle, rng, kind, **extra):
        x, y, w, h = box
        self.d["slider"].append({"id": ident, "src": self.source(sheet), "x": x, "y": y, "w": w, "h": h,
                                 "angle": angle, "range": rng, "type": kind, **extra})
        return ident

    def place(self, ident, x, t, w, h, color=None, a=255, frames=None, **extra):
        """Adds a destination. color is (r, g, b); frames are extra keyframes (time, a, x, ...)."""
        frame = {**top(x, t, w, h), "a": a}
        if color:
            frame.update(r=color[0], g=color[1], b=color[2])
        dst = [{"time": 0, **frame}] + (frames or [])
        # beatoraja reads a missing "loop" as 0, which restarts the animation after its last key: a fade would
        # replay for ever. Looping at the last key holds the final state.
        if frames:
            extra.setdefault("loop", max(f["time"] for f in dst))
        self.d["destination"].append({"id": ident, "dst": dst, **extra})

    def box(self, x, t, w, h, color, a=255, **extra):
        self.place(-111, x, t, w, h, color, a, **extra)

    def black(self, x, t, w, h, a=255, **extra):
        self.place(-110, x, t, w, h, None, a, **extra)

    def label(self, ident, x, t, w, h, color=TEXT, **extra):
        """Text destination. beatoraja anchors centred/right-aligned text at x, so the box's left edge is
        converted using the alignment of the text object itself (they cannot disagree)."""
        align = next(d["align"] for d in self.d["text"] if d["id"] == ident)
        anchor = x + (w / 2 if align == 1 else w if align == 2 else 0)
        self.place(ident, anchor, t, w, h, color, **extra)

    @contextlib.contextmanager
    def soluthm(self, after=None):
        """Definitions and placements made inside go to the "soluthm" block (docs/SoluthmSkinExtension-v1-draft.md),
        which only this player reads. after: the root id they are drawn just above; on top without one."""
        block = self.d.setdefault("soluthm", {"version": 1, "image": [], "value": [], "text": [], "destination": []})
        root = {key: self.d[key] for key in ("image", "value", "text", "destination")}
        start = len(block["destination"])
        self.d.update({key: block[key] for key in root})
        try:
            yield
        finally:
            self.d.update(root)
            if after is not None:
                for entry in block["destination"][start:]:
                    entry["after"] = after

    def save(self, name: str):
        text = json.dumps(self.d, ensure_ascii=False, indent=1)
        (OUT / name).write_text(text + "\n", encoding="utf-8")


def background(sk: Skin, fade_ms=350):
    sk.image("bg", "bg.png")
    sk.place("bg", 0, 0, W, H, filter=1)
    return fade_ms


def fade_in(sk: Skin, ms=350):
    """Black-to-clear on the scene clock. Only for screens entered once per visit (play, decide, result):
    the host restarts that clock whenever the select screen is re-entered, so select screens must not use it."""
    sk.black(0, 0, W, H, 255, frames=[{"time": ms, "a": 0}])


def digits_set(sk: Skin, prefix, sheet, cell):
    """Registers nothing; returns a function creating one number object per call."""
    counter = [0]

    def make(ref, digit, align=0, **extra):
        counter[0] += 1
        return sk.value(f"{prefix}{counter[0]}", sheet, cell, ref=ref, digit=digit, align=align, **extra)
    return make


# ------------------------------------------------------------------ play
class Lane:
    def __init__(self, x, w, color, timer):
        self.x, self.w, self.color, self.timer = x, w, color, timer  # timer: key index (100+n, bomb 50+n, hold 70+n)


def lane_layout(mode):
    """Returns (lanes in beatoraja note.dst order, field left, field right, (panel x, panel width))."""
    if mode == 0:
        widths, colors = [72, 58, 72, 58, 72, 58, 72], ["w", "b", "w", "b", "w", "b", "w"]
        x = 90
        scratch = Lane(x, 120, "s", 0)
        x += 120
        keys = []
        for i, (w, c) in enumerate(zip(widths, colors)):
            keys.append(Lane(x, w, c, i + 1))
            x += w
        return keys + [scratch], 90, x, (760, 1024)
    if mode == 1:
        widths, colors = [72, 58, 72, 58, 72], ["w", "b", "w", "b", "w"]
        x = 120
        scratch = Lane(x, 120, "s", 0)
        x += 120
        keys = []
        for i, (w, c) in enumerate(zip(widths, colors)):
            keys.append(Lane(x, w, c, i + 1))
            x += w
        return keys + [scratch], 120, x, (760, 1024)
    if mode == 4:
        colors = ["w", "y", "g", "b", "s", "b", "g", "y", "w"]
        x = 90
        lanes = []
        for i, c in enumerate(colors):
            lanes.append(Lane(x, 66, c, i + 1))
            x += 66
        return lanes, 90, x, (760, 1024)
    # DP: 1P scratch left, 2P scratch right
    key_count = 7 if mode == 2 else 5
    base = ["w", "b", "w", "b", "w", "b", "w"][:key_count]
    widths = [58, 46, 58, 46, 58, 46, 58][:key_count]
    left = 40
    x = left
    scratch1 = Lane(x, 96, "s", 0)
    x += 96
    keys1 = []
    for i, (w, c) in enumerate(zip(widths, base)):
        keys1.append(Lane(x, w, c, i + 1))
        x += w
    x += 48
    keys2 = []
    for i, (w, c) in enumerate(zip(widths, base)):
        keys2.append(Lane(x, w, c, 10 + i + 1))
        x += w
    scratch2 = Lane(x, 96, "s", 10)
    x += 96
    panel = (1060, 820) if mode == 2 else (860, 1024)
    return keys1 + [scratch1] + keys2 + [scratch2], left, x, panel


KEY_NAMES = ["7KEY", "5KEY", "14KEY", "10KEY", "9KEY"]
JUDGE_LINE = 880  # top-left y of the timing line
KEY_TOP, KEY_H = 886, 92


def build_play(mode: int):
    lanes, fl, fr, (px, pw) = lane_layout(mode)
    fw = fr - fl
    sk = Skin(mode, f"Soluthm Default {KEY_NAMES[mode]}", close=700, fadeout=700)
    background(sk)

    # BGA: a 16:9 box in the right area, framed.
    bga_w = pw if pw <= 1024 else 1024
    bga_h = int(bga_w * 9 / 16)
    bx, by = px, 40
    sk.d["bga"] = {"id": "bga"}
    sk.black(bx - 6, by - 6, bga_w + 12, bga_h + 12, 255)
    sk.place("bga", bx, by, bga_w, bga_h)
    for rx, rt, rw, rh in ((bx - 6, by - 6, bga_w + 12, 4), (bx - 6, by + bga_h + 2, bga_w + 12, 4),
                           (bx - 6, by - 6, 4, bga_h + 12), (bx + bga_w + 2, by - 6, 4, bga_h + 12)):
        sk.box(rx, rt, rw, rh, EDGE, 255)

    # Lane field
    sk.black(fl - 8, 0, fw + 16, JUDGE_LINE + 4, 210)
    sk.box(fl - 8, 0, 4, JUDGE_LINE + 4, EDGE, 255)
    sk.box(fr + 4, 0, 4, JUDGE_LINE + 4, EDGE, 255)
    ordered = sorted(lanes, key=lambda l: l.x)
    for lane in ordered:
        tint = {"w": (255, 255, 255), "s": (255, 80, 110)}.get(lane.color, (120, 170, 255))
        sk.box(lane.x, 0, lane.w, JUDGE_LINE, tint, 16 if lane.color != "w" else 10)
        sk.box(lane.x + lane.w - 1, 0, 1, JUDGE_LINE, (255, 255, 255), 28)

    # Notes; everything below this point draws over them.
    note_images = {}
    for ci, key in enumerate(NOTE_ORDER):
        x = ci * NOTE_CELL_W
        note_images[key] = [
            sk.image(f"n-{key}", "notes.png", (x, 0, NOTE_CELL_W, NOTE_H)),
            sk.image(f"s-{key}", "notes.png", (x, NOTE_H, NOTE_CELL_W, NOTE_H)),
            sk.image(f"e-{key}", "notes.png", (x, NOTE_H * 2, NOTE_CELL_W, NOTE_H)),
            sk.image(f"b-{key}", "notes.png", (x, 72, NOTE_CELL_W, BODY_H)),
            sk.image(f"a-{key}", "notes.png", (x, 88, NOTE_CELL_W, BODY_H)),
        ]
    mine = sk.image("mine", "notes.png", (NOTE_CELL_W * len(NOTE_ORDER), 0, NOTE_CELL_W, NOTE_H))
    line = sk.image("line", "notes.png", (0, 104, 4, 4))
    marker = top(fl, JUDGE_LINE, fw, 2)
    sk.d["note"] = {
        "id": "notes",
        "note": [note_images[l.color][0] for l in lanes],
        "lnstart": [note_images[l.color][1] for l in lanes],
        "lnend": [note_images[l.color][2] for l in lanes],
        "lnbody": [note_images[l.color][3] for l in lanes],
        "lnbodyActive": [note_images[l.color][4] for l in lanes],
        "mine": [mine for _ in lanes],
        "size": [NOTE_H for _ in lanes],
        "group": [{"id": line, "dst": [{"x": fl, "y": marker["y"], "w": fw, "h": 2, "a": 110}]}],
        "dst": [{"x": l.x, "y": H - JUDGE_LINE, "w": l.w, "h": JUDGE_LINE} for l in lanes],
    }
    sk.d["destination"].append({"id": "notes"})

    # Judge line, keys, beams, bombs
    sk.box(fl - 8, JUDGE_LINE, fw + 16, 5, (255, 70, 90), 235)
    sk.image("beam", "beam.png")
    sk.image("glow", "glow.png")
    for lane in ordered:
        n = lane.timer
        beam_tint = {"w": (200, 225, 255), "s": (255, 110, 140)}.get(lane.color, (120, 175, 255))
        body = {"w": (190, 198, 214), "s": (170, 70, 96)}.get(lane.color, (70, 110, 190))
        lit = {"w": (255, 255, 255), "s": (255, 130, 160)}.get(lane.color, (150, 200, 255))
        sk.box(lane.x + 2, KEY_TOP, lane.w - 4, KEY_H, body, 235)
        sk.box(lane.x + 2, KEY_TOP, lane.w - 4, 4, (255, 255, 255), 60)
        sk.box(lane.x + 2, KEY_TOP, lane.w - 4, KEY_H, lit, 255, timer=100 + n)
        sk.place("beam", lane.x, JUDGE_LINE - 300, lane.w, 300, beam_tint, 150, timer=100 + n)
        sk.place("glow", lane.x - 20, JUDGE_LINE - 56, lane.w + 40, 112, lit, 255, timer=70 + n)
        cx = lane.x + lane.w / 2
        sk.place("glow", cx - 40, JUDGE_LINE - 40, 80, 80, lit, 255, timer=50 + n,
                 frames=[{"time": 220, **top(cx - 100, JUDGE_LINE - 100, 200, 200), "a": 0}])
    sk.box(fl - 8, KEY_TOP + KEY_H + 4, fw + 16, 4, EDGE, 255)

    # Gauge under the keys
    gauge_w = (fw // 50) * 50
    nodes = []
    tiles = []
    for i in range(len(GAUGE_TILES)):
        tiles.append(sk.image(f"gt{i}", "gauge.png", (i * GAUGE_TILE[0], 0, GAUGE_TILE[0], GAUGE_TILE[1])))
    for gauge_type in range(6):
        groove = gauge_type < 3
        for slot in range(6):
            if slot == 0:
                tile = 0 if groove else 2
            elif slot == 1:
                tile = 1 if groove else 3
            elif slot == 2:
                tile = 2
            elif slot == 3:
                tile = 3
            elif slot == 4:
                tile = 4 if groove else 2
            else:
                tile = 1 if groove else 3
            nodes.append(tiles[tile])
    sk.d["gauge"] = {"id": "gauge", "nodes": nodes, "parts": 50, "range": 3, "cycle": 33, "type": 3}
    gauge_top = KEY_TOP + KEY_H + 20
    sk.black(fl - 8, gauge_top - 6, fw + 16, GAUGE_TILE[1] + 12, 220)
    sk.place("gauge", fl, gauge_top, gauge_w, GAUGE_TILE[1])
    nums = digits_set(sk, "pn", "digits-m.png", (24, 34))
    sk.text("pc", 22, const="%")
    sk.place(nums(107, 3, 0), fl + gauge_w + 14, gauge_top - 4, 24, 34, WHITE)
    sk.label("pc", fl + gauge_w + 14 + 3 * 24, gauge_top + 4, 30, 24, DIM)

    # Song progress (type 6): a vertical track beside the field
    sk.box(fr + 18, 0, 4, JUDGE_LINE, EDGE, 120)
    sk.slider("progress", "ui.png", UI["mark"], 2, JUDGE_LINE - 16, 6)
    sk.place("progress", fr + 12, 0, 16, 16)

    # Judgement and combo
    cx = (fl + fr) / 2
    judge_top = 560
    images, numbers = [], []
    for i in range(6):
        ident = sk.image(f"j{i}", "judge.png", (0, i * JUDGE_H, JUDGE_W, JUDGE_H))
        images.append({"id": ident, "dst": [{"time": 0, **top(cx - JUDGE_W / 2, judge_top, JUDGE_W, JUDGE_H), "a": 255},
                                            {"time": 600, "a": 255}, {"time": 760, "a": 0}]})
        if i < 3:
            digit = f"jn{i}"
            sk.value(digit, "digits-l.png", (44, 64), digit=4, align=0, ref=104)
            rel = JUDGE_H + 4  # below the label, relative to its bottom-left corner
            numbers.append({"id": digit, "dst": [{"time": 0, "x": JUDGE_W / 2, "y": -rel - 64 + JUDGE_H, "w": 44, "h": 64, "a": 255},
                                                 {"time": 600, "a": 255}, {"time": 760, "a": 0}]})
    sk.d["judge"] = [{"id": "judge", "index": 0, "images": images, "numbers": numbers}]
    sk.d["destination"].append({"id": "judge"})

    # Right-hand information
    left, width = px, pw
    t0 = by + bga_h + 30
    sk.black(left - 6, t0 - 8, width + 12, 1040 - t0 + 8, 150)
    sk.text("title", 40, ref=12)
    sk.text("artist", 28, ref=14)
    sk.label("title", left + 16, t0, width - 32, 46, TEXT)
    sk.label("artist", left + 16, t0 + 54, width - 32, 32, DIM)
    col = (width - 32) // 3
    ya = t0 + 112
    xs = [left + 16 + i * col for i in range(3)]
    small = digits_set(sk, "sn", "digits-s.png", (16, 24))
    sk.text("l-score", 20, const="EX SCORE")
    sk.label("l-score", xs[0], ya, col - 10, 22, DIM)
    sk.place(nums(101, 6, 0), xs[0], ya + 26, 24, 34, WHITE)
    sk.text("l-combo", 20, const="MAX COMBO")
    sk.label("l-combo", xs[0], ya + 80, col - 10, 22, DIM)
    sk.place(nums(75, 5, 0), xs[0], ya + 106, 24, 34, WHITE)
    # judge counts
    for i, (name, color, ref) in enumerate(zip(JUDGE_NAMES[:5], JUDGE_COLORS[:5], (110, 111, 112, 113, 114))):
        row = ya + i * 36
        sk.text(f"l-j{i}", 22, const=name)
        sk.label(f"l-j{i}", xs[1], row + 4, 110, 24, color)
        sk.place(small(ref, 5, 0), xs[1] + 120, row + 3, 16, 24, TEXT)
    # tempo
    sk.text("l-bpm", 20, const="BPM")
    sk.label("l-bpm", xs[2], ya, col - 10, 22, DIM)
    sk.place(small(160, 3, 0), xs[2], ya + 26, 16, 24, WHITE)
    sk.text("l-hs", 20, const="HI-SPEED")
    sk.label("l-hs", xs[2], ya + 62, col - 10, 22, DIM)
    sk.place(small(310, 1, 0), xs[2], ya + 88, 16, 24, WHITE)
    sk.box(xs[2] + 20, ya + 108, 4, 4, WHITE, 255)
    sk.place(small(311, 2, 1, zeropadding=1), xs[2] + 28, ya + 88, 16, 24, WHITE)
    sk.text("l-time", 20, const="REMAIN")
    sk.label("l-time", xs[2], ya + 124, col - 10, 22, DIM)
    sk.place(small(163, 2, 0, zeropadding=1), xs[2], ya + 148, 16, 24, WHITE)
    sk.text("colon", 24, const=":")
    sk.label("colon", xs[2] + 34, ya + 146, 12, 26, WHITE)
    sk.place(small(164, 2, 0, zeropadding=1), xs[2] + 46, ya + 148, 16, 24, WHITE)

    # The accuracy limit, while it can restart this play. Under the scene fades like the rest of the panel.
    with sk.soluthm(after="artist"):
        sk.text("sm-limit-head", 20, const="ACCURACY LIMIT")
        sk.text("sm-limit", 22, ref="play.accuracyLimitText")
        shown = {"op": ["play.accuracyLimitActive"]}
        sk.label("sm-limit-head", xs[0], ya + 198, 180, 24, DIM, **shown)
        sk.label("sm-limit", xs[0] + 190, ya + 196, 300, 28, YELLOW, **shown)

    # Scene fades: fade in at the start, clear fade (timer 2) and fail shutter (timer 3)
    fade_in(sk, 350)
    sk.black(0, 0, W, H, 0, timer=2, frames=[{"time": 700, "a": 255}])
    sk.black(0, 0, W, H, 0, timer=3, frames=[{"time": 700, "a": 255}])
    sk.save(f"play{('7', '5', '14', '10', '9')[mode]}.json")


# ------------------------------------------------------------------ select
def build_select():
    sk = Skin(5, "Soluthm Default Select")
    background(sk)
    # left column
    sk.text("folder", 30, ref=1000)
    sk.label("folder", 60, 70, 680, 36, DIM)
    sk.black(60, 118, 680, 44, 200)
    sk.box(60, 160, 680, 2, EDGE, 255)
    sk.text("search", 28, ref=30)
    sk.label("search", 72, 124, 660, 32, TEXT)
    sk.black(52, 178, 656, 496, 230)
    sk.place(-100, 60, 186, 640, 480)
    sk.text("t-title", 40, ref=10)
    sk.text("t-artist", 30, ref=14)
    sk.label("t-title", 60, 688, 680, 46, TEXT)
    sk.label("t-artist", 60, 738, 680, 34, DIM)
    nums = digits_set(sk, "sn", "digits-s.png", (16, 24))
    info = [("BPM", None), ("NOTES", 106), ("EX SCORE", 71), ("SPEED", None)]
    for i, (label, ref) in enumerate(info):
        x = 60 + (i % 2) * 340
        y = 820 + (i // 2) * 40
        sk.text(f"l-info{i}", 20, const=label)
        sk.label(f"l-info{i}", x, y + 2, 120, 24, DIM)
        if label == "BPM":
            sk.place(nums(91, 3, 0), x + 130, y, 16, 24, WHITE)
            sk.box(x + 186, y + 11, 8, 3, DIM, 255)
            sk.place(nums(90, 3, 0), x + 202, y, 16, 24, WHITE)
        elif label == "SPEED":
            sk.place(nums(310, 1, 0), x + 130, y, 16, 24, WHITE)
            sk.box(x + 150, y + 20, 3, 3, DIM, 255)
            sk.place(nums(311, 2, 1, zeropadding=1), x + 158, y, 16, 24, WHITE)
        else:
            sk.place(nums(ref, 5 if ref != 106 else 5, 0), x + 130, y, 16, 24, WHITE)
    sk.d["judgegraph"] = [{"id": "notes-graph", "type": 0}]
    sk.black(60, 990, 680, 42, 200)
    sk.place("notes-graph", 60, 990, 680, 42)
    replay_strip(sk)

    # song list
    slots, step, first = 11, 78, 96
    names = []
    for frame in range(6):
        names.append(sk.image(f"bar{frame}", "bars.png", (0, frame * BAR_H, BAR_W, BAR_H)))
    sk.imageset("bar", -1, names)
    listoff, liston = [], []
    center = 5
    for s in range(slots):
        t = first + s * step
        shift = 0 if s != center else -36
        grow = 0 if s != center else 36
        frame = {"x": 790 + shift, "y": H - t - BAR_H, "w": BAR_W + grow, "h": BAR_H}
        entry = {"id": "bar", "dst": [frame]}
        listoff.append(entry)
        liston.append(entry)
    # bar parts, relative to the bar's bottom-left corner
    sk.text("bar-song", 30)
    sk.text("bar-folder", 30)
    texts = [{"id": "bar-song", "dst": [{"x": 40, "y": 17, "w": 840, "h": 34, "r": 238, "g": 242, "b": 255}]},
             {"id": "bar-folder", "dst": [{"x": 40, "y": 17, "w": 840, "h": 34, "r": 238, "g": 242, "b": 255}]}]
    lamps = [{"dst": [{"x": 0, "y": 0, "w": 0, "h": 0}]}]
    for i in range(1, 11):
        color = LAMP_COLORS[i]
        lamps.append({"id": -111, "dst": [{"x": 0, "y": 0, "w": 14, "h": BAR_H, "r": color[0], "g": color[1], "b": color[2], "a": 255}]})
    levels = []
    for i in range(7):
        ident = sk.value(f"bar-lv{i}", "digits-s.png", (16, 24), digit=2, align=0)
        color = LEVEL_COLORS[i]
        levels.append({"id": ident, "dst": [{"x": BAR_W - 70, "y": 23, "w": 16, "h": 24, "r": color[0], "g": color[1], "b": color[2]}]})
    sk.d["songlist"] = {"id": "songlist", "center": center, "clickable": list(range(slots)),
                        "listoff": listoff, "liston": liston, "text": texts, "lamp": lamps, "level": levels}
    ct = first + center * step
    sk.box(752, ct - 5, BAR_W + 36 + 4, BAR_H + 10, ACCENT, 255)
    sk.d["destination"].append({"id": "songlist"})
    # scroll bar (type 1)
    sk.box(1894, first, 6, step * slots - 8, EDGE, 140)
    sk.slider("list-slider", "ui.png", UI["handle"], 2, step * slots - 8 - 40, 1)
    sk.place("list-slider", 1889, first, 16, 40)

    # state buttons (top row) and actions (bottom row)
    refs = {"mode": 11, "diff": 10, "sort": 12, "gauge": 40, "random": 42}
    for i, key in enumerate(("mode", "diff", "sort", "gauge", "random")):
        cells = []
        for index in range(len(STATE_BUTTONS[key][1])):
            cells.append(sk.image(f"st-{key}-{index}", "buttons.png", BUTTONS[("state", key, index)]))
        sk.imageset(f"set-{key}", refs[key], cells, act=refs[key], click=2)
        sk.place(f"set-{key}", 780 + i * 220, 28, PILL_W, PILL_H)
    acts = {"PLAY": 15, "AUTO PLAY": 16, "PRACTICE": 315, "KEY CONFIG": 13, "SKIN": 14, "IR": 210}
    for i, name in enumerate(ACTION_BUTTONS):
        ident = sk.image(f"act-{i}", "buttons.png", BUTTONS[("action", name)], act=acts[name], click=1)
        sk.place(ident, 780 + i * 184, 988, PILL_W - 38, PILL_H + 8)
    option_panels(sk)
    sk.save("select.json")


def option_panels(sk: Skin):
    """The windows START, SELECT and START+SELECT (the 5 key) open over the artwork, and the buttons that open them.
    Each element shows on op 20+n (panel n is open) and fades in on timer 20+n, which the host restarts on open."""
    def win(n, fn, *args, target=255, **kw):
        ops = kw.pop("op", []) + [20 + n]
        fn(*args, a=0, frames=[{"time": 120, "a": target}], op=ops, timer=20 + n, **kw)

    for n, name in ((1, PANELS[1][2]), (2, PANELS[2][2]), (3, "SUB")):
        x = 292 + (n - 1) * 144
        sk.image(f"pn-{n}", "buttons.png", BUTTONS[("panelbtn", n, 0)], act=n)
        sk.place(f"pn-{n}", x, 28, *PANEL_BTN)
        sk.image(f"pn-{n}-on", "buttons.png", BUTTONS[("panelbtn", n, 1)], act=n)
        sk.place(f"pn-{n}-on", x, 28, *PANEL_BTN, op=[20 + n])

    def frame(n, title, key):
        # Fills the whole screen. The first element is a button too: a click on the empty part closes the window,
        # so it cannot reach the song list underneath.
        sk.image(f"pbg{n}", "bg.png", act=n)
        win(n, sk.place, f"pbg{n}", 0, 0, W, H)
        sk.text(f"pt{n}", 64, const=title)
        win(n, sk.label, f"pt{n}", 200, 48, 900, 80, ACCENT)
        win(n, sk.box, 200, 140, 1520, 2, EDGE)
        sk.image(f"pc{n}", "options.png", OPTIONS["close"], act=n)
        win(n, sk.place, f"pc{n}", 720, 900, OPT_W, OPT_H)

    def cell(index):
        return 200 + (index % 3) * 520, 190 + (index // 3) * 86

    # One imageset per option, placed in every window that lists it.
    for n, panel in PANELS.items():
        for name, label, ref, values in panel[3]:
            cells = [sk.image(f"o-{name}-{v}", "options.png", OPTIONS[("opt", name, v)]) for v in range(len(values))]
            sk.imageset(f"o-{name}", ref, cells, act=ref)
    sk.image("o-judge", "options.png", OPTIONS["judge"], act=74)
    signed = sk.value("o-judge-ms", "digits-sg.png", (24, 34), ref=12, digit=3, align=0, cells=24)

    for n, (title, key, _name, items) in PANELS.items():
        frame(n, title, key)
        for index, (name, *_rest) in enumerate(items):
            win(n, sk.place, f"o-{name}", *cell(index), OPT_W, OPT_H)
    title, key, _name = PANEL3
    frame(3, title, key)
    names = [item[0] for n in (1, 2) for item in PANELS[n][3]]
    for index, name in enumerate(names):
        win(3, sk.place, f"o-{name}", *cell(index), OPT_W, OPT_H)
    x, t = cell(len(names))
    win(3, sk.place, "o-judge", x, t, OPT_W, OPT_H)
    win(3, sk.place, signed, x + OPT_W - 24 - 4 * 24, t + (OPT_H - 34) // 2, 24, 34, WHITE)

    # Accuracy limit (this player only): the next free cell of the GAUGE ASSIST and SUB OPTION windows.
    # A pill that cycles the setting, with the current one written on its right.
    with sk.soluthm():
        sk.image("sm-limit", "options.png", OPTIONS["limit"], act="accuracyLimit")
        sk.text("sm-limit-value", 30, ref="select.accuracyLimitText", align=2)
        for n, index in ((2, len(PANELS[2][3])), (3, len(names) + 1)):
            x, t = cell(index)
            win(n, sk.place, "sm-limit", x, t, OPT_W, OPT_H)
            win(n, sk.label, "sm-limit-value", x + 220, t + 14, OPT_W - 244, 36, WHITE)


def replay_strip(sk: Skin):
    """The four replay slots, always shown under the song information. A slot with nothing saved is dimmed;
    the one the host would watch next is lit."""
    for index, (label, button, empty, saved, chosen) in enumerate(REPLAYS):
        x = 60 + index * (REPLAY_W + 8)
        sk.image(f"rp-{index}", "buttons.png", BUTTONS[("replay", index, 1)], act=button)
        sk.place(f"rp-{index}", x, 948, REPLAY_W, REPLAY_H, op=[saved])
        sk.image(f"rp-{index}-on", "buttons.png", BUTTONS[("replay", index, 2)], act=button)
        sk.place(f"rp-{index}-on", x, 948, REPLAY_W, REPLAY_H, op=[saved, chosen])
        sk.image(f"rp-{index}-off", "buttons.png", BUTTONS[("replay", index, 0)])
        sk.place(f"rp-{index}-off", x, 948, REPLAY_W, REPLAY_H, op=[empty])


# ------------------------------------------------------------------ decide
def build_decide():
    sk = Skin(6, "Soluthm Default Decide", scene=3000, input=500, fadeout=600)
    background(sk)
    sk.place(-100, 640, 150, 640, 480)
    sk.text("title", 54, ref=12, align=1)
    sk.label("title", 160, 716, 1600, 64, TEXT)
    fade_in(sk, 400)
    sk.black(0, 0, W, H, 0, timer=2, frames=[{"time": 600, "a": 255}])
    sk.save("decide.json")


# ------------------------------------------------------------------ result
RANKS = ["AAA", "AA", "A", "B", "C", "D", "E", "F"]
RANK_COLORS = [(255, 235, 140), (255, 214, 80), (255, 184, 80), (150, 214, 255), (150, 255, 170), (200, 200, 210), (180, 180, 190), (255, 110, 110)]


def build_result(course: bool):
    sk = Skin(15 if course else 7, "Soluthm Default Course Result" if course else "Soluthm Default Result", fadeout=500)
    background(sk)
    sk.text("head", 56, const="COURSE RESULT" if course else "RESULT")
    sk.label("head", 60, 24, 900, 70, ACCENT)
    sk.text("title", 44, ref=10 if course else 12)
    sk.label("title", 60, 104, 1200, 54, TEXT)
    if not course:
        sk.text("artist", 30, ref=14)
        sk.label("artist", 60, 162, 1200, 38, DIM)
    # rank and clear
    sk.black(52, 220, 440, 380, 215)
    for i, (rank, color) in enumerate(zip(RANKS, RANK_COLORS)):
        sk.text(f"rank{i}", 240, const=rank, align=1)
        sk.label(f"rank{i}", 52, 232, 440, 280, color, op=[300 + i])
    sk.text("clear", 54, const="CLEAR", align=1)
    sk.text("failed", 54, const="FAILED", align=1)
    sk.label("clear", 52, 524, 440, 66, GREEN, op=[90])
    sk.label("failed", 52, 524, 440, 66, RED, op=[91])
    # scores
    nums = digits_set(sk, "rn", "digits-m.png", (24, 34))
    big = digits_set(sk, "rb", "digits-l.png", (44, 64))
    sk.black(512, 220, 520, 380, 215)
    sk.text("l-ex", 24, const="EX SCORE")
    sk.label("l-ex", 540, 236, 300, 28, DIM)
    sk.place(big(71, 6, 0), 540, 266, 44, 64, WHITE)
    rows = [("RATE", None), ("MAX COMBO", 75), ("MISS COUNT", 76), ("TOTAL NOTES", 106), ("BEST EX", 150)]
    for i, (label, ref) in enumerate(rows):
        y = 356 + i * 44
        sk.text(f"l-r{i}", 22, const=label)
        sk.label(f"l-r{i}", 540, y + 4, 200, 26, DIM)
        if ref is None:
            sk.place(nums(102, 3, 0), 760, y, 24, 34, TEXT)
            sk.box(838, y + 28, 5, 5, DIM, 255)
            sk.place(nums(103, 2, 1, zeropadding=1), 850, y, 24, 34, TEXT)
        else:
            sk.place(nums(ref, 6, 0), 760, y, 24, 34, TEXT)
    # judges
    sk.black(1052, 220, 808, 380, 215)
    for i, (name, color, ref) in enumerate(zip(JUDGE_NAMES[:5], JUDGE_COLORS[:5], (110, 111, 112, 113, 114))):
        y = 244 + i * 68
        sk.text(f"l-j{i}", 36, const=name)
        sk.label(f"l-j{i}", 1090, y + 6, 360, 44, color)
        sk.place(big(ref, 5, 0), 1500, y - 4, 44, 64, TEXT)
    if not course:
        sk.black(52, 620, 980, 420, 215)
        sk.d["gaugegraph"] = [{"id": "gauge-graph", "delay": 600}]
        sk.place("gauge-graph", 72, 640, 940, 380)
        sk.black(1052, 620, 808, 420, 215)
        sk.d["judgegraph"] = [{"id": "judge-graph", "type": 1}]
        sk.place("judge-graph", 1072, 640, 768, 380)
    else:
        sk.black(52, 620, 1808, 420, 215)
        sk.text("course-note", 28, const="COURSE TOTAL", align=1)
        sk.label("course-note", 52, 800, 1808, 40, DIM)
    fade_in(sk, 350)
    sk.black(0, 0, W, H, 0, timer=2, frames=[{"time": 500, "a": 255}])
    sk.save("courseresult.json" if course else "result.json")


# ------------------------------------------------------------------ skin select
def build_skin_select():
    sk = Skin(9, "Soluthm Default Skin Select")
    background(sk)
    sk.text("head", 56, const="SKIN SELECT")
    sk.label("head", 60, 24, 900, 70, ACCENT)
    for i, (ref, label) in enumerate(TABS):
        off = sk.image(f"tab{ref}-0", "buttons.png", BUTTONS[("tab", ref, 0)])
        on = sk.image(f"tab{ref}-1", "buttons.png", BUTTONS[("tab", ref, 1)])
        sk.imageset(f"tab{ref}", ref, [off, on], act=ref)
        sk.place(f"tab{ref}", 60, 120 + i * 56, 300, 44)
    sk.black(680, 120, 1140, 120, 215)
    sk.text("skin-name", 48, ref=50, align=1)
    sk.label("skin-name", 700, 142, 1100, 64, TEXT)
    sk.image("skin-change", "ui.png", UI["option"], act=190, click=2)
    sk.place("skin-change", 680, 250, 640, 60)
    sk.text("skin-hint", 22, const="Click left / right half to change the skin", align=0)
    sk.label("skin-hint", 1340, 266, 480, 28, DIM)
    for i in range(6):
        y = 340 + i * 96
        sk.black(680, y, 1140, 76, 200)
        sk.text(f"opt-name{i}", 28, ref=100 + i)
        sk.text(f"opt-value{i}", 28, ref=110 + i, align=1)
        sk.label(f"opt-name{i}", 700, y + 20, 440, 36, DIM)
        sk.image(f"opt-pill{i}", "ui.png", UI["option"], act=220 + i, click=2)
        sk.place(f"opt-pill{i}", 1160, y + 8, 640, 60)
        sk.label(f"opt-value{i}", 1190, y + 20, 580, 36, WHITE)
    sk.box(1886, 340, 6, 570, EDGE, 140)
    sk.slider("opt-slider", "ui.png", UI["handle"], 2, 570 - 40, 7)
    sk.place("opt-slider", 1881, 340, 16, 40)
    sk.text("exit", 22, const="ESC: back    F12: Soluthm skin select")
    sk.label("exit", 60, 1030, 900, 28, DIM)
    sk.save("skinselect.json")


def main():
    if OUT.exists():
        shutil.rmtree(OUT)
    IMG.mkdir(parents=True)
    make_background()
    make_digits("digits-s.png", 16, 24)
    make_digits("digits-m.png", 24, 34)
    make_digits("digits-l.png", 44, 64)
    make_signed_digits("digits-sg.png", 24, 34)
    make_notes()
    make_judge()
    make_gauge()
    make_bars()
    make_glow()
    make_beam()
    make_buttons()
    make_options()
    make_ui()
    for mode in range(5):
        build_play(mode)
    build_select()
    build_decide()
    build_result(False)
    build_result(True)
    build_skin_select()
    print(f"wrote {len(list(OUT.glob('*.json')))} skins and {len(list(IMG.glob('*.png')))} pictures to {OUT}")


if __name__ == "__main__":
    main()
