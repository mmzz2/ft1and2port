"""참조 구현(ftlib/rules.py)을 원본 exe 기계어 실행 결과와 비교한다.

사용법:
    python tools/verify_rules.py [ft1|ft2] [-n 시행 횟수]

원본 함수는 unicorn으로 실행한다 (ftlib/emu.py). 로그·이름 조회 함수는 stub으로 막는다.
FT1 주소만 등록되어 있다.
"""

from __future__ import annotations

import argparse
import random
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from ftlib import rules, tables  # noqa: E402
from ftlib.emu import Exe  # noqa: E402
from ftlib.resfs import GameFS  # noqa: E402

REPO = Path(__file__).resolve().parent.parent

ADDR = {
    "ft1": {
        "exe": "private/ft1/Ft.exe",
        "rng": 0x4074ED, "rng_state": 0x4523A0,
        "level_up": 0x43F433, "battle": 0x423A03, "direction": 0x43F017,
        "races_ptr": 0x455270, "items_ptr": 0x455274, "magic_ptr": 0x455278, "magic_count": 0x472524,
        "stub_log": 0x407210, "stub_name": 0x43E8F3, "tile": 0x410320,
    },
}


class Harness:
    def __init__(self, game: str):
        a = ADDR[game]
        self.a = a
        fs = GameFS(REPO / "private" / game)
        self.race_raw = fs.read("data/race.dat")
        self.item_raw = fs.read("data/item.dat")
        self.magic_raw = fs.read("data/magic.dat")
        self.t = rules.Tables(
            items=[r.values for r in tables.parse_items(self.item_raw)],
            races=[r.values for r in tables.parse_races(self.race_raw)],
            magic=[{**r.values} for r in tables.parse_magic(self.magic_raw, game)],
        )
        self.ex = Exe(str(REPO / a["exe"]))
        self.ex.w32(a["races_ptr"], self.ex.alloc(self.race_raw))
        self.ex.w32(a["items_ptr"], self.ex.alloc(self.item_raw))
        self.ex.w32(a["magic_ptr"], self.ex.alloc(self.magic_raw))
        self.ex.w32(a["magic_count"], 0)
        self.ex.stub(a["stub_log"], 0)
        self.ex.stub(a["stub_name"], 0)
        self.heights: dict[tuple[int, int], int] = {}
        self.cell_area = self.ex.alloc(b"\0" * 0x8000)  # 높이 조회 결과용 (좌표별 8바이트)
        self.height_cells: dict[tuple[int, int], int] = {}
        self.ex.stub(a["tile"], self._tile)
        self.base_mark = self.ex.mark()

    def _tile(self, ex: Exe) -> int:
        pos = (ex.arg(0), ex.arg(1))
        if pos not in self.height_cells:
            self.height_cells[pos] = self.cell_area + 8 * len(self.height_cells)
        ex.mu.mem_write(self.height_cells[pos], struct.pack("<h", self.heights.get(pos, 0)))
        return self.height_cells[pos]

    def rng_state(self):
        s = self.a["rng_state"]
        return (self.ex.r32(s), self.ex.r32(s + 4), self.ex.r32(s + 8))


def check_rng(h: Harness, n: int) -> int:
    r = rules.Rng(h.rng_state())
    bad = 0
    for i in range(n):
        m = (100, 3, 0, 7, 20)[i % 5]
        if h.ex.call(h.a["rng"], m) != r.next(m):
            bad += 1
    return bad


def random_unit(rnd: random.Random, h: Harness, uid: int) -> list[int]:
    races = [i for i, r in enumerate(h.t.races) if r["hp"] > 0]
    weapons = [i for i, it in enumerate(h.t.items) if it["kind"] == 0 and it["price"] > 0]
    armors = [i for i, it in enumerate(h.t.items) if it["kind"] == 1]
    anyitem = list(range(len(h.t.items)))
    u = [0] * 62
    u[rules.ID] = uid
    u[rules.RACE] = rnd.choice(races)
    u[rules.LEVEL] = rnd.randint(1, 30)
    u[rules.DIR] = rnd.randint(0, 3)
    u[rules.STATUS] = rnd.choice([0, 0, 0, 0, 2, 3, 5, 8])
    u[rules.AI] = rnd.choice([0, 2, 4])
    u[rules.WEAPON] = rnd.choice(weapons)
    u[rules.ARMOR] = rnd.choice(armors + [0])
    u[rules.EQUIP1] = rnd.choice(anyitem + [0] * 50)
    u[rules.EQUIP2] = rnd.choice(anyitem + [0] * 50)
    u[rules.MAX_HP] = rnd.randint(20, 400)
    u[rules.HP] = rnd.randint(1, u[rules.MAX_HP])
    for f in (rules.ATK, rules.DEF, rules.INT, rules.RES, rules.AGI):
        u[f] = rnd.randint(5, 120)
    for f in range(rules.BUFF_ATK, rules.BUFF_ELEM0 + 3):
        u[f] = rnd.choice([0, 0, 0, rnd.randint(-10, 20)])
    return u


def check_physical(h: Harness, n: int, seed: int = 1) -> int:
    rnd = random.Random(seed)
    bad = 0
    for _ in range(n):
        att = random_unit(rnd, h, 1)
        dfn = random_unit(rnd, h, 10)
        ax, ay = rnd.randint(3, 30), rnd.randint(3, 30)  # 맵 좌표는 0 이상
        dx, dy = ax + rnd.choice([-1, 1, 0, 2]), ay + rnd.choice([-1, 1, 0, -2])
        att[4:8] = [ax, 0, ay, 0]
        dfn[4:8] = [dx, 0, dy, 0]
        h.heights = {(ax, ay): rnd.randint(-4, 10), (dx, dy): rnd.randint(-4, 10)}
        if rules.agi_total(att, h.t) <= 0 or rules.agi_total(dfn, h.t) <= 0:
            continue
        h.ex.release(h.base_mark)
        pa = h.ex.alloc(struct.pack("<62h", *att))
        pd = h.ex.alloc(struct.pack("<62h", *dfn))
        p2 = h.ex.alloc(struct.pack("<7i", pd, ax, ay, 0, 0, 0, 0))
        rng = rules.Rng(h.rng_state())
        h.ex.call(h.a["battle"], pa, p2, 0)
        out = struct.unpack("<7i", h.ex.read(p2, 28))
        got_dfn = list(struct.unpack("<62h", h.ex.read(pd, 124)))

        exp_dfn = list(dfn)
        res = rules.physical_attack(att, exp_dfn, (ax, ay), h.t, rng, h.heights[(ax, ay)], h.heights[(dx, dy)])
        exp_out = (res.damage, int(res.critical) if res.hit else 0, res.status)
        got_out = (out[5], out[4], out[6])
        if got_out != exp_out or got_dfn != exp_dfn or h.rng_state() != (rng.s1, rng.s2, rng.s3):
            bad += 1
            if bad <= 3:
                print("mismatch", "got", got_out, "exp", exp_out,
                      [(i, a, b) for i, (a, b) in enumerate(zip(got_dfn, exp_dfn)) if a != b][:4])
    return bad


def check_level_up(h: Harness, n: int, seed: int = 2) -> int:
    rnd = random.Random(seed)
    bad = 0
    races = [i for i, r in enumerate(h.t.races) if r["hp"] > 0]
    for _ in range(n):
        u = [0] * 62
        u[rules.ID], u[rules.RACE], u[rules.LEVEL] = 10, rnd.choice(races), rnd.randint(1, 30)
        u[rules.STATUS], u[rules.AI] = rnd.choice([0, 0, 1]), 2  # AI != 0: 마법 습득 처리 생략
        for f in (rules.MAX_HP, rules.MAX_MP, rules.ATK, rules.DEF, rules.INT, rules.RES, rules.AGI):
            u[f] = rnd.randint(1, 999)
        h.ex.release(h.base_mark)
        addr = h.ex.alloc(struct.pack("<62h", *u))
        rng = rules.Rng(h.rng_state())
        h.ex.call(h.a["level_up"], addr, 1, 0)
        got = list(struct.unpack("<62h", h.ex.read(addr, 124)))
        exp = list(u)
        rules.level_up(exp, h.t.races[u[rules.RACE]], rng)
        if got != exp or h.rng_state() != (rng.s1, rng.s2, rng.s3):
            bad += 1
    return bad


def check_magic(h: Harness, n: int, seed: int = 3) -> int:
    rnd = random.Random(seed)
    ids = [i for i, m in enumerate(h.t.magic)
           if i not in rules.FT1_SPECIAL_MAGIC and any(m[c] for c in rules.ELEM_COLS)]
    bad = 0
    for _ in range(n):
        mid = rnd.choice(ids)
        att = random_unit(rnd, h, 1)
        dfn = random_unit(rnd, h, 10)
        att[4:8] = [5, 0, 5, 0]
        dfn[4:8] = [6, 0, 5, 0]
        h.ex.release(h.base_mark)
        pa = h.ex.alloc(struct.pack("<62h", *att))
        pd = h.ex.alloc(struct.pack("<62h", *dfn))
        p2 = h.ex.alloc(struct.pack("<7i", pd, 5, 5, 0, 0, 0, 0))
        before = h.rng_state()
        h.ex.call(h.a["battle"], pa, p2, mid)
        out = struct.unpack("<7i", h.ex.read(p2, 28))
        got_dfn = list(struct.unpack("<62h", h.ex.read(pd, 124)))
        exp_dfn = list(dfn)
        dmg = rules.magic_attack(att, exp_dfn, mid, h.t)
        if out[5] != dmg or got_dfn != exp_dfn or h.rng_state() != before:
            bad += 1
            if bad <= 3:
                print("magic mismatch", mid, h.t.magic[mid], "got", out[5], "exp", dmg)
    return bad, ids


def main(argv=None) -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("game", nargs="?", default="ft1", choices=list(ADDR))
    ap.add_argument("-n", type=int, default=500)
    args = ap.parse_args(argv)
    h = Harness(args.game)
    magic_bad, magic_ids = check_magic(h, args.n)
    results = {
        "rng": check_rng(h, args.n * 4),
        "level_up": check_level_up(h, args.n),
        "physical": check_physical(h, args.n),
        "magic": magic_bad,
    }
    print(f"magic ids tested: {magic_ids}")
    for k, v in results.items():
        print(f"{k}: mismatches {v}")
    return 1 if any(results.values()) else 0


if __name__ == "__main__":
    sys.exit(main())
