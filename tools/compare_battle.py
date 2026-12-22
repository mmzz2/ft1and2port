"""FT1 전투 맵 계산(engine/game/battle.cpp)을 원본 기계어(unicorn)와 직접 비교한다.

실제 맵(ft1/Map)에 무작위 유닛을 놓고 다음을 원본 함수와 fttool battle-batch로 똑같이 실행한다.
  FUN_00421305(유닛, param)  범위 표 (21×21: 남은 이동력, 대상 표시)와 대상 수
  FUN_00420110(x, y)         중심에서 칸까지의 경로 (DAT_00462128)
  FUN_00420497(x, y)         커서 종류
  FUN_00420464()             표 버리기 (버리지 않으면 다음 build는 이동 범위를 퍼뜨리지 않는다)

원본 쪽 stub: FUN_00410320(칸 조회: 맵 파일의 셀 머리 6바이트), LocalAlloc/LocalFree, FUN_0040bc1e(커서 이름).
FUN_00411569(칸 → 화면 좌표)와 나머지는 원본 그대로 실행한다.

    python tools/compare_battle.py [-n 맵당 시행] [--maps N]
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
from unicorn.x86_const import UC_X86_REG_EDX, UC_X86_REG_ESP  # noqa: E402

from ftlib import mapfmt, rules, tables  # noqa: E402
from ftlib.emu import RET, Exe  # noqa: E402
from ftlib.resfs import GameFS  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
from ftlib.buildpaths import FTTOOL  # noqa: E402

A = {
    "races": 0x455270, "items": 0x455274, "magic": 0x455278, "magic_count": 0x472524,
    "units": 0x472530,
    "grid": 0x453EB8, "path": 0x462128,
    "origin": 0x460960, "map_size": 0x473EE8,
    "select": 0x42060C, "targets": 0x461940, "acting": 0x4621CC, "effect": 0x460B18,
    "ai": 0x43BE28, "ai_grid": 0x462998, "ai_list": 0x464C10,
    "exec": 0x4233BA, "rng_state": 0x4523A0,
    "exec_stubs": [0x42A1B9, 0x419EAE, 0x440479, 0x43E288, 0x44038D, 0x415484, 0x40CE7D, 0x407210, 0x43E8F3],
    "bow": 0x427491, "resolve": 0x4223CA,
    "enemy": 0x43B8E0, "status_range": 0x4271BA, "status": 0x427224,
    "ai_stubs": [0x4114B8, 0x4103E3, 0x417500, 0x443D94, 0x4096EE],
    "resolve_stubs": [0x40C6E2, 0x40B2DC, 0x44A6C9, 0x4400D8, 0x43E288, 0x40CF2D, 0x40D6DE, 0x417C78, 0x43692B,
                      0x4231EF, 0x44AFAC, 0x44B0F5, 0x408C41, 0x436B82, 0x440479, 0x436610, 0x43FF58, 0x40DF84,
                      0x436674],
    "build": 0x421305, "path_fn": 0x420110, "cursor": 0x420497, "reset": 0x420464,
    "cell": 0x410320, "cursor_name": 0x40BC1E,
    "iat_localalloc": 0x4754AC, "iat_localfree": 0x47549C,
}
CURSOR = {0x453EF8: 1, 0x453F00: 2, 0x453F08: 3}  # ENEMY, FRIEND(아군 대상), FRIEND(이동)


class Harness:
    def __init__(self):
        fs = GameFS(REPO / "private" / "ft1")
        self.fs = fs
        race, item, magic = fs.read("data/race.dat"), fs.read("data/item.dat"), fs.read("data/magic.dat")
        self.races = [r.values for r in tables.parse_races(race)]
        self.items = [r.values for r in tables.parse_items(item)]
        self.magic = [r.values for r in tables.parse_magic(magic, "ft1")]
        ex = self.ex = Exe(str(REPO / "private" / "ft1" / "Ft.exe"))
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
        ex.stub(A["cursor_name"], lambda e: CURSOR.get(e.arg(1), 99))
        for a in A["exec_stubs"]:
            ex.stub(a, 0)
        for a in A["resolve_stubs"] + A["ai_stubs"]:
            ex.stub(a, 0)
        ex.stub(0x40BAB8, 0)  # 숫자 애니메이션 진행 중 아님
        ex.stub(0x40D451, 0)  # 사라지기 진행 중 아님
        ex.stub(0x40D9E5, 0)
        ex.stub(0x4080FF, lambda e: self.text_buf)
        ex.stub(0x436AFA, 1)
        ex.stub(0x42F0A0, self._event)
        ws = RET + 0x240
        ex.w32(0x47567C, ws)  # wsprintfA (cdecl, 가변 인자): "%02d" 하나만 쓰는 라벨 형식
        ex.stub(ws, self._wsprintf)
        sr = RET + 0x230
        ex.w32(0x475678, sr)  # SetRect (stdcall 5)
        ex.stub(sr, self.stdcall(5, lambda e: 1))
        self.text_buf = ex.alloc(b"x\0" + b"\0" * 14)
        self.labels: list[str] = []
        ex.stub(0x40C3AC, self._sprite_size)  # 스프라이트 지금 프레임 크기 (폭 eax, 높이 edx)
        # FUN_0043baae의 초기화하지 않은 최소 거리 [ebp−0x24]: 실제 실행의 스택 값은 보통 큰 양수(주소)라
        # 엔진은 INT_MAX로 둔다. 비교도 같은 값으로
        from unicorn import UC_HOOK_CODE
        from unicorn.x86_const import UC_X86_REG_EBP

        def _init_min(mu, addr, size, user):
            ebp = mu.reg_read(UC_X86_REG_EBP)
            mu.mem_write(ebp - 0x24, struct.pack("<i", 0x7FFFFFFF))

        ex.mu.hook_add(UC_HOOK_CODE, _init_min, begin=0x43BAB7, end=0x43BAB7)
        ex.w32(0x455298, 0)  # 돈
        ex.mu.mem_write(0x468368, b"\0" * 324)  # 소지품
        ex.w32(0x452888, 0)
        ex.w32(0x452884, 0)
        self.mark = ex.mark()
        self.crashes = 0
        self.crash_kind: dict[str, int] = {}
        self.cells: dict[tuple[int, int], int] = {}

    def _wsprintf(self, e):
        fmt = bytes(e.mu.mem_read(e.arg(1), 32)).split(b"\0")[0].decode("latin1")
        v = e.arg(2)
        out = fmt.replace("%02d", f"{v:02d}").replace("%d", str(v)).encode("latin1") + b"\0"
        e.mu.mem_write(e.arg(0), out)
        return len(out) - 1

    def _event(self, e):
        name = bytes(e.mu.mem_read(e.arg(1), 16)).split(b"\0")[0].decode("latin1")
        self.labels.append(name)
        return 0

    def resolve(self, seed: tuple[int, int, int]) -> str | None:
        ex = self.ex
        for i, v in enumerate(seed):
            ex.w32(A["rng_state"] + 4 * i, v)
        ex.mu.mem_write(0x461EC8, b"\0" * 600)  # 숫자 스프라이트 없음
        ex.w32(0x4621C4, 2)  # 숫자 표시 단계는 건너뜀
        self.labels = []
        t = 100000
        saved_units = ex.read(A["units"], 124 * 50)
        try:
            for _ in range(20000):
                if ex.call(A["resolve"], t) == 0:
                    break
                t += 5000
            else:
                raise RuntimeError("끝나지 않음")
        except Exception:
            ex.mu.mem_write(A["units"], saved_units)
            for i, v in enumerate(seed):
                ex.w32(A["rng_state"] + 4 * i, v)
            self.crashes += 1
            self.crash_kind["resolve"] = self.crash_kind.get("resolve", 0) + 1
            return None
        out = ["resolve"] + self.labels
        st = [ex.r32(A["rng_state"] + 4 * i) for i in range(3)]
        out.append(f"rng {st[0]},{st[1]},{st[2]} units")
        data = ex.read(A["units"], 124 * 50)
        for i in range(50):
            w = struct.unpack_from("<62h", data, 124 * i)
            if w[0]:
                out.append(f"{i}:" + ",".join(map(str, w)))
        return " ".join(out)

    def _units_dump(self) -> list[str]:
        out = []
        data = self.ex.read(A["units"], 124 * 50)
        for i in range(50):
            w = struct.unpack_from("<62h", data, 124 * i)
            if w[0]:
                out.append(f"{i}:" + ",".join(map(str, w)))
        return out

    def pickup(self, slot: int) -> str | None:
        ex = self.ex
        ex.w32(0x460688, A["units"] + 124 * slot)
        try:
            ex.call(0x415505)
        except Exception:
            return None
        out = [f"pickup money {ex.r32(0x455298)} inv"]
        inv = struct.unpack("<160h", ex.read(0x468368, 320))
        for i in range(0, 160, 2):
            if inv[i] or inv[i + 1]:
                out.append(f"{inv[i]}x{inv[i + 1]}")
        out.append("units")
        return " ".join(out + self._units_dump())

    def turn_cmd(self, kind: str, seed: tuple[int, int, int], allies: int = 0) -> str | None:
        ex = self.ex
        from ftlib.emu import STACK
        for i, v in enumerate(seed):
            ex.w32(A["rng_state"] + 4 * i, v)
        saved = [(a, ex.read(a, n)) for a, n in ((A["units"], 124 * 50), (A["targets"], 0x578), (0x4621B8, 4),
                                                 (0x4621CC, 4), (A["effect"], 8), (A["path"], 120),
                                                 (A["grid"], 4), (0x461EB8, 8), (0x4621A8, 8))]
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
                # 마지막 AI 경로가 DAT_00462128에 남는다. 엔진 도구는 따로 두지 않으므로 둘 다 비움
                ex.mu.mem_write(A["path"], struct.pack("<30i", *([4] * 30)))
            else:
                ex.call(A["status_range"], allies)
                for _ in range(200):
                    if ex.call(A["status"]) != 0:
                        break
                    if ex.r32(0x4621B8) > 0:
                        p = ex.r32(A["targets"], signed=False)
                        out.append(f"{(p - A['units']) // 124}:{ex.r32(A['targets'] + 0x14)}")
        except Exception:
            for a, d in saved:
                ex.mu.mem_write(a, d)
            for i, v in enumerate(seed):
                ex.w32(A["rng_state"] + 4 * i, v)
            self.crashes += 1
            self.crash_kind[kind] = self.crash_kind.get(kind, 0) + 1
            return None
        st = [ex.r32(A["rng_state"] + 4 * i) for i in range(3)]
        out.append(f"rng {st[0]},{st[1]},{st[2]} units")
        return " ".join(out + self._units_dump())

    @staticmethod
    def _sprite_size(e):
        hnd = e.arg(0) & 0xFFFF
        h = (hnd * 37) % 50 + 20 if hnd else 0
        e.mu.reg_write(UC_X86_REG_EDX, h)
        return 32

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
        ox, oy = m.origin
        ex.w32(A["origin"], ox)
        ex.w32(A["origin"] + 4, oy)
        w, h = m.pixel_size
        ex.w32(A["map_size"], w)
        ex.w32(A["map_size"] + 4, h)
        ex.w32(A["grid"], 0)
        ex.w32(0x452840, 1)  # 셀 데이터 있음 (FUN_004115d0이 화면 좌표를 계산하도록)
        ex.w32(0x4543E0, 0)  # 마지막 공격 애니메이션의 공격자 (애니메이션은 stub이라 없음)
        ex.mu.mem_write(A["path"], struct.pack("<30i", *([4] * 30)))  # 경로 없음 (엔진도 맵마다 비움)
        ex.w32(A["effect"], 0)  # 엔진은 맵마다 BattleMap을 새로 만든다
        ex.w32(A["effect"] + 4, 0)
        ex.mu.mem_write(A["units"], b"\0" * 124 * 50)
        self.map_mark = ex.mark()
        return m

    def set_unit(self, slot: int, words: list[int]):
        self.ex.mu.mem_write(A["units"] + 124 * slot, struct.pack("<62h", *words))

    def clear_units(self):
        self.ex.mu.mem_write(A["units"], b"\0" * 124 * 50)

    def build(self, slot: int, param: int) -> str:
        n = self.ex.call(A["build"], A["units"] + 124 * slot, param)
        g = self.ex.r32(A["grid"], signed=False)
        data = self.ex.read(g, 21 * 21 * 4)
        out = [f"build {n}"]
        for dy in range(-10, 11):
            for dx in range(-10, 11):
                mv, mk = struct.unpack_from("<HH", data, ((dy + 10) * 21 + dx + 10) * 4)
                if mv or mk:
                    out.append(f"{dx},{dy},{mv},{mk}")
        return " ".join(out)

    def select(self, x: int, y: int, param: int) -> str:
        ex = self.ex
        saved = [(a, ex.read(a, n)) for a, n in ((A["units"], 124 * 50), (A["targets"], 0x578), (0x4621B8, 4),
                                                   (0x4621A8, 8), (A["effect"], 8))]
        g = ex.r32(A["grid"], signed=False)
        if g:
            saved.append((g, ex.read(g, 0x6E4)))
        try:
            n = ex.call(A["select"], x, y, param)
        except UcError:
            # 원본이 맵 밖 칸(없는 셀)을 읽어 죽는 경우 (직선·휘두르기 무기를 맵 가장자리로).
            # 메모리를 되돌리고 이 명령은 엔진에도 보내지 않는다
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

    def ai(self, slot: int) -> str:
        ex = self.ex
        out_xy = ex.alloc(b"\0" * 8)
        ex.call(A["ai"], A["units"] + 124 * slot, out_xy, out_xy + 4, count=500_000_000)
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

    def exec(self, param: int, seed: tuple[int, int, int]) -> str:
        ex = self.ex
        for i, v in enumerate(seed):
            ex.w32(A["rng_state"] + 4 * i, v)
        ex.w32(0x45285C, 0)  # FUN_00410be9: 돌격이면 DAT_00452870 = 1
        ex.w32(0x452870, 0)
        from ftlib.emu import STACK
        ex.mu.mem_write(STACK, b"\0" * 0x18000)  # 스택에 남은 값 (화살 경로가 읽음)을 0으로
        saved_units = ex.read(A["units"], 124 * 50)
        saved_targets = ex.read(A["targets"], 0x578)
        try:
            ex.call(A["exec"], param)
        except Exception:
            # 원본이 죽는 경우 (0으로 나눔 등): 메모리를 되돌리고 이 명령은 엔진에도 보내지 않는다
            ex.mu.mem_write(A["units"], saved_units)
            ex.mu.mem_write(A["targets"], saved_targets)
            for i, v in enumerate(seed):
                ex.w32(A["rng_state"] + 4 * i, v)
            self.crashes += 1
            self.crash_kind[f"exec{'0' if param == 0 else ('m' if param < 1000 else 'i')}"] = \
                self.crash_kind.get(f"exec{'0' if param == 0 else ('m' if param < 1000 else 'i')}", 0) + 1
            return None
        out = [f"exec {ex.r32(0x452870)}"]
        for i in range(ex.r32(0x4621B8)):
            p, _, _, hit, flash, res, st = struct.unpack("<I6i", ex.read(A["targets"] + 0x1C * i, 28))
            slot = (p - A["units"]) // 124 if p else -1
            if slot >= 0:
                out.append(f"{slot}:{hit},{flash},{res},{st}")
            else:
                out.append(f"-1:0,0,0,0")
        st = [ex.r32(A["rng_state"] + 4 * i) for i in range(3)]
        out.append(f"rng {st[0]},{st[1]},{st[2]} units")
        data = ex.read(A["units"], 124 * 50)
        for i in range(50):
            w = struct.unpack_from("<62h", data, 124 * i)
            if w[0]:
                out.append(f"{i}:" + ",".join(map(str, w)))
        return " ".join(out)

    def bow(self, sx: int, sy: int, tgt: int) -> str:
        ex = self.ex
        from ftlib.emu import STACK
        ex.mu.mem_write(STACK, b"\0" * 0x18000)
        ent = [A["units"] + 124 * tgt, 0, 0, 0, 0, 0, 0]
        try:
            r = ex.call(A["bow"], sx, sy, *ent)
        except Exception:
            return None
        r &= 0xFFFFFFFF
        slot = (r - A["units"]) // 124 if r else -1
        return f"bow {slot}"

    def reset(self):
        self.ex.call(A["reset"])

    def path(self, x: int, y: int) -> str:
        self.ex.mu.mem_write(A["path"], b"\0" * 120)
        self.ex.call(A["path_fn"], x, y)
        dirs = struct.unpack("<30i", self.ex.read(A["path"], 120))
        out = []
        for d in dirs:
            if d == 4:
                break
            out.append(str(d))
        return " ".join(["path"] + out)

    def cursor(self, x: int, y: int) -> str:
        v = self.ex.call(A["cursor"], x, y)
        kind = {-1: 0, 1: 1, 2: 2, 3: 3}.get(v, 99)
        return f"cursor {kind}"


def random_unit(rnd: random.Random, h: Harness, uid: int, ai: int, x: int, y: int) -> list[int]:
    races = [i for i, r in enumerate(h.races) if r["hp"] > 0]
    weapons = [i for i, it in enumerate(h.items) if it["kind"] == 0]
    weapons += [i for i, it in enumerate(h.items) if it["kind"] == 0 and it["c15"] == 3] * 4  # 활 더 자주
    u = [0] * 62
    u[rules.ID] = uid
    u[rules.RACE] = rnd.choice(races)
    u[rules.LEVEL] = rnd.randint(1, 30)
    u[rules.DIR] = rnd.randint(0, 3)
    u[4], u[6] = x, y
    u[rules.STATUS] = rnd.choice([0] * 8 + [1, 2, 3, 4, 5, 7, 8])
    u[rules.AI] = ai
    u[rules.WEAPON] = rnd.choice(weapons)
    for i in range(rnd.choice([0, 0, 2, 4, 10])):
        u[rules.MAGIC0 + i] = rnd.randrange(1, len(h.magic))
    u[rules.MAX_HP] = rnd.randint(20, 300)
    u[rules.HP] = rnd.randint(0, u[rules.MAX_HP])
    u[rules.MP] = rnd.randint(0, 80)
    u[26] = rnd.randint(0, 200)  # 마항
    if rnd.random() < 0.5:  # 레벨업 직전 경험치 (레벨 × 100이 다음 문턱)
        u[22] = max(0, u[rules.LEVEL] * 100 - rnd.randint(1, 40))
    if ai == 7:  # 보물 상자: 아이템(워드 14) 또는 돈(15), 가끔 숨김(상태 10)
        if rnd.random() < 0.5:
            u[14] = rnd.randrange(1, len(h.items))
        else:
            u[15] = rnd.randint(1, 500)
        if rnd.random() < 0.3:
            u[rules.STATUS] = 10
    u[0x34] = rnd.randint(0, 100)  # 상태이상 지속 카운터
    u[rules.MAX_MP] = rnd.randint(0, 120)
    u[rules.MP] = rnd.randint(0, u[rules.MAX_MP])
    for f in range(38, 43):  # 버프
        u[f] = rnd.choice([0, 0, rnd.randint(-6, 6)])
    u[0x2E] = rnd.choice([0, 0, 0, 1])  # 이동함
    u[0x30] = rnd.choice([0, 0, 0, 1])  # 행동함
    return u


def scenario(rnd: random.Random, h: Harness, m: mapfmt.GameMap, n: int) -> tuple[list[str], list[str]]:
    """명령 목록과 원본 결과."""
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
            if r < 0.6:
                param = 0
            elif r < 0.85:
                param = rnd.randrange(1, len(h.magic))
            else:
                param = 1000 + rnd.randrange(len(h.items))
            cmds.append(f"build {slot} {param}")
            expect.append(h.build(slot, param))
            cur_build = expect[-1]
            if param == 0 and rnd.random() < 0.5:
                # 적 AI 결정 (범위 표를 쓰므로 build 0 바로 뒤). 표는 그대로 남는다
                cmds.append(f"ai {slot}")
                expect.append(h.ai(slot))
                cmds.append(f"build {slot} 0")
                expect.append(h.build(slot, 0))
            # 경로·커서: 범위 안 칸 위주로
            ux, uy = None, None
            for _ in range(4):
                dx, dy = rnd.randint(-8, 8), rnd.randint(-8, 8)
                ux = rnd.choice(spots).x + dx
                uy = rnd.choice(spots).y + dy
                cmds.append(f"cursor {ux} {uy}")
                expect.append(h.cursor(ux, uy))
            # 화살 경로: 아무 두 유닛 사이 (중간 유닛·땅에 맞기)
            for _ in range(4):
                a_, b_ = rnd.sample(slots, 2)
                wa = cmds[[i for i, c in enumerate(cmds) if c.startswith(f"unit {a_} ")][-1]].split()[2:]
                r = h.bow(int(wa[4]), int(wa[6]), b_)
                if r is not None:
                    cmds.append(f"bow {wa[4]} {wa[6]} {b_}")
                    expect.append(r)
            # 중간 유닛 m을 지나도록: 쏘는 칸 = 2m − t (m이 정확히 가운데)
            for _ in range(4):
                m_, t_ = rnd.sample(slots, 2)
                wm = cmds[[i for i, c in enumerate(cmds) if c.startswith(f"unit {m_} ")][-1]].split()[2:]
                wt = cmds[[i for i, c in enumerate(cmds) if c.startswith(f"unit {t_} ")][-1]].split()[2:]
                sx_, sy_ = 2 * int(wm[4]) - int(wt[4]), 2 * int(wm[6]) - int(wt[6])
                if m.cell(sx_, sy_) is None:
                    continue
                r = h.bow(sx_, sy_, t_)
                if r is not None:
                    cmds.append(f"bow {sx_} {sy_} {t_}")
                    expect.append(r)
            # 대상 목록: 유닛이 있는 칸·표시 칸·아무 칸 (무기·마법·아이템). 유닛 방향이 바뀌므로 명령에도 반영된다
            for _ in range(3):
                sel = 0 if param == 0 else param
                if param != 0 and param < 1000 and rnd.random() < 0.3:
                    sel = rnd.randrange(1, len(h.magic))
                tgt = rnd.choice(spots)
                if param >= 1000:
                    tgt = rnd.choice(spots[:6])
                tx, ty = tgt.x + rnd.choice([0, 0, 1, -1]), tgt.y + rnd.choice([0, 0, 1, -1])
                if param >= 1000:
                    tx, ty = tgt.x, tgt.y
                r = h.select(tx, ty, sel)
                if r is not None:
                    cmds.append(f"select {tx} {ty} {sel}")
                    expect.append(r)
            if param == 0:
                base = cur_build.split()[2:]
                reach = [tuple(map(int, t.split(","))) for t in base]
                reach = [t for t in reach if t[2] > 0]
                for t in rnd.sample(reach, min(4, len(reach))):
                    sx, sy = t[0], t[1]
                    # 중심 = 유닛 칸 (build 직전 유닛)
                    words = cmds[[i for i, c in enumerate(cmds) if c.startswith(f"unit {slot} ")][-1]].split()[2:]
                    px, py = int(words[4]) + sx, int(words[6]) + sy
                    cmds.append(f"path {px} {py}")
                    expect.append(h.path(px, py))
                # 행동 실행: 곧게 3~4칸 이동한 뒤 한 칸 앞을 공격 (돌격) 또는 아무 대상
                words = cmds[[i for i, c in enumerate(cmds) if c.startswith(f"unit {slot} ")][-1]].split()[2:]
                ux0, uy0 = int(words[4]), int(words[6])
                reach_set = {(t[0], t[1]) for t in reach}
                d = rnd.randrange(4)
                step = [(0, 1), (1, 0), (-1, 0), (0, -1)][d]
                kk = rnd.choice([3, 4, 2])
                if (step[0] * kk, step[1] * kk) in reach_set:
                    px, py = ux0 + step[0] * kk, uy0 + step[1] * kk
                    cmds.append(f"path {px} {py}")
                    expect.append(h.path(px, py))
                    tx, ty = px + step[0], py + step[1]
                else:
                    tgt = rnd.choice(spots)
                    tx, ty = tgt.x, tgt.y
                r = h.select(tx, ty, 0)
                if r is not None:
                    cmds.append(f"select {tx} {ty} 0")
                    expect.append(r)
                seed = (rnd.randint(1, 30000), rnd.randint(1, 30000), rnd.randint(1, 30000))
                r = h.exec(0, seed)
                if r is not None:
                    cmds.append(f"exec 0 {seed[0]} {seed[1]} {seed[2]}")
                    expect.append(r)
                    seed = (rnd.randint(1, 30000), rnd.randint(1, 30000), rnd.randint(1, 30000))
                    r = h.resolve(seed)
                    if r is not None:
                        cmds.append(f"resolve {seed[0]} {seed[1]} {seed[2]}")
                        expect.append(r)
            elif param < 1000 or rnd.random() < 0.5:
                # 마법·아이템 실행 (대상 목록은 바로 위 select의 것)
                last_sel = next((c for c in reversed(cmds) if c.startswith("select")), None)
                if last_sel is not None:
                    sp = last_sel.split()
                    r = h.select(int(sp[1]), int(sp[2]), int(sp[3]))
                    if r is not None:
                        cmds.append(f"select {sp[1]} {sp[2]} {sp[3]}")
                        expect.append(r)
                    seed = (rnd.randint(1, 30000), rnd.randint(1, 30000), rnd.randint(1, 30000))
                    r = h.exec(int(sp[3]), seed)
                    if r is not None:
                        cmds.append(f"exec {sp[3]} {seed[0]} {seed[1]} {seed[2]}")
                        expect.append(r)
                        seed = (rnd.randint(1, 30000), rnd.randint(1, 30000), rnd.randint(1, 30000))
                        r = h.resolve(seed)
                        if r is not None:
                            cmds.append(f"resolve {seed[0]} {seed[1]} {seed[2]}")
                            expect.append(r)
        turn_cmds(rnd, h, cmds, expect)
    return cmds, expect


def turn_cmds(rnd: random.Random, h: Harness, cmds: list[str], expect: list[str]):
    """상태이상 턴 (적·아군), 적 턴 전체."""
    units = {}
    for c in cmds:
        if c.startswith("unit "):
            f = c.split()
            units[int(f[1])] = list(map(int, f[2:]))
        elif c == "clear":
            units = {}
    chests = [k for k, w in units.items() if w[9] == 7]
    allies_ = [k for k in units if k < 6]
    if chests and allies_:
        c = rnd.choice(chests)
        a = rnd.choice(allies_)
        w = list(units[a])
        cw = units[c]
        w[4], w[6] = cw[4] + rnd.choice([0, 0, 1]), cw[6]
        h.set_unit(a, w)
        cmds.append(f"unit {a} " + " ".join(map(str, w)))
        r = h.pickup(a)
        if r is not None:
            cmds.append(f"pickup {a}")
            expect.append(r)
    for kind, allies in (("status", 0), ("status", 1), ("enemyturn", 0)):
        seed = (rnd.randint(1, 30000), rnd.randint(1, 30000), rnd.randint(1, 30000))
        r = h.turn_cmd(kind, seed, allies)
        if r is not None:
            cmds.append(f"{kind} {seed[0]} {seed[1]} {seed[2]}" + (f" {allies}" if kind == "status" else ""))
            expect.append(r)


def run_engine(lines: list[str]) -> list[str]:
    with tempfile.TemporaryDirectory() as td:
        f = Path(td) / "in.txt"
        f.write_text("\n".join(lines) + "\n", encoding="ascii")
        r = subprocess.run([str(FTTOOL), "battle-batch", str(REPO / "private" / "ft1"), str(f)], capture_output=True, check=True)
    return r.stdout.decode("ascii").splitlines()


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("-n", type=int, default=10, help="맵당 배치 수")
    ap.add_argument("--maps", type=int, default=0, help="맵 수 (0 = 전부)")
    args = ap.parse_args()
    h = Harness()
    rnd = random.Random(3)
    names = sorted({p.stem.upper() for p in (REPO / "private" / "ft1" / "Map").iterdir() if p.suffix.lower() == ".map"})
    if args.maps:
        names = names[: args.maps]
    lines, expect = [], []
    for name in names:
        m = h.load_map(name)
        lines.append(f"map {name}")
        c, e = scenario(rnd, h, m, args.n)
        lines += c
        expect += e
    got = run_engine(lines)
    crash = sum(1 for e in expect if e == "CRASH") + h.crashes
    bad = [i for i in range(len(expect)) if expect[i] != "CRASH" and (i >= len(got) or got[i] != expect[i])]
    if crash:
        print(f"원본이 죽는 경우 {crash}건은 비교에서 뺌 {h.crash_kind}")
    kinds: dict[str, int] = {}
    for e in expect:
        kinds[e.split()[0]] = kinds.get(e.split()[0], 0) + 1
    print(f"맵 {len(names)}개, 비교 {len(expect)}건 {kinds}, 불일치 {len(bad)}건")
    expect_ok = [e for e in expect if e != "CRASH"]
    builds = [e.split()[2:] for e in expect if e.startswith("build")]
    moves = [sum(1 for t in b if int(t.split(",")[2]) > 0) for b in builds]
    marks = [sum(1 for t in b if int(t.split(",")[3]) > 0) for b in builds]
    paths = [len(e.split()) - 1 for e in expect if e.startswith("path")]
    curs = {}
    for e in expect:
        if e.startswith("cursor"):
            curs[e] = curs.get(e, 0) + 1
    print(f"  이동 가능 칸 평균 {sum(moves) / max(len(moves), 1):.1f} (최대 {max(moves, default=0)}),"
          f" 표시 칸 있는 표 {sum(1 for m in marks if m)}/{len(marks)}, 경로 길이 최대 {max(paths, default=0)},"
          f" 커서 {curs}")
    ais = [e for e in expect if e.startswith("ai ")]
    with_att = sum(1 for e in ais if any(int(t.split(":")[1].split(",")[1]) > 0 for t in e.split(" list")[0].split()[2:]))
    with_mag = sum(1 for e in ais if any(int(t.split(":")[1].split(",")[3]) > 0 for t in e.split(" list")[0].split()[2:]))
    moved = sum(1 for e in ais if e.split()[1] != "-")
    print(f"  AI 결정 {len(ais)}건: 공격 점수 있는 것 {with_att}, 마법 고른 칸 있는 것 {with_mag}")
    ex_ = [e for e in expect if e.startswith("exec ")]
    charge = sum(1 for e in ex_ if e.split()[1] == "1")
    effect = sum(1 for e in ex_ if any(t.split(":")[0] != "-1" and t.split(":")[1].split(",")[2] != "0"
                                       for t in e.split(" rng")[0].split()[2:]))
    print(f"  행동 실행 {len(ex_)}건: 돌격 {charge}, 결과값 있는 것 {effect}")
    res = [e for e in expect if e.startswith("resolve")]
    lab = sum(1 for e in res if len(e.split(" rng")[0].split()) > 1)
    lvl = 0
    for i, e in enumerate(expect):
        if e.startswith("resolve") and i > 0 and expect[i - 1].startswith("exec"):
            before = {t.split(":")[0]: t.split(":")[1].split(",") for t in expect[i - 1].split(" units ")[1].split()}
            after = {t.split(":")[0]: t.split(":")[1].split(",") for t in e.split(" units ")[1].split()} if " units " in e else {}
            lvl += sum(1 for k in after if k in before and after[k][2] != before[k][2])
    print(f"  행동 뒤 처리 {len(res)}건: 이벤트 라벨 있는 것 {lab}, 레벨업 {lvl}")
    st = [e for e in expect if e.startswith("status")]
    print(f"  상태이상 턴 {len(st)}건: 결과 있는 것 {sum(1 for e in st if not e.split()[1].startswith('rng'))}")
    pk = [e for e in expect if e.startswith("pickup")]
    money = sum(1 for i in range(1, len(pk)) if pk[i].split()[2] != pk[i - 1].split()[2])
    print(f"  보물 줍기 {len(pk)}건: 돈이 바뀐 것 {money}")
    et = [e for e in expect if e.startswith("enemyturn")]
    print(f"  적 턴 {len(et)}건")
    bows = [e for e in expect if e.startswith("bow ")]
    print(f"  화살 {len(bows)}건: 맞는 유닛 없음 {sum(1 for e in bows if e == 'bow -1')}")
    for i in bad[:8]:
        print(" 원본", expect[i][:300])
        print(" 엔진", (got[i] if i < len(got) else None or "")[:300])
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
