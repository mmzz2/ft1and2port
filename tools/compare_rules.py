"""엔진 전투·성장 규칙(engine/game/rules.cpp)을 원본 기계어(unicorn)와 직접 비교한다.

verify_rules.py와 같은 무작위 시험을 만들고, 원본 함수를 에뮬레이터로 실행한 결과와
fttool rules-batch 결과를 비교한다 (난수 상태까지).

    python tools/compare_rules.py [-n 시행 횟수]
"""

from __future__ import annotations

import argparse
import random
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import verify_rules  # noqa: E402
from ftlib import rules  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
from ftlib.buildpaths import FTTOOL  # noqa: E402


def run_engine(lines: list[str]) -> list[list[int]]:
    with tempfile.TemporaryDirectory() as td:
        f = Path(td) / "in.txt"
        f.write_text("\n".join(lines) + "\n", encoding="ascii")
        r = subprocess.run([str(FTTOOL), "rules-batch", str(REPO / "private" / "ft1"), str(f)], capture_output=True, check=True)
    return [[int(x) for x in line.split()[1:]] for line in r.stdout.decode().splitlines()]


def u2s(u) -> str:
    return " ".join(map(str, u))


def compare(n: int) -> dict[str, int]:
    h = verify_rules.Harness("ft1")
    st = h.a["rng_state"]
    lines: list[str] = []
    expect: list[tuple[str, list[int]]] = []

    def set_state(s):
        for i, v in enumerate(s):
            h.ex.w32(st + 4 * i, v)

    # 난수: 원본 상태에서 연속으로
    rnd = random.Random(7)
    for _ in range(n // 10):
        s0 = h.rng_state()
        ms = [rnd.choice([100, 3, 0, 7, 20, 2]) for _ in range(20)]
        vals = [h.ex.call(h.a["rng"], m) for m in ms]
        lines.append(f"rng {u2s(s0)} {len(ms)} {u2s(ms)}")
        expect.append(("rng", vals + list(h.rng_state())))

    # 레벨업
    rnd = random.Random(2)
    races = [i for i, r in enumerate(h.t.races) if r["hp"] > 0]
    for _ in range(n):
        u = [0] * 62
        u[rules.ID], u[rules.RACE], u[rules.LEVEL] = 10, rnd.choice(races), rnd.randint(1, 30)
        u[rules.STATUS], u[rules.AI] = rnd.choice([0, 0, 1]), 2
        for f in (rules.MAX_HP, rules.MAX_MP, rules.ATK, rules.DEF, rules.INT, rules.RES, rules.AGI):
            u[f] = rnd.randint(1, 999)
        h.ex.release(h.base_mark)
        s0 = h.rng_state()
        addr = h.ex.alloc(struct.pack("<62h", *u))
        h.ex.call(h.a["level_up"], addr, 1, 0)
        got = list(struct.unpack("<62h", h.ex.read(addr, 124)))
        lines.append(f"level {u2s(s0)} {u2s(u)}")
        expect.append(("level", got + list(h.rng_state())))

    # 아군 레벨업 (param_2 = 0/1, 마법 습득 포함: 유닛 배치 FUN_0043f9c5, 특수 1D)
    rnd = random.Random(5)
    h.ex.w32(h.a["magic_count"], len(h.t.magic))  # 마법 표 개수 (하네스 기본값 0)
    for _ in range(n):
        u = [0] * 62
        u[rules.ID], u[rules.RACE], u[rules.LEVEL] = rnd.randint(1, 9), rnd.choice(races), rnd.randint(1, 40)
        u[rules.STATUS], u[rules.AI] = rnd.choice([0, 0, 1]), 0
        for f in (rules.MAX_HP, rules.MAX_MP, rules.ATK, rules.DEF, rules.INT, rules.RES, rules.AGI):
            u[f] = rnd.randint(1, 999)
        for k in range(10):
            u[28 + k] = rnd.randint(0, 40)
        p2 = rnd.randint(0, 1)
        h.ex.release(h.base_mark)
        s0 = h.rng_state()
        addr = h.ex.alloc(struct.pack("<62h", *u))
        h.ex.call(h.a["level_up"], addr, p2, 0)
        got = list(struct.unpack("<62h", h.ex.read(addr, 124)))
        lines.append(f"level2 {u2s(s0)} {p2} {u2s(u)}")
        expect.append(("level2", got + list(h.rng_state())))
    h.ex.w32(h.a["magic_count"], 0)

    # 물리 공격
    rnd = random.Random(1)
    done = 0
    while done < n:
        att = verify_rules.random_unit(rnd, h, 1)
        dfn = verify_rules.random_unit(rnd, h, 10)
        ax, ay = rnd.randint(3, 30), rnd.randint(3, 30)
        dx, dy = ax + rnd.choice([-1, 1, 0, 2]), ay + rnd.choice([-1, 1, 0, -2])
        att[4:8] = [ax, 0, ay, 0]
        dfn[4:8] = [dx, 0, dy, 0]
        h.heights = {(ax, ay): rnd.randint(-4, 10), (dx, dy): rnd.randint(-4, 10)}
        if rules.agi_total(att, h.t) <= 0 or rules.agi_total(dfn, h.t) <= 0:
            continue
        done += 1
        h.ex.release(h.base_mark)
        s0 = h.rng_state()
        pa = h.ex.alloc(struct.pack("<62h", *att))
        pd = h.ex.alloc(struct.pack("<62h", *dfn))
        p2 = h.ex.alloc(struct.pack("<7i", pd, ax, ay, 0, 0, 0, 0))
        h.ex.call(h.a["battle"], pa, p2, 0)
        out = struct.unpack("<7i", h.ex.read(p2, 28))
        got_dfn = list(struct.unpack("<62h", h.ex.read(pd, 124)))
        ha, hd = h.heights[(ax, ay)], h.heights[(dx, dy)]
        lines.append(f"phys {u2s(s0)} {ax} {ay} {ha} {hd} {u2s(att)} {u2s(dfn)}")
        expect.append(("phys", [out[5], out[4], out[6]] + got_dfn + list(h.rng_state())))

    # 마법 (공통 피해 계산)
    rnd = random.Random(3)
    ids = [i for i, m in enumerate(h.t.magic)
           if i not in rules.FT1_SPECIAL_MAGIC and any(m[c] for c in rules.ELEM_COLS)]
    for _ in range(n):
        mid = rnd.choice(ids)
        att = verify_rules.random_unit(rnd, h, 1)
        dfn = verify_rules.random_unit(rnd, h, 10)
        att[4:8] = [5, 0, 5, 0]
        dfn[4:8] = [6, 0, 5, 0]
        h.ex.release(h.base_mark)
        pa = h.ex.alloc(struct.pack("<62h", *att))
        pd = h.ex.alloc(struct.pack("<62h", *dfn))
        p2 = h.ex.alloc(struct.pack("<7i", pd, 5, 5, 0, 0, 0, 0))
        h.ex.call(h.a["battle"], pa, p2, mid)
        out = struct.unpack("<7i", h.ex.read(p2, 28))
        got_dfn = list(struct.unpack("<62h", h.ex.read(pd, 124)))
        lines.append(f"magic {mid} {u2s(att)} {u2s(dfn)}")
        expect.append(("magic", [out[5]] + got_dfn))

    # 행동 하나 전체 (FUN_00423a03): 무기·모든 마법·모든 아이템, 실제 유닛 배열 칸과 대상 목록 칸에서
    rnd = random.Random(9)
    units, entries = 0x472530, 0x461940
    params = [0] * 40 + list(range(1, len(h.t.magic))) + [1000 + i for i in range(len(h.t.items))]
    done = 0
    while done < n:
        param = rnd.choice(params)
        att = verify_rules.random_unit(rnd, h, rnd.choice([1, 2, 3]))
        dfn = verify_rules.random_unit(rnd, h, rnd.choice([4, 10, 10, 20]))
        dfn[rules.STATUS] = rnd.choice([0, 0, 0, 1, 2, 3, 4, 5, 6, 7, 8])
        dfn[rules.AI] = rnd.choice([0, 0, 2, 4, 7])
        dfn[rules.MAX_MP] = rnd.randint(0, 200)
        dfn[rules.MP] = rnd.randint(0, dfn[rules.MAX_MP])
        dfn[0x32] = rnd.choice([0, 0, 1])
        att[0x32] = rnd.choice([0, 0, 0, 1])  # 돌격 상태
        if dfn[rules.STATUS] == 1:
            dfn[rules.HP] = 0
        same = 1 if (param in (0x37, 0x51) and rnd.random() < 0.5) else 0
        slot_a = rnd.choice([0, 2, 11])
        slot_d = slot_a if same else rnd.choice([1, 5, 9, 12, 30])
        ax, ay = rnd.randint(3, 30), rnd.randint(3, 30)
        dx, dy = ax + rnd.choice([-1, 1, 0, 2]), ay + rnd.choice([-1, 1, 0, -2])
        att[4:8] = [ax, 0, ay, 0]
        if not same:
            dfn[4:8] = [dx, 0, dy, 0]
        h.heights = {(ax, ay): rnd.randint(-4, 10), (dx, dy): rnd.randint(-4, 10)}
        first = rnd.randint(0, 150)
        flash = rnd.choice([0, 0, 1])
        st_in = rnd.choice([0, 0, 3])
        h.ex.release(h.base_mark)
        s0 = h.rng_state()
        pa = units + 124 * slot_a
        pd = units + 124 * slot_d
        h.ex.mu.mem_write(pa, struct.pack("<62h", *att))
        if not same:
            h.ex.mu.mem_write(pd, struct.pack("<62h", *dfn))
        h.ex.mu.mem_write(entries, struct.pack("<7i", pd, ax, ay, 0, 0, first, 0))
        pe = entries + 0x1C
        h.ex.mu.mem_write(pe, struct.pack("<7i", pd, ax, ay, 0, flash, 0, st_in))
        try:
            h.ex.call(h.a["battle"], pa, pe, param)
        except Exception:  # 원본이 0으로 나누거나 표 밖을 읽는 경우 (마항·민첩 합 0 등)
            for i, v in enumerate(s0):
                h.ex.w32(h.a["rng_state"] + 4 * i, v)
            continue
        done += 1
        out = struct.unpack("<7i", h.ex.read(pe, 28))
        got_att = list(struct.unpack("<62h", h.ex.read(pa, 124)))
        got_dfn = list(struct.unpack("<62h", h.ex.read(pd, 124)))
        dfn_in = att if same else dfn
        lines.append(f"calc {u2s(s0)} {param} {ax} {ay} {h.heights[(ax, ay)]} {h.heights.get((dx, dy), 0) if not same else h.heights[(ax, ay)]}"
                     f" {slot_d} {same} {first} {flash} {st_in} {u2s(att)} {u2s(dfn_in)}")
        expect.append(("calc", [out[3], out[4], out[5], out[6]] + got_att + got_dfn + list(h.rng_state())))

    got = run_engine(lines)
    bad: dict[str, int] = {}
    total: dict[str, int] = {}
    for idx, ((kind, exp), eng) in enumerate(zip(expect, got)):
        total[kind] = total.get(kind, 0) + 1
        if exp != eng:
            bad[kind] = bad.get(kind, 0) + 1
            if kind == "calc" and bad[kind] <= 12:
                f = lines[idx].split()
                print(f"  calc param {f[4]} 칸 ({f[5]},{f[6]}) 높이 {f[7]},{f[8]}: 원본 {exp[:4]} 엔진 {eng[:4]}")
            if bad[kind] <= 2:
                diff = [(i, a, b) for i, (a, b) in enumerate(zip(exp, eng)) if a != b][:4]
                print(f"  {kind} mismatch: {diff}")
    for k in total:
        print(f"{k}: compared {total[k]}, mismatches {bad.get(k, 0)}")
    return bad


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("-n", type=int, default=1000)
    args = ap.parse_args()
    return 1 if compare(args.n) else 0


if __name__ == "__main__":
    sys.exit(main())
