"""Crumbz skin parts, drawn or cut for make_skin.py: the print, the knob pointer, the lit keys and buttons (cut out of the
Blender plates in tools/chassis/), the display's pictures and the wordmark. All artwork is ours."""
import math
import os
import shutil
import tempfile

from PIL import Image, ImageDraw, ImageFilter, ImageFont

import face_geom as G

HERE = os.path.dirname(os.path.abspath(__file__))
FONT_MONT = os.path.join(HERE, "fonts", "Montserrat-VF.ttf")
FONT_SEMI = os.path.join(HERE, "fonts", "BarlowSemiCondensed-SemiBold.ttf")
FONT_MED = os.path.join(HERE, "fonts", "BarlowSemiCondensed-Medium.ttf")
FONT_BLACK = os.path.join(HERE, "fonts", "ArchivoBlack-Regular.ttf")
CHASSIS = os.path.join(HERE, "chassis")

W, HT, SS, PS = G.W, G.H, 4, 3
INK = (238, 230, 214)             # the print on the steel: warm white
SOFT = (176, 170, 160)
VALUE = (255, 226, 170)           # live values in the dark slots
BISCUIT = (232, 208, 164)
LCD_TXT = (206, 226, 255)
LCD_DIM = (110, 132, 168)
LCD_HOT = (255, 178, 48)
TYPE_COL = [(70, 224, 112), (255, 206, 64), (255, 92, 62)]      # low, band, high pass


def font_shim(bent_board):
    """bent_board.py draws its board text in Windows' Bahnschrift and Consolas. Away from Windows those are missing, so
    point the board at stand-ins from tools/fonts and the system; on Windows nothing changes."""
    if os.path.isfile(os.path.join(bent_board.SYS_FONTS, "bahnschrift.ttf")):
        return
    mono = "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf"
    monob = "/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf"
    sub = {"bahnschrift.ttf": FONT_SEMI, "consola.ttf": mono if os.path.isfile(mono) else FONT_MED,
           "consolab.ttf": monob if os.path.isfile(monob) else FONT_SEMI}
    d = tempfile.mkdtemp(prefix="crumbz_fonts_")
    for name, src in sub.items():
        shutil.copyfile(src, os.path.join(d, name))
    bent_board.SYS_FONTS = d


# ---- helpers -------------------------------------------------------------------------------------------------------
_fonts, _plates = {}, {}


def font(path, size, weight=None):
    key = (path, int(round(size)), weight)
    if key not in _fonts:
        f = ImageFont.truetype(path, key[1])
        if weight and path == FONT_MONT:
            f.set_variation_by_name(weight)
        _fonts[key] = f
    return _fonts[key]


def rgba(rgb, a=255):
    return tuple(int(v) for v in rgb[:3]) + (int(a),)


def argb(rgb, a=255):
    return "%02x%02x%02x%02x" % (a, rgb[0], rgb[1], rgb[2])


def mix(c1, c2, t):
    return tuple(int(round(c1[i] + (c2[i] - c1[i]) * t)) for i in range(3))


def down(im, w, h):
    return im.resize((w, h), Image.LANCZOS)


def clear(w, h):
    return Image.new("RGBA", (w, h), (0, 0, 0, 0))


class Print:
    """Everything printed flat, drawn at 3x and reduced."""

    def __init__(self, w, h):
        self.w, self.h = w, h
        self.im = Image.new("RGBA", (w * PS, h * PS), (*INK, 0))
        self.d = ImageDraw.Draw(self.im)

    def text(self, xy, s, size, fill=INK, track=1.0, anchor="mm", path=FONT_MONT, weight="Bold"):
        f = font(path, size * PS, weight)
        widths = [self.d.textlength(ch, font=f) for ch in s]
        total = sum(widths) + track * PS * (len(s) - 1)
        x = xy[0] * PS - (total / 2 if anchor[0] == "m" else total if anchor[0] == "r" else 0)
        for ch, w_ in zip(s, widths):
            self.d.text((x, xy[1] * PS), ch, font=f, fill=rgba(fill), anchor="l" + anchor[1])
            x += w_ + track * PS
        return total / PS

    def line(self, pts, fill=INK, w=2.0):
        self.d.line([(x * PS, y * PS) for x, y in pts], fill=rgba(fill), width=int(round(w * PS)), joint="curve")

    def flat(self):
        return down(self.im, self.w, self.h)


def plate(page, state):
    if (page, state) not in _plates:
        im = Image.open(os.path.join(CHASSIS, "box_%s_%d.png" % (page, state))).convert("RGBA")
        if im.size != (W, HT):
            raise ValueError("chassis plates must be %dx%d" % (W, HT))
        _plates[(page, state)] = im
    return _plates[(page, state)]


def value_slot(w, h):
    big = clear(w * SS, h * SS)
    d = ImageDraw.Draw(big)
    d.rounded_rectangle([0, 0, w * SS - 1, h * SS - 1], radius=6 * SS, fill=(120, 116, 110, 120))
    d.rounded_rectangle([0, 0, w * SS - 1, h * SS - 1 - SS], radius=6 * SS, fill=(10, 10, 12, 255))
    return down(big, w, h)


# ---- the knob pointer ------------------------------------------------------------------------------------------------
FACE_S = 70
CAP_UP = 0.38 * math.sin(math.radians(G.TILT)) * G.PPI        # the cap stands this far above its foot on the screen
SKIRT_UP = 0.335 * math.sin(math.radians(G.TILT)) * G.PPI


def pointer_strip(frames=127, sweep=300.0):
    """A knob's pointer: a dark engraved line on the cap, going on as a white line over the skirt."""
    sy = math.cos(math.radians(G.TILT))
    strip = clear(FACE_S, FACE_S * frames)
    c = FACE_S / 2.0 * SS
    R, Rs, drop = G.CAP_R * SS, G.KNOB_R * 0.985 * SS, (CAP_UP - SKIRT_UP) * SS
    for k in range(frames):
        a = math.radians(-sweep / 2 + sweep * k / (frames - 1))
        ux, uy = math.sin(a), -math.cos(a) * sy
        im = clear(FACE_S * SS, FACE_S * SS)
        lay = clear(FACE_S * SS, FACE_S * SS)

        def stroke(img, r0, r1, w_, col, dx=0.0, dy=0.0):
            d = ImageDraw.Draw(img)
            q = [(c + ux * r + dx, c + uy * r + dy) for r in (r0, r1)]
            d.line(q, fill=col, width=int(w_))
            for s in q:
                d.ellipse([s[0] - w_ / 2, s[1] - w_ / 2, s[0] + w_ / 2, s[1] + w_ / 2], fill=col)

        stroke(lay, R * 0.30, R * 0.92, 4.0 * SS, (255, 255, 255, 130), 1.0 * SS, 1.2 * SS)
        im.alpha_composite(lay)
        stroke(im, R * 0.30, R * 0.92, 4.2 * SS, (30, 24, 20, 255))
        stroke(im, R * 1.13, Rs, 3.4 * SS, (250, 246, 236, 255), 0.0, drop + SS)
        strip.paste(down(im, FACE_S, FACE_S), (0, k * FACE_S))
    return strip


# ---- lit parts, cut out of the plates --------------------------------------------------------------------------------
BTN_COL = {"blue": (70, 150, 255), "amber": (255, 178, 40), "green": (70, 230, 110), "red": (255, 56, 36), "white": (255, 240, 214)}
BTN_PAD, KEY_PAD = 11, 7


def btn_box(x, y, big=False):
    n = int(round(G.BTN_R * (1.35 if big else 1.0) * 1.24 + BTN_PAD))
    return int(round(x - n)), int(round(y - 1.5 - n)), 2 * n, 2 * n


def btn_strip(page, x, y, cols, big=False):
    """A lit button: frame 0 clear (the plate's own dark button shows), then one frame per colour, cut from plate 1, 2."""
    bx, by, w, h = btn_box(x, y, big)
    r = G.BTN_R * (1.35 if big else 1.0)
    strip = clear(w, h * (len(cols) + 1))
    for i, col in enumerate(cols):
        m = Image.new("L", (w * SS, h * SS), 0)
        rr = r * 1.20 * SS
        ImageDraw.Draw(m).ellipse([w * SS / 2 - rr, h * SS / 2 - rr, w * SS / 2 + rr, h * SS / 2 + rr], fill=255)
        crop = plate(page, i + 1).crop((bx, by, bx + w, by + h))
        crop.putalpha(down(m.filter(ImageFilter.GaussianBlur(0.7 * SS)), w, h))
        g = Image.new("L", (w, h), 0)
        ImageDraw.Draw(g).ellipse([w / 2 - r - 4, h / 2 - r - 4, w / 2 + r + 4, h / 2 + r + 4], fill=255)
        glow = Image.new("RGBA", (w, h), (*BTN_COL[col], 0))
        glow.putalpha(g.filter(ImageFilter.GaussianBlur(4.5)).point(lambda v: int(v * 0.62)))
        glow.alpha_composite(crop)
        strip.paste(glow, (0, (i + 1) * h))
    return strip


def key_box(x, y, w, h):
    return int(math.floor(x)) - KEY_PAD, y - KEY_PAD, int(math.ceil(w)) + 2 * KEY_PAD, h + 2 * KEY_PAD + 4


def cut_key(im, box):
    bx, by, w, h = box
    m = Image.new("L", (w * SS, h * SS), 0)
    ImageDraw.Draw(m).rounded_rectangle([3 * SS, 3 * SS, (w - 3) * SS, (h - 4) * SS], radius=6 * SS, fill=255)
    crop = im.crop((bx, by, bx + w, by + h))
    crop.putalpha(down(m.filter(ImageFilter.GaussianBlur(1.2 * SS)), w, h))
    return crop


BIT_WORDS = ["MUTE", "ON", "FLIP"]


def bit_strip(i):
    """Bit i's key: muted (smoked), on (cream), flipped (red), each with its number and state."""
    box = key_box(G.BIT_X[i], G.BIT_Y, G.BIT_W, G.BIT_H)
    w, h = box[2:]
    strip = clear(w, h * 3)
    for s in range(3):
        fr = cut_key(plate("face", s), box) if s else clear(w, h)
        ink = [(176, 172, 168), (44, 34, 24), (255, 244, 232)][s]
        p = Print(w, h)
        p.text((w / 2, h / 2 - 6), str(i + 1), 46, ink, path=FONT_BLACK, weight=None)
        p.text((w / 2, h - 30), BIT_WORDS[s], 16, ink, track=1.2, weight="ExtraBold")
        if i in (0, 7):
            p.text((w / 2, 22), "LSB" if i == 0 else "MSB", 15, ink, track=1.4)
        fr.alpha_composite(p.flat())
        strip.paste(fr, (0, s * h))
    return strip


TYPE_WORDS = ["LOW", "BAND", "HIGH"]


def curve_pts(kind, x, y, w, h):
    """A small filter curve (0 low pass, 1 band pass, 2 high pass) as points in a w x h box."""
    pts = []
    for k in range(41):
        t = k / 40.0
        u = t if kind != 2 else 1 - t
        if kind == 1:
            v = math.exp(-((t - 0.5) / 0.17) ** 2)
        elif u < 0.58:
            v = 0.62 + 0.38 * math.exp(-((u - 0.58) / 0.10) ** 2)
        else:
            v = max(0.0, 1.0 - ((u - 0.58) / 0.34) ** 1.3)
        pts.append((x + t * w, y + h - v * h))
    return pts


def type_strip(i):
    """STEPS page: step i's filter type key."""
    box = key_box(G.ST_T + G.ST_HALF * (i // 4), G.ROW_Y[i % 4] + 19, *G.ST_KEY)
    w, h = box[2:]
    strip = clear(w, h * 3)
    for s in range(3):
        fr = cut_key(plate("steps", s + 1), box)
        ink = (24, 20, 16)
        p = Print(w, h)
        p.text((62, h / 2 - 2), TYPE_WORDS[s], 24, ink, track=0.8, weight="ExtraBold")
        p.line(curve_pts(s, 110, h / 2 - 22, 52, 38), ink, 4.0)
        fr.alpha_composite(p.flat())
        strip.paste(fr, (0, s * h))
    return strip


# ---- the display ---------------------------------------------------------------------------------------------------
LX0, LY0, LX1, LY1 = G.LCD[0] + 8, G.LCD[1] + 8, G.LCD[2] - 8, G.LCD[3] - 8
PIC_W, PIC_H = 318, 128
PIC_Y = LY0 + 48
PIC_L, PIC_R = LX0 + 17, (LX0 + LX1) // 2 + 17


def scope(w, h, traces):
    """A scope picture: each trace = (values -1..1, colour, width)."""
    big = clear(w * SS, h * SS)
    d = ImageDraw.Draw(big)
    for q in range(0, w, 12):
        d.line([(q * SS, h * SS / 2), ((q + 4) * SS, h * SS / 2)], fill=rgba(LCD_DIM, 130), width=SS)
    for vals, col, wd in traces:
        pts = [(6 * SS + i * (w - 12) * SS / (len(vals) - 1), h * SS / 2 - max(-1.05, min(1.05, v)) * (h / 2 - 8) * SS) for i, v in enumerate(vals)]
        glow = clear(w * SS, h * SS)
        ImageDraw.Draw(glow).line(pts, fill=rgba(col, 110), width=int(wd * 2.6 * SS), joint="curve")
        big.alpha_composite(glow.filter(ImageFilter.GaussianBlur(3 * SS)))
        ImageDraw.Draw(big).line(pts, fill=rgba(col), width=int(wd * SS), joint="curve")
    return down(big, w, h)


def stack(frames):
    w, h = frames[0].size
    strip = clear(w, h * len(frames))
    for k, f in enumerate(frames):
        strip.paste(f, (0, k * h))
    return strip


def shape_strip():
    """What each shaper does to a sine: the input dim, the output bright (the first five in the clock's steps)."""
    n, cyc = 640, 4
    ph = [cyc * i / (n - 1.0) for i in range(n)]
    x = [math.sin(2 * math.pi * p) * 0.8 for p in ph]

    def bat(v):
        th = 0.34
        m = math.fmod(abs(v * 1.5) + th, 4 * th) - th
        return math.copysign((2 * th - m if m > th else m) / th * 0.8, v)

    def swap(v):
        c = int(round(v * 127)) & 255
        s = ((c << 4) | (c >> 4)) & 255
        return (s - 256 if s > 127 else s) / 127.0

    outs = [[abs(v) * 1.1 for v in x],
            [max(0.0, v) * 1.1 if int(p) % 2 == 0 else 0.0 for v, p in zip(x, ph)],
            [bat(v) for v in x],
            [(1, -1, 0)[int(p * 2) % 3] * math.tanh(3.2 * abs(v)) for v, p in zip(x, ph)],
            [swap(v) for v in x],
            [1.6 * ((p + 0.5) % 1.0) - 0.8 for p in ph],
            [1.6 * ((p / 2 + 0.5) % 1.0) - 0.8 for p in ph],
            [0.75 if (p / 2) % 1.0 < 0.5 else -0.75 for p in ph]]
    fr = []
    for k, o in enumerate(outs):
        if k < 5:
            o = [round(o[(i // 8) * 8] * 12) / 12.0 for i in range(n)]
        fr.append(scope(PIC_W, PIC_H, [(x, LCD_DIM, 2.0), (o, LCD_HOT, 3.2)]))
    return stack(fr)


INTERVALS = [-24, -12, -7, 0, 3, 4, 7, 12]


def interval_strip():
    """The note played and the note that comes out, as blocks on a ladder with a rung per octave."""
    fr = []
    for st in INTERVALS:
        big = clear(PIC_W * SS, PIC_H * SS)
        d = ImageDraw.Draw(big)

        def yy(s):
            return (44 - s * 3.0) * SS

        for s in range(-24, 13, 12):
            d.line([(14 * SS, yy(s)), ((PIC_W - 14) * SS, yy(s))], fill=rgba(LCD_DIM, 150), width=SS)
        for i in range(8):
            x, on = (26 + i * 34) * SS, i % 2 == 1
            col, s = (LCD_HOT, st) if on else (LCD_TXT, 0)
            if i < 7:
                d.line([(x + 28 * SS, yy(s)), (x + 34 * SS, yy(0 if on else st))], fill=rgba(LCD_DIM, 220), width=SS)
            for o, hh in (((-1.8, 3), (1.8, 3)) if st == 0 and on else ((0, 5),)):
                d.rounded_rectangle([x, yy(s + o) - hh * SS, x + 28 * SS, yy(s + o) + hh * SS], radius=2 * SS, fill=rgba(col))
        fr.append(down(big, PIC_W, PIC_H))
    return stack(fr)


def echo_strip(frames=21):
    """Feedback: how the repeats die away, in blocks."""
    fr = []
    for k in range(frames):
        fb = k / (frames - 1.0)
        big = clear(PIC_W * 2, PIC_H * 2)
        d = ImageDraw.Draw(big)
        d.line([(20, (PIC_H - 8) * 2), ((PIC_W - 10) * 2, (PIC_H - 8) * 2)], fill=rgba(LCD_DIM, 170), width=2)
        for i in range(10):
            lv = 1.0 if i < 2 else fb ** (i - 1)
            col = LCD_TXT if i == 0 else mix((96, 62, 20), LCD_HOT, 0.25 + 0.75 * lv)
            for b in range(int(round(lv * 11))):
                y = PIC_H - 12 - b * 10
                d.rectangle([(16 + i * 29) * 2, (y - 8) * 2, (36 + i * 29) * 2 - 1, y * 2 - 1], fill=rgba(col))
        fr.append(down(big, PIC_W, PIC_H))
    return stack(fr)


def vib_strip(frames=21):
    """Vibrato: a tone whose waves bunch up and spread, and the sweep that does it."""
    n, fr = 900, []
    for k in range(frames):
        dep = k / (frames - 1.0)
        y = [0.62 * math.sin(2 * math.pi * (14.0 * i / n + 1.5 * dep * math.sin(4 * math.pi * i / n))) for i in range(n)]
        e = [0.85 * dep * math.cos(4 * math.pi * i / n) for i in range(n)]
        fr.append(scope(PIC_W, PIC_H, [(y, LCD_HOT, 2.6), (e, LCD_TXT, 2.0)]))
    return stack(fr)


BAR_W, BAR_H, BAR_F = 68, 148, 50
BAR_Y = LY0 + 46
BAR_X = [LX0 + 19 + i * 85 for i in range(8)]
DOT_H = 22


def bar_strip(t):
    """A step's bar: height = cutoff, colour = type."""
    col = TYPE_COL[t]
    fr = []
    n = (BAR_H - 4) // 6
    for k in range(BAR_F):
        im = Image.new("RGBA", (BAR_W, BAR_H), (26, 34, 50, 255))
        d = ImageDraw.Draw(im)
        lit = 1 + int(round((n - 1) * k / (BAR_F - 1.0)))
        for b in range(n):
            y = BAR_H - 3 - b * 6
            if b < lit - 1:
                c = mix(mix(col, (10, 12, 18), 0.45), col, b / float(n))
            else:
                c = mix(col, (255, 255, 255), 0.35) if b == lit - 1 else (40, 50, 70)
            d.rectangle([4, y - 4, BAR_W - 5, y - 1], fill=rgba(c))
        fr.append(im)
    return stack(fr)


def dots_strip():
    """Which step is playing: nine frames, none + eight."""
    w, fr = LX1 - LX0, []
    for k in range(9):
        big = clear(w * SS, DOT_H * SS)
        d = ImageDraw.Draw(big)
        for i in range(8):
            cx, cy = (BAR_X[i] - LX0 + BAR_W / 2) * SS, 11 * SS
            if i == k - 1:
                for g in range(5, 0, -1):
                    r = (5 + g) * SS
                    d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=rgba(mix((12, 14, 20), LCD_HOT, 0.12 * (6 - g))))
                r, c = 6 * SS, (255, 222, 150)
            else:
                r, c = 4 * SS, LCD_DIM
            d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=rgba(c))
        fr.append(down(big, w, DOT_H))
    return stack(fr)


def span_strip():
    """STEPS: a line under the steps in use."""
    w = LX1 - LX0
    strip = clear(w, 8 * 5)
    d = ImageDraw.Draw(strip)
    for k, n in enumerate((2, 3, 4, 6, 8)):
        d.rectangle([BAR_X[0] - LX0, k * 8 + 2, BAR_X[n - 1] - LX0 + BAR_W - 1, k * 8 + 5], fill=rgba(LCD_HOT))
    return strip


NUM_S = 60


def num_strip(i):
    """STEPS page: step i's number, lit while it plays."""
    fr = []
    for k in range(9):
        big = clear(NUM_S * SS, NUM_S * SS)
        c, r, on = NUM_S * SS / 2, 21 * SS, k == i + 1
        if on:
            g = Image.new("RGBA", big.size, (*LCD_HOT, 0))
            m = Image.new("L", big.size, 0)
            ImageDraw.Draw(m).ellipse([c - r * 1.15, c - r * 1.15, c + r * 1.15, c + r * 1.15], fill=200)
            g.putalpha(m.filter(ImageFilter.GaussianBlur(4 * SS)))
            big.alpha_composite(g)
        ImageDraw.Draw(big).ellipse([c - r, c - r, c + r, c + r], fill=rgba((255, 190, 70) if on else (14, 14, 16)),
                                    outline=rgba((255, 226, 160) if on else SOFT), width=int(1.6 * SS))
        im = down(big, NUM_S, NUM_S)
        p = Print(NUM_S, NUM_S)
        p.text((NUM_S / 2, NUM_S / 2), str(i + 1), 24, (30, 22, 10) if on else INK, path=FONT_BLACK, weight=None)
        im.alpha_composite(p.flat())
        fr.append(im)
    return stack(fr)


def wordmark(height, col):
    """CRUMBZ in heavy capitals with square bites out of them and the crumbs lying beside: 8-bit nibbles."""
    k = 4
    f = ImageFont.truetype(FONT_BLACK, int(height * 1.36 * k))
    q = height * k / 9.0                                           # one "pixel"
    m = Image.new("L", (int(f.getlength("CRUMBZ") * 1.1 + 8 * q), int(height * 1.3 * k)), 0)
    d = ImageDraw.Draw(m)
    base, x, xs = height * 1.2 * k, 0.0, []
    for ch in "CRUMBZ":
        xs.append(x)
        d.text((x, base), ch, font=f, fill=255, anchor="ls")
        x += f.getlength(ch) * 1.04
    top = f.getbbox("Z", anchor="ls")[1] + base

    def cells(x0, y0, cs, v):
        for cx, cy in cs:
            d.rectangle([x0 + cx * q, y0 + cy * q, x0 + (cx + 1) * q - 1, y0 + (cy + 1) * q - 1], fill=v)

    zr = xs[5] + f.getbbox("Z", anchor="ls")[2]
    cells(zr - 2 * q, top - q, [(a, 0) for a in range(4)] + [(0, 1), (1, 1), (2, 1), (1, 2), (2, 2)], 0)     # the bite in the Z
    cells(zr - 2 * q, top, [(2.4, 0.1), (4.0, 1.5), (2.7, 2.6)], 255)                                        # its crumbs
    cells(xs[2] + f.getbbox("U", anchor="ls")[0], top - q, [(-1, 0), (0, 0), (1, 0), (0, 1), (1, 1), (0, 2)], 0)   # a nibble at the U
    m = m.crop(m.getbbox())
    m = down(m, max(1, m.width // k), max(1, m.height // k))
    im = Image.new("RGBA", m.size, (*col, 255))
    im.putalpha(m)
    return im
