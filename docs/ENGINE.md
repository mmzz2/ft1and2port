# 엔진 (3단계)

C++17 엔진입니다. 원본 데이터를 그대로 읽고, 원본 exe 분석 결과([re/](re/README.md))를 옮겨 동작을 재현합니다.

## 구조

```
engine/                 ftcore 정적 라이브러리 (SDL 의존 없음: 데스크톱·안드로이드·도구가 공유)
  core/                 바이트 읽기, SZDD, 리소스 파일 시스템, BMP·팔레트, 8비트 서피스, 비트맵 글꼴
  game/                 맵 데이터·렌더링, APD 스프라이트·애니메이션, 필드 장면, 글자 출력·대화창 (이후 스크립트 VM, 전투, AI 등)
platform/
  desktop/              ftdesktop: SDL3 실행 파일 (Windows)
  tool/                 fttool: 헤드리스 검증 도구 (Python 참조 구현과 결과 비교)
  android/              (5단계)
scripts/build-desktop.cmd
```

## 설계 원칙

- **8비트 인덱스 렌더링:** 원본처럼 640×480 8비트 프레임버퍼와 256색 팔레트로 그리고, 화면에 낼 때만 RGBA로 바꿉니다. 원본의 팔레트 페이드·팔레트 애니메이션·팔레트 재배치를 그대로 재현하기 위해서입니다.
- **원본 규칙을 그대로:** 리소스 조회(대소문자·끝 점 무시, SZDD 자동 해제), 맵 좌표·그리기 순서, color key, DirectDraw `Blt` 실패 동작(원본 영역 밖이면 그리지 않음)을 원본과 같게 구현합니다.
- **검증:** 각 기능은 Python 참조 구현(`tools/ftlib`)과 결과를 비교하고, Python 쪽은 원본 기계어 에뮬레이션과 대조합니다 (`tools/verify_rules.py`). 즉 엔진 → Python → 원본으로 검증이 이어집니다.
- **SDL3:** 계획서의 SDL2 대신 SDL3(3.4.22)을 씁니다. 2025년에 정식 출시된 현재 주력 버전이고 안드로이드 지원도 SDL3 중심입니다. CMake가 빌드 시 소스를 받아 정적 링크합니다.

## 빌드와 실행 (Windows)

필요: Visual Studio 2022 (C++), CMake (Android SDK의 `cmake\4.1.2` 또는 `3.31.6`, [BUILD.md](BUILD.md)), Ninja.

```bat
scripts\build-desktop.cmd            :: Release (Debug도 가능)
work\build\desktop\platform\desktop\ftdesktop.exe --data private/ft1 --map STAGE01
work\build\desktop\platform\desktop\ftdesktop.exe --data private/ft2 --map STAGE02          :: 배경 BMP를 기본으로 깖 (--no-bg로 끔)
```

조작 (현재 맵·유닛 뷰어 단계): 마우스 드래그·방향키 = 스크롤, PageUp/PageDown = 이전/다음 맵, Esc = 종료.
유닛은 맵 번호와 같은 번호의 `data\stage%03d.dat` 배치를 STAND 애니메이션으로 표시합니다 (`--no-units`로 끔).

글자를 그리려면 먼저 글꼴을 만듭니다 (Windows GDI 글리프를 뜸, 저장소에는 넣지 않음):

```sh
python tools/make_fonts.py                                   # fonts/ft1, fonts/ft2 (약 50초)
python tools/dialog_extract.py ft1 event01.dat > out/dlg.txt # 이벤트 대사만 뽑은 미리보기 스크립트
work\build\desktop\platform\desktop\ftdesktop.exe --data private/ft1 --map STAGE51 --dialog out/dlg.txt
python tools/dialog_extract.py ft2 event01.dat > out/dlg2.txt
work\build\desktop\platform\desktop\ftdesktop.exe --data private/ft2 --map STAGE25 --no-units --dialog out/dlg2.txt
```

글꼴 크기는 엔진이 쓰는 것만 만듭니다. 새 크기를 쓰는 기능을 넣으면 `make_fonts.py`의 목록(`SIZES`, `EXTRA_FONTS`)에도 넣고 글꼴을 다시 만들어야 합니다.
없는 크기를 쓰면 엔진이 "글꼴 파일이 없음" 오류를 냅니다. `fonts/`는 git에 없으므로, 목록이 바뀐 커밋을 받은 다른 PC에서도 다시 만들어야 합니다
(`--game ft2`로 한 게임만 만들 수 있고, 같은 Windows 글꼴이면 결과가 바이트까지 같습니다). 안드로이드 빌드는 `fonts/<게임>` 폴더를 통째로 넣습니다.

| 추가한 날 | 게임 | 글꼴·크기 | 쓰는 곳 |
|---|---|---|---|
| 2026-12-19 | FT2 | 바탕 기울임(`batang_bi`) 35·37·45·57 | 에피소드 제목 (op 3B, `FUN_004420b0`): "N일째" 45, 「이름」 630 ÷ 이름 길이 (최대 60) |

대화는 Enter·Space·오른쪽 클릭으로 넘깁니다.

이벤트 스크립트 실행 (클릭·아무 키 = 진행, Ctrl = 빨리 넘기기, 소리 포함):

```bat
work\build\desktop\platform\desktop\ftdesktop.exe --data private/ft1 --event 1
work\build\desktop\platform\desktop\ftdesktop.exe --data private/ft2 --event 1 --label guild
```

새 게임·불러오기와 전투 (이벤트가 끝나면 전투 입력):

```bat
work\build\desktop\platform\desktop\ftdesktop.exe --data private/ft1 --load 30   :: 원본 세이브 30 (1번 전투 시작)
```

- 아군 유닛 클릭 → 파란 칸으로 이동 (적이 붉은 칸이면 그 자리 공격) → 이동한 뒤 공격할 적이 있으면 적 클릭, 없으면 마우스 방향으로 방향을 정하고 클릭
- 오른쪽 클릭: 한 단계 취소, 대기 상태에서는 메뉴 (행동·마법·도구·턴 종료). F10 = 턴 종료, 방향키 = 방향 고르기
- 화면 확인용: `fttool render-battle <게임> <글꼴> <세이브> <out.bmp> C:31,20 C:28,19 C:27,19 …` (칸 클릭, `R:` 오른쪽, `m:n` 메뉴 n번)

경로가 다르면 환경 변수 `VCVARS`, `CMAKE_EXE`로 지정합니다.

창 (데스크톱): F4(원본 "전 화면 표시" 가속키)·맥 ⌃⌘F = 전체 화면 켜고 끄기, `--fullscreen` = 전체 화면으로 시작.
개발용 `FT_SHOT=<파일.bmp>`를 주면 시작 `FT_SHOT_MS`(기본 3000)ms 뒤 창에 낸 화면(확대 포함, 레터박스 여백 제외)을 한 번 저장합니다.
맥 빌드·실행은 [APPLE_PLAN.md](APPLE_PLAN.md) (`scripts/build-apple.sh macos`).

## 검증

```sh
python tools/compare_engine.py       # 엔진 결과를 Python 참조와 비교 (맵 렌더링, APD 컴파일·재생, 포즈 그리기)
python tools/verify_apdanim.py       # Python 애니메이션 참조 구현을 원본 기계어와 비교
python tools/compare_text.py         # 엔진 글자 출력을 실제 GDI 참조 구현과 비교 (Windows)
python tools/compare_event.py        # 이벤트 디코딩을 Python 파서와 비교, 모든 라벨 실행 (약 4분)
python tools/compare_audio.py        # WAV·OGG 디코딩 검증
python tools/compare_rules.py        # 엔진 전투 규칙을 원본 기계어(unicorn)와 직접 비교
python tools/compare_sprite.py       # FT2 유닛 스프라이트 생성을 원본 기계어(unicorn)와 직접 비교
python tools/compare_battle.py       # 전투 이동 범위·사거리·경로·커서를 원본 기계어(unicorn)와 직접 비교
python -m pytest tests               # test_engine.py 포함 (엔진이 빌드되어 있을 때)
```

글자 비교 결과: FT1 3,497개, FT2 4,261개 모두 불일치 0 (약 7초).

엔진·Python 비교 결과 (전체 실행 약 23분): 맵 140개, APD 컴파일 618개, 애니메이션 재생 1604개, 포즈 그리기 823개 모두 불일치 0.

맵 비교는 두 게임 모두 배경을 포함하며, 엔진과 Python 도구 모두 원본처럼 화면 팔레트 하나로 칠합니다 (예외 없음).

## 진행 상황

고치지 않은 화면 문제와 이어서 할 작업은 [KNOWN_ISSUES.md](KNOWN_ISSUES.md)에 정리했습니다.

| 항목 | 상태 |
|---|---|
| 리소스 파일 시스템, SZDD, BMP, 팔레트 재배치, 8비트 서피스 | 완료 |
| 맵 데이터·렌더링 (배경 포함) | 완료, Python과 픽셀 일치 |
| 데스크톱 창·프레임버퍼·스크롤 | 완료 (맵 뷰어) |
| APD 스프라이트·애니메이션 (컴파일러, 재생기, 반전 그리기, 팔레트 슬롯) | 완료. Python 참조와 일치, Python은 원본 기계어와 일치 |
| 필드 장면: 맵 위 유닛 표시 (스테이지 배치, 방향별 STAND) | 완료 (표시용. 이동·행동은 이후) |
| 한글 텍스트 (GDI 글리프 비트맵 글꼴, 테두리·그림자 스타일) | 완료. 대사 조각 FT1 3,469개·FT2 4,226개가 GDI 참조와 픽셀 일치 ([re/TEXT.md](re/TEXT.md)) |
| 대화창 FT1·FT2 (창 틀, 얼굴, 화자 이름, [C]/[S] 코드, FT2 반전 얼굴·ascent 줄 높이) | 완료 (미리보기 스크립트로 확인. 팔레트 목표/표시 구분은 VM 단계) |
| 이벤트 스크립트 VM (흐름·대기·대화·맵/유닛/오브젝트·걷기·카메라·페이드) | 1단계 완료: 디코딩·흐름 검증 ([re/EVENT_VM.md](re/EVENT_VM.md) "엔진 구현 상태"). 소리·전투·상점 명령은 기록만 |
| 전투 규칙: 난수, 레벨업(아군 마법 습득 포함), 물리 공격(크리티컬·회피·상태이상·속성·방향·높이), 마법 공통 피해, 경험치 | 완료 (`engine/game/rules.*`, 표 `tables.*`). 원본 기계어와 직접 비교: 난수 1,000·레벨업·물리·마법 각 10,000회 불일치 0, 아군 레벨업(마법 습득) 1,000회 불일치 0 |
| 전투 진행(턴·이동 범위·행동 선택), 특수 마법 46개, 적 AI, 전투 화면 | 다음 |
| 사운드: 효과음(WAV), BGM(CD 트랙 = MUSIC\TrackNN.ogg), BGM 페이드, 이벤트 명령 0E·0F·10·1B | 완료. WAV 181개 샘플 일치, OGG 51개 총 샘플 수 일치 ([re/SOUND.md](re/SOUND.md)). MIDI 재생은 미구현 (OGG가 모두 있어 불필요) |
| 세이브/로드, 진행 상태(유닛 50칸·변수·소지금·소지품·FT2 마을 블록), 새 게임, 유닛 배치 능력치, 아이템 주기 | 완료 (`engine/game/state.*`). 원본 세이브 12개 바이트 왕복 일치. 새 게임 → 전투 시작 자동 저장이 원본 save30.dat와 일치 (FT1은 난수 적 1명 제외) ([formats/SAVE.md](formats/SAVE.md)) |
| Win32 메뉴·다이얼로그 대체 UI | 예정 |
