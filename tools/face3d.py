"""Blinkerz in 3D: a portrait filter pedal between two orange-brown wood cheeks, and beside it our deck in the same
charcoal. make_skin.py --scene DIR [--page more] exports a page, tools/stomp3d/bake.py [--page=more] bakes it into
tools/chassis/ and tools/chassis_more/. MIT, (c) 2026 GreasyCratez.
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

SEMI = os.path.join(HERE, "fonts", "BarlowSemiCondensed-SemiBold.ttf")
MED = os.path.join(HERE, "fonts", "BarlowSemiCondensed-Medium.ttf")
WIDE = os.path.join(HERE, "fonts", "Montserrat-VF.ttf")

# ---- the two boxes (flat page pixels) ------------------------------------------------------------------------------
PEDAL = (22, 8, 496, 612)
CHEEK = 40
FACE = (PEDAL[0] + CHEEK, PEDAL[1], PEDAL[2] - 2 * CHEEK, PEDAL[3])     # x 62..478, centre 270
FX = FACE[0] + FACE[2] / 2                                              # 270
DECK = (540, 14, 736, 600)

# pedal rows
TOP_Y, TOP_LABEL_Y, TAB = 136, 93, (214, 48, 326, 71)
SW_Y, SW_TITLE_Y = 207, 183
MID_Y, MID_LABEL_Y = 264, 320
STRIP = (74, 340, 468, 461)                                             # the bordered fader strip
FAD_X = [117 + 46 * i for i in range(8)]
FAD_Y = (398, 440)                                                      # cap centre at 10 and at 0
FAD_SLOT = (391, 450)
LED_Y, LED_TEXT_Y = 477, 496
LED_X = (138, 270, 402)
MARK_Y, FS_Y, FS_D = 525, 575, 54
KNOB_D, DECK_D = 56, 60
TOP_X = (142, 270, 398)

# deck
COL_X = (621, 771, 921)
ROW_Y = (126, 254, 382, 510)
NAME_DY, WIN_DY, WIN_W, WIN_H = 41, 67, 106, 26
HEAD_Y = 62
SIDE_X = 1140                                                           # the deck's right-hand bay
GRID = (1030, 96, 220, 196)                                             # the pattern lamps: x, y, w, h

CHARCOAL, CHARCOAL_LO = (66, 66, 68), (52, 52, 55)
DECK_C, DECK_LO = (52, 52, 55), (42, 42, 45)
WHITE = (240, 240, 236)
DIM = (190, 192, 190)
LINE = (168, 170, 172)
TABFILL = (203, 204, 202)
INK = (34, 34, 36)
GLOW = (214, 238, 96)                                                   # firefly yellow-green (ours)
WOOD = [(86, 40, 10), (152, 82, 24), (204, 128, 46)]
FREQ_LABELS = [("110/", "200"), ("160/", "300"), ("240/", "450"), ("350/", "675"), ("525/", "1K"), ("775/", "1.5K"), ("1.2K/", "2.2K"), ("1.8K/", "3.4K")]


def arc_numbers(pr, x, y, r, values, size=17.0, fill=WHITE, ticks=True):
    n = len(values)
    for i, t in enumerate(values):
        a = math.radians(-150 + 300 * i / (n - 1))
        s, c = math.sin(a), -math.cos(a)
        if ticks:
            pr.d.line([(x + s * (r - 13), y + c * (r - 13)), (x + s * (r - 9), y + c * (r - 9))], fill=fill, width=1.4)
        pr.text((x + s * (r + 1), y + c * (r + 1) + 1), str(t), SEMI, size, fill, track=0)


def ticks(pr, x, y, r, n, fill=DIM):
    for i in range(n):
        a = math.radians(-150 + 300 * i / (n - 1))
        pr.d.line([(x + math.sin(a) * r, y - math.cos(a) * r), (x + math.sin(a) * (r + 6), y - math.cos(a) * (r + 6))], fill=fill, width=1.6)


def end_scale(pr, x, y, n, lo, hi):
    """n ticks over the knob's travel and only the two end values. The ticks right under a title are left out."""
    for i in range(n):
        deg = -150 + 300 * i / (n - 1)
        if abs(deg) < 25 or abs(deg) > 149:        # none under a title, none under the end numbers
            continue
        s, c = math.sin(math.radians(deg)), -math.cos(math.radians(deg))
        pr.d.line([(x + s * 32, y + c * 32), (x + s * 37, y + c * 37)], fill=WHITE, width=1.5)
    for deg, t in ((-150, lo), (150, hi)):
        a = math.radians(deg)
        pr.text((x + math.sin(a) * 42, y - math.cos(a) * 42), str(t), SEMI, 17, WHITE, track=0)


def rounded_path(pr, pts, r, fill, width):
    """A closed outline with rounded corners (right angles only)."""
    out = []
    n = len(pts)
    for i in range(n):
        p0, p1, p2 = pts[i - 1], pts[i], pts[(i + 1) % n]
        u = ((p0[0] - p1[0]), (p0[1] - p1[1]))
        v = ((p2[0] - p1[0]), (p2[1] - p1[1]))
        lu, lv = math.hypot(*u), math.hypot(*v)
        a = (p1[0] + u[0] / lu * r, p1[1] + u[1] / lu * r)
        b = (p1[0] + v[0] / lv * r, p1[1] + v[1] / lv * r)
        for k in range(9):
            t = k / 8
            out.append(((1 - t) ** 2 * a[0] + 2 * (1 - t) * t * p1[0] + t * t * b[0],
                        (1 - t) ** 2 * a[1] + 2 * (1 - t) * t * p1[1] + t * t * b[1]))
    out.append(out[0])
    pr.d.line(out, fill=fill, width=width, caps=False)


def pedal_print(pr, sc):
    # header: the name in small wide lettering at top left, a row of eight fireflies blinking at the right
    pr.text((FACE[0] + 20, 31), "BLINKERZ", WIDE, 25, WHITE, track=2.6, anchor="lm", variation="ExtraBold")
    lamps = (1, 0, 1, 1, 0, 1, 0, 1)
    for i, on in enumerate(lamps):
        x, y = 328 + 17 * i, 31 + (-3 if i % 2 else 3)
        if on:
            with pr.layer(opacity=.55, blur=3.0) as d:
                d.ellipse([x - 8, y - 8, x + 8, y + 8], fill=GLOW + (255,))
            pr.d.ellipse([x - 4.2, y - 4.2, x + 4.2, y + 4.2], fill=GLOW)
        else:
            pr.d.ellipse([x - 4.2, y - 4.2, x + 4.2, y + 4.2], outline=(150, 160, 110), width=1.3)
    # the ANIMATION tab and the outline that steps down round the lower group
    x0, y0, x1, y1 = TAB
    rounded_path(pr, [(x0, y0 + 6), (x1, y0 + 6), (x1, 169), (468, 169), (468, 334), (74, 334), (74, 169), (x0, 169)], 9, LINE, 1.7)
    pr.d.rounded_rectangle([x0, y0, x1, y1], radius=6, fill=TABFILL)
    pr.d.rectangle([x0, y1 - 7, x1, y1], fill=TABFILL)
    pr.text((FX, (y0 + y1) / 2 + .5), "ANIMATION", SEMI, 17.5, INK, track=1.2)
    # top row
    pr.text((TOP_X[0], TOP_LABEL_Y), "DRIVE", SEMI, 19, WHITE, track=.6)
    pr.text((TOP_X[1], TOP_LABEL_Y - 8), "MIX", SEMI, 18, WHITE, track=.6)
    pr.text((TOP_X[2], TOP_LABEL_Y), "OUTPUT LEVEL", SEMI, 17.5, WHITE, track=.2)
    end_scale(pr, TOP_X[1], TOP_Y, 11, 0, 10)
    for x in (TOP_X[0], TOP_X[2]):
        pr.text((x - 39, TOP_Y + 20), "\u2212", SEMI, 24, WHITE)
        pr.text((x + 39, TOP_Y + 20), "+", SEMI, 24, WHITE)
    # the two slide switches
    for x, title, a, b in ((207, "LFO", "OFF", "ON"), (336, "FREQ", "BASS", "MIDS")):
        pr.text((x, SW_TITLE_Y), title, SEMI, 17, WHITE, track=.8)
        pr.text((x - 30, SW_Y), a, SEMI, 17, WHITE, track=0, anchor="rm")
        pr.text((x + 30, SW_Y), b, SEMI, 17, WHITE, track=0, anchor="lm")
    # middle row
    end_scale(pr, TOP_X[0], MID_Y, 11, 0, 10)
    end_scale(pr, TOP_X[1], MID_Y, 12, 1, 12)
    end_scale(pr, TOP_X[2], MID_Y, 11, 0, 10)
    for x, t in zip(TOP_X, ("ENVELOPE", "PATTERN", "RATE")):
        pr.text((x, MID_LABEL_Y), t, SEMI, 18.5, WHITE, track=.6)
    # the filter strip, its vertical tab and both frequency sets above the faders
    sx0, sy0, sx1, sy1 = STRIP
    pr.d.rounded_rectangle([sx0, sy0, sx1, sy1], radius=9, outline=LINE, width=1.7)
    pr.d.rounded_rectangle([sx0, sy0, sx0 + 20, sy1], radius=6, fill=TABFILL)
    pr.text((sx0 + 10, (sy0 + sy1) / 2), "FILTERS", SEMI, 19.5, INK, track=1.8, angle=90)
    for x, (a, b) in zip(FAD_X, FREQ_LABELS):
        pr.text((x, 354), a, SEMI, 17, WHITE, track=0)
        pr.text((x, 370), b, SEMI, 17, WHITE, track=0)
    # lamps
    for x, t in zip(LED_X, ("DRIVE", "BYPASS", "RATE")):
        pr.text((x, LED_TEXT_Y), t, SEMI, 18.5, WHITE, track=.8)
    # our mark where the maker's logo sits
    pr.mark(gc_mark, FX, MARK_Y, 66, WHITE)


def column_box(pr, x, title, y0=HEAD_Y, y1=600, w=142):
    pr.d.rounded_rectangle([x - w / 2, y0, x + w / 2, y1], radius=10, outline=(112, 114, 116), width=1.4)
    tw = stomp3d.text_width(SEMI, 18, title, 1.2) + 22
    pr.d.rounded_rectangle([x - tw / 2, y0 - 12, x + tw / 2, y0 + 11], radius=6, fill=TABFILL)
    pr.text((x, y0), title, SEMI, 18, INK, track=1.2)


def deck_header(pr, title):
    pr.text((DECK[0] + 22, 34), title, WIDE, 20, WHITE, track=2.4, anchor="lm", variation="ExtraBold")
    w = stomp3d.text_width(WIDE, 20, title, 2.4) + 30
    pr.text((DECK[0] + 22 + w, 35), "OURS, NOT ON THE PEDAL", MED, 17, DIM, track=1.4, anchor="lm")
    pr.mark(gc_mark, DECK[0] + DECK[2] - 90, 39, 66, DIM)


def names(pr, col, items):
    for r, t in enumerate(items):
        if t:
            pr.text((COL_X[col], ROW_Y[r] + NAME_DY), t, SEMI, 19, WHITE, track=.8)


def grid_screen(pr, sc):
    x, y, w, h = GRID
    sc.screen(x + w / 2, y + h / 2, w, h, (96, 98, 102), metal=.4, bezel=5, height=.05, radius=8)
    pr.d.rounded_rectangle([x, y, x + w, y + h], radius=8, fill=(20, 22, 18))


def pedal_deck(pr, sc):
    deck_header(pr, "THE DECK")
    column_box(pr, COL_X[0], "PLAY")
    column_box(pr, COL_X[1], "FILTERS 1-4")
    column_box(pr, COL_X[2], "FILTERS 5-8")
    names(pr, 0, ("MIX", "PATTERN", "RATE", "ENVELOPE"))
    names(pr, 1, ["%d \u00b7 %s%s" % (i + 1, a, b) for i, (a, b) in enumerate(FREQ_LABELS[:4])])
    names(pr, 2, ["%d \u00b7 %s%s" % (i + 5, a, b) for i, (a, b) in enumerate(FREQ_LABELS[4:])])
    pr.text((SIDE_X, HEAD_Y + 16), "PATTERN MAP", SEMI, 18, WHITE, track=1.6)
    grid_screen(pr, sc)
    pr.text((SIDE_X, 309), "low filter at the bottom", MED, 16.8, DIM, track=.4)
    column_box(pr, SIDE_X, "ALSO", y0=342, w=226)
    pr.text((SIDE_X, 398 + NAME_DY), "DRIVE", SEMI, 19, WHITE, track=.8)


def more_deck(pr, sc):
    deck_header(pr, "MORE")
    column_box(pr, COL_X[0], "OUTPUT")
    column_box(pr, COL_X[1], "CLOCK")
    column_box(pr, COL_X[2], "MOTION")
    names(pr, 0, ("OUTPUT", "LEVEL", None, None))
    names(pr, 1, (None, "DIVISION", "SWING", "RESONANCE"))
    names(pr, 2, ("SWEEP", "SWEEP RATE", "SPREAD", None))
    pr.text((COL_X[0], ROW_Y[2] - 28), "SWEEP LFO", SEMI, 19, WHITE, track=.8)
    pr.text((COL_X[0], ROW_Y[3] - 34), "FREQ SET", SEMI, 19, WHITE, track=.8)
    pr.text((SIDE_X, HEAD_Y + 16), "PATTERN MAP", SEMI, 18, WHITE, track=1.6)
    grid_screen(pr, sc)
    pr.text((SIDE_X, 309), "low filter at the bottom", MED, 16.8, DIM, track=.4)
    for i, t in enumerate(("SWEEP needs the LFO on.", "RATE rests while SYNC", "is on: DIVISION sets", "the step instead.", "SPREAD: odd left,", "even right, mono-safe.")):
        pr.text((1040, 370 + 25 * i + (14 if i >= 4 else 0)), t, MED, 17.5, DIM if i else DIM, track=.2, anchor="lm")


def build(widgets, page=""):
    sc = stomp3d.Scene(
        slabs=[dict(id="face", rect=list(FACE), height=.84, radius=6, color=CHARCOAL, color2=CHARCOAL_LO, finish="powder", bevel=.04,
                    finish_opts=dict(bump=.10, coat=.14, rough=.52),
                    screws=[[FACE[0] + 14, 66], [FACE[0] + FACE[2] - 14, 66], 
                            [FACE[0] + 16, 586], [FACE[0] + FACE[2] - 16, 586]]),
               dict(id="deck", rect=list(DECK), height=.46, radius=18, color=DECK_C, color2=DECK_LO, finish="powder", bevel=.07,
                    finish_opts=dict(bump=.10, coat=.12, rough=.55))],
        styles={"spun": dict(shape="spun", height=.34, skirt=(17, 17, 19), cap_color=(206, 208, 212), cap_metal=.92, skirt_metal=0.0,
                             rough=.30, coat=.3, lip=.54, outer=True, spin=.85, cuts=9, flutes=44)},
        camera=dict(zoom=.948, dist=54.0, sy=-.006), desk_value=1.0)
    for x, seed in ((PEDAL[0], 3.0), (PEDAL[0] + PEDAL[2] - CHEEK, 11.4)):
        sc.wood(x, PEDAL[1], CHEEK, PEDAL[3], .97, WOOD, radius=12, bevel=.10, seed=seed)
    pr = sc.print
    pedal_print(pr, sc)
    (more_deck if page else pedal_deck)(pr, sc)
    skin.scene(sc, widgets, SEMI, window=(14, 16, 14), rim=(96, 98, 102), key=(30, 30, 33))
    for w in widgets:
        if w["kind"] == "pfader":
            sc.fader(w["id"], w["cx"], FAD_Y[0], FAD_Y[1], 27, 27, (208, 210, 214), (34, 34, 38), shape="round", slot=list(FAD_SLOT))
    return sc
