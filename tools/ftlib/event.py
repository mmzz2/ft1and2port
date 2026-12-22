"""EVENT 스크립트 (`data\\event%02d.dat`) 파서와 디스어셈블러.

형식 명세: docs/formats/EVENT.md, 인터프리터 분석: docs/re/EVENT_VM.md

시그니처 출처:
    FT1 주 명령·특수(op 00) 하위 명령: exe 인터프리터(FUN_0042f3a4, FUN_00432cce)에서 확인
    FT2 주 명령: exe 인터프리터(FUN_0043d1f0)에서 확인
    FT2 특수 하위 명령: exe(FUN_0043f1c0)에서 확인. EVENT98(쓰이지 않는 옛 파일)의 0x63은 최종 exe에 없어
    인자 없음으로 읽히고, 원본은 그 자리에서 이벤트를 끝낸다

인자 형식:
    i  가변 정수: 바이트 b가 0x80이면 뒤의 i32, 아니면 b를 부호 있는 8비트로 읽음 (FUN_0043180b)
    U  유닛 참조: i를 읽어 유닛 ID로 검색. 원본은 유닛을 못 찾으면 나머지 인자를 읽지 않는다.
       ID 0인 유닛은 존재하지 않으므로, 값이 0이면 이 명령의 나머지 인자를 생략한다.
    s  NUL로 끝나는 CP949 문자열
    I  i 하나를 읽고, 0이 아니면 s 하나를 더 읽음 (얼굴 표시: 번호 + 표정 글자)
    V  s 하나(변수 이름 a~z) + 다음 바이트가 a~z면 s(다른 변수), 아니면 i (FT1 op 29)
    L  0 이하 값이 나올 때까지 i 목록 (상점 아이템)
    C  하위 명령 1바이트 + 하위 시그니처 (SPECIAL_SIGS)

원본 인터프리터는 명령 시작 위치가 0xFF가 아니면 그 자리에서 이벤트를 끝낸다.
파서는 그런 위치를 STOP 명령으로 표시하고, 목록 출력을 위해 다음 0xFF부터 계속 읽는다.
"""

from __future__ import annotations

import struct
from dataclasses import dataclass, field

OP_MARK = 0xFF

_FT1_OPS = {
    0x00: "C", 0x01: "i", 0x02: "i", 0x03: "i", 0x04: "I", 0x05: "I", 0x06: "s", 0x07: "Us",
    0x08: "Usi", 0x09: "", 0x0A: "i", 0x0B: "i", 0x0C: "ii", 0x0D: "U", 0x0E: "i", 0x0F: "ii",
    0x10: "s", 0x11: "U", 0x12: "iiiii", 0x13: "siii", 0x14: "iii", 0x15: "U", 0x16: "ii",
    0x17: "ii", 0x18: "i", 0x19: "Uss", 0x1A: "U", 0x1B: "", 0x1C: "Uii", 0x1D: "", 0x1E: "",
    0x1F: "Ui", 0x20: "s", 0x21: "U", 0x22: "", 0x23: "", 0x24: "", 0x25: "UU", 0x26: "Uii",
    0x27: "is", 0x28: "is", 0x29: "V", 0x2A: "si", 0x2B: "si", 0x2C: "si", 0x2D: "", 0x2E: "s",
    0x2F: "", 0x30: "", 0x31: "L", 0x32: "si", 0x33: "", 0x34: "i", 0x35: "", 0xFF: "",
}

_FT2_OPS = {
    **_FT1_OPS,
    0x29: "ii", 0x2A: "ii", 0x2B: "ii", 0x2C: "ii",  # FT2는 변수를 번호로 지정
    0x36: "", 0x37: "ii", 0x38: "ii", 0x39: "ii", 0x3A: "ii", 0x3B: "si", 0x3C: "is",
    0x3D: "s", 0x3E: "s", 0x3F: "U",
}

OP_SIGS = {"ft1": _FT1_OPS, "ft2": _FT2_OPS}

SPECIAL_SIGS = {
    # FT1: FUN_00432cce에서 확인. 표에 없는 하위 명령은 인자 없음 (원본 default 동작)
    "ft1": {
        0x02: "U", 0x03: "Ui", 0x05: "Ui", 0x09: "i", 0x0D: "U", 0x0F: "U", 0x10: "U", 0x11: "U",
        0x12: "U", 0x13: "U", 0x18: "U", 0x1A: "ii", 0x1C: "i", 0x1F: "U", 0x20: "U", 0x21: "U",
        0x22: "i", 0x27: "i", 0x28: "i", 0x29: "i", 0x2A: "i", 0x2D: "i", 0x2E: "i", 0x30: "i",
        0x31: "i", 0x33: "s", 0x34: "i", 0x36: "i",
    },
    # FT2: FUN_0043f1c0(backup/Ft.exe)에서 확인. 표에 없는 하위 명령은 인자 없음 (원본 default)
    "ft2": {
        0x02: "Ui", 0x03: "Ui", 0x04: "ii", 0x05: "U", 0x06: "i", 0x07: "i", 0x08: "s", 0x09: "ii",
        0x0A: "i", 0x0B: "U", 0x0D: "Ui", 0x0E: "Ui", 0x0F: "Ui", 0x10: "U", 0x11: "U", 0x12: "i",
        0x16: "i", 0x17: "i", 0x18: "i", 0x19: "i", 0x1A: "Us", 0x1C: "i", 0x1D: "ii", 0x1E: "i",
        0x1F: "U", 0x21: "Ui", 0x22: "i", 0x24: "U", 0x25: "Ui", 0x26: "i", 0x2B: "U", 0x2C: "i",
        0x2D: "i", 0x2E: "U", 0x2F: "U", 0x30: "U", 0x31: "i", 0x33: "i", 0x34: "i",
    },
}
SPECIAL_DEFAULT_EMPTY = {"ft1": True, "ft2": True}
COND_SIGS = SPECIAL_SIGS  # 이전 이름 호환

# 명령 이름 (FT1 인터프리터 코드에서 확인한 동작). 자세한 설명은 docs/re/EVENT_VM.md
OP_NAMES = {
    0x00: "special", 0x01: "wait_ms", 0x02: "fade_in", 0x03: "fade_out", 0x04: "face_top",
    0x05: "face_bottom", 0x06: "text", 0x07: "unit_sprite_copy", 0x08: "unit_anim",
    0x09: "wait_fade", 0x0A: "load_map", 0x0B: "load_units", 0x0C: "camera_to",
    0x0D: "camera_unit", 0x0E: "bgm", 0x0F: "bgm_fade", 0x10: "sound", 0x11: "wait_unit",
    0x12: "camera_scroll", 0x13: "object_apd", 0x14: "object", 0x15: "remove_unit",
    0x16: "give_item", 0x17: "take_item", 0x18: "wait_click", 0x19: "unit_walk",
    0x1A: "unit_ref", 0x1B: "wait_bgm", 0x1C: "unit_pos", 0x1D: "battle_start",
    0x1E: "clear_enemies", 0x1F: "unit_dir", 0x20: "goto", 0x21: "unit_sprite",
    0x22: "wait_scroll", 0x23: "reset_scene", 0x24: "end_battle", 0x25: "unit_face_unit",
    0x26: "sprite_offset", 0x27: "jump_eq", 0x28: "jump_lt", 0x29: "var_set",
    0x2A: "var_add", 0x2B: "var_sub", 0x2C: "var_cmp", 0x2D: "var_clear", 0x2E: "call",
    0x2F: "return", 0x30: "to_map", 0x31: "shop", 0x32: "picture", 0x33: "picture_close",
    0x34: "world_map", 0x35: "battle_resume", 0xFF: "end",
    0x3C: "chain_event", 0x3D: "set_string", 0x3E: "message",
}


class EventError(ValueError):
    pass


class _SkipRest(Exception):
    """유닛 참조가 0이라 원본이 나머지 인자를 읽지 않는 경우."""


@dataclass
class Instr:
    offset: int
    op: int
    args: list = field(default_factory=list)
    sub: int | None = None  # op 0x00의 하위 오프코드
    raw: bytes | None = None  # 시그니처를 모르거나 동기화가 어긋나 원시 바이트로 남긴 경우

    @property
    def name(self) -> str:
        if self.op == -2:
            return "STOP"
        return OP_NAMES.get(self.op, f"op{self.op:02X}")


@dataclass
class Script:
    labels: list[tuple[str, int]]
    code_start: int
    instrs: list[Instr]

    @property
    def raw_count(self) -> int:
        """시그니처를 모르는 명령 수 (STOP 제외)."""
        return sum(1 for i in self.instrs if i.raw is not None and i.op != STOP_OP)

    @property
    def stop_count(self) -> int:
        """원본이 이벤트를 끝내는 위치 수 (파일 끝의 STOP 포함)."""
        return sum(1 for i in self.instrs if i.op == STOP_OP)


def parse_labels(data: bytes) -> tuple[list[tuple[str, int]], int]:
    """파일 앞의 라벨 표. 표는 가장 작은 오프셋(=코드 시작)에서 끝난다."""
    labels = []
    i = 0
    end = len(data)
    while i < end:
        j = data.find(b"\0", i)
        if j < 0 or j + 5 > len(data):
            raise EventError("라벨 표가 잘림")
        off = struct.unpack_from("<I", data, j + 1)[0]
        labels.append((data[i:j].decode("cp949", "replace"), off))
        i = j + 5
        end = min(end, off)
    if i != end:
        raise EventError(f"라벨 표 끝({i:#x})과 코드 시작({end:#x})이 다름")
    return labels, i


class _Reader:
    def __init__(self, data: bytes, pos: int):
        self.d = data
        self.p = pos

    def int(self) -> int:
        d = self.d
        if self.p >= len(d):
            raise EventError("정수 읽기 중 파일 끝")
        b = d[self.p]
        if b == 0x80:
            if self.p + 5 > len(d):
                raise EventError("i32 읽기 중 파일 끝")
            v = struct.unpack_from("<i", d, self.p + 1)[0]
            self.p += 5
            return v
        self.p += 1
        return b - 256 if b >= 0x80 else b

    def str(self) -> str:
        j = self.d.find(b"\0", self.p)
        if j < 0:
            raise EventError("문자열 끝 없음")
        s = self.d[self.p:j].decode("cp949", "replace")
        self.p = j + 1
        return s

    def sig(self, sig: str, args: list):
        try:
            self._sig(sig, args)
        except _SkipRest:
            pass

    def _sig(self, sig: str, args: list):
        for t in sig:
            if t == "i":
                args.append(self.int())
            elif t == "s":
                args.append(self.str())
            elif t == "I":
                v = self.int()
                args.append(v)
                if v != 0:
                    args.append(self.str())
            elif t == "U":
                v = self.int()
                args.append(v)
                if v == 0:
                    raise _SkipRest()
            elif t == "V":
                args.append(self.str())
                if self.p < len(self.d) and 0x61 <= self.d[self.p] <= 0x7A:
                    args.append(self.str())
                else:
                    args.append(self.int())
            elif t == "L":
                lst = []
                while True:
                    v = self.int()
                    if v == 0:
                        break
                    lst.append(v)
                args.append(lst)
            else:
                raise ValueError(t)


STOP_OP = -2  # 원본이 이벤트를 끝내는 위치 (명령 시작이 0xFF가 아님)


def parse(data: bytes, game: str) -> Script:
    """순차 파싱.

    - 시그니처대로 읽은 뒤 다음 바이트가 0xFF가 아니면, 원본은 그 자리에서 이벤트를 끝낸다.
      명령은 정상으로 두고, 그 뒤 바이트를 STOP 명령(raw)으로 표시한 다음 다음 0xFF부터 다시 읽는다
      (라벨로 그 뒤에 들어올 수 있으므로 목록에는 계속 남긴다).
    - 시그니처를 모르는 명령은 raw로 남긴다.
    """
    labels, start = parse_labels(data)
    ops = OP_SIGS[game]
    conds = SPECIAL_SIGS[game]
    default_empty = SPECIAL_DEFAULT_EMPTY[game]
    out: list[Instr] = []
    p = start
    n = len(data)

    def resync(at: int) -> int:
        q = data.find(bytes([OP_MARK]), at)
        return n if q < 0 else q

    while p < n:
        if data[p] != OP_MARK:
            q = resync(p)
            out.append(Instr(p, STOP_OP, raw=data[p:q]))
            p = q
            continue
        if p + 1 >= n:
            out.append(Instr(p, STOP_OP, raw=b""))
            break
        op = data[p + 1]
        ins = Instr(p, op)
        ok = False
        sig = ops.get(op)
        r = _Reader(data, p + 2)
        if sig is not None:
            try:
                if sig == "C":
                    sub = data[r.p] if r.p < n else None
                    csig = conds.get(sub, "" if default_empty else None)
                    if csig is not None:
                        r.p += 1
                        ins.sub = sub
                        r.sig(csig, ins.args)
                        ok = True
                else:
                    r.sig(sig, ins.args)
                    ok = True
            except EventError:
                ok = False
        if ok:
            out.append(ins)
            p = r.p
        else:
            q = resync(p + 2)
            ins.args = []
            ins.raw = data[p + 2:q]
            out.append(ins)
            p = q
    return Script(labels, start, out)


def format_instr(ins: Instr) -> str:
    if ins.raw is not None:
        return f"{ins.offset:06X}  {ins.name:<10} RAW {ins.raw.hex(' ')}"
    head = f"{ins.name}.{ins.sub:02X}" if ins.sub is not None else ins.name
    parts = []
    for a in ins.args:
        if isinstance(a, str):
            parts.append(repr(a))
        elif isinstance(a, list):
            parts.append("[" + ",".join(map(str, a)) + "]")
        else:
            parts.append(str(a))
    return f"{ins.offset:06X}  {head:<10} {' '.join(parts)}"
