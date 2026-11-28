"""Contact sheet of L1 shots: rows = views, columns = morning/noon/evening. py: uv run --with pillow python Tools/l1_sheet.py <label> [views]"""
import sys, os
from PIL import Image, ImageDraw
d = os.path.join(os.path.dirname(__file__), '..', 'Saved', 'RefShots')
label = sys.argv[1]
views = (sys.argv[2] if len(sys.argv) > 2 else 'nestup floor 40up topdown topacross reveal').split()
W, H = 640, 360
sheet = Image.new('RGB', (W * 3, H * len(views)), (20, 20, 20))
dr = ImageDraw.Draw(sheet)
for r, v in enumerate(views):
    for c, t in enumerate('mne'):
        p = os.path.join(d, f'l1-{label}-{v}-{t}.png')
        if os.path.exists(p):
            sheet.paste(Image.open(p).convert('RGB').resize((W, H)), (c * W, r * H))
        dr.text((c * W + 6, r * H + 4), f'{v} {t}', fill=(255, 255, 0))
out = os.path.join(d, f'l1-{label}-sheet.jpg')
sheet.save(out, quality=85)
print(os.path.abspath(out))
