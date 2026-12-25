#!/usr/bin/env python3
"""Moltenz skin: writes Plugin Skins (TUI.json, Q-Links.json, every PNG) from code, plus screen previews.

The PEDAL page is one 3D scene (tools/face3d.py on the stomp3d kit, tools/stomp3d/README.md): the graphite treadle pedal and
our control deck beside it. The bake is checked in (tools/chassis/), so this script needs only Pillow and numpy.

Two tabs: PEDAL (fnKeyIndex 0) and BENT (fnKeyIndex 1, tools/bent_board.py + tools/bent_spec.py).

Usage:  make_skin.py <build/params.json> <out skins dir> [--preview <dir>] [--scene <dir>] [--marker-font ...]
"""
import argparse
import cmath
import json
import math
import os
import shutil
import sys

from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(os.environ.get("MPC_SDK") or os.path.join(HERE, "..", "..", ".."), "tools"))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "stomp3d"))
from gen_ui import (Obj, obj, dump_json, entry, component_definition,  # noqa: E402
                    knob_overlay_data, menu_overlay_data, overlay_component, knob_filmstrip_data)
import bent_board  # noqa: E402  the BENT page, shared look across the GreasyCratez family
import bent_spec   # noqa: E402
import face3d      # noqa: E402  the PEDAL page as a 3D scene
import stomp3d     # noqa: E402
import skin        # noqa: E402  (tools/stomp3d/skin.py)

CHASSIS = os.path.join(HERE, "chassis")
SEMI = face3d.SEMI
VALUE = (255, 190, 140)
LIT = (255, 66, 50)

# ------------------------------------------------------------------------------------------------------------------
# Parameters: a mirror of src/mz_params.h (checked against build/params.json)
# ------------------------------------------------------------------------------------------------------------------
PARAMS = ["Out Trim", "Level", "High", "Low", "Middle", "Mid Freq", "Dist", "Engage", "Tight", "Gate", "Sub Blend", "Blend",
          "Mode", "Fizz", "Stack", "Howl", "Ring", "Melt", "Wander", "Embers", "Cold Jt", "Clip", "Bend"]
P = {n: i for i, n in enumerate(PARAMS)}
CHOICES = {"Mode": ["Stock", "Custom"], "Clip": ["Si", "LED", "Ge"]}
BOOLS = ["Engage", "Stack", "Bend"]


def H(name):
    return "Parameter %d" % P[name]


DECK_COLS = [["Dist", "Low", "Middle", "High"], ["Mid Freq", "Level", "Tight", "Gate"], ["Sub Blend", "Blend", "Mode", "Fizz"],
             ["Stack", "Out Trim", "Engage"]]
NAMES = {"Dist": "DIST", "Low": "LOW", "Middle": "MIDDLE", "High": "HIGH", "Mid Freq": "MID FREQ", "Level": "LEVEL",
         "Tight": "TIGHT", "Gate": "GATE", "Sub Blend": "SUB BLEND", "Blend": "BLEND", "Mode": "MODE", "Fizz": "FIZZ",
         "Out Trim": "OUT TRIM"}
DEMO_TEXT = {"Dist": "1:00", "Low": "+5 dB", "Middle": "-6 dB", "High": "+4 dB", "Mid Freq": "1.23 kHz", "Level": "12:00",
             "Tight": "20 Hz", "Gate": "-58 dB", "Sub Blend": "Off", "Blend": "100 %", "Fizz": "7.1 kHz", "Out Trim": "+0.0 dB"}
NORM = {"Dist": .6, "Low": .62, "Middle": .3, "High": .6, "Mid Freq": .5, "Level": .5, "Tight": 0.0, "Gate": .35,
        "Sub Blend": 0.0, "Blend": 1.0, "Fizz": .75, "Out Trim": 24.0 / 36.0, "Engage": 1.0, "Stack": 0.0, "Mode": 0.0}
CURVE_N = 21
MID_N = 41


# ------------------------------------------------------------------------------------------------------------------
# The tone-curve screen: the same band-pass sums the plugin solves (src/mz_engine.h, Gyrator), worked out by phasors
# ------------------------------------------------------------------------------------------------------------------
def eq_db(which, knob, f):
    g = 10 ** ((knob * 100 - 50) * 0.4 / 20)
    if which == 0:                                              # LOW: the 105 Hz gyrator
        p = 1j * f / 105.0
        bp = (p / 3.1) / (p * p + p / 3.1 + 1)
        h = 1 + (g - 1) * bp if g >= 1 else 1 / (1 + (1 / g - 1) * bp)
        return 20 * math.log10(abs(h) + 1e-12)
    a, w = math.sqrt(g), 2 * math.pi * 3200.0 / 44100.0          # HIGH: the shelf, the same coefficients as the engine
    cw, sa = math.cos(w), 2 * math.sqrt(a) * math.sin(w) * 0.6
    a0 = (a + 1) - (a - 1) * cw + sa
    b = [a * ((a + 1) + (a - 1) * cw + sa) / a0, -2 * a * ((a - 1) + (a + 1) * cw) / a0, a * ((a + 1) + (a - 1) * cw - sa) / a0]
    d = [1.0, 2 * ((a - 1) - (a + 1) * cw) / a0, ((a + 1) - (a - 1) * cw - sa) / a0]
    z = cmath.exp(-2j * math.pi * f / 44100.0)
    return 20 * math.log10(abs((b[0] + b[1] * z + b[2] * z * z) / (d[0] + d[1] * z + d[2] * z * z)) + 1e-12)


def curve_strip(which):
    """CURVE_N transparent frames of one window: the response at each knob position."""
    S = 4
    px, py, pw, ph = face3d.PLOT
    x0, w = (px, face3d.SPLIT_W) if which == 0 else (px + face3d.SPLIT_W, pw - face3d.SPLIT_W)
    strip = Image.new("RGBA", (w, ph * CURVE_N))
    span = math.log(face3d.F_HI / face3d.F_LO)
    for k in range(CURVE_N):
        im = Image.new("RGBA", (w * S, ph * S), (240, 120, 70, 0))
        d = ImageDraw.Draw(im)
        pts = []
        for i in range(0, w * 2 + 1):
            x = i / 2.0
            f = face3d.F_LO * math.exp(span * (x0 + x - px) / pw)
            db = max(face3d.DB_BOT, min(face3d.DB_TOP, eq_db(which, k / (CURVE_N - 1), f)))
            pts.append((x * S, (face3d.fy_of(db) - py) * S))
        zero = (face3d.fy_of(0) - py) * S
        d.polygon(pts + [(w * S, zero), (0, zero)], fill=(232, 104, 60, 90))
        d.line(pts, fill=(255, 140, 92, 255), width=3 * S, joint="curve")
        strip.paste(im.resize((w, ph), Image.LANCZOS), (0, k * ph))
    return strip


def mid_strip(which):
    """The sweepable middle as two marks that cross at its peak: which 0 = the gain (a dashed level line), which 1 = the
    centre frequency (an upright band from where a boost puts it to where a cut puts it, 4.7 to 6.3 kHz at the top)."""
    S = 4
    px, py, pw, ph = face3d.PLOT
    strip = Image.new("RGBA", (pw, ph * MID_N))
    gold = (255, 214, 130)
    for k in range(MID_N):
        t = k / (MID_N - 1)
        im = Image.new("RGBA", (pw * S, ph * S), gold + (0,))
        d = ImageDraw.Draw(im)
        if which == 0:
            y = (face3d.fy_of((t - .5) * 30) - py) * S
            a, b = (face3d.fx_of(240) - px) * S, (face3d.fx_of(6300) - px) * S
            x = a
            while x < b:
                d.line([(x, y), (min(b, x + 7 * S), y)], fill=gold + (255,), width=2 * S)
                x += 12 * S
        else:
            x0 = (face3d.fx_of(240 * (4700 / 240) ** t) - px) * S
            x1 = (face3d.fx_of(240 * (6300 / 240) ** t) - px) * S
            d.rectangle([x0, ph * S * .09, x1, ph * S], fill=gold + (70,))
            d.line([(x0, ph * S * .09), (x0, ph * S)], fill=gold + (255,), width=2 * S)
        strip.paste(im.resize((pw, ph), Image.LANCZOS), (0, k * ph))
    return strip


# ------------------------------------------------------------------------------------------------------------------
# Layout table
# ------------------------------------------------------------------------------------------------------------------
def words(off, on):
    def draw(d, cx, cy, s, lit):
        f = ImageFont.truetype(SEMI, int(20 * s))
        d.text((cx, cy), on if lit else off, font=f, fill=(255, 240, 222, 255) if lit else (214, 190, 168, 255), anchor="mm")
    return draw


def page_widgets():
    wg = []
    for p, x, size, style in face3d.PEDAL_KNOBS:          # the outer ring comes before its inner knob: the knob is on top
        wg.append(dict(kind="knob", param=p, id=p + " pedal", cx=x, cy=face3d.KNOB_Y, size=size, style=style, wy=None, value=None))
    x, y = face3d.LED_AT
    wg.append(dict(kind="led", param="Engage", id="Engage jewel", cx=x, cy=y, colors=[LIT], r=7.0, strip="led_jewel.png", frames=2))
    for c, col in enumerate(DECK_COLS):
        for r, p in enumerate(col):
            x, y = face3d.COLS[c], face3d.ROWS[r]
            win = dict(wy=y + face3d.WIN_DY, ww=face3d.WIN_W, wh=face3d.WIN_H)
            if p in ("Engage", "Stack"):
                wg.append(dict(kind="button", param=p, deck=c + 1, cx=x, cy=y + 14, w=92, h=68, pad=7, pad_y=8, radius=10,
                               draw=words("ENGAGE", "ON") if p == "Engage" else words("STACK", "STACK ON"),
                               lit=(196, 70, 32), glow=.22, on=p.lower() + "_on.png", off=p.lower() + "_off.png"))
            elif p == "Mode":
                wg.append(dict(kind="lever", param=p, deck=c + 1, name=NAMES[p], cx=x, cy=y + 4, name_dy=12, pos=(-1, 1), s=.86))
            else:
                wg.append(dict(kind="knob", param=p, deck=c + 1, name=NAMES[p], cx=x, cy=y, size=face3d.KNOB, style="deck", **win))
    px, py, pw, ph = face3d.PLOT
    for i, (p, x, w, n) in enumerate((("Low", px, face3d.SPLIT_W, CURVE_N), ("High", px + face3d.SPLIT_W, pw - face3d.SPLIT_W, CURVE_N),
                                      ("Middle", px, pw, MID_N), ("Mid Freq", px, pw, MID_N))):
        wg.append(dict(kind="curve", param=p, id=p + " curve", idx=i, n=n, x=x, y=py, w=w, h=ph, cx=x + w / 2, cy=py + ph / 2))
    return wg


def placed(ch):
    wg = skin.place(ch, page_widgets())
    for w in wg:
        if w["kind"] == "curve":
            w["box"] = [*ch.centred(w["cx"], w["cy"], w["w"], w["h"]), w["w"], w["h"]]
    # the outer rings: the inner knob owns the middle, so an outer ring is a picture (its pointer) plus a touch area of its
    # own under the knob, over its scale and its word (two knobs' touch areas may not overlap)
    for w in wg:
        if w.get("style") == "outer":
            x, y, cw, h = w.pop("cell")
            kx, ky, kw, kh = w.pop("knob")
            inner = next(o for o in wg if o.get("style") == "inner" and o["cx"] == w["cx"])
            top = inner["cell"][1] + inner["cell"][3] + 1
            tx, _, tw, _ = ch.rect(w["cx"] - 40, face3d.KNOB_Y + 30, 80, 10)
            bottom = ch.rect(w["cx"] - 40, 214, 80, 1)[1]
            w.update(kind="ring", box=[x + kx, y + ky, kw, kh], touch=[tx, top, tw, bottom - top])
    # the treadle itself is the footswitch: a clear touch key over the rubber pad
    x, y, w, h = face3d.PAD
    wg.append(dict(kind="stomp", param="Engage", id="treadle", box=ch.rect(x + 6, y + 6, w - 12, h - 12)))
    return wg


def pedal_rects(face):
    return [skin.qrect([w for w in face if w.get("deck") == c + 1], col) for c, col in enumerate(DECK_COLS)]


# ------------------------------------------------------------------------------------------------------------------
# TUI
# ------------------------------------------------------------------------------------------------------------------
def build_tui(face):
    defs = list(skin.defs(face, VALUE).items())
    ch = []
    for w in face:
        remap = [("Data", H(w["param"]))]
        if w["kind"] == "curve":
            img = obj(("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", "curve%d.png" % w["idx"]), ("numFrames", w["n"]),
                      ("handleName", "Data"))
            ch.append(entry(w["id"], "Image", img, "%d %d %d %d" % tuple(w["box"]), "No", "Show", "Always", remap=remap))
        elif w["kind"] == "ring":
            img = obj(("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", w["strip"]), ("numFrames", 127),
                      ("handleName", "Data"))
            ch.append(entry(w["id"] + " mark", "Image", img, "%d %d %d %d" % tuple(w["box"]), "No", "Show", "Always", remap=remap))
            bw, bh = w["touch"][2:]
            defs.append(("cell " + w["id"], component_definition(skin._acts("knob overlay"), [
                skin._focus(bw, bh), entry("knob", "Knob", knob_filmstrip_data("clear127.png", 127), "0 0 %d %d" % (bw, bh), "No", "Show",
                                           "Always")], "00000000")))
            ch.append(entry(w["id"], "cell " + w["id"], obj(("version", 1), ("handleName", "Data")), "%d %d %d %d" % tuple(w["touch"]),
                            "Yes", "Hide", "Always", remap=remap))
        else:
            ch.append(skin.entry_for(w, H, remap))
    bgc = "ff120e0b"
    defs.append(("knob overlay", overlay_component("KnobOverlay", knob_overlay_data(False), bgc)))
    defs.append(("menu overlay", overlay_component("MenuOverlay", menu_overlay_data(), bgc)))
    tabs = [obj(("version", 1), ("tabName", "PEDAL"), ("fnKeyIndex", 0), ("fnKeySubIndex", 0),
                ("componentDefinition", component_definition([], ch, "ff120e0b", bg_image="bg_pedal.png")),
                ("qlinkBoundsData", pedal_rects(face)))]
    bdefs, bchildren, brects = bent_board.tui_page(bent_spec.SPEC, H)
    defs.extend(bdefs.items())
    tabs.append(obj(("version", 1), ("tabName", "BENT"), ("fnKeyIndex", 1), ("fnKeySubIndex", 0),
                    ("componentDefinition", component_definition([], bchildren, "ff120e0b", bg_image="bg_bent.png")),
                    ("qlinkBoundsData", brects)))
    replacements = [obj(("key", H(n)), ("value", list(c))) for n, c in CHOICES.items()]
    replacements += [obj(("key", H(n)), ("value", ["Off", "On"])) for n in BOOLS]
    page = obj(("version", 1),
               ("componentDefinitions", obj(("version", 2), ("importFiles", []),
                                            ("localComponentDefinitions", [obj(("key", k), ("value", v)) for k, v in defs]))),
               ("replacementStrings", replacements),
               ("info", obj(("version", 1), ("type", "CompleteDescription"))),
               ("tabs", tabs))
    return obj(("pageData", page))


def build_qlinks():
    def qmap(groups):
        m = {}
        for c, params in enumerate(groups):
            for r, p in enumerate(params):
                m[13 + c - 4 * r] = P[p]
        return Obj(("Q-Link %d" % q, m.get(q, -1)) for q in range(1, 17))

    entries = [obj(("Tab", 1), ("SubTab", 1), ("Bank Direction", "Column"), ("Q-Links", qmap(DECK_COLS))),
               obj(("Tab", 2), ("SubTab", 1), ("Bank Direction", "Column"),
                   ("Q-Links", qmap(bent_spec.qlink_columns(bent_spec.SPEC))))]
    prog = qmap(DECK_COLS)
    return obj(("version", 4), ("info", obj(("version", 1), ("type", "CompleteDescription"))),
               ("Screen Mode Q-Links", obj(("version", 4), ("map", entries))),
               ("Program Mode Q-Links", prog))


# ------------------------------------------------------------------------------------------------------------------
# Previews
# ------------------------------------------------------------------------------------------------------------------
def render_preview(bg, face, assets, qrects=None):
    im = bg.copy()
    d = ImageDraw.Draw(im, "RGBA")
    fnt = ImageFont.truetype(SEMI, 21)
    for w in face:
        if w["kind"] == "curve":
            fr = stomp3d.frame(assets["curve%d.png" % w["idx"]], int(round(NORM[w["param"]] * (w["n"] - 1))), w["n"])
            im.alpha_composite(fr, tuple(w["box"][:2]))
        elif w["kind"] == "ring":
            fr = stomp3d.frame(assets[w["strip"]], int(round(NORM[w["param"]] * 126)), 127)
            im.alpha_composite(fr, (w["box"][0], w["box"][1]))
        else:
            skin.preview(im, w, assets, NORM.get, DEMO_TEXT.get(w["param"], ""), fnt, VALUE)
    for q in qrects or ():
        x, y, w, h = map(int, q.split())
        d.rounded_rectangle([x, y, x + w, y + h], radius=10, outline=(255, 162, 26, 255), width=3)
    return im


def check_params(params_json):
    with open(params_json, encoding="utf-8") as f:
        params = json.load(f)["params"]
    names = [p["name"] for p in params]
    if names != PARAMS:
        sys.exit("make_skin: the plugin's parameters differ from the skin's list:\n%s\n%s" % (names, PARAMS))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("params")
    ap.add_argument("out")
    ap.add_argument("--preview")
    ap.add_argument("--scene", help="only write the 3D scene for tools/stomp3d/bake.py into this folder")
    ap.add_argument("--marker-font", default="sedgwick", help="sedgwick (ships) or a path to a font for mock-ups only")
    a = ap.parse_args()
    if a.marker_font != "sedgwick":
        bent_board.set_marker_font("slopdogz", a.marker_font)
    check_params(a.params)
    if a.scene:
        face3d.build(page_widgets()).export(a.scene)
        return
    ch = stomp3d.Chassis(CHASSIS)
    face = placed(ch)
    if os.path.isdir(a.out):
        shutil.rmtree(a.out)
    os.makedirs(a.out)
    assets = {}

    def save(name, im):
        assets[name] = im
        im.save(os.path.join(a.out, name), optimize=True)

    white = dict(color=(240, 240, 244), width=4.4, edge=(0, 0, 0, 200), r0=.0, r1=.80)
    ring = dict(color=(240, 240, 244), width=4.4, edge=(0, 0, 0, 200), r0=.66, r1=.90)
    tip = dict(color=(240, 240, 244), width=3.6, edge=(0, 0, 0, 200), r0=.0, r1=.80)
    deck_line = dict(color=(250, 130, 86), width=3.8, edge=None, r0=.12, r1=.74)
    skin.save_parts(ch, [dict(w, kind="knob") if w["kind"] == "ring" else w for w in face if w["kind"] != "curve"], save, {"face": white, "outer": ring, "inner": tip, "deck": deck_line}, SEMI)
    save("clear127.png", Image.new("RGBA", (4, 4 * 127), (0, 0, 0, 0)))
    for i in (0, 1):
        save("curve%d.png" % i, curve_strip(i))
        save("curve%d.png" % (i + 2), mid_strip(i))
    bg_pedal = ch.background()
    bg_pedal.convert("RGB").save(os.path.join(a.out, "bg_pedal.png"), optimize=True)
    bg_bent = bent_board.render_page(bent_spec.SPEC)
    bg_bent.save(os.path.join(a.out, "bg_bent.png"), optimize=True)
    for n, im in bent_board.make_assets(bent_spec.SPEC).items():
        save(n, im)
    with open(os.path.join(a.out, "TUI.json"), "w", encoding="utf-8", newline="\n") as f:
        f.write(dump_json(build_tui(face)) + "\n")
    with open(os.path.join(a.out, "Q-Links.json"), "w", encoding="utf-8", newline="\n") as f:
        f.write(dump_json(build_qlinks()) + "\n")
    if a.preview:
        os.makedirs(a.preview, exist_ok=True)
        render_preview(bg_pedal, face, assets, pedal_rects(face)).convert("RGB").save(os.path.join(a.preview, "Moltenz - PEDAL.png"))
        render_preview(bg_pedal, face, assets).convert("RGB").save(os.path.join(a.preview, "Moltenz - PEDAL (clean).png"))
        bent_board.page_with_widgets(bg_bent, bent_spec.SPEC, assets, bent_spec.DEMO).convert("RGB").save(
            os.path.join(a.preview, "Moltenz - BENT.png"))
    total = sum(os.path.getsize(os.path.join(a.out, n)) for n in os.listdir(a.out))
    print("make_skin: %d files, %.1f KB" % (len(os.listdir(a.out)), total / 1024))


if __name__ == "__main__":
    main()
