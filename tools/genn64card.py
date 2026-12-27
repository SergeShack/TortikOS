#!/usr/bin/env python3
"""Draw the Nintendo 64's card: res/cards/classic/N64.png.

The classic set's marks are each console's own shape or sign, simplified. The
Nintendo 64's is its pad, with three handles and the stick in the middle one;
Nintendo's own logo is left alone. Measured to the set as tools/genlorecard.py's
card is, and in the accent config/systems-rk3566.cfg gives.

There is no fancy card: that set is photographs, and a fancy shelf borrows this
one (see sys_card_paths in src/main.c).

    tools/genn64card.py
"""
import os

from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FONT = os.path.join(ROOT, "res", "fonts", "menu.ttf")
CLASSIC = os.path.join(ROOT, "res", "cards", "classic", "N64.png")

GREEN = (0x6F, 0xBF, 0x8B)
W, H = 640, 820
STOCK = (28, 31, 42)
LABEL = (239, 239, 244)
RULE_Y, RULE_H, RADIUS, SS = 587, 12, 28, 4
CX, CY = W // 2 * SS, 300 * SS


def pad(d, fill, stock):
    """The pad from the front: the body, a handle down each side and one in the
    middle, and in card stock the d-pad, the stick, and the buttons."""
    def at(x, y):
        return CX + x * SS, CY + y * SS

    def bar(points, w):
        d.line([at(*p) for p in points], fill=fill, width=w * SS)
        for p in points:
            disc(p[0], p[1], w / 2, fill)

    def disc(x, y, r, color):
        x, y = at(x, y)
        d.ellipse([x - r * SS, y - r * SS, x + r * SS, y + r * SS], fill=color)

    def box(x0, y0, x1, y1, r, color):
        d.rounded_rectangle([*at(x0, y0), *at(x1, y1)], radius=r * SS, fill=color)

    box(-196, -104, 196, 18, 60, fill)
    bar([(-150, -40), (-172, 92)], 82)
    bar([(150, -40), (172, 92)], 82)
    bar([(0, -40), (0, 124)], 86)

    box(-164, -57, -100, -37, 5, stock)
    box(-142, -79, -122, -15, 5, stock)
    disc(0, 20, 27, stock)
    disc(0, 20, 14, fill)
    disc(0, -62, 11, stock)
    disc(76, -20, 15, stock)
    disc(108, 6, 15, stock)
    for x, y in ((146, -80), (118, -54), (174, -54), (146, -28)):
        disc(x, y, 11, stock)


def card(name, color):
    im = Image.new("RGBA", (W * SS, H * SS), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle([0, 0, W * SS - 1, H * SS - 1], radius=RADIUS * SS,
                        fill=STOCK + (255,))
    d.rectangle([0, RULE_Y * SS, W * SS - 1, (RULE_Y + RULE_H) * SS - 1],
                fill=color + (255,))
    pad(d, color + (255,), STOCK + (255,))
    im = im.resize((W, H), Image.LANCZOS)
    d = ImageDraw.Draw(im)
    d.text((W // 2, 727), name, font=ImageFont.truetype(FONT, 54),
           fill=LABEL + (255,), anchor="ms")
    return im


if __name__ == "__main__":
    card("NINTENDO 64", GREEN).save(CLASSIC)
    print(CLASSIC)
