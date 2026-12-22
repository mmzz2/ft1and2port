"""EVENT 스크립트를 읽기 쉬운 텍스트로 디스어셈블한다.

사용법:
    python tools/event_dump.py ft1 EVENT01          # 화면 출력
    python tools/event_dump.py ft2 --all            # extracted/ft2/event/*.txt 로 저장
    python tools/event_dump.py ft1 --all --stats    # 오프코드 사용 통계
"""

from __future__ import annotations

import argparse
import collections
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from ftlib import event  # noqa: E402
from ftlib.resfs import GameFS  # noqa: E402

REPO = Path(__file__).resolve().parent.parent


def listing(script: event.Script) -> str:
    by_off = collections.defaultdict(list)
    for name, off in script.labels:
        by_off[off].append(name)
    lines = [f"; labels: {', '.join(f'{n}@{o:06X}' for n, o in script.labels)}"]
    for ins in script.instrs:
        for name in by_off.get(ins.offset, []):
            lines.append(f"\n{name}:")
        lines.append("  " + event.format_instr(ins))
    return "\n".join(lines) + "\n"


def event_files(game: str) -> list[str]:
    data_dir = next(p for p in (REPO / "private" / game).iterdir() if p.is_dir() and p.name.lower() == "data")
    return sorted(p.name for p in data_dir.iterdir() if p.name.lower().startswith("event") and p.suffix.lower() == ".dat")


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description="EVENT 스크립트 디스어셈블")
    ap.add_argument("game", choices=["ft1", "ft2"])
    ap.add_argument("name", nargs="?")
    ap.add_argument("--all", action="store_true")
    ap.add_argument("--stats", action="store_true")
    args = ap.parse_args(argv)

    fs = GameFS(REPO / "private" / args.game)
    names = event_files(args.game) if args.all else [args.name if args.name.lower().endswith(".dat") else args.name + ".dat"]
    stats = collections.Counter()
    raw_total = 0
    for name in names:
        script = event.parse(fs.read("data/" + name), args.game)
        raw_total += script.raw_count
        for ins in script.instrs:
            stats[(ins.op, ins.sub)] += 1
        text = listing(script)
        if args.all:
            out = REPO / "work" / "extracted" / args.game / "event" / (Path(name).stem.upper() + ".txt")
            out.parent.mkdir(parents=True, exist_ok=True)
            out.write_text(text, encoding="utf-8")
        else:
            sys.stdout.write(text)
    if args.all:
        print(f"{len(names)} files, raw(unparsed) instructions: {raw_total}")
    if args.stats:
        for (op, sub), n in sorted(stats.items(), key=lambda x: (x[0][0], -1 if x[0][1] is None else x[0][1])):
            label = f"{op:02X}" + (f".{sub:02X}" if sub is not None else "")
            print(f"{label:<6} {event.OP_NAMES.get(op, ''):<10} {n}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
