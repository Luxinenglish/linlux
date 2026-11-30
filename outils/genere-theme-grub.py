#!/usr/bin/env python3
# Régénère les images du thème GRUB à partir du splash Linlux :
#   python3 outils/genere-theme-grub.py config/bootloaders/grub-pc/splash.png config/bootloaders/grub-pc/live-theme
import sys
from PIL import Image, ImageDraw, ImageFilter
src, out = sys.argv[1], sys.argv[2]
W, H = 1280, 720
sp = Image.open(src).convert("RGB")
fond = sp.getpixel((5, 5))
bg = Image.new("RGB", (W, H), fond)
# splash réduit et remonté : logo en haut, place pour le menu en bas
s = 0.78
sp2 = sp.resize((int(sp.width*s), int(sp.height*s)), Image.LANCZOS)
ox, oy = (W - sp2.width)//2, -70
# masque : fondu doux sur les bords pour se fondre dans le fond
mask = Image.new("L", sp2.size, 0)
d = ImageDraw.Draw(mask)
m = 40
d.rectangle([m, m, sp2.width-m, sp2.height-m], fill=255)
mask = mask.filter(ImageFilter.GaussianBlur(30))
bg.paste(sp2, (ox, oy), mask)
# assombrir progressivement le bas (lisibilité du menu)
ov = Image.new("L", (W, H), 0)
d = ImageDraw.Draw(ov)
for y in range(H):
    t = max(0, (y - 330) / (H - 330))
    d.line([(0, y), (W, y)], fill=int(170 * min(1, t)**1.2))
bg = Image.composite(Image.new("RGB", (W, H), (4, 6, 14)), bg, ov)
bg.save(out + "/fond.png", optimize=True)

def panneau(prefix, rgba, border, r, size=48):
    """9 morceaux pour un cadre arrondi (styles GRUB *_c, *_n, *_ne...)."""
    big = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    d = ImageDraw.Draw(big)
    d.rounded_rectangle([0, 0, size-1, size-1], radius=r, fill=rgba,
                        outline=border, width=1 if border else 0)
    c = r  # taille des coins
    parts = {
        "nw": (0, 0, c, c), "n": (c, 0, size-c, c), "ne": (size-c, 0, size, c),
        "w": (0, c, c, size-c), "c": (c, c, size-c, size-c), "e": (size-c, c, size, size-c),
        "sw": (0, size-c, c, size), "s": (c, size-c, size-c, size), "se": (size-c, size-c, size, size),
    }
    for k, box in parts.items():
        big.crop(box).save(f"{out}/{prefix}_{k}.png")

panneau("menu", (10, 14, 32, 200), (95, 168, 224, 110), 14)
panneau("select", (43, 110, 160, 235), (95, 168, 224, 255), 6, 24)
# barre de progression (compte à rebours)
panneau("barre", (20, 26, 52, 220), None, 4, 16)
panneau("barre_hl", (95, 168, 224, 255), None, 4, 16)
