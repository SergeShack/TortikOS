#!/usr/bin/env python3
"""Draw ScummVM's card: res/cards/classic/SCUMMVM.png.

The classic set's marks are each console's own shape or sign, simplified.
ScummVM is no console: its games were played on a computer with a mouse, so the
mark is a monitor with the pointer on it. ScummVM's own logo is left alone.
Measured to the set as tools/genlorecard.py's card is, and in the accent
config/systems-rk3566.cfg gives.

There is no fancy card: that set is photographs, and a fancy shelf borrows this
one (see sys_card_paths in src/main.c).

    tools/genscummvmcard.py
"""
import os

from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FONT = os.path.join(ROOT, "res", "fonts", "menu.ttf")
CLASSIC = os.path.join(ROOT, "res", "cards", "classic", "SCUMMVM.png")

ORANGE = (0xE0, 0x8A, 0x4F)
W, H = 640, 820
STOCK = (28, 31, 42)
LABEL = (239, 239, 244)
RULE_Y, RULE_H, RADIUS, SS = 587, 12, 28, 4
CX, CY = W // 2 * SS, 300 * SS

# The mouse pointer's outline, from its tip
POINTER = [(0, 0), (0, 124), (29, 97), (48, 142), (71, 132), (52, 88), (91, 88)]


def monitor(d, fill, stock):
    """The monitor on its foot, its screen cut out, and the pointer on that."""
    def at(x, y):
        return CX + x * SS, CY + y * SS

    def box(x0, y0, x1, y1, r, color):
        d.rounded_rectangle([*at(x0, y0), *at(x1, y1)], radius=r * SS, fill=color)

    box(-190, -150, 190, 104, 24, fill)
    box(-160, -120, 160, 74, 10, stock)
    d.polygon([at(-46, 104), at(46, 104), at(62, 134), at(-62, 134)], fill=fill)
    box(-112, 128, 112, 152, 10, fill)
    d.polygon([at(x - 40, y - 94) for x, y in POINTER], fill=fill)


def card(name, color):
    im = Image.new("RGBA", (W * SS, H * SS), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle([0, 0, W * SS - 1, H * SS - 1], radius=RADIUS * SS,
                        fill=STOCK + (255,))
    d.rectangle([0, RULE_Y * SS, W * SS - 1, (RULE_Y + RULE_H) * SS - 1],
                fill=color + (255,))
    monitor(d, color + (255,), STOCK + (255,))
    im = im.resize((W, H), Image.LANCZOS)
    d = ImageDraw.Draw(im)
    d.text((W // 2, 727), name, font=ImageFont.truetype(FONT, 54),
           fill=LABEL + (255,), anchor="ms")
    return im


if __name__ == "__main__":
    card("SCUMMVM", ORANGE).save(CLASSIC)
    print(CLASSIC)
