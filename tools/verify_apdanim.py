"""APD 애니메이션 컴파일러 참조 구현(ftlib/apdanim.py)을 원본 기계어와 비교한다.

원본 FT1 FUN_004463bf(APD 하나의 애니메이션 전체 컴파일)를 unicorn으로 실행해
전역 표(애니메이션·단계·프레임)를 Python 결과와 바이트 단위로 비교한다.

사용법:
    python tools/verify_apdanim.py [ft1|ft2] [--limit N]

APD는 두 게임 것을 모두 검사할 수 있다 (컴파일러는 FT1 exe의 것을 쓴다. FT2도 같은 코드로 추정).
"""

from __future__ import annotations

import argparse
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import pefile  # noqa: E402

from ftlib import apd as apdmod  # noqa: E402
from ftlib import apdanim  # noqa: E402
from ftlib.emu import Exe  # noqa: E402

REPO = Path(__file__).resolve().parent.parent

A = {
    "compile_apd": 0x4463BF,
    "anims_ptr": 0x455778, "steps_ptr": 0x455774, "frames_ptr": 0x455770, "apdrec_ptr": 0x45577C,
    "frames_used": 0x455794, "steps_used": 0x455798, "name_count": 0x4557A8, "name_table": 0x46A520,
    "log": 0x407210,
    "sprites_ptr": 0x455780, "timing": 0x452804, "anim_start": 0x40C9F1, "anim_update": 0x40DAAB,
}
TABLE_BASE = 0x60000000
FAKE_API = 0x50000000


class Harness:
    def __init__(self):
        exe_path = REPO / "private" / "ft1" / "Ft.exe"
        self.ex = Exe(str(exe_path))
        mu = self.ex.mu
        mu.mem_map(TABLE_BASE, 0x200000)
        mu.mem_map(FAKE_API, 0x1000)
        self.anims = TABLE_BASE
        self.steps = TABLE_BASE + 0x10000
        self.frames = TABLE_BASE + 0x20000
        self.apdrec = TABLE_BASE + 0x40000
        for k, v in (("anims_ptr", self.anims), ("steps_ptr", self.steps), ("frames_ptr", self.frames),
                     ("apdrec_ptr", self.apdrec)):
            self.ex.w32(A[k], v)
        self.ex.stub(A["log"], 0)
        # Windows API: IAT를 가짜 주소로 바꿔 stub
        pe = pefile.PE(str(exe_path))
        self.allocs: list[int] = []
        self.now = 0
        apis = {b"LocalAlloc": self._local_alloc, b"LocalFree": self._local_free, b"wsprintfA": lambda ex: 0,
                b"timeGetTime": lambda ex: self.now}
        k = 0
        for entry in pe.DIRECTORY_ENTRY_IMPORT:
            for imp in entry.imports:
                if imp.name in apis:
                    fake = FAKE_API + 16 * k
                    k += 1
                    self.ex.w32(imp.address, fake)
                    self.ex.stub(fake, apis[imp.name])
        self.sprites = TABLE_BASE + 0x50000
        self.ex.w32(A["sprites_ptr"], self.sprites)
        self.ex.w32(A["timing"], 1)
        self.base_mark = self.ex.mark()

    def _local_alloc(self, ex: Exe) -> int:
        size = ex.arg(1)
        addr = ex.alloc(b"\0" * size)
        self.allocs.append(addr)
        return addr

    def _local_free(self, ex: Exe) -> int:
        addr = ex.arg(0)
        if self.allocs and self.allocs[-1] == addr:
            self.allocs.pop()
            ex.release(addr)  # LIFO 해제
        return 0

    def reset(self):
        ex = self.ex
        ex.release(self.base_mark)
        self.allocs.clear()
        ex.mu.mem_write(TABLE_BASE, b"\0" * 0x50000)
        ex.mu.mem_write(A["name_table"], b"\0" * (0x400 * 0x20))
        ex.mu.mem_write(A["frames_used"], b"\0\0")
        ex.mu.mem_write(A["steps_used"], b"\0\0")
        ex.mu.mem_write(A["name_count"], b"\0\0")

    def run(self, anim_table: bytes, text: bytes, count: int) -> tuple[int, apdanim.Tables]:
        ex = self.ex
        self.reset()
        # APD 레코드 0: +8 첫 애니메이션 슬롯 0, +10 개수
        ex.mu.mem_write(self.apdrec + 8, struct.pack("<hh", 0, count))
        p_tab = ex.alloc(anim_table)
        p_txt = ex.alloc(text + b"\0" * 4)
        ret = ex.call(A["compile_apd"], 0, p_tab, p_txt)
        # 결과 읽기
        t = apdanim.Tables()
        n_steps = struct.unpack("<h", ex.read(A["steps_used"], 2))[0]
        n_frames = struct.unpack("<h", ex.read(A["frames_used"], 2))[0]
        for s in range(count):
            first, cnt, _, _, nid = struct.unpack("<5h", ex.read(self.anims + 10 * s, 10))
            t.anims[s] = apdanim.Anim(first, cnt, nid)
        for s in range(n_steps):
            first, cnt, vx, vy, dx, dy, nomove = struct.unpack("<hhffhhB", ex.read(self.steps + 0x14 * s, 17))
            t.steps.append(apdanim.Step(first, cnt, vx, vy, dx, dy, nomove))
        for f in range(n_frames):
            dur, pose, param, pflag, flip, marker = struct.unpack("<hhhBBB", ex.read(self.frames + 10 * f, 9))
            t.frames.append(apdanim.Frame(dur, pose, param, pflag, flip, marker))
        return ret, t


def python_compile(a: apdmod.Apd) -> tuple[bool, apdanim.Tables]:
    t = apdanim.Tables()
    anims = [(an.name, an.script.encode("cp949", "replace")) for an in a.anims]
    ok = apdanim.compile_apd(t, 0, anims)
    return ok, t


def raw_anim_table(data: bytes, a: apdmod.Apd) -> tuple[bytes, bytes]:
    """APD 파일에서 Anim 표(36바이트 × na)와 텍스트 영역을 그대로 잘라낸다."""
    nb, nf, np_ = len(a.bmp_names), len(a.frames), len(a.poses)
    o = apdmod.HEADER.size + apdmod.BMP_NAME_SIZE * nb + apdmod.FRAME.size * nf + a.pose_size * np_
    na = len(a.anims)
    return data[o : o + 36 * na], data[o + 36 * na :]


def compare(ret: int, te: apdanim.Tables, ok: bool, tp: apdanim.Tables, count: int) -> str | None:
    if bool(ret) != ok:
        return f"성공 여부 다름: 원본 {ret}, 참조 {ok}"
    if not ok:
        return None
    for s in range(count):
        ae, ap = te.anims[s], tp.anims.get(s)
        if ap is None or (ae.first, ae.count, ae.name_id) != (ap.first, ap.count, ap.name_id):
            return f"anim {s}: 원본 {ae} 참조 {ap}"
    if len(te.steps) != len(tp.steps):
        return f"단계 수: 원본 {len(te.steps)} 참조 {len(tp.steps)}"
    for i, (se, sp) in enumerate(zip(te.steps, tp.steps)):
        if (se.first, se.count, se.dx, se.dy, se.no_move) != (sp.first, sp.count, sp.dx, sp.dy, sp.no_move) or \
                struct.pack("<ff", se.vx, se.vy) != struct.pack("<ff", sp.vx, sp.vy):
            return f"step {i}: 원본 {se} 참조 {sp}"
    if len(te.frames) != len(tp.frames):
        return f"프레임 수: 원본 {len(te.frames)} 참조 {len(tp.frames)}"
    for i, (fe, fp) in enumerate(zip(te.frames, tp.frames)):
        if fe != fp:
            return f"frame {i}: 원본 {fe} 참조 {fp}"
    return None


def check_game(h: Harness, game: str, limit: int | None = None) -> tuple[int, list]:
    files = sorted(p for p in (REPO / "private" / game / "Sprite").iterdir() if p.suffix.lower() == ".apd")
    if limit:
        files = files[:limit]
    bad = []
    for f in files:
        data = f.read_bytes()
        a = apdmod.parse(data)
        if not a.anims:
            continue
        tab, text = raw_anim_table(data, a)
        ret, te = h.run(tab, text, len(a.anims))
        ok, tp = python_compile(a)
        err = compare(ret, te, ok, tp, len(a.anims))
        if err:
            bad.append((f.name, err))
    return len(files), bad


SPRITE_FIELDS = [  # (이름, 오프셋, 형식)
    ("step", 0x50, "h"), ("frame", 0x52, "h"), ("counter", 0x54, "h"), ("acc_x", 0x2A, "h"),
    ("acc_y", 0x2C, "h"), ("disp_x", 0x36, "h"), ("disp_y", 0x38, "h"), ("t0", 0x10, "I"),
    ("elapsed", 0x14, "i"), ("flags", 0x57, "B"), ("mode", 0x58, "B"), ("pose", 0x4C, "h"),
    ("flip", 0x59, "B"), ("active", 0x5B, "B"),
]
FLAG_CASES = [0x03, 0x01, 0x13, 0x23, 0x43, 0x33, 0x81, 0x02]


def check_player(h: Harness, game: str, limit: int | None = None, updates: int = 120) -> tuple[int, list]:
    """원본 재생 함수(시작·갱신)를 같은 시각 열로 실행해 참조 Player와 매 갱신 비교."""
    import random

    files = sorted(p for p in (REPO / "private" / game / "Sprite").iterdir() if p.suffix.lower() == ".apd")
    if limit:
        files = files[:limit]
    rnd = random.Random(7)
    bad, cases = [], 0
    rec = h.sprites  # 스프라이트 0번 레코드 (핸들 1)
    for f in files:
        data = f.read_bytes()
        a = apdmod.parse(data)
        if not a.anims:
            continue
        tab, text = raw_anim_table(data, a)
        ret, te = h.run(tab, text, len(a.anims))
        if not ret:
            continue
        for ai in range(len(a.anims)):
            flags = FLAG_CASES[(ai + len(f.name)) % len(FLAG_CASES)]
            cases += 1
            h.ex.mu.mem_write(rec, b"\0" * 0x60)  # +0x4a APD 레코드 0
            h.ex.call(A["anim_start"], 1, ai, flags)
            pl = apdanim.Player()
            pl.start(te, ai, flags)
            now = 1000
            for k in range(updates):
                now += rnd.choice([16, 17, 33, 50, 100, 250])
                h.now = now
                r_e = h.ex.call(A["anim_update"], 0)
                r_p = pl.update(te, now)
                got = {n: struct.unpack("<" + fmt, h.ex.read(rec + off, struct.calcsize(fmt)))[0]
                       for n, off, fmt in SPRITE_FIELDS}
                exp = {n: getattr(pl, n) for n, _, _ in SPRITE_FIELDS}
                exp["t0"] &= 0xFFFFFFFF
                if bool(r_e) != r_p or got != exp:
                    diff = {n: (got[n], exp[n]) for n in got if got[n] != exp[n]}
                    bad.append((f.name, a.anims[ai].name, hex(flags), k, bool(r_e), r_p, diff))
                    break
    return cases, bad


def main(argv=None) -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("games", nargs="*", default=["ft1", "ft2"])
    ap.add_argument("--limit", type=int)
    args = ap.parse_args(argv)
    h = Harness()
    total_bad = 0
    for g in args.games:
        n, bad = check_game(h, g, args.limit)
        print(f"{g}: compile - APD {n}, mismatches {len(bad)}")
        for b in bad[:10]:
            print("   ", b)
        total_bad += len(bad)
        n, bad = check_player(h, g, args.limit)
        print(f"{g}: player - animations {n}, mismatches {len(bad)}")
        for b in bad[:10]:
            print("   ", b)
        total_bad += len(bad)
    return 1 if total_bad else 0


if __name__ == "__main__":
    sys.exit(main())
