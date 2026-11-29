"""Off/on pairs of the L3 contact shadow: find the disc from the difference, measure it, and make a contact sheet.

uv run --with numpy --with pillow python Tools/shadow_pairs.py <sheet.png> <prefix-a> [<prefix-b> ...]

Each prefix names a pair <prefix>-off.png and <prefix>-on.png. The disc is where the on shot is darker than the off one:
the ratio of linear luminance (on / off) is box-blurred over 9 px and its minimum taken inside a search window (env
WIN="x0,y0,x1,y1", default the middle half across and from a quarter to seven eighths down, where the follow camera holds
the ant: foliage and clouds move between the two shots), only where the off shot is not near black. Printed per pair: the disc's centre (px), the darkest blurred ratio, the darkest 1 % and 5 % of the raw
ratio inside 120 px of the centre, the pixels under 0.8 and 0.6 there, and the mean ratio of the 40 x 40 px round the
centre. The sheet stacks one row per pair: off | on, a 320 x 200 px crop round the disc, scaled 2x, with its name.
"""
import os
import sys
import numpy as np
from PIL import Image, ImageDraw


def lin(path):
    a = np.asarray(Image.open(path).convert("RGB"), dtype=np.float32) / 255.0
    a = np.where(a <= 0.04045, a / 12.92, ((a + 0.055) / 1.055) ** 2.4)
    return a @ np.array([0.2126, 0.7152, 0.0722], dtype=np.float32)


def box(a, r):
    c = np.cumsum(np.cumsum(np.pad(a, ((r + 1, r), (r + 1, r)), mode="edge"), 0), 1)
    k = 2 * r + 1
    return (c[k:, k:] - c[:-k, k:] - c[k:, :-k] + c[:-k, :-k]) / (k * k)


def main():
    sheet_path, prefixes = sys.argv[1], sys.argv[2:]
    rows = []
    print(f"{'pair':40s} centre      blur  dark1% dark5%  <0.8  <0.6  mean40")
    for p in prefixes:
        off, on = lin(p + "-off.png"), lin(p + "-on.png")
        ratio = np.where(off > 0.004, on / np.maximum(off, 1e-4), 1.0)
        ratio = np.clip(ratio, 0.0, 2.0)
        b = box(ratio, 4)
        h, w = b.shape
        # Search window (env WIN="x0,y0,x1,y1"; default the middle of the frame, where the follow camera holds the ant):
        # foliage and clouds move between the two shots and darken spots elsewhere.
        wx0, wy0, wx1, wy1 = (int(v) for v in os.environ.get("WIN", f"{w // 4},{h // 4},{3 * w // 4},{7 * h // 8}").split(","))
        inner = b[wy0:wy1, wx0:wx1]
        y, x = np.unravel_index(np.argmin(inner), inner.shape)
        y, x = y + wy0, x + wx0
        yy, xx = np.ogrid[:h, :w]
        near = (yy - y) ** 2 + (xx - x) ** 2 <= 120 ** 2
        rn = ratio[near]
        d1, d5 = np.percentile(rn, 1), np.percentile(rn, 5)
        m40 = ratio[max(0, y - 20):y + 20, max(0, x - 20):x + 20].mean()
        name = p.replace("\\", "/").split("/")[-1]
        print(f"{name:40s} {x:4d},{y:4d}  {b[y, x]:.2f}  {d1:.2f}   {d5:.2f}  {int((rn < 0.8).sum()):5d} {int((rn < 0.6).sum()):5d}  {m40:.2f}")
        cw, ch = 320, 200
        x0 = int(np.clip(x - cw // 2, 0, w - cw))
        y0 = int(np.clip(y - ch // 2, 0, h - ch))
        tiles = []
        for s in ("off", "on"):
            im = Image.open(f"{p}-{s}.png").convert("RGB").crop((x0, y0, x0 + cw, y0 + ch)).resize((cw * 2, ch * 2), Image.LANCZOS)
            ImageDraw.Draw(im).text((8, 6), f"{name} {s}", fill=(255, 255, 255))
            tiles.append(im)
        row = Image.new("RGB", (cw * 4 + 8, ch * 2), (20, 20, 20))
        row.paste(tiles[0], (0, 0))
        row.paste(tiles[1], (cw * 2 + 8, 0))
        rows.append(row)
    out = Image.new("RGB", (rows[0].width, sum(r.height + 8 for r in rows)), (20, 20, 20))
    y = 0
    for r in rows:
        out.paste(r, (0, y))
        y += r.height + 8
    out.save(sheet_path)
    print("sheet:", sheet_path)


if __name__ == "__main__":
    main()
