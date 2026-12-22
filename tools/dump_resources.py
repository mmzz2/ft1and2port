"""게임 데이터 폴더를 훑어 리소스를 풀고 목록을 만든다.

사용법:
    python tools/dump_resources.py [ft1|ft2 ...] [--out extracted] [--no-png] [-j N]

결과 (기본 출력 폴더: 저장소 루트의 extracted/, git 제외)
    extracted/<game>/raw/<폴더>/<파일>   SZDD로 압축된 파일의 압축 해제본
    extracted/<game>/png/<폴더>/<파일>.png  모든 BMP를 PNG로 변환 (팔레트 유지)
    extracted/<game>/manifest.json      파일별 정보 (종류, 크기, 압축 여부, BMP 정보)
    docs/formats/INVENTORY.md           두 게임의 리소스 통계 (git 포함)
"""

from __future__ import annotations

import argparse
import collections
import io
import json
import os
import struct
import sys
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from ftlib import szdd  # noqa: E402
from ftlib.detect import detect  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
GAME_DIRS = {"bmp", "data", "map", "midi", "music", "save", "sprite", "wave"}


def bmp_info(data: bytes) -> dict:
    """BITMAPFILEHEADER + BITMAPINFOHEADER에서 필요한 값만 읽는다."""
    off_bits, hdr_size = struct.unpack_from("<II", data, 10)
    if hdr_size < 40:
        return {"header_size": hdr_size}
    w, h, planes, bpp, comp, img_size, _, _, clr_used = struct.unpack_from(
        "<iiHHIIiiI", data, 18
    )
    return {
        "width": w,
        "height": abs(h),
        "top_down": h < 0,
        "bpp": bpp,
        "compression": comp,
        "colors": clr_used or (1 << bpp if bpp <= 8 else 0),
        "data_offset": off_bits,
    }


def process(task: tuple[str, str, str, bool]) -> dict:
    game_root, rel, out_root, make_png = task
    src = Path(game_root) / rel
    data = src.read_bytes()
    entry: dict = {"path": rel.replace(os.sep, "/"), "size": len(data)}
    try:
        if szdd.is_szdd(data):
            raw = szdd.decompress(data)
            entry["szdd"] = True
            entry["unpacked_size"] = len(raw)
            dst = Path(out_root) / "raw" / rel
            dst.parent.mkdir(parents=True, exist_ok=True)
            dst.write_bytes(raw)
        else:
            raw = data
            entry["szdd"] = False
        entry["kind"] = detect(raw, rel)

        if entry["kind"] == "bmp":
            entry["bmp"] = bmp_info(raw)
            if make_png:
                from PIL import Image

                img = Image.open(io.BytesIO(raw))
                img.load()
                dst = Path(out_root) / "png" / (rel + ".png")
                dst.parent.mkdir(parents=True, exist_ok=True)
                img.save(dst)
    except Exception as e:  # 한 파일 실패가 전체를 멈추지 않게 한다
        entry["error"] = f"{type(e).__name__}: {e}"
    return entry


def collect(game_root: Path) -> list[str]:
    rels = []
    for d in sorted(game_root.iterdir()):
        if d.is_dir() and d.name.lower() in GAME_DIRS:
            for root, _, files in os.walk(d):
                for f in sorted(files):
                    rels.append(os.path.relpath(os.path.join(root, f), game_root))
    return rels


def fmt_size(n: int) -> str:
    for unit in ("B", "KB", "MB"):
        if n < 1024 or unit == "MB":
            return f"{n:.0f}{unit}" if unit == "B" else f"{n:.1f}{unit}"
        n /= 1024
    return str(n)


def write_inventory(results: dict[str, list[dict]], path: Path) -> None:
    lines = [
        "# 리소스 목록 (INVENTORY)",
        "",
        "`tools/dump_resources.py`가 자동 생성한 문서입니다. 직접 고치지 마세요.",
        "",
        "- `kind`: 압축을 푼 뒤 내용으로 판별한 종류 (`tools/ftlib/detect.py`)",
        "- `SZDD`: LZ32 압축 파일 수. 원본 게임은 LZ32.dll로 압축 여부와 상관없이 읽습니다.",
        "",
    ]
    for game, entries in results.items():
        lines += [f"## {game.upper()}", ""]
        lines += ["| 폴더 | kind | 파일 수 | SZDD | 원본 크기 | 해제 후 크기 |", "|---|---|---:|---:|---:|---:|"]
        groups: dict[tuple[str, str], list[dict]] = collections.defaultdict(list)
        for e in entries:
            folder = e["path"].split("/")[0]
            groups[(folder, e.get("kind", "error"))].append(e)
        for (folder, kind), es in sorted(groups.items(), key=lambda x: (x[0][0].lower(), x[0][1])):
            sz = sum(e["size"] for e in es)
            usz = sum(e.get("unpacked_size", e["size"]) for e in es)
            nz = sum(1 for e in es if e.get("szdd"))
            lines.append(f"| {folder} | {kind} | {len(es)} | {nz} | {fmt_size(sz)} | {fmt_size(usz)} |")
        lines.append("")

        # BMP 형식 분포
        bmps = [e["bmp"] for e in entries if "bmp" in e]
        fmt = collections.Counter((b.get("bpp"), b.get("compression"), b.get("top_down")) for b in bmps)
        lines += ["### BMP 형식", "", "| bpp | 압축 | top-down | 개수 |", "|---:|---:|---|---:|"]
        for (bpp, comp, td), n in sorted(fmt.items(), key=lambda x: -x[1]):
            lines.append(f"| {bpp} | {comp} | {td} | {n} |")
        lines.append("")

        dims = collections.Counter((b.get("width"), b.get("height")) for b in bmps)
        lines += ["### 자주 나오는 BMP 크기 (상위 15)", "", "| 크기 | 개수 |", "|---|---:|"]
        for (w, h), n in dims.most_common(15):
            lines.append(f"| {w}×{h} | {n} |")
        lines.append("")

        errs = [e for e in entries if "error" in e]
        if errs:
            lines += ["### 처리 실패", ""]
            lines += [f"- `{e['path']}`: {e['error']}" for e in errs]
            lines.append("")

    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description="FT1/FT2 리소스 덤프")
    ap.add_argument("games", nargs="*", default=["ft1", "ft2"])
    ap.add_argument("--out", type=Path, default=REPO / "work" / "extracted")
    ap.add_argument("--no-png", action="store_true", help="BMP→PNG 변환 생략")
    ap.add_argument("--inventory", type=Path, default=REPO / "docs" / "formats" / "INVENTORY.md")
    ap.add_argument("-j", "--jobs", type=int, default=os.cpu_count())
    args = ap.parse_args(argv)

    results: dict[str, list[dict]] = {}
    with ProcessPoolExecutor(max_workers=args.jobs) as pool:
        for game in args.games:
            root = REPO / "private" / game
            out = args.out / game
            rels = collect(root)
            tasks = [(str(root), r, str(out), not args.no_png) for r in rels]
            entries = list(pool.map(process, tasks, chunksize=8))
            results[game] = entries
            out.mkdir(parents=True, exist_ok=True)
            (out / "manifest.json").write_text(
                json.dumps(entries, ensure_ascii=False, indent=1), encoding="utf-8"
            )
            nerr = sum(1 for e in entries if "error" in e)
            nz = sum(1 for e in entries if e.get("szdd"))
            print(f"{game}: {len(entries)} files, SZDD {nz}, errors {nerr} -> {out}")

    write_inventory(results, args.inventory)
    print(f"inventory -> {args.inventory}")
    return 1 if any("error" in e for es in results.values() for e in es) else 0


if __name__ == "__main__":
    sys.exit(main())
