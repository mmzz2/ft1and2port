"""원본 Ft.exe 아이콘(RT_ICON, 32x32 16색)으로 안드로이드 런처 아이콘을 만든다.

python tools/make_icon.py ft1/Ft.exe 7 private/android/ft1-res
python tools/make_icon.py ft2/backup/Ft.exe 8 private/android/ft2-res
python3 tools/make_icon.py --icns ft1      # 맥 앱 아이콘 private/apple/ft1.icns (ft2도 같이, iconutil 필요)
python3 tools/make_icon.py --ios           # iOS 앱 아이콘 private/apple/ft1.xcassets·ft2.xcassets (AppIcon 1024 한 장)

원작의 그림이라 저장소에 넣지 않는다 (private/은 .gitignore). 개인판 빌드가 있으면 쓰고, 없으면 공개판 아이콘을 쓴다.

- ic_launcher (48dp): 정수 배율 floor(크기/32), 가운데
- ic_launcher_foreground (108dp, 적응형): 약 46dp가 되는 정수 배율 round(46dp/32), 가운데 (원형 마스크 안). 배경은 xml에서 흰색
- 맥 .icns (docs/APPLE_PLAN.md M2): macOS 아이콘 격자(1024 중 824 둥근 사각형)에 흰 배경, 아이콘은 그 약 62%가 되는 정수 배율
- iOS AppIcon (docs/APPLE_PLAN.md I4): 안드로이드 적응형처럼 흰 배경(불투명 정사각형, 모서리는 iOS가 깎음)에,
  아이콘은 안드로이드에서 보이는 영역(72dp) 중 46dp와 같은 비율(약 64%)이 되는 정수 배율 round(1024 × 46/72 / 32) = 20
"""
import os
import struct
import sys

import pefile
from PIL import Image
ICNS_SOURCES = {"ft1": ("private/ft1/Ft.exe", 7), "ft2": ("private/ft2/backup/Ft.exe", 8)}


def load_icon(exe, rid):
    pe = pefile.PE(exe)
    d = None
    for t in pe.DIRECTORY_ENTRY_RESOURCE.entries:
        if t.id == 3:
            for e in t.directory.entries:
                if e.id == rid:
                    l = e.directory.entries[0].data.struct
                    d = pe.get_data(l.OffsetToData, l.Size)
    hs, w, h2, planes, bpp = struct.unpack_from('<IiiHH', d, 0)
    h = h2 // 2
    assert bpp == 4 and w == 32
    pal = [tuple(d[hs + 4*i + k] for k in (2, 1, 0)) for i in range(16)]
    xo = hs + 64; stride = 16; ao = xo + stride * h; astride = 4
    im = Image.new('RGBA', (w, h))
    for y in range(h):
        row = h - 1 - y
        for x in range(w):
            b = d[xo + row*stride + x//2]; idx = (b >> 4) if x % 2 == 0 else (b & 15)
            m = (d[ao + row*astride + x//8] >> (7 - x % 8)) & 1
            im.putpixel((x, y), pal[idx] + ((0,) if m else (255,)))
    return im


def android(im, outdir):
    dens = {'mdpi': 1, 'hdpi': 1.5, 'xhdpi': 2, 'xxhdpi': 3, 'xxxhdpi': 4}
    for name, f in dens.items():
        S = round(48 * f); F = round(108 * f)
        k = S // 32
        a = Image.new('RGBA', (S, S)); s = im.resize((32*k, 32*k), Image.NEAREST); a.paste(s, ((S - 32*k)//2,)*2)
        k2 = max(1, round(46 * f / 32))
        b = Image.new('RGBA', (F, F)); s2 = im.resize((32*k2, 32*k2), Image.NEAREST); b.paste(s2, ((F - 32*k2)//2,)*2)
        os.makedirs(f'{outdir}/mipmap-{name}', exist_ok=True)
        a.save(f'{outdir}/mipmap-{name}/ic_launcher.png'); b.save(f'{outdir}/mipmap-{name}/ic_launcher_foreground.png')


def mac_icon(im, S):
    """S×S 맥 아이콘: 흰 둥근 사각형(격자 824/1024, 모서리 약 22%) 위에 정수 배율 아이콘."""
    from PIL import ImageDraw
    body = S * 824 / 1024
    off = (S - body) / 2
    q = 4  # 둥근 사각형 가장자리 부드럽게 (4배로 그려 줄임)
    bg = Image.new('RGBA', (S * q, S * q))
    ImageDraw.Draw(bg).rounded_rectangle([off * q, off * q, (off + body) * q - 1, (off + body) * q - 1],
                                         radius=body * 0.2237 * q, fill=(255, 255, 255, 255))
    bg = bg.resize((S, S), Image.LANCZOS)
    k = max(1, int(body * 0.62 // 32)) if S >= 32 else 0
    if k:
        s = im.resize((32*k, 32*k), Image.NEAREST)
    else:  # 16px: 줄일 수밖에 없음
        s = im.resize((round(body * 0.75),) * 2, Image.LANCZOS)
    bg.alpha_composite(s, ((S - s.width)//2, (S - s.height)//2))
    return bg


def ios_icon(im, S=1024):
    """S×S iOS 앱 아이콘: 흰 배경(불투명), 가운데에 정수 배율 아이콘 (안드로이드 적응형과 같은 비율)."""
    k = max(1, round(S * 46 / 72 / 32))
    bg = Image.new('RGBA', (S, S), (255, 255, 255, 255))
    s = im.resize((32*k, 32*k), Image.NEAREST)
    bg.alpha_composite(s, ((S - s.width)//2, (S - s.height)//2))
    return bg.convert('RGB')  # iOS 앱 아이콘은 알파가 없어야 함


def xcassets(game):
    import json
    repo = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    exe, rid = ICNS_SOURCES[game]
    im = load_icon(os.path.join(repo, exe), rid)
    cat = os.path.join(repo, 'private', 'apple', f'{game}.xcassets')
    app = os.path.join(cat, 'AppIcon.appiconset')
    os.makedirs(app, exist_ok=True)
    with open(os.path.join(cat, 'Contents.json'), 'w') as f:
        json.dump({'info': {'author': 'xcode', 'version': 1}}, f, indent=2)
    ios_icon(im).save(os.path.join(app, 'AppIcon.png'))
    # 한 장(1024)만: Xcode가 필요한 크기를 만든다
    with open(os.path.join(app, 'Contents.json'), 'w') as f:
        json.dump({'images': [{'filename': 'AppIcon.png', 'idiom': 'universal', 'platform': 'ios', 'size': '1024x1024'}],
                   'info': {'author': 'xcode', 'version': 1}}, f, indent=2)
    print(cat)


def icns(game):
    import subprocess
    import tempfile
    repo = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    exe, rid = ICNS_SOURCES[game]
    im = load_icon(os.path.join(repo, exe), rid)
    out = os.path.join(repo, 'private', 'apple', f'{game}.icns')
    os.makedirs(os.path.dirname(out), exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        iconset = os.path.join(tmp, f'{game}.iconset')
        os.makedirs(iconset)
        for base in (16, 32, 128, 256, 512):
            mac_icon(im, base).save(os.path.join(iconset, f'icon_{base}x{base}.png'))
            mac_icon(im, base * 2).save(os.path.join(iconset, f'icon_{base}x{base}@2x.png'))
        subprocess.run(['iconutil', '-c', 'icns', iconset, '-o', out], check=True)
    print(out)


if __name__ == '__main__':
    if sys.argv[1] == '--icns':
        for g in sys.argv[2:] or ['ft1', 'ft2']:
            icns(g)
    elif sys.argv[1] == '--ios':
        for g in sys.argv[2:] or ['ft1', 'ft2']:
            xcassets(g)
    else:
        exe, rid, outdir = sys.argv[1], int(sys.argv[2]), sys.argv[3]
        android(load_icon(exe, rid), outdir)
