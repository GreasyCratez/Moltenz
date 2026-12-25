"""bent_spec.py - Moltenz's BENT page: the metal box board after a bender got to it.

Drawn by tools/bent_board.py (the family's shared board). This file only says what is on this board.
Slag (blue-black) solder mask with hot orange lettering, a salamander in the copper, REV GC-128.

Q-Links in two columns (one per side), registered here at import so bent_board.py stays the shared one.
"""
import bent_board as bb

bb.MASKS.setdefault("slag", dict(sub=(9, 12, 22), pour=(26, 34, 58), hi=(42, 52, 82), hi2=(62, 74, 110),
                                 hatch=(84, 96, 138), panel=(8, 9, 16), line=(255, 196, 158),
                                 dim=(236, 150, 108), edge=(5, 6, 12), bevel=(56, 66, 100)))

_mascot_mask = bb.mascot_mask


def _salamander_mask(kind, x, y, s=1.0):
    """The salamander, pressed into the copper."""
    if kind != "salamander":
        return _mascot_mask(kind, x, y, s)
    from PIL import Image
    import face3d
    m = Image.new("L", (bb.W * bb.K, bb.H * bb.K), 0)
    a = face3d.salamander(128).getchannel("A")
    a = a.resize((int(128 * s * bb.K), int(96 * s * bb.K)), Image.LANCZOS)
    m.paste(a, (int(x * bb.K), int(y * bb.K)))
    return m, [], []


bb.mascot_mask = _salamander_mask

COL_X = (40, 962)
ROW_Y = (44, 186, 328, 470)


def _slot_box(row, col):
    return COL_X[row], ROW_Y[col], bb.SLOT_W, bb.SLOT_H


def _qlink_rects():
    return ["%d %d %d %d" % (x - 6, ROW_Y[0] - 6, bb.SLOT_W + 12, ROW_Y[3] + bb.SLOT_H - ROW_Y[0] + 12) for x in COL_X]


_layout = bb.control_layout


def _control_layout(ctl, row, col):
    out = _layout(ctl, row, col)
    for wd in out:
        if wd["kind"] == "bseg":                                  # the shared board's 40 px segments: finger size
            wd.update(y=wd["y"] - 4, h=48)
    return out


bb.control_layout = _control_layout
bb.slot_box = _slot_box
bb.qlink_rects = _qlink_rects
bb.SLOT_X = list(COL_X)


def qlink_columns(spec):
    return [[c["param"] for c in spec["top"]], [c["param"] for c in spec["bottom"]]]


LPAD = bb.SLOT_W + 14
RPAD = -14


def lpad(k):
    return (COL_X[0] + LPAD, ROW_Y[k] + bb.SLOT_H + 14)


def rpad(k):
    return (COL_X[1] + RPAD, ROW_Y[k] - 14)


POTS_Y = 78
POTS_X = (444, 562, 680, 798)
Q = ((420, 230), (530, 230))                       # the two transistor stages
IC1, IC2 = (690, 238), (812, 238)                  # the clipper op-amp and the gyrator op-amp
GE, SI = (600, 478), (720, 478)
CAPS = ((420, 470), (776, 418))
BATT = (866, 440)


def _transistor(d, x, y, label):
    bb.silk_text(d, (x - 12, y + 30), label, 13, bold=True)
    for dx in (-13, 0, 13):
        bb.solder_joint(d, x + dx, y + 17, 4.6)
    d.pieslice([bb.P(x - 23), bb.P(y - 23), bb.P(x + 23), bb.P(y + 23)], 140, 400, fill=(20, 20, 22), outline=(70, 68, 72), width=bb.PW(1.4))
    bb.silk_text(d, (x - 16, y - 12), "NPN", 12)


def parts(d, lyr):
    _ = lyr
    for x, lab in zip(POTS_X, ("LEVEL", "H/L", "M/MF", "DIST")):
        bb.pot(d, x, POTS_Y, 22, "")
        bb.silk_text(d, (x + 28, POTS_Y - 30), lab, 12)
    for (x, y), lab in zip(Q, ("Q1", "Q2")):
        _transistor(d, x, y, lab)
    for (x, y), lab in ((IC1, "U1 GAIN"), (IC2, "U2 EQ")):
        bb.dip(d, x, y, 4, 74, 42)
        bb.silk_text(d, (x - 34, y + 46), lab, 12, bold=True)
    for (x, y), lab in ((GE, "D1 D2"), (SI, "D3 D4")):
        col = (214, 96, 40)
        bb.glass_diode(d, x, y, col, (20, 20, 20), 40, 14)
        bb.glass_diode(d, x, y + 22, col, (20, 20, 20), 40, 14)
        bb.silk_text(d, (x - 26, y - 28), lab, 12)
    bb.electrolytic(d, CAPS[0][0], CAPS[0][1], 17, "1u")
    bb.film_box(d, CAPS[1][0], CAPS[1][1], 54, 28, "105Hz", (70, 40, 110))
    bb.resistor(d, 450, 570, 160)
    bb.resistor(d, 770, 890, 160)
    bb.battery_9v(d, BATT[0] - 40, BATT[1], 130, 72)
    bb.silk_text(d, (BATT[0] - 12, BATT[1] - 20), "BT1  9V", 13, bold=True)


def _k(col, k, param, name, to):
    pad = lpad(k) if col == 0 else rpad(k)
    return dict(kind="knob", param=param, name=name, pad_dx=LPAD if col == 0 else RPAD, to=to, path=bb.route_hv(pad, to))


SPEC = dict(
    mask="slag",
    title="MOLTENZ",
    rev="REV GC-128",
    mascot=("salamander", 548, 278, 1.45),
    seed=128,
    top=[
        _k(0, 0, "Howl", "Howl", (Q[0][0] - 24, Q[0][1] - 10)),
        _k(0, 1, "Ring", "Ring", (Q[0][0] - 26, Q[0][1] + 14)),
        _k(0, 2, "Melt", "Melt", (Q[0][0] - 20, Q[0][1] + 60)),
        _k(0, 3, "Wander", "Wander", (CAPS[0][0] - 24, CAPS[0][1])),
    ],
    bottom=[
        dict(kind="knob", param="Embers", name="Embers", pad_dx=RPAD, to=(POTS_X[3] + 30, 112),
             path=[rpad(0), (928, rpad(0)[1]), (906, 52), (906, 112), (890, 128), (860, 128), (844, 112), (POTS_X[3] + 30, 112)]),
        _k(1, 1, "Cold Jt", "Cold Joint", (IC2[0] + 38, IC2[1])),
        dict(kind="seg", param="Clip", name="Clip", options=["Si", "LED", "Ge"]),
        dict(kind="toggle", param="Bend", name="BEND"),
    ],
    traces=[
        [(POTS_X[0], POTS_Y + 26), (POTS_X[0], 150), (Q[0][0], 150), (Q[0][0], Q[0][1] - 24)],
        [(Q[0][0] + 13, Q[0][1] + 17), (Q[1][0] - 30, Q[1][1] + 17), (Q[1][0] - 13, Q[1][1] + 17)],
        [(Q[1][0] + 13, Q[1][1] + 17), (Q[1][0] + 60, 280), (IC1[0] - 70, 280), (IC1[0] - 40, IC1[1] + 10)],
        [(POTS_X[1], POTS_Y + 26), (POTS_X[1], 160), (IC2[0] - 20, 160), (IC2[0] - 20, IC2[1] - 24)],
        [(POTS_X[2], POTS_Y + 26), (POTS_X[2], 176), (IC2[0] + 10, 176), (IC2[0] + 10, IC2[1] - 24)],
        [(GE[0], GE[1] - 40), (GE[0], 440), (IC1[0] - 20, 440), (IC1[0] - 20, IC1[1] + 30)],
        [(SI[0], SI[1] - 40), (SI[0], 455), (IC2[0] - 20, 455), (IC2[0] - 20, IC2[1] + 30)],
    ],
    parts=parts,
    tape=[(Q[1][0], Q[1][1] - 20, 74, 18, -9, 120)],
    wires=[((Q[0][0] + 10, Q[0][1] - 18), (Q[0][0] + 80, Q[0][1] - 90), (IC2[0] - 120, IC2[1] - 90), (IC2[0] - 8, IC2[1] - 22), (240, 112, 64))],
    leads=[],
    glue=[(660, 500, 16, 10)],
    kapton=[],
    sticker=(850, 384),
    notes=[
        (350, 112, "patched back in", 18, -4),
        (428, 322, "make it sing", 18, 4),
        (432, 372, "let it melt", 18, -3),
        (868, 212, "drifting", 18, 4),
        (884, 236, "humps", 18, 4),
        (840, 292, "feed the fire", 18, -4),
        (428, 420, "cold joint", 18, -3),
        (618, 514, "swap the diodes", 18, 3),
        (868, 514, "flip it", 20, -5),
    ],
    arrows=[[(922, 525), (938, 521), (950, 510)]],
    skulls=[(934, 344, 10)],
    stars=[(750, 124)],
    tag=(592, 118),
    legend=(560, 558),
)

PRODUCT = "Moltenz"
TABS = ["PEDAL", "BENT"]
ACTIVE = 1
DEMO = {"Howl": (0.0, "Off"), "Ring": (0.3, "30 %"), "Melt": (0.45, "45 %"), "Wander": (0.25, "25 %"),
        "Embers": (0.55, "55 %"), "Cold Jt": (0.0, "Off"), "Clip": (0.0, "Si"), "Bend": (1, "")}
