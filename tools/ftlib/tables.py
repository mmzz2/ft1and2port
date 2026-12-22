"""데이터 테이블 파서: ITEM/MAGIC/RACE(+COM), STAGE, GRPLIST/VSLLST, SAMPLE.

형식 명세: docs/formats/TABLES.md
열 이름 뒤의 ?는 추정이다. 이름이 c<N>인 열은 의미 미확정.
"""

from __future__ import annotations

import struct
from dataclasses import dataclass

NAME_SIZE = 20


def _cstr(b: bytes) -> str:
    return b.split(b"\0", 1)[0].decode("cp949", "replace")


# ---------------------------------------------------------------- 공통 레코드

@dataclass
class Record:
    index: int
    name: str
    values: dict  # 열 이름 → 값

    def __getitem__(self, k):
        return self.values[k]


def _cols(prefix_names: list[str], total: int) -> list[str]:
    names = list(prefix_names)
    names += [f"c{i}" for i in range(len(names), total)]
    return names


# ITEM: 이름 20 + i16 × 18 = 56바이트 (두 게임 공통)
ITEM_SIZE = 56
ITEM_COLS = [
    "price", "heal_hp", "heal_mp", "atk", "def", "int", "res", "agi",
    "elem_fire", "elem_wind", "elem_light",  # 속성 축: 불(+)/물(-), 바람(+)/땅(-), 빛(+)/어둠(-)
    "c11", "range", "kind", "c14", "c15", "status", "equip_mask",
]
# kind: 0 무기, 1 방어구, 3 소모품 (그 밖의 값은 장신구 등, 미확정)
# range: 공격 사거리 (검 1, 창 2, 삼절곤 3, 활 5~7)
# status: 무기는 거는 상태이상, 소모품은 치료하는 상태 (SAVE.md의 상태 번호)
# equip_mask: 장비 가능 캐릭터 비트 (FT1: 1 레온, 2 랄프, 4 카린, 8 브라이언, 16 마시아,
#             32 팜, 64 리안, 128 오필리아, 256 T.T). 유닛 레코드의 side 값과 같은 비트

# MAGIC: 이름 20 + i16 × 7 + 이펙트 APD 이름 12 + i16 × 4 (+ FT2: 문자열 10)
MAGIC_SIZE = {"ft1": 54, "ft2": 64}
MAGIC_COLS_A = ["learn_level", "mp_cost", "elem_fire", "elem_wind", "elem_light", "range_min", "range_max"]
MAGIC_COLS_B = ["sfx", "target", "area", "user_mask"]
# learn_level: 이 레벨 이상이고 user_mask 비트가 맞으면 습득 (FUN_0043f433). 0 = 습득 불가
# mp_cost: |값|만큼 MP 소모. 0 이하면 기술(물리식 공격 대 방어로 계산, docs/re/BATTLE.md)
# range_min, range_max: 사거리 (맨해튼 거리, docs/re/AI.md)
# sfx: wave\magic%02d.wav 번호, target: 0 적, 1 아군, 2 양쪽
# area: 0 단일, 1 레벨에 따라 범위 확대, 2 직선, 3 자기 주위, 4 전체 (FUN_0043be28)
# user_mask: 사용 가능 캐릭터 비트 (ITEM의 equip_mask와 같은 비트), 512 = 적 전용

# RACE: 이름 20 + i16 × 33 = 86바이트
RACE_SIZE = 86
RACE_COLS = (
    ["exp_value", "hp", "hp_up", "mp", "mp_up", "atk", "atk_up", "def", "def_up",
     "int", "int_up", "res", "res_up", "agi", "agi_up",
     "elem_fire", "elem_wind", "elem_light", "c18", "climb?", "descend?"]
    + [f"move_cost_t{t}" for t in range(8)]  # 맵 지형 0~7의 이동 비용, 99 = 통과 불가
    + ["magic1", "magic2", "magic3", "magic4"]  # 적이 쓰는 마법 번호
)
# 레벨 1 능력치 = 기본값. 레벨업마다 *_up + rand(3)-1 (FUN_0043f433, docs/re/BATTLE.md)
# exp_value: 이 종족에게 피해를 줄 때 얻는 경험치의 기준값 (FUN_004223ca)
# RACECOM.DAT 설명문은 인덱스가 하나 밀려 있다: race i의 설명 = racecom[i + 1]
RACE_DESC_OFFSET = 1

# STAGE: 유닛 초기 배치. 세이브 유닛 레코드의 앞 28바이트와 같음
STAGE_UNIT = struct.Struct("<hhhhiihhhhhh")
STAGE_COLS = ["side", "race", "level", "dir", "x", "y", "flags?", "ai", "weapon", "armor", "drop_item?", "gold?"]
# side: 아군 캐릭터 번호 (FT1 1~9, FT2 1~7, 장비 비트 = 1 << (side-1)), 적 (FT1 10, FT2 8), 그 이상은 NPC 등
# flags?: 세이브에서는 상태 칸이지만 스테이지 파일의 적에게 10(FT1)/9(FT2)이 많음. 증원 등 플래그로 추정
# drop_item?, gold?: 적이 떨어뜨리는 아이템 번호와 골드로 추정 (골드는 10의 배수)

# GRPLIST(FT1) / VSLLST(FT2): 이벤트 CG 목록, 30바이트
VISUAL = struct.Struct("<hhh18shhh")
VISUAL_COLS = ["group", "c1", "index", "name", "x?", "y?", "c6"]

# SAMPLE.DAT (FT1, 게임에서 쓰지 않는 것으로 추정): 이름 20 + i16 × 27 = 74바이트
SAMPLE_SIZE = 74


def parse_named(data: bytes, size: int, cols: list[str]) -> list[Record]:
    n_fields = (size - NAME_SIZE) // 2
    if len(data) % size:
        raise ValueError(f"크기 {len(data)}가 레코드 {size}의 배수가 아님")
    out = []
    for i in range(len(data) // size):
        r = data[i * size : (i + 1) * size]
        vals = struct.unpack_from(f"<{n_fields}h", r, NAME_SIZE)
        out.append(Record(i, _cstr(r[:NAME_SIZE]), dict(zip(cols, vals))))
    return out


def parse_items(data: bytes) -> list[Record]:
    return parse_named(data, ITEM_SIZE, ITEM_COLS)


def parse_races(data: bytes) -> list[Record]:
    return parse_named(data, RACE_SIZE, RACE_COLS)


def parse_samples(data: bytes) -> list[Record]:
    return parse_named(data, SAMPLE_SIZE, _cols([], (SAMPLE_SIZE - NAME_SIZE) // 2))


def parse_magic(data: bytes, game: str) -> list[Record]:
    size = MAGIC_SIZE[game]
    if len(data) % size:
        raise ValueError(f"크기 {len(data)}가 레코드 {size}의 배수가 아님")
    out = []
    for i in range(len(data) // size):
        r = data[i * size : (i + 1) * size]
        a = struct.unpack_from("<7h", r, 20)
        effect = _cstr(r[34:46])
        b = struct.unpack_from("<4h", r, 46)
        vals = dict(zip(MAGIC_COLS_A, a))
        vals["effect"] = effect  # 이펙트 APD 이름 (sprite\%s.apd)
        vals.update(zip(MAGIC_COLS_B, b))
        if game == "ft2":
            vals["label"] = _cstr(r[54:64])  # 짧은 분류 문자열 (예: 폭발, 해독)
        out.append(Record(i, _cstr(r[:20]), vals))
    return out


def parse_descriptions(data: bytes) -> list[str]:
    """*COM.DAT: u32 오프셋 표(첫 오프셋/4 = 칸 수) + NUL로 끝나는 CP949 설명문."""
    first = struct.unpack_from("<I", data, 0)[0]
    n = first // 4
    offs = struct.unpack_from(f"<{n}I", data, 0)
    out = []
    for o in offs:
        if o == 0 or o >= len(data):
            out.append("")
            continue
        end = data.find(b"\0", o)
        out.append(data[o : end if end >= 0 else len(data)].decode("cp949", "replace"))
    return out


def parse_stage(data: bytes) -> list[dict]:
    if len(data) % STAGE_UNIT.size:
        raise ValueError(f"크기 {len(data)}가 {STAGE_UNIT.size}의 배수가 아님")
    return [dict(zip(STAGE_COLS, STAGE_UNIT.unpack_from(data, o))) for o in range(0, len(data), STAGE_UNIT.size)]


def parse_visuals(data: bytes) -> list[dict]:
    if len(data) % VISUAL.size:
        raise ValueError(f"크기 {len(data)}가 {VISUAL.size}의 배수가 아님")
    out = []
    for o in range(0, len(data), VISUAL.size):
        v = list(VISUAL.unpack_from(data, o))
        v[3] = _cstr(v[3])
        out.append(dict(zip(VISUAL_COLS, v)))
    return out
