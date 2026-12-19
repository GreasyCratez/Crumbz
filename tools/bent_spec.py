"""bent_spec.py - Crumbz's BENT page: the converter board after a circuit bender got to it (drawn by tools/bent_board.py,
the family's shared board; this file only says what is on Crumbz's board).

The board: an input amp with the clipper diodes, the 8-bit ADC, a latch that holds its eight data lines, the DAC, a
crystal and divider for the sample clock, and the filter chip. The bends:
  LOOP     a wire from the DAC's output back to the ADC's input  -> the converter eats its own crumbs (only while you play)
  CRYSTAL  the clock crystal swapped for a drifting RC           -> the sample clock wanders by octaves
  CROSS    data lines 8 and 5, 7 and 3 swapped                   -> the wave folds and tears at the wrong places
  SAG      a resistor in the supply                              -> loud notes starve the converter: squash, then dropouts
  STICK    the latch's strobe line half lifted                   -> the DAC misses ticks and holds the last value
  BUS      the latch's output enable floating                    -> the previous code still on the bus, ORed into the new one
  CORE     a second chip piggybacked on the converter            -> Stock, Nibble (4 bits), Twin (two clocks at once)
  BEND     the toggle that switches all of it in (down = the stock box)
Tan solder mask, a bitten square biscuit in the copper, REV GC-95.

Q-Links in COLUMNS (the house direction): left column (bank 1) Loop, Crystal, Cross, Sag; right column (bank 2) Stick,
Bus, Core, BEND.
"""

import bent_board as bb

# ---- Crumbz's own mascot (added to the shared board's tables at import)
_mascot_mask = bb.mascot_mask


def _biscuit_mask(kind, x, y, s=1.0):
    """A square biscuit with eight holes, a bite out of its corner and three crumbs."""
    if kind != "biscuit":
        return _mascot_mask(kind, x, y, s)
    from PIL import Image, ImageDraw
    m = Image.new("L", (bb.W * bb.K, bb.H * bb.K), 0)
    d = ImageDraw.Draw(m)
    K = bb.K

    def R(a, b, c, e, r, fill):
        d.rounded_rectangle([(x + a * s) * K, (y + b * s) * K, (x + c * s) * K, (y + e * s) * K], radius=r * s * K, fill=fill)

    def E(a, b, r, fill):
        d.ellipse([(x + (a - r) * s) * K, (y + (b - r) * s) * K, (x + (a + r) * s) * K, (y + (b + r) * s) * K], fill=fill)

    for k in range(7):                          # the wavy rim
        for a, b in ((20 + k * 20, 20), (20 + k * 20, 140), (20, 20 + k * 20), (140, 20 + k * 20)):
            E(a, b, 12, 255)
    R(16, 16, 144, 144, 6, 255)
    R(26, 26, 134, 134, 4, 0)
    R(32, 32, 128, 128, 3, 255)
    for j in range(2):
        for i in range(4):
            E(47 + i * 22, 64 + j * 32, 5, 0)
    for a, b, r in ((146, 12, 26), (122, 8, 15), (150, 40, 15)):
        E(a, b, r, 0)
    for a, b, q in ((152, 22, 9), (170, 6, 7), (168, 34, 5)):
        R(a, b, a + q, b + q, 1, 255)
    return m, [], []


bb.mascot_mask = _biscuit_mask
bb.MASKS["gingerbread"] = dict(sub=(40, 21, 10), pour=(104, 60, 28), hi=(124, 74, 36), hi2=(156, 98, 52), hatch=(150, 92, 48),
                               panel=(24, 13, 6), line=(240, 220, 190), dim=(232, 208, 172), edge=(26, 13, 5), bevel=(138, 84, 42))

# ---- the two-column layout (registered into the shared board at import) --------------------------------------
COL_X = (40, 962)                 # left / right column of panels
ROW_Y = (44, 186, 328, 470)       # the four panels of a column, top to bottom


def _slot_box(row, col):
    return COL_X[row], ROW_Y[col], bb.SLOT_W, bb.SLOT_H


def _qlink_rects():
    return ["%d %d %d %d" % (x - 6, ROW_Y[0] - 6, bb.SLOT_W + 12, ROW_Y[3] + bb.SLOT_H - ROW_Y[0] + 12) for x in COL_X]


bb.slot_box = _slot_box
bb.qlink_rects = _qlink_rects
bb.SLOT_X = list(COL_X)


_control_layout = bb.control_layout


def _layout_48(ctl, row, col):
    """The CORE segments at 50 px tall (the shared board draws them 40 px, under the 48 px touch minimum)."""
    out = _control_layout(ctl, row, col)
    for wd in out:
        if wd["kind"] == "bseg":
            wd["y"] -= 3
            wd["h"] = 50
    return out


bb.control_layout = _layout_48


def qlink_columns(spec):
    """The two Q-Link banks as columns, top to bottom (parameter names)."""
    return [[c["param"] for c in spec["top"]], [c["param"] for c in spec["bottom"]]]


LPAD = bb.SLOT_W + 14
RPAD = -14


def lpad(k):
    return (COL_X[0] + LPAD, ROW_Y[k] + bb.SLOT_H + 14)


def rpad(k):
    return (COL_X[1] + RPAD, ROW_Y[k] - 14)


# ---- the parts -------------------------------------------------------------------------------------------------
IN = (410, 120)          # input amp
DIO = (520, 120)         # the clipper diodes
ADC = (640, 150)         # the 8-bit converter
LATCH = (640, 262)       # holds the eight lines (CROSS, STICK, BUS)
DAC = (640, 374)         # and back
XTAL = (850, 120)        # the crystal (CRYSTAL)
DIV = (840, 220)         # the clock divider
VCF = (440, 374)         # the filter chip
REG = (820, 330)         # the supply (SAG)
RSAG = (770, 420)        # the resistor put in it


def parts(d, lyr):
    _ = lyr
    bb.dip(d, IN[0], IN[1], 8, 80, 36, ["OP AMP"], print_size=12)
    bb.silk_text(d, (IN[0] - 46, IN[1] - 44), "U1", 13)
    bb.ceramic(d, DIO[0], DIO[1], 8, "D1")
    bb.silk_text(d, (DIO[0] - 18, DIO[1] + 16), "CLIP", 12)
    bb.dip(d, ADC[0], ADC[1], 14, 150, 48, ["8 BIT ADC", "PARALLEL"], print_size=13)
    bb.silk_text(d, (ADC[0] - 98, ADC[1] - 14), "U2", 14)
    bb.dip(d, LATCH[0], LATCH[1], 14, 150, 44, ["OCTAL LATCH", "D1 - D8"], print_size=12)
    bb.silk_text(d, (LATCH[0] - 98, LATCH[1] - 14), "U3", 14)
    bb.dip(d, DAC[0], DAC[1], 14, 150, 44, ["8 BIT DAC"], print_size=13)
    bb.silk_text(d, (DAC[0] - 98, DAC[1] - 14), "U4", 14)
    bb.crystal(d, XTAL[0], XTAL[1], "30.00")
    bb.silk_text(d, (XTAL[0] - 30, XTAL[1] - 34), "Y1", 13)
    bb.dip(d, DIV[0], DIV[1], 8, 96, 40, ["CLOCK", "DIVIDER"], print_size=12)
    bb.dip(d, VCF[0], VCF[1], 8, 100, 40, ["VCF", "12 DB"], print_size=12)
    bb.silk_text(d, (VCF[0] - 56, VCF[1] - 46), "U5", 13)
    bb.electrolytic(d, REG[0], REG[1], 20, "220u", col=(30, 30, 34))
    bb.silk_text(d, (REG[0] + 26, REG[1] - 18), "5V", 12)
    bb.resistor(d, RSAG[0], RSAG[0] + 70, RSAG[1])


def on_tape(d, lyr):
    _ = lyr
    # CORE: three taped jumpers (Stock, Nibble, Twin)
    for x, label, col in ((640, "STK", (30, 60, 140)), (724, "NIB", (220, 110, 40)), (808, "TWN", (200, 60, 50))):
        bb.film_box(d, x, 540, 46, 24, label, col)
        bb.leads(d, (x - 12, 552), (x - 16, 564), 2)
        bb.leads(d, (x + 12, 552), (x + 16, 564), 2)


PRODUCT = "Crumbz"
TABS = ["WAVE", "DELAY", "STEP", "STEPS", "MORE", "BENT"]
ACTIVE = 5
DEMO = {"Loop": (0.25, "25 %"), "Crystal": (0.4, "40 %"), "Cross": (0.0, "Off"), "Sag": (0.3, "30 %"),
        "Stick": (0.0, "Off"), "Bus": (0.45, "45 %"), "Core": (2, ""), "Bend": (1, "")}


def _knob(param, pad, to):
    left = pad[0] < 600
    return dict(kind="knob", param=param, name=param, pad_dx=LPAD if left else RPAD, to=to, path=bb.route_hv(pad, to))


SPEC = dict(
    mask="gingerbread",
    title="CRUMBZ",
    rev="REV GC-95",
    mascot=("biscuit", 350, 466, 0.62),
    seed=95,
    top=[
        _knob("Loop", lpad(0), (IN[0] - 40, IN[1] + 24)),
        _knob("Crystal", lpad(1), (XTAL[0] - 10, XTAL[1] + 30)),
        _knob("Cross", lpad(2), (LATCH[0] - 70, LATCH[1] + 26)),
        dict(_knob("Sag", lpad(3), (RSAG[0], RSAG[1])), path=[lpad(3), (352, 576), (756, 576), (770, 562), (RSAG[0], RSAG[1])]),
    ],
    bottom=[
        _knob("Stick", rpad(0), (LATCH[0] + 70, LATCH[1] - 24)),
        _knob("Bus", rpad(1), (LATCH[0] + 60, LATCH[1] + 26)),
        dict(kind="seg", param="Core", name="Core", options=["Stock", "Nibble", "Twin"]),
        dict(kind="toggle", param="Bend", name="BEND"),
    ],
    traces=[
        [(IN[0] + 42, IN[1]), (DIO[0] - 8, DIO[1])],
        [(DIO[0] + 8, DIO[1]), (560, DIO[1]), (560, ADC[1])],
        [(XTAL[0], XTAL[1] + 20), (XTAL[0], DIV[1] - 22)],
        [(DIV[0] - 50, DIV[1]), (730, DIV[1]), (730, ADC[1])],
        [(DAC[0] - 78, DAC[1]), (VCF[0] + 52, VCF[1])],
        [(REG[0], REG[1] + 22), (REG[0], RSAG[1])],
    ] + [[(ADC[0] - 60 + i * 20, ADC[1] + 26), (ADC[0] - 60 + i * 20, LATCH[1] - 24)] for i in range(7)]
      + [[(LATCH[0] - 60 + i * 20, LATCH[1] + 24), (LATCH[0] - 60 + i * 20, DAC[1] - 24)] for i in range(7)],
    parts=parts,
    tape=[(724, 544, 262, 46, 0.8, 90), (REG[0] + 10, REG[1] + 34, 84, 24, -4.0, 18)],
    on_tape=on_tape,
    wires=[
        ((DAC[0] - 60, DAC[1] + 24), (520, 440), (350, 300), (IN[0] - 30, IN[1] + 22), (240, 200, 40)),            # LOOP
        ((LATCH[0] + 60, LATCH[1] - 24), (760, 200), (760, 320), (DAC[0] + 60, DAC[1] - 22), (226, 60, 60)),       # CROSS
        ((LATCH[0] + 40, LATCH[1] - 24), (700, 190), (780, 260), (DAC[0] + 40, DAC[1] - 22), (236, 236, 236)),     # CROSS
    ],
    leads=[],
    glue=[(XTAL[0], XTAL[1], 24, 20), (RSAG[0] + 35, RSAG[1], 44, 20)],
    kapton=[(LATCH[0] + 30, LATCH[1] + 34, 56, 14, 6, 21)],
    notes=[
        (738, 52, "crystal pulled", 18, -3),
        (428, 262, "lines crossed", 18, -3),
        (790, 452, "supply starved", 18, 2),
        (396, 208, "dac into adc", 18, -2),
        (640, 500, "piggyback chip", 19, -2, bb.PAINT_RED),
        (466, 486, "crumbs everywhere", 18, -4),
    ],
    arrows=[],
    skulls=[(1150, 120, 10)],
    stars=[(372, 52), (944, 440)],
    tag=(856, 480),
    legend=(360, 590),
)
