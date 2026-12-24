#!/usr/bin/env python3
"""Blinkerz skin: writes Plugin Skins (TUI.json, Q-Links.json, every PNG) and screen previews.

Tabs:  PEDAL  the pedal (face, touch-playable) + our deck: PLAY, FILTERS 1-4, FILTERS 5-8, pattern map, Drive, Engage
       MORE   the same pedal + the deck with output, clock and motion controls
       BENT   the circuit board (tools/bent_board.py + tools/bent_spec.py)
The pedal and deck are baked 3D plates (tools/face3d.py + tools/stomp3d); this file only needs Pillow and numpy.

Usage:  make_skin.py <build/params.json> <out skins dir> [--preview <dir>]
        make_skin.py <params> <ignored> --scene DIR [--page more]     (used by tools/stomp3d/bake.py)
"""
import argparse
import json
import os
import shutil
import sys

from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "stomp3d"))
sys.path.insert(0, os.path.join(os.environ.get("MPC_SDK") or os.path.join(HERE, "..", "..", ".."), "tools"))
from gen_ui import (Obj, obj, dump_json, entry, component_definition, action, knob_filmstrip_data,  # noqa: E402
                    button_data, knob_overlay_data, menu_overlay_data, overlay_component)
import bent_board  # noqa: E402
import bent_spec   # noqa: E402
import face3d as F  # noqa: E402
import stomp3d     # noqa: E402
import skin        # noqa: E402

PARAMS = ["Level", "Drive", "Mix", "Output", "LFO", "Freq", "Envelope", "Pattern", "Rate",
          "Filter 1", "Filter 2", "Filter 3", "Filter 4", "Filter 5", "Filter 6", "Filter 7", "Filter 8", "Engage",
          "Sync", "Division", "Swing", "Sweep", "Sweep Rate", "Spread", "Resonance",
          "Stumble", "Bit Rot", "Addr", "Starve", "Squeal", "Cross", "Caps", "Bend"]
P = {n: i for i, n in enumerate(PARAMS)}
CHOICES = {"Freq": ["Bass", "Mids"], "Division": ["1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32"], "Caps": ["Stock", "Big", "Tiny"]}
BOOLS = ["LFO", "Engage", "Sync", "Bend"]
FILTERS = ["Filter %d" % i for i in range(1, 9)]
PEDAL_COLS = [["Mix", "Pattern", "Rate", "Envelope"], FILTERS[:4], FILTERS[4:], ["Drive", "Engage"]]
MORE_COLS = [["Output", "Level", "LFO", "Freq"], ["Sync", "Division", "Swing", "Resonance"], ["Sweep", "Sweep Rate", "Spread"]]
VALUE_COL = (226, 240, 180)


def H(name):
    return "Parameter %d" % P[name]


# ------------------------------------------------------------------------------------------------------------------
# Widgets (flat page positions; face3d.py builds the hardware from the same table)
# ------------------------------------------------------------------------------------------------------------------
def knob(param, x, y, d=F.KNOB_D, window=False, id=None):
    w = dict(kind="knob", param=param, cx=x, cy=y, size=d, style="spun", wy=None)
    if window:
        w.update(wy=y + F.WIN_DY, ww=F.WIN_W, wh=F.WIN_H)
    if id:
        w["id"] = id
    return w


def key(param, x, y, w, h, text, id=None, idx=None, n=None, lit=(206, 232, 90), text_on=None, sizes=(19,)):
    d = dict(kind="button", param=param, cx=x, cy=y, w=w, h=h, text=text, sizes=list(sizes), ink=(232, 232, 228),
             ink_on=(18, 24, 6), lit=lit, pad=8, pad_y=10, id=id or ("key " + param))
    if text_on:
        d["text_on"] = text_on
    if idx is not None:
        d.update(idx=idx, n=n)
    return d


def pedal_widgets():
    """The pedal itself: the same on PEDAL and MORE."""
    t, m = F.TOP_X, F.MID_Y
    out = [knob("Drive", t[0], F.TOP_Y, id="p drive"), knob("Mix", t[1], F.TOP_Y, id="p mix"), knob("Output", t[2], F.TOP_Y, id="p output"),
           knob("Envelope", t[0], m, id="p env"), knob("Pattern", t[1], m, id="p pattern"), knob("Rate", t[2], m, id="p rate")]
    for p, x in (("LFO", 207), ("Freq", 336)):
        out.append(dict(kind="lever", param=p, cx=x, cy=F.SW_Y, pos=(-1, 1), s=.80, id="sl " + p, hw=dict(slide=True)))
    for i, p in enumerate(FILTERS):
        out.append(dict(kind="pfader", param=p, cx=F.FAD_X[i], id="fad %d" % (i + 1)))
    out += [dict(kind="led", param="Drive", cx=F.LED_X[0], cy=F.LED_Y, colors=[(255, 168, 40)], r=8.5, frames=2, id="led drive", strip="led_drive.png"),
            dict(kind="led", param="Engage", cx=F.LED_X[1], cy=F.LED_Y, colors=[(70, 255, 90)], r=8.5, frames=2, id="led bypass", strip="led_bypass.png"),
            dict(kind="led", param="Sync", cx=F.LED_X[2], cy=F.LED_Y, colors=[(255, 66, 56), (70, 255, 90)], order=(1, 2), r=8.5, frames=2, id="led rate", strip="led_rate.png"),
            dict(kind="stomp", param="Engage", cx=F.FX, cy=F.FS_Y, size=F.FS_D, id="stomp")]
    return out


def deck_pedal_widgets():
    cx, cy = F.COL_X, F.ROW_Y
    out = [knob(p, cx[0], cy[r], F.DECK_D, True) for r, p in enumerate(PEDAL_COLS[0])]
    for c in (1, 2):
        out += [knob(p, cx[c], cy[r], F.DECK_D, True) for r, p in enumerate(PEDAL_COLS[c])]
    out += [knob("Drive", F.SIDE_X, 398, F.DECK_D, True, id="d drive"),
            key("Engage", F.SIDE_X, 558, 150, 46, "ENGAGE", id="d engage")]
    return out


def deck_more_widgets():
    cx, cy = F.COL_X, F.ROW_Y
    out = [knob("Output", cx[0], cy[0], F.DECK_D, True), knob("Level", cx[0], cy[1], F.DECK_D, True),
           key("LFO", cx[0], cy[2] + 14, 128, 48, "OFF", text_on="ON"),
           key("Freq", cx[0] - 33, cy[3] + 8, 60, 48, "BASS", id="key bass", idx=0, n=2),
           key("Freq", cx[0] + 33, cy[3] + 8, 60, 48, "MIDS", id="key mids", idx=1, n=2),
           key("Sync", cx[1], cy[0], 128, 50, "FREE", text_on="SYNC"),
           knob("Division", cx[1], cy[1], F.DECK_D, True), knob("Swing", cx[1], cy[2], F.DECK_D, True),
           knob("Resonance", cx[1], cy[3], F.DECK_D, True),
           knob("Sweep", cx[2], cy[0], F.DECK_D, True), knob("Sweep Rate", cx[2], cy[1], F.DECK_D, True),
           knob("Spread", cx[2], cy[2], F.DECK_D, True)]
    return out


def widgets_for(page):
    out = pedal_widgets() + (deck_more_widgets() if page else deck_pedal_widgets())
    if page:                                  # its own ids, so the two pages' component definitions never collide
        for w in out:
            w["id"] = w.get("id", w["param"]) + " m"
    return out


# ------------------------------------------------------------------------------------------------------------------
# Pictures drawn here: the pattern map
# ------------------------------------------------------------------------------------------------------------------
def read_patterns():
    """The pattern rows straight from src/blinkz_patterns.h, so the map can never disagree with the sound."""
    import re
    src = open(os.path.join(HERE, "..", "src", "blinkz_patterns.h"), encoding="utf-8").read()
    out = []
    for block in ("kBass", "kMids"):
        body = src[src.index("Pattern %s[" % block):]
        body = body[:body.index("\n};")]
        pats = re.findall(r'\{ "([^"]+)",\s*\{(.*?)\} \}', body, re.S)
        out.append([(n, re.findall(r'"([^"]*)"', rows)) for n, rows in pats])
        assert len(out[-1]) == 12 and all(len(r) == 8 for _, r in out[-1]), "patterns: " + block
    return out


def pattern_strip(pats, w, h, ss=4):
    strip = Image.new("RGBA", (w, h * len(pats)), (0, 0, 0, 0))
    for i, (_, rows) in enumerate(pats):
        im = Image.new("RGBA", (w * ss, h * ss), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)
        n = len(rows[0])
        cols = n if n > 1 else 8
        mx, my = 8 * ss, 8 * ss
        cw, ch = (w * ss - 2 * mx) / cols, (h * ss - 2 * my) / 8
        glow = Image.new("RGBA", im.size, (0, 0, 0, 0))
        g = ImageDraw.Draw(glow)
        for b in range(8):
            row = rows[b] if n > 1 else rows[b] * cols
            y = my + (7 - b) * ch
            for k in range(cols):
                x = mx + k * cw
                gap = min(1.3 * ss, cw * .14)
                box = [x + gap, y + 2.2 * ss, x + cw - gap, y + ch - 2.2 * ss]
                on = row[k] == "x"
                d.rounded_rectangle(box, radius=min(cw, ch) * .24, fill=(212, 236, 96, 255) if on else (54, 60, 40, 255))
                if on:
                    g.rounded_rectangle(box, radius=min(cw, ch) * .24, fill=(200, 230, 80, 150))
        glow = glow.filter(ImageFilter.GaussianBlur(3 * ss))
        glow.alpha_composite(im)
        strip.paste(glow.resize((w, h), Image.LANCZOS), (0, i * h))
    return strip


# ------------------------------------------------------------------------------------------------------------------
# TUI / Q-Links
# ------------------------------------------------------------------------------------------------------------------
def focus(w, h):
    return entry("focus", "Focus", obj(("version", 1), ("backgroundColour", "18ffffff"), ("outlineColour", "ffffffff"),
                                       ("backgroundInset", 2.0), ("outlineThickness", 1.0)), "0 0 %d %d" % (w, h), "No", "Show", "WhenFocussed")


def fader_def(w):
    bw, bh = w["box"][2:]
    kx, ky, kw, kh = w["knob"]
    return component_definition([action("Mouse Down", "Q-Link", "Data", ""), action("Double Click", "Show Overlay", "Data", "knob overlay"),
                                 action("Enter Pressed", "Show Overlay", "Data", "knob overlay")],
                                [focus(bw, bh), entry("knob", "Knob", knob_filmstrip_data(w["strip"], w["frames"]), "%d %d %d %d" % (kx, ky, kw, kh),
                                                      "No", "Show", "Always")], "00000000")


def image_entry(name, img, box, frames, param, invalidating=None):
    return entry(name, "Image", obj(("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", img), ("numFrames", frames),
                                    ("handleName", "Data")), "%d %d %d %d" % tuple(box), "No", "Show" if invalidating else "Hide", "Always",
                 remap=[("Data", H(param))], invalidating=invalidating)


def children(face, grid_box):
    out = []
    freq = H("Freq")
    for k, img in ((0, "ptn_bass.png"), (1, "ptn_mids.png")):
        out.append(entry("map %d" % k, "Image", obj(("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", img), ("numFrames", 12),
                                                    ("handleName", "Data")), "%d %d %d %d" % tuple(grid_box), "No", "Show", "Always",
                         remap=[("Data", H("Pattern"))], invalidating=["IndexedEnabling/%d/2/%s" % (k, freq)]))
    for w in face:
        p, kind = w["param"], w["kind"]
        remap = [("Data", H(p))]
        if kind == "pfader":
            out.append(entry(w["id"], "cell " + w["id"], obj(("version", 1), ("handleName", "Data")), "%d %d %d %d" % tuple(w["box"]),
                             "Yes", "Hide", "Always", remap=remap))
        elif kind == "lever":                     # a slide switch: its picture, and one tap anywhere on it flips it
            out.append(image_entry(w["id"] + " picture", w["strip"], w["box"], w["frames"], p))
            out.append(entry(w["id"], "Button", button_data("clear.png", "clear.png", 1, 1), "%d %d %d %d" % tuple(w["box"]),
                             "No", "Hide", "Always", remap=remap))
        else:
            out.append(skin.entry_for(w, H, remap))
    return out


def qmap(cols):
    m = {}
    for c, params in enumerate(cols):
        for r, p in enumerate(params):
            m[13 + c - 4 * r] = P[p]
    return Obj(("Q-Link %d" % q, m.get(q, -1)) for q in range(1, 17))


def qrects(face, cols, ch):
    deck = [w for w in face if not (w.get("id", "").startswith("p ") or w["kind"] in ("pfader", "lever", "led", "stomp"))]
    return [skin.qrect(deck, c, pad=4) for c in cols]


def build_qlinks():
    entries = [obj(("Tab", 1), ("SubTab", 1), ("Bank Direction", "Column"), ("Q-Links", qmap(PEDAL_COLS))),
               obj(("Tab", 2), ("SubTab", 1), ("Bank Direction", "Column"), ("Q-Links", qmap(MORE_COLS))),
               obj(("Tab", 3), ("SubTab", 1), ("Bank Direction", "Column"), ("Q-Links", qmap(bent_spec.qlink_columns(bent_spec.SPEC))))]
    return obj(("version", 4), ("info", obj(("version", 1), ("type", "CompleteDescription"))),
               ("Screen Mode Q-Links", obj(("version", 4), ("map", entries))),
               ("Program Mode Q-Links", qmap([["Mix", "Pattern", "Rate", "Envelope"], ["Drive", "Output", "LFO", "Freq"],
                                              ["Sync", "Division", "Swing", "Engage"], ["Sweep", "Sweep Rate", "Spread", "Resonance"]])))


# ------------------------------------------------------------------------------------------------------------------
# Previews
# ------------------------------------------------------------------------------------------------------------------
DEMO = {"Level": .5, "Drive": .3, "Mix": .8, "Output": .525, "LFO": 0, "Freq": 1, "Envelope": .4, "Pattern": 2 / 11, "Rate": .6,
        **{"Filter %d" % i: 1.0 for i in range(1, 9)},          # Init: all eight up
        "Engage": 1, "Sync": 0, "Division": .6, "Swing": 0, "Sweep": .4, "Sweep Rate": .3, "Spread": 0, "Resonance": .4}
TEXT = {"Level": "+0.0 dB", "Drive": "3.0", "Mix": "8.0", "Output": "+0.8 dB", "Envelope": "4.0", "Pattern": "3 Ripple", "Rate": "6.9 /s",
        "Division": "1/16", "Swing": "0 %", "Sweep": "40 %", "Sweep Rate": "0.42 Hz", "Spread": "0 %", "Resonance": "Q 4.1"}
TEXT.update({f: "%.1f" % (DEMO[f] * 10) for f in FILTERS})


def preview(bg, face, assets, grid_box, rects=None):
    im = bg.copy()
    d = ImageDraw.Draw(im)
    font = ImageFont.truetype(F.SEMI, 21)
    h = assets["ptn_mids.png"].height // 12
    im.alpha_composite(assets["ptn_mids.png"].crop((0, 2 * h, grid_box[2], 3 * h)), (grid_box[0], grid_box[1]))
    for w in face:
        p, k = w["param"], w["kind"]
        v = DEMO.get(p, 0)
        if k == "pfader":
            strip, n = assets[w["strip"]], w["frames"]
            fh = strip.height // n
            i = int(round(v * (n - 1)))
            im.alpha_composite(strip.crop((0, i * fh, strip.width, (i + 1) * fh)), tuple(w["box"][:2]))
            continue
        if k == "stomp":
            continue
        if k == "lever":
            st, n = assets[w["strip"]], w["frames"]
            fh = st.height // n
            i = int(round(v * (n - 1)))
            im.alpha_composite(st.crop((0, i * fh, st.width, (i + 1) * fh)), tuple(w["box"][:2]))
            continue
        if k == "button" and w.get("n", 1) == 1:
            im.alpha_composite(assets[w["on"] if v >= .5 else w["off"]], tuple(w["box"][:2]))
            continue
        skin.preview(im, w, assets, lambda name: DEMO.get(name, 0), TEXT.get(p, ""), font, VALUE_COL)
    if rects:
        for r in rects:
            x, y, cw, ch_ = map(int, r.split())
            d.rounded_rectangle([x, y, x + cw, y + ch_], radius=10, outline=(255, 162, 26, 255), width=3)
    return im.convert("RGB")


# ------------------------------------------------------------------------------------------------------------------
def check_params(params_json):
    with open(params_json, encoding="utf-8") as f:
        params = json.load(f)["params"]
    names = [p["name"] for p in params]
    if names != PARAMS:
        sys.exit("make_skin: the plugin's parameters differ from the skin's list: %s" % names)


def build_page(ch, page, save, assets):
    face = skin.place(ch, [w for w in widgets_for(page) if w["kind"] != "pfader"])
    top = int(ch.at(F.COL_X[0], F.HEAD_Y + 13)[1]) + 7        # deck knob cells (and so the Q-Link frames) start under the column titles
    side = int(ch.at(F.SIDE_X, 342 + 13)[1]) + 7                  # the same under the deck's ALSO title
    for w in face:
        t = side if w["param"] == "Drive" else top
        if "cell" in w and w["value"] and not w.get("id", "").startswith("p ") and w["cell"][1] < t:
            d = t - w["cell"][1]
            w["cell"] = [w["cell"][0], t, w["cell"][2], w["cell"][3] - d]
            w["knob"] = [w["knob"][0], w["knob"][1] - d] + list(w["knob"][2:])
            w["value"] = [w["value"][0], w["value"][1] - d] + list(w["value"][2:])
    faders = []
    for w in widgets_for(page):
        if w["kind"] != "pfader":
            continue
        strip, fb = ch.fader_strip(w["id"], 64)
        x = fb[0] + fb[2] // 2 - 24
        fh, wide = strip.height // 64, Image.new("RGBA", (48, strip.height), (0, 0, 0, 0))
        wide.paste(strip, (fb[0] - x, 0))                  # a 48 px wide touch strip, the cap in its middle
        w.update(film=wide, frames=64, box=[x, fb[1], 48, fh], knob=[0, 0, 48, fh],
                 strip="fader_%s.png" % (page or "pedal"))
        faders.append(w)
    for w in face:                                     # the same hardware on both pages: one picture each, per page
        if "strip" in w and w["kind"] in ("lever", "led"):
            w["strip"] = w["strip"].replace(".png", "_%s.png" % (page or "pedal"))
        if w["kind"] == "button":
            w["off"] = "key_%s_%s_off.png" % (page or "pedal", w["id"].replace(" ", "_").lower())
            w["on"] = w["off"].replace("_off.png", "_on.png")
    skin.save_parts(ch, face, save, {"spun": dict(color=(255, 255, 255), width=3.6, edge=(0, 0, 0, 170))}, F.SEMI)
    save(faders[0]["strip"], faders[0]["film"])
    return face + faders


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("params")
    ap.add_argument("out")
    ap.add_argument("--preview")
    ap.add_argument("--scene", help="only write the 3D scene for tools/stomp3d/bake.py into this folder")
    ap.add_argument("--page", default="")
    ap.add_argument("--marker-font", default="sedgwick")
    a = ap.parse_args()
    check_params(a.params)
    if a.scene:
        F.build(widgets_for(a.page), a.page).export(a.scene)
        return
    if a.marker_font != "sedgwick":
        bent_board.set_marker_font("slopdogz", a.marker_font)
    chs = {"": stomp3d.Chassis(os.path.join(HERE, "chassis")), "more": stomp3d.Chassis(os.path.join(HERE, "chassis_more"))}
    if os.path.isdir(a.out):
        shutil.rmtree(a.out)
    os.makedirs(a.out)
    assets = {}

    def save(name, im):
        assets[name] = im
        im.save(os.path.join(a.out, name), optimize=True)

    pats = read_patterns()
    grid_box = chs[""].rect(*F.GRID)
    save("ptn_bass.png", pattern_strip(pats[0], grid_box[2], grid_box[3]))
    save("ptn_mids.png", pattern_strip(pats[1], grid_box[2], grid_box[3]))

    pages, bgs = {}, {}
    for page, ch in chs.items():
        pages[page] = build_page(ch, page, save, assets)
        bgs[page] = ch.background()
        bgs[page].convert("RGB").save(os.path.join(a.out, "bg_%s.png" % (page or "pedal")), optimize=True)

    bg_bent = bent_board.render_page(bent_spec.SPEC)
    bg_bent.save(os.path.join(a.out, "bg_bent.png"), optimize=True)
    for n, im in bent_board.make_assets(bent_spec.SPEC).items():
        save(n, im)

    defs = []
    seen = set()
    for page, face in pages.items():
        cd = skin.defs([w for w in face if w["kind"] != "pfader" and w["kind"] != "lever"], VALUE_COL)
        for w in face:
            if w["kind"] == "pfader":
                cd["cell " + w["id"]] = fader_def(w)
        defs.extend(cd.items())
    bgc = "ff1c1c1e"
    defs.append(("knob overlay", overlay_component("KnobOverlay", knob_overlay_data(False), bgc)))
    defs.append(("menu overlay", overlay_component("MenuOverlay", menu_overlay_data(), bgc)))

    tabs = []
    for name, fk, page, cols in (("PEDAL", 0, "", PEDAL_COLS), ("MORE", 1, "more", MORE_COLS)):
        kids = children(pages[page], chs[page].rect(*F.GRID))
        tabs.append(obj(("version", 1), ("tabName", name), ("fnKeyIndex", fk), ("fnKeySubIndex", 0),
                        ("componentDefinition", component_definition([], kids, bgc, bg_image="bg_%s.png" % (page or "pedal"))),
                        ("qlinkBoundsData", qrects(pages[page], cols, chs[page]))))
    bdefs, bchildren, brects = bent_board.tui_page(bent_spec.SPEC, H)
    defs.extend(bdefs.items())
    tabs.append(obj(("version", 1), ("tabName", "BENT"), ("fnKeyIndex", 2), ("fnKeySubIndex", 0),
                    ("componentDefinition", component_definition([], bchildren, bgc, bg_image="bg_bent.png")),
                    ("qlinkBoundsData", brects)))
    replacements = [obj(("key", H(n)), ("value", list(c))) for n, c in CHOICES.items()]
    replacements += [obj(("key", H(n)), ("value", ["Off", "On"])) for n in BOOLS]
    tui = obj(("pageData", obj(("version", 1),
                               ("componentDefinitions", obj(("version", 2), ("importFiles", []),
                                                            ("localComponentDefinitions", [obj(("key", k), ("value", v)) for k, v in defs]))),
                               ("replacementStrings", replacements),
                               ("info", obj(("version", 1), ("type", "CompleteDescription"))),
                               ("tabs", tabs))))
    with open(os.path.join(a.out, "TUI.json"), "w", encoding="utf-8", newline="\n") as f:
        f.write(dump_json(tui) + "\n")
    with open(os.path.join(a.out, "Q-Links.json"), "w", encoding="utf-8", newline="\n") as f:
        f.write(dump_json(build_qlinks()) + "\n")

    if a.preview:
        os.makedirs(a.preview, exist_ok=True)
        for fn, page, cols in (("PEDAL (clean)", "", None), ("PEDAL", "", PEDAL_COLS), ("MORE", "more", MORE_COLS), ("MORE (clean)", "more", None)):
            preview(bgs[page], pages[page], assets, chs[page].rect(*F.GRID), qrects(pages[page], cols, chs[page]) if cols else None).save(
                os.path.join(a.preview, "Blinkerz - %s.png" % fn))
        bent_board.page_with_widgets(bg_bent, bent_spec.SPEC, assets, bent_spec.DEMO).convert("RGB").save(
            os.path.join(a.preview, "Blinkerz - BENT.png"))
    total = sum(os.path.getsize(os.path.join(a.out, n)) for n in os.listdir(a.out))
    print("make_skin: %d files, %.1f KB" % (len(os.listdir(a.out)), total / 1024))


if __name__ == "__main__":
    main()
