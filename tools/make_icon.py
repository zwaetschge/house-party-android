#!/usr/bin/env python3
"""Original launcher icon (a house with a party glass and confetti) for all mipmap densities.
usage: make_icon.py <res dir>"""
import sys
from PIL import Image, ImageDraw
res = sys.argv[1]
sizes = {'mdpi': 48, 'hdpi': 72, 'xhdpi': 96, 'xxhdpi': 144, 'xxxhdpi': 192}
S = 512
im = Image.new('RGBA', (S, S), (0, 0, 0, 0)); d = ImageDraw.Draw(im)
d.rounded_rectangle([16, 16, S - 16, S - 16], radius=110, fill=(52, 22, 70, 255))
# house
d.polygon([(96, 260), (256, 116), (416, 260)], fill=(255, 92, 160, 255))
d.rectangle([132, 250, 380, 420], fill=(255, 230, 245, 255))
d.rectangle([224, 316, 288, 420], fill=(52, 22, 70, 255))
d.rectangle([150, 280, 206, 330], fill=(255, 206, 90, 255)); d.rectangle([306, 280, 362, 330], fill=(255, 206, 90, 255))
# cocktail glass
d.polygon([(318, 70), (430, 70), (374, 140)], fill=(120, 230, 255, 255))
d.rectangle([370, 138, 378, 196], fill=(120, 230, 255, 255)); d.rectangle([346, 194, 402, 202], fill=(120, 230, 255, 255))
# confetti
for (x, y, c) in [(80, 96, (255, 206, 90)), (130, 150, (120, 230, 255)), (180, 80, (255, 92, 160)),
                  (440, 250, (255, 206, 90)), (60, 330, (120, 230, 255)), (450, 380, (255, 92, 160))]:
    d.rectangle([x, y, x + 18, y + 18], fill=c + (255,))
for k, s in sizes.items():
    im.resize((s, s), Image.LANCZOS).save('%s/mipmap-%s/ic_launcher.png' % (res, k))
im.save('docs/icon_512.png')
