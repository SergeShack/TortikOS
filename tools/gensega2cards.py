#!/usr/bin/env python3
"""Draw the Sega CD's and Sega 32X's cards: SEGACD.png and 32X.png in
res/cards/classic.

The classic set's marks are each console's own shape or sign, simplified. The
Sega CD's is a disc, and the 32X's is the round-topped box itself, standing
on a Genesis with a cartridge in it; Sega's logos are left alone. Measured to the set as tools/genlorecard.py's card
is, and in the accents config/systems-rk3566.cfg gives.

There are no fancy cards: that set is photographs, and a fancy shelf borrows
these (see sys_card_paths in src/main.c).

    tools/gensega2cards.py
"""
import os

from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FONT = os.path.join(ROOT, "res", "fonts", "menu.ttf")
CLASSIC = os.path.join(ROOT, "res", "cards", "classic")

BLUE = (0x5F, 0xA8, 0xC4)
YELLOW = (0xD8, 0xBC, 0x4A)
W, H = 640, 820
STOCK = (28, 31, 42)
LABEL = (239, 239, 244)
RULE_Y, RULE_H, RADIUS, SS = 587, 12, 28, 4
CX, CY = W // 2 * SS, 300 * SS


def ring(d, r, color):
    d.ellipse([CX - r * SS, CY - r * SS, CX + r * SS, CY + r * SS], fill=color)


def disc(d, fill, stock):
    """A disc, with the light on it as two wedges cut out and a clear hub."""
    ring(d, 150, fill)
    for a in (-68, 112):
        box = [CX - 128 * SS, CY - 128 * SS, CX + 128 * SS, CY + 128 * SS]
        d.pieslice(box, a, a + 34, fill=stock)
    ring(d, 62, fill)
    ring(d, 48, stock)
    ring(d, 36, fill)
    ring(d, 18, stock)


def box(d, x0, y0, x1, y1, r, color, corners=(True,) * 4):
    d.rounded_rectangle([CX + x0 * SS, CY + y0 * SS, CX + x1 * SS, CY + y1 * SS],
                        radius=r * SS, fill=color, corners=corners)


def mushroom(d, fill, stock):
    """The 32X with a cartridge in it, on a Genesis."""
    top = (True, True, False, False)
    box(d, -58, -146, 58, -60, 10, fill, top)
    box(d, -112, -86, 112, 44, 74, stock, top)
    box(d, -100, -74, 100, 34, 62, fill, top)
    box(d, -64, -44, 64, -32, 6, stock)
    box(d, -190, 46, 190, 128, 20, fill)
    box(d, -166, 78, -96, 88, 5, stock)
    box(d, 96, 78, 166, 88, 5, stock)


def card(name, color, mark):
    im = Image.new("RGBA", (W * SS, H * SS), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle([0, 0, W * SS - 1, H * SS - 1], radius=RADIUS * SS,
                        fill=STOCK + (255,))
    d.rectangle([0, RULE_Y * SS, W * SS - 1, (RULE_Y + RULE_H) * SS - 1],
                fill=color + (255,))
    mark(d, color + (255,), STOCK + (255,))
    im = im.resize((W, H), Image.LANCZOS)
    d = ImageDraw.Draw(im)
    d.text((W // 2, 727), name, font=ImageFont.truetype(FONT, 54),
           fill=LABEL + (255,), anchor="ms")
    return im


if __name__ == "__main__":
    for file, *of in (("SEGACD.png", "SEGA CD", BLUE, disc),
                      ("32X.png", "SEGA 32X", YELLOW, mushroom)):
        card(*of).save(os.path.join(CLASSIC, file))
        print(file)
