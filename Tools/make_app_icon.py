"""Make the packaged game's icon, Build/Windows/Application.ico, from the key art.

    uv run --with pillow python Tools/make_app_icon.py [--preview sheet.png]

UnrealBuildTool bakes Build/Windows/Application.ico into the game exe, and UAT puts it on the launcher exe at the
top of the package. Sizes 16 to 256. From 48 px up the crop shows the ant's head, thorax and the upright leaf; at
16, 24 and 32 px a tighter crop (head and the leaf's lower half) with a little more colour and contrast, so the
green leaf and the copper head still read. Rounded corners. Pillow writes the image data fresh, so the icon carries
no metadata from the source (strip_image_metadata.py does not read .ico files).
"""

import argparse
import os

from PIL import Image, ImageDraw, ImageEnhance, ImageFilter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SOURCE = os.path.join(ROOT, "Art", "Concept", "Codex", "2026-11-14", "key-art-v3", "01-cover-copper-lead-master.png")
OUT = os.path.join(ROOT, "Build", "Windows", "Application.ico")
SIZES = [16, 24, 32, 48, 64, 128, 256]
# Crops in the 630x500 cover's coordinates (the master has the same framing, larger).
BIG = (55, 45, 385, 375)     # head, leaf, thorax
SMALL = (95, 140, 330, 375)  # head and the leaf's lower half


def make(src, s):
    f = src.size[0] / 630
    x0, y0, x1, y1 = BIG if s >= 48 else SMALL
    im = src.crop((int(x0 * f), int(y0 * f), int(x1 * f), int(y1 * f))).resize((s, s), Image.LANCZOS)
    if s <= 32:
        im = ImageEnhance.Color(im).enhance(1.35)
        im = ImageEnhance.Contrast(im).enhance(1.2)
        im = im.filter(ImageFilter.UnsharpMask(radius=1, percent=60, threshold=0))
    im = im.convert("RGBA")
    mask = Image.new("L", (s * 4, s * 4), 0)
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, s * 4 - 1, s * 4 - 1), radius=int(s * 4 * 0.18), fill=255)
    im.putalpha(mask.resize((s, s), Image.LANCZOS))
    return im


def main():
    p = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    p.add_argument("--source", default=SOURCE)
    p.add_argument("--out", default=OUT)
    p.add_argument("--preview", help="also write a preview sheet (all sizes, 16-32 px enlarged, on light and dark)")
    a = p.parse_args()
    src = Image.open(a.source).convert("RGB")
    imgs = {s: make(src, s) for s in SIZES}
    os.makedirs(os.path.dirname(a.out), exist_ok=True)
    imgs[256].save(a.out, format="ICO", sizes=[(s, s) for s in SIZES], append_images=[imgs[s] for s in SIZES[:-1]])
    print(f"Wrote {a.out} ({', '.join(str(s) for s in SIZES)} px)")
    if a.preview:
        sh = Image.new("RGBA", (900, 300), (255, 255, 255, 255))
        x = 0
        for s in SIZES:
            sh.alpha_composite(imgs[s], (x, 0))
            x += s + 10
        x = 0
        for s in (16, 24, 32):
            sh.alpha_composite(imgs[s].resize((s * 4, s * 4), Image.NEAREST), (x, 290 - s * 4))
            x += s * 4 + 10
        dark = Image.new("RGBA", (300, 40), (32, 32, 32, 255))
        x = 4
        for s in (16, 24, 32):
            dark.alpha_composite(imgs[s], (x, 4))
            x += s + 10
        sh.alpha_composite(dark, (560, 260))
        sh.convert("RGB").save(a.preview)
        print(f"Preview {a.preview}")


if __name__ == "__main__":
    main()
