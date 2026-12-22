"""APD 애니메이션 스크립트 컴파일러 — 원본 FT1 코드를 그대로 옮긴 참조 구현.

원본 함수 (FT1 Ft.exe):
    FUN_004463bf  APD 하나의 애니메이션을 역순으로 컴파일
    FUN_0044655f  스크립트 한 개 컴파일
    FUN_00446b1f  명령 앞의 H/V 뒤집기 접두어
    FUN_00446a72  숫자 읽기 (16비트로 잘림)
    FUN_0044727b  P: 프레임 추가 (범위 채우기, 표시점)
    FUN_004474fc  M: 이동량
    FUN_00446c25  단계 마무리 (프레임 상속·반복 채우기·속도 계산)
    FUN_00447fc0  (n), (#n) 매개변수
    FUN_0044756c  @이름: 다른 애니메이션 복사
    FUN_00447c69  결과를 전역 표(애니메이션·단계·프레임)에 저장

docs/formats/APD.md, 검증: tools/verify_apdanim.py (원본 기계어 에뮬레이션과 비교).
"""

from __future__ import annotations

import struct
from dataclasses import dataclass, field

MAX_STEPS = 0x100  # 작업 버퍼 0x91000 / 0x910
MAX_FRAMES_PER_STEP = 256
FRAME_TABLE_MAX = 10000
STEP_TABLE_MAX = 0x640
DEFAULT_DURATION = 200


def f32(v: float) -> float:
    return struct.unpack("<f", struct.pack("<f", v))[0]


def i16(v: int) -> int:
    v &= 0xFFFF
    return v - 0x10000 if v >= 0x8000 else v


@dataclass
class Frame:
    duration: int = 0  # ms
    pose: int = 0
    param: int = 0  # (n) 매개변수, 없으면 -1
    pflag: int = 0  # (#n)이면 1, 없으면 0xFF
    flip: int = 0  # 비트0 좌우, 비트1 상하
    marker: int = 0  # A~D = 1~4

    def copy(self) -> "Frame":
        return Frame(self.duration, self.pose, self.param, self.pflag, self.flip, self.marker)


@dataclass
class Step:
    first: int = 0  # 프레임 표 시작
    count: int = 0
    vx: float = 0.0  # px/ms (float32)
    vy: float = 0.0
    dx: int = 0
    dy: int = 0
    no_move: int = 0  # dx == dy == 0


@dataclass
class Anim:
    first: int = 0  # 단계 표 시작
    count: int = 0
    name_id: int = 0


class CompileError(Exception):
    pass


class _Work:
    """작업 버퍼의 단계 하나 (원본 0x910바이트, 0으로 초기화)."""

    __slots__ = ("n", "count", "frames", "dx", "dy", "vx", "vy")

    def __init__(self):
        self.n = 0
        self.count = 0
        self.frames = [Frame() for _ in range(MAX_FRAMES_PER_STEP)]
        self.dx = 0
        self.dy = 0
        self.vx = 0.0
        self.vy = 0.0


@dataclass
class Tables:
    """원본 전역 표 (DAT_00455778 애니메이션, DAT_00455774 단계, DAT_00455770 프레임)."""

    anims: dict = field(default_factory=dict)  # 슬롯 → Anim
    steps: list = field(default_factory=list)
    frames: list = field(default_factory=list)
    names: list = field(default_factory=list)  # 이름 표 (대소문자 무시)

    def name_id(self, name: str, register: bool) -> int:
        up = name.upper()
        for i, n in enumerate(self.names):
            if n.upper() == up:
                return i
        if register and len(self.names) < 0x400:
            self.names.append(name)
            return len(self.names) - 1
        return -1

    def alloc_frames(self, n: int) -> int:
        start = len(self.frames)
        if start + n >= FRAME_TABLE_MAX:
            raise CompileError("프레임 표 부족")
        self.frames.extend(Frame() for _ in range(n))
        return start

    def alloc_steps(self, n: int) -> int:
        start = len(self.steps)
        if start + n >= STEP_TABLE_MAX:
            raise CompileError("단계 표 부족")
        self.steps.extend(Step() for _ in range(n))
        return start


def _flip_prefix(text: bytes, p: int, c: int, k: int) -> int:
    """FUN_00446b1f: text[p-1], text[p-2]의 H/V를 비트 (2k, 2k+1)에 반영."""
    sh = 2 * k
    b1 = text[p - 1] if p - 1 >= 0 else 0
    if b1 == ord("H"):
        c |= 1 << sh
    elif b1 == ord("V"):
        c |= 2 << sh
    else:
        return c & ~(3 << sh) & 0xFF
    b2 = text[p - 2] if p - 2 >= 0 else 0
    if b2 == ord("H"):
        c |= 1 << sh
    elif b2 == ord("V"):
        c |= 2 << sh
    return c & 0xFF


def _number(text: bytes, p: int) -> tuple[int, int, int]:
    """FUN_00446a72: (값, 읽은 자릿수 또는 -1, 새 위치)."""
    if not (0x30 <= text[p] <= 0x39):
        return 0, -1, p
    v = 0
    n = 0
    while 0x30 <= text[p] <= 0x39:
        v = i16(text[p] - 0x30 + v * 10)
        p += 1
        n += 1
    return v, n, p


def _add_pose(w: _Work, pose: int, flags: int, flip: int, dur: int, pval: int, pflag: int):
    """FUN_0044727b."""
    marker = (flags // 2) & 0xFF
    for c in range(1, 5):
        if (flags >> c) & 1:
            marker = c
            break
    i = w.count
    if flags & 1 == 0:
        w.frames[i] = Frame(dur, pose, pval, pflag, flip, marker)
        i += 1
    elif i > 0 and w.frames[i - 1].pose != pose:
        prev = w.frames[i - 1].pose
        step = 1 if prev < pose else -1
        for v in range(prev + step, pose + step, step):
            w.frames[i] = Frame(dur, v, -1, 0xFF, flip, 0)
            i += 1
        last = w.frames[i - 1]
        last.param, last.pflag, last.marker = pval, pflag, marker
    w.count = i


def _move(w: _Work, v: int, flags: int, flip: int, second: bool):
    """FUN_004474fc."""
    if flags & 1:
        v = -v
    if not second:
        if flip & 1:
            v = -v
        w.dx = i16(v)
    else:
        if flip & 2:
            v = -v
        w.dy = i16(v)


def _finalize(work: list, si: int, final: bool) -> bool:
    """FUN_00446c25."""
    w = work[si]
    if w.count == 0:
        if final or si < 1:
            return False
        prev = work[si - 1]
        if w.n == 0:
            w.n = prev.n
            w.count = prev.count
        for i in range(w.n):
            w.frames[i] = prev.frames[i].copy()
    if w.count < w.n:
        src = 0
        for i in range(w.count, w.n):
            w.frames[i] = w.frames[src].copy()
            src += 1
            if w.count <= src:
                src = 0
    if w.n == 0:
        w.n = w.count
    total = sum(w.frames[i].duration for i in range(w.n))
    if total == 0:
        w.vx = w.vy = 0.0
    else:
        w.vx = f32(f32(float(w.dx)) / f32(float(total)))
        w.vy = f32(f32(float(w.dy)) / f32(float(total)))
    return True


def _paren(text: bytes, p: int) -> tuple[int, int, int]:
    """FUN_00447fc0: (값, 플래그, 새 위치). p는 '(' 다음."""
    start = p
    buf = bytearray()
    while text[p] != ord(")") and text[p] != 0:
        buf.append(text[p])
        p += 1
    if text[p] == 0:
        return -1, 0xFF, start
    if not buf:
        return -1, 0xFF, p
    p += 1
    sharp = buf[0] == ord("#")
    body = bytes(buf[1:] if sharp else buf) + b"\0"
    v, n, _ = _number(body, 0)
    if n != -1:
        return v, int(sharp), p
    return -1, 0xFF, p


def _at_copy(tables: Tables, work: list, si: int, slot: int, last: int, text: bytes, p: int, c: int):
    """FUN_0044756c. 반환: (성공, 새 단계 인덱스, 새 위치)."""
    name = bytearray()
    while text[p] not in (0, ord(","), ord(" ")) and len(name) < 0x20:
        name.append(text[p])
        p += 1
    if not name:
        return False, si, p
    nid = tables.name_id(name.decode("latin1"), register=False)
    if nid == -1:
        return False, si, p
    k = slot
    while True:
        k += 1
        if k > last:
            return False, si, p
        a = tables.anims.get(k)
        if a is not None and a.name_id == nid:
            break
    fm = (c >> 4) & 3
    a = tables.anims[k]
    for s in range(a.first, a.first + a.count):
        st = tables.steps[s]
        w = work[si]
        for j in range(st.count):
            src = tables.frames[st.first + j]
            w.frames[j] = Frame(src.duration, src.pose, src.param, src.pflag, src.flip ^ fm, src.marker)
        w.count = st.count
        w.n = w.count
        w.dx = -st.dx if fm & 1 else st.dx
        w.dy = -st.dy if fm & 2 else st.dy
        w.vx = -st.vx if fm & 1 else st.vx
        w.vy = -st.vy if fm & 2 else st.vy
        si += 1
    return (a.first + a.count) != 0, si, p


def compile_script(tables: Tables, slot: int, last: int, name_id: int, text: bytes) -> bool:
    """FUN_0044655f. text는 NUL로 끝나는 스크립트."""
    anim = tables.anims.setdefault(slot, Anim())
    anim.name_id = name_id
    text = bytes(text) + b"\0\0"
    work = [_Work() for _ in range(MAX_STEPS)]
    pval, pflag = -1, 0xFF
    speed = DEFAULT_DURATION
    si = 0
    c = 0  # 뒤집기 비트 (0-1: 숫자 앞, 2-3: P/M 앞, 4-5: @ 앞)
    toggle = False
    mode = 0
    flags = 0
    ok = True
    done = False
    p = 0
    while not done and ok:
        ch = text[p]
        if ch == 0:
            done = True
            p += 1
            if _finalize(work, si, True):
                si += 1
            ok = True
        elif ch == 0x0A:
            p += 1
        elif ch == 0x0D:
            p += 2
        elif ch in (0x20, 0x2C):
            c &= 0x0C
            p += 1
        elif ch == 0x28:  # (
            pval, pflag, p = _paren(text, p + 1)
        elif ch == 0x2D:  # -
            flags |= 1
            p += 1
        elif ch == 0x40:  # @
            c = _flip_prefix(text, p, c, 2)
            ok, si, p = _at_copy(tables, work, si, slot, last, text, p + 1, c)
        elif ch in (0x41, 0x42, 0x43, 0x44):  # A~D
            flags = (flags & 0xE1) | (2 << (ch - 0x41))
            p += 1
        elif ch in (0x48, 0x56):  # H, V
            p += 1
        elif ch == 0x4D:  # M
            c = _flip_prefix(text, p, c, 1)
            mode, toggle = 2, False
            p += 1
        elif ch == 0x4E:  # N
            mode = 3
            p += 1
        elif ch == 0x50:  # P
            c = _flip_prefix(text, p, c, 1)
            mode = 1
            p += 1
        elif ch == 0x53:  # S
            mode = 4
            p += 1
        else:
            c = _flip_prefix(text, p, c, 0)
            v, n, p = _number(text, p)
            if n == -1:
                ok = False
            else:
                flip = ((c >> 2) & 3) ^ ((c >> 4) & 3) ^ (c & 3)
                if mode == 1:
                    _add_pose(work[si], v, flags, flip, speed, pval, pflag)
                    flags = 0
                elif mode == 2:
                    _move(work[si], v, flags, flip, toggle)
                    flags = 0
                    toggle = not toggle
                    if not toggle:
                        ok = _finalize(work, si, False)
                        si += 1
                elif mode == 3:
                    work[si].n = v
                elif mode == 4:
                    speed = v
                else:
                    mode = 0
                pval, pflag = -1, 0xFF
    if not ok:
        return False
    # FUN_00447c69
    anim.first = tables.alloc_steps(si)
    anim.count = si
    for k in range(si):
        w = work[k]
        st = tables.steps[anim.first + k]
        st.dx, st.dy, st.vx, st.vy = w.dx, w.dy, w.vx, w.vy
        st.no_move = 1 if (w.dx == 0 and w.dy == 0) else 0
        st.first = tables.alloc_frames(w.n)
        st.count = w.n
        for j in range(w.n):
            tables.frames[st.first + j] = w.frames[j].copy()
    return True


def compile_apd(tables: Tables, first_slot: int, anims: list) -> bool:
    """FUN_004463bf. anims: [(이름, 스크립트 bytes)] (APD의 Anim 표 순서)."""
    last = first_slot + len(anims) - 1
    for k in range(len(anims) - 1, -1, -1):
        name, script = anims[k]
        script = script.split(b"\0", 1)[0]
        nid = tables.name_id(name, register=True)
        if not compile_script(tables, first_slot + k, last, nid, script):
            return False
    return True


# ---------------------------------------------------------------- 재생기

FLAG_PLAY = 0x01
FLAG_LOOP = 0x02
FLAG_FLIP_X = 0x10
FLAG_FLIP_Y = 0x20
FLAG_KEEP_MOVE = 0x40
FLAG_STATIC = 0x80  # 재생하지 않고 첫 프레임 표시


@dataclass
class Player:
    """스프라이트 하나의 애니메이션 재생 상태 (원본 스프라이트 레코드 0x60바이트의 해당 필드).

    원본 함수: 시작 FUN_0040c9f1, 갱신 FUN_0040daab, 다음 프레임 FUN_0040dd0c, 다음 단계 FUN_0040ddd3
    """

    anim: int = 0  # +0x4e
    step: int = 0  # +0x50 (단계 표 절대 인덱스)
    frame: int = 0  # +0x52 (프레임 표 절대 인덱스)
    counter: int = 0  # +0x54
    acc_x: int = 0  # +0x2a 누적 이동
    acc_y: int = 0  # +0x2c
    off_x: int = 0  # +0x32 (외부에서 주는 보정, 시작 시 0)
    off_y: int = 0  # +0x34
    disp_x: int = 0  # +0x36 표시 오프셋 (누적 + 보간)
    disp_y: int = 0  # +0x38
    t0: int = 0  # +0x10 현재 프레임 시작 시각
    elapsed: int = 0  # +0x14 단계 안 경과 (원본 방식)
    flags: int = 0  # +0x57
    mode: int = 2  # +0x58 (4 = 정지 1프레임 애니메이션)
    pose: int = 0  # +0x4c
    flip: int = 0  # +0x59 프레임 자체 뒤집기
    visible: int = 1  # +0x5a
    active: int = 0  # +0x5b

    def start(self, t: Tables, anim: int, flags: int):
        a = t.anims[anim]
        self.step = a.first
        self.frame = t.steps[self.step].first
        self.anim = anim
        self.counter = 0
        self.acc_x = self.acc_y = 0
        self.off_x = self.off_y = 0
        self.disp_x = self.disp_y = 0
        self.elapsed = 0
        self.t0 = 0
        self.mode = 2
        fr = t.frames[self.frame]
        self.pose, self.flip = fr.pose, fr.flip
        self.flags = (flags & 0xFE) if flags & FLAG_STATIC else flags
        self.active = 1 if flags & 1 else 0
        self.visible = 1
        st = t.steps[a.first]
        if a.count == 1 and st.count == 1 and st.dx == 0 and st.dy == 0:
            self.mode = 4
            self.active = 0

    def update(self, t: Tables, now: int, timing: bool = True) -> bool:
        """FUN_0040daab. 화면 갱신마다 호출. 바뀌었으면 True."""
        if not self.flags & FLAG_PLAY:
            return False
        if self.t0 == 0:
            self.t0 = now
            self.active = 1
            return True
        if now < (t.frames[self.frame].duration + self.t0) & 0xFFFFFFFF and timing:
            return False
        if not self._advance(t):
            return False
        self.t0 = now
        st = t.steps[self.step]
        mx = int(st.vx * self.elapsed)  # __ftol: 0 방향 절사
        my = int(st.vy * self.elapsed)
        self.disp_x = i16(self.acc_x - mx if self.flags & FLAG_FLIP_X else mx + self.acc_x)
        self.disp_y = i16(self.acc_y - my if self.flags & FLAG_FLIP_Y else my + self.acc_y)
        return True

    def _advance(self, t: Tables) -> bool:
        st = t.steps[self.step]
        self.frame += 1
        if self.frame < st.first + st.count:
            # 원본은 새 프레임의 표시 시간을 더한다
            self.elapsed += t.frames[self.frame].duration
        elif not self._next_step(t, st):
            return False
        fr = t.frames[self.frame]
        self.pose, self.flip = fr.pose, fr.flip
        self.counter += 1
        return True

    def _next_step(self, t: Tables, old: Step) -> bool:
        a = t.anims[self.anim]
        self.step += 1
        if self.step >= a.first + a.count:
            if not self.flags & FLAG_KEEP_MOVE:
                self.acc_x = self.acc_y = 0
            if not self.flags & FLAG_LOOP:
                self.t0 = 0
                self.flags &= 0xFE
                self.active = 0
                return False
            self.counter = 0
            self.elapsed = 0
            self.disp_x = self.disp_y = 0
            self.step = a.first
        if old.no_move != 1:
            self.acc_x = i16(self.acc_x - old.dx if self.flags & FLAG_FLIP_X else self.acc_x + old.dx)
            self.acc_y = i16(self.acc_y - old.dy if self.flags & FLAG_FLIP_Y else self.acc_y + old.dy)
        self.elapsed = 0
        self.frame = t.steps[self.step].first
        return True

    def draw_flip(self) -> int:
        """그릴 때의 뒤집기 (FUN_0040e00b): 프레임 뒤집기 XOR 스프라이트 반전."""
        f = self.flip
        if self.mode != 1:
            if self.flags & FLAG_FLIP_X:
                f ^= 1
            if self.flags & FLAG_FLIP_Y:
                f ^= 2
        return f
