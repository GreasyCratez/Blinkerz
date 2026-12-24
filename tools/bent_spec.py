"""bent_spec.py - Blinkerz's BENT page: the filter pedal's board after a circuit bender got to it (drawn by
tools/bent_board.py, the family's shared board; this file only says what is on this board).

The board as we imagine it (nobody has published the real one): the controller that runs the patterns (U1) with its
crystal (Y1), the pattern memory (U2), the eight band-pass sections (U3, U4: two quad op-amps) and their eight envelope
lamps, the supply (C9) and the clock jack (J3). The bends:
  STUMBLE  the step counter's clock bounced  -> it reads a step back, or trips twice
  BIT ROT  the pattern memory's data lines   -> lamps flip
  ADDR     an address line pulled            -> a slice of some other pattern
  STARVE   a resistor in the supply          -> the envelopes turn short and slow, the level sags
  SQUEAL   the band-passes' feedback wired up -> they ring and whistle
  CROSS    the output fed back to the centres -> the filters chase the sound
  CAPS     the filter capacitors swapped      -> STOCK / BIG (an octave down) / TINY (an octave up)
  BEND     the toggle that switches all of it in (down = the stock pedal)
Near-black olive mask with yellow-green silk, a firefly in a jam jar in the copper, REV GC-107.

Q-Links in COLUMNS: left column Stumble, Bit Rot, Addr, Starve; right column Squeal, Cross, Caps, BEND.
The two-column layout, the mask and the firefly are registered here at import, so bent_board.py stays byte-identical to
the family's master.
"""

import math

import bent_board as bb

# ---- Blinkerz's own mask and mascot (added to the shared board's tables at import)
bb.MASKS.setdefault("firefly", dict(sub=(17, 20, 11), pour=(38, 44, 22), hi=(50, 58, 30), hi2=(72, 84, 42),
                                    hatch=(66, 76, 40), panel=(10, 12, 7), line=(214, 236, 120), dim=(190, 210, 108),
                                    edge=(8, 10, 4), bevel=(66, 76, 38)))

_mascot_mask = bb.mascot_mask


def _jar_mask(kind, x, y, s=1.0):
    """A firefly in a jam jar: a screw lid with air holes, the glass, the bug with its lit tail, a few blinks."""
    if kind != "firefly jar":
        return _mascot_mask(kind, x, y, s)
    from PIL import Image, ImageDraw
    m = Image.new("L", (bb.W * bb.K, bb.H * bb.K), 0)
    d = ImageDraw.Draw(m)
    extras, dots = [], []

    def T(px, py):
        return (x + px * s, y + py * s)

    def ell(cx, cy, rx, ry, fill=255):
        (ax, ay) = T(cx, cy)
        bb._ell(d, ax, ay, rx * s, ry * s, fill)

    def poly(points, fill=255):
        d.polygon(bb.pts([T(*q) for q in points]), fill=fill)

    def rr(x0, y0, x1, y1, r, fill=255):
        k = bb.K
        a, b = T(x0, y0), T(x1, y1)
        d.rounded_rectangle([a[0] * k, a[1] * k, b[0] * k, b[1] * k], radius=r * s * k, fill=fill)

    # the lid, ridged, with three air holes
    rr(52, 6, 184, 46, 7)
    for i in range(8):
        rr(64 + 15 * i, 30, 69 + 15 * i, 46, 2, 0)
    for cx in (88, 118, 148):
        ell(cx, 18, 5, 4, 0)
    rr(62, 52, 174, 68, 5)                                     # the neck
    # the glass: a thick outline
    rr(30, 72, 206, 298, 40)
    rr(40, 82, 196, 288, 32, 0)
    # the firefly: head, body, wings, the striped lit tail
    ell(108, 146, 17, 16)
    ell(126, 172, 22, 27)
    for ex, ey in ((101, 142), (116, 137)):
        ell(ex, ey, 4, 4, 0)
    ell(160, 144, 30, 14)
    ell(154, 126, 12, 27)
    ell(140, 208, 27, 30)
    for yy in (201, 214):
        rr(110, yy, 170, yy + 4, 2, 0)
    for a0, a1 in (((98, 134), (80, 108)), ((110, 131), (106, 102))):
        extras.append(([T(*a0), T(*a1)], 2.2))
        dots.append((T(*a1)[0], T(*a1)[1], 3.6 * s))
    for k in range(3):                                          # legs
        extras.append(([T(112, 170 + 14 * k), T(86, 182 + 17 * k)], 2.0))
    # the glow round the tail
    for i in range(11):
        a = math.radians(20 + 28 * i)
        extras.append(([T(140 + 40 * math.cos(a), 208 + 42 * math.sin(a)), T(140 + 54 * math.cos(a), 208 + 57 * math.sin(a))], 2.4))
    # a highlight on the glass, and the shelf it stands on
    extras.append((bb.bezier(T(54, 112), T(50, 150), T(50, 210), T(56, 248), 24), 3.0))
    extras.append(([T(0, 308), T(236, 308)], 2.2))
    dots.extend((T(px, py)[0], T(px, py)[1], r * s) for px, py, r in ((62, 268, 3), (176, 96, 2.5), (170, 262, 3.5), (74, 98, 2)))
    return m, extras, dots


bb.mascot_mask = _jar_mask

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


_widgets = bb.widgets


def _tall_segments(spec):
    """The CAPS segments 48 px high (the smallest target a finger hits reliably), centred where they were."""
    out = _widgets(spec)
    for w in out:
        if w["kind"] == "bseg":
            w["y"], w["h"] = w["y"] - 4, 48
    return out


bb.widgets = _tall_segments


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
Y1 = (430, 104)          # crystal (STUMBLE's finger)
U1 = (610, 104)          # the pattern controller (ADDR)
C9 = (850, 104)          # supply capacitor (STARVE)
LAMPS = [(392 + 27 * i, 208) for i in range(8)]
U2 = (520, 300)          # the pattern memory (BIT ROT)
JMP = (846, 300)         # CAPS jumpers
U3 = (640, 452)          # band-passes 1-4 (SQUEAL)
U4 = (840, 452)          # band-passes 5-8 (CROSS)
BIAS = (850, 196)        # the resistor in the supply


def parts(d, lyr):
    _ = lyr
    bb.crystal(d, Y1[0], Y1[1], "4.000", w=64, h=24)
    bb.silk_text(d, (Y1[0] - 40, Y1[1] + 18), "Y1  CLOCK", 12)
    bb.dip(d, U1[0], U1[1], 20, 190, 58, ["MCU", "8 STEP"], print_size=14)
    bb.silk_text(d, (U1[0] - 96, U1[1] - 50), "U1", 14)
    bb.electrolytic(d, C9[0], C9[1], 18, "C9 220u")
    bb.trimpot(d, BIAS[0], BIAS[1], 26, 150)
    bb.silk_text(d, (BIAS[0] - 20, BIAS[1] + 20), "VR1  SUPPLY", 12)
    for i, (lx, ly) in enumerate(LAMPS):
        bb.led(d, lx, ly, 7, (196, 232, 60) if i in (0, 2, 5, 6) else (96, 110, 40))
    bb.silk_text(d, (LAMPS[0][0] - 8, LAMPS[0][1] + 24), "D1-D8  FILTER LAMPS", 12)
    bb.dip(d, U2[0], U2[1], 16, 150, 56, ["ROM", "PATTERNS"], print_size=14)
    bb.silk_text(d, (U2[0] - 76, U2[1] - 50), "U2", 14)
    for k in range(3):                                      # CAPS jumpers
        bb.silk_rect(d, (JMP[0] - 34 + k * 34 - 12, JMP[1] - 10, JMP[0] - 34 + k * 34 + 12, JMP[1] + 10), r=3)
    bb.silk_text(d, (JMP[0] - 54, JMP[1] + 16), "JP1  CAPS", 12)
    bb.dip(d, U3[0], U3[1], 14, 130, 52, ["QUAD", "BP 1-4"], print_size=13)
    bb.silk_text(d, (U3[0] - 64, U3[1] - 46), "U3", 14)
    bb.dip(d, U4[0], U4[1], 14, 130, 52, ["QUAD", "BP 5-8"], print_size=13)
    bb.silk_text(d, (U4[0] - 64, U4[1] - 46), "U4", 14)
    bb.film_box(d, 750, 58, 34, 18, "10n")
    bb.silk_text(d, (742, 76), "C4", 12)
    bb.film_box(d, 440, 440, 34, 18, "22n")
    bb.resistor(d, 360, 430, 548)
    bb.silk_text(d, (388, 520), "R7", 13)


def _left(name, k, to):
    return dict(kind="knob", param=name, name=name, pad_dx=LPAD, to=to, path=bb.route_hv(lpad(k), to))


def _right(name, k, to):
    return dict(kind="knob", param=name, name=name, pad_dx=RPAD, to=to, path=bb.route_hv(rpad(k), to))


SPEC = dict(
    mask="firefly",
    title="BLINKERZ",
    rev="REV GC-107",
    mascot=("firefly jar", 565, 160, 0.84),
    seed=107,
    top=[_left("Stumble", 0, (Y1[0] - 34, Y1[1])), _left("Bit Rot", 1, (U2[0] - 60, U2[1] - 26)),
         _left("Addr", 2, (U1[0] - 70, U1[1] + 30)), _left("Starve", 3, (450, 456))],
    bottom=[_right("Squeal", 0, (C9[0] + 20, C9[1] + 8)), dict(kind="knob", param="Cross", name="Cross", pad_dx=RPAD, to=(U4[0] + 72, 436),
                 path=[rpad(1), (930, rpad(1)[1]), (918, rpad(1)[1] + 16), (918, 424), (906, 436), (U4[0] + 72, 436)]),
            dict(kind="seg", param="Caps", name="Caps", options=["Stock", "Big", "Tiny"]),
            dict(kind="toggle", param="Bend", name="BEND")],
    traces=[
        [(Y1[0] + 34, Y1[1]), (U1[0] - 96, U1[1])],                                   # clock -> controller
        [(U1[0] - 40, U1[1] + 30), (U2[0] + 20, U2[1] - 28)],                         # controller -> memory
        [(U1[0] + 96, U1[1]), (C9[0] - 20, C9[1])],                                   # supply
        [(U2[0] + 76, U2[1]), (JMP[0] - 50, JMP[1])],                                 # memory -> the capacitors
        [(U2[0], U2[1] + 28), (U3[0] - 40, U3[1] - 28)],                              # pattern -> filters
        [(U3[0] + 66, U3[1]), (U4[0] - 66, U4[1])],                                   # the signal bus
        [(LAMPS[3][0], LAMPS[3][1] + 8), (U2[0] - 30, U2[1] - 28)],                   # lamps
    ],
    parts=parts,
    tape=[(372, 470, 70, 20, -8, 107)],
    wires=[
        ((BIAS[0] - 12, BIAS[1] - 6), (760, 220), (730, 380), (U3[0] + 30, U3[1] - 28), (226, 60, 60)),            # STARVE
        ((U1[0] + 60, U1[1] + 30), (690, 190), (560, 190), (U1[0] - 60, U1[1] + 30), (240, 200, 40)),              # ADDR
        ((464, 436), (500, 416), (560, 408), (U3[0] - 20, U3[1] - 28), (60, 160, 236)),                            # the supply tap
    ],
    leads=[((U2[0] - 60, U2[1] + 28), (U2[0] + 50, U2[1] + 28), 20, 160, (220, 40, 40), 50)],                      # BIT ROT
    glue=[(Y1[0], Y1[1], 40, 22)],
    kapton=[(U3[0] + 40, U3[1] + 38, 60, 14, -6, 21)],
    sticker=(880, 360),
    notes=[
        (396, 146, "bounce it = STUMBLE", 18, -3),
        (372, 378, "data lines = BIT ROT", 18, 2),
        (728, 130, "hungry", 19, -3),
        (716, 502, "out into fc = CROSS", 17, 2),
        (520, 532, "feedback up = SQUEAL", 18, 2),
        (770, 26, "blink!", 24, 3),
        (880, 532, "flip it", 20, -5),
    ],
    arrows=[[(918, 528), (932, 522), (946, 512)]],
    skulls=[(1150, 120, 10)],
    stars=[(360, 250)],
    tag=(860, 410),
    legend=(522, 572),
)

PRODUCT = "Blinkerz"
TABS = ["PEDAL", "MORE", "BENT"]
ACTIVE = 2
DEMO = {"Stumble": (0.4, "40 %"), "Bit Rot": (0.25, "25 %"), "Addr": (0.0, "Off"), "Starve": (0.3, "30 %"),
        "Squeal": (0.0, "Off"), "Cross": (0.5, "50 %"), "Caps": (0, ""), "Bend": (1, "")}
