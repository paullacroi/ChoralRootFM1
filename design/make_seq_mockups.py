#!/usr/bin/env python3
"""Draw the step sequencer's screens (docs/SEQUENCER.md) as mock-ups.

  python3 design/make_seq_mockups.py     # writes design/choralroot-fm1-seq-screens.png

Pillow and the repository's Inter Tight. These are drawings of the design, made before the code: the firmware draws
with its own fonts (M, CRX, CRB) and its own layout code, so sizes and spacing are approximate. Each screen is the
FM-1's 240 x 240 at 2x.
"""
import os

from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
FONT = os.path.join(HERE, "..", "assets", "fonts", "InterTight[wght].ttf")
OUT = os.path.join(HERE, "choralroot-fm1-seq-screens.png")

S = 2                                    # scale: the 240 x 240 screen drawn at 480 x 480
BG, PANEL = (12, 12, 14), (8, 8, 9)
RED, WHITE, GREY, DIM, DARK = (232, 62, 50), (242, 240, 236), (150, 150, 156), (80, 80, 86), (38, 38, 42)
BLUE, ORANGE, KWHITE, GREEN = (64, 96, 236), (244, 134, 40), (242, 240, 236), (46, 196, 124)
KCOL = [BLUE, ORANGE, KWHITE, GREEN]


def font(px, bold=False):
    f = ImageFont.truetype(FONT, px * S)
    try:
        f.set_variation_by_axes([700 if bold else 500])
    except Exception:
        pass
    return f


def R(x0, y0, x1, y1):
    return [x0 * S, y0 * S, x1 * S, y1 * S]


def text(d, xy, s, px, col, bold=False, anchor="la"):
    d.text((xy[0] * S, xy[1] * S), s, font=font(px, bold), fill=col, anchor=anchor)


def top(d, left, right="", dial=None):
    text(d, (6, 4), left, 15, RED, bold=True)
    if right:
        text(d, (214 if dial is not None else 234, 4), right, 15, RED if right.startswith("Rec") else WHITE, True, "ra")
    if dial is not None:
        d.arc(R(218, 4, 236, 22), 0, 360, fill=DIM, width=2 * S)
        d.arc(R(218, 4, 236, 22), -90, -90 + int(360 * dial), fill=RED, width=3 * S)


def page_row(d, steps, y=30, h=46, play=None, held=(), cursor=None, ticks=()):
    """the page: 16 cells, one per white key; a filled cell's height is its velocity"""
    w = 14
    for i in range(16):
        x = 1 + i * 15
        d.rectangle(R(x, y, x + w - 1, y + h), fill=DARK)
        v = steps.get(i)
        if v:
            hh = int((h - 4) * v / 127)
            d.rectangle(R(x + 1, y + h - hh, x + w - 2, y + h - 1), fill=WHITE if i not in held else (255, 214, 120))
        if i in ticks:
            d.rectangle(R(x + 3, y + h + 3, x + w - 4, y + h + 5), fill=GREEN)
        if play == i:
            d.rectangle(R(x - 1, y - 1, x + w, y + h + 1), outline=RED, width=2 * S)
        if i in held:
            d.rectangle(R(x - 1, y - 1, x + w, y + h + 1), outline=WHITE, width=2 * S)
        if cursor == i:
            d.rectangle(R(x - 1, y - 1, x + w, y + h + 1), outline=RED, width=2 * S)
    for i in range(16):                                   # the step numbers under the row, every fourth
        if i % 4 == 0:
            text(d, (1 + i * 15 + 7, y + h + 7), str(i + 1), 9, GREY, anchor="ma")


def overview(d, pages, shown=0, y=96):
    """the four pages as four thin rows of 16 (the loop's step grid)"""
    for p in range(4):
        for i in range(16):
            x = 22 + i * 13
            on = i in pages.get(p, ())
            col = (WHITE if p == shown else GREY) if on else (DARK if p == shown else (26, 26, 29))
            d.rectangle(R(x, y + p * 7, x + 10, y + p * 7 + 4), fill=col)
        text(d, (4, y + p * 7 - 3), "P%d" % (p + 1), 8, WHITE if p == shown else DIM)


def lanes(d, rows, y=168, sel=0, play=None, muted=()):
    names = ["CHD1", "CHD2", "CHD3", "BASS", "DRUM"]
    for t in range(5):
        yy = y + t * 13
        text(d, (4, yy), names[t], 9, (RED if t == sel else WHITE) if t not in muted else DIM, bold=t == sel)
        for i in range(16):
            x = 44 + i * 12
            on = i in rows[t]
            col = DIM if t in muted else (WHITE if t == sel else GREY)
            d.ellipse(R(x, yy + 2, x + 7, yy + 9), fill=col if on else (30, 30, 33))
        if play is not None and t not in muted:
            p = play[t] if isinstance(play, list) else play
            x = 44 + p * 12
            d.ellipse(R(x - 1, yy + 1, x + 8, yy + 10), outline=RED, width=S)


def knob_row(d, cells, y=168, hot=None):
    for k, (label, value) in enumerate(cells):
        x = k * 60
        col = KCOL[k]
        if label == "-":
            text(d, (x + 30, y + 26), "–", 22, DIM, anchor="ma")
            continue
        if hot == k:
            d.rectangle(R(x + 2, y, x + 57, y + 70), fill=(28, 28, 32))
        text(d, (x + 30, y + 2), label, 11, col, anchor="ma")
        text(d, (x + 30, y + 26), value, 22 if len(value) < 6 else 16, col, bold=True, anchor="ma")
        d.rectangle(R(x + 4, y + 66, x + 56, y + 67), fill=col)


def foot(d, s):
    text(d, (120, 227), s, 10, WHITE, anchor="ma")


def strip(d, used, sel, queued=None, dirty=(), y=30):
    for i in range(16):
        x = 1 + i * 15
        box = R(x, y, x + 13, y + 22)
        if i == sel:
            d.rectangle(box, fill=RED)
        elif i in used:
            d.rectangle(box, fill=(110, 110, 116))
        else:
            d.rectangle(box, outline=DIM, width=S)
        if queued == i:
            d.rectangle(R(x - 1, y - 1, x + 14, y + 23), outline=WHITE, width=2 * S)
        if i in dirty:
            d.rectangle(R(x + 9, y + 1, x + 12, y + 4), fill=WHITE)
        text(d, (x + 7, y + 5), str(i + 1), 9, WHITE if (i in used or i == sel) else GREY, anchor="ma")


CHD1 = {0: 100, 4: 100, 8: 100, 12: 100, 6: 70, 14: 70}
ROWS = [[0, 4, 8, 12, 6, 14], [2, 10], [3, 7, 11, 15], [0, 3, 6, 8, 11, 14], [0, 4, 8, 12, 2, 6, 10, 14]]


def scr_grid(d):
    top(d, "CHORD 1 · page 1", "■")
    page_row(d, CHD1, ticks=(6, 14))
    overview(d, {0: CHD1.keys(), 1: (0, 4, 8, 12)}, 0)
    text(d, (120, 130), "Am7", 30, WHITE, bold=True, anchor="ma")
    lanes(d, ROWS)


def scr_held(d, page2=False):
    top(d, "CHORD 1 · page 1", "■")
    page_row(d, CHD1, held=(4,), ticks=(6, 14))
    overview(d, {0: CHD1.keys(), 1: (0, 4, 8, 12)}, 0)
    text(d, (120, 126), "Dm7", 34, (255, 214, 120), bold=True, anchor="ma")
    if page2:
        knob_row(d, [("Ratchet", "x2"), ("Condition", "1:2"), ("Voicing", "+2"), ("-", "")], hot=1)
    else:
        knob_row(d, [("Note", "D"), ("Length", "1"), ("Velocity", "100"), ("Chance", "75%")], hot=3)


def scr_drums(d):
    top(d, "T5 DRUMS · page 1", "■")
    rows = {"KICK": (0, 4, 8, 12), "SNARE": (4, 12), "CLAP": (12,), "HAT": (0, 2, 4, 6, 8, 10, 12, 14), "OPEN": (15,)}
    for r, (name, hits) in enumerate(rows.items()):
        y = 30 + r * 19
        shown = name == "HAT"
        text(d, (2, y + 2), name, 9, RED if shown else GREY, bold=shown)
        for i in range(16):
            x = 40 + i * 12.4
            on = i in hits
            col = (WHITE if shown else (150, 150, 156)) if on else (DARK if shown else (26, 26, 29))
            d.rectangle(R(x, y, x + 10, y + 14), fill=col)
    text(d, (120, 130), "lane: HAT  ·  F#5: next lane", 11, GREY, anchor="ma")
    lanes(d, ROWS, sel=4)


def scr_rec(d):
    top(d, "CHORD 2 · page 1", "Rec 2.3", dial=0.45)
    page_row(d, {2: 100, 10: 100, 6: 90}, play=6)
    overview(d, {0: (2, 6, 10), 1: (2, 10)}, 0)
    text(d, (120, 130), "G", 30, WHITE, bold=True, anchor="ma")
    lanes(d, ROWS, sel=1, play=[6, 6, 6, 6, 6], muted=(2,))


def scr_step(d):
    top(d, "CHORD 1 · page 1", "Rec · Step", dial=0.0)
    page_row(d, {0: 100, 1: 100, 2: 100, 3: 100, 4: 100, 5: 100}, cursor=6)
    overview(d, {0: range(6)}, 0)
    text(d, (120, 118), "step 7 / 16", 13, GREY, anchor="ma")
    text(d, (120, 132), "Fmaj7", 20, WHITE, bold=True, anchor="ma")
    lanes(d, [list(range(6)), [], [], [], []], y=156)
    foot(d, "OCT-: back · OCT+: rest · REC: done")


def scr_pattern(d, page2=False):
    top(d, "Pattern 3", "next: 4" if page2 else "▶ 1.3", dial=0.3)
    strip(d, used=(0, 1, 2, 4), sel=2, queued=3 if page2 else None, dirty=(2,))
    for t in range(5):
        y = 62 + t * 18
        text(d, (4, y), ["CHD1", "CHD2", "CHD3", "BASS", "DRUM"][t], 9, RED if t == 0 else GREY, bold=t == 0)
        for i in range(16):
            x = 44 + i * 12
            d.rectangle(R(x, y + 1, x + 9, y + 9), fill=(WHITE if t == 0 else GREY) if i in ROWS[t] else (30, 30, 33))
    if page2:
        knob_row(d, [("Metronome", "On"), ("Count-in", "On"), ("Level", "100"), ("-", "")])
    else:
        knob_row(d, [("Length", "16"), ("Speed", "x1"), ("Swing", "58%"), ("Transpose", "0")], hot=2)


def scr_grids(d):
    top(d, "Drums · Grids", "")
    text(d, (120, 40), "Grids", 34, WHITE, bold=True, anchor="ma")
    text(d, (120, 86), "the map's X, Y and density", 12, GREY, anchor="ma")
    text(d, (120, 118), "OCT+: fill T5 (32 steps)", 14, GREEN, bold=True, anchor="ma")
    text(d, (120, 138), "REC held: undo", 11, GREY, anchor="ma")
    knob_row(d, [("Map X", "64"), ("Map Y", "40"), ("Density", "72%"), ("-", "")])


SCREENS = [
    (scr_grid, "1 · GRID (SEQ tapped): CHORD 1, page 1, stopped"),
    (scr_held, "2 · step 5 held (C4): Dm7 played into it; KNOB 4 turned"),
    (lambda d: scr_held(d, True), "3 · step held, SELECT: page 2 (ratchet, condition, voicing)"),
    (scr_drums, "4 · T5 DRUMS: five lanes, HAT shown (a tap toggles it)"),
    (scr_rec, "5 · playing, live recording on CHORD 2; CHORD 3 muted"),
    (scr_step, "6 · step entry (REC, stopped): the cursor on step 7"),
    (scr_pattern, "7 · PATTERN menu (PLAY held): pattern 3, page 1, Swing turned"),
    (lambda d: scr_pattern(d, True), "8 · PATTERN menu page 2; pattern 4 queued for the bar's end"),
    (scr_grids, "9 · SEQ held, the Grids page: OCT+ fills T5"),
]


def main():
    cols, rows = 3, 3
    cw, ch, pad, cap = 240 * S, 240 * S, 24, 34
    W = cols * cw + (cols + 1) * pad
    H = 70 + rows * (ch + cap + pad) + pad
    img = Image.new("RGB", (W, H), BG)
    d0 = ImageDraw.Draw(img)
    d0.text((pad, 22), "ChoralRoot FM-1 step sequencer mock-ups (docs/SEQUENCER.md)", font=ImageFont.truetype(FONT, 30),
            fill=WHITE)
    d0.text((W - pad, 30), "FM-1 · 240x240 screens", font=ImageFont.truetype(FONT, 20), fill=GREY, anchor="ra")
    for n, (fn, caption) in enumerate(SCREENS):
        c, r = n % cols, n // cols
        x, y = pad + c * (cw + pad), 70 + r * (ch + cap + pad)
        tile = Image.new("RGB", (cw, ch), PANEL)
        fn(ImageDraw.Draw(tile))
        img.paste(tile, (x, y))
        d0.rectangle([x - 1, y - 1, x + cw, y + ch], outline=(48, 48, 52), width=2)
        d0.text((x + cw // 2, y + ch + 8), caption, font=ImageFont.truetype(FONT, 18), fill=WHITE, anchor="ma")
    img.save(OUT)
    print("wrote", OUT)


if __name__ == "__main__":
    main()
