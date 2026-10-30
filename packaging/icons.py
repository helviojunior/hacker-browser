#!/usr/bin/env python3
"""Gera os ícones do navegador a partir de assets/logo/logo.png (#0007).

Sobrescreve os assets de ícone do tema do Chromium (./src/chrome/app/theme) com
versões da SUA logo — para que o .app (macOS), o chrome.exe (Windows), o ícone
de janela (Linux) e o logo do "Sobre" mostrem a marca. É chamado por
packaging/customize.py, que roda a cada build/sync: trocou a logo.png, o próximo
build replica em todos os arquivos automaticamente.

A logo é tratada como FULL-BLEED (preenche o ícone, cantos transparentes), pois
é um emblema circular já pronto. Requer Pillow.

NÃO cobertos (precisam de tratamento à parte; ver docs/CUSTOM.md #0007):
  - product_logo_name_*.png  (wordmark de texto "Chromium")
  - product_logo_32.xpm      (XPM; o Pillow não grava de forma confiável)
  - product_logo_animation.svg (throbber vetorial)
  - product_logo_name_*.png  (wordmark de texto "Chromium")

O ícone do macOS 26 (mac/Assets.car, pré-compilado e empacotado pelo build) É
coberto: regeneramos o AppIcon.appiconset da logo e recompilamos com actool.
"""
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

from PIL import Image

ROOT = Path(os.environ.get('ROOT', Path(__file__).resolve().parents[1]))
SRC = Path(os.environ.get('SRC', ROOT / 'src'))
LOGO = ROOT / 'assets' / 'logo' / 'logo.png'
THEME = SRC / 'chrome' / 'app' / 'theme'

# (caminho relativo a THEME, tamanho em PIXELS). Os 200_percent têm o dobro do
# pixel do nome lógico (grit exige 2x exatos sobre o 100_percent).
PNG_TARGETS = [
    ('chromium/product_logo_16.png', 16),
    ('chromium/product_logo_24.png', 24),
    ('chromium/product_logo_48.png', 48),
    ('chromium/product_logo_64.png', 64),
    ('chromium/product_logo_128.png', 128),
    ('chromium/product_logo_256.png', 256),
    ('chromium/linux/product_logo_24.png', 24),
    ('chromium/linux/product_logo_48.png', 48),
    ('chromium/linux/product_logo_64.png', 64),
    ('chromium/linux/product_logo_128.png', 128),
    ('chromium/linux/product_logo_256.png', 256),
    ('default_100_percent/chromium/product_logo_16.png', 16),
    ('default_100_percent/chromium/product_logo_32.png', 32),
    ('default_100_percent/chromium/linux/product_logo_16.png', 16),
    ('default_100_percent/chromium/linux/product_logo_32.png', 32),
    ('default_200_percent/chromium/product_logo_16.png', 32),
    ('default_200_percent/chromium/product_logo_32.png', 64),
]
MONO_TARGETS = [('chromium/product_logo_22_mono.png', 22)]
ICNS_TARGET = 'chromium/mac/app.icns'
ICO_TARGET = 'chromium/win/chromium.ico'
ICNS_SIZES = (16, 32, 64, 128, 256, 512, 1024)
ICO_SIZES = (16, 24, 32, 48, 64, 128, 256)

# macOS 26: o build empacota um Assets.car PRÉ-COMPILADO (chrome/BUILD.gn
# chrome_asset_catalog) que tem precedência sobre o app.icns. Regeneramos os
# PNGs do AppIcon.appiconset a partir da logo e recompilamos o Assets.car com
# actool. (O AppIcon.icon/Icon Composer do upstream é ignorado — compilamos só
# o .xcassets, resultando num ícone plano com a NOSSA logo.)
MAC_DIR = THEME / 'chromium' / 'mac'
XCASSETS = MAC_DIR / 'Assets.xcassets'
APPICONSET = XCASSETS / 'AppIcon.appiconset'
ASSETS_CAR = MAC_DIR / 'Assets.car'
APPICON_SIZES = (16, 32, 64, 128, 256, 512, 1024)

# SVG do produto (IDR_PRODUCT_LOGO_SVG) — usado pelos ícones pequenos da WebUI
# (favicon de chrome://, logo do cabeçalho de settings, ícone "Sobre"). Fonte:
# assets/logo/hacker-ico.svg (no padrão do Chromium: viewBox 256, sem w/h).
LOGO_SVG = ROOT / 'assets' / 'logo' / 'hacker-ico.svg'
PRODUCT_LOGO_SVG = THEME / 'chromium' / 'product_logo.svg'


def _load() -> Image.Image:
    img = Image.open(LOGO).convert('RGBA')
    if img.width != img.height:                 # centraliza num quadrado (sem distorcer)
        s = max(img.width, img.height)
        canvas = Image.new('RGBA', (s, s), (0, 0, 0, 0))
        canvas.alpha_composite(img, ((s - img.width) // 2, (s - img.height) // 2))
        img = canvas
    return img


def _resized(img: Image.Image, n: int) -> Image.Image:
    return img.resize((n, n), Image.Resampling.LANCZOS)


def _write_mac_asset_catalog(img: Image.Image) -> int:
    """Regenera o AppIcon.appiconset da logo e recompila o Assets.car (actool).
    No-op fora do macOS ou sem actool/xcassets."""
    if sys.platform != 'darwin' or not APPICONSET.is_dir():
        return 0
    try:
        subprocess.run(['xcrun', '--find', 'actool'], capture_output=True,
                       check=True)
    except Exception:
        print('aviso: actool indisponível — Assets.car não atualizado',
              file=sys.stderr)
        return 0
    for n in APPICON_SIZES:
        _resized(img, n).save(APPICONSET / f'appicon_{n}.png', format='PNG')
    with tempfile.TemporaryDirectory() as tmp:
        plist = Path(tmp) / 'partial.plist'
        r = subprocess.run(
            ['xcrun', 'actool', '--compile', tmp, '--app-icon', 'AppIcon',
             '--platform', 'macosx', '--minimum-deployment-target', '11.0',
             '--target-device', 'mac', '--output-partial-info-plist', str(plist),
             str(XCASSETS)], capture_output=True, text=True)
        car = Path(tmp) / 'Assets.car'
        if r.returncode != 0 or not car.is_file():
            print('aviso: actool falhou; Assets.car mantido:\n',
                  r.stderr[-400:], file=sys.stderr)
            return 0
        shutil.copyfile(car, ASSETS_CAR)
    return 1


def _mono(img: Image.Image, n: int) -> Image.Image:
    """Silhueta branca (alpha da logo) — para contextos monocromáticos."""
    alpha = _resized(img, n).getchannel('A')
    out = Image.new('RGBA', (n, n), (0, 0, 0, 0))
    out.paste(Image.new('RGBA', (n, n), (255, 255, 255, 255)), (0, 0), alpha)
    return out


def generate() -> int:
    """Regenera todos os ícones. Retorna quantos arquivos foram escritos.
    0 se não há logo.png (pula de forma silenciosa)."""
    if not LOGO.is_file():
        return 0
    if not THEME.is_dir():
        raise SystemExit(f'tema do Chromium não encontrado: {THEME} (checkout ok?)')
    img = _load()
    count = 0

    for rel, n in PNG_TARGETS:
        path = THEME / rel
        if not path.parent.is_dir():
            continue                            # upstream mudou o layout: ignora
        _resized(img, n).save(path, format='PNG')
        count += 1

    for rel, n in MONO_TARGETS:
        path = THEME / rel
        if path.parent.is_dir():
            _mono(img, n).save(path, format='PNG')
            count += 1

    icns = THEME / ICNS_TARGET
    if icns.parent.is_dir():
        big = _resized(img, max(ICNS_SIZES))
        big.save(icns, format='ICNS',
                 append_images=[_resized(img, n) for n in ICNS_SIZES if n != max(ICNS_SIZES)])
        count += 1

    ico = THEME / ICO_TARGET
    if ico.parent.is_dir():
        _resized(img, max(ICO_SIZES)).save(ico, format='ICO',
                                           sizes=[(n, n) for n in ICO_SIZES])
        count += 1

    count += _write_mac_asset_catalog(img)

    # SVG do produto (ícones pequenos da WebUI).
    if LOGO_SVG.is_file() and PRODUCT_LOGO_SVG.parent.is_dir():
        data = LOGO_SVG.read_bytes()
        if not PRODUCT_LOGO_SVG.is_file() or PRODUCT_LOGO_SVG.read_bytes() != data:
            PRODUCT_LOGO_SVG.write_bytes(data)
            count += 1

    return count


if __name__ == '__main__':
    n = generate()
    if n == 0 and not LOGO.is_file():
        print(f'sem {LOGO} — nada a gerar', file=sys.stderr)
    print('ícones gerados:', n)
