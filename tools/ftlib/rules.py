"""원본 게임 규칙의 참조 구현 (엔진 구현과 검증용).

출처는 docs/re/BATTLE.md. 함수 이름 옆 주소는 FT1 Ft.exe 기준이며, FT2도 같은 코드다
(FT2 RNG: FUN_0042f410, 초기 시드 동일).

유닛은 124바이트 레코드를 i16 62개로 본 리스트 `u`로 다룬다 (세이브·메모리 구조 그대로).
"""

from __future__ import annotations

from dataclasses import dataclass

# ---------------------------------------------------------------- 난수

RNG_SEED = (167, 19960, 5150)  # 프로세스 시작 시 값. 다시 시드하지 않는다


class Rng:
    """FUN_004074ed: Wichmann–Hill 정수 변형.

    세 상태를 갱신한 뒤 합(s1+s2+s3)을 n으로 나눈 나머지를 돌려준다 (n <= 0이면 합 그대로).
    """

    def __init__(self, seed=RNG_SEED):
        self.s1, self.s2, self.s3 = seed

    def next(self, n: int = 0) -> int:
        s1, s2, s3 = self.s1, self.s2, self.s3
        # C의 /, %는 0 방향 절사. 상태는 항상 양수라 파이썬 //, %와 결과가 같다
        s1 = (s1 % 177) * 171 - (s1 // 177) * 2
        s2 = (s2 % 176) * 172 - (s2 // 176) * 35
        s3 = (s3 % 178) * 170 - (s3 // 178) * 63
        if s1 < 0:
            s1 += 30269
        if s2 < 0:
            s2 += 30307
        if s3 < 0:
            s3 += 30323
        self.s1, self.s2, self.s3 = s1, s2, s3
        total = s1 + s2 + s3
        return total % n if n > 0 else total


def c_div(a: int, b: int) -> int:
    """C 정수 나눗셈 (0 방향 절사)."""
    q = abs(a) // abs(b)
    return q if (a >= 0) == (b >= 0) else -q


# ---------------------------------------------------------------- 유닛 필드 (i16 인덱스)

ID, RACE, LEVEL, DIR = 0, 1, 2, 3
STATUS, AI = 8, 9
WEAPON, ARMOR, EQUIP1, EQUIP2 = 10, 11, 12, 13
MAX_HP, HP, MAX_MP, MP, EXP = 18, 19, 20, 21, 22
ATK, DEF, INT, RES, AGI = 23, 24, 25, 26, 27
MAGIC0 = 28
BUFF_ATK, BUFF_DEF, BUFF_INT, BUFF_RES, BUFF_AGI = 38, 39, 40, 41, 42
BUFF_ELEM0 = 43  # 43~45: 속성 축 3개 버프

# 레벨업 순서: (유닛 필드, 종족 성장치 열)
LEVEL_UP_ORDER = [
    (MAX_HP, "hp_up"), (MAX_MP, "mp_up"), (ATK, "atk_up"), (DEF, "def_up"),
    (INT, "int_up"), (RES, "res_up"), (AGI, "agi_up"),
]


def level_up(u: list[int], race: dict, rng: Rng | None) -> None:
    """FUN_0043f433의 능력치 부분. rng가 None이면 난수 없이 성장치만 더한다 (param_2 == 0).

    원본은 상한(999) 검사에 쓰는 난수와 실제로 더하는 난수를 따로 뽑는다 → 능력치당 난수 2회.
    """
    for field, col in LEVEL_UP_ORDER:
        up = race[col]
        r1 = rng.next(3) - 1 if rng else 0
        if u[field] + up + r1 < 1000:
            r2 = rng.next(3) - 1 if rng else 0
            u[field] = to_i16(u[field] + up + r2)
        else:
            u[field] = 999
    if u[STATUS] != 1:
        u[HP] = u[MAX_HP]
        u[MP] = u[MAX_MP]


def to_i16(v: int) -> int:
    v &= 0xFFFF
    return v - 0x10000 if v >= 0x8000 else v


# ---------------------------------------------------------------- 전투 계산

@dataclass
class Tables:
    items: list[dict]  # 열 이름 → 값 (tables.ITEM_COLS)
    races: list[dict]  # tables.RACE_COLS
    magic: list[dict]  # tables.MAGIC_COLS_A + B


def _sum_items(u, t: Tables, col: str, slots) -> int:
    return sum(t.items[u[s]][col] for s in slots)


ALL_SLOTS = (WEAPON, ARMOR, EQUIP1, EQUIP2)
ELEM_COLS = ("elem_fire", "elem_wind", "elem_light")


def elem_total(u, t: Tables, k: int) -> int:
    """속성 축 k의 합: 장비 4칸 + 종족 + 버프."""
    return _sum_items(u, t, ELEM_COLS[k], ALL_SLOTS) + t.races[u[RACE]][ELEM_COLS[k]] + u[BUFF_ELEM0 + k]


def physical_base(att, dfn, t: Tables) -> tuple[int, int]:
    """물리 공격력과 방어력 합계 (공격은 방어구 제외, 방어는 무기 제외)."""
    a = _sum_items(att, t, "atk", (EQUIP2, EQUIP1, WEAPON)) + att[BUFF_ATK] + att[ATK]
    d = _sum_items(dfn, t, "def", (EQUIP1, EQUIP2, ARMOR)) + dfn[BUFF_DEF] + dfn[DEF]
    return a, d


def magic_base(att, dfn, t: Tables) -> tuple[int, int]:
    """마법 공격력(지력)과 방어력(마항) 합계."""
    a = _sum_items(att, t, "int", ALL_SLOTS) + att[BUFF_INT] + att[INT]
    d = _sum_items(dfn, t, "res", ALL_SLOTS) + dfn[BUFF_RES] + dfn[RES]
    return a, d


def element_modifier(att, dfn, t: Tables, source_elem: list[int]) -> tuple[int, int] | None:
    """속성 보정 축 선택 (FUN_00423a03 후반).

    source_elem: 물리면 무기의 속성 3축, 마법이면 마법의 속성 3축.
    반환: (축, 보정 %) — 양수면 증가, 음수면 감소. 해당 없으면 None.
    """
    race_elem = [t.races[att[RACE]][c] for c in ELEM_COLS]
    best, best_diff = -1, -1
    for k in range(3):
        a = elem_total(att, t, k)
        if a == 0:
            continue
        d = elem_total(dfn, t, k)
        if d == 0:
            continue
        sign = lambda v: (v > 0) - (v < 0)
        if sign(a) != sign(race_elem[k]) and sign(a) != sign(source_elem[k]):
            continue
        if abs(a - d) > best_diff:
            best, best_diff = k, abs(a - d)
    if best < 0:
        return None
    a = elem_total(att, t, best)
    d = elem_total(dfn, t, best)
    if (a < 0) == (d < 0):
        down = c_div(abs(d) - abs(a) + 100, 4)  # 동속성: 감소
        return best, -down
    return best, c_div(abs(d - a), 2)  # 반속성: 증가


def apply_element(dmg: int, mod: tuple[int, int] | None) -> int:
    if mod is None:
        return dmg
    pct = mod[1]
    dmg = c_div((100 + pct) * dmg, 100)
    return max(dmg, 1)


def exp_for_damage(actor, target, t: Tables, damage: int) -> int:
    """적에게 피해를 줬을 때의 경험치 (FUN_004223ca case 6, 피해 대상 1명분)."""
    base = t.races[target[RACE]]["exp_value"]
    e = c_div(base * damage, target[MAX_HP])
    if target[HP] == 0:
        e += base
    if target[ID] != 10:
        e <<= 1
    pct = (target[LEVEL] - actor[LEVEL]) * 20 + 100
    if pct < 11:
        pct = 10
    e = c_div(pct * e, 100)
    return max(e, 1)


def direction(x1: int, y1: int, x2: int, y2: int) -> int:
    """FUN_0043f017: (x1,y1)에서 (x2,y2)를 보는 방향. 0=s(+y), 1=e(+x), 2=w(-x), 3=n(-y)."""
    dx, dy = x2 - x1, y2 - y1
    if abs(dy) < abs(dx):
        return 2 if dx < 0 else 1
    return 3 if dy < 0 else 0


INCAPACITATED = (1, 4, 5, 3, 8)  # 기절, 석화, 냉동, 수면, 마비


def agi_total(u, t: Tables) -> int:
    return _sum_items(u, t, "agi", (EQUIP2, EQUIP1, WEAPON, ARMOR)) + u[AGI] + u[BUFF_AGI]


def chance_roll(a, b, base: int, rng: Rng, t: Tables) -> bool:
    """FUN_00426bdc: 민첩 기반 확률 판정 (크리티컬, 회피, 무기 특수 효과).

    b가 행동불능이면 ×3, 같은 방향(등 뒤)이면 ×2, 정반대가 아니면(옆) ×1.5.
    확률(%) = 민첩합(a) × 배율 / 민첩합(b), 최소 1. rand(100) < 확률이면 성공.
    """
    if base < 2:
        base = 1
    if b[STATUS] in INCAPACITATED:
        base *= 3
    elif b[DIR] == a[DIR]:
        base <<= 1
    elif (b[DIR] ^ 3) != a[DIR]:
        base += c_div(base, 2)
    pct = c_div(agi_total(a, t) * base, agi_total(b, t))
    if pct < 2:
        pct = 1
    return rng.next(100) < pct


@dataclass
class AttackResult:
    hit: bool
    damage: int  # 원본 param_2[5]. 회피 시 90006
    critical: bool
    status: int  # 무기 특수 효과로 걸 상태 (0 = 없음)
    multiplier: int  # 최종 배율 %
    element: tuple | None


MISS = 90006


def physical_attack(att, dfn, att_pos, t: Tables, rng: Rng, height_att: int, height_def: int,
                    charging: bool = False) -> AttackResult:
    """FUN_00423a03(param_3 = 0): 물리 공격. att/dfn은 i16 62개 리스트이며 dfn을 직접 고친다.

    att_pos: 공격자 위치 (x, y). height_*: 각 위치 맵 셀의 높이.
    charging: 공격자 i32 필드(인덱스 0x32)가 0이 아님 (기술 충전 상태).
    """
    def_pos = (dfn_x(dfn), dfn_y(dfn))
    facing = direction(att_pos[0], att_pos[1], *def_pos)
    a, d = physical_base(att, dfn, t)
    dmg = max(a - d, 1) if a - d >= 2 else 1
    weapon = t.items[att[WEAPON]]
    elem = element_modifier(att, dfn, t, [weapon[c] for c in ELEM_COLS])
    if dfn[STATUS] == 3:
        dfn[STATUS] = 0
    crit = False
    if not charging and chance_roll(att, dfn, 3, rng, t):
        crit = True
    if not charging and dfn[STATUS] not in INCAPACITATED and chance_roll(dfn, att, 3, rng, t):
        dfn[DIR] = direction(*def_pos, att_pos[0], att_pos[1])
        return AttackResult(False, MISS, False, 0, 0, elem)
    status = 0
    wst = weapon["status"]
    if (dfn[AI] == 0 or dfn[ID] == 10) and wst != 0 and chance_roll(att, dfn, 20, rng, t):
        s = dfn[STATUS]
        if wst in (2, 3, 6, 7):
            if s not in INCAPACITATED:
                status = wst
        elif wst in (4, 5):
            if s not in INCAPACITATED or s in (3, 8):
                status = wst
        elif wst == 8:
            if s not in INCAPACITATED or s == 3:
                status = wst
    dmg = apply_element(dmg, elem)
    mult = 300 if charging else 100
    if crit:
        mult += 80
    if dfn[DIR] == facing:
        mult += 25
    elif (dfn[DIR] ^ 3) != facing:
        mult += 15
    mult += (height_att - height_def) * 2
    dmg = c_div(dmg * mult, 100)
    if dmg < 2:
        dmg = 1
    dmg = min(dmg, dfn[HP])
    dfn[HP] = to_i16(dfn[HP] - dmg)
    if dfn[HP] == 0:
        dfn[STATUS] = 1
    return AttackResult(True, dmg, crit, status, mult, elem)


def dfn_x(u) -> int:
    return (u[4] & 0xFFFF) | (u[5] << 16)


def dfn_y(u) -> int:
    return (u[6] & 0xFFFF) | (u[7] << 16)


# FUN_00423a03의 마법별 switch에서 따로 처리하는 마법 번호 (FT1). 이 밖의 번호는 공통 피해 계산만 한다.
FT1_SPECIAL_MAGIC = {  # battle.c switch의 case 레이블에서 기계적으로 추출 (46개)
    1, 2, 3, 5, 9, 10, 11, 12, 13, 21, 22, 23, 24, 25, 28, 31, 32, 33, 34, 40, 41, 44, 45, 47, 50,
    51, 52, 53, 55, 63, 64, 71, 72, 73, 74, 75, 78, 79, 81, 82, 84, 85, 86, 87, 88, 89,
}

MAGIC_ELEM_SCAN = ("elem_fire", "elem_wind", "elem_light", "range_min", "range_max")


def magic_attack(att, dfn, magic_id: int, t: Tables) -> int:
    """FUN_00423a03(param_3 = 마법 번호)의 공통 피해 계산. 난수를 쓰지 않는다. dfn을 직접 고친다.

    - MP 소모(mp_cost)가 0 이하(기술)면 물리식(공격 대 방어), 아니면 지력 대 마항
    - 기본 피해 = 공격 + |첫 번째 0이 아닌 속성값| - 방어 (최소 1). 원본은 속성 3축이 모두 0이면
      그 뒤 열(range_min, range_max, 이펙트 이름 바이트)까지 계속 찾는다. 실제 데이터에서는 일어나지 않는다.
    - 속성 보정은 마법 자체의 속성을 기준으로 축을 고른다. 배율(크리티컬·방향·높이)은 없다.
    """
    m = t.magic[magic_id]
    if m["mp_cost"] < 1:
        a, d = physical_base(att, dfn, t)
    else:
        a, d = magic_base(att, dfn, t)
    elem = element_modifier(att, dfn, t, [m[c] for c in ELEM_COLS])
    first = next((m[c] for c in MAGIC_ELEM_SCAN if m[c] != 0), None)
    if first is None:
        raise ValueError(f"마법 {magic_id}: 속성값이 모두 0 (원본은 이펙트 이름 바이트까지 읽음)")
    dmg = a + abs(first) - d
    if dmg < 2:
        dmg = 1
    dmg = apply_element(dmg, elem)
    dmg = min(dmg, dfn[HP])
    dfn[HP] = to_i16(dfn[HP] - dmg)
    if dfn[HP] == 0:
        dfn[STATUS] = 1
    return dmg
