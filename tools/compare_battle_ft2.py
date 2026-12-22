"""FT2 전투 맵 계산(engine/game/battle.cpp)을 FT2 원본 기계어(private/ft2/backup/Ft.exe, unicorn)와 직접 비교한다.

compare_battle.py(FT1)의 FT2 판. FT2 함수 주소는 FT1 함수와 디컴파일 상수 패턴을 맞대어 찾았다 (docs/re/FT2_BATTLE.md).
  FUN_00413300(유닛, param)  범위 표 (FT1 FUN_00421305)
  FUN_00412570(x, y)         경로 (FT1 FUN_00420110, DAT_0045a1e8)
  FUN_004128b0(x, y)         커서 종류 (FT1 FUN_00420497)
  FUN_00412890()             표 버리기 (FT1 FUN_00420464)

원본 쪽 stub: FUN_00402590(칸 조회), LocalAlloc/LocalFree, FUN_0042d6f0(커서 애니메이션 이름).

    python tools/compare_battle_ft2.py [-n 맵당 시행] [--maps N]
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

from unicorn import UcError  # noqa: E402
from unicorn.x86_const import UC_X86_REG_ESP  # noqa: E402

from ftlib import mapfmt, rules, tables  # noqa: E402
from ftlib.emu import RET, Exe  # noqa: E402
from ftlib.resfs import GameFS  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
from ftlib.buildpaths import FTTOOL  # noqa: E402

A = {
    "races": 0x44A3A0, "items": 0x44A3A4, "magic": 0x44A3A8, "magic_count": 0x462928,
    "units": 0x462930,
    "grid": 0x45A29C, "path": 0x45A1E8,
    "build": 0x413300, "path_fn": 0x412570, "cursor": 0x4128B0, "reset": 0x412890,
    "cell": 0x402590, "cursor_name": 0x42D6F0,
    "ai": 0x40BBD0, "ai_grid": 0x44EB48, "ai_list": 0x450DC0,
    "exec": 0x414CF0, "rng_state": 0x44B788, "charge": 0x449270,
    # 로그(FUN_0042f190), 행동 연출(FUN_00439b40, FUN_00432950), 화면 갱신(FUN_0041aed0, FUN_004196f0, FUN_0041ae20,
    # FUN_00406950), 효과 끝(FUN_0042e0b0)
    "exec_stubs": [0x42F190, 0x439B40, 0x432950, 0x41AED0, 0x4196F0, 0x41AE20, 0x406950, 0x42E0B0],
    "bow": 0x437A60, "resolve": 0x413FE0,
    "enemy": 0x40B850, "status_range": 0x4179B0, "status": 0x4179F0,
    # 적 턴의 화면 함수 (스크롤·화면 다시 그리기)
    "enemy_stubs": [0x4034B0, 0x402620, 0x408580],
    # 결과 판정의 화면·스프라이트·글 상자 함수 (stub 0)
    "resolve_stubs": [0x42D680, 0x42DC90, 0x42D1A0, 0x418230, 0x41AC10, 0x42E0F0, 0x42E3E0, 0x42E350, 0x408A50,
                      0x4092B0, 0x409160, 0x414B90, 0x418730, 0x4189A0, 0x408F60, 0x430750, 0x409320, 0x41AB30,
                      0x42E670, 0x42EA20],
    "select": 0x4129A0, "targets": 0x459A00, "target_count": 0x45A278, "acting": 0x45A28C, "effect": 0x460F90,
    "iat_localalloc": 0x46D508, "iat_localfree": 0x46D50C,
}
CURSOR = {0x449FC8: 1, 0x449FD0: 2}  # ENEMY, FRIEND (그 밖은 아래에서 이름으로)


class Harness:
    def __init__(self):
        fs = GameFS(REPO / "private" / "ft2")
        self.fs = fs
        race, item, magic = fs.read("data/race.dat"), fs.read("data/item.dat"), fs.read("data/magic.dat")
        self.races = [r.values for r in tables.parse_races(race)]
        self.items = [r.values for r in tables.parse_items(item)]
        self.magic = [r.values for r in tables.parse_magic(magic, "ft2")]
        ex = self.ex = Exe(str(REPO / "private" / "ft2" / "backup" / "Ft.exe"))
        ex.w32(A["races"], ex.alloc(race))
        ex.w32(A["items"], ex.alloc(item))
        ex.w32(A["magic"], ex.alloc(magic))
        ex.w32(A["magic_count"], len(self.magic))
        la, lf = RET + 0x200, RET + 0x210
        ex.w32(A["iat_localalloc"], la)
        ex.w32(A["iat_localfree"], lf)
        ex.stub(la, self.stdcall(2, lambda e: e.alloc(b"\0" * e.arg(1))))
        ex.stub(lf, self.stdcall(1, lambda e: 0))
        ex.stub(A["cell"], self._cell)
        ex.stub(A["cursor_name"], self._cursor_name)
        for a in A["exec_stubs"]:
            ex.stub(a, 0)
        for a in A["resolve_stubs"] + A["enemy_stubs"] + [0x408FA0, 0x41DD50, 0x432890]:
            ex.stub(a, 0)
        ex.w32(0x44A3C8, 0)  # 돈
        ex.mu.mem_write(0x45EC00, b"\0" * 320)  # 소지품
        ex.w32(0x449284, 0)  # 창 핸들 없음
        ex.w32(0x44A3B0, 0)
        # FUN_0040b970의 초기화하지 않은 최소 거리 ([esp+0x1c] → ebx): 엔진은 INT_MAX
        from unicorn import UC_HOOK_CODE

        def _init_min(mu, addr, size, user):
            esp = mu.reg_read(UC_X86_REG_ESP)
            mu.mem_write(esp + 0x1C, struct.pack("<i", 0x7FFFFFFF))

        ex.mu.hook_add(UC_HOOK_CODE, _init_min, begin=0x40BB08, end=0x40BB08)
        self.text_buf = ex.alloc(b"x\0" + b"\0" * 14)
        ex.stub(0x42FD30, lambda e: self.text_buf)  # 문자열 자원
        self.labels: list[str] = []
        ex.stub(0x43CFB0, self._event)  # 이벤트 시작: 라벨만 적고 '없음'
        ws, sr = RET + 0x240, RET + 0x230
        ex.w32(0x46D57C, ws)  # wsprintfA (cdecl, 가변 인자)
        ex.stub(ws, self._wsprintf)
        ex.w32(0x46D660, sr)  # SetRect (stdcall 5)
        ex.stub(sr, self.stdcall(5, lambda e: 1))
        ex.stub(0x42DAA0, self._sprite_size)  # 스프라이트 지금 프레임 크기 (폭 eax, 높이 edx): 화살 판정의 유닛 높이
        self.mark = ex.mark()
        self.crashes = 0
        self.crash_kind: dict[str, int] = {}
        self.cells: dict[tuple[int, int], int] = {}

    @staticmethod
    def _sprite_size(e):
        from unicorn.x86_const import UC_X86_REG_EDX
        hnd = e.arg(0) & 0xFFFF
        e.mu.reg_write(UC_X86_REG_EDX, (hnd * 37) % 50 + 20 if hnd else 0)
        return 32

    def bow(self, sx: int, sy: int, tgt: int) -> str | None:
        # FUN_00437a60 (FT1 FUN_00427491): 화살이 처음 맞는 유닛
        ex = self.ex
        from ftlib.emu import STACK
        ex.mu.mem_write(STACK, b"\0" * 0x18000)
        try:
            ex.w32(0x44C0CC, 0)
            ex.call(A["bow"], sx, sy, A["units"] + 124 * tgt, 0, 0, 0, 0, 0, 0)
        except Exception:
            return None
        r = ex.r32(0x44C0CC, signed=False)  # 결과는 DAT_0044c0cc
        return f"bow {(r - A['units']) // 124 if r else -1}"

    def _wsprintf(self, e):
        fmt = bytes(e.mu.mem_read(e.arg(1), 32)).split(b"\0")[0].decode("latin1")
        v = e.arg(2)
        out = fmt.replace("%02d", f"{v:02d}").replace("%d", str(v)).encode("latin1") + b"\0"
        e.mu.mem_write(e.arg(0), out)
        return len(out) - 1

    def _event(self, e):
        self.labels.append(bytes(e.mu.mem_read(e.arg(1), 16)).split(b"\0")[0].decode("latin1"))
        return 0

    def resolve(self, seed: tuple[int, int, int]) -> str | None:
        # FUN_00413fe0 (FT1 FUN_004223ca): 단계 DAT_0045a284. 숫자 표시(단계 0·1)는 건너뛰고 2부터
        ex = self.ex
        for i, v in enumerate(seed):
            ex.w32(A["rng_state"] + 4 * i, v)
        ex.mu.mem_write(0x459F88, b"\0" * 600)  # 숫자 스프라이트 없음
        ex.w32(0x45A284, 2)
        self.labels = []
        saved_units = ex.read(A["units"], 124 * 50)
        t = 100000
        try:
            for _ in range(20000):
                if ex.call(A["resolve"], t) == 0:
                    break
                t += 5000
            else:
                raise RuntimeError("끝나지 않음")
        except Exception as err:
            ex.mu.mem_write(A["units"], saved_units)
            from unicorn.x86_const import UC_X86_REG_EIP
            k = f"resolve {err} at {ex.mu.reg_read(UC_X86_REG_EIP):#x}"
            self.crashes += 1
            self.crash_kind[k] = self.crash_kind.get(k, 0) + 1
            return None
        ex.w32(0x4499BC, 1)
        st = [ex.r32(A["rng_state"] + 4 * i) for i in range(3)]
        return " ".join(["resolve"] + self.labels + [f"rng {st[0]},{st[1]},{st[2]} units"] + self._units_dump())

    def turn_cmd(self, kind: str, seed: tuple[int, int, int], allies: int = 0) -> str | None:
        # 상태이상 턴 FUN_004179b0(아군?) + FUN_004179f0 반복, 적 턴 FUN_0040b850(1) + FUN_0040b850(0) 반복
        ex = self.ex
        from ftlib.emu import STACK
        for i, v in enumerate(seed):
            ex.w32(A["rng_state"] + 4 * i, v)
        saved = [(a, ex.read(a, n)) for a, n in ((A["units"], 124 * 50), (A["targets"], 0x578), (A["target_count"], 4),
                                                 (A["acting"], 4), (A["effect"], 8), (A["path"], 120), (A["grid"], 4))]
        g = ex.r32(A["grid"], signed=False)
        if g:
            saved.append((g, ex.read(g, 0x6E4)))
        out = [kind]
        try:
            if kind == "enemyturn":
                ex.call(A["enemy"], 1)
                for _ in range(2000):
                    ex.mu.mem_write(STACK, b"\0" * 0x18000)
                    if ex.call(A["enemy"], 0, count=500_000_000) != 0:
                        break
                    ex.w32(0x4499BC, 1)
                ex.mu.mem_write(A["path"], struct.pack("<30i", *([4] * 30)))
            else:
                ex.call(A["status_range"], allies)
                for _ in range(200):
                    if ex.call(A["status"]) != 0:
                        break
                    if ex.r32(A["target_count"]) > 0:
                        p = ex.r32(A["targets"], signed=False)
                        out.append(f"{(p - A['units']) // 124}:{ex.r32(A['targets'] + 0x14)}")
        except Exception as err:
            for a, d in saved:
                ex.mu.mem_write(a, d)
            from unicorn.x86_const import UC_X86_REG_EIP
            k = f"{kind} {err} at {ex.mu.reg_read(UC_X86_REG_EIP):#x}"
            self.crashes += 1
            self.crash_kind[k] = self.crash_kind.get(k, 0) + 1
            return None
        ex.w32(0x4499BC, 1)
        st = [ex.r32(A["rng_state"] + 4 * i) for i in range(3)]
        out.append(f"rng {st[0]},{st[1]},{st[2]} units")
        return " ".join(out + self._units_dump())

    def pickup(self, slot: int) -> str | None:
        # FUN_004069b0 (FT1 FUN_00415505): 유닛 DAT_0044ea10, 돈 DAT_0044a3c8, 소지품 DAT_0045ec00 (80쌍)
        ex = self.ex
        ex.w32(0x44EA10, A["units"] + 124 * slot)
        self.labels = []
        try:
            ex.call(0x4069B0)
        except Exception as err:
            k = f"pickup {err}"
            self.crash_kind[k] = self.crash_kind.get(k, 0) + 1
            self.crashes += 1
            return None
        out = [f"pickup money {ex.r32(0x44A3C8)} inv"]
        inv = struct.unpack("<160h", ex.read(0x45EC00, 320))
        for i in range(0, 160, 2):
            if inv[i] or inv[i + 1]:
                out.append(f"{inv[i]}x{inv[i + 1]}")
        return " ".join(out + ["units"] + self._units_dump())

    def _cursor_name(self, e):
        name = bytes(e.mu.mem_read(e.arg(1), 16)).split(b"\0")[0].decode("latin1")
        return {"ENEMY": 1, "FRIEND": 2, "CURSOR": 3}.get(name, 99)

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

    def _cell(self, e):
        x, y = e.arg(0), e.arg(1)
        x = x - (1 << 32) if x >= 1 << 31 else x
        y = y - (1 << 32) if y >= 1 << 31 else y
        return self.cells.get((x, y), 0)

    def load_map(self, name: str) -> mapfmt.GameMap:
        ex = self.ex
        ex.release(self.mark)
        m = mapfmt.parse(self.fs.read(f"map/{name}.map"))
        self.cells = {}
        for c in m.cells:
            self.cells[(c.x, c.y)] = ex.alloc(struct.pack("<hBBBB", c.height, c.flag_a, c.flag_b, c.terrain, len(c.pieces)))
        ex.w32(A["grid"], 0)
        ex.w32(A["effect"], 0)  # 엔진은 맵마다 BattleMap을 새로 만든다
        ex.w32(A["effect"] + 4, 0)
        ex.mu.mem_write(A["path"], struct.pack("<30i", *([4] * 30)))
        ex.mu.mem_write(A["units"], b"\0" * 124 * 50)
        ex.w32(0x4499BC, 1)  # 게임 모드 1 (필드): 나는 종족·LEVITATE 규칙
        ex.w32(0x449248, 1)  # 셀 데이터 있음 (FUN_00403590이 화면 좌표를 계산하도록), 스크롤 0
        ex.w32(0x44EA18, 0)
        ex.w32(0x44EA1C, 0)
        ox, oy = m.origin  # FUN_00403540: 칸 → 맵 픽셀 (_DAT_0044eaa8/ac), 범위 DAT_0046cbd0/d4
        ex.w32(0x44EAA8, ox)
        ex.w32(0x44EAAC, oy)
        w, hh = m.pixel_size
        ex.w32(0x46CBD0, w)
        ex.w32(0x46CBD4, hh)
        return m

    def set_unit(self, slot: int, words: list[int]):
        self.ex.mu.mem_write(A["units"] + 124 * slot, struct.pack("<62h", *words))

    def clear_units(self):
        self.ex.mu.mem_write(A["units"], b"\0" * 124 * 50)

    def build(self, slot: int, param: int) -> str | None:
        try:
            n = self.ex.call(A["build"], A["units"] + 124 * slot, param)
        except UcError as err:
            self.crashes += 1
            self.crash_kind[str(err)] = self.crash_kind.get(str(err), 0) + 1
            return None
        g = self.ex.r32(A["grid"], signed=False)
        data = self.ex.read(g, 21 * 21 * 4)
        out = [f"build {n}"]
        for dy in range(-10, 11):
            for dx in range(-10, 11):
                mv, mk = struct.unpack_from("<HH", data, ((dy + 10) * 21 + dx + 10) * 4)
                if mv or mk:
                    out.append(f"{dx},{dy},{mv},{mk}")
        return " ".join(out)

    def reset(self):
        self.ex.call(A["reset"])

    def exec(self, param: int, seed: tuple[int, int, int]) -> str | None:
        # FUN_00414cf0 (FT1 FUN_004233ba): 돌격 표시 DAT_00449270 (FUN_00402de0, DAT_00449260 = 0일 때)
        ex = self.ex
        for i, v in enumerate(seed):
            ex.w32(A["rng_state"] + 4 * i, v)
        ex.w32(0x449260, 0)
        ex.w32(A["charge"], 0)
        ex.w32(0x449228, 0)
        ex.w32(0x449220, 0)  # 연출 생략 표시 (아군·적) 없음: 연출 함수(stub)를 부른다
        ex.w32(0x449224, 0)
        from ftlib.emu import STACK
        ex.mu.mem_write(STACK, b"\0" * 0x18000)
        saved_units = ex.read(A["units"], 124 * 50)
        saved_targets = ex.read(A["targets"], 0x578)
        try:
            ex.call(A["exec"], param)
        except Exception as err:
            ex.mu.mem_write(A["units"], saved_units)
            ex.mu.mem_write(A["targets"], saved_targets)
            ex.w32(0x4499BC, 1)
            from unicorn.x86_const import UC_X86_REG_EIP
            k = f"exec {err} at {ex.mu.reg_read(UC_X86_REG_EIP):#x}"
            self.crashes += 1
            self.crash_kind[k] = self.crash_kind.get(k, 0) + 1
            return None
        ex.w32(0x4499BC, 1)  # 연출 뒤 게임 모드 2·3으로 바뀐다: 필드로 되돌림
        out = [f"exec {ex.r32(A['charge'])}"]
        for i in range(ex.r32(A["target_count"])):
            p, _, _, hit, flash, res, st = struct.unpack("<I6i", ex.read(A["targets"] + 0x1C * i, 28))
            slot = (p - A["units"]) // 124 if p else -1
            out.append(f"{slot}:{hit},{flash},{res},{st}" if slot >= 0 else "-1:0,0,0,0")
        st = [ex.r32(A["rng_state"] + 4 * i) for i in range(3)]
        out.append(f"rng {st[0]},{st[1]},{st[2]} units")
        return " ".join(out + self._units_dump())

    def _units_dump(self) -> list[str]:
        out = []
        data = self.ex.read(A["units"], 124 * 50)
        for i in range(50):
            w = struct.unpack_from("<62h", data, 124 * i)
            if w[0]:
                out.append(f"{i}:" + ",".join(map(str, w)))
        return out

    def ai(self, slot: int) -> str | None:
        # FUN_0040bbd0 (FT1 FUN_0043be28): 점수 표 DAT_0044eb48 (21×21, 20바이트), 후보 목록 DAT_00450dc0
        ex = self.ex
        out_xy = ex.alloc(b"\0" * 8)
        try:
            ex.call(A["ai"], A["units"] + 124 * slot, out_xy, out_xy + 4, count=500_000_000)
        except UcError as err:
            from unicorn.x86_const import UC_X86_REG_EIP
            k = f"ai {err} at {ex.mu.reg_read(UC_X86_REG_EIP):#x}"
            self.crashes += 1
            self.crash_kind[k] = self.crash_kind.get(k, 0) + 1
            return None
        x, y = struct.unpack("<ii", ex.read(out_xy, 8))
        out = [f"ai {x},{y}"]
        g = ex.read(A["ai_grid"], 21 * 21 * 20)
        for dx in range(-10, 11):
            for dy in range(-10, 11):
                mv, at, mg, mid, idx, mx, my = struct.unpack_from("<hhhhiii", g, ((dx + 10) * 21 + dy + 10) * 20)
                if mv or at or mg or mid or idx:
                    out.append(f"{dx},{dy}:{mv},{at},{mg},{mid},{idx},{mx},{my}")
        out.append("list")
        lst = ex.read(A["ai_list"], 800)
        for i in range(50):
            lx, ly, sc, p = struct.unpack_from("<iiiI", lst, 16 * i)
            if p == 0:
                break
            out.append(f"{(p - A['units']) // 124},{lx},{ly},{sc}")
        return " ".join(out)

    def select(self, x: int, y: int, param: int) -> str | None:
        # FUN_004129a0 (FT1 FUN_0042060c): 대상 목록 DAT_00459a00 (0x1C씩), 개수 DAT_0045a278, 효과 중심 DAT_00460f90
        ex = self.ex
        saved = [(a, ex.read(a, n)) for a, n in ((A["units"], 124 * 50), (A["targets"], 0x578),
                                                   (A["target_count"], 4), (A["effect"], 8))]
        g = ex.r32(A["grid"], signed=False)
        if g:
            saved.append((g, ex.read(g, 0x6E4)))
        try:
            n = ex.call(A["select"], x, y, param)
        except UcError:
            for a, data in saved:
                ex.mu.mem_write(a, data)
            self.crashes += 1
            self.crash_kind["select"] = self.crash_kind.get("select", 0) + 1
            return None
        unit = ex.r32(A["acting"], signed=False)
        d = struct.unpack("<h", ex.read(unit + 6, 2))[0]
        out = [f"select {n} dir {d} fx {ex.r32(A['effect'])},{ex.r32(A['effect'] + 4)}"]
        for i in range(n):
            p, ax, ay = struct.unpack("<Iii", ex.read(A["targets"] + 0x1C * i, 12))
            slot = (p - A["units"]) // 124 if p else -1
            out.append(f"{slot},{ax},{ay}")
        out.append("marks")
        g = ex.r32(A["grid"], signed=False)
        data = ex.read(g, 21 * 21 * 4)
        for dy in range(-10, 11):
            for dx in range(-10, 11):
                mv, mk = struct.unpack_from("<HH", data, ((dy + 10) * 21 + dx + 10) * 4)
                if mv or mk:
                    out.append(f"{dx},{dy},{mv},{mk}")
        return " ".join(out)

    def path(self, x: int, y: int) -> str | None:
        self.ex.mu.mem_write(A["path"], b"\0" * 120)
        try:
            self.ex.call(A["path_fn"], x, y)
        except UcError as err:
            from unicorn.x86_const import UC_X86_REG_EIP
            k = f"path {err} at {self.ex.mu.reg_read(UC_X86_REG_EIP):#x}"
            self.crashes += 1
            self.crash_kind[k] = self.crash_kind.get(k, 0) + 1
            return None
        dirs = struct.unpack("<30i", self.ex.read(A["path"], 120))
        out = []
        for d in dirs:
            if d == 4:
                break
            out.append(str(d))
        return " ".join(["path"] + out)

    def cursor(self, x: int, y: int) -> str | None:
        try:
            v = self.ex.call(A["cursor"], x, y)
        except UcError:
            return None
        kind = {-1: 0, 0: 0, 1: 1, 2: 2, 3: 3}.get(v, 99)
        return f"cursor {kind}"


def random_unit(rnd: random.Random, h: Harness, uid: int, ai: int, x: int, y: int) -> list[int]:
    races = [i for i, r in enumerate(h.races) if r["hp"] > 0]
    weapons = [i for i, it in enumerate(h.items) if it["kind"] == 0]
    weapons += [i for i, it in enumerate(h.items) if it["kind"] == 0 and it["c15"] == 3] * 4  # 활 더 자주
    others = [i for i, it in enumerate(h.items) if it["kind"] in (1, 2)]
    u = [0] * 62
    u[rules.ID] = uid
    u[rules.RACE] = rnd.choice(races)
    u[rules.LEVEL] = rnd.randint(1, 30)
    u[rules.DIR] = rnd.randint(0, 3)
    u[4], u[6] = x, y
    u[rules.STATUS] = rnd.choice([0] * 8 + [1, 2, 3, 4, 5, 7, 8, 9, 11])
    u[rules.AI] = ai
    u[rules.WEAPON] = rnd.choice(weapons)
    if others and rnd.random() < 0.4:  # 방어구·장비 (LEVITATE 등 상태 열 있는 것 포함)
        u[rules.WEAPON + rnd.randint(1, 3)] = rnd.choice(others)
    for i in range(rnd.choice([0, 0, 2, 4, 10])):
        u[rules.MAGIC0 + i] = rnd.randrange(1, len(h.magic))
    u[rules.MAX_HP] = rnd.randint(20, 300)
    u[rules.HP] = rnd.randint(0, u[rules.MAX_HP])
    u[26] = rnd.randint(0, 200)  # 마항
    if rnd.random() < 0.5:  # 레벨업 직전 경험치
        u[22] = max(0, u[rules.LEVEL] * 100 - rnd.randint(1, 40))
    if ai == 7:  # 보물 상자: 아이템(워드 14) 또는 돈(15), 가끔 숨김(FT2 상태 9)
        if rnd.random() < 0.5:
            u[14] = rnd.randrange(1, len(h.items))
        else:
            u[15] = rnd.randint(1, 500)
        u[rules.STATUS] = 9 if rnd.random() < 0.3 else 0
    u[0x34] = rnd.randint(0, 120)  # 상태이상 지속 카운터
    u[rules.MAX_MP] = rnd.randint(0, 120)
    u[rules.MP] = rnd.randint(0, u[rules.MAX_MP])
    for f in range(38, 43):  # 버프
        u[f] = rnd.choice([0, 0, rnd.randint(-6, 6)])
    u[0x2E] = rnd.choice([0, 0, 0, 1])  # 이동함
    u[0x30] = rnd.choice([0, 0, 0, 1])  # 행동함
    return u


def scenario(rnd: random.Random, h: Harness, m: mapfmt.GameMap, n: int) -> tuple[list[str], list[str]]:
    cmds, expect = [], []
    cells = [c for c in m.cells if c.flag_a == 0 and c.pieces]
    if len(cells) < 30:
        return cmds, expect
    for _ in range(n):
        h.clear_units()
        cmds.append("clear")
        spots = rnd.sample(cells, rnd.randint(4, 24))
        slots = []
        for i, c in enumerate(spots):
            slot = i if i < 6 else 10 + i
            ai = 0 if slot < 10 else rnd.choice([2, 3, 4, 5, 6, 1, 7])
            u = random_unit(rnd, h, slot + 1, ai, c.x, c.y)
            u[0x38] = slot + 100  # 스프라이트 핸들 (화살 판정의 높이용)
            h.set_unit(slot, u)
            cmds.append(f"unit {slot} " + " ".join(map(str, u)))
            slots.append(slot)
        for _ in range(3):
            slot = rnd.choice(slots)
            if rnd.random() < 0.8:
                h.reset()
                cmds.append("reset")
            r = rnd.random()
            param = 0 if r < 0.6 else rnd.randrange(1, len(h.magic)) if r < 0.85 else 1000 + rnd.randrange(len(h.items))
            res = h.build(slot, param)
            if res is None:
                h.reset()
                cmds.append("reset")
                continue
            cmds.append(f"build {slot} {param}")
            expect.append(res)
            if param == 0 and rnd.random() < 0.5:
                # 적 AI 결정 (범위 표를 쓰므로 build 0 바로 뒤). 표는 그대로 남는다
                r_ = h.ai(slot)
                if r_ is not None:
                    cmds.append(f"ai {slot}")
                    expect.append(r_)
                    cmds.append(f"build {slot} 0")
                    expect.append(h.build(slot, 0))
            # 화살 경로: 아무 두 유닛 사이, 그리고 중간 유닛 m을 지나도록 (쏘는 칸 = 2m − t)
            for k_ in range(6):
                a_, b_ = rnd.sample(slots, 2)
                wa = cmds[[i for i, c in enumerate(cmds) if c.startswith(f"unit {a_} ")][-1]].split()[2:]
                wb = cmds[[i for i, c in enumerate(cmds) if c.startswith(f"unit {b_} ")][-1]].split()[2:]
                sx_, sy_ = int(wa[4]), int(wa[6])
                if k_ >= 3:
                    sx_, sy_ = 2 * sx_ - int(wb[4]), 2 * sy_ - int(wb[6])
                    if m.cell(sx_, sy_) is None:
                        continue
                r_ = h.bow(sx_, sy_, b_)
                if r_ is not None:
                    cmds.append(f"bow {sx_} {sy_} {b_}")
                    expect.append(r_)
            # 대상 목록: 유닛 칸·이웃 칸 (무기·마법·아이템)
            for _ in range(3):
                sel = param
                if param != 0 and param < 1000 and rnd.random() < 0.3:
                    sel = rnd.randrange(1, len(h.magic))
                tgt = rnd.choice(spots[:6]) if param >= 1000 else rnd.choice(spots)
                tx, ty = tgt.x, tgt.y
                if param < 1000:
                    tx, ty = tx + rnd.choice([0, 0, 1, -1]), ty + rnd.choice([0, 0, 1, -1])
                r_ = h.select(tx, ty, sel)
                if r_ is not None:
                    cmds.append(f"select {tx} {ty} {sel}")
                    expect.append(r_)
            for _ in range(4):
                ux = rnd.choice(spots).x + rnd.randint(-8, 8)
                uy = rnd.choice(spots).y + rnd.randint(-8, 8)
                c_ = h.cursor(ux, uy)
                if c_ is not None:
                    cmds.append(f"cursor {ux} {uy}")
                    expect.append(c_)
            if param == 0:
                for _ in range(4):
                    tx = rnd.choice(spots).x + rnd.randint(-5, 5)
                    ty = rnd.choice(spots).y + rnd.randint(-5, 5)
                    p_ = h.path(tx, ty)
                    if p_ is not None:
                        cmds.append(f"path {tx} {ty}")
                        expect.append(p_)
                # 행동 실행: 곧게 2~4칸 이동한 뒤 한 칸 앞을 공격 (돌격) 또는 제자리에서 아무 대상
                reach = {(int(t.split(",")[0]), int(t.split(",")[1])) for t in res.split()[2:] if int(t.split(",")[2]) > 0}
                words = cmds[[i for i, c in enumerate(cmds) if c.startswith(f"unit {slot} ")][-1]].split()[2:]
                ux0, uy0 = int(words[4]), int(words[6])
                step = [(0, 1), (1, 0), (-1, 0), (0, -1)][rnd.randrange(4)]
                kk = rnd.choice([3, 4, 2])
                if (step[0] * kk, step[1] * kk) in reach:
                    px, py = ux0 + step[0] * kk, uy0 + step[1] * kk
                    tx, ty = px + step[0], py + step[1]
                else:
                    px, py = ux0, uy0
                    tgt = rnd.choice(spots)
                    tx, ty = tgt.x, tgt.y
                p_ = h.path(px, py)
                if p_ is None:
                    continue
                cmds.append(f"path {px} {py}")
                expect.append(p_)
                r_ = h.select(tx, ty, 0)
                if r_ is None:
                    continue
                cmds.append(f"select {tx} {ty} 0")
                expect.append(r_)
                exec_cmd(rnd, h, cmds, expect, 0)
            elif param < 1000 or rnd.random() < 0.5:
                # 마법·아이템 실행 (대상 목록은 바로 위 select의 것을 다시 만든다). 이동 없음
                last_sel = next((c for c in reversed(cmds) if c.startswith("select")), None)
                if last_sel is None:
                    continue
                sp = last_sel.split()
                words = cmds[[i for i, c in enumerate(cmds) if c.startswith(f"unit {slot} ")][-1]].split()[2:]
                p_ = h.path(int(words[4]), int(words[6]))
                if p_ is None:
                    continue
                cmds.append(f"path {words[4]} {words[6]}")
                expect.append(p_)
                r_ = h.select(int(sp[1]), int(sp[2]), int(sp[3]))
                if r_ is None:
                    continue
                cmds.append(f"select {sp[1]} {sp[2]} {sp[3]}")
                expect.append(r_)
                exec_cmd(rnd, h, cmds, expect, int(sp[3]))
        # 보물 줍기: 아군 하나를 상자 칸이나 옆 칸으로
        units_ = {}
        for c in cmds:
            if c.startswith("unit "):
                f = c.split()
                units_[int(f[1])] = list(map(int, f[2:]))
            elif c == "clear":
                units_ = {}
        chests = [k for k, w in units_.items() if w[9] == 7]
        allies_ = [k for k in units_ if k < 6]
        if chests and allies_:
            c_, a_ = rnd.choice(chests), rnd.choice(allies_)
            w = list(units_[a_])
            w[4], w[6] = units_[c_][4] + rnd.choice([0, 0, 1]), units_[c_][6]
            h.set_unit(a_, w)
            cmds.append(f"unit {a_} " + " ".join(map(str, w)))
            r_ = h.pickup(a_)
            if r_ is not None:
                cmds.append(f"pickup {a_}")
                expect.append(r_)
        for kind, allies in (("status", 0), ("status", 1), ("enemyturn", 0)):
            seed = (rnd.randint(1, 30000), rnd.randint(1, 30000), rnd.randint(1, 30000))
            r_ = h.turn_cmd(kind, seed, allies)
            if r_ is not None:
                cmds.append(f"{kind} {seed[0]} {seed[1]} {seed[2]}" + (f" {allies}" if kind == "status" else ""))
                expect.append(r_)
    return cmds, expect


def exec_cmd(rnd: random.Random, h: Harness, cmds: list[str], expect: list[str], param: int):
    seed = (rnd.randint(1, 30000), rnd.randint(1, 30000), rnd.randint(1, 30000))
    r = h.exec(param, seed)
    if r is not None:
        cmds.append(f"exec {param} {seed[0]} {seed[1]} {seed[2]}")
        expect.append(r)
        seed = (rnd.randint(1, 30000), rnd.randint(1, 30000), rnd.randint(1, 30000))
        r = h.resolve(seed)
        if r is not None:
            cmds.append(f"resolve {seed[0]} {seed[1]} {seed[2]}")
            expect.append(r)
        # 실행이 유닛을 옮기고 바꿨다: 엔진·원본 모두 그대로 이어 간다


def run_engine(lines: list[str]) -> list[str]:
    with tempfile.TemporaryDirectory() as td:
        f = Path(td) / "in.txt"
        f.write_text("\n".join(lines) + "\n", encoding="ascii")
        r = subprocess.run([str(FTTOOL), "battle-batch", str(REPO / "private" / "ft2"), str(f)], capture_output=True, check=True)
    return r.stdout.decode("ascii").splitlines()


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("-n", type=int, default=10, help="맵당 배치 수")
    ap.add_argument("--maps", type=int, default=0, help="맵 수 (0 = 전부)")
    ap.add_argument("--ctx", action="store_true", help="첫 불일치의 유닛 배치를 보인다")
    args = ap.parse_args()
    h = Harness()
    rnd = random.Random(3)
    names = sorted({p.stem.upper() for p in (REPO / "private" / "ft2" / "Map").iterdir() if p.suffix.lower() == ".map"})
    if args.maps:
        names = names[: args.maps]
    lines, expect = [], []
    for name in names:
        try:
            m = h.load_map(name)
        except Exception:
            continue
        lines.append(f"map {name}")
        c, e = scenario(rnd, h, m, args.n)
        lines += c
        expect += e
    # FT2 커서는 이동 칸도 아군 대상과 같은 "FRIEND" (같은 문자열 주소): 엔진 Move(3)를 2로
    got = [("cursor 2" if g == "cursor 3" else g) for g in run_engine(lines)]
    # 결과마다 명령 위치 (결과를 내는 명령: build·cursor·path)
    at = [i for i, l in enumerate(lines) if l.split()[0] in ("build", "cursor", "path", "select", "ai", "exec", "bow", "resolve", "status", "enemyturn", "pickup")]
    bad = [i for i in range(len(expect)) if i >= len(got) or got[i] != expect[i]]
    if h.crashes:
        print(f"원본이 죽는 경우 {h.crashes}건은 비교에서 뺌 {h.crash_kind}")
    kinds: dict[str, int] = {}
    for e in expect:
        kinds[e.split()[0]] = kinds.get(e.split()[0], 0) + 1
    print(f"맵 {len(names)}개, 비교 {len(expect)}건 {kinds}, 불일치 {len(bad)}건")
    if bad and args.ctx:
        k = at[bad[0]]
        s = max(j for j in range(k + 1) if lines[j] == "clear" or lines[j].startswith("map"))
        for l in lines[s : k + 1]:
            w = l.split()
            if w[0] == "unit":
                v = list(map(int, w[2:]))
                print(f"  unit {w[1]} id {v[0]} race {v[1]} lv {v[2]} at ({v[4]},{v[6]}) st {v[8]} ai {v[9]} weapon {v[10]} moved {v[0x2E]} acted {v[0x30]}")
            elif w[0] != "unit":
                print("  " + l)
    for i in bad[:8]:
        e_, g_ = expect[i].split(), (got[i] if i < len(got) else "").split()
        if e_ and g_ and e_[0] == g_[0] and e_[0] in ("build", "ai"):
            print(f" {lines[at[i]]}: 원본 {e_[1]} 엔진 {g_[1]}, 원본만 {[t for t in e_[2:] if t not in set(g_[2:])][:12]}, "
                  f"엔진만 {[t for t in g_[2:] if t not in set(e_[2:])][:12]}")
        else:
            print(" 명령", lines[at[i]])
            print(" 원본", expect[i][:300])
            print(" 엔진", (got[i] if i < len(got) else "")[:300])
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
