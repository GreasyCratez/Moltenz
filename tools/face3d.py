"""Moltenz's PEDAL page as a stomp3d scene: the graphite compact pedal (black knob panel with four knobs, two of them
dual concentric, and the rubber treadle), and beside it our control deck (graphite too, four Q-Link columns, the EQ screen
and a short guide). make_skin.py --scene exports it, tools/stomp3d/bake.py bakes it into tools/chassis/. The name's
lettering and the salamander are drawn here.
MIT, (c) 2026 GreasyCratez.
"""
import math
import os
import sys

from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "stomp3d"))
import stomp3d  # noqa: E402
import gc_mark  # noqa: E402
import skin  # noqa: E402

SEMI = os.path.join(HERE, "fonts", "BarlowSemiCondensed-SemiBold.ttf")   # OFL (Barlow)
K = stomp3d.K

HEAD = (36, 8, 332, 226)
BODY = (26, 233, 352, 375)
PAD = (34, 364, 336, 216)
SCREW = (176, 582, 52, 34)
DECK = (400, 8, 854, 612)
SCREEN = (926, 72, 308, 262)                   # x, y, w, h
CARD = (926, 352, 308, 246)

COLS = (472, 590, 708, 826)
ROWS = (118, 250, 382, 508)
NAME_DY, WIN_DY, WIN_W, WIN_H = 45, 72, 100, 27
KNOB, PEDAL_KNOB, OUTER, INNER = 64, 68, 82, 48

# face positions, page pixels (the four knobs of the real face: LEVEL, HIGH/LOW, MIDDLE/MID FREQ, DIST)
XS = (80, 161, 243, 324)
KNOB_Y = 114
PEDAL_KNOBS = (("Level", XS[0], PEDAL_KNOB, "face"), ("High", XS[1], OUTER, "outer"), ("Low", XS[1], INNER, "inner"),
               ("Middle", XS[2], OUTER, "outer"), ("Mid Freq", XS[2], INNER, "inner"), ("Dist", XS[3], PEDAL_KNOB, "face"))
LED_AT = (202, 41)

# the screen: the EQ alone on a log frequency axis
F_LO, F_HI, F_SPLIT = 40.0, 8000.0, 600.0
PLOT = (SCREEN[0] + 10, SCREEN[1] + 36, SCREEN[2] - 20, SCREEN[3] - 70)    # x, y, w, h
SPLIT_W = int(round(PLOT[2] * math.log(F_SPLIT / F_LO) / math.log(F_HI / F_LO)))
DB_TOP, DB_BOT = 24.0, -24.0

ORANGE = (255, 130, 86)          # the orange-red silkscreen, softened
ORANGE_DIM = (176, 92, 62)
BLACK, BLACK_LO = (21, 21, 24), (15, 15, 17)
GRAPHITE, GRAPHITE_LO = (47, 50, 59), (35, 38, 46)
RUBBER = (27, 27, 29)
CREAM = (228, 228, 232)
DIM = (170, 174, 186)


def rr(d, r, rad, inset=0, **kw):
    x, y, w, h = r
    d.rounded_rectangle([x + inset, y + inset, x + w - inset, y + h - inset], radius=max(1, rad - inset), **kw)


def fx_of(f):
    return PLOT[0] + PLOT[2] * math.log(f / F_LO) / math.log(F_HI / F_LO)


def fy_of(db):
    return PLOT[1] + (DB_TOP - db) / (DB_TOP - DB_BOT) * PLOT[3]


# ------------------------------------------------------------------------------------------------------------------
# The name in our own wide squared letters: paths on a grid (x-height top 56, baseline 130), one stroke width
# ------------------------------------------------------------------------------------------------------------------
LETTERS = {   # advance width, [(points, corner radius)]
    "M": (114, [([(10, 130), (10, 18), (104, 18), (104, 130)], 10), ([(57, 18), (57, 96)], 0)]),
    "o": (94, [([(48, 58), (84, 58), (84, 130), (10, 130), (10, 58), (48, 58)], 10)]),
    "l": (42, [([(10, 14), (10, 130), (36, 130)], 7)]),
    "t": (64, [([(18, 30), (18, 130), (58, 130)], 8), ([(4, 58), (54, 58)], 0)]),
    "e": (94, [([(14, 94), (84, 94), (84, 58), (10, 58), (10, 130), (84, 130)], 10)]),
    "n": (94, [([(10, 130), (10, 58), (84, 58), (84, 130)], 10)]),
    "z": (88, [([(10, 58), (80, 58), (10, 130), (82, 130)], 3)]),
}
WORD = "Moltenz"
STROKE, GAP = 19.0, 13.0


def rounded_path(points, r):
    out = [points[0]]
    for i in range(1, len(points) - 1):
        a, b, c = points[i - 1], points[i], points[i + 1]
        def toward(p, q):
            d = math.hypot(q[0] - p[0], q[1] - p[1])
            t = min(r, d / 2) / d
            return (p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t)
        p0, p1 = toward(b, a), toward(b, c)
        out += [((1 - t) ** 2 * p0[0] + 2 * (1 - t) * t * b[0] + t * t * p1[0],
                 (1 - t) ** 2 * p0[1] + 2 * (1 - t) * t * b[1] + t * t * p1[1]) for t in (k / 12 for k in range(13))]
    return out + [points[-1]]


def wordmark(pr, cx, cy, width, colour):
    total = sum(LETTERS[c][0] for c in WORD) + GAP * (len(WORD) - 1)
    s = width / total
    x = cx - width / 2
    y = cy - 73 * s
    for c in WORD:
        w, paths = LETTERS[c]
        for pts, r in paths:
            line = [(x + px * s, y + py * s) for px, py in rounded_path(pts, r)]
            pr.d.line(line, fill=colour + (255,), width=STROKE * s)
        x += (w + GAP) * s
    pr.note(WORD, (cx - width / 2, y + 8 * s, cx + width / 2, y + 140 * s), 60, colour, wide=True)


# ------------------------------------------------------------------------------------------------------------------
# The salamander (our mascot, for the BENT board): seen from above, curled, spotted, at home in the fire
# ------------------------------------------------------------------------------------------------------------------
def salamander(w=128, h=96):
    S = K * w / 128.0
    m = Image.new("L", (int(128 * S), int(96 * S)), 0)
    d = ImageDraw.Draw(m)
    E = lambda cx, cy, r, f=255: d.ellipse([(cx - r) * S, (cy - r) * S, (cx + r) * S, (cy + r) * S], fill=f)  # noqa: E731
    L = lambda pts, wd, f=255: d.line([(x * S, y * S) for x, y in pts], fill=f, width=max(1, int(wd * S)), joint="curve")  # noqa: E731

    def bez(p0, p1, p2, p3, r0, r1):                       # a tapering tube
        for i in range(81):
            t = i / 80
            a, b, c, e = (1 - t) ** 3, 3 * (1 - t) ** 2 * t, 3 * (1 - t) * t * t, t ** 3
            E(a * p0[0] + b * p1[0] + c * p2[0] + e * p3[0], a * p0[1] + b * p1[1] + c * p2[1] + e * p3[1], r0 + (r1 - r0) * t)
    for hip, knee, toe in (((44, 36), (30, 20), (36, 8)), ((40, 48), (22, 58), (10, 52)),
                           ((74, 46), (90, 30), (102, 32)), ((70, 58), (76, 78), (66, 88))):
        L([hip, knee, toe], 7)
        E(knee[0], knee[1], 3.6)
        for a in (-50, 0, 50):
            u = math.atan2(toe[1] - knee[1], toe[0] - knee[0]) + math.radians(a)
            p = (toe[0] + 8 * math.cos(u), toe[1] + 8 * math.sin(u))
            L([toe, p], 2.6)
            E(p[0], p[1], 2.2)
    bez((30, 30), (50, 40), (66, 48), (78, 60), 10, 13)    # body
    bez((78, 60), (96, 78), (120, 70), (118, 50), 13, 1.5)  # the tail curls up
    bez((30, 30), (26, 28), (20, 24), (16, 20), 10, 12)    # head
    E(10, 22, 4.4)                                          # eyes on top of the head
    E(20, 12, 4.4)
    E(10, 22, 2, 0)
    E(20, 12, 2, 0)
    for cx, cy, r in ((36, 34, 3.2), (50, 45, 4), (63, 47, 2.8), (68, 57, 3.8), (84, 65, 4), (98, 72, 3), (109, 68, 2.2)):
        E(cx, cy, r, 0)
    im = Image.new("RGBA", m.size, ORANGE + (0,))
    im.putalpha(m)
    return im


def arrow(d, x, y, col):
    """A left-pointing arrow, tip at x."""
    d.polygon([(x, y), (x + 12, y - 10), (x + 12, y - 4), (x + 27, y - 4), (x + 27, y + 4), (x + 12, y + 4), (x + 12, y + 10)], fill=col + (255,))


def jack_arrow(d, x, y, col, right=True):
    """The little "which ring" sign: a circle with a line running to the right word."""
    s = 1 if right else -1
    d.ellipse([x - 5.5, y - 5.5, x + 5.5, y + 5.5], outline=col + (255,), width=2.0)
    d.ellipse([x - 1.8, y - 1.8, x + 1.8, y + 1.8], fill=col + (255,))
    d.line([(x + 6 * s, y), (x + 17 * s, y)], fill=col + (255,), width=2.0)
    d.polygon([(x + 21 * s, y), (x + 14 * s, y - 4), (x + 14 * s, y + 4)], fill=col + (255,))


def pedal(pr):
    d = pr.d
    pr.text((LED_AT[0], 21), "CHECK", SEMI, 18, CREAM, track=1.4)
    pr.text((XS[0], 56), "LEVEL", SEMI, 19, CREAM, track=.8)
    pr.text(((XS[1] + XS[2]) / 2, 59), "EQUALIZER", SEMI, 17.6, CREAM, track=.8)
    pr.text((XS[3], 56), "DIST", SEMI, 19, CREAM, track=.8)
    for x, (lo, hi) in zip(XS, (("MIN", "MAX"), ("-15", "+15"), ("200", "5k"), ("MIN", "MAX"))):
        for dx, t in ((-20, lo), (20, hi)):
            d.ellipse([x + dx - 3, 153, x + dx + 3, 159], fill=CREAM + (255,))
            pr.text((x + dx, 170), t, SEMI, 17.6, CREAM, track=.2)
    pr.text((XS[1] + 8, 190), "HIGH", SEMI, 18, CREAM, track=.6)
    pr.text((XS[1] + 8, 208), "LOW", SEMI, 18, DIM, track=.6)
    jack_arrow(d, XS[1] - 46, 190, CREAM)
    d.line([(XS[1] - 46, 196), (XS[1] - 46, 208), (XS[1] - 18, 208)], fill=CREAM + (255,), width=2.0)
    pr.text((XS[2] - 6, 190), "MIDDLE", SEMI, 18, CREAM, track=.6)
    pr.text((XS[2] - 6, 208), "MID FREQ", SEMI, 18, DIM, track=.4)
    jack_arrow(d, XS[2] + 55, 190, CREAM, right=False)
    d.line([(XS[2] + 55, 196), (XS[2] + 55, 208), (XS[2] + 34, 208)], fill=CREAM + (255,), width=2.0)
    arrow(d, 44, 262, ORANGE)
    pr.text((80, 262), "OUTPUT", SEMI, 23, ORANGE, track=1.0, anchor="lm")
    pr.text((324, 262), "INPUT", SEMI, 23, ORANGE, track=1.0, anchor="rm")
    arrow(d, 333, 262, ORANGE)
    wordmark(pr, 202, 312, 308, ORANGE)
    # the treadle: our mark pressed into the rubber
    mx, my = PAD[0] + PAD[2] / 2, PAD[1] + PAD[3] / 2
    pr.mark(gc_mark, mx, my, 232, (128, 128, 134))
    m = Image.new("L", (stomp3d.W * K, stomp3d.HT * K), 0)
    g = gc_mark.mask(232 * K)
    m.paste(g, (int(mx * K - g.width / 2), int(my * K - g.height / 2)))
    pr.raise_mask(m, 85)
    rr(d, PAD, 18, 11, outline=(52, 52, 58, 255), width=2.4)
    # thumbscrew ridges
    x, y, w, h = SCREW
    for i in range(7):
        xx = x + 8 + i * (w - 16) / 6
        d.line([(xx, y + 14), (xx, y + h - 5)], fill=(8, 8, 8, 255), width=2.6)


def deck(pr, widgets):
    d = pr.d
    rr(d, DECK, 20, 9, outline=(122, 130, 148, 255), width=1.2)
    for x, t in zip(COLS, ("PLAY", "SHAPE", "MIX", "MORE")):
        pr.text((x, 40), t, SEMI, 19, ORANGE, track=3.0)
        d.line([(x - 50, 40), (x - 38, 40)], fill=ORANGE_DIM, width=1.0)
        d.line([(x + 38, 40), (x + 50, 40)], fill=ORANGE_DIM, width=1.0)
    d.line([(898, 28), (898, 600)], fill=(92, 98, 112), width=1.4)
    pr.text((1080, 27), "CONTROL DECK  (ours)", SEMI, 19, CREAM, track=1.6)
    pr.text((1080, 48), "EQ knobs only. Mid: where lines cross", SEMI, 17.6, DIM, track=.2)
    for w in widgets:
        if w.get("name"):
            pr.text((w["cx"], w["cy"] + NAME_DY + w.get("name_dy", 0)), w["name"], SEMI, 19, CREAM, track=1.0)
    lv = next(w for w in widgets if w["param"] == "Mode" and w["kind"] == "lever")
    pr.text((lv["cx"] - 43, lv["cy"] + 12), "Stock", SEMI, 17.6, DIM, track=.1)
    pr.text((lv["cx"] + 45, lv["cy"] + 12), "Custom", SEMI, 17.6, DIM, track=.1)
    # the screen: grid and frequency names are printed, the curves are live
    x, y, w, h = SCREEN
    d.rounded_rectangle([x, y, x + w, y + h], radius=8, fill=(10, 11, 16, 255))
    for f in (105, 240, 1000, 4700):
        d.line([(fx_of(f), PLOT[1]), (fx_of(f), PLOT[1] + PLOT[3])], fill=(48, 52, 66), width=1.2)
    for db in (15, 0, -15):
        d.line([(PLOT[0], fy_of(db)), (PLOT[0] + PLOT[2], fy_of(db))], fill=(96, 102, 122) if db == 0 else (40, 44, 56), width=1.2)
    for f, t in ((105, "105"), (240, "240"), (1000, "1k"), (4700, "4.7k")):
        pr.text((fx_of(f), y + h - 17), t, SEMI, 18, (168, 174, 192), track=.4)
    pr.text((fx_of(105), y + 18), "LOW", SEMI, 19, ORANGE, track=2.0)
    pr.text((fx_of(900), y + 18), "MID", SEMI, 19, (255, 214, 130), track=2.0)
    pr.text((fx_of(4200), y + 18), "HIGH", SEMI, 19, ORANGE, track=2.0)
    # the guide card
    cx, cy, cw, ch = CARD
    rr(d, CARD, 8, 5, outline=(90, 96, 112, 255), width=1.4)
    rows = (("TIGHT", "trims bass going in"), ("GATE", "hushes the hiss"), ("SUB", "clean lows for 808s"),
            ("BLEND", "dry against pedal"), ("FIZZ", "low-pass on top"), ("STACK", "less hump, for amps"))
    for i, (k, what) in enumerate(rows):
        ry = cy + 28 + i * 38
        pr.text((cx + 16, ry), k, SEMI, 20, (128, 40, 16), track=.6, anchor="lm")
        pr.text((cx + 90, ry), what, SEMI, 19, (24, 24, 30), track=.3, anchor="lm")
        if i:
            d.line([(cx + 16, ry - 19), (cx + cw - 16, ry - 19)], fill=(150, 152, 164), width=1.0)


def build(widgets):
    """widgets = make_skin.page_widgets(): every live control in flat positions."""
    face = dict(shape="dome", height=.48, skirt=(11, 11, 12), cap_color=(36, 36, 41), cap=.66, rough=.30, coat=.6, collar=False)
    outer = dict(shape="spun", height=.24, skirt=(12, 12, 13), cap_color=(44, 44, 50), rough=.34, coat=.45, cuts=1, flutes=56)
    inner = dict(shape="dome", height=.30, skirt=(14, 14, 16), cap_color=(34, 34, 39), cap=.76, rough=.28, coat=.6, lift=.245, flutes=34)
    small = dict(shape="dome", height=.34, skirt=(13, 13, 15), cap_color=(24, 24, 28), cap=.78, rough=.30, coat=.6, collar=True)
    scr = lambda r: [[r[0] + 15, r[1] + 15], [r[0] + r[2] - 15, r[1] + 15], [r[0] + 15, r[1] + r[3] - 15],  # noqa: E731
                     [r[0] + r[2] - 15, r[1] + r[3] - 15]]
    sc = stomp3d.Scene(
        slabs=[dict(id="card", rect=list(CARD), height=.49, radius=9, color=(212, 214, 222), color2=(194, 196, 206), finish="satin", bevel=.022),
               dict(id="pad", rect=list(PAD), height=1.20, radius=20, color=RUBBER, color2=(19, 19, 21), finish="hammer", bevel=.07,
                    finish_opts=dict(rough=.56, coat=0.05, spec=.3, bump=.12, scale=90), ink_glow=.10),
               dict(id="screw", rect=list(SCREW), height=.55, radius=8, color=(36, 36, 40), color2=(24, 24, 27), finish="satin", bevel=.05),
               dict(id="body", rect=list(BODY), height=.92, radius=16, color=GRAPHITE, color2=GRAPHITE_LO, finish="flake", bevel=.085,
                    flake_amount=.10, flake_color=(120, 126, 142), jacks=[[-1, 300], [1, 300]]),
               dict(id="head", rect=list(HEAD), height=.72, radius=16, color=BLACK, color2=BLACK_LO, finish="satin", bevel=.075),
               dict(id="deck", rect=list(DECK), height=.42, radius=22, color=GRAPHITE, color2=GRAPHITE_LO, finish="satin", bevel=.09,
                    screws=[[x - 3 if x < DECK[0] + 40 else x, y + 3 if y > 300 else y] for x, y in scr(DECK)])],
        styles={"face": face, "outer": outer, "inner": inner, "deck": small})
    pr = sc.print
    pedal(pr)
    deck(pr, widgets)
    sc.screen(SCREEN[0] + SCREEN[2] / 2, SCREEN[1] + SCREEN[3] / 2, SCREEN[2], SCREEN[3], (10, 11, 16), bezel=7)
    sc.live("low curve", PLOT[0], PLOT[1], SPLIT_W, PLOT[3])
    sc.live("high curve", PLOT[0] + SPLIT_W, PLOT[1], PLOT[2] - SPLIT_W, PLOT[3])
    skin.scene(sc, [w for w in widgets if w["kind"] != "curve"], SEMI, window=(10, 10, 14), rim=(122, 130, 148), key=(62, 66, 78))
    return sc
