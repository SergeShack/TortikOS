#!/usr/bin/env python3
"""Draw the Nintendo 64's card: res/cards/classic/N64.png.

The classic set's marks are each console's own shape or sign, simplified. The
Nintendo 64's is its pad, with three handles and the stick over the middle one;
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


# The right half of the pad's outline from the front, from the middle of its top
# edge to the tip of the middle handle: cubic curves, each from where the last
# one ended. The left half is its mirror.
OUTLINE = [(0, -92),
           (30, -92), (52, -94), (78, -100),
           (128, -112), (178, -104), (196, -58),
           (212, -14), (222, 46), (216, 92),
           (211, 128), (166, 132), (154, 98),
           (144, 66), (136, 40), (112, 30),
           (86, 20), (54, 24), (47, 50),
           (43, 70), (42, 92), (36, 118),
           (30, 146), (12, 150), (0, 150)]


def outline():
    half = [OUTLINE[0]]
    for i in range(0, len(OUTLINE) - 1, 3):
        p = OUTLINE[i:i + 4]
        for k in range(1, 41):
            t = k / 40
            w = ((1 - t) ** 3, 3 * t * (1 - t) ** 2, 3 * t * t * (1 - t), t ** 3)
            half.append(tuple(sum(c * q[axis] for c, q in zip(w, p)) for axis in (0, 1)))
    return half + [(-x, y) for x, y in reversed(half)]


def pad(d, fill, stock):
    """The pad, and cut out of it the d-pad, the stick in its ring, Start, and
    the A, B and four C buttons."""
    def at(x, y):
        return CX + x * SS, CY + (y - 22) * SS

    def disc(x, y, r, color):
        x, y = at(x, y)
        d.ellipse([x - r * SS, y - r * SS, x + r * SS, y + r * SS], fill=color)

    def box(x0, y0, x1, y1, r, color):
        d.rounded_rectangle([*at(x0, y0), *at(x1, y1)], radius=r * SS, fill=color)

    d.polygon([at(*p) for p in outline()], fill=fill)

    box(-164, -49, -98, -27, 4, stock)
    box(-142, -71, -120, -5, 4, stock)
    disc(0, -60, 10, stock)
    disc(0, 6, 33, stock)
    disc(0, 6, 21, fill)
    disc(66, -42, 13, stock)
    disc(90, -12, 13, stock)
    for x, y in ((139, -72), (115, -48), (163, -48), (139, -24)):
        disc(x, y, 10, stock)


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
