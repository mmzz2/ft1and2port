"""세이브 파일 (`save\\save%02d.dat`) 파서.

형식 명세: docs/formats/SAVE.md
헤더는 원본 저장·불러오기 함수(FT1 FUN_004446e7 / FUN_00444885, FT2 FUN_0041e530 / FUN_0041e6c0)에서,
유닛 필드 이름 일부는 원본 세이브 에디터(FT1_EDIT/FT2_EDIT, VB6 소스)에서 확인했다.
엔진 구현은 engine/game/state.cpp (fttool save-dump와 같은 값을 낸다).
"""

from __future__ import annotations

import struct
from dataclasses import dataclass, field

UNIT_SIZE = 124
UNIT_COUNT = 50
ITEM_SLOTS = 80  # (번호, 개수) × 80 + 4바이트 = 0x144
INVENTORY_BYTES = 0x144

# 게임별 헤더 레이아웃 (오프셋은 파일 처음 기준)
LAYOUT = {
    "ft1": {"header": 0x194, "turn": 0x06, "vars": 0x08, "var_count": 25, "time": 0x3A, "bgm": 0x4A,
            "money": 0x4C, "items": 0x50, "extra": 0},
    # FT2는 변수 100개(200바이트)를 +0x28에 쓴 뒤 시각·BGM·소지금·소지품으로 덮어쓴다 → 25번부터는 그 바이트
    "ft2": {"header": 0x1D4, "turn": 0x26, "vars": 0x28, "var_count": 100, "time": 0x5A, "bgm": 0x6A,
            "money": 0x6C, "items": 0x70, "extra": 0xB4},
}

# 유닛 레코드의 i16 인덱스 → 이름. 이름 뒤의 ?는 추정.
UNIT_FIELDS = [
    (0, "id"), (1, "race"), (2, "level"), (3, "dir"),
    (10, "weapon"), (11, "armor"), (12, "equip1"), (13, "equip2"),
    (14, "spare1"), (15, "spare2"), (16, "spare3"), (17, "spare4"),
    (18, "max_hp"), (19, "hp"), (20, "max_mp"), (21, "mp"), (22, "exp"),
    (23, "atk"), (24, "def"), (25, "int"), (26, "res"), (27, "agi"),
]
# 실행 중 값 (세이브에 남지만 불러올 때 의미 없음): +0x6C 시트 포인터, +0x70/+0x74/+0x78 스프라이트 핸들
RUNTIME_WORDS = range(0x36, 0x3E)
DIRECTIONS = ["좌하", "우하", "좌상", "우상"]  # 에디터 EDITDATA.DAT 기준


class SaveError(ValueError):
    pass


@dataclass
class Unit:
    index: int
    words: tuple  # 레코드 전체를 i16 62개로 읽은 값
    x: int
    y: int
    status: int
    ai: int
    magic: list[int]

    @property
    def empty(self) -> bool:
        return not any(self.words)

    def get(self, name: str) -> int:
        for i, n in UNIT_FIELDS:
            if n.rstrip("?") == name:
                return self.words[i]
        raise KeyError(name)


@dataclass
class Town:
    """FT2 끝 블록 DAT_0044c680 (180바이트): 마을 화면 상태."""
    highlight: int  # +0x04 메뉴 강조 켜기 (사용자 메뉴 설정)
    hover: list[int]  # +0x08 × 20
    menu: list[int]  # +0x58 × 20 마을 메뉴 항목 사용 가능 (특수 04)
    evening: int  # +0xA8
    flag_c72c: int  # +0xAC (특수 22)
    night: int  # +0xB0


@dataclass
class Save:
    game: str
    header_size: int
    stage: int  # 이벤트 파일 번호 (목록의 Stage)
    episode_name: str  # FT2만 (op 3B)
    saved_at: tuple  # SYSTEMTIME (year, month, dow, day, hour, minute, second, ms)
    turn: int  # 0부터. FT2 −1 = 마을
    bgm: int
    money: int
    vars: list[int]
    items: list[tuple[int, int]]  # (아이템 번호, 개수), 번호 0 = 빈 칸
    inventory_raw: tuple  # 소지품 영역 i16 × 162
    units: list[Unit]
    header_raw: bytes
    objective: str = ""  # FT2만 (op 3E)
    town: Town | None = None
    extra_raw: bytes = b""


def parse(data: bytes, game: str) -> Save:
    if game not in LAYOUT:
        raise SaveError(game)
    L = LAYOUT[game]
    if not data:
        raise SaveError("빈 세이브 슬롯")
    hsize = struct.unpack_from("<I", data, 0)[0]
    if hsize != L["header"]:
        raise SaveError(f"헤더 크기 {hsize}, 예상 {L['header']}")
    expected = L["header"] + UNIT_SIZE * UNIT_COUNT + L["extra"]
    if len(data) != expected:
        raise SaveError(f"파일 크기 {len(data)}, 예상 {expected}")

    if game == "ft1":
        stage, turn = struct.unpack_from("<HH", data, 4)
        episode = objective = ""
    else:
        stage = struct.unpack_from("<h", data, 4)[0]
        turn = struct.unpack_from("<h", data, L["turn"])[0]
        episode = data[6:0x26].split(b"\0", 1)[0].decode("cp949", "replace")
        objective = data[0x1B4:0x1D4].split(b"\0", 1)[0].decode("cp949", "replace")
    saved_at = struct.unpack_from("<8H", data, L["time"])
    bgm = struct.unpack_from("<h", data, L["bgm"])[0]
    money = struct.unpack_from("<i", data, L["money"])[0]
    variables = list(struct.unpack_from(f"<{L['var_count']}h", data, L["vars"]))
    inv = struct.unpack_from(f"<{INVENTORY_BYTES // 2}h", data, L["items"])
    items = [(inv[2 * i], inv[2 * i + 1]) for i in range(ITEM_SLOTS)]

    units = []
    for i in range(UNIT_COUNT):
        o = L["header"] + UNIT_SIZE * i
        w = struct.unpack_from("<62h", data, o)
        x, y = struct.unpack_from("<ii", data, o + 8)
        units.append(Unit(i, w, x, y, w[8], w[9], list(w[28:38])))

    extra = data[L["header"] + UNIT_SIZE * UNIT_COUNT:]
    town = None
    if L["extra"]:
        if struct.unpack_from("<I", extra, 0)[0] != L["extra"]:
            raise SaveError("끝 블록 크기 불일치")
        v = struct.unpack_from("<45i", extra, 0)
        town = Town(v[1], list(v[2:22]), list(v[22:42]), v[42], v[43], v[44])

    return Save(game, hsize, stage, episode, saved_at, turn, bgm, money, variables, items, inv, units,
                data[: L["header"]], objective, town, extra)
