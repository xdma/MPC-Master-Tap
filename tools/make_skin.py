#!/usr/bin/env python3
"""make_skin.py - draws Master Tap's one page and writes it into plugins/MasterTap/skins/ (TUI.json, Q-Links.json
and the pictures), which build.py copies as is. Colours, type and logo: plugins/MasterTap/brand/BRAND.md.

    /usr/bin/python3 tools/make_skin.py        (needs Pillow and one build, for build/params.json)

Rules of the MPC screen this follows: fixed text is drawn into the pictures (the Live III draws no Text labels),
nothing lies over a button (it would take the touch), pictures are made at the size they are shown.
"""
import json
import math
import os
import re
import shutil
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "deps", "mpc-plugin-sdk", "tools"))
import skin_art as A  # noqa: E402
from PIL import Image, ImageChops, ImageDraw  # noqa: E402

PLUGIN = os.path.join(ROOT, "plugins", "MasterTap")
OUT = os.path.join(PLUGIN, "skins")
MARK = os.path.join(PLUGIN, "brand", "source", "02-mark-white.svg")

FIELD, DEEP, INK, SOFT = "101523", "1c273e", "edf2ff", "b6c4e3"
SIGNAL, AMBER, ON_AMBER, KEY, KEY_INK = "92e6ff", "ffb547", "1a1206", "26272c", "e9e5dc"
RULE = "40ffffff"

LIGHT = "293756"
PAIRS = 12
CX = 640                                          # everything sits on the middle axis
DIAL, DIAL_Y = 320, 104
APPLY_W, APPLY_H, APPLY_Y = 320, 92, 444
LINE_Y = 552
LAMP = 36
OVERLAY = "output knob"
ROLE = (36, 536)                                  # bottom left, across from the mark: which bus this copy is on
ROLE_W, ROLE_H = 128, 60


# ---- the mark: the approved SVG path as it is, flattened and filled even-odd

def svg_mask(path, size, ss=8):
    svg = open(path).read()
    vb = [float(v) for v in re.search(r'viewBox="([^"]+)"', svg).group(1).split()]
    toks = re.findall(r"[MLCZ]|-?\d+(?:\.\d+)?", re.search(r'\sd="([^"]+)"', svg).group(1))
    k = size * ss / vb[2]
    polys, pts, i, cmd = [], [], 0, None

    def num(n):
        nonlocal i
        v = [float(t) for t in toks[i:i + n]]
        i += n
        return v
    while i < len(toks):
        if toks[i].isalpha():
            cmd = toks[i]
            i += 1
            if cmd == "Z":
                polys.append(pts)
                pts = []
                continue
        if cmd in "ML":
            pts.append(tuple(num(2)))
        elif cmd == "C":
            x0, y0 = pts[-1]
            x1, y1, x2, y2, x3, y3 = num(6)
            for s in range(1, 33):
                t = s / 32.0
                a, b, c, d = (1 - t) ** 3, 3 * t * (1 - t) ** 2, 3 * t * t * (1 - t), t ** 3
                pts.append((a * x0 + b * x1 + c * x2 + d * x3, a * y0 + b * y1 + c * y2 + d * y3))
    n = int(size * ss)
    full = Image.new("1", (n, n), 0)
    for p in polys:
        one = Image.new("1", (n, n), 0)
        ImageDraw.Draw(one).polygon([((x - vb[0]) * k, (y - vb[1]) * k) for x, y in p], fill=1)
        full = ImageChops.logical_xor(full, one)
    return full.convert("L").resize((int(size), int(size)), Image.LANCZOS)


# ---- pictures

def save(name, img, opaque=False):
    (img.convert("RGB") if opaque else img).save(os.path.join(OUT, name), optimize=True)


def cut_disc(c, cx, cy, r, fill, gap, bg):
    """A disc with a slit at the angle of the mark's cut (30 degrees)."""
    c.dot(cx, cy, r, fill)
    k, l = math.radians(-30), r + 4
    dx, dy, nx, ny = l * math.cos(k), l * math.sin(k), -math.sin(k) * gap / 2, math.cos(k) * gap / 2
    c.polygon([(cx - dx - nx, cy - dy - ny), (cx + dx - nx, cy + dy - ny), (cx + dx + nx, cy + dy + ny), (cx - dx + nx, cy - dy + ny)], fill=bg)


def background():
    """Flat shapes at the sides, in the brand's colours; the middle, x 330 to 950, stays plain."""
    c = A.Canvas(1280, 628, background=A.rgba(FIELD))
    cut_disc(c, 60, 540, 250, DEEP, 46, FIELD)
    c.dot(60, 540, 84, LIGHT)
    c.dot(262, 262, 20, SIGNAL)
    for i in range(7):                            # lines at the same angle, top left
        x = -60 + i * 34
        c.line([(x, 190 - i * 6), (x + 190, 190 - i * 6 - 190 * math.tan(math.radians(30)))], LIGHT, width=5)
    cut_disc(c, 1210, 100, 230, LIGHT, 46, FIELD)
    c.dot(1210, 100, 104, DEEP)
    c.dot(1012, 330, 34, KEY_INK)
    c.rect((1046, 470, 234, 12), DEEP)
    c.rect((1108, 494, 172, 12), DEEP)
    c.text("Master Tap", CX, 62, 52, INK, "Bold", "ms")
    c.panel((ROLE[0] - 12, ROLE[1] - 44, 2 * ROLE_W + 24, ROLE_H + 56), radius=14, fill="ff" + FIELD, outline=None)
    c.text("This copy is on", ROLE[0] + ROLE_W, ROLE[1] - 14, 24, SOFT, "SemiBold", "ms")
    img = c.image()
    mark = svg_mask(MARK, 48)
    img.paste(Image.new("RGBA", mark.size, (255, 255, 255, 255)), (1280 - 48 - 36, 628 - 48 - 32), mark)
    return img


def dial(pair, step, steps):
    """The control: a round face with its value, in a ring of dots, one per choice. pair None: OFF."""
    c = A.Canvas(DIAL, DIAL)
    m, on = DIAL / 2.0, pair is not None
    for i in range(steps):
        a = math.radians(-135 + 270.0 * i / (steps - 1))
        x, y = m + 148 * math.sin(a), m - 148 * math.cos(a)
        if i == step:
            c.dot(x, y, 10, SIGNAL if on else SOFT)
        else:
            c.dot(x, y, 5, "5a6a90")
    c.dot(m, m, 126, KEY)
    c.ellipse((m - 125, m - 125, 250, 250), outline=SIGNAL if on else "5a6a90", width=4)
    if on:
        text = "%d/%d" % (2 * pair + 1, 2 * pair + 2)
        c.text("USB", m, m - 44, 32, KEY_INK, "SemiBold", "ms")
        c.text(text, m, m + 34, 88 if len(text) < 4 else 78 if len(text) < 5 else 70, KEY_INK, "Bold", "ms")
    else:
        c.text("OFF", m, m + 26, 80, KEY_INK, "Bold", "ms")
    return c.image()


def apply_key(pending):
    c = A.Canvas(APPLY_W, APPLY_H)
    c.panel((1, 1, APPLY_W - 2, APPLY_H - 2), radius=14, fill="ff" + (AMBER if pending else FIELD), outline=None if pending else "5a6a90", width=2)
    c.text("APPLY", APPLY_W / 2, APPLY_H / 2 + 14, 40, ON_AMBER if pending else SOFT, "Bold", "ms")
    return c.image()


def role_key(text, on):
    c = A.Canvas(ROLE_W, ROLE_H)
    c.panel((1, 1, ROLE_W - 2, ROLE_H - 2), radius=10, fill="ff" + (SOFT if on else FIELD), outline=None if on else "5a6a90", width=2)
    c.text(text, ROLE_W / 2, ROLE_H / 2 + 9, 26, FIELD if on else SOFT, "Bold", "ms")
    return c.image()


def note(text):
    c = A.Canvas(500, 40)
    c.text(text, 250, 28, 26, SOFT, "SemiBold", "ms")
    return c.image()


def lamps():
    """One frame per PairState of MasterTap.cpp, in its order. Shape and colour differ."""
    frames = []
    for kind in ("off", "ask", "start", "on", "alert", "alert", "start", "alert", "alert"):
        c = A.Canvas(LAMP, LAMP)
        m = LAMP / 2.0
        if kind in ("off", "start", "ask"):
            colour = {"off": SOFT, "start": SIGNAL, "ask": AMBER}[kind]
            c.ellipse((7, 7, LAMP - 14, LAMP - 14), outline=colour, width=3)
            if kind != "off":
                c.dot(m, m, 5, colour)
        elif kind == "on":
            c.dot(m, m, 13, SIGNAL)
        else:
            c.dot(m, m, 16, AMBER)
            c.text("!", m, m + 9, 27, ON_AMBER, "Bold", "ms")
        frames.append(c.image())
    return stack(frames)


def stack(frames):
    w, h = frames[0].size
    out = Image.new("RGBA", (w, h * len(frames)))
    for i, f in enumerate(frames):
        out.paste(f, (0, i * h))
    return out


# ---- the skin files

def bounds(b, focus="No", show="Show", when=None):
    d = {"version": 2 if when else 1, "acceptsHWFocus": focus, "showWhenDataModelInvalid": "Hide" if when else show,
         "whenVisible": "Always", "boundsType": "Absolute", "bounds": "%d %d %d %d" % tuple(b)}
    if when:
        d["additionalInvalidatingHandles"] = when
    return d


def entry(name, kind, data, b, param=None, **kw):
    remap = [] if param is None else [{"key": "Data", "value": "Parameter %d" % param}]
    return {"version": 2, "componentData": {"version": 1, "name": name, "type": kind, "data": data},
            "handle remapping": {"version": 1, "map": remap}, "bounds": bounds(b, **kw)}


def picture(name, img, b, when=None):
    return entry(name, "Image", {"version": 2, "imageType": "Regular", "colour": "0", "image": img}, b, when=when)


def strip(name, img, frames, b, param, when=None):
    return entry(name, "Image", {"version": 2, "imageType": "FilmStrip", "colour": "0", "image": img, "numFrames": frames,
                                 "handleName": "Data"}, b, param, when=when)


def button(name, on, off, b, param, when=None, step=1, steps=1):
    return entry(name, "Button", {"version": 2, "onImage": on, "offImage": off, "buttonId": step, "numButtonsInGroup": steps,
                                  "handleName": "Data", "gestureBehaviour": "Instant"}, b, param, show="Hide", when=when)


def value(name, size, colour, b, param):
    style = {"version": 1, "font": {"version": 1, "name": "Titillium Web", "style": "Regular", "height": float(size)},
             "colour": "ff" + colour, "justification": "horizontallyCentred verticallyCentred", "case": "Original"}
    return entry(name, "Label", {"version": 1, "textStyle": style, "type": "Value", "handleName": "Data"}, b, param, show="Hide")


def component(children, actions=(), ignore=False):
    clear = {"version": 1, "colour": "00000000", "image": ""}
    return {"version": 2, "actions": [{"version": 1, "onAction": on, "handler": handler, "handleName": "Data", "additionalData": data}
                                      for on, handler, data in actions],
            "backgroundData": {"version": 1, "focussed": clear, "unfocussed": clear}, "ignoreMousePresses": ignore,
            "disableCoarseDataWheel": False, "componentsData": children}


def main():
    params = json.load(open(os.path.join(PLUGIN, "build", "params.json")))["params"]
    index = {p["name"]: p["index"] for p in params}
    steps = {p["name"]: p["choices"] for p in params if p["kind"] == "choice"}
    assert len(steps["USB Output"]) == PAIRS + 1 and len(steps["Pair"]) == PAIRS
    master, output = ["IndexedEnabling/%d/2/Parameter %d" % (i, index["Mode"]) for i in (0, 1)]
    quiet, pending = ["IndexedEnabling/%d/2/Parameter %d" % (i, index["Pending"]) for i in (0, 1)]

    if os.path.isdir(OUT):
        shutil.rmtree(OUT)
    os.makedirs(OUT)
    save("bg.png", background(), opaque=True)
    save("dial.png", stack([dial(i - 1 if i else None, i, PAIRS + 1) for i in range(PAIRS + 1)]))
    save("bus.png", stack([dial(i, i, PAIRS) for i in range(PAIRS)]))
    save("bus_note.png", note("Set it to the pair of this USB bus"))
    save("lamps.png", lamps())
    for name, text in (("master", "OUT 1/2"), ("usb", "USB OUT")):
        save("role_%s.png" % name, role_key(text, False))
        save("role_%s_on.png" % name, role_key(text, True))
    save("apply.png", apply_key(False))
    save("apply_now.png", apply_key(True))

    face = (CX - DIAL // 2, DIAL_Y, DIAL, DIAL)
    # Turn it by a drag, by the data wheel (it alone takes the focus) or by Q-Link 1.
    # A double tap, or Enter, opens the MPC's large knob.
    def knob(img, frames):
        return component(
            [entry("dial", "Knob", {"version": 3, "knobType": "FilmStrip", "filmStrip": img, "numFrames": frames, "invert": False,
                                    "dragOrientation": "Vertical", "handleName": "Data"}, (0, 0, DIAL, DIAL))],
            [("Mouse Down", "Q-Link", ""), ("Double Click", "Show Overlay", OVERLAY), ("Enter Pressed", "Show Overlay", OVERLAY)])
    lost = {"version": 1, "onAction": "Focus Lost", "handler": "Focus Lost", "handleName": "Focus Lost", "additionalData": ""}
    big = component([entry("overlay", "KnobOverlay", {"version": 2, "BASE": 1, "actions": [lost], "overlayType": "Knob With Header",
                                                      "scaleType": "Linear", "polarityType": "Unipolar", "showMinusSign": True,
                                                      "handleName": "Data"}, (0, 0, 1280, 800), focus="Yes")], ignore=True)

    apply_box = (CX - APPLY_W // 2, APPLY_Y, APPLY_W, APPLY_H)
    comps = [picture("Background", "bg.png", (0, 0, 1280, 628)),
             entry("USB Output", "output dial", {"version": 1, "handleName": "Data"}, face, index["USB Output"], focus="Yes", when=[master]),
             strip("Lamp", "lamps.png", len(steps["State"]), (CX - LAMP // 2, DIAL_Y + DIAL - LAMP + 6, LAMP, LAMP), index["State"], [master]),
             # APPLY twice: the picture says whether there is something to apply; a press is the same.
             button("Apply", "apply.png", "apply.png", apply_box, index["Apply"], [master, quiet]),
             button("Apply now", "apply_now.png", "apply_now.png", apply_box, index["Apply"], [master, pending]),
             # On a USB bus: the same dial sets which pair this bus is, at once. APPLY sets it too, when it adds the copy.
             entry("Bus", "bus dial", {"version": 1, "handleName": "Data"}, face, index["Pair"], focus="Yes", when=[output]),
             picture("Bus note", "bus_note.png", (CX - 250, APPLY_Y + 26, 500, 40), [output]),
             *[button("Role " + n, "role_%s_on.png" % n, "role_%s.png" % n, (ROLE[0] + i * ROLE_W, ROLE[1], ROLE_W, ROLE_H), index["Mode"], step=i, steps=2)
               for i, n in enumerate(("master", "usb"))],
             value("Line", 34, INK, (CX - 310, LINE_Y, 620, 48), index["Status"])]

    solid = {"version": 1, "colour": "ff" + FIELD, "image": ""}
    page = component(comps)
    page["backgroundData"] = {"version": 1, "focussed": solid, "unfocussed": solid}
    tab = {"version": 1, "tabName": "USB", "fnKeyIndex": 0, "fnKeySubIndex": 0, "componentDefinition": page, "qlinkBoundsData": []}
    tui = {"pageData": {"version": 1, "componentDefinitions": {"version": 2, "importFiles": [], "localComponentDefinitions": [
                            {"key": "output dial", "value": knob("dial.png", PAIRS + 1)}, {"key": "bus dial", "value": knob("bus.png", PAIRS)}, {"key": OVERLAY, "value": big}]},
                        "replacementStrings": [{"key": "Parameter %d" % index[n], "value": c} for n, c in steps.items()],
                        "info": {"version": 1, "type": "CompleteDescription"}, "tabs": [tab]}}
    # An overlay carries two "version" keys, its own and its base's (ui-reference 1.8), which a dict cannot.
    text = json.dumps(tui, indent=1).replace('"BASE"', '"version"')
    open(os.path.join(OUT, "TUI.json"), "w").write(text)

    # The first knob of every row (13, 9, 5, 1), so that on an MPC with four knobs it is the first one in any bank.
    # APPLY is on no knob, so that a turn never applies anything.
    links = {"Q-Link %d" % i: index["USB Output"] if i % 4 == 1 else -1 for i in range(1, 17)}
    json.dump({"version": 4, "info": {"version": 1, "type": "CompleteDescription"},
               "Screen Mode Q-Links": {"version": 4, "map": [{"Tab": 1, "SubTab": 1, "Bank Direction": "RowTopDown", "Q-Links": links}]},
               "Program Mode Q-Links": links}, open(os.path.join(OUT, "Q-Links.json"), "w"), indent=1)
    print("wrote", os.path.relpath(OUT, ROOT))


if __name__ == "__main__":
    main()
