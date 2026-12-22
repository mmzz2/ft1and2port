"""MAP 파일을 맵 이미지 PNG로 그린다 (원본 FUN_004103e3/FUN_00410907과 같은 규칙).

사용법:
    python tools/map_view.py ft1 STAGE01 [-o out.png] [--full] [--grid] [--heights] [--info]
    python tools/map_view.py ft1 --all          # 모든 맵을 extracted/<game>/map/에 렌더링

- 셀을 대각선 순서로 그리고, 셀마다 layer 0 조각 → layer 1 조각 순으로 그린다.
- 조각 위치 = 셀 화면 좌표 (높이 × 8만큼 위) + 조각 오프셋.
- 투명색은 타일셋 BMP 왼쪽 위 픽셀의 팔레트 인덱스 (원본 color key 설정과 같음). FT2는 그 값이 보통 색이면 0xF9.
- 기본 출력은 원본 맵 이미지 크기(헤더 0x30 사각형)로 자른다. --full이면 영역 밖도 그린다.
- --bg: 배경 BMP를 깐다 (실내 맵의 바닥·벽 등. MAP.md 참조). 두 게임 모두 기본으로 켠다.
"""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from ftlib import mapfmt  # noqa: E402
from ftlib.resfs import GameFS  # noqa: E402

REPO = Path(__file__).resolve().parent.parent


def screen_palette(fs: GameFS, m: mapfmt.GameMap) -> list[int] | None:
    """원본의 화면 팔레트 (FUN_00449f04): 마지막 타일셋 BMP의 팔레트, 타일셋이 없으면 배경 BMP의 팔레트.

    원본은 8비트 팔레트 하나로 화면 전체를 칠하므로, 배경을 포함한 모든 BMP의 인덱스를 이 팔레트로 읽는다.
    (모든 BMP가 같은 규칙 10~121 → 32~143으로 재배치되므로 원래 인덱스로 찾아도 같다)
    """
    names = [n for n in m.tileset_names if fs.exists("map/" + n)]
    if names:
        return fs.image("map/" + names[-1]).getpalette()
    if m.background and fs.exists("map/" + m.background):
        return fs.image("map/" + m.background).getpalette()
    return None


def tileset_rgba(fs: GameFS, name: str, palette: list[int] | None = None):
    rel = "map/" + name
    if not fs.exists(rel):
        return None
    src = fs.image(rel)
    key = src.getpixel((0, 0))
    # FT2: 재배치(10~0x7F → 0x20~) 뒤 키가 보통 색(10~0xF5)이면 0xF9 (시스템 팔레트 빨강, 원본 맵 읽기)
    if fs.exists("data/staff.lst") and 10 <= key <= 0xF5:
        key = 0xF9
    if palette is not None:
        src = src.copy()
        src.putpalette(palette)
    rgba = src.convert("RGBA")
    rgba.putalpha(src.point(lambda i, k=key: 0 if i == k else 255, mode="L"))
    return rgba


def render(fs: GameFS, m: mapfmt.GameMap, full=False, grid=False, heights=False, bg=False):
    from PIL import Image, ImageDraw

    pal = screen_palette(fs, m)
    sets = [tileset_rgba(fs, n, pal) for n in m.tileset_names]
    w, h = m.pixel_size
    pad = (128, 256) if full else (0, 0)
    img = Image.new("RGBA", (w + 2 * pad[0], h + 2 * pad[1]), (24, 24, 32, 255))
    if bg and m.background and fs.exists("map/" + m.background):
        # FT1 FUN_00415e0f, FT2 FUN_00407140: 배경은 맵 이미지 (params[2]*32, params[3]*16)에 놓인다
        # (맵과 같은 속도로 스크롤하는 경우. params[0], params[1]이 1이 아니면 실행 중 위치가 달라짐)
        bg_src = fs.image("map/" + m.background).copy()
        if pal is not None:
            bg_src.putpalette(pal)
        bg_img = bg_src.convert("RGBA")
        bx, by = m.params[2] * 32 + pad[0], m.params[3] * 16 + pad[1]
        canvas = Image.new("RGBA", img.size, (0, 0, 0, 0))
        canvas.paste(bg_img, (bx, by))
        img.alpha_composite(canvas)
    order = m.draw_order()
    for c in order:
        bx, by = m.screen_pos(c)
        bx, by = bx + pad[0], by + pad[1]
        for layer in (0, 1):
            for pc in c.pieces:
                if pc.layer != layer:
                    continue
                ts = sets[pc.tileset] if pc.tileset < len(sets) else None
                if ts is None or pc.w <= 0 or pc.h <= 0 or pc.x2 > ts.width or pc.y2 > ts.height:
                    continue
                img.alpha_composite(ts.crop((pc.x1, pc.y1, pc.x2, pc.y2)), (bx + pc.ox, by + pc.oy))
    if grid or heights:
        d = ImageDraw.Draw(img)
        for c in order:
            bx, by = m.screen_pos(c)
            bx, by = bx + pad[0], by + pad[1]
            if grid:
                d.point([(bx, by)], fill=(255, 0, 0))
            if heights and c.pieces:
                d.text((bx - 4, by - 6), str(c.height), fill=(255, 255, 0))
    return img


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description="MAP 렌더링")
    ap.add_argument("game")
    ap.add_argument("name", nargs="?", help="맵 이름 (확장자 생략 가능)")
    ap.add_argument("-o", "--out", type=Path)
    ap.add_argument("--all", action="store_true")
    ap.add_argument("--full", action="store_true", help="맵 영역 밖까지 그림")
    ap.add_argument("--bg", choices=["auto", "on", "off"], default="auto", help="배경 BMP (auto: 켬. 원본은 두 게임 모두 배경을 깐다)")
    ap.add_argument("--grid", action="store_true")
    ap.add_argument("--heights", action="store_true")
    ap.add_argument("--info", action="store_true")
    args = ap.parse_args(argv)

    fs = GameFS(REPO / "private" / args.game)
    if args.all:
        names = sorted(p.name for p in (REPO / "private" / args.game / "Map").iterdir() if p.suffix.lower() == ".map")
    elif args.name:
        names = [args.name if args.name.lower().endswith(".map") else args.name + ".map"]
    else:
        ap.error("맵 이름 또는 --all 필요")

    for name in names:
        m = mapfmt.parse(fs.read("map/" + name))
        if args.info:
            print(f"{name}: {m.width}x{m.height} tilesets={m.tileset_names} bg={m.background!r} cells={len(m.cells)} "
                  f"params={m.params} view={m.view_rect} size={m.pixel_size}")
        out = args.out if (args.out and not args.all) else REPO / "work" / "extracted" / args.game / "map" / (Path(name).stem + ".png")
        out.parent.mkdir(parents=True, exist_ok=True)
        use_bg = args.bg != "off"
        render(fs, m, args.full, args.grid, args.heights, use_bg).save(out)
        print(out)
    return 0


if __name__ == "__main__":
    sys.exit(main())
