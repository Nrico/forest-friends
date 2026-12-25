#!/usr/bin/env python3
"""Turn host raw frames into a labelled contact sheet PNG. usage: sheet.py in.raw out.png [cols] [scale] [w] [h]"""
import sys
from PIL import Image
raw = open(sys.argv[1], 'rb').read(); cols = int(sys.argv[3]) if len(sys.argv) > 3 else 6; sc = int(sys.argv[4]) if len(sys.argv) > 4 else 2
W = int(sys.argv[5]) if len(sys.argv) > 5 else 128; H = int(sys.argv[6]) if len(sys.argv) > 6 else 128
n = len(raw) // (W * H * 3); rows = (n + cols - 1) // cols
sheet = Image.new('RGB', (cols * W * sc + (cols + 1) * 4, rows * H * sc + (rows + 1) * 4), (30, 30, 34))
for i in range(n):
    im = Image.frombytes('RGB', (W, H), raw[i * W * H * 3:(i + 1) * W * H * 3]).resize((W * sc, H * sc), Image.NEAREST)
    sheet.paste(im, (4 + (i % cols) * (W * sc + 4), 4 + (i // cols) * (H * sc + 4)))
sheet.save(sys.argv[2]); print(n, 'frames ->', sys.argv[2])
