#!/usr/bin/env python3
"""Menu art. make_art.py COVER OUT_DIR

COVER: the 1992 box, 423x236 (Wikipedia, "Final Fantasy V Box JAP.jpg").
Writes icon.png (48x48, Bartz and Boko from the cover) and banner.png (256x128,
the cover's logo cut out, with a white edge, depth and a shadow)."""
import sys
import numpy as np
from PIL import Image, ImageDraw, ImageFilter
from scipy import ndimage as nd

cover, out = sys.argv[1:3]

# Icon: the two characters; the end of the logo beside them becomes sky.
c = Image.open(cover).convert("RGB")
ImageDraw.Draw(c).rectangle((240, 0, 282, 150), fill=c.getpixel((200, 20)))
c.crop((256, 34, 423, 201)).resize((48, 48), Image.LANCZOS).filter(ImageFilter.UnsharpMask(0.7, 80, 0)).save(f"{out}/icon.png")

# Logo: the cover's, everything that is not white, on a white edge with a blue side and a shadow.
S, W, H = 4, 1024, 512
logo = Image.open(cover).convert("RGB").crop((8, 50, 281, 134))
k = min(108 * S / logo.height, 236 * S / logo.width)
size = (round(logo.width * k), round(logo.height * k))
logo = logo.resize(size, Image.LANCZOS)
pad = 28
ink = Image.new("L", (size[0] + 2 * pad, size[1] + 2 * pad))
ink.paste(Image.eval(logo.convert("L"), lambda v: 255 if v < 215 else 0), (pad, pad))
lab, n = nd.label(np.asarray(ink) > 0, np.ones((3, 3)))
keep = np.bincount(lab.ravel()) > 900; keep[0] = False
fat = nd.binary_dilation(keep[lab], iterations=11)
fat = nd.binary_closing(fat, iterations=10)
fat = Image.fromarray((fat * 255).astype("uint8")).filter(ImageFilter.GaussianBlur(2)).point(lambda v: max(0, min(255, (v - 95) * 4)))
x, y, depth = (W - fat.width) // 2 - 5, (H - fat.height) // 2 - 6, 12
canvas = Image.new("RGBA", (W, H))
shadow = Image.new("L", (W, H)); shadow.paste(fat.point(lambda v: v * 170 // 255), (x + depth + 6, y + depth + 8))
canvas.putalpha(shadow.filter(ImageFilter.GaussianBlur(8)))
for d in range(depth, 0, -1):
    t = 1 - d / depth
    canvas.paste(Image.new("RGBA", fat.size, (int(40 + 40 * t), int(50 + 50 * t), int(120 + 60 * t), 255)), (x + d, y + d), fat)
face = Image.new("RGB", fat.size, (255, 255, 255)); face.paste(logo, (pad, pad))
canvas.paste(face.convert("RGBA"), (x, y), fat)
canvas.resize((256, 128), Image.LANCZOS).save(f"{out}/banner.png")
