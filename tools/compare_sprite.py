"""FT2 유닛 스프라이트 생성(FUN_004196f0 → FUN_00419060)을 원본 기계어(unicorn)와 엔진으로 비교한다.

무작위 유닛 레코드(종족, 번호, 방향, 상태, AI, 장비, +0x5C/+0x60), 맵 번호, 모드로
원본 함수를 실행해 만들어진 인스턴스(본 스프라이트·상태 아이콘·그림자)의 동작 이름과 플래그를 모으고,
fttool sprite-batch 결과와 비교한다.

원본에서 그래픽 함수는 stub으로 막고 인자만 기록한다:
  FUN_0042db30 인스턴스 생성(종류), FUN_0042df50 동작 지정(이름, 플래그: FUN_0042d520의 '#' 규칙 포함),
  FUN_0042dfc0 위치(아이콘 높이), FUN_0042fd30/FUN_0042c460 시트 경로·읽기 (파일이 있으면 성공).

    python tools/compare_sprite.py [-n 시행 횟수]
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

from ftlib import apd  # noqa: E402
from unicorn.x86_const import UC_X86_REG_ESP  # noqa: E402

from ftlib.emu import RET, Exe  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
from ftlib.buildpaths import FTTOOL  # noqa: E402
GAME = REPO / "private" / "ft2"

A = {
    "wrapper": 0x4196F0,  # FUN_004196f0 (글자 고르기 → FUN_00419060)
    "mode": 0x4499BC,  # u16, 4 = 이벤트
    "disable_anime": 0x449228,
    "race_count": 0x46292C,
    "race_table": 0x44A3A0,
    "item_table": 0x44A3A4,
    "sheets": 0x45EAD0,  # 종족별 시트 핸들
    "map_no": 0x449218,
    "system_sheet": 0x449210,  # i16
    "iat_lstrcat": 0x46D484,
    "iat_lstrlen": 0x46D488,
    "iat_lstrcpy": 0x46D4FC,
}
SYSTEM = 0x777


def find_file(directory: Path, name: str) -> Path | None:
    low = name.lower()
    for p in directory.iterdir():
        if p.name.lower() == low:
            return p
    return None


class Harness:
    def __init__(self):
        self.ex = Exe(str(GAME / "Ft.exe"))
        ex = self.ex
        data = GAME / "DATA"
        race = find_file(data, "race.dat").read_bytes()
        item = find_file(data, "item.dat").read_bytes()
        self.race_count = len(race) // 0x56
        self.items = len(item) // 0x38
        ex.w32(A["race_table"], ex.alloc(race))
        ex.w32(A["item_table"], ex.alloc(item))
        ex.w32(A["race_count"], self.race_count)
        ex.w32(A["disable_anime"], 0)
        ex.mu.mem_write(A["system_sheet"], struct.pack("<h", SYSTEM))
        self.path_buf = ex.alloc(b"\0" * 64)
        self.anims: dict[int, list[str]] = {SYSTEM: self.anim_names(find_file(GAME / "Sprite", "system.apd"))}
        self.sheet_cache: dict[tuple[int, str], list[str] | None] = {}
        # 가져오기 함수: RET 페이지 안 주소를 IAT에 넣고 stub으로
        lstrcat, lstrlen, lstrcpy = RET + 0x200, RET + 0x210, RET + 0x220
        ex.w32(A["iat_lstrcat"], lstrcat)
        ex.w32(A["iat_lstrlen"], lstrlen)
        ex.w32(A["iat_lstrcpy"], lstrcpy)
        # Win32 API는 stdcall: 호출된 쪽이 인자를 치운다
        ex.stub(lstrcat, self.stdcall(2, self._lstrcat))
        ex.stub(lstrcpy, self.stdcall(2, self._lstrcpy))
        ex.stub(lstrlen, self.stdcall(1, lambda e: len(self.cstr(e.arg(0)))))
        ex.stub(0x403590, self._cell_pos)
        ex.stub(0x42FD30, self._path)
        ex.stub(0x42C460, self._load)
        ex.stub(0x42DC90, 0)
        ex.stub(0x42DB30, self._create)
        ex.stub(0x42DF50, self._set_anim)
        ex.stub(0x42E140, 0)
        ex.stub(0x42DFC0, self._move)
        ex.stub(0x42E0B0, 0)
        ex.stub(0x42F190, 0)
        sprites = {p.name.lower() for p in (GAME / "Sprite").iterdir()}
        self.with_sheet = [r for r in range(self.race_count) if f"char_{r:02d}a.apd" in sprites]
        self.unit_mem = ex.alloc(b"\0" * 0x7C)
        self.mark = ex.mark()

    @staticmethod
    def stdcall(nargs: int, fn):
        def wrapped(e):
            ret = fn(e)
            esp = e.mu.reg_read(UC_X86_REG_ESP)
            ret_addr = e.r32(esp, signed=False)
            esp += 4 * nargs
            e.w32(esp, ret_addr)
            e.mu.reg_write(UC_X86_REG_ESP, esp)
            return ret

        return wrapped

    @staticmethod
    def anim_names(path: Path | None) -> list[str] | None:
        if path is None:
            return None
        return [a.name for a in apd.parse(path.read_bytes()).anims]

    def cstr(self, addr: int) -> bytes:
        out = bytearray()
        while True:
            b = self.ex.read(addr + len(out), 1)[0]
            if b == 0:
                return bytes(out)
            out.append(b)

    # ---- stub
    def _lstrcat(self, e):
        dst, src = e.arg(0), e.arg(1)
        d = self.cstr(dst)
        e.mu.mem_write(dst + len(d), self.cstr(src) + b"\0")
        return dst

    def _lstrcpy(self, e):
        dst, src = e.arg(0), e.arg(1)
        e.mu.mem_write(dst, self.cstr(src) + b"\0")
        return dst

    def _cell_pos(self, e):
        e.w32(e.arg(2), 1000)
        e.w32(e.arg(3), 2000)
        return 0

    def _path(self, e):
        self.want = (e.arg(1) & 0xFF, chr(e.arg(2) & 0xFF))
        return self.path_buf

    def _load(self, e):
        race, letter = self.want
        key = (race, letter)
        if key not in self.sheet_cache:
            self.sheet_cache[key] = self.anim_names(find_file(GAME / "Sprite", f"char_{race:02d}{letter}.apd"))
        names = self.sheet_cache[key]
        if names is None:
            return 0
        h = 0x1000 + race
        self.anims[h] = names
        return h

    def _create(self, e):
        self.next_inst += 1
        self.inst[self.next_inst] = {"sheet": e.arg(1), "kind": e.arg(4), "name": None, "flags": 0, "y": None}
        return self.next_inst

    def _set_anim(self, e):
        # FUN_0042df50 → FUN_0042d520: 이름이 있어야 하고, 좌우 반전이면 "<이름>#"이 있을 때 그것을 반전 없이
        inst = self.inst[e.arg(0)]
        names = self.anims.get(inst["sheet"]) or []
        name = self.cstr(e.arg(1)).decode("latin1")
        flags = e.arg(2) & 0xFF

        def find(n):
            for i, a in enumerate(names):
                if a.upper() == n.upper():
                    return i
            return -1

        idx = find(name)
        if idx < 0:
            return 0
        if flags & 0x10:
            h = find(name + "#")
            if h >= 0:
                idx, flags = h, flags & ~0x10
        inst["name"], inst["flags"] = names[idx], flags
        return 1

    def _move(self, e):
        y = e.arg(2) & 0xFFFF
        self.inst[e.arg(0)]["y"] = (y - 0x10000 if y >= 0x8000 else y) - 2000
        return 0

    # ---- 실행
    def run(self, words: list[int], map_no: int, mode: int) -> str:
        ex = self.ex
        ex.release(self.mark)
        ex.mu.mem_write(A["sheets"], b"\0" * 4 * 0x80)
        ex.mu.mem_write(A["mode"], struct.pack("<H", mode))
        ex.w32(A["map_no"], map_no)
        ex.mu.mem_write(self.unit_mem, struct.pack("<62h", *words))
        self.inst: dict[int, dict] = {}
        self.next_inst = 0
        ex.call(A["wrapper"], self.unit_mem)
        main = icon = shadow = None
        for v in self.inst.values():
            if v["kind"] in (3, 4):
                main = v
                expect_kind = 3 if words[9] == 7 else 4
                assert v["kind"] == expect_kind, (words, v)
            elif v["kind"] == 5:
                icon = v
            elif v["kind"] == 2:
                shadow = v
        out = "main "
        out += f"{main['name']} {main['flags']}" if main and main["name"] else "- 0"
        out += " icon "
        out += f"{icon['name']} {icon['y']}" if icon and icon["name"] else "- 0"
        out += " shadow "
        out += shadow["name"] if shadow and shadow["name"] else "-"
        return out


def random_unit(rnd: random.Random, h: Harness) -> list[int]:
    w = [0] * 62
    w[0] = rnd.choice([1, 2, 3, 5, 8, 9, 10, 15, 29, 30, 31, 50, 100, 1000])
    # 시트가 있는 종족 위주로 (없는 종족·표 밖 번호·오브젝트 7도 조금)
    w[1] = rnd.choice(h.with_sheet * 4 + list(range(h.race_count + 2)) + [7, 0x17, 0x48, 0x49, 0x16] * 6)
    w[2] = rnd.randint(1, 20)
    w[3] = rnd.randint(0, 3)
    w[4], w[6] = rnd.randint(0, 20), rnd.randint(0, 20)
    w[8] = rnd.choice([0] * 6 + list(range(1, 12)))
    w[9] = rnd.choice([0, 0, 1, 2, 7])
    levitate = [68, 75, 109, 126]
    for i in range(10, 14):
        w[i] = rnd.choice([0, 0, rnd.randrange(h.items), rnd.choice(levitate)])
    w[0x2E] = rnd.choice([0, 1])
    w[0x30] = rnd.choice([0, 1])
    return w


def run_engine(lines: list[str]) -> list[str]:
    with tempfile.TemporaryDirectory() as td:
        f = Path(td) / "in.txt"
        f.write_text("\n".join(lines) + "\n", encoding="ascii")
        r = subprocess.run([str(FTTOOL), "sprite-batch", str(GAME), str(REPO / "work" / "fonts"), str(f)], capture_output=True, check=True)
    return r.stdout.decode("latin1").splitlines()


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("-n", type=int, default=2000)
    args = ap.parse_args()
    h = Harness()
    rnd = random.Random(11)
    lines, expect = [], []
    for _ in range(args.n):
        w = random_unit(rnd, h)
        map_no = rnd.choice([1, 2, 0x45, 0x45])
        mode = rnd.choice([4, 4, 4, 1])
        lines.append(f"{map_no} {mode} " + " ".join(map(str, w)))
        expect.append(h.run(w, map_no, mode))
    got = run_engine(lines)
    bad = [(lines[i], expect[i], got[i] if i < len(got) else None) for i in range(len(expect)) if i >= len(got) or got[i] != expect[i]]
    kinds: dict[str, int] = {}
    for e in expect:
        k = e.split()[1]
        kinds[k] = kinds.get(k, 0) + 1
    print(f"{len(expect)}건, 불일치 {len(bad)}건")
    print("본 스프라이트 동작 분포:", dict(sorted(kinds.items(), key=lambda x: -x[1])))
    for line, e, g in bad[:15]:
        print("입력", line[:80], "\n  원본", e, "\n  엔진", g)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
