"""엔진 이벤트 VM 검증.

1. 정적 디코딩: fttool event-decode 결과가 Python 파서(ftlib.event)와 명령마다 같은지
2. 실행: 모든 라벨을 '모든 대기가 곧바로 끝나는 호스트'로 끝까지 돌려,
   - 실행한 명령 위치가 모두 정적 디코딩의 명령 시작 위치인지 (명령 경계가 어긋나지 않는지)
   - 어떤 이유로 끝났는지 (0xFF end, 라벨 없음, 0xFF가 아닌 위치 등) 집계

    python tools/compare_event.py
"""

from __future__ import annotations

import collections
import re
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from ftlib import event  # noqa: E402
from ftlib.resfs import GameFS  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
from ftlib.buildpaths import FTTOOL  # noqa: E402


def py_line(ins: event.Instr) -> str:
    if ins.raw is not None:
        return f"{ins.offset} {ins.op} -1 1"
    parts = [str(ins.offset), str(ins.op), str(ins.sub if ins.sub is not None else -1), "0"]
    for a in ins.args:
        if isinstance(a, str):
            parts.append("s:" + a.encode("cp949", "replace").hex())
        elif isinstance(a, list):
            parts.append("L:" + ",".join(map(str, a)))
        else:
            parts.append(str(a))
    return " ".join(parts)


def events(game: str) -> list[str]:
    fs = GameFS(REPO / "private" / game)
    return sorted(Path(fs.find(k)).name for k in fs._index if re.match(r"data/event\d+\.dat$", k))


def run(*args) -> str:
    return subprocess.run([str(FTTOOL), *map(str, args)], check=True, capture_output=True).stdout.decode()


def compare(game: str) -> int:
    fs = GameFS(REPO / "private" / game)
    bad = 0
    n_instr = 0
    ends = collections.Counter()
    n_labels = 0
    for name in events(game):
        raw = fs.read("data/" + name)
        sc = event.parse(raw, game)
        py = [py_line(i) for i in sc.instrs]
        eng = run("event-decode", REPO / "private" / game, name).splitlines()
        n_instr += len(py)
        if py != eng:
            bad += 1
            for k, (a, b) in enumerate(zip(py, eng)):
                if a != b:
                    print(f"  {game} {name} decode #{k}: py={a!r} eng={b!r}")
                    break
            else:
                print(f"  {game} {name} decode count py={len(py)} eng={len(eng)}")
        starts_by_file: dict[int, set[int]] = {}

        def starts_of(num: int) -> set[int]:
            if num not in starts_by_file:
                nm = f"data/event{num:02d}.dat"
                starts_by_file[num] = {i.offset for i in event.parse(fs.read(nm), game).instrs}
            return starts_by_file[num]

        own = int(re.search(r"\d+", name).group())
        for label, _ in sc.labels:
            n_labels += 1
            out = run("event-run", REPO / "private" / game, name, label, 20000).splitlines()
            tail = out[-1].split()
            ends[(tail[1], int(tail[2]))] += 1
            stray = []
            cur = starts_of(own)
            for x in out[:-1]:
                o = int(x)
                if o < 0:  # op 3C: 다른 이벤트 파일로
                    cur = starts_of(-o - 1)
                elif o not in cur:
                    stray.append(o)
            if stray:
                bad += 1
                print(f"  {game} {name} {label}: executed non-boundary offsets {stray[:3]}")
    print(f"{game} events: {len(events(game))} files, {n_instr} instrs, {n_labels} labels run, mismatches {bad}")
    names = {-1: "not-FF", -3: "no-label", 0xFF: "end(FF)", 0x24: "end_battle", 0x2F: "return-without-call"}
    print("  end reasons:", ", ".join(f"{s}/{names.get(op, hex(op))}: {c}" for (s, op), c in sorted(ends.items())))
    return bad


def main() -> int:
    bad = sum(compare(g) for g in ("ft1", "ft2"))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
