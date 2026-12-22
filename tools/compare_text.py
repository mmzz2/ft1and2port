"""엔진 글자 출력(fttool render-text)을 실제 GDI 기반 참조 구현(ftlib.textref)과 비교한다 (Windows 전용).

대상: 모든 이벤트 대사의 글자 조각 ([C]/[S] 코드로 나뉜 부분)과 화자 이름을
원본이 쓰는 크기·스타일로, 그리고 일부 문자열을 모든 스타일·크기로 그린다.

    python tools/compare_text.py            # ft1, ft2
    python tools/compare_text.py --game ft1 --limit 500
"""

from __future__ import annotations

import argparse
import re
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))

from ftlib import event, textref  # noqa: E402
from ftlib.gdifont import GdiFont  # noqa: E402
from ftlib.resfs import GameFS  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
from ftlib.buildpaths import FTTOOL  # noqa: E402
CODE = re.compile(r"\[([CS])(\d*)\]")


def font_for(game: str, size: int, style: int) -> tuple[str, int, bool]:
    if game == "ft1":
        return ("바탕체" if style == 3 else "굴림체", size, style == 3)
    return ("바탕", size, style == 3)


def collect_jobs(game: str) -> list[tuple[int, int, int, str]]:
    """(size, color, style, text) 목록. 대사는 원본처럼 크기 상태를 이어 가며 나눈다."""
    fs = GameFS(REPO / "private" / game)
    jobs: set[tuple[int, int, int, str]] = set()
    size, color = 16, 30
    samples: list[str] = []
    for key in sorted(fs._index):
        if not re.match(r"data/event\d+\.dat$", key):
            continue
        for ins in event.parse(fs.read(key), game).instrs:
            if ins.name != "text":
                continue
            s = ins.args[0]
            pos = 0
            for m in CODE.finditer(s):
                if m.start() > pos:
                    jobs.add((size, color, 1, s[pos:m.start()]))
                v = int(m.group(2) or 0)
                if m.group(1) == "C":
                    color = v or 30
                else:
                    size = v or 16
                pos = m.end()
            if pos < len(s):
                jobs.add((size, color, 1, s[pos:]))
                if len(samples) < 40 and len(s) > 8:
                    samples.append(s[pos:])
    for txt in samples + ["[", "「", "ABC xyz 012", "가나다 한글　전각", "A_B*C 가_나*다"]:
        for style in (0, 1, 2, 3):
            for size in (12, 16, 24, 48, 60):
                jobs.add((size, 30, style, txt))
    return sorted(jobs)


def run_engine(game: str, jobs) -> list[np.ndarray]:
    with tempfile.TemporaryDirectory() as td:
        jf, of = Path(td) / "jobs.txt", Path(td) / "out.bin"
        jf.write_text("".join(f"{s} {c} {st} {t.encode('cp949').hex()}\n" for s, c, st, t in jobs), encoding="ascii")
        subprocess.run([str(FTTOOL), "render-text", str(REPO / "private" / game), str(REPO / "work" / "fonts" / game), str(jf), str(of)],
                       check=True)
        data = of.read_bytes()
    out, p = [], 0
    for _ in jobs:
        cx, cy = struct.unpack_from("<HH", data, p)
        p += 4
        out.append(np.frombuffer(data, dtype=np.uint8, count=cx * cy, offset=p).reshape(cy, cx))
        p += cx * cy
    return out


def compare(game: str, limit: int | None) -> int:
    jobs = collect_jobs(game)
    if limit:
        jobs = jobs[:limit]
    got = run_engine(game, jobs)
    fonts: dict[tuple, GdiFont] = {}
    bad = skipped = 0
    for (size, color, style, text), eng in zip(jobs, got):
        key = font_for(game, size, style)
        if key not in fonts:
            fonts[key] = GdiFont(key[0], key[1], 700, key[2])
        if fonts[key].extent(text)[0] + 0x24 > textref.SCRATCH_W:
            skipped += 1  # 임시 서피스(640)보다 넓은 글자: 원본도 정상 출력되지 않으므로 제외 (시험용 조합에서만 생김)
            continue
        ref = textref.render_block(fonts[key], text, color, style, game=game)
        if ref.shape != eng.shape or not np.array_equal(ref, eng):
            bad += 1
            if bad <= 5:
                diff = "shape" if ref.shape != eng.shape else f"{int((ref != eng).sum())} px"
                print(f"  mismatch size={size} style={style} {text!r}: {diff} ref={ref.shape} eng={eng.shape}")
    for f in fonts.values():
        f.close()
    print(f"{game} text: compared {len(jobs) - skipped}, mismatches {bad} (skipped wider than 640: {skipped})")
    return bad


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--game", choices=["ft1", "ft2"], action="append")
    ap.add_argument("--limit", type=int)
    args = ap.parse_args()
    bad = sum(compare(g, args.limit) for g in args.game or ["ft1", "ft2"])
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
