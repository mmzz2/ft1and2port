"""APD 스프라이트의 포즈를 한 장의 시트 PNG로 그린다.

사용법:
    python tools/apd_view.py ft1 CHAR_00A [-o out.png] [--info]

각 칸은 포즈 하나이며, 십자 표시는 스프라이트 기준점(0,0)이다.
프레임은 포즈에 적힌 순서대로 겹쳐 그리고, 프레임의 key 인덱스는 투명 처리한다.
"""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from ftlib import apd as apdmod  # noqa: E402
from ftlib.resfs import GameFS  # noqa: E402

REPO = Path(__file__).resolve().parent.parent


def frame_image(fs: GameFS, a: apdmod.Apd, fr: apdmod.Frame):
    """프레임을 RGBA로 잘라 반환. BMP가 없거나 범위를 벗어나면 None (원본 Blt 실패와 같음)."""
    if fr.bmp >= len(a.bmp_names) or fr.w == 0 or fr.h == 0:
        return None
    name = "sprite/" + a.bmp_names[fr.bmp]
    if not fs.exists(name):
        return None
    src = fs.image(name)
    if fr.x + fr.w > src.width or fr.y + fr.h > src.height:
        return None
    crop = src.crop((fr.x, fr.y, fr.x + fr.w, fr.y + fr.h))
    alpha = crop.point(lambda i, k=fr.key: 0 if i == k else 255, mode="L")
    rgba = crop.convert("RGBA")
    rgba.putalpha(alpha)
    return rgba


def render_pose_rgba(fs: GameFS, a: apdmod.Apd, pose_index: int, flip: int, size=(256, 256), origin=(128, 192)):
    """원본 규칙대로 포즈 하나를 그린다 (FUN_0040e127/FUN_0040e92f).

    - y에서 포즈의 y 보정값(포즈 블록 +4, Pose.hz)을 뺀다
    - flip 비트0(좌우)이면 ox 대신 -(ox+w), 비트1(상하)이면 oy 대신 -(oy+h)를 쓰고 그림을 뒤집는다
    """
    from PIL import Image, ImageOps

    img = Image.new("RGBA", size, (0, 0, 0, 0))
    pose = a.poses[pose_index]
    x0, y0 = origin[0], origin[1] - pose.hz
    for fi in pose.frames:
        fr = a.frames[fi]
        im = frame_image(fs, a, fr)
        if im is None:
            continue
        if flip & 1:
            im = ImageOps.mirror(im)
        if flip & 2:
            im = ImageOps.flip(im)
        ox = -(fr.ox + fr.w) if flip & 1 else fr.ox
        oy = -(fr.oy + fr.h) if flip & 2 else fr.oy
        layer = Image.new("RGBA", size, (0, 0, 0, 0))
        layer.paste(im, (x0 + ox, y0 + oy))
        img.alpha_composite(layer)
    return img


def pose_bounds(a: apdmod.Apd, pose: apdmod.Pose):
    xs, ys = [], []
    for fi in pose.frames:
        fr = a.frames[fi]
        xs += [fr.ox, fr.ox + fr.w]
        ys += [fr.oy, fr.oy + fr.h]
    if not xs:
        return 0, 0, 1, 1
    return min(xs), min(ys), max(xs), max(ys)


def render_sheet(fs: GameFS, a: apdmod.Apd, cols: int = 8):
    from PIL import Image, ImageDraw

    bounds = [pose_bounds(a, p) for p in a.poses]
    minx = min([b[0] for b in bounds] + [0])
    miny = min([b[1] for b in bounds] + [0])
    maxx = max([b[2] for b in bounds] + [1])
    maxy = max([b[3] for b in bounds] + [1])
    cw, ch = maxx - minx + 8, maxy - miny + 18
    rows = (len(a.poses) + cols - 1) // cols or 1
    sheet = Image.new("RGBA", (cw * cols, ch * rows), (40, 40, 60, 255))
    draw = ImageDraw.Draw(sheet)
    for i, pose in enumerate(a.poses):
        cx = (i % cols) * cw + 4 - minx
        cy = (i // cols) * ch + 14 - miny
        draw.rectangle([(i % cols) * cw, (i // cols) * ch, (i % cols + 1) * cw - 1, (i // cols + 1) * ch - 1], outline=(70, 70, 90))
        draw.text(((i % cols) * cw + 2, (i // cols) * ch + 1), f"P{i}", fill=(220, 220, 120))
        for fi in pose.frames:
            fr = a.frames[fi]
            im = frame_image(fs, a, fr)
            if im is not None:
                sheet.alpha_composite(im, (cx + fr.ox, cy + fr.oy))
        draw.line([cx - 3, cy, cx + 3, cy], fill=(255, 0, 0))
        draw.line([cx, cy - 3, cx, cy + 3], fill=(255, 0, 0))
    return sheet


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description="APD 포즈 시트 렌더링")
    ap.add_argument("game", help="ft1 또는 ft2 (저장소 기준 폴더)")
    ap.add_argument("name", help="APD 이름 (확장자 생략 가능)")
    ap.add_argument("-o", "--out", type=Path)
    ap.add_argument("--cols", type=int, default=8)
    ap.add_argument("--info", action="store_true", help="구조 요약 출력")
    args = ap.parse_args(argv)

    fs = GameFS(REPO / "private" / args.game)
    name = args.name if args.name.lower().endswith(".apd") else args.name + ".apd"
    a = apdmod.parse(fs.read("sprite/" + name))

    if args.info:
        print(f"{a.magic.decode()} bmp={a.bmp_names} frames={len(a.frames)} poses={len(a.poses)} anims={len(a.anims)}")
        for an in a.anims:
            print(f"  [{an.name}] {an.script.strip()!r}")

    out = args.out or REPO / "work" / "extracted" / args.game / "apd" / (Path(name).stem + ".png")
    out.parent.mkdir(parents=True, exist_ok=True)
    render_sheet(fs, a, args.cols).save(out)
    print(out)
    return 0


if __name__ == "__main__":
    sys.exit(main())
