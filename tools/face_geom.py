"""Crumbz face geometry, shared by the 3D bake (render_box.py) and the skin (make_skin.py). No dependencies.

Everything is in MPC screen pixels (1280 x 628). The bake looks at the box through an orthographic camera tilted 10
degrees, at 100 px to the inch, set so that a point on the box's top face lands exactly on its screen pixel: the print
can be drawn flat by make_skin.py and still sit on the metal.

The box: a wide black steel desktop unit on the butcher-block desk. Left, two columns of knobs (converter and levels;
filter and bit set). Middle, eight big keys for the bits, the display, the row of lit buttons. Right, two columns of
knobs that belong to whatever the display shows. Positions and artwork are ours; what is where follows the hardware
(bits over the display, effect buttons under it, the display's own knobs on its right).
"""
W, H = 1280, 628
PPI = 100.0
TILT = 10.0
BOX = (20, 16, 1260, 572)             # the top face
BOX_H = 1.45                          # inches

ROW_Y = (25, 161, 297, 433)           # cell tops
CELL_W, CELL_H = 116, 130
NAME_DY, KNOB_DY, VAL_DY, VAL_H = 10, 55, 97, 28
KNOB_R = 30.0                         # skirt radius, px
CAP_R = 22.5
COL_X = {"A": 27, "B": 149, "C": 1015, "D": 1137}     # cell lefts on the face pages

MID = (281, 999)                      # the middle block
BIT_Y, BIT_H, BIT_W = 72, 106, 80
BIT_X = [MID[0] + 4 + i * (718 - 8 - BIT_W) / 7.0 for i in range(8)]     # key lefts
LCD = (281, 196, 999, 464)            # the glass
BTN_Y, BTN_R = 506, 20.0
BTNS = ["Brain", "Wave On", "Pitch On", "Delay On", "Step On", "Vibrato On", "Touch On", "Tube On", "Tap", "Engage"]
BTN_X = [317 + i * 71.8 for i in range(10)]

# STEPS: two halves of four rows: number lamp, Freq, Q, type key
ST_HALF = 606
ST_NUM, ST_F, ST_Q, ST_T = 84, 132, 266, 408     # lamp centre, cell left, cell left, key left
ST_KEY = (166, 92)
# MORE: four blocks
MO_X = (52, 358, 664, 970)
MO_ROWS = (4, 3, 3, 3)


def knob_centre(x, row):
    return x + CELL_W / 2.0, ROW_Y[row] + KNOB_DY


def page_parts(page):
    """(knob centres with ids, round buttons with ids, keys with ids) for a page's plate."""
    knobs, btns, keys = [], [], []
    if page == "face":
        for c, x in COL_X.items():
            for r in range(4):
                (btns if c in "CD" and r == 3 else knobs).append(("%s%d" % (c, r), *knob_centre(x, r)))
        btns += [("k%d" % i, x, BTN_Y) for i, x in enumerate(BTN_X)]
        keys = [("bit%d" % (i + 1), x, BIT_Y, BIT_W, BIT_H) for i, x in enumerate(BIT_X)]
    elif page == "steps":
        for i in range(8):
            ox, r = ST_HALF * (i // 4), i % 4
            knobs.append(("F%d" % (i + 1), *knob_centre(ST_F + ox, r)))
            knobs.append(("Q%d" % (i + 1), *knob_centre(ST_Q + ox, r)))
            keys.append(("T%d" % (i + 1), ST_T + ox, ROW_Y[r] + 19, *ST_KEY))
    elif page == "more":
        for c, x in enumerate(MO_X):
            for r in range(MO_ROWS[c]):
                (btns if r == MO_ROWS[c] - 1 else knobs).append(("M%d%d" % (c, r), *knob_centre(x, r)))
    return knobs, btns, keys
