"""F5: flat-colour placeholders for the nest screen art (plain rectangles, not art), with the names and sizes Codex's
"Chamber walls" files use, so the layout can be wired and tested before the art lands. Codex's files replace these.
Usage: uv run --with pillow python Tools/nest_art_placeholders.py [out dir, default Content/Leafline/UIRaw]
The rectangles follow the layout in Source/AntTreeGame/UI/NestArt.cpp (centre image pixels)."""
import os, sys
from PIL import Image, ImageDraw

out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(__file__), "..", "Content", "Leafline", "UIRaw")
SOIL, HOLLOW, SLOT, CREAM, CREAM2, RIM = (92, 64, 40, 255), (26, 20, 14, 255), (40, 30, 20, 255), (214, 200, 160, 255), (240, 230, 196, 255), (130, 92, 58, 255)

def save(img, name):
    p = os.path.join(out, name + ".pngraw")
    img.save(p, format="PNG")
    print(p, img.size)

c = Image.new("RGBA", (2560, 1440), SOIL)
d = ImageDraw.Draw(c)
d.rectangle([473, 120, 2087, 1373], fill=HOLLOW)       # the hollow behind the frame
d.rectangle([2060, 380, 2513, 1167], fill=SLOT)        # the garden's cavity
for x, y in [(240, 510), (180, 815), (267, 1095)]:     # the milestone niches
    d.rectangle([x - 170, y - 100, x + 170, y + 100], fill=SLOT)
save(c, "NestBg_Center")
save(Image.new("RGBA", (512, 1440), SOIL), "NestBg_Side")
f = Image.new("RGBA", (400, 400), RIM)
ImageDraw.Draw(f).rectangle([40, 40, 359, 359], fill=(30, 24, 17, 242))
save(f, "NestCard_Frame")
save(Image.new("RGBA", (413, 747), CREAM), "NestGarden_Fill")
save(Image.new("RGBA", (413, 24), CREAM2), "NestGarden_Surface")
m = Image.new("RGBA", (320, 180), RIM)
ImageDraw.Draw(m).rectangle([12, 12, 307, 167], fill=CREAM)
save(m, "NestMilestone")
