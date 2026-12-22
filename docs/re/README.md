# 실행 파일 역분석 (2단계)

원본 exe를 Ghidra로 분석한 결과를 정리합니다. 디컴파일 결과 자체는 원본 코드에서 나온 것이라 저장소에 넣지 않습니다(`work/extracted/re/`, git 제외).

## 분석 환경과 재현 방법

| 항목 | 값 |
|---|---|
| Ghidra | 12.2 (`GHIDRA_HOME`) |
| JDK | Temurin 25 (`JAVA_HOME_GHIDRA`). Ghidra 12.2는 JDK 25 이상 필요. 경로는 환경 변수나 `private/env.sh`로 (tools/ghidra/run_ghidra.sh) |
| 분석 대상 | FT1 `private/ft1/Ft.exe`, FT2 `private/ft2/backup/Ft.exe` (원본) |

```sh
tools/ghidra/run_ghidra.sh ft1    # 헤드리스 분석 + ExportAll.java
tools/ghidra/run_ghidra.sh ft2
# 함수로 잡히지 않은 곳(대화상자 프로시저 LAB_…)을 함수로 만들어 디컴파일 (다시 분석하지 않음)
tools/ghidra/decompile_at.sh ft2 out.c 440730 430080
```

결과 (`work/extracted/re/<game>/`):

- `decompiled.c`: 전체 함수 디컴파일 (FT1 842개, FT2 약 900개, 실패 0)
- `functions.tsv`: 함수 주소, 크기, 호출자, 피호출자
- `strings.tsv`: 문자열(CP949로 해석)과 참조하는 함수

메뉴·다이얼로그 리소스: `python tools/pe_resources.py ft1/Ft.exe -o private/docs/re/ft1_resources.md` (FT2도 같이). 원본 exe의 글이라 저장소에 넣지 않고 `private/`(git 제외)에 둡니다

## 실행 파일 개요

| | FT1 | FT2 |
|---|---|---|
| 컴파일러 | MSVC 4.2 | MSVC 4.2 |
| .text | 320KB | 281KB |
| import | DDRAW, DSOUND, WINMM, LZ32, COMCTL32, USER32, GDI32, KERNEL32, ADVAPI32 | 같음 |
| 리소스 | 메뉴 1, 다이얼로그 19, 커서 6 | 메뉴 1, 다이얼로그 21, 커서 7 |

## 함수 지도 (FT1)

| 주소 | 역할 | 근거 |
|---|---|---|
| `FUN_004125cf` | 메인 창 메시지 처리 (메뉴 명령, 그리기, 커서, 디버그 표시 `X:%3d Y:%3d`, `Surface:%d`) | API, 문자열 |
| `FUN_00414e44` | 우클릭 팝업 메뉴 (유닛 명령, 디버그 하위 메뉴) | 메뉴 리소스 103 |
| `FUN_00419d2d` | CD 확인 (포팅에서는 쓰지 않음) | MCI 문자열 |
| `FUN_0042f3a4` | **이벤트 스크립트 인터프리터** | [EVENT_VM.md](EVENT_VM.md) |
| `FUN_00432cce` | 이벤트 특수 명령 (op 00) | 같음 |
| `FUN_0042f0a0` | 이벤트 파일 읽기 + 라벨부터 실행 | |
| `FUN_00423a03` | **전투 계산** ([BATTLE.md](BATTLE.md)) | 문자열 |
| `FUN_00407b06` | **글자 출력** (GDI → 테두리·그림자) ([TEXT.md](TEXT.md)) | API |
| `FUN_00411a61` | 대화창 틀 (system.apd 포즈) ([TEXT.md](TEXT.md)) | |
| `FUN_004074ed` | 난수 (Wichmann–Hill, 시드 167/19960/5150) | |
| `FUN_00426bdc`, `FUN_00426e45` | 확률 판정 (민첩 / 지력·마항) | |
| `FUN_0043f433` | 레벨업 | |
| `FUN_004223ca` | 전투 결과 진행 (경험치) | |
| `FUN_00427224` | 상태이상 턴 처리 | |
| `FUN_0041bed2` | 전투 동작 애니메이션 (`ACTION`, `b_run`, `cast1b`, `crash1`…) | 문자열 |
| `FUN_00419eae` | 이펙트 애니메이션 (`EFFECTA`, `TOUCH_DOWN`…) | 문자열 |
| `FUN_0043e3dd` | 테이블 읽기 (`race.dat`, `item.dat`, `magic.dat`) | 문자열 |
| `FUN_0043fd6c` | 스테이지 유닛 배치 읽기 (`Load UNIT stage%03d.`) | 문자열 |
| `FUN_00443e24` | 세이브/로드 다이얼로그 (`%2d: Stage%2d:Turn%-3d  %s`) | 문자열 |
| `FUN_004446e7`, `FUN_00444885` | 저장, 불러오기·새 게임 ([../formats/SAVE.md](../formats/SAVE.md)) | 경로 인덱스 0x13 |
| `FUN_0043f9c5` | 유닛 배치 (능력치·레벨업·마법), `FUN_0043fd6c`가 스테이지 파일마다 호출 | |
| `FUN_0043e666`, `FUN_0043e7f2` | 아이템 주기·빼기 (이벤트 op 16/17) | |
| `FUN_00438354`, `FUN_00438909` | `GRPLIST.DAT`, `OPENING.TXT` 처리 | 문자열 |
| `FUN_004123b2` | BGM 재생 (레지스트리 `MusicDevice`에 따라 MIDI/GS/CD) | 문자열 |
| `FUN_00419a1b` | BGM 페이드 | |
| `FUN_00436674` | 효과음 재생 | |
| `FUN_004080ff` | 리소스 경로 만들기 (아래 경로 표) | |
| `FUN_0043f1b3` | 유닛 검색 (ID, 종족, 상태, 좌표, AI, 거리) | |

## 전역 데이터 (FT1)

| 주소 | 내용 |
|---|---|
| `0x4525D8` | 리소스 경로 형식 표 (포인터 20개, 아래) |
| `DAT_00472530` | 유닛 배열 124바이트 × 50. 세이브 파일의 유닛 레코드와 같은 구조 |
| `DAT_00473eb0` | 이벤트 변수 a~z (i16 × 26) |
| `DAT_0045281c`, `DAT_00452820`, `DAT_00452830` | 이벤트 파일 번호, 턴, 재생 중인 BGM (세이브 헤더) |
| `DAT_00455298`, `DAT_00468368` | 소지금, 소지품 (i16 번호·개수 × 80) |
| `DAT_00455274` | 아이템 테이블 (레코드 0x38 = 56바이트, `item.dat` 그대로) |

### 리소스 경로 표 (`FUN_004080ff`의 인덱스)

| # | 형식 | # | 형식 |
|---:|---|---:|---|
| 0 | `bmp\system%02d.bmp` | 10 | `sprite\` |
| 1 | `map\%s` | 11 | `sprite\char_%02d%c.apd` |
| 2 | `bmp\char%02d.bmp` | 12 | `data\%s` |
| 3 | `bmp\efect0%02d.bmp` | 13 | `data\stage%03d.dat` |
| 4 | `bmp\efect1%02d.bmp` | 14 | `%s` |
| 5 | `bmp\face%02d%c.bmp` | 15 | `wave\%s.wav` |
| 6 | `bmp\visual%02d.bmp` | 16 | `midi\bgm%02d.mid` |
| 7 | `bmp\%s.bmp` | 17 | `midi\bgm%02d_gs.mid` |
| 8 | `map\stage%02d.map` | 18 | `data\event%02d.dat` |
| 9 | `sprite\%s.apd` | 19 | `save\save%02d.dat` |

## 유닛 레코드 (실행 중 구조, 124바이트)

세이브 파일 해독([../formats/SAVE.md](../formats/SAVE.md))에 다음을 더합니다.

| i16 인덱스 | 내용 |
|---:|---|
| 0 | **유닛 ID** (0 = 빈 슬롯). 스크립트는 이 ID로 유닛을 찾음. 아군 1~9, 적 공통 10, 99 초과는 특수 |
| 8 | 상태. **10 = 아직 등장하지 않음**(전투 시작 초기화에서 유지). 1 = 기절 |
| 0x2E~0x33 | 연출용 값 (이벤트가 설정) |
| 0x36~0x3D | 실행 중 포인터·핸들 (스프라이트 등). 세이브에 남아 있지만 불러올 때 다시 만듦 |

## 디버그 기능

원본 `Ft.exe`는 디버그 플래그(`DAT_00452868`)가 있을 때만 우클릭 팝업(`FUN_00414e44`)에 디버그 메뉴를 붙입니다.

디버그 메뉴(리소스 103): 무적, 돈 소유, 강제 클리어, 턴 회복(Ctrl+Z), 맵 정보 표시(Ctrl+I). 레지스트리 `ForcedStage`로 다음 스테이지를 지정하는 기능도 있습니다.

포팅은 CD를 쓰지 않으므로 CD 확인은 구현하지 않습니다. 디버그 메뉴는 개발용으로 옮겨 두면 검증에 쓸 수 있습니다.

## 진행 상황과 다음 대상

| 항목 | 상태 |
|---|---|
| 이벤트 VM (FT1) | 완료: 주 명령 전체, 특수 명령 인자 ([EVENT_VM.md](EVENT_VM.md)) |
| 이벤트 VM (FT2) | 주 명령 인자 확인. 특수 명령은 미확인 |
| 메뉴·다이얼로그 | 리소스 덤프 완료 |
| 유닛 구조체 | 앞부분 확인 |
| 난수 생성기 | 완료, 원본 대조 일치 ([BATTLE.md](BATTLE.md)) |
| 전투 진행 흐름·범위 계산 | 범위 표·경로·커서 완료, 원본 대조 일치 ([BATTLE_FLOW.md](BATTLE_FLOW.md)). 입력·행동·AI는 진행 중 |
| FT2 전투 범위 계산 | 범위 표·경로·커서 FT2 원본 대조 일치, FT1↔FT2 함수 대응 ([FT2_BATTLE.md](FT2_BATTLE.md)) |
| 전투 계산 `FUN_00423a03` | 물리·공통 마법 피해 완료, 원본 대조 일치. 마법별 처리 46종은 남음 |
| 레벨업·경험치·상태이상 턴 처리 | 완료 (레벨업은 원본 대조 일치) |
| 적 AI | 구조·점수 규칙 정리 ([AI.md](AI.md)). 엔진 이식 시 원본 대조 예정 |
| 글자 출력·대화창 | FT1·FT2 완료 ([TEXT.md](TEXT.md)) |
| 맵 좌표 체계·그리기·투명색·배경 | 완료. **이전 셀 배치 해석을 정정** ([../formats/MAP.md](../formats/MAP.md)) |
| APD 애니메이션 스크립트 | 문법 확정 (`FUN_0044655f`, [../formats/APD.md](../formats/APD.md)). 연출 전용 해석기 `FUN_0041bed2`는 남음 |
