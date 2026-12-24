"""Generates "Soluthm Meridian", an arcade-style beatoraja JSON skin (1920x1080).

The UI graphics are drawn here; the baked Latin labels use the bundled Oxanium and Michroma fonts (OFL).
The background photos are supplied in Assets/Skins/Meridian/img/. Run from the repository root:

    python -I tools/GenerateMeridianSkin.py

It regenerates select.json, play7.json, decide.json, result.json and their generated images.

Beyond plain beatoraja the skin uses
  - BMZ extensions (docs/BMZ-Skin-Extensions.md): arrange 344/345, key filter 19250, today's statistics
    1930-1943 / 1950-1952 with the reset action -10100, FLOATING 1901/1902, key mode options, FORCE LN 19168, `panel`;
  - the `soluthm` block (docs/SoluthmSkinExtension-v1-draft.md): song memo and accuracy limit.
beatoraja coordinates have a bottom-left origin; the layout here is top-left and place() converts it.
"""
from __future__ import annotations

import contextlib
import json
import math
import pathlib

from PIL import Image, ImageChops, ImageDraw, ImageFont

ROOT = pathlib.Path(__file__).resolve().parents[1]
FONTS = ROOT / "Assets" / "Fonts"
OUT = ROOT / "Assets" / "Skins" / "Meridian"
IMG = OUT / "img"
W, H = 1920, 1080

INK = (0, 0, 0)
PLATE = (20, 20, 20)
EDGE = (68, 68, 68)
TEXT = (240, 240, 240)
DIM = (176, 176, 176)
FAINT = (130, 130, 130)
WHITE = (255, 255, 255)
RED, GREEN, BLUE = (204, 66, 66), (85, 169, 90), (85, 135, 209)
YELLOW, PURPLE = (217, 169, 49), (155, 110, 180)
DIFFICULTY = [DIM, GREEN, BLUE, YELLOW, RED, PURPLE, DIM]
LAMPS = [("NO PLAY", FAINT), ("FAILED", (141, 54, 54)), ("ASSIST EASY", PURPLE),
         ("LIGHT ASSIST", (183, 148, 199)), ("EASY", GREEN), ("NORMAL", BLUE),
         ("HARD", RED), ("EX HARD", YELLOW), ("FULL COMBO", (77, 169, 185)),
         ("PERFECT", (207, 144, 170)), ("MAX", WHITE)]
BLINKING_LAMPS = {"FULL COMBO", "PERFECT", "MAX"}
RANKS = [("AAA", WHITE), ("AA", TEXT), ("A", TEXT), ("B", DIM), ("C", DIM), ("D", DIM), ("E", FAINT), ("F", FAINT)]
JUDGES = [("PGREAT", TEXT), ("GREAT", YELLOW), ("GOOD", GREEN), ("BAD", PURPLE), ("POOR", RED)]

ARRANGE = ["OFF", "MIRROR", "RANDOM", "R-RANDOM", "S-RANDOM", "SPIRAL", "H-RANDOM", "ALL-SCR", "RANDOM-EX", "S-RANDOM-EX"]
ON_OFF = ["OFF", "ON"]
# name: (label, ref, act, values). The order of the values is the host's (Lr2SelectHost.inl, captureBeatorajaSelectOptions).
# BMZ reads the arrange option as 344/345, but the button that changes it is beatoraja's 42/43.
OPTIONS = {
    "arr1": ("ARRANGE 1P", 344, 42, ARRANGE),
    "arr2": ("ARRANGE 2P", 345, 43, ARRANGE),
    "gauge": ("GAUGE", 40, 40, ["ASSIST EASY", "EASY", "NORMAL", "HARD", "EX HARD", "HAZARD"]),
    "dp": ("DP OPTION", 54, 54, ["OFF", "FLIP", "BATTLE", "L-ASSIST"]),
    "hsfix": ("HS FIX", 55, 55, ["OFF", "START", "MAX", "MAIN", "MIN", "CONSTANT"]),
    "bga": ("BGA", 72, 72, ["ON", "AUTOPLAY", "OFF"]),
    "cover": ("LANE COVER", 330, 330, ON_OFF),
    "lift": ("LIFT", 331, 331, ON_OFF),
    "hidden": ("HIDDEN", 332, 332, ON_OFF),
    "expand": ("EXPAND JUDGE", 301, 301, ON_OFF),
    "regul": ("CONSTANT SPEED", 302, 302, ON_OFF),
    "area": ("JUDGE AREA", 303, 303, ON_OFF),
    "legacy": ("LEGACY NOTE", 304, 304, ON_OFF),
    "mark": ("MARK NOTE", 305, 305, ON_OFF),
    "guide": ("BPM GUIDE", 306, 306, ON_OFF),
    "nomine": ("NO MINE", 307, 307, ON_OFF),
    "exnote": ("EX NOTE", 350, 350, ["OFF", "ADD LV.1", "ADD LV.2", "ADD LV.3"]),
    "exln": ("EX LONG NOTE", 353, 353, ["OFF", "REMOVE LN", "ADD LN", "ADD CN", "ADD HCN", "ADD ALL"]),
    "shift": ("GAUGE SHIFT", 78, 78, ["OFF", "CONTINUE", "TO GROOVE", "BEST CLEAR", "SELECT UNDER"]),
    "floor": ("SHIFT FLOOR", 341, 341, ["ASSIST EASY", "EASY", "NORMAL"]),
    "autojudge": ("AUTO JUDGE", 75, 75, ON_OFF),
    "ln": ("LN MODE", 308, 308, ["LN", "CN", "HCN"]),
    "key": ("KEYS", 19250, 11, ["ALL", "5K", "7K", "10K", "14K", "9K", "24K", "", "", "", "4K", "6K", "8K"]),
    "diff": ("LEVEL", 10, 10, ["ALL", "BEGINNER", "NORMAL", "HYPER", "ANOTHER", "INSANE"]),
    "sort": ("SORT", 12, 12, ["TITLE", "ARTIST", "BPM", "LENGTH", "LEVEL", "LAMP", "SCORE", "MISS"]),
}
LIMIT = ["OFF", "PGREAT", "GREAT", "GOOD", "BAD"]  # src/AccuracyLimit.h: restart on a judgement below this
# Two rows above the controller and one below. The digits are the host's shortcuts while the panel key is held.
WINDOWS = {
    1: ("PLAY OPTION", "START", ((("arr1", ""), ("arr2", ""), ("dp", "")),
                                 (("gauge", ""), ("hsfix", ""), ("bga", "")),
                                 (("cover", ""), ("lift", ""), ("hidden", ""), ("target", "")))),
    2: ("ASSIST OPTION", "SELECT", ((("exnote", ""), ("exln", ""), ("limit", "")),
                                    (("regul", "2"), ("legacy", "4"), ("guide", "6")),
                                    (("expand", "1"), ("area", "3"), ("mark", "5"), ("nomine", "7")))),
    3: ("DETAIL OPTION", "START + SELECT", ((("floor", ""), ("ln", ""), ("limit", "")),
                                            (("bga", "1"), ("shift", "2"), ("autojudge", "3")),
                                            (("green", "4 / 6"), ("timing", "5 / 7")))),
}


def font(size: int, face="Oxanium-Bold") -> ImageFont.FreeTypeFont:
    return ImageFont.truetype(str(FONTS / f"{face}.ttf"), size)


def mix(a, b, t):
    return tuple(int(round(p + (q - p) * t)) for p, q in zip(a, b))


# ------------------------------------------------------------------ pictures
def cut(w, h, c, x=0, y=0):
    """A plate with its top-left and bottom-right corners cut off."""
    return [(x + c, y), (x + w - 1, y), (x + w - 1, y + h - 1 - c), (x + w - 1 - c, y + h - 1), (x, y + h - 1), (x, y + c)]


def plate(w, h, top, bottom, edge, corner=8, alpha=255, scale=3, *, gradient_start=0):
    shade = Image.new("RGBA", (1, h))
    for y in range(h):
        progress = max(0, y - gradient_start) / max(1, h - 1 - gradient_start)
        shade.putpixel((0, y), mix(top, bottom, progress) + (alpha,))
    body = shade.resize((w, h))
    mask = Image.new("L", (w * scale, h * scale), 0)
    points = [(x * scale, y * scale) for x, y in cut(w, h, corner)]
    ImageDraw.Draw(mask).polygon(points, fill=255)
    body.putalpha(ImageChops.multiply(body.getchannel("A"), mask.resize((w, h), Image.LANCZOS)))
    line = Image.new("RGBA", (w * scale, h * scale), edge + (0,))
    ImageDraw.Draw(line).line(points + points[:2], fill=edge + (255,), width=scale + 1, joint="curve")
    return Image.alpha_composite(body, line.resize((w, h), Image.LANCZOS))


def make_background():
    """Draw the fixed panels on a transparent layer above the photo."""
    img = Image.new("RGBA", (W, H))
    for x, y, w, h in ((40, 84, 800, 148), (40, 244, 800, 300), (40, 556, 800, 196), (40, 868, 800, 104)):
        img.alpha_composite(plate(w, h, mix(PLATE, WHITE, 0.03), PLATE, EDGE, 14, 244), (x, y))
    d = ImageDraw.Draw(img)
    d.rectangle([0, 0, W, 67], fill=INK + (255,))
    d.line([0, 68, W, 68], fill=EDGE + (255,))
    d.rectangle([52, 256, 419, 531], fill=INK + (255,))
    d.rectangle([916, 78, 1237, 119], fill=INK + (240,))
    img.save(IMG / "bg.png", optimize=True)


class Atlas:
    """Shelf-packs every small picture into one sheet."""

    def __init__(self, width=1600):
        self.width, self.items, self.boxes = width, [], {}
        self.x = self.y = self.row = 0

    def add(self, key, image):
        if key in self.boxes:
            return self.boxes[key]
        w, h = image.size
        if self.x + w > self.width:
            self.x, self.y, self.row = 0, self.y + self.row + 2, 0
        self.boxes[key] = (self.x, self.y, w, h)
        self.items.append((self.x, self.y, image))
        self.x += w + 2
        self.row = max(self.row, h)
        return self.boxes[key]

    def save(self, path):
        sheet = Image.new("RGBA", (self.width, self.y + self.row), (0, 0, 0, 0))
        for x, y, image in self.items:
            sheet.paste(image, (x, y))
        sheet.save(path, optimize=True)


def words(text, size, color=WHITE, box=None, align="l", face="Oxanium-Bold"):
    """Baked Latin text. Without a box the picture is as wide as the text."""
    f = font(size, face)
    w, h = box or (int(f.getlength(text)) + 4, int(size * 1.3))
    while f.getlength(text) > w - 2 and size > 8:
        size -= 1
        f = font(size, face)
    img = Image.new("RGBA", (w, h), color + (0,))
    x = {"l": 1, "c": w / 2, "r": w - 1}[align]
    ImageDraw.Draw(img).text((x, h / 2), text, font=f, fill=color + (255,), anchor={"l": "lm", "c": "mm", "r": "rm"}[align])
    return img


def digit_strip(cw, ch, cells):
    """One row of digit cells. 10 plain, 12 with a blank and a decimal point, 24 signed (positive set, then negative)."""
    strip = Image.new("RGBA", (cw * cells, ch), WHITE + (0,))
    d, f = ImageDraw.Draw(strip), font(int(ch * 0.92))

    def glyph(cell, text):
        d.text((cell * cw + cw / 2, ch / 2), text, font=f, fill=WHITE + (255,), anchor="mm")

    for group in range(cells // 24 + 1):
        for i in range(10):
            glyph(group * 12 + i, str(i))
    if cells == 12:
        glyph(11, ".")
    if cells == 24:
        glyph(11, "+")
        glyph(23, "-")
    return strip


# ------------------------------------------------------------------ skin builder
class Skin:
    LISTS = ("image", "imageset", "value", "text", "destination")

    def __init__(self, kind, name):
        self.d = {"type": kind, "name": name, "author": "Soluthm", "w": W, "h": H, "input": 200, "fadeout": 300,
                  "source": [{"id": 0, "path": "img/bg.png"}, {"id": 1, "path": "img/parts.png"},
                             {"id": 2, "path": "img/nyc.jpg"}],
                  "image": [], "imageset": [], "value": [], "text": [], "slider": [], "graph": [], "panel": [],
                  "destination": [], "soluthm": {"version": 1, **{key: [] for key in self.LISTS}}}
        self.out, self.after = self.d, None
        self.atlas = Atlas()
        self.known = set()
        self.count = 0

    @contextlib.contextmanager
    def soluthm(self, after=None):
        """What is defined and placed inside goes to the "soluthm" block, drawn just above the root id `after`.
        Everything on the main screen needs one: without it the element covers the option windows."""
        self.out, self.after = self.d["soluthm"], after
        try:
            yield
        finally:
            self.out, self.after = self.d, None

    def unique(self, prefix):
        self.count += 1
        return f"{prefix}-{self.count}"

    def define(self, kind, ident, **fields):
        if ident in self.known:
            raise ValueError(f"duplicate id {ident}")
        self.known.add(ident)
        self.out[kind].append({"id": ident, **fields})
        return ident

    def picture(self, ident, box, **extra):
        x, y, w, h = box
        return self.define("image", ident, src=1, x=x, y=y, w=w, h=h, **extra)

    def panel(self, ident, color, **extra):
        """BMZ `panel`: a flat colour, RRGGBB or RRGGBBAA."""
        self.known.add(ident)
        self.d["panel"].append({"id": ident, "color": color, **extra})
        return ident

    def place(self, ident, x, t, w, h, color=None, a=255, frames=None, **extra):
        frame = {"x": x, "y": H - t - h, "w": w, "h": h, "a": a}
        if color:
            frame.update(r=color[0], g=color[1], b=color[2])
        if frames:
            extra.setdefault("loop", max(f["time"] for f in frames))  # hold the last key; beatoraja's default restarts
        if self.after:
            extra["after"] = self.after
        self.out["destination"].append({"id": ident, "dst": [{"time": 0, **frame}] + (frames or []), **extra})

    def fill(self, x, t, w, h, color, a=255, **extra):
        self.place(-111, x, t, w, h, color, a, **extra)

    def words(self, text, x, t, size, color=DIM, align="l", face="Oxanium-Bold", **extra):
        """A baked label whose top is at t. x is its left edge, centre or right edge by align."""
        box = self.atlas.add(("words", text, size, face), words(text, size, face=face))
        ident = f"w-{text}-{size}"
        if self.out is self.d:
            if ident not in self.known:
                self.picture(ident, box)
        else:
            ident = self.picture(self.unique("sw"), box)
        self.place(ident, x - {"l": 0, "c": box[2] / 2, "r": box[2]}[align], t, box[2], box[3], color, **extra)

    def number(self, ref, x, t, cell, digit, color=TEXT, align=0, cells=10, extra_def=None, **extra):
        """align 0 right, 1 left. x is the left edge of the digit field."""
        w, h = cell
        box = self.atlas.add(("digits", cell, cells), digit_strip(w, h, cells))
        fields = {"src": 1, "x": box[0], "y": box[1], "w": box[2], "h": box[3], "divx": cells, "digit": digit, "align": align, "ref": ref}
        ident = self.define("value", self.unique("n"), **{**fields, **(extra_def or {})})
        self.place(ident, x, t, w, h, color, **extra)

    def text(self, x, t, w, h, color=TEXT, ref=None, align=0, **extra):
        """System-font text, for anything that can be Korean or Japanese."""
        ident = self.define("text", self.unique("t"), size=h, align=align, overflow=2, ref=ref)
        self.place(ident, x + {0: 0, 1: w / 2, 2: w}[align], t, w, h, color, **extra)

    def values(self, name, size, box, align="r"):
        """The image set showing an option's current value."""
        ident = f"v-{name}-{box[0]}"
        if ident in self.known:
            return ident
        if name == "limit":
            labels, ref = LIMIT, "select.accuracyLimit"
        else:
            _label, ref, _act, labels = OPTIONS[name]
        cells = []
        for i, label in enumerate(labels):
            part = self.atlas.add(("value", label, size, box, align), words(label, size, box=box, align=align))
            cells.append(self.picture(f"{ident}-{i}", part))
        return self.define("imageset", ident, ref=ref, images=cells)

    def save(self, path, atlas_name="parts.png"):
        self.atlas.save(IMG / atlas_name)
        path.write_text(json.dumps(self.d, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")


XL, LG, MD, SM = (34, 50), (24, 36), (18, 28), (13, 20)


def chip(sk, name, x, t, w, h, label=None):
    """A small button: caption on the left, current value on the right. Left click next, right click previous."""
    box = sk.atlas.add(("chip", w, h), plate(w, h, (36, 36, 36), PLATE, EDGE, 7))
    act = "accuracyLimit" if name == "limit" else OPTIONS[name][2]
    sk.place(sk.picture(f"chip-{name}", box, act=act), x, t, w, h)
    caption = label or OPTIONS[name][0]
    sk.words(caption, x + 12, t + (h - 18) / 2, 14)
    space = w - 24 - int(font(14).getlength(caption)) - 8
    sk.place(sk.values(name, 18, (space, 26)), x + w - 12 - space, t + (h - 26) / 2, space, 26, TEXT)


# ------------------------------------------------------------------ screen parts
def header(sk):
    sk.words("MERIDIAN", 40, 14, 26, TEXT, face="Michroma-Regular")
    sk.words("MUSIC SELECT", 240, 26, 15, TEXT)
    sk.text(380, 22, 520, 26, DIM, ref=1000)
    for i, name in enumerate(("key", "diff", "sort", "ln")):
        chip(sk, name, 930 + i * 180, 14, 174, 40)
    sk.words("FORCE", 1594, 27, 11, DIM, align="r", op=[19168])  # BMZ: one of the FORCE LN modes
    for ref, x in ((22, 1674), (23, 1712), (24, 1770), (25, 1816)):
        sk.number(ref, x, 24, SM, 2, TEXT, extra_def={"zeropadding": 1})
    sk.words("/", 1703, 23, 16)
    sk.words(":", 1803, 22, 17)


def song_title(sk):
    sk.text(62, 95, 480, 22, DIM, ref=13, op=[2])
    sk.words("FOLDER", 62, 96, 17, TEXT, op=[1])
    sk.words("COURSE", 62, 96, 17, TEXT, op=[3])
    sk.words("RANDOM SELECT", 62, 96, 17, TEXT, op=[1030])
    sk.text(560, 95, 262, 22, TEXT, ref=1003, align=2, op=[2])
    sk.text(62, 122, 760, 50, TEXT, ref=10)
    sk.text(62, 184, 400, 28, DIM, ref=14, op=[2])
    sk.text(474, 186, 300, 24, FAINT, ref=11, align=2, op=[2])
    marks = []
    for i, (glyph, color) in enumerate((("+", FAINT), ("★", TEXT), ("×", RED))):
        img = plate(36, 32, (36, 36, 36), PLATE, EDGE, 6)
        d = ImageDraw.Draw(img)
        if i == 1:
            points = [(18 + r * math.sin(k * math.pi / 5), 16.5 - r * math.cos(k * math.pi / 5)) for k in range(10) for r in ((10, 4.4)[k % 2],)]
            d.polygon(points, fill=color + (255,))
        else:
            for dx, dy in (((8, 0), (0, 8)) if i == 0 else ((7, 7), (7, -7))):
                d.line([18 - dx, 16 - dy, 18 + dx, 16 + dy], fill=color + (255,), width=3)
        marks.append(sk.picture(f"mark-{i}", sk.atlas.add(("mark", i), img)))
    sk.define("imageset", "favorite", ref=90, act=90, images=marks)
    sk.place("favorite", 788, 184, 36, 32, op=[2])


def song_details(sk):
    sk.place(-100, 52, 256, 368, 276, op=[191])
    sk.words("PREVIEW", 410, 262, 12, DIM, align="r", timer=141)

    # Only the shown chart's level is known, so only its difficulty lights up.
    for i, name in enumerate(("BEGINNER", "NORMAL", "HYPER", "ANOTHER", "INSANE")):
        x, color = 440 + i * 78, DIFFICULTY[i + 1]
        off = plate(74, 54, (30, 30, 30), PLATE, FAINT, 7)
        on = plate(74, 54, (50, 50, 50), (33, 33, 33), FAINT, 7)
        for img, tone in ((off, FAINT), (on, color)):
            img.alpha_composite(words(name, 11, tone, (74, 16), "c"), (0, 3))
        sk.place(sk.picture(f"diff-{i}-off", sk.atlas.add(("diff", i, 0), off)), x, 256, 74, 54, op=[2])
        sk.place(sk.picture(f"diff-{i}-on", sk.atlas.add(("diff", i, 1), on)), x, 256, 74, 54, op=[2, 151 + i])
        sk.number(96, x + 19, 276, MD, 2, WHITE, op=[2, 151 + i], extra_def={"align": 2})

    # Tags: BMZ key mode options, then the chart's features.
    def tag(text, x, w, color, op):
        img = plate(w, 26, (32, 32, 32), PLATE, EDGE, 5)
        img.alpha_composite(words(text, 14, mix(color, WHITE, 0.35), (w, 26), "c"))
        ident = f"tag-{text}"
        if ident not in sk.known:
            sk.picture(ident, sk.atlas.add(("tag", text), img))
        sk.place(ident, x, 318, w, 26, op=op)

    for option, text in ((1905, "4K"), (1906, "5K"), (1907, "6K"), (1908, "7K"), (1909, "8K"), (1910, "9K"),
                         (1911, "10K"), (1912, "14K"), (20500, "24K")):
        tag(text, 440, 54, DIM, [2, option])
    for option, text in ((180, "VERY HARD"), (181, "HARD"), (182, "NORMAL"), (183, "EASY"), (184, "VERY EASY")):
        tag("RANK " + text, 500, 132, TEXT, [2, option])
    tag("LN", 638, 40, BLUE, [2, 173])
    tag("BPM±", 684, 58, RED, [2, 177])
    tag("STOP", 748, 56, PURPLE, [2, 1177])

    # Two columns of chart numbers, right edges at 624 and 828.
    rows = [("BPM", None), ("LENGTH", None), ("NOTES", 106), ("LONG", 351), ("TOTAL", 368), ("PEAK /s", 360)]
    for i, (label, ref) in enumerate(rows):
        x, y = 440 + (i % 2) * 204, 354 + (i // 2) * 30
        sk.words(label, x, y + 1, 14, op=[2])
        if label == "BPM":
            sk.number(91, x + 87, y, SM, 3, TEXT, op=[2, 177])
            sk.words("-", x + 131, y - 1, 15, op=[2, 177])
            sk.number(90, x + 145, y, SM, 3, TEXT, op=[2])
        elif label == "LENGTH":
            sk.number(1163, x + 124, y, SM, 2, TEXT, op=[2])
            sk.words(":", x + 151, y - 1, 16, op=[2])
            sk.number(1164, x + 158, y, SM, 2, TEXT, op=[2], extra_def={"zeropadding": 1})
        else:
            sk.number(ref, x + 119, y, SM, 5, TEXT, op=[2])
    sk.d["judgegraph"] = [{"id": "notes-graph", "type": 0, "delay": 0}]
    sk.d["bpmgraph"] = [{"id": "bpm-graph"}]
    sk.place("notes-graph", 440, 450, 388, 46, op=[2])
    sk.place("bpm-graph", 440, 500, 388, 32, op=[2])

    # A course lists its stages here. No fixed stage numbers: most courses have fewer than six.
    sk.words("STAGES", 440, 262, 16, op=[3])
    for i in range(6):
        sk.text(440, 292 + i * 38, 388, 28, TEXT, ref=150 + i, op=[3])

    # A folder: how many charts it holds and their difficulties.
    sk.words("CHARTS", 440, 262, 16, op=[1])
    sk.number(300, 440, 286, XL, 5, TEXT, align=1, op=[1])
    for i, name in enumerate(("BEGINNER", "NORMAL", "HYPER", "ANOTHER", "INSANE")):
        sk.words(name, 440, 362 + i * 32, 16, DIFFICULTY[i + 1], op=[1])
        sk.number(45 + i, 763, 360 + i * 32, SM, 5, TEXT, op=[1])


def score(sk):
    for i, (name, color) in enumerate(RANKS):
        box = sk.atlas.add(("rank", name), words(name, 62, color, (160, 76), "c", "Michroma-Regular"))
        sk.place(sk.picture(f"rank-{name}", box), 54, 570, 160, 76, op=[2, 200 + i])
    cells = []
    for i, (name, color) in enumerate(LAMPS):
        img = plate(160, 28, mix(PLATE, color, 0.40), mix(PLATE, color, 0.22), color, 6)
        img.alpha_composite(words(name, 16, mix(color, WHITE, 0.45), (160, 28), "c"))
        cells.append(sk.picture(f"lamp-{i}", sk.atlas.add(("lamp", i), img)))
    sk.define("imageset", "clear-lamp", ref=370, images=cells)
    sk.place("clear-lamp", 54, 656, 160, 28, op=[2])
    sk.words("IR RANK", 54, 700, 13, op=[2, 51])
    sk.number(179, 54, 720, SM, 4, DIM, align=1, op=[2, 51])
    sk.words("PLAYERS", 136, 700, 13, op=[2, 51])
    sk.number(180, 136, 720, SM, 5, TEXT, align=1, op=[2, 51])

    sk.words("EX SCORE", 236, 568, 14, op=[2])
    sk.number(71, 236, 588, XL, 5, TEXT, align=1, op=[2])
    sk.words("/", 412, 611, 18, op=[2])
    sk.number(72, 424, 614, SM, 5, DIM, align=1, op=[2])
    sk.number(102, 500, 612, SM, 3, TEXT, op=[2, -100])
    sk.words(".", 539, 611, 17, TEXT, op=[2, -100])
    sk.number(103, 545, 612, SM, 2, TEXT, op=[2, -100], extra_def={"zeropadding": 1})
    sk.words("%", 573, 612, 15, TEXT, op=[2, -100])
    white = sk.atlas.add("white", Image.new("RGBA", (8, 8), WHITE + (255,)))
    for name, kind in (("rate-you", 147), ("rate-target", 115), *((f"rate-j{i}", 140 + i) for i in range(5))):
        sk.known.add(name)
        sk.d["graph"].append({"id": name, "src": 1, "x": white[0], "y": white[1], "w": 8, "h": 8, "angle": 0, "type": kind})
    for name, y, color in (("rate-you", 648, TEXT), ("rate-target", 662, DIM)):
        sk.fill(236, y, 352, 8, (48, 48, 48), op=[2])
        sk.place(name, 236, y, 352, 8, color, op=[2])
    sk.words("TARGET", 236, 677, 13, DIM, op=[2])
    sk.text(296, 676, 292, 20, TEXT, ref=3, op=[2])
    for i, (label, ref, digits) in enumerate((("COMBO", 75, 5), ("MISS", 76, 4), ("PLAY", 77, 4), ("CLEAR", 78, 4))):
        x = 236 + i * 90
        sk.words(label, x, 702, 13, op=[2])
        sk.number(ref, x, 721, SM, digits, TEXT, align=1, op=[2])
    for i, (name, color) in enumerate(JUDGES):
        y = 568 + i * 34
        sk.words(name, 620, y, 14, color, op=[2])
        sk.number(110 + i, 763, y - 1, SM, 5, TEXT, op=[2])
        sk.fill(620, y + 22, 208, 3, (48, 48, 48), op=[2])
        sk.place(f"rate-j{i}", 620, y + 22, 208, 3, color, op=[2])

    # Course: the rules it imposes. Rules that exclude each other share a cell; a table may still publish two
    # of them, and then the later one hides the earlier (the game applies NO GREAT over NO GOOD as well).
    sk.words("COURSE RULES", 54, 568, 14, op=[3])
    rules = ([(1002, "CLASS")], [(1003, "MIRROR OK"), (1004, "RANDOM OK")], [(1005, "NO HI-SPEED")],
             [(1006, "NO GOOD"), (1007, "NO GREAT")],
             [(1010, "LR2 GAUGE"), (1011, "5K GAUGE"), (1012, "7K GAUGE"), (1013, "9K GAUGE"), (1014, "24K GAUGE")],
             [(1015, "LN"), (1016, "CN"), (1017, "HCN")])
    for i, cell in enumerate(rules):
        x, y = 54 + (i % 3) * 260, 600 + (i // 3) * 66
        sk.fill(x, y, 250, 54, (30, 30, 30), op=[3])
        for n, (option, text) in enumerate(cell):
            op = [3, option] + [-later for later, _text in cell[n + 1:]]
            sk.words(text, x + 125, y + 14, 20, TEXT, align="c", op=op)

    # Folder: the clear lamps of its charts.
    strip = Image.new("RGBA", (11 * 8, 8))
    for i, (_name, color) in enumerate(LAMPS):
        strip.paste(color + (255,), (i * 8, 0, i * 8 + 8, 8))
    box = sk.atlas.add("lamp-strip", strip)
    for name in ("folder-lamps", "bar-lamps"):
        sk.known.add(name)
        sk.d["graph"].append({"id": name, "src": 1, "x": box[0], "y": box[1], "w": box[2], "h": box[3], "divx": 11, "type": -1})
    sk.words("CLEAR LAMPS", 54, 568, 14, op=[1])
    sk.place("folder-lamps", 54, 592, 774, 14, op=[1])
    for i, (name, color) in enumerate(LAMPS):
        x, y = 54 + (i % 4) * 196, 622 + (i // 4) * 40
        sk.fill(x, y, 6, 24, color, op=[1])
        sk.words(name, x + 14, y + 3, 14, op=[1])
        sk.number(320 + i, x + 118, y + 2, SM, 5, TEXT, op=[1])


def memo_and_replays(sk):
    sk.panel("memo-plate", "141414EC")
    sk.place("memo-plate", 40, 764, 800, 40)
    with sk.soluthm("memo-plate"):  # song memo, this player only
        sk.words("MEMO", 56, 775, 14, DIM, op=["select.hasMemo"])
        sk.number("select.memoCount", 104, 774, SM, 2, DIM, align=1, op=["select.hasMemo"])
        sk.text(140, 773, 688, 22, TEXT, ref="select.memo", op=["select.hasMemo"])
        sk.words("NO MEMO", 56, 775, 14, FAINT, op=["!select.hasMemo"])
    # A slot with nothing saved is dim; the one the host would watch next is lit.
    replays = (("BEST SCORE", 19, 196, 197, 1205), ("LATEST", 316, 1196, 1197, 1206),
               ("MIN MISS", 317, 1199, 1200, 1207), ("MAX COMBO", 318, 1202, 1203, 1208))
    for i, (label, act, empty, saved, chosen) in enumerate(replays):
        x = 40 + i * 202
        looks = (("off", PLATE, FAINT, FAINT, [empty], None), ("on", (38, 38, 38), EDGE, TEXT, [saved], act),
                 ("next", (70, 70, 70), TEXT, WHITE, [saved, chosen], act))
        for look, fill, edge, tone, op, button in looks:
            img = plate(194, 40, mix(fill, WHITE, 0.05), fill, edge, 7)
            ImageDraw.Draw(img).polygon([(14, 12), (14, 28), (27, 20)], fill=tone + (255,))
            img.alpha_composite(words(label, 16, tone, (150, 40)), (38, 0))
            extra = {"act": button} if button else {}
            sk.place(sk.picture(f"replay-{i}-{look}", sk.atlas.add(("replay", i, look), img), **extra), x, 816, 194, 40, op=[2, *op])


def today(sk):
    """BMZ's statistics of the day."""
    sk.words("TODAY", 56, 878, 20, TEXT)
    img = plate(88, 28, (36, 36, 36), PLATE, EDGE, 6)
    img.alpha_composite(words("RESET", 14, DIM, (88, 28), "c"))
    sk.place(sk.picture("today-reset", sk.atlas.add("reset", img), act=-10100), 56, 932, 88, 28)
    for i, (label, ref, digits) in enumerate((("PLAY", 1930, 4), ("CLEAR", 1931, 4), ("NOTES", 1939, 7))):
        x = (168, 246, 324)[i]
        sk.words(label, x, 880, 13)
        sk.number(ref, x, 899, SM, digits, TEXT, align=1)
    sk.words("EX SCORE", 168, 928, 13)
    sk.number(1940, 168, 946, SM, 7, TEXT, align=1)
    sk.words("RATE", 324, 928, 13)
    # 1942 is hundredths of a percent; gain and two decimals show it as a percentage.
    sk.number(1942, 311, 946, SM, 0, TEXT, cells=12, extra_def={"iketa": 3, "fketa": 2, "gain": 0.01, "zeropadding": 0})
    sk.words("%", 391, 947, 13, TEXT)
    sk.words("RANK", 428, 880, 13)
    sk.text(428, 900, 80, 40, TEXT, ref=1943)
    sk.fill(516, 880, 1, 80, EDGE)
    sk.words("RECENT", 530, 878, 13)
    for i in range(3):
        sk.text(530, 897 + i * 24, 298, 20, TEXT if i == 0 else DIM, ref=1950 + i)


def selection_outline(w, h, corner, frames):
    """A blue outline with a bright band that sweeps across it from left to right."""
    scale = 3
    mask = Image.new("L", (w * scale, h * scale))
    points = [(x * scale, y * scale) for x, y in cut(w - 4, h - 4, corner, 2, 2)]
    ImageDraw.Draw(mask).line(points + points[:1], fill=255, width=4 * scale, joint="curve")
    mask = mask.resize((w, h), Image.LANCZOS)
    strip = Image.new("RGBA", (w, h * frames))
    reach = w * 0.23
    for frame in range(frames):
        center = -reach + (w - 1 + 2 * reach) * frame / (frames - 1)
        opacity = Image.new("L", (w, 1))
        opacity.putdata([round(80 + 175 * max(0, 1 - ((x - center) / reach) ** 2) ** 2) for x in range(w)])
        outline = Image.new("RGBA", (w, h), (45, 126, 255))
        outline.putalpha(ImageChops.multiply(mask, opacity.resize((w, h))))
        strip.paste(outline, (0, frame * h))
    return strip


def song_list(sk):
    slots, step, first, center, bw, bh = 13, 66, 124, 6, 940, 62
    list_height = (slots - 1) * step + bh
    lamp_width, corner = 14, 10
    # Bar pictures by type: song, folder, table, course, missing song, command, search.
    kinds = [(INK, (36, 36, 36), (46, 46, 46), ""), ((38, 38, 38), PLATE, DIM, "DIR"),
             ((35, 35, 35), PLATE, DIM, "TABLE"), ((38, 38, 38), PLATE, DIM, "COURSE"),
             (INK, (26, 26, 26), (36, 36, 36), ""), ((38, 38, 38), PLATE, DIM, "MENU"),
             ((35, 35, 35), PLATE, DIM, "FIND")]
    images = []
    for i, (top, bottom, edge, mark) in enumerate(kinds):
        chart_bar = i in (0, 4)
        img = plate(bw, bh, top, bottom, mix(bottom, edge, 0.55),
                    corner=corner, alpha=255 if chart_bar else 242,
                    gradient_start=bh // 2 if chart_bar else 0)
        if i == 0:
            # Use the exact antialiased silhouette of the chart bar's left edge.
            lamp_mask = img.getchannel("A").crop((0, 0, lamp_width, bh))
        d = ImageDraw.Draw(img)
        if mark:
            img.alpha_composite(words(mark, 14, edge, (62, bh), "c"), (14, 0))
        d.line([80, 12, 80, bh - 13], fill=mix(bottom, edge, 0.7) + (255,))
        if chart_bar:
            img.putalpha(img.getchannel("A").point(lambda a: a * 226 // 255))
        images.append(sk.picture(f"bar-{i}", sk.atlas.add(("bar", i), img)))
    sk.define("imageset", "bar", ref=-1, images=images)
    # The bars follow a meridian: furthest left at the cursor, curving away above and below it.
    entries = [{"id": "bar", "dst": [{"x": round(930 + (s - center) ** 2 * 2.1), "y": H - first - s * step - bh, "w": bw, "h": bh}]}
               for s in range(slots)]

    white = {"r": TEXT[0], "g": TEXT[1], "b": TEXT[2]}
    tones = {"song": TEXT, "new": WHITE, "folder": TEXT, "table": TEXT, "course": TEXT, "gone": FAINT}
    for name in tones:
        sk.define("text", f"title-{name}", size=30, align=0, overflow=2)
    order = ["song", "new", "song", "new", "folder", "folder", "table", "course", "gone", "song", "table"]
    texts = [{"id": f"title-{n}", "dst": [{"x": 94, "y": (bh - 31) // 2, "w": 676, "h": 31, **dict(zip("rgb", tones[n]))}]} for n in order]
    lamps = []
    for i, (name, color) in enumerate(LAMPS):
        badge = Image.new("RGBA", (lamp_width, bh), color)
        badge.putalpha(lamp_mask)
        ident = sk.picture(f"bar-lamp-{i}", sk.atlas.add(("bar-lamp", i), badge))
        frame = {"x": 0, "y": 0, "w": lamp_width, "h": bh, "a": 110 if name == "NO PLAY" else 255}
        lamp = {"id": ident, "dst": [frame]}
        if name in BLINKING_LAMPS:
            frame["time"] = 0
            lamp["loop"] = 0
            lamp["dst"].extend([{"time": 380, "a": 255}, {"time": 500, "a": 64},
                                {"time": 880, "a": 64}, {"time": 1000, "a": 255}])
        lamps.append(lamp)
    levels = []
    strip = sk.atlas.add(("digits", MD, 10), digit_strip(*MD, 10))
    for i, color in enumerate(DIFFICULTY):
        ident = sk.define("value", f"bar-level-{i}", src=1, x=strip[0], y=strip[1], w=strip[2], h=strip[3], divx=10, digit=2, align=2)
        levels.append({"id": ident, "dst": [{"x": 27, "y": (bh - MD[1]) // 2, "w": MD[0], "h": MD[1], **dict(zip("rgb", color))}]})
    labels = []
    for text, x, color in (("LN", 782, BLUE), ("R", 822, TEXT), ("M", 848, RED), ("CN", 782, DIM), ("HCN", 782, PURPLE)):
        w = 36 if x == 782 else 22
        img = plate(w, 22, mix(PLATE, color, 0.35), mix(PLATE, color, 0.2), color, 4)
        img.alpha_composite(words(text, 13, mix(color, WHITE, 0.4), (w, 22), "c"))
        ident = sk.picture(f"bar-label-{text}", sk.atlas.add(("label", text), img))
        labels.append({"id": ident, "dst": [{"x": x, "y": (bh - 22) // 2, "w": w, "h": 22, "r": 255, "g": 255, "b": 255}]})
    frames = 36
    sheet = sk.atlas.add("selection-outline", selection_outline(bw, bh, corner, frames))
    outline = sk.picture("selection-outline", sheet, divy=frames, cycle=1440)
    sk.d["songlist"] = {"id": "songlist", "center": center, "clickable": list(range(slots)), "listoff": entries, "liston": entries,
                        "text": texts, "lamp": lamps, "level": levels, "label": labels,
                        "graph": {"id": "bar-lamps", "dst": [{"x": 94, "y": 5, "w": 676, "h": 4, **white}]}}

    sk.place("songlist", 0, 0, 1, 1)
    selected = entries[center]["dst"][0]
    sk.place(outline, selected["x"], H - selected["y"] - bh, bw, bh)

    # Speed, FLOATING (BMZ 1901/1902) and search above the list; the gutter hides the bars' right ends.
    sk.panel("gutter", "000000FF")
    sk.place("gutter", 1884, 69, 36, 915)
    sk.words("HI-SPEED", 930, 91, 14)
    sk.number(310, 1008, 88, SM, 2, TEXT)
    sk.words(".", 1034, 87, 17, TEXT)
    sk.number(311, 1040, 88, SM, 2, TEXT, extra_def={"zeropadding": 1})
    sk.words("FLOATING", 1094, 91, 14, DIM, op=[1901])
    sk.number(1902, 1172, 88, SM, 4, DIM, align=1, op=[1901])
    sk.panel("search-plate", "000000F0")
    sk.place("search-plate", 1250, 78, 622, 42)
    sk.fill(1250, 118, 622, 2, EDGE)
    sk.words("SEARCH", 1264, 90, 14, FAINT)
    sk.text(1336, 85, 526, 28, TEXT, ref=30)
    sk.fill(1900, first, 4, list_height, EDGE)
    handle = sk.atlas.add("handle", plate(18, 54, TEXT, mix(TEXT, INK, 0.25), TEXT, 5))
    sk.known.add("list-slider")
    sk.d["slider"].append({"id": "list-slider", "src": 1, "x": handle[0], "y": handle[1], "w": handle[2], "h": handle[3],
                           "angle": 2, "range": list_height - 54, "type": 1})
    sk.place("list-slider", 1893, first, 18, 54)


def footer(sk):
    sk.panel("bar-base", "000000FF")
    sk.place("bar-base", 0, 984, W, 96)
    sk.fill(0, 984, W, 1, EDGE)
    names = ("arr1", "arr2", "gauge", "dp", "hsfix")
    for i, name in enumerate(names):
        chip(sk, name, 40 + i * 308, 992, 300, 40)
    with sk.soluthm("bar-base"):  # accuracy limit, this player only
        chip(sk, "limit", 40 + 5 * 308, 992, 300, 40, "LIMIT BELOW")
    actions = (("PLAY", 15), ("AUTO PLAY", 16), ("PRACTICE", 315), ("KEY CONFIG", 13), ("SKIN", 14), ("IR", 210),
               ("PLAY OPTION", 1), ("ASSIST OPTION", 2), ("DETAIL OPTION", 3))
    for i, (label, act) in enumerate(actions):
        first = i == 0
        img = plate(197, 34, (76, 76, 76) if first else (33, 33, 33), (50, 50, 50) if first else PLATE, TEXT if first else EDGE, 6)
        img.alpha_composite(words(label, 16, WHITE if first else TEXT, (197, 34), "c"))
        sk.place(sk.picture(f"act-{i}", sk.atlas.add(("act", i), img), act=act), 40 + i * 205.4, 1039, 197, 34)


def controller_keys():
    """Seven-key layout with the three black keys between the four white keys."""
    w, h, step, gap = 72, 66, 48, 10
    img = Image.new("RGBA", (w + 6 * step, 2 * h + gap))
    for i in range(7):
        dark = i % 2 == 1
        frame = plate(w, h, (52, 52, 52), INK, EDGE, 4)
        top, bottom = ((58, 58, 58), PLATE) if dark else (WHITE, (182, 182, 182))
        cap = plate(w - 14, h - 14, top, bottom, FAINT, 3)
        cap.alpha_composite(words(str(i + 1), 20, WHITE if dark else INK, cap.size, "c"))
        frame.alpha_composite(cap, (7, 7))
        img.alpha_composite(frame, (i * step, 0 if dark else h + gap))
    return img


def windows(sk):
    """The option windows. Every element shows on op 20+n and fades in on timer 20+n, which the host restarts."""
    pw, ph, gap = 352, 60, 22
    pill = sk.atlas.add("pill", plate(pw, ph, (36, 36, 36), PLATE, EDGE, 9))
    keys = controller_keys()
    controller = sk.picture("option-controller", sk.atlas.add("option-controller", keys))
    height = 626
    top = (984 - height) // 2

    for n, (title, key, rows) in WINDOWS.items():
        def show(put, *args, a=255, **extra):
            put(*args, a=0, frames=[{"time": 120, "a": a}], op=[20 + n], timer=20 + n, **extra)

        # The veil is a button: a click beside the rows closes the window instead of reaching the list below.
        show(sk.place, sk.panel(f"veil-{n}", "000000", act=n), 0, 0, W, H, a=214)
        show(sk.place, sk.panel(f"window-{n}", "141414"), 180, top, 1560, height, a=250)
        show(sk.fill, 180, top, 1560, 3, TEXT)
        show(sk.words, title, 220, top + 28, 38, TEXT, face="Michroma-Regular")
        show(sk.words, f"HOLD {key}", 1700, top + 44, 18, TEXT, align="r")
        show(sk.fill, 220, top + 100, 1480, 1, EDGE)

        show(sk.place, controller, (W - keys.width) // 2, top + 269, keys.width, keys.height)

        def row(name, hint, x, t):
            own = {"limit": ("LIMIT BELOW", "accuracyLimit"), "target": ("TARGET", 77), "timing": ("JUDGE TIMING", 74),
                   "green": ("GREEN NUMBER", 0)}
            label, act = own[name] if name in own else (OPTIONS[name][0], OPTIONS[name][2])
            show(sk.place, sk.picture(f"row-{n}-{name}", pill, **({"act": act} if act else {})), x, t, pw, ph)
            left = x + 18
            if hint:
                show(sk.words, hint, left, t + 19, 17, DIM)
                left += int(font(17).getlength(hint)) + 14
            show(sk.words, label, left, t + 18, 18)
            if name == "target":
                show(sk.text, x + 175, t + 15, pw - 193, 30, TEXT, ref=3, align=2)
            elif name == "timing":
                show(sk.number, 12, x + pw - 18 - 4 * MD[0], t + 16, MD, 4, TEXT, cells=24)
            elif name == "green":
                show(sk.number, 313, x + pw - 18 - 4 * MD[0], t + 16, MD, 4, TEXT)
            else:
                value_w = 146
                show(sk.place, sk.values(name, 22, (value_w, 36)), x + pw - 18 - value_w, t + 12, value_w, 36, TEXT)

        for options, offset in zip(rows, (122, 194, 438)):
            width = len(options) * (pw + gap) - gap
            for index, (name, hint) in enumerate(options):
                x = (W - width) // 2 + index * (pw + gap)
                if name == "limit":
                    with sk.soluthm():  # on top, over the window
                        row(name, hint, x, top + offset)
                else:
                    row(name, hint, x, top + offset)
        close = plate(300, 50, (70, 70, 70), (44, 44, 44), TEXT, 8)
        close.alpha_composite(words("CLOSE", 20, WHITE, (300, 50), "c"))
        show(sk.place, sk.picture(f"close-{n}", sk.atlas.add("close", close), act=n), 810, top + height - 72, 300, 50)


def build_select():
    sk = Skin(5, "Soluthm Meridian Select")
    with Image.open(IMG / "nyc.jpg") as photo:
        photo_w, photo_h = photo.size
    crop_w = min(photo_w, photo_h * W // H)
    crop_h = min(photo_h, photo_w * H // W)
    sk.define("image", "photo", src=2, x=(photo_w - crop_w) // 2, y=(photo_h - crop_h) // 2, w=crop_w, h=crop_h)
    sk.place("photo", 0, 0, W, H, filter=1)
    sk.define("image", "bg", src=0, x=0, y=0, w=W, h=H)
    sk.place("bg", 0, 0, W, H)
    song_title(sk)
    song_details(sk)
    score(sk)
    memo_and_replays(sk)
    today(sk)
    song_list(sk)
    header(sk)
    footer(sk)
    windows(sk)
    sk.save(OUT / "select.json")


def build_play7():
    sk = Skin(0, "Soluthm Meridian 7KEY")
    sk.d.update(close=700, fadeout=700)
    sk.d["source"] = [{"id": 1, "path": "img/play7-parts.png"}]

    def picture(ident, img):
        return sk.picture(ident, sk.atlas.add(ident, img))

    def frame(ident, x, y, w, h, top=(28, 28, 28), bottom=PLATE, corner=14):
        sk.place(picture(ident, plate(w, h, top, bottom, EDGE, corner)), x, y, w, h)

    # A low-contrast technical surface. The photo belongs to song selection only.
    back = Image.new("RGBA", (W, H), INK + (255,))
    draw = ImageDraw.Draw(back)
    for x in range(-H, W, 96):
        draw.line((x, H, x + H, 0), fill=(12, 12, 12, 255), width=1)
    # The background uses its own native-size source instead of the UI atlas.
    back.convert("RGB").save(IMG / "play7-bg.png", optimize=True)
    sk.d["source"].append({"id": 0, "path": "img/play7-bg.png"})
    sk.define("image", "play-background", src=0, x=0, y=0, w=W, h=H)
    sk.place("play-background", 0, 0, W, H)
    sk.fill(0, 0, W, 67, INK)
    sk.fill(0, 67, W, 1, EDGE)
    sk.words("MERIDIAN", 40, 15, 26, TEXT, face="Michroma-Regular")
    sk.words("7KEY PLAY", 278, 24, 18, DIM)
    sk.text(790, 15, 770, 34, TEXT, ref=12)
    sk.words("BPM", 1640, 23, 15, DIM)
    sk.number(160, 1710, 13, LG, 3, TEXT, align=1)

    field_x, field_top, judge_y = 84, 85, 870
    scratch_w = 114
    lanes = []
    x = field_x + scratch_w
    for i in range(7):
        width = 74 if i % 2 == 0 else 62
        lanes.append((i + 1, x, width, "white" if i % 2 == 0 else "blue"))
        x += width
    lanes.append((0, field_x, scratch_w, "scratch"))
    field_w = x - field_x
    ordered = sorted(lanes, key=lambda lane: lane[1])

    # The field remains almost black, with clean, uninterrupted lane boundaries.
    frame("field-shell", field_x - 20, field_top - 9, field_w + 40, 971,
          (31, 31, 31), INK, 18)
    sk.fill(field_x, field_top, field_w, judge_y - field_top, INK)
    colors = {"white": WHITE, "blue": BLUE, "scratch": RED}
    for _, lx, width, kind in ordered:
        sk.fill(lx, field_top, width, judge_y - field_top,
                (12, 12, 12) if kind == "blue" else (5, 5, 5))
        sk.fill(lx + width - 1, field_top, 1, judge_y - field_top, EDGE)
    sk.fill(field_x - 12, field_top + 10, 3, judge_y - field_top - 20, EDGE)
    sk.fill(field_x + field_w + 9, field_top + 10, 3, judge_y - field_top - 20, EDGE)

    # Note textures have a strong silhouette, with the same hue throughout LN states.
    note_images = {}
    note_w, note_h = 72, 20
    for kind, color in colors.items():
        sprites = []
        for label, factor in (("tap", 1.0), ("start", .9), ("end", .9)):
            shade = mix(INK, color, factor)
            art = plate(note_w, note_h, shade, mix(shade, INK, .24), color, 3)
            sprites.append(picture(f"note-{kind}-{label}", art))
        for label, factor in (("body", .43), ("active", .9)):
            art = Image.new("RGBA", (note_w, 16), mix(INK, color, factor) + (255,))
            d = ImageDraw.Draw(art)
            for edge in (0, note_w - 2):
                d.rectangle((edge, 0, edge + 1, 15), fill=color + (255,))
            sprites.append(picture(f"note-{kind}-{label}", art))
        note_images[kind] = sprites
    mine_art = plate(note_w, note_h, (70, 20, 20), INK, RED, 3)
    mine_draw = ImageDraw.Draw(mine_art)
    for mx in range(10, note_w - 8, 12):
        mine_draw.line((mx, 15, mx + 8, 5), fill=RED + (255,), width=2)
    mine = picture("note-mine", mine_art)
    measure = picture("measure", Image.new("RGBA", (4, 4), WHITE + (255,)))
    sk.d["note"] = {
        "id": "notes",
        **{key: [note_images[lane[3]][i] for lane in lanes]
           for i, key in enumerate(("note", "lnstart", "lnend", "lnbody", "lnbodyActive"))},
        "mine": [mine] * len(lanes), "size": [note_h] * len(lanes),
        "group": [{"id": measure, "dst": [{"x": field_x, "y": H - judge_y - 2,
                   "w": field_w, "h": 2, "a": 90}]}],
        "dst": [{"x": lx, "y": H - judge_y, "w": width, "h": judge_y - field_top}
                for _, lx, width, _ in lanes],
    }
    sk.d["destination"].append({"id": "notes"})

    sk.fill(field_x, judge_y, field_w, 4, RED)
    # Key beams and layered square hit/hold flashes.
    beam = Image.new("RGBA", (8, 192))
    for y in range(192):
        ImageDraw.Draw(beam).line((0, y, 7, y), fill=WHITE + (round(150 * (y / 191) ** 2),))
    beam_id = picture("beam", beam)
    flash = Image.new("RGBA", (120, 120))
    flash_draw = ImageDraw.Draw(flash)
    for inset, alpha, line_width in ((4, 160, 2), (16, 255, 4), (29, 210, 3), (42, 255, 2)):
        flash_draw.rectangle((inset, inset, 119 - inset, 119 - inset),
                             outline=WHITE + (alpha,), width=line_width)
    for x1, y1, dx, dy in ((4, 4, 1, 1), (115, 4, -1, 1), (4, 115, 1, -1), (115, 115, -1, -1)):
        flash_draw.line((x1 + dx * 17, y1, x1, y1, x1, y1 + dy * 17),
                        fill=WHITE + (255,), width=4)
    flash_id = picture("hit-flash", flash)
    key_top, key_h = judge_y + 9, 104
    disc_size, disc_art_size = 120, 98
    scale = 3
    disc = Image.new("RGBA", (disc_art_size * scale, disc_art_size * scale))
    draw = ImageDraw.Draw(disc)
    for inset, fill, edge in ((1, (25, 25, 25), DIM),
                              (5, (12, 12, 12), EDGE),
                              (16, (25, 25, 25), EDGE),
                              (34, (55, 55, 55), DIM)):
        draw.ellipse((inset * scale, inset * scale, (disc_art_size - 1 - inset) * scale,
                      (disc_art_size - 1 - inset) * scale), fill=fill + (255,), outline=edge + (255,), width=scale)
    for inset in (9, 12, 19, 23, 27, 30):
        draw.ellipse((inset * scale, inset * scale, (disc_art_size - 1 - inset) * scale,
                      (disc_art_size - 1 - inset) * scale), outline=(48, 48, 48, 255), width=scale)
    draw.ellipse((44 * scale, 44 * scale, 53 * scale, 53 * scale), fill=DIM + (255,))
    draw.polygon([(46 * scale, 4 * scale), (51 * scale, 4 * scale),
                  (51 * scale, 16 * scale), (46 * scale, 16 * scale)], fill=RED + (255,))
    disc_id = picture("scratch-turntable", disc.resize((disc_size, disc_size), Image.LANCZOS))
    ring = Image.new("RGBA", disc.size)
    ImageDraw.Draw(ring).ellipse((2 * scale, 2 * scale, (disc_art_size - 3) * scale,
                                (disc_art_size - 3) * scale), outline=RED + (255,), width=3 * scale)
    ring_id = picture("scratch-active-ring", ring.resize((disc_size, disc_size), Image.LANCZOS))
    for number, lx, width, kind in ordered:
        color = colors[kind]
        key_color = PLATE if kind == "scratch" else mix(INK, color, .73 if kind == "white" else .4)
        key = picture(f"key-{number}", plate(width - 4, key_h, key_color,
                                             key_color, EDGE if kind == "scratch" else key_color, 6))
        sk.place(key, lx + 2, key_top, width - 4, key_h)
        if kind == "scratch":
            disc_x, disc_y = lx + width - 2 - disc_size, judge_y + 5
            sk.place(disc_id, disc_x, disc_y, disc_size, disc_size, offset=1, center=0, filter=1)
            sk.place(ring_id, disc_x, disc_y, disc_size, disc_size, timer=100)
        else:
            press = picture(f"key-active-{number}", plate(width - 4, key_h, color, color, color, 6))
            sk.place(press, lx + 2, key_top, width - 4, key_h, timer=100 + number)
        sk.place(beam_id, lx, judge_y - 192, width, 192, color, timer=100 + number)
        hit_x = lx + width / 2
        sk.place(flash_id, hit_x - 34, judge_y - 34, 68, 68, color,
                 timer=50 + number, frames=[{"time": 80, "x": hit_x - 48, "y": H - judge_y - 48,
                                             "w": 96, "h": 96, "a": 255},
                                            {"time": 200, "x": hit_x - 60, "y": H - judge_y - 60,
                                             "w": 120, "h": 120, "a": 0}])
        sk.place(flash_id, hit_x - 32, judge_y - 32, 64, 64, color,
                 timer=70 + number)

    # Matching outlined glyphs and frame sequences for both halves of the judgement.
    cx = field_x + field_w / 2
    judge_font, judge_h = font(64), 88
    digit_w = math.ceil(max(judge_font.getlength(str(d)) for d in range(10))) + 12

    def glyph_strip(labels, cell_w, phases):
        sheet = Image.new("RGBA", (cell_w * len(labels), judge_h * len(phases)))
        for phase, (color, alpha) in enumerate(phases):
            for column, label in enumerate(labels):
                tile = Image.new("RGBA", (cell_w, judge_h))
                ImageDraw.Draw(tile).text((cell_w / 2, judge_h / 2), label, font=judge_font,
                    anchor="mm", fill=color + (255,), stroke_width=5, stroke_fill=INK + (255,))
                if alpha != 255:
                    tile.putalpha(tile.getchannel("A").point(lambda a: a * alpha // 255))
                sheet.paste(tile, (column * cell_w, phase * judge_h))
        return sheet

    images, numbers = [], []
    for i, (name, color) in enumerate(JUDGES + [("MISS", DIM)]):
        if i == 0:
            phases = [(hue, 255) for hue in (WHITE, BLUE, GREEN, YELLOW, RED, PURPLE)]
            cycle = 288
        elif i == 1:
            phases = [(YELLOW, 255), (YELLOW, 76)]
            cycle = 160
        else:
            phases, cycle = [(color, 255)], 0
        judge_w = math.ceil(judge_font.getlength(name)) + 20
        art = glyph_strip([name], judge_w, phases)
        box = sk.atlas.add(f"judge-{i}", art)
        ident = sk.picture(f"judge-{i}", box, divy=len(phases), cycle=cycle, timer=46)
        images.append({"id": ident, "dst": [{"time": 0, "x": cx - judge_w / 2,
                      "y": H - 555 - judge_h, "w": judge_w, "h": judge_h},
                      {"time": 600, "a": 255}, {"time": 760, "a": 0}]})
        if i < 3:
            digit = sk.atlas.add(("judge-digits", i), glyph_strip("0123456789", digit_w, phases))
            ident = sk.define("value", f"combo-{i}", src=1, x=digit[0], y=digit[1],
                              w=digit[2], h=digit[3], divx=10, divy=len(phases), cycle=cycle,
                              timer=46, digit=4, align=0, ref=104, space=-5)
            numbers.append({"id": ident, "dst": [{"time": 0, "x": judge_w + 5,
                            "y": 0, "w": digit_w, "h": judge_h},
                            {"time": 600, "a": 255}, {"time": 760, "a": 0}]})
    sk.d["judge"] = [{"id": "judge", "index": 0, "shift": True, "images": images, "numbers": numbers}]
    sk.d["destination"].append({"id": "judge"})

    # Gauge tiles follow the standard six-node ordering for each gauge type.
    tiles = [picture(f"gauge-tile-{i}", plate(12, 28, color, color, INK, 1))
             for i, color in enumerate((BLUE, PLATE, RED, (55, 27, 27), WHITE))]
    nodes = []
    for gauge_type in range(6):
        nodes.extend(tiles[i] for i in ((0, 1, 2, 3, 4, 1) if gauge_type < 3 else (2, 3, 2, 3, 2, 3)))
    sk.d["gauge"] = {"id": "gauge", "nodes": nodes, "parts": 50, "range": 3, "cycle": 33, "type": 3}
    sk.words("GAUGE", field_x + 126, 988, 14)
    sk.place("gauge", field_x, 1012, 490, 28)
    sk.number(107, field_x + 500, 1006, LG, 3, WHITE)
    sk.words("%", field_x + 580, 1014, 16, DIM)

    # BGA and instrumentation form a separate module to the right of the note field.
    bx, by, bw, bh = 792, 85, 1040, 585
    frame("bga-shell", bx - 12, by - 8, bw + 24, bh + 16, corner=16)
    sk.fill(bx, by, bw, bh, INK)
    sk.d["bga"] = {"id": "bga"}
    sk.place("bga", bx, by, bw, bh)
    sk.fill(bx - 12, by + 14, 3, 48, BLUE)
    sk.fill(bx + bw + 9, by + bh - 62, 3, 48, BLUE)
    frame("stats-shell", 780, 698, 1064, 358, corner=16)
    sk.text(802, 714, 1018, 38, TEXT, ref=12)
    sk.text(802, 759, 1018, 25, DIM, ref=14)
    sk.fill(802, 798, 1020, 1, EDGE)
    sk.words("EX SCORE", 802, 815, 18)
    sk.number(101, 802, 842, XL, 6, WHITE, align=1)
    sk.words("MAX COMBO", 802, 908, 18)
    sk.number(75, 802, 937, LG, 5, WHITE, align=1)
    sk.fill(1080, 815, 1, 213, EDGE)
    for i, (name, color) in enumerate(JUDGES):
        y = 815 + i * 40
        sk.words(name, 1100, y + 4, 17, color)
        sk.number(110 + i, 1284, y, MD, 5, WHITE)
    sk.fill(1420, 815, 1, 213, EDGE)
    sk.words("HI-SPEED", 1442, 815, 18)
    sk.number(310, 1442, 842, MD, 2, WHITE, align=1)
    sk.words(".", 1479, 844, 19, WHITE)
    sk.number(311, 1493, 842, MD, 2, WHITE, extra_def={"zeropadding": 1})
    sk.words("REMAIN", 1442, 895, 18)
    sk.number(163, 1442, 923, LG, 2, WHITE, extra_def={"zeropadding": 1})
    sk.words(":", 1493, 926, 23, WHITE)
    sk.number(164, 1510, 923, LG, 2, WHITE, extra_def={"zeropadding": 1})
    sk.fill(1442, 990, 350, 4, EDGE)
    marker = picture("progress-marker", plate(12, 14, WHITE, DIM, EDGE, 2))
    marker_def = next(item for item in sk.d["image"] if item["id"] == marker)
    sk.d["slider"].append({"id": "music-progress", **{k: marker_def[k] for k in ("src", "x", "y", "w", "h")},
                           "angle": 1, "range": 338, "type": 6})
    sk.place("music-progress", 1442, 985, 12, 14)
    with sk.soluthm(after="stats-shell"):
        sk.text(1442, 1012, 350, 24, YELLOW, ref="play.accuracyLimitText", op=["play.accuracyLimitActive"])

    sk.fill(0, 0, W, H, INK, frames=[{"time": 350, "a": 0}])
    for timer in (2, 3):
        sk.fill(0, 0, W, H, INK, a=0, timer=timer, frames=[{"time": 700, "a": 255}])
    sk.save(OUT / "play7.json", "play7-parts.png")


def build_decide():
    sk = Skin(6, "Soluthm Meridian Decide")
    sk.d.update(scene=3300, input=500, fadeout=600)
    sk.d["source"] = [{"id": 0, "path": "img/decide-nyc.jpg"},
                      {"id": 1, "path": "img/decide-parts.png"}]
    with Image.open(IMG / "decide-nyc.jpg") as photo:
        photo_w, photo_h = photo.size
    crop_w = min(photo_w, photo_h * W // H)
    crop_h = min(photo_h, photo_w * H // W)
    sk.define("image", "decide-photo", src=0, x=(photo_w - crop_w) // 2, y=(photo_h - crop_h) // 2,
              w=crop_w, h=crop_h)
    # A 120% cover image translates rightward without exposing an edge.
    zoom_w, zoom_h = W * 6 // 5, H * 6 // 5
    sk.place("decide-photo", W - zoom_w, (H - zoom_h) // 2, zoom_w, zoom_h,
             frames=[{"time": 6000, "x": 0}], filter=1)
    sk.fill(0, 0, W, H, INK, a=70)

    # A broad transparent scrim keeps white text readable across the moving photo.
    scrim = Image.new("RGBA", (1, H))
    for y in range(H):
        alpha = round(150 * max(0, 1 - abs(y - 355) / 300))
        scrim.putpixel((0, y), INK + (alpha,))
    sk.place(sk.picture("decide-scrim", sk.atlas.add("decide-scrim", scrim)),
             0, 0, W, H, filter=1)
    sk.text(180, 242, 1560, 38, TEXT, ref=13, align=1)
    sk.text(100, 294, 1720, 108, WHITE, ref=12, align=1)
    sk.text(180, 446, 1560, 42, TEXT, ref=14, align=1)

    # Preserve the simple central stage-image slot with a Meridian border.
    stage_w, stage_h = 656, 492
    sx, sy = (W - stage_w) // 2, 530
    rim = plate(stage_w + 12, stage_h + 12, INK, INK, DIM, 8)
    sk.place(sk.picture("decide-stage-frame", sk.atlas.add("decide-stage-frame", rim)),
             sx - 6, sy - 6, stage_w + 12, stage_h + 12)
    sk.place(-100, sx, sy, stage_w, stage_h)
    sk.fill(0, 0, W, H, INK, frames=[{"time": 400, "a": 0}])
    sk.fill(0, 0, W, H, INK, a=0, timer=2, frames=[{"time": 600, "a": 255}])
    sk.save(OUT / "decide.json", "decide-parts.png")


def build_result():
    """Meridian layout using the default beatoraja result bindings and extended statistics."""
    sk = Skin(7, "Soluthm Meridian Result")
    sk.atlas = Atlas(width=W)
    sk.d.update(fadeout=500)
    sk.d["source"] = [{"id": 0, "path": "img/play7-bg.png"},
                      {"id": 1, "path": "img/result-parts.png"}]
    sk.define("image", "result-background", src=0, x=0, y=0, w=W, h=H)
    sk.place("result-background", 0, 0, W, H)

    def panel(ident, x, y, w, h):
        art = plate(w, h, (28, 28, 28), (15, 15, 15), EDGE, 14)
        sk.place(sk.picture(ident, sk.atlas.add(ident, art)), x, y, w, h)

    def heading(text, x, y):
        sk.words(text, x, y, 19, TEXT, face="Michroma-Regular")

    def decimal(whole, fraction, right, y, cell=MD, color=TEXT, suffix=None):
        cw, ch = cell
        sk.number(whole, right - 5 * cw - 8, y, cell, 3, color)
        sk.words(".", right - 2 * cw - 8, y + ch // 2 - 7, 17, color)
        sk.number(fraction, right - 2 * cw, y, cell, 2, color, extra_def={"zeropadding": 1})
        if suffix:
            sk.words(suffix, right + 5, y + ch // 4, 15, DIM)

    def enum(ident, ref, labels, width, act=None):
        cells = [sk.picture(f"{ident}-{i}", sk.atlas.add((ident, i),
                 words(label, 17, box=(width, 26), align="r"))) for i, label in enumerate(labels)]
        return sk.define("imageset", ident, ref=ref, images=cells, **({"act": act} if act else {}))

    # Header and chart metadata. Play options are read from the finished play.
    sk.fill(0, 0, W, 67, INK)
    sk.fill(0, 67, W, 1, EDGE)
    sk.words("MERIDIAN", 40, 15, 26, TEXT, face="Michroma-Regular")
    sk.words("RESULT", 280, 24, 18, DIM)
    sk.words("TOTAL RESULT", 1880, 23, 18, TEXT, align="r")
    panel("chart-meta", 40, 82, 1840, 90)
    sk.text(60, 90, 1000, 43, TEXT, ref=12)
    sk.text(60, 137, 1000, 25, DIM, ref=14)
    for i, (label, ref, labels) in enumerate((
            ("GAUGE", 40, OPTIONS["gauge"][3]), ("ARRANGE 1P", 42, ARRANGE),
            ("ARRANGE 2P", 43, ARRANGE), ("DP", 54, OPTIONS["dp"][3]))):
        x, y = 1100 + (i % 2) * 380, 92 + (i // 2) * 35
        sk.words(label, x, y + 3, 14, DIM)
        sk.place(enum(f"result-option-{i}", ref, labels, 194), x + 150, y, 194, 26, TEXT)

    # Rank and clear lamps are shared with Meridian select.
    panel("rank-panel", 40, 186, 340, 382)
    heading("RANK", 60, 201)
    for i, (rank, color) in enumerate(RANKS):
        art = words(rank, 148, color, (300, 170), "c", "Michroma-Regular")
        sk.place(sk.picture(f"result-rank-{i}", sk.atlas.add(("result-rank", i), art)),
                 60, 226, 300, 170, op=[300 + i])
    sk.words("CLEAR", 210, 396, 22, GREEN, align="c", op=[90])
    sk.words("FAILED", 210, 396, 22, RED, align="c", op=[91])
    lamps = []
    for i, (name, color) in enumerate(LAMPS):
        art = plate(260, 34, mix(PLATE, color, .4), mix(PLATE, color, .2), color, 6)
        art.alpha_composite(words(name, 19, mix(color, WHITE, .55), art.size, "c"))
        lamps.append(sk.picture(f"result-lamp-{i}", sk.atlas.add(("result-lamp", i), art)))
    for ident, ref, top in (("result-lamp", 370, 433), ("result-best-lamp", 371, 516)):
        sk.define("imageset", ident, ref=ref, images=lamps)
        sk.place(ident, 80, top, 260, 34)
    sk.words("PREVIOUS CLEAR", 210, 487, 14, DIM, align="c")

    # Current score, target and previous best comparisons.
    panel("score-panel", 394, 186, 720, 382)
    heading("EX SCORE", 414, 201)
    sk.number(71, 414, 227, (44, 64), 6, WHITE, align=1)
    sk.words("RATE", 842, 207, 15, DIM)
    decimal(102, 103, 1068, 237, LG, WHITE, "%")
    sk.fill(414, 302, 680, 1, EDGE)
    for label, x in (("METRIC", 414), ("THIS PLAY", 642), ("BEST / TARGET", 802), ("DIFF", 973)):
        sk.words(label, x, 313, 14, DIM)
    for i, (label, ref, best, diff, updated) in enumerate((
            ("EX SCORE", 71, 150, 152, 330), ("MAX COMBO", 75, 173, 175, 331),
            ("MISS COUNT", 76, 176, 178, 332), ("TARGET EX", 71, 271, 153, 336))):
        y = 343 + i * 38
        sk.words(label, 414, y + 5, 17, TEXT)
        sk.words("BEAT" if ref == 71 and best == 271 else "NEW", 583, y + 7, 13, YELLOW, op=[updated])
        sk.number(ref, 638, y, MD, 6, WHITE)
        sk.number(best, 798, y, MD, 6, DIM)
        sk.number(diff, 958, y, MD, 7, TEXT, cells=24)
        sk.fill(414, y + 34, 680, 1, (38, 38, 38))
    for label, ref, x, signed in (("TOTAL NOTES", 106, 414, False), ("POINT", 100, 630, False),
                                 ("NEXT RANK", 154, 850, True)):
        sk.words(label, x, 508, 14, DIM)
        sk.number(ref, x, 529, MD, 6, WHITE, align=1, cells=24 if signed else 10)

    # Full judgement table, including empty POOR and FAST/SLOW for each grade.
    panel("judge-panel", 1128, 186, 752, 382)
    heading("JUDGEMENT", 1148, 201)
    for label, x, color in (("COUNT", 1400, DIM), ("FAST", 1560, BLUE), ("SLOW", 1720, RED)):
        sk.words(label, x, 218, 17, color)
    for i, ((name, color), ref, fast, slow) in enumerate(zip(
            JUDGES + [("EMPTY POOR", DIM)], (110, 111, 112, 113, 114, 420),
            (410, 412, 414, 416, 418, 421), (411, 413, 415, 417, 419, 422))):
        y = 249 + i * 40
        sk.words(name, 1148, y + 5, 19, color)
        sk.number(ref, 1382, y, MD, 6, WHITE)
        sk.number(fast, 1542, y, MD, 6, BLUE)
        sk.number(slow, 1702, y, MD, 6, RED)
        sk.fill(1148, y + 35, 712, 1, (38, 38, 38))
    sk.words("COMBO BREAK", 1148, 503, 17, DIM)
    sk.number(425, 1382, 499, MD, 6, WHITE)
    sk.words("TOTAL", 1148, 535, 17, TEXT)
    sk.number(423, 1542, 529, MD, 6, BLUE)
    sk.number(424, 1702, 529, MD, 6, RED)

    # Timing histogram and signed/absolute timing statistics.
    panel("timing-panel", 40, 582, 910, 394)
    heading("TIMING DISTRIBUTION", 60, 598)
    sk.words("SLOW", 64, 642, 16, RED)
    sk.words("-150 ms", 64, 663, 13, DIM)
    sk.words("0", 495, 658, 15, TEXT, align="c")
    sk.words("FAST", 926, 642, 16, BLUE, align="r")
    sk.words("+150 ms", 926, 663, 13, DIM, align="r")
    sk.d["timingdistributiongraph"] = [{"id": "timing-distribution", "width": 301, "lineWidth": 1,
        "drawAverage": 1, "drawDev": 1, "graphColor": "F0F0F0FF", "averageColor": "5587D1FF",
        "devColor": "B0B0B0BB", "PGColor": "254467FF", "GRColor": "554623FF",
        "GDColor": "263E2AFF", "BDColor": "392A45FF", "PRColor": "321C1CFF"}]
    sk.place("timing-distribution", 60, 687, 870, 207)
    sk.fill(60, 906, 870, 1, EDGE)
    sk.words("MEAN (+FAST)", 60, 918, 15, DIM)
    sk.number(374, 60, 941, MD, 6, WHITE, align=1, cells=24)
    sk.words("ms", 172, 948, 14, DIM)
    sk.words("MEAN ABS ERROR", 340, 918, 15, DIM)
    decimal(372, 373, 490, 940, MD, WHITE, "ms")
    sk.words("STD DEVIATION", 650, 918, 15, DIM)
    decimal(376, 377, 800, 940, MD, WHITE, "ms")

    # Separate timelines preserve the default gauge and judgement graphs, and add FAST/SLOW.
    panel("timeline-panel", 964, 582, 916, 394)
    gauge_colors = []
    for above in (PURPLE, GREEN, BLUE, RED, YELLOW, WHITE):
        below = RED if above in (PURPLE, GREEN, BLUE) else above
        for color in (above, mix(INK, above, .24), below, mix(INK, below, .24)):
            gauge_colors.append("".join(f"{c:02X}" for c in color))
    sk.d["gaugegraph"] = [{"id": "gauge-history", "delay": 600, "color": gauge_colors}]
    sk.d["judgegraph"] = [{"id": "judge-timeline", "type": 1, "backTexOff": 1, "delay": 500},
                        {"id": "timing-timeline", "type": 2, "backTexOff": 1, "delay": 500}]
    for i, (title, ident) in enumerate((("GAUGE HISTORY", "gauge-history"),
                                      ("JUDGEMENT TIMELINE", "judge-timeline"),
                                      ("FAST / SLOW TIMELINE", "timing-timeline"))):
        y = 598 + i * 125
        heading(title, 984, y)
        if i == 0:
            sk.number(107, 1760, y - 2, SM, 3, TEXT)
            sk.words(".", 1800, y + 1, 15, TEXT)
            sk.number(407, 1808, y - 2, SM, 1, TEXT)
            sk.words("%", 1825, y + 1, 15, DIM)
        sk.fill(984, y + 32, 876, 83, INK)
        sk.place(ident, 984, y + 32, 876, 83)

    # Supported result actions: replay slots, favourite and the IR entry point.
    sk.fill(0, 988, W, 92, INK)
    sk.fill(0, 988, W, 1, EDGE)
    sk.words("SAVE REPLAY", 40, 1021, 18, TEXT)
    for i, (act, saved) in enumerate(((19, 198), (316, 1198), (317, 1201), (318, 1204))):
        x = 226 + i * 170
        for active, condition in ((False, -saved), (True, saved)):
            art = plate(154, 54, (40, 40, 40), PLATE, BLUE if active else EDGE, 7)
            art.alpha_composite(words(f"SLOT {i + 1}" + (" SAVED" if active else ""),
                                      16, TEXT, art.size, "c"))
            ident = sk.picture(f"replay-save-{i}-{active}",
                               sk.atlas.add(("replay-save", i, active), art), act=act)
            sk.place(ident, x, 1006, 154, 54, op=[condition])
    sk.words("IR RANK", 944, 1011, 14, DIM, op=[51])
    sk.number(179, 944, 1030, MD, 5, TEXT, align=1, op=[51])
    sk.words("BEST RANK", 1114, 1011, 14, DIM, op=[51])
    sk.number(182, 1114, 1030, MD, 5, DIM, align=1, op=[51])
    art = plate(222, 54, (40, 40, 40), PLATE, EDGE, 7)
    art.alpha_composite(words("IR", 21, TEXT, art.size, "c"))
    sk.place(sk.picture("result-ir-button", sk.atlas.add("result-ir-button", art), act=210),
             1658, 1006, 222, 54)
    fav_cells = []
    for i, label in enumerate(("FAVORITE", "FAVORITED", "EXCLUDED")):
        art = plate(222, 54, (40, 40, 40), PLATE, EDGE, 7)
        art.alpha_composite(words(label, 19, TEXT if i == 0 else YELLOW, art.size, "c"))
        fav_cells.append(sk.picture(f"result-fav-{i}", sk.atlas.add(("result-fav", i), art)))
    sk.define("imageset", "result-favorite", ref=90, act=90, images=fav_cells)
    sk.place("result-favorite", 1418, 1006, 222, 54)

    sk.fill(0, 0, W, H, INK, frames=[{"time": 350, "a": 0}])
    sk.fill(0, 0, W, H, INK, a=0, timer=2, frames=[{"time": 500, "a": 255}])
    sk.save(OUT / "result.json", "result-parts.png")


def main():
    build_select()
    make_background()
    build_play7()
    build_decide()
    build_result()
    files = sorted(p for p in OUT.rglob("*") if p.is_file())
    print("\n".join(f"{p.relative_to(OUT)}  {p.stat().st_size // 1024} KB" for p in files))


if __name__ == "__main__":
    main()
