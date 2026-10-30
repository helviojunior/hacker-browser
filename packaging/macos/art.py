"""Arte do instalador .dmg do Hacker Browser, desenhada em codigo.

Portado do ../photo_indexer (packaging/art.py), mantendo IDENTICO o mecanismo
que o Finder exige — o fundo da janela em TIFF com as duas resolucoes (72/144
dpi) e o layout em ``DMG_LAYOUT``. A unica diferenca e que aqui o logo e
OPCIONAL: se existir ``assets/logo/logo.png`` na raiz do repo, ele e usado;
senao, uma marca-placeholder e desenhada, para o pipeline rodar fim a fim.

* ``write_icns``           — icone do macOS (placa branca arredondada + marca);
* ``write_dmg_background`` — fundo da janela do DMG: logo/titulo, faixa
                             "INSTALLATION", instrucao e a seta do app para o
                             atalho de Aplicativos.

Uso direto para conferir:  python3 packaging/macos/art.py <pasta> ["Nome App"]
"""
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = Path(__file__).resolve().parents[2]
LOGO = ROOT / 'assets' / 'logo' / 'logo.png'

BRAND = (34, 197, 94)            # #22c55e — verde "hacker" (troque à vontade)
BRAND_PALE = (187, 247, 208)
INK = (17, 24, 39)
TEXT = (24, 24, 27)
MUTED = (113, 113, 122)

# Janela do DMG em PONTOS (o Finder mede assim; o fundo sai em 1x e 2x).
# ``icons`` = CENTRO de cada icone, como o Finder grava no .DS_Store.
DMG_LAYOUT = {
    'window': (640, 480),
    'icon_size': 128,
    'text_size': 14,
    'icons': {'app': (160, 318), 'applications': (480, 318)},
}

_FONTS_BOLD = (
    '/usr/share/fonts/truetype/liberation2/LiberationSans-Bold.ttf',
    '/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf',
    '/System/Library/Fonts/Supplemental/Arial Bold.ttf',
    'C:/Windows/Fonts/arialbd.ttf',
)
_FONTS_REGULAR = (
    '/usr/share/fonts/truetype/liberation2/LiberationSans-Regular.ttf',
    '/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf',
    '/System/Library/Fonts/Supplemental/Arial.ttf',
    'C:/Windows/Fonts/arial.ttf',
)


def _font(candidates, size):
    for path in candidates:
        if Path(path).is_file():
            return ImageFont.truetype(path, size)
    # Sem nenhuma fonte TrueType: a bitmap embutida do Pillow (nao escala, mas
    # evita quebrar a prévia num host sem as fontes do builder).
    return ImageFont.load_default()


def _placeholder_mark(size=1024) -> Image.Image:
    """Marca geometrica (hexagono em BRAND com recorte em "diagonal"), usada
    quando nao ha logo em assets/logo/logo.png."""
    import math
    s = size
    img = Image.new('RGBA', (s, s), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    cx = cy = s / 2
    r = s * 0.46
    pts = [(cx + r * math.cos(math.radians(a)), cy + r * math.sin(math.radians(a)))
           for a in range(-90, 270, 60)]
    d.polygon(pts, fill=BRAND + (255,))
    # Barra diagonal clara, remetendo a um ">" de terminal.
    d.line([(s * 0.34, s * 0.34), (s * 0.60, s * 0.5), (s * 0.34, s * 0.66)],
           fill=(255, 255, 255, 235), width=int(s * 0.06), joint='curve')
    d.line([(s * 0.56, s * 0.66), (s * 0.70, s * 0.66)],
           fill=(255, 255, 255, 235), width=int(s * 0.06))
    return img


def mark() -> Image.Image:
    """A marca do app (RGBA), recortada rente. Logo se houver; senao placeholder."""
    if not LOGO.is_file():
        return _placeholder_mark()
    logo = Image.open(LOGO).convert('RGBA')
    bbox = logo.getchannel('A').point(lambda a: 255 if a > 16 else 0).getbbox()
    return logo.crop(bbox) if bbox else logo


def _fit(img, box):
    ratio = min(box / img.width, box / img.height)
    return img.resize((round(img.width * ratio), round(img.height * ratio)),
                      Image.Resampling.LANCZOS)


def _paste_center(canvas, img, center=None):
    cx, cy = center or (canvas.width // 2, canvas.height // 2)
    canvas.alpha_composite(img, (round(cx - img.width / 2), round(cy - img.height / 2)))


def app_icon(size=1024) -> Image.Image:
    """Icone do macOS: placa branca arredondada com sombra e a marca."""
    s = size / 1024
    canvas = Image.new('RGBA', (size, size), (0, 0, 0, 0))
    plate_box = (round(100 * s), round(100 * s), round(924 * s), round(924 * s))
    radius = round(185 * s)

    shadow = Image.new('RGBA', canvas.size, (0, 0, 0, 0))
    ImageDraw.Draw(shadow).rounded_rectangle(
        (plate_box[0], plate_box[1] + round(12 * s), plate_box[2], plate_box[3] + round(12 * s)),
        radius, fill=(0, 0, 0, 90))
    canvas.alpha_composite(shadow.filter(ImageFilter.GaussianBlur(round(18 * s))))

    plate = Image.new('RGBA', canvas.size, (0, 0, 0, 0))
    gradient = Image.linear_gradient('L').resize(canvas.size)
    top, bottom = (255, 255, 255), (238, 238, 242)
    fill = Image.merge('RGB', [
        gradient.point(lambda v, a=a, b=b: round(a + (b - a) * v / 255))
        for a, b in zip(top, bottom)
    ]).convert('RGBA')
    mask = Image.new('L', canvas.size, 0)
    ImageDraw.Draw(mask).rounded_rectangle(plate_box, radius, fill=255)
    plate.paste(fill, (0, 0), mask)
    canvas.alpha_composite(plate)

    _paste_center(canvas, _fit(mark(), round(560 * s)))
    return canvas


def write_icns(path: Path):
    icon = app_icon(1024)
    path.parent.mkdir(parents=True, exist_ok=True)
    icon.save(path, format='ICNS',
              append_images=[app_icon(n) for n in (16, 32, 64, 128, 256, 512)])
    return path


def _bezier(p0, p1, p2, t):
    u = 1 - t
    return (u * u * p0[0] + 2 * u * t * p1[0] + t * t * p2[0],
            u * u * p0[1] + 2 * u * t * p1[1] + t * t * p2[1])


def _lerp(a, b, t):
    return tuple(round(x + (y - x) * t) for x, y in zip(a, b))


def _draw_arrow(draw, k, start, control, end):
    """Faixa curva que engrossa e esquenta ate a ponta."""
    head_from = 0.80
    steps = 400
    for i in range(steps + 1):
        t = head_from * i / steps
        x, y = _bezier(start, control, end, t)
        r = (3 + 8 * (t / head_from) ** 1.4) * k
        color = _lerp(BRAND_PALE, BRAND, (t / head_from) ** 0.8) + (round(255 * min(1, 0.15 + t * 1.6)),)
        draw.ellipse((x - r, y - r, x + r, y + r), fill=color)
    bx, by = _bezier(start, control, end, head_from)
    t = head_from
    dx = 2 * (1 - t) * (control[0] - start[0]) + 2 * t * (end[0] - control[0])
    dy = 2 * (1 - t) * (control[1] - start[1]) + 2 * t * (end[1] - control[1])
    length = (dx * dx + dy * dy) ** 0.5
    ux, uy = dx / length, dy / length
    nx, ny = -uy, ux
    tx, ty = bx + ux * 34 * k, by + uy * 34 * k
    half = 21 * k
    draw.polygon([(tx, ty), (bx + nx * half, by + ny * half), (bx - nx * half, by - ny * half)],
                 fill=BRAND + (255,))


def dmg_background(scale=1, app_name='Hacker Browser') -> Image.Image:
    """Fundo da janela do DMG em ``scale`` (1 = pontos, 2 = Retina)."""
    ss = 4                                   # supersampling: bordas lisas
    k = scale * ss
    w, h = DMG_LAYOUT['window']
    img = Image.new('RGBA', (w * k, h * k), (255, 255, 255, 255))
    draw = ImageDraw.Draw(img)

    # Logo BEM pequeno no canto superior DIREITO (recortado rente), só como
    # marca — fora do caminho dos textos/ícones. Nome do app à esquerda.
    logo = _fit(mark(), 56 * k)
    img.alpha_composite(logo, ((w - 20) * k - logo.width, 16 * k))
    draw.text((40 * k, 40 * k), app_name, font=_font(_FONTS_BOLD, 26 * k),
              fill=INK, anchor='lm')

    bar_top, bar_bottom = 148, 178
    draw.rectangle((40 * k, bar_top * k, (w - 40) * k, bar_bottom * k), fill=INK)
    draw.rectangle((40 * k, bar_top * k, 46 * k, bar_bottom * k), fill=BRAND)
    draw.text((64 * k, (bar_top + bar_bottom) / 2 * k), 'INSTALLATION',
              font=_font(_FONTS_BOLD, 19 * k), fill=(255, 255, 255), anchor='lm')

    draw.text((w / 2 * k, 214 * k), f'Drag {app_name} to the Applications folder',
              font=_font(_FONTS_BOLD, 19 * k), fill=TEXT, anchor='mm')
    draw.text((w / 2 * k, 240 * k), f'Arraste o {app_name} para a pasta Aplicativos',
              font=_font(_FONTS_REGULAR, 15 * k), fill=MUTED, anchor='mm')

    (ax, ay), (bx, by) = DMG_LAYOUT['icons']['app'], DMG_LAYOUT['icons']['applications']
    half_icon = DMG_LAYOUT['icon_size'] / 2
    start = ((ax + half_icon + 8) * k, (ay - 4) * k)
    end = ((bx - half_icon - 6) * k, (by - 10) * k)
    control = ((ax + bx) / 2 * k, (ay - 78) * k)
    _draw_arrow(draw, k, start, control, end)

    return img.resize((w * scale, h * scale), Image.Resampling.LANCZOS).convert('RGB')


def write_dmg_background(path: Path, app_name='Hacker Browser'):
    """TIFF com as duas resolucoes (72 e 144 dpi): o Finder escolhe a da tela,
    como o ``tiffutil -cathidpicheck`` gera no macOS."""
    path.parent.mkdir(parents=True, exist_ok=True)
    one, two = dmg_background(1, app_name), dmg_background(2, app_name)
    one.save(path, format='TIFF', dpi=(72, 72), compression='tiff_lzw',
             save_all=True, append_images=[two])
    _set_tiff_page_dpi(path, page=1, dpi=144)
    return path


def _set_tiff_page_dpi(path: Path, page: int, dpi: int):
    frames = []
    with Image.open(path) as tif:
        for i in range(tif.n_frames):
            tif.seek(i)
            frames.append((tif.copy(), 144 if i == page else 72))
    first, rest = frames[0], frames[1:]
    first[0].save(path, format='TIFF', compression='tiff_lzw', dpi=(first[1], first[1]),
                  save_all=True, append_images=[f for f, _ in rest], tiffinfo={})
    _patch_tiff_resolution(path, [d for _, d in frames])


def _patch_tiff_resolution(path: Path, dpis):
    """Reescreve XResolution/YResolution (tags 282/283) de cada pagina."""
    import struct
    data = bytearray(path.read_bytes())
    endian = '<' if data[:2] == b'II' else '>'
    (offset,) = struct.unpack_from(endian + 'I', data, 4)
    for dpi in dpis:
        if not offset:
            break
        (count,) = struct.unpack_from(endian + 'H', data, offset)
        for i in range(count):
            entry = offset + 2 + i * 12
            tag, typ, n, value = struct.unpack_from(endian + 'HHII', data, entry)
            if tag in (282, 283) and typ == 5:          # RATIONAL -> [num, den]
                struct.pack_into(endian + 'II', data, value, dpi, 1)
        (offset,) = struct.unpack_from(endian + 'I', data, offset + 2 + count * 12)
    path.write_bytes(bytes(data))


if __name__ == '__main__':
    out = Path(sys.argv[1] if len(sys.argv) > 1 else '.')
    name = sys.argv[2] if len(sys.argv) > 2 else 'Hacker Browser'
    out.mkdir(parents=True, exist_ok=True)
    write_icns(out / 'app.icns')
    write_dmg_background(out / 'background.tiff', name)
    app_icon(512).save(out / 'icon-preview.png')
    dmg_background(1, name).save(out / 'background-1x.png')
    dmg_background(2, name).save(out / 'background-2x.png')
    print('ok ->', out)
