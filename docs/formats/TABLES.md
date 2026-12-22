# 데이터 테이블 (`data\`)

상태: **레코드 구조 해독 완료. 열 의미는 설명문과 교차 검증으로 대부분 확정, 일부 미확정.**
구현은 `tools/ftlib/tables.py`, CSV 내보내기는 `tools/table_dump.py`, 테스트는 `tests/test_tables.py`에 있습니다.

열 이름 뒤의 `?`는 추정, `cN`은 의미 미확정입니다. 모든 정수는 i16(LE), 문자열은 CP949입니다.

## 파일 목록과 사용 여부

| 파일 | FT1 | FT2 | exe 참조 | 내용 |
|---|---|---|---|---|
| `item.dat` + `itemcom.dat` | 200개 | 180개 | O | 아이템 + 설명문 |
| `magic.dat` + `magiccom.dat` | 90개 | 84개 | O | 마법·기술 + 설명문 |
| `race.dat` + `racecom.dat` | 73개 | 74개 | O | 종족(캐릭터·몬스터) + 설명문 |
| `stage%03d.dat` | 126개 | 59개 | O | 스테이지 유닛 초기 배치 |
| `GRPLIST.DAT` | 165개 | (FT1과 동일 파일) | FT1만 | 이벤트 CG 목록 |
| `VSLLST.DAT` | — | 249개 | FT2만 | 이벤트 CG 목록 |
| `SAMPLE.DAT` | 18개 | — | X | 직업 샘플 추정. 쓰지 않는 파일 |
| `OPENING.TXT`, `ENDING.TXT`, `STAFFLST.TXT` | O | (`staff.lst` 등) | FT1: 세 파일, FT2: `STAFF.LST` | 텍스트 연출 |

FT1의 `GRPLIST.DAT`, 대부분의 `STAGE*.DAT`, 일부 테이블은 SZDD로 압축되어 있습니다. FT2 `DATA`는 압축하지 않습니다.

## ITEM (56바이트 = 이름 20 + i16 × 18)

| 열 | 이름 | 내용 |
|---:|---|---|
| 0 | price | 가격 |
| 1, 2 | heal_hp, heal_mp | 회복량 (999 = 완전 회복) |
| 3~7 | atk, def, int, res, agi | 능력치 보정 (민첩은 무거운 무기에서 음수) |
| 8 | elem_fire | 속성 축: 불(+) / 물(−) |
| 9 | elem_wind | 속성 축: 바람(+) / 땅(−) |
| 10 | elem_light | 속성 축: 빛(+) / 어둠(−) |
| 11 | c11 | 장비 1, 소모품 0 (미확정) |
| 12 | range | 사거리 (검 1, 창 2, 삼절곤 3, 활 5~7) |
| 13 | kind | 무기 0, 방어구 1, 소모품 3 (그 밖의 값은 장신구 등, 미확정) |
| 14, 15 | c14, c15 | 미확정. 무기에서 c15는 공격 방식 후보 (창 1, 활 3, 할버드 2 "주위 공격") |
| 16 | status | 무기는 거는 상태이상, 소모품은 치료하는 상태 (상태 번호는 [SAVE.md](SAVE.md)) |
| 17 | equip_mask | 장비 가능 캐릭터 비트 |

**장비 비트 (FT1):** 1 레온, 2 랄프, 4 카린, 8 브라이언, 16 마시아, 32 팜, 64 리안, 128 오필리아, 256 T.T. 비트 = `1 << (side − 1)`이고, side는 유닛 레코드의 캐릭터 번호입니다. 예: 187 = 마술사 계열을 뺀 전원.

근거: 설명문의 "공격력+15, 불의 속성+15", "레온이 장비 가능" 등과 모든 행이 일치합니다. 설명문에 오타로 보이는 곳이 있습니다(실버 펑: 값은 빛 +5인데 설명은 "어둠의 속성+5").

## MAGIC (FT1 54바이트, FT2 64바이트)

```
char[20] name
i16 × 7  learn_level, mp_cost, elem_fire, elem_wind, elem_light, range_min, range_max
char[12] effect      이펙트 APD 이름 (sprite\%s.apd, 예: BURST, FREEZE). "0"이면 없음
i16 × 4  sfx, target, area, user_mask
char[10] label       FT2만: 짧은 분류 (예: 폭발, 해동)
```

| 열 | 내용 |
|---|---|
| learn_level | **습득 레벨** (exe 확인). 0 = 레벨업으로 배우지 않음 |
| mp_cost | **MP 소모량** (\|값\|). 0 이하면 기술로 물리식 계산 ([../re/BATTLE.md](../re/BATTLE.md)) |
| elem_* | ITEM과 같은 속성 축 |
| range_min, range_max | 사거리 최소·최대 (맨해튼 거리, [../re/AI.md](../re/AI.md)) |
| sfx | 효과음 번호 → `wave\magic%02d.wav` (1~24) |
| target | 0 적, 1 아군, 2 양쪽 |
| area | 0 단일, 1 레벨에 따라 범위 확대, 2 직선, 3 자기 주위, 4 전체 (exe 확인) |
| user_mask | 사용 가능 캐릭터 비트 (ITEM과 같음). 512 = 적 전용 (숨결 계열 등) |

"결번" 항목은 빈 칸입니다. 66~70번(`사신의 목`, `(약초계)` 등)은 아이템 사용 연출용으로 보입니다.

## RACE (86바이트 = 이름 20 + i16 × 33)

| 열 | 이름 | 내용 |
|---:|---|---|
| 0 | exp_value | **경험치 기준값** (exe 확인, [../re/BATTLE.md](../re/BATTLE.md)) |
| 1~14 | hp, hp_up, mp, mp_up, atk, atk_up, def, def_up, int, int_up, res, res_up, agi, agi_up | (레벨 1 값, 성장치) 쌍 |
| 15~17 | elem_fire, elem_wind, elem_light | 속성 저항/친화 (레드 드래곤 불 +20, 스켈톤 어둠 −20) |
| 18 | c18 | 대부분 3, 페어리 2, 드래곤 4, 보스 0. 미확정 (이동력 후보) |
| 19, 20 | climb?, descend? | 4/4, 4/6, 나는 몬스터 99/99. 오르기·내리기 높이 한계로 추정 |
| 21~28 | move_cost_t0 … t7 | 맵 지형 0~7의 이동 비용. 99 = 통과 불가 ([MAP.md](MAP.md)의 terrain 값) |
| 29~32 | magic1~4 | 쓰는 마법 번호 (드래곤의 숨결 71~75 등) |

검증:
- 세이브에서 레벨 1 적의 능력치가 이 테이블의 기본값과 정확히 일치합니다(고블린: HP 31, MP 4, 공격 23, 방어 18, 지력 6, 마항 8, 민첩 21).
- 레벨업은 성장치 + rand(3) − 1 입니다(exe 확인). 레벨 2 고블린의 HP +5, 공격 +6과 일치합니다.
- **RACECOM 설명문은 인덱스가 하나 밀려 있습니다: race i의 설명 = racecom[i + 1].** 두 게임 모두 같습니다.

## STAGE (`stage%03d.dat`, 28바이트 × 유닛 수)

스테이지 시작 시 유닛 배치입니다. 세이브 유닛 레코드의 앞 28바이트와 같은 모양입니다.

```
i16 side, race, level, dir
i32 x, y
i16 flags?, ai, weapon, armor, drop_item?, gold?
```

| 필드 | 내용 |
|---|---|
| side | 아군 캐릭터 번호 (FT1 1~9, FT2 1~7), 적 (FT1 10, FT2 8), 그 이상은 NPC 등 |
| race | RACE 인덱스 |
| flags? | 세이브에서는 상태 칸이지만, 스테이지 파일의 적에게 10(FT1)·9(FT2)이 많음. 증원·숨김 등 플래그로 추정 |
| ai | AI 종류 (0~7) |
| drop_item?, gold? | 적이 떨어뜨리는 아이템과 골드로 추정 (골드는 10의 배수, 240~3280) |

교차 검증: 모든 유닛의 race, weapon, armor, drop_item 값이 테이블 범위 안에 있습니다.

## GRPLIST / VSLLST (30바이트 레코드)

```
i16 group, c1, index
char[18] name     Bmp의 이벤트 CG 이름 (예: V_010_0A, VOP02A)
i16 x?, y?, c6    표시 위치 후보와 미확정 값 (예: 16, 10, 112)
```

이벤트 CG 갤러리 또는 연출 목록으로 추정합니다.

## *COM.DAT (설명문)

```
u32 offset[N]     N = offset[0] / 4 (모두 256)
CP949 문자열들    각 offset에서 NUL까지. 줄바꿈은 '\n'
```

## 텍스트 파일

- 줄 앞의 `/L`, `/S`, `/I`는 서식 코드입니다(큰 글자, 작은 글자, 가운데 정렬 추정).
- FT2 `STAFF.LST`는 `/SIZE:24/`, `/MINCHO/`, `/POSX:50/`, `/SPACE/` 같은 태그와 `//` 주석을 씁니다.
- **FT1 `OPENING.TXT`는 번역되지 않은 일본어(Shift-JIS)입니다.** exe는 이 파일을 참조합니다. 원본 한국어판에서 깨진 글자로 나오는지, 쓰이지 않는지는 원본 실행으로 확인해야 합니다. FT1 `ENDING.TXT`, `STAFFLST.TXT`와 FT2 파일은 CP949 한국어입니다.

## 도구

```sh
python tools/table_dump.py ft1     # work/extracted/ft1/tables/{item,magic,race,stage,visuals,sample}.csv
python tools/table_dump.py ft2
```

CSV는 UTF-8(BOM)이라 엑셀에서 바로 열립니다. ITEM·MAGIC·RACE CSV에는 설명문이 함께 들어 있습니다.
