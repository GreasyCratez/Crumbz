#!/usr/bin/env python3
"""Crumbz skin: writes Plugin Skins (TUI.json, Q-Links.json, every PNG) from code, plus screen previews.

The box is a 3D object (handbook references/pedal-3d-process.md): tools/chassis/box_<page>_<state>.png are path-traced
plates of our own model (tools/render_box.py, Blender), one per lighting state. State 0 (dark) is the page background;
the lit keys and buttons are cut out of the lit plates, so a lit key is the real key lit. All print, the display's
picture and the knob pointers are drawn by tools/skin_parts.py. Positions: tools/face_geom.py (screen pixels).

Pages (function keys). Columns are the Q-Link banks, read top to bottom, every one vertical:
  WAVE   F1  the box. Drive Clock Naked Dressed | Freq Q Filter Bit Set | Shape Blend Env Amount Wave On |
             Interval Spread Width Pitch On. The display shows the shaper's picture and the interval.
  DELAY  F2  the same box, the right-hand columns and the display now: Time Feedback Division Delay On |
             Vib Rate Vib Depth Memory Vibrato On
  STEP   F3  the same box: Mode Steps Speed Step On | Glide Swing Hold Step Brain; the display shows the eight steps as
             bars: drag one to set its frequency (green low pass, yellow band pass, red high pass)
  STEPS  F4  every step's Freq, Q and type
  MORE   F5  Attack Release Amount Touch On | Tube Drive Heat Tube On | Tempo Sync Tap | Output Width Engage
  BENT   F6  the circuit-bent board
On the first three pages the eight bit keys (tap: On, Flip, Mute, On ...) and the ten lit buttons are always there.

Usage:  make_skin.py <build/params.json> <out skins dir> [--preview <dir>]
"""
import argparse
import json
import math
import os
import shutil
import sys

from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(os.environ.get("MPC_SDK") or os.path.join(HERE, "..", "..", ".."), "tools"))
from gen_ui import (Obj, obj, dump_json, entry, component_definition, action, knob_filmstrip_data,  # noqa: E402
                    button_data, knob_overlay_data, overlay_component)
import bent_board  # noqa: E402  the BENT page, shared look across the GreasyCratez family
import bent_spec   # noqa: E402  (registers Crumbz's mascot, solder mask and two-column layout)
import face_geom as G  # noqa: E402
import gc_mark  # noqa: E402
import skin_parts as S  # noqa: E402
from skin_parts import INK, SOFT, VALUE, BISCUIT, LCD_TXT, LCD_DIM, LCD_HOT, LX0, LY0, LX1, LY1, Print, argb, rgba  # noqa: E402

S.font_shim(bent_board)
W, HT = G.W, G.H

# ------------------------------------------------------------------------------------------------------------------
# Parameters: a mirror of src/crz_params.h (checked against build/params.json)
# ------------------------------------------------------------------------------------------------------------------
N8 = range(1, 9)
PARAMS = (["Output", "Drive", "Naked", "Dressed", "Clock", "Freq", "Q", "Filter", "Engage"] + ["Bit %d" % i for i in N8] +
          ["Bit Set", "Brain", "Wave On", "Shape", "Blend", "Env Amount", "Delay On", "Time", "Feedback", "Division",
           "Pitch On", "Interval", "Spread", "Step On", "Mode", "Steps", "Speed", "Hold Step", "Glide", "Swing"] +
          ["Step %d Freq" % i for i in N8] + ["Step %d Q" % i for i in N8] + ["Step %d Type" % i for i in N8] +
          ["Vibrato On", "Vib Rate", "Vib Depth", "Touch On", "Attack", "Release", "Touch Amount", "Tube On", "Tube Drive",
           "Heat", "Width", "Memory", "Sync", "Tempo", "Tap", "Step Lamp", "Clip Lamp", "Beat Lamp", "Loop", "Crystal",
           "Cross", "Sag", "Stick", "Bus", "Core", "Bend"])
P = {n: i for i, n in enumerate(PARAMS)}
BOOLS = ["Engage", "Brain", "Wave On", "Delay On", "Pitch On", "Step On", "Vibrato On", "Touch On", "Tube On", "Bend"]
CHOICES, DEFAULTS, DISPLAYS = {}, {}, {}


def H(name):
    return "Parameter %d" % P[name]


# ------------------------------------------------------------------------------------------------------------------
# Pages
# ------------------------------------------------------------------------------------------------------------------
COLS_AB = [["Drive", "Clock", "Naked", "Dressed"], ["Freq", "Q", "Filter", "Bit Set"]]
PAGE_COLS = {
    "WAVE": COLS_AB + [["Shape", "Blend", "Env Amount", "Wave On"], ["Interval", "Spread", "Width", "Pitch On"]],
    "DELAY": COLS_AB + [["Time", "Feedback", "Division", "Delay On"], ["Vib Rate", "Vib Depth", "Memory", "Vibrato On"]],
    "STEP": COLS_AB + [["Mode", "Steps", "Speed", "Step On"], ["Glide", "Swing", "Hold Step", "Brain"]],
    "STEPS": [["Step %d Freq" % i for i in (1, 2, 3, 4)], ["Step %d Q" % i for i in (1, 2, 3, 4)],
              ["Step %d Freq" % i for i in (5, 6, 7, 8)], ["Step %d Q" % i for i in (5, 6, 7, 8)]],
    "MORE": [["Attack", "Release", "Touch Amount", "Touch On"], ["Tube Drive", "Heat", "Tube On"], ["Tempo", "Sync", "Tap"],
             ["Output", "Width", "Engage"]],
}
PAGES = ["WAVE", "DELAY", "STEP", "STEPS", "MORE"]
PLATE = {"WAVE": "face", "DELAY": "face", "STEP": "face", "STEPS": "steps", "MORE": "more"}
BASE_STATE = {"face": 0, "steps": 1, "more": 0}
NAMES = {"Env Amount": "ENV", "Wave On": "WAVE", "Pitch On": "PITCH", "Delay On": "DELAY", "Vibrato On": "VIBRATO",
         "Step On": "STEP", "Hold Step": "HOLD", "Touch On": "TOUCH", "Touch Amount": "AMOUNT", "Tube On": "TUBE",
         "Tube Drive": "DRIVE", "Engage": "BYPASS", "Vib Rate": "RATE", "Vib Depth": "DEPTH"}
for _i in N8:
    NAMES["Step %d Freq" % _i], NAMES["Step %d Q" % _i] = "FREQ", "Q"
LIGHT = {"Brain": ["blue"], "Tap": ["white"], "Engage": ["green", "red"]}
LAMP_OF = {"Tap": "Beat Lamp", "Engage": "Clip Lamp"}


def col_x(key):
    if PLATE[key] == "face":
        return [G.COL_X[c] for c in "ABCD"]
    if key == "STEPS":
        return [G.ST_F, G.ST_Q, G.ST_F + G.ST_HALF, G.ST_Q + G.ST_HALF]
    return list(G.MO_X)


def is_button(p):
    return p in BOOLS or p == "Tap"


def widgets(key):
    """Everything live on a page: pictures and live text first, touch areas and knobs last."""
    pg = PLATE[key]
    wg, top = [], []

    def lamp(param, box, strip, frames, make):
        wg.append(dict(kind="lamp", param=param, x=box[0], y=box[1], cw=box[2], ch=box[3], strip=strip, frames=frames, make=make))

    def text(param, x, y, w, h, size, col, just="horizontallyCentred verticallyCentred"):
        wg.append(dict(kind="text", param=param, x=x, y=y, cw=w, ch=h, size=size, col=col, just=just))

    def button(p, x, y, big, tid):
        cols = LIGHT.get(p, ["amber"]) if not (big and p == "Brain") else ["amber"]      # the plate's big buttons are amber
        lamp(LAMP_OF.get(p, p), S.btn_box(x, y, big), "btn_%s_%s%s.png" % (pg, tid, "" if cols == ["amber"] else "x"), len(cols) + 1,
             lambda: S.btn_strip(pg, x, y, cols, big))
        w, h = (96, 84) if big else (64, 78)
        top.append(dict(kind="button", param=p, x=int(round(x - w / 2)), y=int(round(y - (h / 2 if big else 32))), cw=w, ch=h,
                        tag="big" if big else "button"))

    for c, params in enumerate(PAGE_COLS[key]):
        for r, p in enumerate(params):
            x, y = col_x(key)[c], G.ROW_Y[r]
            if is_button(p):
                button(p, *G.knob_centre(x, r), True, "M%d%d" % (c, r) if pg == "more" else "%s%d" % ("ABCD"[c], r))
                if p != "Tap":
                    text(p, x + 6, y + G.VAL_DY, G.CELL_W - 12, G.VAL_H, 25, VALUE)
            else:
                top.append(dict(kind="knob", param=p, x=x, y=y, cw=G.CELL_W, ch=G.CELL_H))
    if pg == "face":
        for i, p in enumerate(G.BTNS):
            button(p, G.BTN_X[i], G.BTN_Y, False, "k%d" % i)
        for i in range(8):
            p = "Bit %d" % (i + 1)
            lamp(p, S.key_box(G.BIT_X[i], G.BIT_Y, G.BIT_W, G.BIT_H), "bit_%d.png" % (i + 1), 3, lambda i=i: S.bit_strip(i))
            for s in range(3):
                top.append(dict(kind="next", param=p, step=s, n=3, x=int(G.BIT_X[i]), y=G.BIT_Y, cw=G.BIT_W, ch=G.BIT_H))
    pl, pr = (S.PIC_L, S.PIC_Y, S.PIC_W, S.PIC_H), (S.PIC_R, S.PIC_Y, S.PIC_W, S.PIC_H)
    ty, th = LY1 - 64, 44
    lw = LX1 - LX0
    if key == "WAVE":
        lamp("Shape", pl, "lcd_shape.png", 8, S.shape_strip)
        lamp("Interval", pr, "lcd_interval.png", 8, S.interval_strip)
        text("Shape", S.PIC_L, ty, S.PIC_W, th, 42, LCD_TXT)
        text("Interval", S.PIC_R, ty, S.PIC_W, th, 42, LCD_TXT)
    elif key == "DELAY":
        lamp("Feedback", pl, "lcd_echo.png", 21, S.echo_strip)
        lamp("Vib Depth", pr, "lcd_vib.png", 21, S.vib_strip)
        text("Division", S.PIC_L, ty, S.PIC_W // 2, th, 42, LCD_TXT)
        text("Feedback", S.PIC_L + S.PIC_W // 2, ty, S.PIC_W // 2, th, 42, LCD_HOT)
        text("Vib Rate", S.PIC_R, ty, S.PIC_W, th, 42, LCD_TXT)
    elif key == "STEP":
        text("Mode", LX0 + 18, LY0 + 8, 200, 34, 33, LCD_TXT, "left verticallyCentred")
        text("Speed", LX0 + lw // 2 - 90, LY0 + 8, 180, 34, 33, LCD_HOT)
        text("Steps", LX1 - 190, LY0 + 8, 70, 34, 33, LCD_TXT, "right verticallyCentred")
        lamp("Step Lamp", (LX0, S.BAR_Y + S.BAR_H + 26, lw, S.DOT_H), "lcd_dots.png", 9, S.dots_strip)
        lamp("Steps", (LX0, S.BAR_Y + S.BAR_H + 6, lw, 8), "lcd_span.png", 5, S.span_strip)
        for i in range(8):
            for t in range(3):
                top.append(dict(kind="bar", param="Step %d Freq" % (i + 1), x=S.BAR_X[i], y=S.BAR_Y, cw=S.BAR_W, ch=S.BAR_H,
                                strip="lcd_bar_%d.png" % t, frames=S.BAR_F, cond=(t, 3, "Step %d Type" % (i + 1)), make=lambda t=t: S.bar_strip(t)))
    elif key == "STEPS":
        for i in range(8):
            ox, y = G.ST_HALF * (i // 4), G.ROW_Y[i % 4]
            p = "Step %d Type" % (i + 1)
            lamp("Step Lamp", (G.ST_NUM + ox - S.NUM_S // 2, y + G.KNOB_DY - S.NUM_S // 2 + 6, S.NUM_S, S.NUM_S), "num_%d.png" % (i + 1), 9,
                 lambda i=i: S.num_strip(i))
            lamp(p, S.key_box(G.ST_T + ox, y + 19, *G.ST_KEY), "type_%d.png" % (i + 1), 3, lambda i=i: S.type_strip(i))
            for s in range(3):
                top.append(dict(kind="next", param=p, step=s, n=3, x=G.ST_T + ox, y=y + 19, cw=G.ST_KEY[0], ch=G.ST_KEY[1]))
    return wg + top


MORE_TEXT = [("TOUCH FILTER", ["Your playing opens", "the filter. Amount", "under the middle", "closes it instead."]),
             ("TUBE", ["A warm stage before", "the converter. Heat", "leans it to one side:", "even harmonics."]),
             ("TEMPO", ["For the delay and the", "steps. Sync to the", "MPC, or tap twice."]),
             ("OUTPUT", ["Width runs the right", "converter's clock a", "little fast. A red", "bypass light = clip."])]


def draw_page(key):
    pg = PLATE[key]
    im = S.plate(pg, BASE_STATE[pg]).copy()
    p = Print(W, HT)
    for c, params in enumerate(PAGE_COLS[key]):
        for r, q in enumerate(params):
            x, y = col_x(key)[c], G.ROW_Y[r]
            if q != "Tap":
                im.alpha_composite(S.value_slot(G.CELL_W - 12, G.VAL_H), (x + 6, y + G.VAL_DY))
            p.text((x + G.CELL_W / 2, y + G.NAME_DY), NAMES.get(q, q.upper()), 17, INK, track=1.0, weight="ExtraBold")
            if not is_button(q):                                   # the end stops
                cx, cy = G.knob_centre(x, r)
                for a in (-150, 150):
                    t = math.radians(a)
                    p.line([(cx + math.sin(t) * 35, cy - math.cos(t) * 34), (cx + math.sin(t) * 40, cy - math.cos(t) * 39)], SOFT, 2.2)
    if pg == "face":
        ImageDraw.Draw(im).rectangle([LX0 - 1, LY0 - 1, LX1 + 1, LY1 + 1], outline=(20, 21, 25, 255), width=3)      # one even edge to the glass
        wm = S.wordmark(30, BISCUIT)
        im.alpha_composite(wm, (G.MID[0] + 4, 29))
        p.text((G.MID[0] + wm.width + 24, 46), "8 BIT CONVERTER  +  FILTER  +  BRAIN", 16, SOFT, track=1.4, anchor="lm", path=S.FONT_SEMI)
        mw = int(34 * gc_mark.ASPECT)
        gc_mark.stamp(im, G.MID[1] - mw - 4, 27, mw, BISCUIT)
        for i, q in enumerate(G.BTNS):
            p.text((G.BTN_X[i], G.BTN_Y + 41), NAMES.get(q, q.upper()), 15, INK, track=0.2, path=S.FONT_SEMI)
        titles = {"WAVE": ("WAVE", "PITCH"), "DELAY": ("DELAY", "VIBRATO")}.get(key)
        mid = (LX0 + LX1) // 2
        if titles:
            for t, x in zip(titles, (S.PIC_L, S.PIC_R)):
                p.text((x + 4, LY0 + 26), t, 22, LCD_HOT, track=3.0, anchor="lm", weight="ExtraBold")
            p.line([(mid, LY0 + 14), (mid, LY1 - 14)], (52, 64, 86), 1.5)
        else:
            p.text((LX1 - 16, LY0 + 24), "STEPS", 22, LCD_DIM, track=2.0, anchor="rm", weight="ExtraBold")
        if key == "DELAY":
            p.text((S.PIC_L + 130, LY0 + 26), "8 BIT MEMORY", 16, LCD_DIM, track=1.2, anchor="lm", path=S.FONT_SEMI)
    if key == "MORE":
        for x, (t, lines) in zip(G.MO_X, MORE_TEXT):
            tx = x + G.CELL_W + 14
            p.text((tx, G.ROW_Y[0] + 42), t, 18, BISCUIT, track=0.6, anchor="lm", weight="ExtraBold")
            for k, ln in enumerate(lines):
                p.text((tx, G.ROW_Y[0] + 70 + k * 23), ln, 18, SOFT, track=0.2, anchor="lm", path=S.FONT_MED)
        im.alpha_composite(S.wordmark(46, BISCUIT), (G.MO_X[1] + 10, 474))
        gc_mark.stamp(im, 1060, 462, 150, BISCUIT)
    im.alpha_composite(p.flat())
    return im


# ------------------------------------------------------------------------------------------------------------------
# TUI
# ------------------------------------------------------------------------------------------------------------------
def label(colour, height, just="horizontallyCentred verticallyCentred"):
    return obj(("version", 1),
               ("textStyle", obj(("version", 1),
                                 ("font", obj(("version", 1), ("name", "Titillium Web"), ("style", "SemiBold"), ("height", float(height)))),
                                 ("colour", colour), ("justification", just), ("case", "Original"))),
               ("type", "Value"), ("handleName", "Data"))


def focus_child(w, h):
    return entry("focus", "Focus", obj(("version", 1), ("backgroundColour", "18ffffff"), ("outlineColour", "ffffffff"),
                                       ("backgroundInset", 2.0), ("outlineThickness", 1.0)), "0 0 %d %d" % (w, h), "No", "Show", "WhenFocussed")


ACTS = [action("Mouse Down", "Q-Link", "Data", ""), action("Double Click", "Show Overlay", "Data", "knob overlay"),
        action("Enter Pressed", "Show Overlay", "Data", "knob overlay")]
FS = S.FACE_S
KX, KY = (G.CELL_W - FS) // 2, int(round(G.KNOB_DY - S.CAP_UP - FS / 2.0))


def knob_cell():
    w, h = G.CELL_W, G.CELL_H
    return component_definition(ACTS, [
        focus_child(w, h),
        entry("knob", "Knob", knob_filmstrip_data("pointer.png", 127), "%d %d %d %d" % (KX, KY, FS, FS), "No", "Show", "Always"),
        entry("value", "Label", label(argb(VALUE), 25.0), "6 %d %d %d" % (G.VAL_DY, w - 12, G.VAL_H), "No", "Show", "Always")], "00000000")


def children_for(wgs, defs):
    ch = []
    data = obj(("version", 1), ("handleName", "Data"))
    for wd in wgs:
        p, k = wd["param"], wd["kind"]
        remap = [("Data", H(p))]
        bounds = "%d %d %d %d" % (wd["x"], wd["y"], wd["cw"], wd["ch"])
        clear = "clear_%dx%d.png" % (wd["cw"], wd["ch"])
        if k == "button":
            ch.append(entry("%s %s" % (p, wd["tag"]), "Button", button_data(clear, clear, 1, 1), bounds, "No", "Hide", "Always", remap=remap))
        elif k == "next":                                          # a tap on a key in state s writes state s + 1
            ch.append(entry("%s next %d" % (p, wd["step"]), "Button", button_data(clear, clear, (wd["step"] + 1) % wd["n"], wd["n"]), bounds,
                            "No", "Hide", "Always", remap=remap, invalidating=["IndexedEnabling/%d/%d/%s" % (wd["step"], wd["n"], H(p))]))
        elif k == "lamp":
            ch.append(entry("%s %s" % (p, wd["strip"][:-4]), "Image",
                            obj(("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", wd["strip"]), ("numFrames", wd["frames"]),
                                ("handleName", "Data")), bounds, "No", "Hide", "Always", remap=remap))
        elif k == "text":
            ch.append(entry("%s text" % p, "Label", label(argb(wd["col"]), wd["size"], wd["just"]), bounds, "No", "Hide", "Always", remap=remap))
        elif k == "knob":
            if "knob_cell" not in defs:
                defs["knob_cell"] = knob_cell()
            ch.append(entry(p, "knob_cell", data, bounds, "Yes", "Hide", "Always", remap=remap))
        else:                                                      # a bar of the step display
            name = wd["strip"][:-4]
            if name not in defs:
                defs[name] = component_definition(ACTS, [
                    entry("knob", "Knob", knob_filmstrip_data(wd["strip"], wd["frames"], "Vertical"), "0 0 %d %d" % (wd["cw"], wd["ch"]), "No", "Show", "Always"),
                    focus_child(wd["cw"], wd["ch"])], "00000000")
            i, n, q = wd["cond"]
            ch.append(entry("%s %s" % (p, name), name, data, bounds, "Yes", "Hide", "Always", remap=remap,
                            invalidating=["IndexedEnabling/%d/%d/%s" % (i, n, H(q))]))
    return ch


def column_rects(key):
    out = []
    for c, params in enumerate(PAGE_COLS[key]):
        y0 = G.ROW_Y[0] - 4
        h = 97 if params[-1] == "Tap" else G.CELL_H + 4            # TAP has no value slot under it
        out.append("%d %d %d %d" % (col_x(key)[c] - 2, y0, G.CELL_W + 4, G.ROW_Y[len(params) - 1] + h - y0))
    return out


def build_tui():
    defs, tabs = {}, []
    bgc = "ff201c1a"
    for i, key in enumerate(PAGES):
        ch = children_for(widgets(key), defs)
        tabs.append(obj(("version", 1), ("tabName", key), ("fnKeyIndex", i), ("fnKeySubIndex", 0),
                        ("componentDefinition", component_definition([], ch, bgc, bg_image="bg_%s.png" % key.lower())),
                        ("qlinkBoundsData", column_rects(key))))
    all_defs = list(defs.items()) + [("knob overlay", overlay_component("KnobOverlay", knob_overlay_data(False), bgc))]
    bdefs, bchildren, brects = bent_board.tui_page(bent_spec.SPEC, H)
    all_defs.extend(bdefs.items())
    tabs.append(obj(("version", 1), ("tabName", "BENT"), ("fnKeyIndex", 5), ("fnKeySubIndex", 0),
                    ("componentDefinition", component_definition([], bchildren, bgc, bg_image="bg_bent.png")), ("qlinkBoundsData", brects)))
    repl = [obj(("key", H(n)), ("value", list(c))) for n, c in CHOICES.items()]
    repl += [obj(("key", H(n)), ("value", ["Bypass", "Active"] if n == "Engage" else ["Off", "On"])) for n in BOOLS if n not in CHOICES]
    return obj(("pageData", obj(("version", 1),
                                ("componentDefinitions", obj(("version", 2), ("importFiles", []),
                                                             ("localComponentDefinitions", [obj(("key", k), ("value", v)) for k, v in all_defs]))),
                                ("replacementStrings", repl), ("info", obj(("version", 1), ("type", "CompleteDescription"))), ("tabs", tabs))))


def build_qlinks():
    def qmap(cols):
        """Column c of the 4 x 4 grid, read top to bottom (Q-Links 13, 9, 5, 1 for the first)."""
        m = {13 + c - 4 * r: P[p] for c, params in enumerate(cols) for r, p in enumerate(params)}
        return Obj(("Q-Link %d" % q, m.get(q, -1)) for q in range(1, 17))

    cols = [PAGE_COLS[k] for k in PAGES] + [bent_spec.qlink_columns(bent_spec.SPEC)]
    maps = [obj(("Tab", i + 1), ("SubTab", 1), ("Bank Direction", "Column"), ("Q-Links", qmap(c))) for i, c in enumerate(cols)]
    return obj(("version", 4), ("info", obj(("version", 1), ("type", "CompleteDescription"))),
               ("Screen Mode Q-Links", obj(("version", 4), ("map", maps))), ("Program Mode Q-Links", qmap(PAGE_COLS["WAVE"])))


def check_params(path):
    with open(path, encoding="utf-8") as f:
        params = json.load(f)["params"]
    names = [p["name"] for p in params]
    if names != PARAMS:
        bad = [(i, a, b) for i, (a, b) in enumerate(zip(names, PARAMS)) if a != b][:4]
        sys.exit("make_skin: the plugin's parameters (%d) are not the skin's (%d): %s" % (len(names), len(PARAMS), bad))
    for p in params:
        DEFAULTS[p["name"]] = float(p.get("default") or 0.0)
        DISPLAYS[p["name"]] = p.get("display", "")
        if p.get("kind") == "choice" and p.get("choices"):
            CHOICES[p["name"]] = list(p["choices"])


# ------------------------------------------------------------------------------------------------------------------
# Previews: a lit demo state (normalised values)
# ------------------------------------------------------------------------------------------------------------------
DEMO = {"Step Lamp": 3 / 8.0, "Clip Lamp": 0.5, "Beat Lamp": 1.0, "Wave On": 1.0, "Step On": 1.0, "Bit 6": 1.0, "Bit 2": 0.0, "Bit 1": 0.0,
        "Step 3 Type": 0.5, "Step 6 Type": 1.0, "Shape": 2 / 7.0, "Steps": 1.0}


def norm(p):
    return DEMO.get(p, DEFAULTS.get(p, 0.0))


def shown(p):
    if p in DEMO and p in CHOICES:
        return CHOICES[p][int(round(DEMO[p] * (len(CHOICES[p]) - 1)))]
    if p == "Engage":
        return "Active" if norm(p) >= 0.5 else "Bypass"
    if p in BOOLS:
        return "On" if norm(p) >= 0.5 else "Off"
    return DISPLAYS.get(p, "")


def frame(img, p, frames):
    hh, k = img.height // frames, int(round(norm(p) * (frames - 1)))
    return img.crop((0, k * hh, img.width, (k + 1) * hh))


def render_preview(bg, wgs, assets, qrects=()):
    im = bg.copy()
    d = ImageDraw.Draw(im, "RGBA")

    def text(x, y, w, h, s, size, col, just=""):
        f = ImageFont.truetype(S.FONT_SEMI, size)
        ax, an = (x, "lm") if "left" in just else ((x + w, "rm") if "right" in just else (x + w / 2, "mm"))
        d.text((ax, y + h / 2), s, font=f, fill=rgba(col), anchor=an)

    for wd in wgs:
        p, k = wd["param"], wd["kind"]
        if k == "lamp" or (k == "bar" and int(round(norm(wd["cond"][2]) * 2)) == wd["cond"][0]):
            im.alpha_composite(frame(assets[wd["strip"]], p, wd["frames"]), (wd["x"], wd["y"]))
        elif k == "knob":
            im.alpha_composite(frame(assets["pointer.png"], p, 127), (wd["x"] + KX, wd["y"] + KY))
            text(wd["x"], wd["y"] + G.VAL_DY, wd["cw"], G.VAL_H, shown(p), 22, VALUE)
        elif k == "text":
            text(wd["x"], wd["y"], wd["cw"], wd["ch"], shown(p), wd["size"], wd["col"], wd["just"])
    for qr in qrects:
        x, y, w, h = map(int, qr.split())
        d.rounded_rectangle([x, y, x + w, y + h], radius=8, outline=(255, 162, 26, 255), width=2)
    return im


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("params")
    ap.add_argument("out")
    ap.add_argument("--preview")
    a = ap.parse_args()
    check_params(a.params)
    if os.path.isdir(a.out):
        shutil.rmtree(a.out)
    os.makedirs(a.out)
    assets = {}

    def save(name, im):
        assets[name] = im
        im.save(os.path.join(a.out, name), optimize=True)

    save("pointer.png", S.pointer_strip())
    bgs = {}
    for key in PAGES:
        bgs[key] = draw_page(key)
        bgs[key].convert("RGB").save(os.path.join(a.out, "bg_%s.png" % key.lower()), optimize=True)
        for wd in widgets(key):
            if wd.get("make") and wd["strip"] not in assets:
                save(wd["strip"], wd["make"]())
            if wd["kind"] in ("button", "next"):
                n = "clear_%dx%d.png" % (wd["cw"], wd["ch"])
                if n not in assets:
                    save(n, Image.new("RGBA", (wd["cw"], wd["ch"]), (0, 0, 0, 0)))
    bg_bent = bent_board.render_page(bent_spec.SPEC)
    bg_bent.save(os.path.join(a.out, "bg_bent.png"), optimize=True)
    for n, im in bent_board.make_assets(bent_spec.SPEC).items():
        save(n, im)
    for n, fn in (("TUI.json", build_tui), ("Q-Links.json", build_qlinks)):
        with open(os.path.join(a.out, n), "w", encoding="utf-8", newline="\n") as f:
            f.write(dump_json(fn()) + "\n")
    if a.preview:
        os.makedirs(a.preview, exist_ok=True)
        for key in PAGES:
            for suffix, rects in (("", column_rects(key)), (" (clean)", ())):
                render_preview(bgs[key], widgets(key), assets, rects).convert("RGB").save(
                    os.path.join(a.preview, "Crumbz - %s%s.png" % (key, suffix)))
        bent_board.page_with_widgets(bg_bent, bent_spec.SPEC, assets, bent_spec.DEMO).convert("RGB").save(
            os.path.join(a.preview, "Crumbz - BENT.png"))
    total = sum(os.path.getsize(os.path.join(a.out, n)) for n in os.listdir(a.out))
    print("make_skin: %d files, %.1f KB" % (len(os.listdir(a.out)), total / 1024))


if __name__ == "__main__":
    main()
