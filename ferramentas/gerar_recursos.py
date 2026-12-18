# Gera src/fontes.h e src/icones.h (bitmaps com 16 níveis de transparência, 4 bits por pixel).
# Uso: python3 gerar_recursos.py   (precisa de Pillow e cairosvg)
import os, json, io
from PIL import Image, ImageFont, ImageDraw
import cairosvg
AQUI = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(AQUI, '..', 'src')
FD = '/usr/share/fonts/truetype/freefont/'
BOLD, OBL = FD + 'FreeSansBold.ttf', FD + 'FreeSansBoldOblique.ttf'

ASCII = ''.join(chr(c) for c in range(32, 127))
ACENTOS = 'ÁÂÃÀÇÉÊÍÓÔÕÚáâãàçéêíóôõú°λ·'
NUMS = '0123456789.-+ °'
FONTES = [  # nome, arquivo, tamanho em px, caracteres
    ('F_B10', BOLD, 10, ASCII + ACENTOS), ('F_B11', BOLD, 11, ASCII + ACENTOS), ('F_B13', BOLD, 13, ASCII + ACENTOS),
    ('F_B15', BOLD, 15, ASCII + ACENTOS), ('F_B19', BOLD, 19, ASCII + ACENTOS), ('F_B24', BOLD, 24, ASCII + ACENTOS),
    ('F_N15', OBL, 15, ASCII + '°λ'), ('F_N24', OBL, 24, NUMS), ('F_N34', OBL, 34, NUMS),
    ('F_N52', OBL, 52, NUMS), ('F_N70', OBL, 70, NUMS + 'xVλ'),
]

def pack4(alpha):  # lista de 0..255 -> bytes 4bpp (2 pixels por byte, o primeiro nos 4 bits altos)
    q = [min(15, (a + 8) >> 4) for a in alpha]
    if len(q) % 2: q.append(0)
    return bytes((q[i] << 4) | q[i + 1] for i in range(0, len(q), 2))

def fonte(nome, arq, px, chars):
    f = ImageFont.truetype(arq, px)
    asc, desc = f.getmetrics()
    glifos, dados = [], bytearray()
    for ch in sorted(set(chars), key=ord):
        x0, y0, x1, y1 = f.getbbox(ch, anchor='ls')
        adv = round(f.getlength(ch))
        w, h = max(0, x1 - x0), max(0, y1 - y0)
        off = len(dados)
        if w and h:
            im = Image.new('L', (w, h), 0)
            ImageDraw.Draw(im).text((-x0, -y0), ch, font=f, fill=255, anchor='ls')
            dados += pack4(list(im.getdata()))
        glifos.append((ord(ch), off, w, h, x0, y0, adv))
    s = f'// {nome}: {os.path.basename(arq)} {px}px\n'
    s += f'static const uint8_t {nome}_bmp[] = {{' + ','.join(str(b) for b in dados) + '};\n'
    s += f'static const Glifo {nome}_gl[] = {{' + ','.join('{%d,%d,%d,%d,%d,%d,%d}' % g for g in glifos) + '};\n'
    s += f'static const Fonte {nome} = {{{nome}_gl, {len(glifos)}, {nome}_bmp, {asc}, {asc + desc}}};\n'
    return s, len(dados)

out = ['// Gerado por ferramentas/gerar_recursos.py. Não edite à mão.\n#pragma once\n#include <stdint.h>\n',
       'struct Glifo { uint16_t cod; uint32_t pos; uint8_t w, h; int8_t xo, yo; uint8_t avanco; };\n',
       'struct Fonte { const Glifo* g; uint16_t n; const uint8_t* bmp; uint8_t ascendente, altura; };\n']
total = 0
for spec in FONTES:
    s, n = fonte(*spec); out.append(s); total += n
open(os.path.join(SRC, 'fontes.h'), 'w').write('\n'.join(out))
print('fontes:', total, 'bytes')

IC = json.load(open(os.path.join(AQUI, 'icones.json')))
def icone(nome, svg, px):
    doc = f"<svg xmlns='http://www.w3.org/2000/svg' width='{px}' height='{px}' viewBox='0 0 24 24'><g style='color:#ffffff'>{svg}</g></svg>"
    png = cairosvg.svg2png(bytestring=doc.encode(), output_width=px, output_height=px)
    a = Image.open(io.BytesIO(png)).convert('RGBA').split()[3]
    d = pack4(list(a.getdata()))
    return f'static const uint8_t ic_{nome}[] = {{' + ','.join(str(b) for b in d) + '};\n', len(d)
out = ['// Gerado por ferramentas/gerar_recursos.py. Não edite à mão.\n#pragma once\n#include <stdint.h>\n',
       '// Ícones 24x24 (topo e faixas) e 77x77 (alerta crítico), 4 bits de transparência por pixel\n']
total = 0
for k, svg in IC.items():
    s, n = icone(k, svg, 24); out.append(s); total += n
for k in ['oleo', 'sync', 'comb', 'turbo', 'temp', 'lambda', 'bat']:
    s, n = icone(k + '_g', IC[k], 77); out.append(s); total += n
open(os.path.join(SRC, 'icones.h'), 'w').write('\n'.join(out))
print('icones:', total, 'bytes')
