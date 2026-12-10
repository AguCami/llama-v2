"""Dibuja todos los accesorios de llama_looks.inc en una imagen (docs/img/accesorios.png).

  python3 muse/tools/accesorios/catalogo.py [salida.png]
"""
import os, re, sys
from PIL import Image, ImageDraw, ImageFont

here = os.path.dirname(os.path.abspath(__file__))
src = open(os.path.join(here, '..', '..', 'esp32', 'components', 'muse', 'avatar', 'llama_looks.inc'), encoding='utf-8').read()
out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(here, '..', '..', 'docs', 'img', 'accesorios.png')
chars = re.search(r'LLAMA_ACC_CHARS\[\] = "([^"]+)"', src).group(1)
rgbs = re.findall(r'0x([0-9a-f]{6}), /\*', src.split('LLAMA_ACC_RGB[] = {')[1].split('};')[0])
pal = {c: '#' + h for c, h in zip(chars, rgbs)}
body = src.split('LLAMA_ACCS[] = {')[1].split('\n};')[0]
items = []
for m in re.finditer(r'\{ "([^"]+)", ACC_\w+, FRAME_\w+, -?\d+, -?\d+, -?\d+, -?\d+, (\d+), (\d+),\s*((?:"[^"]*"\s*)+|NULL), (\d+) \}', body):
    rows = ''.join(re.findall(r'"([^"]*)"', m.group(4))) if m.group(4) != 'NULL' else None
    items.append((m.group(1), int(m.group(2)), int(m.group(3)), rows, int(m.group(5))))
if any(r is None for _, _, _, r, _ in items):   # la bufanda se dibuja por codigo: su icono de la rueda
    ic = re.search(r'ICON_BUFANDA\[\] =((?:\s*"[^"]*")+)', open(os.path.join(here, '..', '..', 'esp32', 'components', 'muse', 'avatar', 'llama_wheel.inc'), encoding='utf-8').read())
    rows = re.findall(r'"([^"]*)"', ic.group(1))
    items = [(n, len(rows[0]), len(rows), ''.join(rows), lv) if r is None else (n, w, h, r, lv) for n, w, h, r, lv in items]
cols, CW, CH = 10, 150, 150
img = Image.new('RGB', (cols * CW + 20, ((len(items) + cols - 1) // cols) * CH + 70), '#2e2b3a')
dr = ImageDraw.Draw(img)
F = lambda n, b=False: ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans%s.ttf' % ('-Bold' if b else ''), n)
dr.text((20, 18), 'Accesorios de la llama (%d)' % len(items), fill='white', font=F(24, True))
for i, (name, w, h, rows, lvl) in enumerate(items):
    x0, y0 = 10 + (i % cols) * CW, 60 + (i // cols) * CH
    dr.rounded_rectangle([x0 + 4, y0 + 4, x0 + CW - 4, y0 + CH - 4], 10, fill='#f4efe6')
    sc = min(8, 100 // max(w, h))
    ox, oy = x0 + (CW - w * sc) // 2, y0 + 12 + (100 - h * sc) // 2
    for k, c in enumerate(rows):
        if c in pal:
            px, py = ox + (k % w) * sc, oy + (k // w) * sc
            dr.rectangle([px, py, px + sc - 1, py + sc - 1], fill=pal[c])
    dr.text((x0 + 10, y0 + CH - 36), name, fill='#2b1a1e', font=F(12, True))
    dr.text((x0 + 10, y0 + CH - 20), 'nivel %d' % lvl if lvl else '', fill='#b5651d', font=F(11))
img.save(out)
print(len(items), 'accesorios ->', out)
