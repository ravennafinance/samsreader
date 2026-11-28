#!/usr/bin/env python3
"""Generate the Reading Challenge cat mascot (5 moods) as 1-bit 160x160 bitmaps.

Outputs:
  src/images/ChallengeCat.h                 embedded bitmaps for GfxRenderer::drawImage
  scripts/challenge/preview/cat_<mood>.png  upright previews (as seen in Portrait)
  scripts/challenge/preview/mascot_sheet.png contact sheet (decoded from the header)

Bitmap format (matches src/images/Logo120.h):
  * 1 bit per pixel, row-major, MSB = leftmost pixel, row stride = ceil(w/8) bytes
  * bit 1 = white (paper), bit 0 = black (ink)
  * Stored in *panel-native* orientation: GfxRenderer::drawImage() only moves the
    origin corner and blits bytes unrotated, so for the default Portrait UI the
    upright artwork is rotated 90 degrees counter-clockwise before packing
    (Logo120.h == Logo120.png rotated 90 CCW).

Usage: python3 scripts/challenge/gen_mascot.py   (needs Pillow)
"""
import math
import os
import re

from PIL import Image, ImageDraw

SIZE = 160
SS = 4  # supersampling factor
S = SIZE * SS
LW = 4.0  # main outline width, in final pixels
LW_D = 3.2  # detail line width (whiskers, mouth), final pixels (>=3 after threshold)

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", ".."))
PREVIEW = os.path.join(HERE, "preview")
HEADER = os.path.join(REPO, "src", "images", "ChallengeCat.h")

BLACK, WHITE = 0, 255


# --------------------------------------------------------------------------- primitives
class Pen:
    def __init__(self):
        self.im = Image.new("L", (S, S), WHITE)
        self.d = ImageDraw.Draw(self.im)

    @staticmethod
    def p(pt):
        return (pt[0] * SS, pt[1] * SS)

    def dot(self, c, r, fill=BLACK):
        x, y = self.p(c)
        r *= SS
        self.d.ellipse([x - r, y - r, x + r, y + r], fill=fill)

    def line(self, pts, w=LW, fill=BLACK):
        """Open polyline with round joins and caps."""
        sp = [self.p(q) for q in pts]
        self.d.line(sp, fill=fill, width=int(round(w * SS)), joint="curve")
        for q in (pts[0], pts[-1]):
            self.dot(q, w / 2, fill)
        if len(pts) > 2:
            for q in pts[1:-1]:
                self.dot(q, w / 2 * 0.98, fill)

    def shape(self, pts, w=LW, fill=WHITE, outline=BLACK):
        """Closed polygon: filled, then outlined with round joins."""
        sp = [self.p(q) for q in pts]
        if fill is not None:
            self.d.polygon(sp, fill=fill)
        if w > 0:
            self.line(list(pts) + [pts[0]], w, outline)

    def ellipse(self, c, rx, ry, w=LW, fill=WHITE, outline=BLACK, rot=0.0, n=96):
        self.shape(ellipse_pts(c, rx, ry, rot, n), w, fill, outline)

    def blob(self, c, rx, ry, fill=BLACK, rot=0.0):
        self.shape(ellipse_pts(c, rx, ry, rot), 0, fill)

    def thick_curve(self, pts, outer, inner):
        """Outlined tube (e.g. the tail): black stroke with a white core."""
        self.line(pts, outer, BLACK)
        self.line(pts, inner, WHITE)

    def final(self):
        small = self.im.resize((SIZE, SIZE), Image.LANCZOS)
        return small.point(lambda v: 255 if v >= 140 else 0).convert("1")


def ellipse_pts(c, rx, ry, rot=0.0, n=96, a0=0.0, a1=2 * math.pi):
    cr, sr = math.cos(rot), math.sin(rot)
    out = []
    for i in range(n):
        t = a0 + (a1 - a0) * i / (n - (0 if a1 - a0 < 2 * math.pi else 0))
        x, y = rx * math.cos(t), ry * math.sin(t)
        out.append((c[0] + x * cr - y * sr, c[1] + x * sr + y * cr))
    return out


def arc_pts(c, rx, ry, deg0, deg1, n=40):
    """Points along an ellipse arc; degrees, 0 = +x, 90 = down (screen coords)."""
    return [
        (c[0] + rx * math.cos(math.radians(deg0 + (deg1 - deg0) * i / (n - 1))),
         c[1] + ry * math.sin(math.radians(deg0 + (deg1 - deg0) * i / (n - 1))))
        for i in range(n)
    ]


def bez(*ctrl, n=48):
    """Cubic (or quadratic) Bezier sampled to points."""
    out = []
    for i in range(n):
        t = i / (n - 1)
        pts = list(ctrl)
        while len(pts) > 1:
            pts = [((1 - t) * a[0] + t * b[0], (1 - t) * a[1] + t * b[1]) for a, b in zip(pts, pts[1:])]
        out.append(pts[0])
    return out


def mirror(pts, cx=80):
    return [(2 * cx - x, y) for x, y in pts]


def rot_about(pts, c, deg):
    a = math.radians(deg)
    ca, sa = math.cos(a), math.sin(a)
    return [(c[0] + (x - c[0]) * ca - (y - c[1]) * sa, c[1] + (x - c[0]) * sa + (y - c[1]) * ca) for x, y in pts]


# --------------------------------------------------------------------------- the cat
HEAD_C = (80, 64)
HEAD_RX, HEAD_RY = 41, 34
EYE_L, EYE_R = (64, 63), (96, 63)


def ear_pts(droop=0.0):
    """Left ear (outer rounded triangle). droop in degrees rotates it outward/down."""
    base_in, tip, base_out = (70, 36), (46, 13), (42, 52)
    # soften the tip with a small curve
    pts = bez(base_out, (41, 30), (43, 16), tip, n=16)[:-1]
    pts += bez(tip, (52, 14), (62, 24), base_in, n=16)
    return droop_xf(pts, droop)


def inner_ear_pts(droop=0.0):
    pts = bez((52, 40), (49, 30), (49, 25), (50, 22), n=12)
    pts += bez((50, 22), (56, 25), (60, 30), (62, 34), n=12)
    return droop_xf(pts, droop)


def droop_xf(pts, droop):
    """Rotate the ear outward about a pivot buried inside the head, sinking it a bit."""
    pts = rot_about(pts, (64, 50), -droop)
    return [(x, y + droop * 0.12) for x, y in pts]


def draw_ears(pen, droop=0.0):
    for side in (False, True):
        o = ear_pts(droop)
        i = inner_ear_pts(droop)
        if side:
            o, i = mirror(o), mirror(i)
        pen.shape(o)
        pen.line(i, LW_D)


def draw_head(pen):
    pen.ellipse(HEAD_C, HEAD_RX, HEAD_RY)
    # forehead tabby marks - three short strokes, the middle one longest
    pen.line([(80, 32), (80, 40)], LW_D)
    pen.line([(71, 33.5), (72.5, 39.5)], LW_D)
    pen.line([(89, 33.5), (87.5, 39.5)], LW_D)


def draw_nose_whiskers(pen, mouth=True):
    # rounded little nose
    pen.shape([(76, 72), (84, 72), (80, 77)], 2.6, fill=BLACK)
    # whiskers
    for dy, ang in ((0, -6), (5, 6)):
        pen.line([(47, 76 + dy), (30, 74 + dy + ang * 0.9)], LW_D * 0.95)
        pen.line([(113, 76 + dy), (130, 74 + dy + ang * 0.9)], LW_D * 0.95)


def mouth_w(pen, y=78, wid=7.5, depth=4.5):
    pen.line(arc_pts((80 - wid / 2, y), wid / 2, depth, 0, 180, 20), LW_D)
    pen.line(arc_pts((80 + wid / 2, y), wid / 2, depth, 0, 180, 20), LW_D)


def blush(pen, y=74):
    for cx in (54, 106):
        for k in (-4, 0, 4):
            pen.line([(cx + k + 1.5, y - 2.5), (cx + k - 1.5, y + 2.5)], 2.8)


def draw_body(pen, tail="up"):
    # tail first (behind body)
    if tail == "up":
        pen.thick_curve(bez((104, 140), (140, 140), (146, 104), (128, 88)), 13, 13 - 2 * LW)
    elif tail == "wrap":
        pen.thick_curve(bez((100, 146), (128, 150), (138, 132), (126, 118)), 13, 13 - 2 * LW)
    elif tail == "flat":
        pen.thick_curve(bez((104, 146), (124, 152), (136, 152), (146, 140)), 13, 13 - 2 * LW)
    # body: pear shape
    body = bez((80, 88), (112, 88), (118, 120), (114, 140))
    body += bez((114, 140), (110, 154), (96, 154), (80, 154))[1:]
    body += mirror(body[::-1])[1:]
    pen.shape(body)
    # chest fluff line
    pen.line(bez((70, 104), (74, 110), (78, 106), (80, 112), n=20) + bez((80, 112), (82, 106), (86, 110), (90, 104), n=20)[1:], LW_D)


def draw_feet(pen):
    for cx in (66, 94):
        pen.ellipse((cx, 150), 11, 7)
        pen.line([(cx - 3, 147), (cx - 3, 152)], 2.6)
        pen.line([(cx + 3, 147), (cx + 3, 152)], 2.6)


def ground(pen, x0=28, x1=132):
    pen.line([(x0, 157.5), (x1, 157.5)], LW_D)


# --------------------------------------------------------------------------- props
def sparkle(pen, c, r, w=LW_D):
    x, y = c
    k = r * 0.28
    pts = [(x, y - r), (x + k, y - k), (x + r, y), (x + k, y + k), (x, y + r), (x - k, y + k), (x - r, y), (x - k, y - k)]
    pen.shape(pts, 0, fill=BLACK)


def heart(pen, c, s, fill=BLACK):
    x, y = c
    pts = bez((x, y + s), (x - 1.4 * s, y), (x - 1.0 * s, y - 1.2 * s), (x, y - 0.45 * s), n=24)
    pts += bez((x, y - 0.45 * s), (x + 1.0 * s, y - 1.2 * s), (x + 1.4 * s, y), (x, y + s), n=24)[1:]
    pen.shape(pts, 0, fill=fill)


def open_book(pen, c, w=27, h=19):
    """Open book seen from the front, spine at c[0]."""
    x, y = c
    left = [(x, y - h / 2 + 3), (x - w, y - h / 2), (x - w, y + h / 2), (x, y + h / 2 + 3)]
    pen.shape(left)
    pen.shape(mirror(left, x))
    # text lines
    for i, dy in enumerate((-2, 5)):
        pen.line([(x - w + 8, y + dy), (x - 7, y + dy + 1.5)], 2.8)
        pen.line([(x + 7, y + dy + 1.5), (x + w - 8 - 6 * i, y + dy)], 2.8)


def standing_book(pen, x, y, w, h, lean=6):
    """Closed hardcover standing on the ground, leaning toward the cat."""
    piv = (x, y + h)  # bottom-left corner rests on the ground
    R = lambda pts: rot_about(pts, piv, lean)
    # page block peeking out above/right of the cover
    pen.shape(R([(x + 5, y - 3), (x + w + 2, y - 3), (x + w + 2, y + h - 2), (x + 5, y + h - 2)]))
    pen.line(R([(x + 8, y - 0.2), (x + w - 1, y - 0.2)]), 2.4)
    # cover
    pen.shape(R([(x, y), (x + w, y), (x + w, y + h), (x, y + h)]))
    pen.shape(R([(x, y), (x + 6, y), (x + 6, y + h), (x, y + h)]), 0, fill=BLACK)  # spine band
    # title lines
    pen.line(R([(x + 11, y + 11), (x + w - 5, y + 11)]), LW_D)
    pen.line(R([(x + 11, y + 18), (x + w - 9, y + 18)]), LW_D)
    heart(pen, R([(x + 3 + w / 2, y + 31)])[0], 4.2)


def zed(pen, c, s, w=LW_D):
    x, y = c
    pen.line([(x - s, y - s), (x + s, y - s), (x - s, y + s), (x + s, y + s)], w)


def cloud(pen, c, k=1.0):
    """Puffy cloud with a flat bottom, outlined as a single merged silhouette."""
    x, y = c
    P = lambda dx, dy: (x + dx * k, y + dy * k)
    puffs = [(P(-12, 3), 8.5 * k, 7.5 * k), (P(12, 3), 8.5 * k, 7.5 * k), (P(-3, -3), 10 * k, 9.5 * k), (P(8, -1), 7.5 * k, 7 * k)]
    rect = [P(-12, 1), P(12, 1), P(12, 10.5), P(-12, 10.5)]
    h = LW / 2
    for col, d in ((BLACK, h), (WHITE, -h)):
        for pc, rx, ry in puffs:
            pen.blob(pc, rx + d, ry + d, fill=col)
        pen.shape([(rect[0][0], rect[0][1]), (rect[1][0], rect[1][1]), (rect[2][0], rect[2][1] + d), (rect[3][0], rect[3][1] + d)], 0, fill=col)


def raindrop(pen, c, s=3.0):
    x, y = c
    pts = [(x, y - 2.2 * s)] + arc_pts((x, y), s, s, -30, 210, 24)
    pen.shape(pts, 0, fill=BLACK)


# --------------------------------------------------------------------------- eyes
def eyes_open(pen, r=6.5, look=(0, 0)):
    for e in (EYE_L, EYE_R):
        c = (e[0] + look[0], e[1] + look[1])
        pen.blob(c, r * 0.92, r)
        pen.dot((c[0] + r * 0.32, c[1] - r * 0.38), r * 0.33, WHITE)


def eyes_happy_arcs(pen):
    for e in EYE_L, EYE_R:
        pen.line(arc_pts((e[0], e[1] + 3), 7, 7, 200, 340, 24), LW)


def eyes_sleepy(pen):
    for e in EYE_L, EYE_R:
        # heavy lid: a flat line with a small bit of eye peeking out below
        pen.shape(arc_pts((e[0], e[1] + 1), 6.5, 4.5, 0, 180, 24), 0, fill=BLACK)
        pen.line([(e[0] - 8, e[1] + 1), (e[0] + 8, e[1] + 1)], LW)


def eyes_sad(pen):
    for e in EYE_L, EYE_R:
        c = (e[0], e[1] + 2)
        pen.blob(c, 6.2, 7.2)
        pen.dot((c[0] + 2, c[1] - 2.6), 2.2, WHITE)
        pen.dot((c[0] - 2.2, c[1] + 3), 1.2, WHITE)
    # worried brows, high at the middle
    pen.line([(57, 52), (70, 48)], LW_D)
    pen.line([(103, 52), (90, 48)], LW_D)


# --------------------------------------------------------------------------- moods
def base(pen, ear_droop=0.0, tail="up", feet=True):
    draw_body(pen, tail)
    if feet:
        draw_feet(pen)
    draw_ears(pen, ear_droop)
    draw_head(pen)
    draw_nose_whiskers(pen)


def mood_thriving():
    pen = Pen()
    base(pen, tail="up")
    eyes_happy_arcs(pen)
    # big open grin with tongue
    grin = arc_pts((80, 80), 10, 9, 0, 180, 32)
    pen.shape([(70, 80)] + grin + [(90, 80)], LW_D, fill=BLACK)
    pen.blob((80, 86.5), 5, 2.8, fill=WHITE)
    blush(pen, 75)
    # open book held up in front of the chest, paws gripping the sides
    open_book(pen, (80, 121), 31, 25)
    pen.ellipse((50, 112), 7, 8)
    pen.ellipse((110, 112), 7, 8)
    # sparkles
    sparkle(pen, (20, 30), 9)
    sparkle(pen, (140, 22), 7)
    sparkle(pen, (147, 64), 5)
    sparkle(pen, (14, 72), 5.5)
    return pen.final()


def mood_happy():
    pen = Pen()
    base(pen, tail="up")
    eyes_open(pen, 7)
    mouth_w(pen, 78, 8, 4.5)
    blush(pen, 75)
    heart(pen, (138, 30), 8)
    heart(pen, (124, 14), 4.5)
    return pen.final()


def mood_waiting():
    pen = Pen()
    base(pen, tail="wrap")
    eyes_open(pen, 6.5, look=(-1.5, 1))
    # small neutral mouth
    pen.line(bez((76, 81), (78, 83), (82, 83), (84, 81), n=12), LW_D)
    # closed book resting beside the cat, ready to be picked up
    standing_book(pen, 12, 104, 27, 44)
    # patient "..." thought dots
    for i, x in enumerate((128, 138, 148)):
        pen.dot((x, 34), 3)
    return pen.final()


def mood_tired():
    pen = Pen()
    base(pen, ear_droop=14, tail="flat")
    eyes_sleepy(pen)
    # yawn
    pen.ellipse((80, 85), 6, 6.8, LW_D, fill=BLACK)
    pen.blob((80, 89), 3.2, 1.8, fill=WHITE)
    # Z z z drifting up-right
    zed(pen, (136, 44), 6.5, LW)
    zed(pen, (148, 27), 4.8, LW_D)
    zed(pen, (153, 12), 3.4, 2.8)
    return pen.final()


def mood_sad():
    pen = Pen()
    base(pen, ear_droop=40, tail="flat")
    eyes_sad(pen)
    # frown
    pen.line(arc_pts((80, 87), 7, 4.5, 200, 340, 24), LW_D)
    # tear
    raindrop(pen, (57, 79), 3.0)
    # rain cloud
    cloud(pen, (126, 13), 0.82)
    for x, y in ((112, 30), (124, 32), (136, 30)):
        raindrop(pen, (x, y), 2.9)
    return pen.final()


MOODS = [
    ("Thriving", mood_thriving),
    ("Happy", mood_happy),
    ("Waiting", mood_waiting),
    ("Tired", mood_tired),
    ("Sad", mood_sad),
]


# --------------------------------------------------------------------------- packing
def pack(img):
    """Upright 1-bit image -> panel-native bytes (rotate 90 CCW, MSB first, 1=white)."""
    native = img.convert("L").transpose(Image.Transpose.ROTATE_90)
    w, h = native.size
    stride = (w + 7) // 8
    px = native.load()
    out = bytearray(stride * h)
    for y in range(h):
        for x in range(w):
            if px[x, y] >= 128:
                out[y * stride + x // 8] |= 0x80 >> (x % 8)
    return bytes(out)


def unpack(data, w, h):
    """Inverse of pack(): returns the upright image."""
    stride = (w + 7) // 8
    im = Image.new("L", (w, h), 0)
    px = im.load()
    for y in range(h):
        for x in range(w):
            if (data[y * stride + x // 8] >> (7 - x % 8)) & 1:
                px[x, y] = 255
    return im.transpose(Image.Transpose.ROTATE_270).convert("1")


def c_array(name, data, per_line=19):
    lines = []
    for i in range(0, len(data), per_line):
        lines.append("    " + ", ".join("0x%02x" % b for b in data[i:i + per_line]))
    return "static const uint8_t %s[] = {\n%s};\n" % (name, ",\n".join(lines))


def write_header(blobs):
    parts = [
        "#pragma once\n#include <cstdint>\n\n",
        "// Reading Challenge cat mascot, generated by scripts/challenge/gen_mascot.py - do not edit.\n",
        "// Image dimensions: %dx%d each, 1bpp, MSB first, 1 = white, 0 = black.\n" % (SIZE, SIZE),
        "// Stored panel-native like Logo120.h (upright art rotated 90 CCW) for\n",
        "// renderer.drawImage(ChallengeCatX, x, y, CHALLENGE_CAT_SIZE, CHALLENGE_CAT_SIZE) in Portrait.\n",
        "constexpr int CHALLENGE_CAT_SIZE = %d;\n\n" % SIZE,
    ]
    for name, data in blobs:
        parts.append(c_array("ChallengeCat" + name, data))
        parts.append("\n")
    with open(HEADER, "w") as f:
        f.write("".join(parts).rstrip("\n") + "\n")


def read_header():
    src = open(HEADER).read()
    res = {}
    for m in re.finditer(r"ChallengeCat(\w+)\[\]\s*=\s*\{([^}]*)\}", src):
        res[m.group(1)] = bytes(int(x, 16) for x in re.findall(r"0x[0-9a-fA-F]{2}", m.group(2)))
    return res


def contact_sheet(images, scale=2, pad=16, label_h=22):
    from PIL import ImageFont
    n = len(images)
    cw = SIZE * scale
    sheet = Image.new("L", (pad + n * (cw + pad), pad + cw + label_h + pad), 255)
    d = ImageDraw.Draw(sheet)
    try:
        font = ImageFont.load_default(size=16)
    except TypeError:
        font = ImageFont.load_default()
    for i, (name, im) in enumerate(images):
        x = pad + i * (cw + pad)
        sheet.paste(im.convert("L").resize((cw, cw), Image.NEAREST), (x, pad))
        d.rectangle([x - 1, pad - 1, x + cw, pad + cw], outline=170)
        d.text((x + cw // 2, pad + cw + 4), name, fill=0, font=font, anchor="ma")
    return sheet


def main():
    os.makedirs(PREVIEW, exist_ok=True)
    rendered = [(name, fn()) for name, fn in MOODS]
    for name, im in rendered:
        im.save(os.path.join(PREVIEW, "cat_%s.png" % name.lower()))
    write_header([(name, pack(im)) for name, im in rendered])

    # round-trip check: decode the header we just wrote and compare pixel-exact
    decoded = read_header()
    sheet_imgs = []
    for name, im in rendered:
        data = decoded[name]
        assert len(data) == SIZE * SIZE // 8, (name, len(data))
        back = unpack(data, SIZE, SIZE)
        diff = sum(1 for a, b in zip(back.convert("L").tobytes(), im.convert("L").tobytes()) if a != b)
        assert diff == 0, "%s: %d px differ after round trip" % (name, diff)
        sheet_imgs.append((name, back))
    contact_sheet(sheet_imgs).save(os.path.join(PREVIEW, "mascot_sheet.png"))
    print("wrote", HEADER, "and previews in", PREVIEW, "(round-trip OK)")


if __name__ == "__main__":
    main()
