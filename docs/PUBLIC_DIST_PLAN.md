# 공개 배포판 계획 (원본 게임 데이터를 사용자가 가져오는 방식)

2026-12-20 작성, 2026-12-21 결정 반영. 지금 배포본(`scripts/build-dist.cmd`)은 원본 게임 데이터·음성 패치·글꼴을 APK에 넣은
개인용입니다. 공개 배포판은 **엔진만 담은 APK**를 누구에게나 나눠 주고, 사용자가 **이미 가진 게임 데이터**를 앱에 가져오게 합니다.

> 법률 자문이 아닙니다. "APK에 넣지 않음" 판단은 일반적인 팬 이식(ScummVM 등) 관행을 따른 것입니다.

## 0. 결정 (2026-12-21)

| # | 질문 | 결정 |
|---|---|---|
| 1 | 가져올 원본 | 이용자가 가진 원본을 DOSBox(Win95)에서 돌리는 **이미지 묶음** 형식(하드디스크 이미지 + CD 이미지)과, 설치한 게임 폴더(PC 도구). 개발 확인은 `private/other-version/`의 묶음으로 함 |
| 2 | 앱 개수 | **FT1·FT2 따로** (지금처럼 두 APK) |
| 3 | 글꼴 | **Noto Sans KR**(`work/third_party/fonts/Noto_Sans_KR`, `python scripts/setup.py --noto`, SIL OFL 1.1)로 만든 글꼴을 APK에 넣음. 원본과 모양은 다름 |
| 4 | exe 자료 | **사용자의 Ft.exe에서 읽기** (이미지 안의 exe) |
| 5 | 음성 패치 | 이미지 묶음에 들어 있음 → 함께 가져옴 (따로 받을 것 없음) |
| 6 | 소스 공개 | 지금은 안 함. 공개할 때 그때 정리 (9절 메모) |
| 7 | 가져오는 길 | **두 길 모두 지원**: APK 단독(휴대폰에서 묶음을 꺼냄)과 PC 도구(PC에서 꺼낸 데이터를 휴대폰에 옮김). 가져오기 코드는 하나(C++)로 같이 씀 (3절) |

## 1. 이미지 묶음 조사 결과

### 1.1 구성

```
FT2_Win95_260819/                 (FT1_Win95_260819도 같은 구성)
  image.img                       하드디스크 이미지 330MB (FT1 236MB): MBR + FAT16 파티션 1개(LBA 63), 그 안에 게임 폴더만
  DosBox/CD/Audio.bin, Audio.cue  게임 CD 이미지 580MB (FT1 622MB): 트랙 1 데이터 + 트랙 2~ CD-DA 음악 (FT2 25곡, FT1 26곡)
  DosBox/autoexec.conf            실행 선택지 (아래 표)
  DosBox/info.txt, Settings.conf …  런처 설정
  DG_9xOpt/…/Game.txt, Game.reg   선택지마다 실행할 exe 경로와 레지스트리 (D:\FT\FTO_O.exe 등)
```

- 이미지에는 Windows 없이 **게임 폴더 하나**만 있습니다: FT2 `FT\`, FT1 `FTactics\`.
- 롱 파일 이름(VFAT)이 있지만 게임 파일은 8.3 이름이라 짧은 이름만 읽어도 됩니다.

### 1.2 게임 폴더와 실행 판본

| 게임 | 폴더 | 실행 파일 (O = 원본, D/N = 아래, V = 음성, FTD_ = 디버그용) | 판본별로 읽는 폴더 |
|---|---|---|---|
| FT2 | `BMP DATA Map Midi Save Sprite VDAT Wave` | `FTO_O FTO_N FtO_OV FTO_NV` + `FTD_*` + `FT2_EDIT` | O: `data\`, V: `vdat\` (이벤트·스테이지 등), N(재번역판): `.ndt` 글 자료 (`DATA\ITEM.NDT` 등 6개) |
| FT1 | `Bmp Data DatH EvntN EvntV Map Midi Save Sprite Wave` | `FTO_O FTO_D FTO_OV FTO_DV` + `FTD_*` + `FT1_EDIT`, `DG98Loader` | 이벤트: `evntn\`(음성 없음)·`evntv\`(음성), 자료: `data\`(원본 난이도)·`dath\`(D = 난이도 상향 패치) |

- **exe:** 원본 exe와 바이트 배치가 같고 몇 곳만 고쳤습니다.
  - FT2 `FTO_O`는 지금 기준(`private/ft2/backup/Ft.exe`)과 15바이트 차이 (실행 환경에 맞춘 몇 곳).
  - FT1 `FTO_O`는 `private/ft1/Ft.exe`와 49바이트 차이 (같은 종류 + 이벤트 폴더 경로).
  - 그래서 **지금 엔진의 원본 주소(`DAT_…`)가 그대로 맞습니다.** 4절의 exe 읽기는 이 판본들을 기준으로 합니다.
- **데이터:** 지금 `ft1/`·`ft2/`와 같습니다.
  - Bmp·Map·Sprite·Midi·Wave가 같습니다.
  - FT1 `EvntN` = 지금 `ft1/Data`의 이벤트 51개. FT1 `Data`에는 이벤트가 없습니다.
- **음성 패치:** 들어 있습니다.
  - `Wave\`에 음성 파일(FT2 2409개, FT1 1614개)이 지금 패치와 같습니다.
  - 음성용 이벤트(FT2 `VDAT`, FT1 `EvntV`)는 **지금 쓰는 패치와 판이 다릅니다.**
    - FT2: `VDAT`의 EVENT00~17이 지금 `private/ft2-voice-patch/Data`보다 300~700바이트씩 큽니다.
    - FT1: `EvntV` 51개 중 31개만 지금 패치와 같습니다.
  - 더 새 판으로 보입니다. 엔진의 음성 키 표(FT2 회상 장면 `ft2_flashback_voice`, 3차 38번)가 맞는지 다시 확인해야 합니다.
- **음악:** 게임 폴더에 OGG가 없습니다. CD-DA 트랙이 `Audio.bin`에 있습니다(44.1kHz 16비트 스테레오 원음). 지금 `MUSIC\TrackNN.ogg`가 이 트랙을 바꾼 것입니다.

## 2. 공개 APK에 넣을 것 / 뺄 것

| 항목 | 공개판 | 대신 |
|---|---|---|
| 게임 데이터·음성·음악 | **뺌** | 이미지 묶음에서 가져옴 (3절) |
| GDI에서 뜬 글꼴 (굴림·바탕) | **뺌** | Noto Sans KR로 만든 `.ftf` 넣음 (5절) + `OFL.txt` |
| exe에서 옮긴 대화상자·문자열 | **뺌** | 가져온 exe에서 읽음 (4절) |
| 원본 아이콘·게임 이름 | **뺌** | 자체 아이콘, 중립적인 이름 (6절) |
| 엔진, SDL3(zlib), stb_vorbis | 넣음 | 라이선스 고지 |

## 3. 가져오기

### 3.1 두 길

| | A. APK 단독 | B. PC 도구 |
|---|---|---|
| 사용자가 할 일 | 묶음 폴더를 휴대폰에 복사 → 앱에서 그 폴더 고르기 | PC 도구로 묶음을 꺼냄 → 나온 폴더(또는 ZIP)를 휴대폰에 복사 → 앱에서 고르기 |
| 꺼내는 곳 | 휴대폰 | PC |
| 휴대폰 공간 | 가져오는 동안 약 1.8GB (묶음 + 꺼낸 것), 묶음을 지우면 약 0.9GB | 약 0.9GB, BGM 압축 시 약 0.35GB |
| 옮기는 양 | 묶음 전체 약 0.9GB (FT2) | 꺼낸 데이터 0.35~0.9GB |
| BGM 압축 | 하지 않음 (APK 크기·시간) | 선택 (`--compress`, PC라 빠름) |

- **공통 코드:** 이미지(FAT16) 읽기, cue/bin 트랙 꺼내기, 판본 판별, 파일 목록 검증, 꺼내기를 C++ 한 곳(`platform/import/` 같은 곳)에 둡니다. 앱과 PC 도구가 같이 씁니다.
- **PC 도구:** 우리 코드만 든 Windows 명령줄 exe (`ftimport.exe <묶음 폴더> <출력 폴더> [--zip] [--compress]`). 공개판 APK와 함께 배포합니다. 데스크톱 `fttool import`도 같은 코드를 부릅니다(테스트용).
- **꺼낸 결과(공통 형식):** 게임 폴더 그대로 + `MUSIC/TrackNN.wav`(또는 `.ogg`) + 가져온 데이터 도장 파일(`ftimport.txt`: 판본·도구 판·파일 수·크기 합). 두 길의 결과는 같은 형식입니다.

### 3.2 앱의 가져오기 화면

1. 시작할 때 앱 저장소에 **올바른 데이터**(도장이 있고 필수 파일이 맞음)가 없으면 가져오기 화면을 띄웁니다. 있으면 바로 게임을 시작합니다.
2. "폴더 고르기" 하나로 받습니다. SAF 폴더 고르기(`ACTION_OPEN_DOCUMENT_TREE`)를 쓰고, 고른 폴더를 보고 알아서 가립니다.
   - `image.img`(+ `DosBox/CD/Audio.cue`·`Audio.bin`)가 있으면 이미지 묶음(A)으로 보고 꺼냅니다.
   - 도장 파일이나 게임 폴더(Bmp·Data·Wave…)가 있으면 꺼낸 데이터(B)로 보고 검증 후 복사합니다.
   - ZIP 파일 고르기(`ACTION_OPEN_DOCUMENT`)도 둡니다(B를 ZIP으로 옮긴 경우). 풀면서 복사합니다.
3. 판별·검증 (3.3) → 판본 고르기 (3.4) → 꺼내기·복사 (3.5) → 제목 화면.
4. 앞으로는 이 화면이 뜨지 않습니다. 사용자가 부르는 "다시 가져오기" 메뉴는 두지 않습니다 (2026-12-21 결정). 다시 뜨는 경우:
   - 데이터가 지워졌거나 망가졌을 때 (시작할 때 검사: 도장과 필수 파일 크기만 보므로 빠름).
   - 안드로이드 설정에서 앱 저장소를 지웠을 때 (세이브도 같이 지워지므로 안내 문구에 적음).
5. 다시 가져올 때 세이브(`Save\`)는 지우지 않습니다.

구성은 다음과 같이 합니다.
- **Java:** 얇은 가져오기 액티비티. SAF로 고르고, 파일을 `ParcelFileDescriptor`로 열어 fd를 네이티브에 넘깁니다.
- **네이티브(C++):** 이미지·CD를 `pread`로 직접 읽어 꺼냅니다. 큰 파일을 통째로 복사하지 않습니다.
- 끝나면 SDLActivity를 시작합니다.

### 3.3 판별·검증

- **FAT16 읽기(C++, 읽기 전용):** MBR → 파티션 → 루트 → 게임 폴더(`FT` / `FTactics`).
  - 스크래치 시험판(Python)으로 두 이미지 모두 꺼내 지금 데이터와 같음을 확인했습니다.
  - 데스크톱 `fttool`에도 넣어 테스트에 씁니다.
- **게임 판별:** 폴더 이름과 exe로 가립니다. FT1 앱에 FT2 묶음을 고르면 알려 줍니다.
- **꺼낸 데이터(B)도** 같은 표로 검증합니다. 도장의 도구 판이 앱보다 오래되어 형식이 다르면 PC 도구를 새로 받으라고 알립니다.
- **알려진 판본 표:** 엔진에 넣는 것은 exe 8종 + 에디터의 크기·해시와 필수 파일 목록(경로·크기)뿐입니다. 원본 내용은 들어가지 않습니다.
  - 모르는 exe면 "지원하지 않는 판본"으로 멈춥니다. 주소가 맞지 않을 수 있기 때문입니다.

### 3.4 판본 고르기

| 게임 | 선택지 | 기본 | 엔진 구성 |
|---|---|---|---|
| FT2 | 음성 있음 / 없음 | 있음 | 있음: `VDAT`를 `DATA` 위에 덧씌움 (`GameFS::add_overlay`, 지금 `FT_PATCH`와 같은 방식) |
| FT2 | 재번역판 | 나중 | `.NDT`를 읽는 곳 조사 필요 (P4) |
| FT1 | 음성 있음 / 없음 | 있음 | `EvntV` 또는 `EvntN`을 `Data` 위에 덧씌움 |
| FT1 | 난이도 상향 | 원본 | 상향: `DatH`를 `Data` 대신 |

- exe는 판본과 상관없이 `FTO_O`를 쓰면 됩니다(배치가 같음). 없으면 다른 `FT?_*`에서 고릅니다.
- 판본은 가져올 때 고릅니다. 나중에 바꿀 수 있게 할지는 P5에서 정합니다. 그래도 꺼낼 때 `EvntN`·`EvntV`·`DatH`·`VDAT`를 모두 두어, 판본은 덧씌우기 구성만으로 정해지게 합니다.

### 3.5 꺼내기·저장

- 꺼낼 곳: `getFilesDir()/game/`에 게임 폴더 그대로 (Save·편집기·디버그 exe는 뺌). FT2 약 300MB, FT1 약 215MB.
- **음악:** cue를 읽어 트랙 2~를 꺼냅니다.
  - **P1:** 원음 그대로 `MUSIC/TrackNN.wav`(또는 머리 없는 PCM + 길이 표)로 둡니다 (FT2 약 580MB, FT1 약 620MB). 엔진 BGM이 WAV/PCM을 스트리밍하도록 합니다. 지금은 OGG만 읽습니다.
  - **압축(PC 도구만):** `--compress`면 Vorbis(OGG)로 바꿉니다 (지금 `MUSIC/TrackNN.ogg`와 같은 형식: 음악이 FT2 약 580MB → 약 60MB, FT1 약 620MB → 약 55MB). 인코더는 PC 도구에만 넣고 APK에는 넣지 않습니다. 엔진은 `.wav`와 `.ogg`를 모두 읽습니다.
  - 합계 저장 공간: FT2 약 0.9GB, FT1 약 0.85GB. 안내 화면에 미리 알립니다.
- 끝나면 "가져온 데이터 도장"(판본·파일 수·크기 합)을 남깁니다. 실패하면 반쯤 꺼낸 폴더를 지웁니다. 진행 막대는 `draw_progress`를 다시 씁니다.
- 이미지 안 `Save\`의 세이브는 가져오지 않습니다 (묶음 배포자가 넣어 둔 것).

## 4. exe에서 읽기

엔진 안의 원본 유래 자료를 가져온 exe에서 읽도록 바꿉니다.

1. **목록 만들기:** 엔진에서 exe 유래 자료를 표로 만듭니다 (파일·줄·원본 주소).
   - `dialog_res_ft1.inc`·`dialog_res_ft2.inc` (대화상자 템플릿, 약 35KB).
   - 소스의 CP949 문자열 약 400줄 (상태 이름, 스테이지 이름, 안내 글 등).
   - `DAT_…` 주석이 달린 표 (마법·연출 시각표 등).
2. **화면에 나오는 글 → exe에서 읽기.**
   - 대화상자·메뉴: PE 리소스를 읽는 C++ 리더를 만듭니다. 지금 `tools/pe_resources.py`·`gen_dialogs.py`가 하는 일입니다.
   - 문자열: 판본 기준 가상 주소 표(이름 → 주소·길이)로 `.data`/`.rdata`에서 읽습니다. 근거는 `work/extracted/re/*/strings.tsv`입니다.
3. **규칙 숫자(마법 계수, 시각표 등):** 동작 사양이므로 엔진에 남길지 항목별로 정합니다. 남기지 않을 것은 2와 같이 주소로 읽습니다.
4. **확인:**
   - 새 리더 결과가 지금 `.inc`·문자열과 같은지 테스트로 비교합니다.
   - FT1·FT2 전체 진행(`fttool playthrough`)과 기존 테스트가 exe에서 읽은 자료로 통과하는지 봅니다.
5. 개인판(지금 APK)도 같은 코드를 씁니다. 개인판 자산에도 exe를 넣습니다(`private/ft2/backup/Ft.exe`, `private/ft1/Ft.exe`).

## 5. 글꼴 (Noto Sans KR)

> P6에서 바뀜: APK의 바탕·바탕체는 Noto Serif KR, PC 도구로 꺼내면 그 PC의 원본 글꼴로 만든 글꼴을 씀 (아래 P6 결과).

- 원본은 GDI 글꼴(FT1 굴림체·바탕체, FT2 바탕)이고, 엔진은 크기별 비트맵 `.ftf`(예: `batang_b_12.ftf`)를 씁니다.
- **만들기:** `tools/make_fonts.py`의 FreeType판을 만듭니다. Pillow `ImageFont` 또는 freetype-py를 씁니다.
  - 지금 `work/fonts/ft?`의 파일 이름·크기 목록을 그대로 따릅니다.
  - Noto Sans KR 정적 굵기(Regular/Bold)로 같은 이름의 `.ftf`를 만들어 `work/fonts-pub/ft?`에 둡니다. 생성물은 git 제외, OFL 고지와 함께 APK에 넣습니다.
- **폭 맞추기:** 글 상자·창 배치가 원본 글자 폭에 맞춰져 있습니다.
  - 고정폭(굴림체 등)은 advance를 원본 값(반각 = 크기/2, 전각 = 크기)으로 강제하고 글리프를 가운데 둡니다.
  - 가변폭(바탕)은 원본 `.ftf`의 advance를 쓸지, Noto 값을 쓸지 화면으로 비교해 정합니다.
  - 높이·기준선(`cy`, `otmAscent`)은 원본 값을 씁니다.
- **확인:**
  - 대사 창·유니트 일람·상점·정보 창·마을 이름 등 글 많은 화면을 지금 글꼴과 나란히 그려 넘침·잘림을 봅니다.
  - 글꼴에 따라 결과가 바뀌는 테스트는 따로 표시합니다.
  - 마지막으로 기기에서 직접 봅니다.

## 6. 앱 (FT1·FT2 따로)

| 항목 | 공개판 |
|---|---|
| 빌드 변형 | 지금 `ft1`/`ft2`에 "자산 없음" 축을 더함 (예: `ft1Pub`, `ft2Pub`). 개인판 빌드는 그대로 |
| 패키지 | 개인판(`org.ftport.ft1`/`ft2`)과 다르게 (예: `org.ftport.pub.ft1`/`ft2`) → 한 기기에 함께 설치 가능 |
| 이름·아이콘 | 원작 이름·아이콘을 쓰지 않음 (예: "FT1 Port" / "FT2 Port", 자체 아이콘). 설명에 "Farland Tactics 1/2 데이터 필요" |
| 서명 | 공개용 새 키 (개인 키와 따로, 백업 필수) |
| 크기 | 엔진 + SDL + Noto 비트맵 글꼴만 → 수십 MB 예상 |
| 배포본 | `build-dist.cmd pub` (또는 `ft1pub`/`ft2pub`) → `work\dist\pub\`: APK 2개 + `ftimport.exe` + 사용법(두 길) + 고지 |
| 세이브 | 개인판에서 옮길 때는 지금 `backup`/`import` 폴더 방식을 그대로 씀 (공개판 패키지 경로) |
| 고지 | 앱 안 "정보": SDL3(zlib), stb_vorbis, Noto Sans KR(OFL), 비공식 팬 이식, 원작사와 관계없음, 데이터 미포함 |

## 7. 단계

| 단계 | 할 일 | 확인 |
|---|---|---|
| **P1 가져오기 바탕** | 공통 C++ 가져오기 코드: FAT16 리더 + cue/bin 트랙 읽기 + 판본 판별 표 + 도장. `fttool import <묶음 폴더> <출력>` | 두 묶음을 꺼낸 결과가 지금 `ft1/`·`ft2/`와 같음 (테스트). 엔진이 꺼낸 폴더로 전체 진행 |
| **P2 판본·음악·PC 도구** | 덧씌우기 구성(음성/난이도), BGM의 WAV 스트리밍, PC 도구 `ftimport.exe`(ZIP 출력, OGG 압축). 새 음성 이벤트판에서 FT2 회상 음성(38번) 다시 확인 | 음성 있음/없음, 난이도 상향으로 진행. WAV·OGG 음악 재생. PC 도구 결과로 엔진 진행 |
| **P3 exe 읽기** | 4절 | `.inc`·문자열 일치 테스트, 전체 진행 |
| **P4 글꼴** | 5절 (결과는 아래 P4 결과) | 화면 비교, 기기 확인 |
| **P5 안드로이드 공개 변형** (결과는 아래 P5 결과) | 자산 없는 변형, 가져오기 액티비티(SAF·fd, 묶음·꺼낸 폴더·ZIP 가리기), 시작 시 데이터 검사, 진행 막대, 이름·아이콘·패키지·키·고지, `build-dist` | 깨끗한 에뮬레이터에서 두 길 모두: 설치 → 묶음 폴더(A) / PC 도구 결과 폴더·ZIP(B) 고르기 → 새 게임 → 1장 전투 → 다시 시작해도 가져오기 화면 없음. 일부러 파일을 뺀 묶음은 오류 안내 |
| **P6 글꼴** (결과는 아래 P6 결과) | PC 도구가 이용자 PC의 원본 글꼴(GDI)로 `.ftf`를 만들어 넣고 엔진이 먼저 씀. APK 바탕 계열은 Noto Serif KR | 개인판 글꼴과 바이트 비교, 망가진 글꼴은 안 씀 |
| **P6b 앱에서 원본 글꼴** (결과는 아래 P6b 결과) | 묶음(A)을 고를 때 같은 폴더의 gulim.ttc·batang.ttc로 앱이 FreeType으로 `.ftf`를 만듦 (GDI 흉내) | 비트맵 크기는 GDI와 바이트 비교, 나머지는 목록·높이·너비 비교 |
| **P7 마무리(선택)** | FT2 재번역판(`.NDT`), 묶음 대신 낱개 파일 고르기 | |

P1~P4는 데스크톱(`fttool`)으로 먼저 만들고 확인한 뒤 P5에서 안드로이드에 붙입니다.

### P1 결과 (2026-12-21 완료)

- 코드:
  - [engine/core/fatimage.h](../engine/core/fatimage.h): FAT16 리더. `Source`를 통해 읽으므로 안드로이드는 fd로 바꿔 끼웁니다.
  - [engine/core/import.h](../engine/core/import.h): 판본 판별, 꺼내기, cue/bin 트랙 → `MUSIC/TrackNN.wav`, 도장 `ftimport.txt`, `check_imported`.
  - 판본 표 [engine/core/import_table.inc](../engine/core/import_table.inc): `tools/gen_import_table.py`로 생성합니다. 경로·크기·CRC만 들어 있습니다.
- 명령: `fttool import <묶음 폴더> <out> [ft1|ft2]`, `fttool import-check <dir>`. PC에서 각 3~4초가 걸립니다. FT2 4204개 880MB, FT1 3357개 836MB입니다.
- 확인 ([tests/test_import.py](../tests/test_import.py)):
  - 꺼낸 파일이 Python 리더 결과와 같고, 지금 데이터와 겹치는 파일(FT2 1666개, FT1 1474개)도 모두 같습니다.
  - 검사가 망가진 데이터를 잡고, 다른 게임을 고르면 아무것도 남기지 않습니다.
  - 꺼낸 폴더로 돌린 전체 진행이 지금 데이터와 같습니다 (FT2 18스테이지, FT1 50스테이지. FT1은 `EvntN`을 `Data`로 덧씌움).
- 음악:
  - FT2 25트랙은 지금 OGG와 샘플 수까지 같습니다.
  - FT1 26트랙은 지금 OGG(다른 CD 추출본)보다 트랙마다 1~5초 짧습니다. 앞뒤 무음 차이로 보이며, 이미지 쪽 트랙은 소리로 시작해 무음으로 끝납니다.
  - PCM은 리틀엔디언입니다.
- P2에서 처리: WAV 음악 재생, FT1 이벤트 폴더 덧씌우기 (아래).

### P2 결과 (2026-12-21, 판본·음악 부분)

- **판본 구성** (`apply_import_overlays`): 가져온 폴더(도장 있음)면 `ftoptions.txt`(`voice 1`/`hard 0`, 없으면 음성 있음·원본 난이도)대로 덧씌웁니다.
  - FT1: `DatH`(난이도 상향) → `Data`, 그 위에 `EvntV`(음성) 또는 `EvntN` → `Data`.
  - FT2: 음성이면 `VDAT` → `DATA`. `VDAT`는 `DATA`와 이벤트 18개만 다릅니다.
  - `GameFS::add_overlay(dir, prefix)`로 폴더 이름이 달라도 덧씌웁니다. fttool은 환경 변수 `FT_IMPORT="voice=0,hard=1"`로 바꿔 시험하고, `fttool fs-which`로 실제로 읽히는 파일을 봅니다.
  - 가져온 폴더가 아니면(개인판) 지금처럼 `ft?-voice-patch`를 씁니다.
- **음악:** BGM이 `MUSIC/TrackNN.ogg`가 없으면 `TrackNN.wav`를 파일에서 조금씩 읽어 재생합니다(`WavStream`). FT2 EVENT01의 한 번만 재생되는 곡이 OGG와 같은 때 끝납니다.
- **새 판 음성 이벤트 (FT2 `VDAT`):** shinvee 0.9v보다 음성이 더 붙은 판입니다.
  - EVENT02·05·06·07·08·11·16에 음성 1~10개가 더 있습니다.
  - EVENT07 회상 음성 `stage07\outdoor\41~49`도 스크립트가 직접 틉니다.
  - 그래서 엔진 보정(`ft2_flashback_voice`)은 그 음성이 스크립트에 없는 EVENT07에만 씁니다.
  - EVENT03 밀린 음성(`fix_patch_voice`)은 두 판의 음성 목록이 같아 그대로 둡니다.
  - 새 판이 참조하는 음성 파일은 모두 `Wave`에 있습니다.
- **확인:** 판본 4가지(FT1 음성 있음/없음 × 난이도) 전체 진행, FT2 음성 있음/없음 전체 진행. 음성 없음은 지금 데이터와 출력이 같습니다.

### P2 결과 (2026-12-21, PC 도구 부분)

- **`ftimport.exe`** ([platform/importer/main.cpp](../platform/importer/main.cpp)): `ftimport <묶음 폴더> [<출력>] [--wav] [--folder] [--ft1|--ft2] [--quality 0~1]`.
  - 기본은 음악 OGG 압축(Vorbis 품질 0.5, 트랙마다 스레드) + store ZIP 하나입니다.
  - 출력을 주지 않으면 묶음 옆에 `<묶음 이름>-data.zip`을 만듭니다.
  - 인자 없이 실행하거나 폴더를 exe에 끌어다 놓으면 경로를 묻고, 끝나면 엔터를 기다립니다.
  - FT2 기준 약 8초, 345MB입니다.
- **배포:** C 런타임을 정적으로 링크해 `KERNEL32.dll`에만 의존합니다. 가져오기 코드(`fatimage`·`import`·`gamefs`·`szdd`)는 소스를 직접 넣었습니다.
- **libogg 1.3.5·libvorbis 1.3.7 (BSD):** FetchContent로 소스를 받아 PC 도구에만 빌드합니다(APK에는 없음). 배포본에 두 라이브러리의 `COPYING`을 함께 넣어야 합니다 (P5).
- **ZIP:** 압축 없는 store ZIP이고, ZIP64는 쓰지 않습니다 (4GB 미만).
  - 앱 쪽 풀기 `extract_store_zip`은 CRC를 확인하고, `out.part`에 푼 뒤 바꿉니다.
  - 다른 프로그램으로 압축(deflate)한 ZIP은 "PC 도구로 만든 ZIP을 쓰세요"라는 오류를 냅니다.
  - 도장 검사는 음악으로 `.wav`와 `.ogg`를 모두 받습니다.
- **확인:**
  - PC 도구 ZIP → `fttool import-zip`으로 풀면 검사를 통과합니다.
  - OGG가 원음과 샘플 수까지 같습니다 (FT1 26트랙).
  - Python `zipfile`로도 읽히고, 망가진 ZIP은 CRC 오류로 아무것도 남기지 않습니다.
  - `--folder --wav`, 다른 게임 지정도 확인했습니다.
- **남은 것 (P5):** 앱에서 꺼낸 폴더(B, ZIP이 아닌 폴더)를 SAF로 복사하는 일은 안드로이드 쪽에서 합니다.

### P3 결과 (2026-12-21)

- **exe 읽기 바탕:**
  - [engine/core/pe.h](../engine/core/pe.h): 32비트 PE 리더(가상 주소의 바이트, 리소스)와 UTF-16 → CP949 변환입니다.
  - 변환 표 `cp949_table.inc`(17,048쌍)는 `tools/gen_cp949_table.py`로 만든 표준 CP949 표이며, exe에서 옮긴 자료가 아닙니다.
  - [engine/game/exetext.h](../engine/game/exetext.h): 게임 폴더의 `Ft.exe`를 읽어 둡니다. `EventScene`을 만들 때와 fttool·데스크톱 시작 때 읽습니다.
- **문자열 (394곳):** 소스의 CP949 글을 `XS(FT1 주소, FT2 주소, 길이[, FT2 길이])`로 바꿨습니다.
  - 지금 게임의 exe에서 그 주소의 바이트를 읽습니다. 주소 0은 그 게임 exe에 없는 글입니다.
  - 표(상태 이름, 스테이지·BGM 이름, 머리글 등)는 `const ExeStr`로 두어, exe를 읽기 전(정적 초기화)에 바뀌지 않게 했습니다.
  - 생성기 `tools/gen_exe_text.py`가 소스의 글을 `private/ft1/Ft.exe`·`private/ft2/backup/Ft.exe`의 `.data`/`.rdata`에서 찾아 바꿨습니다. 못 찾은 글(엔진이 더한 글, Windows 글 "예(&Y)"·"확인" 등)은 그대로 둡니다.
  - 못 읽으면 빈 글이 되고 stderr에 남깁니다. 시험용 `FT_EXETEXT_STRICT=1`(멈춤), `FT_EXETEXT_LOG=<파일>`(기록)이 있습니다.
- **메뉴:** 메뉴 글은 RT_MENU 103에서 명령 번호로 찾습니다(`exetext::menu_item(top, cmd)`). FT2 [맵]은 항목이 [표시(&D)] 아래에 있어 하위까지 찾습니다. 엔진의 메뉴 구성(FT1식)은 그대로입니다.
- **대화상자:** `dialog_res_ft1.inc`·`dialog_res_ft2.inc`를 지웠습니다.
  - `win32ui.cpp`가 RT_DIALOG를 실행 중에 읽습니다(엔진이 쓰는 FT1 15개, FT2 21개).
  - 엔진의 글 고침(FT1 "방구" → "방어구", FT2 장비 쪽 이름표)도 실행 중에 적용합니다. `tools/gen_dialogs.py`는 이 고침 표와 대화상자 목록의 기준으로 남깁니다.
- **남긴 것:** 규칙 숫자(`DAT_…` 표: 마법 계수, 시각표 등)는 동작 사양이라 엔진에 남겼습니다.
- **FT2에서 바뀐 것 (원본대로):** FT2가 지금까지 FT1 글을 쓰던 곳이 FT2 exe의 글이 됐습니다.
  - 안내 글 10곳: 턴 종료 확인, 이동할 곳, 공격할 상대, 방향 지정, "턴%d", 아이템 머리글, 세이브·로드 안내, 덮어쓰기 확인.
  - 메뉴 글: FT2 exe의 글(예: "전체 맵(V)", "마법을 건다(&C)")이 됩니다.
  - 마법 확인 도움말은 엔진 글에 오타("쓰니까")가 있었습니다. 이제 exe 글(FT1 "씁니까?", FT2 "겁니까?")을 씁니다.
- **확인:**
  - [tests/test_exetext.py](../tests/test_exetext.py): `fttool exe-dump`로 본 대화상자(템플릿·컨트롤 전부)와 엔진이 찾는 메뉴 글이 Python 파서 결과와 같습니다 (FT1·FT2).
  - 바꾸기 전 소스 글과 exe에서 읽은 바이트가 394곳 모두 같습니다.
  - `FT_EXETEXT_STRICT=1`로 전체 테스트(전체 진행 포함)를 돌려 못 읽은 글이 없습니다.
- **APK:** 자산에 `game/Ft.exe`를 넣습니다. `scripts/build-dist.cmd [ft1|ft2|all] [출력 폴더]`로 출력 폴더를 고를 수 있습니다. 이 단계 작업판은 `work/dist2/`에 만듭니다 (아직 데이터가 든 개인판 구성).
- **소스 공개 시 남은 것:** 소스 주석에 원본 글이 한국어로 남아 있는 곳이 있습니다 (9절).

### P4 결과 (2026-12-21)

- **생성기** [tools/make_fonts_noto.py](../tools/make_fonts_noto.py): Noto Sans KR 정적 글꼴(Pillow FreeType)로 `work/fonts-pub/ft?`에 원본과 같은 이름·크기의 `.ftf`를 만듭니다. 각 폴더에 `OFL.txt`를 함께 둡니다. 생성물은 git에서 제외합니다.
  - 원본 `.ftf`는 읽지 않습니다. 글자 목록은 `make_fonts.py`와 같습니다 (KS X 1001 기호·한글 + 게임 이벤트에 나오는 글자).
  - FT1 약 3,400자 × 37파일, FT2 × 31파일이며, PC에서 약 13초가 걸립니다.
- **칸 규칙** (원본 GDI 값과 같게 맞춤):
  - 줄 높이 = 요청 높이(1이면 2), 기준선 = floor(높이 × 0.86 + 0.4). 모든 파일에서 원본 헤더와 같습니다.
  - 고정폭(FT1 굴림체·바탕체): 반각 = ceil(높이/2) + 1, 전각 = 2 × ceil(높이/2) + 1. 모든 글자에서 원본 폭과 같습니다.
  - 가변폭(FT2 바탕, UI 굴림): 한글·자모·한자 = 줄 높이 + 굵게, 그 밖의 글자는 Noto 폭입니다. 그래서 영문·기호 폭은 원본과 다릅니다.
  - 칸 밖으로 나오는 글리프는 칸에 맞게 조금 줄입니다: 영문 아랫부분(g·j·p·q·y)·괄호·그리스 문자는 세로로, 고정폭 반각보다 넓은 M·W·%·@는 가로로 줄입니다.
- **모양:**
  - 굵게(700)는 크기 20 이하에서 SemiBold, 그보다 크면 Medium입니다. Bold는 원본(GDI 합성 굵게)보다 훨씬 굵었습니다. 보통(400, 메뉴)은 Regular입니다.
  - 기울임은 기준선 기준으로 기울입니다(0.22). 1비트 변환 문턱은 110입니다.
- **확인:**
  - 대사 창, 메뉴(FT1 전투·FT2 마을), 크기별 견본(12~60)을 원본 글꼴과 나란히 그려 넘침·잘림이 없음을 봤습니다.
  - [tests/test_fonts_pub.py](../tests/test_fonts_pub.py)는 `fonts-pub`이 있을 때만 돕니다. 파일·글자 목록·헤더가 같은지, 고정폭 폭이 같은지, 글리프가 칸 안에 있는지, 엔진이 그 글꼴로 대사 화면을 그리는지 봅니다.
  - 기존 테스트는 원본 글꼴(`fonts`)로 그대로 돌고, 글꼴에 따라 결과가 바뀌는 테스트는 따로 없습니다.
- **빌드:**
  - APK: `-PftFonts=fonts-pub`면 Noto판을 넣습니다. 자산 경로(`work/fonts/ft?`)는 같고, `OFL.txt`도 들어갑니다.
  - `scripts/build-dist.cmd [ft1|ft2|all] [출력 폴더] [글꼴 폴더]`. 작업판은 `scripts\build-dist.cmd all dist2 fonts-pub`로 만듭니다.
- **남은 것:** 기기에서 직접 보기. 앱 정보 화면의 OFL 고지는 P5에서 넣습니다.

### P5 결과 (2026-12-21)

- **빌드 변형:** `ft1pub`·`ft2pub` (같은 `game` 축에 둠, 개인판 `ft1`·`ft2`는 그대로).
  - 패키지 `org.ftport.pub.ft1`/`ft2`, 이름 "FT1 Port"/"FT2 Port", 자체 아이콘 ([tools/make_pub_icon.py](../tools/make_pub_icon.py)).
  - 자산은 `fonts-pub`(Noto, `OFL.txt` 포함)와 `app.txt`뿐입니다. APK는 약 14MB입니다.
  - 서명은 공개용 새 키(`pub.jks`, git 제외)입니다. 서명 설정은 제품 변형마다 둡니다 (빌드 형식에 두면 변형 설정을 덮음).
- **가져오기 공통 코드:** `import_picked`(core/import.h)는 고른 폴더의 파일 목록을 받아 이미지 묶음·꺼낸 폴더(`ftimport.txt`)·ZIP을 가려 가져옵니다.
  - 꺼낸 폴더·ZIP은 `out.new`에 만들어 `check_imported`로 게임·파일을 검사한 뒤에만 기존 데이터와 바꿉니다.
  - 데스크톱 `fttool import-picked`가 같은 코드를 부릅니다 (테스트).
  - 안드로이드는 SAF 문서를 `ParcelFileDescriptor.detachFd()`로 받아 `open_fd_source`(pread)로 읽습니다. 큰 파일을 복사하지 않습니다.
- **앱:**
  - `FtActivity`(SDLActivity 상속)는 폴더(`ACTION_OPEN_DOCUMENT_TREE`)·파일(`ACTION_OPEN_DOCUMENT`) 고르기, 폴더 목록, fd 열기만 합니다.
  - 고르기는 비동기입니다. 고르는 동안 SDL 스레드가 이벤트를 계속 처리해야 앱이 돌아올 때 화면(EGL)이 되살아납니다. 처음에는 JNI에서 기다리게 했는데 화면이 검게 남았습니다.
  - 가져오기 화면 ([engine/game/import_screen.h](../engine/game/import_screen.h))은 엔진 글꼴(Noto)로 그립니다. 안내, 판본 선택(대사 음성, FT1 난이도 상향), 폴더·ZIP 고르기, 정보(고지), 끝내기, 진행 막대(뒤로 가기 = 멈춤)가 있습니다.
  - 시작할 때 `check_imported`가 실패하면 이 화면을 띄웁니다. 망가진 경우 이유와 "세이브는 그대로 있습니다"를 보입니다.
  - 자산 풀기는 자산에 게임 데이터가 없으면 `game/`을 지우지 않습니다.
- **판본 바꾸기:** 가져올 때만 고릅니다. 바꾸려면 앱 저장소를 지우고 다시 가져옵니다 (README에 적음, "다시 가져오기" 메뉴 없음 결정에 따름).
- **배포본:** `scripts\build-dist.cmd pub dist2` → `work\dist2\pub\`
  - `FT1Port-1.0.1.apk`, `FT2Port-1.0.1.apk`, `ftimport.exe`, `README.txt`(두 길 안내), `NOTICE.txt`(SDL3·stb_vorbis·Noto OFL·libogg·libvorbis 전문, [tools/make_notice.py](../tools/make_notice.py)), `SHA256.txt`.
- **확인:**
  - 테스트: `import-picked`로 묶음 폴더(위 폴더를 골라도 됨)·꺼낸 폴더·ZIP이 든 폴더, 다른 게임(기존 데이터 그대로), 빈 폴더를 봅니다. `render-import`로 화면을 그려 봤습니다.
  - 깨끗한 에뮬레이터(Pixel 7, API 34):
    - FT2 Port: 묶음 폴더(A) → 약 5초 만에 꺼냄 → 제목 화면(FT2 exe 글) → 새 게임 오프닝. 다시 시작하면 가져오기 화면 없이 제목 화면입니다. 릴리스 APK로도 같습니다.
    - FT1 Port: PC 도구 ZIP(B, 270MB) → 약 3초 → 제목 화면(FT1 exe 글).
    - `Ft.exe`를 지우면 다음 시작 때 이유와 함께 가져오기 화면이 나옵니다. FT1 앱에서 FT2 묶음을 고르면 "다른 게임의 데이터"라고 알립니다.
- **남은 것:** 실기기 확인. 저장 공간이 모자랄 때의 안내(쓰기 실패 문장으로만 알림).

### P6 결과 (2026-12-21)

- **계기:** 후보 글꼴(나눔고딕·나눔스퀘어·나눔바른고딕 옛한글·Pretendard·원주체·Noto Serif KR·나눔명조)을 원본 비트맵과 겹침 점수·화면으로 비교했습니다.
  - 고딕은 Pretendard가 Noto Sans와 거의 같고(한글이 같은 Source Han 계열), 나머지는 더 멀었습니다.
  - 바탕(명조)은 Noto Serif KR이 가장 가까웠습니다 (나눔명조는 근소하게 2위).
  - 그래도 원본과는 차이가 있어, 원본 글꼴을 쓸 수 있는 PC 길(B)에서는 원본 글꼴로 만들기로 했습니다.
- **PC 도구 원본 글꼴:** `game/fontgen`이 `tools/make_fonts.py`와 같은 GDI 렌더링을 C++로 합니다.
  - 글자 목록은 꺼낸 폴더의 모든 `event*.dat`(EvntV·EvntN·VDAT 포함)에서 뽑습니다.
  - `ftimport`가 꺼낸 뒤 `fonts/`(`.ftf` + `fonts.txt` 목록)를 만듭니다. FT1 37개·FT2 31개, 약 11MB, 15초 안쪽입니다.
  - 글꼴 파일은 넣지 않고 그 PC의 Windows가 그린 비트맵만 넣습니다. `Ft.exe`처럼 이용자의 것에서 만듭니다.
  - 굴림·바탕이 없는 PC(한국어 추가 글꼴 미설치)는 알리고 글꼴 없이 꺼냅니다. `--no-fonts`로 뺄 수 있습니다.
- **엔진:** `imported_fonts(game)`이 `fonts.txt`의 파일이 모두 그 크기로 있으면 그 폴더를 씁니다 (`fttool fonts-which`). 아니면 앱 글꼴입니다.
  - 꺼낸 폴더·ZIP 고르기는 `fonts/`를 그대로 옮기고, 묶음(A) 가져오기는 글꼴이 없어 앱 글꼴을 씁니다.
- **APK 글꼴:** 바탕·바탕체 → Noto Serif KR (14px까지 Bold, 16px부터 SemiBold, 작은 크기에서 가는 획이 끊기지 않게). 굴림·굴림체는 Noto Sans KR 그대로입니다.
  - `work/fonts-pub/ft?/OFL-NotoSerifKR.txt`, NOTICE·정보 화면·README에 반영했습니다.
- **확인:**
  - `fttool font-gen` 결과가 개인판 `work/fonts/ft1`·`ft2`(Python GDI)와 모든 파일이 바이트까지 같았습니다.
  - `ftimport`로 FT1 묶음을 꺼낸 `fonts/`도 개인판과 같았습니다 (테스트).
  - 글꼴 파일 하나를 바꾸거나 지우면 쓰지 않습니다 (테스트).
  - FT2 대사 창을 Noto Serif로 그려 원본과 나란히 봤습니다.

### P6b 결과 (2026-12-21)

- **계기:** 휴대폰에서 묶음을 바로 고르는 길(A)도 원본 글꼴로 보고 싶다는 요청. 글꼴 파일은 배포할 수 없으니 이용자가 PC의 `C:\Windows\Fonts\gulim.ttc`·`batang.ttc`를 고르는 폴더에 같이 넣습니다.
- **렌더링:** `game/fontgen_ft`가 FreeType 2.13.3(FTL, CMake FetchContent, 안드로이드는 Gradle이 `.sdl/freetype`에 받음)으로 GDI 결과를 흉내 냅니다. 규칙은 Python(freetype-py) 시제품을 GDI `fonts/`와 비교해 정했습니다.
  - 크기: CreateFont 높이 = 칸 높이 → ppem = 높이 × unitsPerEm / (winAscent + winDescent), 최소 2 (크기 1은 GDI도 2px).
  - 굴림·바탕에 든 비트맵(11~25px)이 있으면 그것, 없으면 모노 힌팅 외곽선. 기울임은 비트맵을 쓰지 않고 외곽선을 1/3 기울입니다 (+1/8픽셀).
  - 굵게: 오른쪽 1픽셀 덧칠, 너비 +1. GDI는 ppem 51 이상에서 외곽선 굵게로 바뀌어 2픽셀 덧칠로 가깝게 했습니다 (비례폭은 너비 +0).
  - 고정폭(굴림체·바탕체): 두 바이트 글자 너비 = 'A' × 2 (19px 비트맵 너비가 GDI와 다른 것을 맞춤).
- **비교 (68개 파일):** 칸 높이·기준선·글자 목록은 모두 같습니다.
  - 비트맵 크기(굴림 12·16, 굴림체 12~24, 바탕 12~24)는 바이트까지 같습니다. 대사·메뉴 크기가 여기에 듭니다.
  - 굵게 26~48px는 픽셀 차이 0.5~4%, 기울임은 4~10%, 57·60px 굵게는 획 두께 때문에 20~30%입니다 (모양은 같아 보임).
  - 너비는 바탕 57·60px 굵게에서만 약 3% 다릅니다.
  - FT2 대사 화면은 GDI 글꼴과 픽셀까지 같았고, 큰 글씨 장면만 몇 픽셀 달랐습니다.
- **가져오기:** `make_fonts_picked`가 가져오기 뒤에 고른 파일(3단계 안쪽, `gulim*`·`batang*`의 `.ttc`·`.ttf`)로 `game/fonts`를 만듭니다. 1~2초 걸립니다.
  - PC 도구가 만든 `fonts/`가 이미 있으면 그대로 둡니다. 실패·취소하면 앱 글꼴을 씁니다 (가져오기는 끝남). 글꼴 파일은 남기지 않습니다.
  - 가져오기 화면·정보·README·NOTICE에 안내와 FreeType 고지를 넣었습니다. 가져오기 화면에서 알림이 안내 문장 위에 겹쳐 찍히던 것도 고쳤습니다.
- **도구·테스트:** `fttool font-gen-ttf`, `import-picked`가 "fonts made"를 출력합니다. `tests/test_fontgen_ft.py`, `test_import.py`(묶음 + 글꼴 파일 고르기).

## 8. 남은 확인

- FT2 재번역판의 `.NDT`를 exe가 어디서 읽는지 (P6).
- FT1 `DatH`가 `Data`와 다른 5개 파일 (난이도 상향 내용).
- 음성 이벤트 새 판(`VDAT`·`EvntV`)이 엔진에서 문제없는지: 전체 진행 + 음성 재생.
- 다른 판본 묶음(날짜가 다른 배포판)이 있을 수 있음 → 판별 표를 늘릴 수 있게.

## 9. 소스를 나중에 공개한다면 (메모)

정리할 것:
- `docs/re/*_resources.md` 등 원본 리소스 덤프.
- `dialog_res_*.inc` (4절에서 없어짐).
- 원본 아이콘(`app/src/ft?/res`).
- 원본 데이터가 있어야 하는 테스트.
- 위 파일이 남은 git 기록 (기록을 다시 쓰거나 새 저장소로).
