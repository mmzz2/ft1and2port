"""SZDD 압축 파일을 푼다.

사용법:
    python tools/szdd.py 입력파일... [-o 출력폴더]

출력 폴더를 주지 않으면 입력 파일 옆에 '<이름>.unpacked'로 저장한다.
SZDD가 아닌 파일은 건너뛴다.
"""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from ftlib import szdd  # noqa: E402


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description="SZDD(LZ32) 압축 해제")
    ap.add_argument("inputs", nargs="+", type=Path)
    ap.add_argument("-o", "--out-dir", type=Path)
    args = ap.parse_args(argv)

    failed = 0
    for src in args.inputs:
        data = src.read_bytes()
        if not szdd.is_szdd(data):
            print(f"skip (SZDD 아님): {src}")
            continue
        try:
            raw = szdd.decompress(data)
        except szdd.SzddError as e:
            print(f"실패: {src}: {e}", file=sys.stderr)
            failed += 1
            continue
        if args.out_dir:
            args.out_dir.mkdir(parents=True, exist_ok=True)
            dst = args.out_dir / src.name
        else:
            dst = src.with_name(src.name + ".unpacked")
        dst.write_bytes(raw)
        print(f"{src} -> {dst} ({len(data)} -> {len(raw)} bytes)")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
