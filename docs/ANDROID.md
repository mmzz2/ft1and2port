# 안드로이드 빌드

FT1·FT2를 APK 두 개로 만든다 (엔진 공유, Gradle 제품 변형 `ft1` / `ft2`).

| 항목 | 값 |
|---|---|
| 프로젝트 | `platform/android/` (Gradle 9.8.1 래퍼, AGP 9.2.1) |
| 패키지 | `org.ftport.ft1`, `org.ftport.ft2` |
| 네이티브 | 저장소 뿌리 `CMakeLists.txt`를 `FT_BUILD_ANDROID=ON`으로 → `libSDL3.so` + `libmain.so` (`platform/desktop/main.cpp` 그대로, 안드로이드 부분은 `android_support.h`) |
| ABI | arm64-v8a (실기기), x86_64 (에뮬레이터) |
| SDK / NDK / CMake | compileSdk 36, targetSdk 35, minSdk 24, NDK 29.0.14206865, CMake 3.31.6 |
| SDL3 | 3.4.22. Gradle이 `platform/android/.sdl/SDL3`에 준비 (데스크톱 빌드가 받아 둔 `work/build/desktop/_deps/sdl3-src`를 복사, 없으면 내려받음). Java `SDLActivity`도 여기서 |

## 빌드

```
cd platform/android
set JAVA_HOME=C:\Program Files\Android\Android Studio\jbr
gradlew assembleFt1Debug assembleFt2Debug
```

`local.properties`에 `sdk.dir=D\:\\AndroidSDK` (git 제외). 결과: `app/build/outputs/apk/<ft1|ft2>/debug/app-<ft1|ft2>-debug.apk`.
설치: `adb install -r <apk>`, 실행 로그: `adb logcat | findstr SDL/APP`.

## 게임 데이터 (APK에 포함, 2026-12-17 결정)

- 빌드할 때 저장소 밖에 둔 원본 폴더 `private/ft1/`·`private/ft2/`와 글꼴 `work/fonts/ft1`·`work/fonts/ft2`를 자산으로 넣는다 (git에는 넣지 않음).
  글꼴 목록이 바뀐 뒤에는 빌드 전에 `python tools/make_fonts.py`를 다시 돌린다 ([ENGINE.md](ENGINE.md) 글꼴 항목).
  원본 폴더는 **하위 폴더만** 넣고 최상위 파일(exe·dll·로그)과 `backup/`, `Save/`는 뺀다. 자산 배치: `game/<하위 폴더>`, `fonts/<게임>/…`, `manifest.txt`.
- `manifest.txt`: 첫 줄 = 도장(파일 수·바이트·최신 수정 시각), 이후 `크기 경로`.
- 첫 실행(또는 도장이 바뀐 뒤)에 앱 내부 저장소(`/data/data/<패키지>/files`)로 풀고 진행 막대를 그린다. 엔진은 `files/game`을 원본 게임 폴더처럼 읽는다.
- 세이브·설정: `files/saves/<ft1|ft2>/` (`save%02d.dat`, `settings.ini`).
- 시작: FT1은 원본처럼 **제목 화면**(`bmp\title.bmp` 위의 불러오기 대화상자 DIALOG 143: 슬롯 고르기, 처음부터 = 새 게임, 취소 = 끝).
  FT2도 같다 (TITLE.BMP + FT2 원본 DIALOG 143, 처음부터 단추 = 8000).
- **음성 패치**: FT2도 `private/ft2-voice-patch/`(shinvee 0.9v, 스크립트 19개, 음성 2380개)를 같은 방식으로 덧씌운다.
- **FT1 음성 패치**: 저장소 밖 `private/ft1-voice-patch/`(Data의 EVENT*.DAT 32개 + Wave\stageNN\*.wav, 대사마다 `sound 'stageNN\n-nnn'`)가 있으면
  FT1 자산의 `game/` 위에 덧씌운다 (같은 경로는 패치 파일). 데스크톱은 게임 폴더 옆에 있으면 자동으로 덧씌우고 `--patch <폴더>`로 바꿀 수 있다.

## 게임패드

[UI_PLAN.md](UI_PLAN.md) "게임패드" 표대로 (치트(디버그) 모드는 늘 켜짐, L+R은 제목 화면 클리어 보너스). 에뮬레이터에서는 adb로 넣은 키가 키보드로 와서 방향키·Enter·Esc 경로로 확인했다.
게임패드 내장 실기기의 패드는 SDL 게임패드로 열린다 (로그 `게임패드 연결: <이름>`).

## 터치 (최소한)

본격 입력(게임패드 포함)은 [UI_PLAN.md](UI_PLAN.md) "안드로이드 입력" 계획대로 빌드 뒤에 한다. 지금은 시험에 필요한 만큼만:

- 짧게 누름 = 왼쪽 클릭 (0.4초 안에 같은 자리 두 번 = 두 번 누름)
- 0.5초 누르고 있음 = 오른쪽 클릭 (메뉴·취소)
- 누른 채 움직임 = 왼쪽 끌기 (맵 이동)
- 뒤로 가기 = 오른쪽 클릭. Esc로 끝나지 않는다

화면은 가로 고정 전체 화면, 640×480을 4:3 레터박스로 확대 (최근접).

## 확인한 것

- 에뮬레이터(Pixel 7 API 34, x86_64): FT1 첫 실행 자산 풀기 → 새 게임 → 이벤트 → 스테이지 1 전투, 탭 선택·길게 눌러 메뉴, 다시 실행 때 슬롯 30 불러오기.
  FT2는 첫 이벤트 대화까지 (FT2 전용 명령 일부 미구현은 [KNOWN_ISSUES.md](KNOWN_ISSUES.md)).
- 게임패드 내장 안드로이드 실기기 (arm64-v8a, Android 13, 1920×1080): FT1·FT2 설치, FT1 첫 실행(자산 풀기 → 새 게임 이벤트)까지 확인. 이 기기는 게임패드 내장이라 이후 게임패드 입력 시험에 쓸 수 있다.

## 배포본 (다른 기기에 설치, 2026-12-17)

```
scripts\build-dist.cmd [ft1|ft2|all]    (생략하면 all = FT1과 FT2 둘 다, 2026-12-20)
```

- `assembleFt1Release` / `assembleFt2Release`로 서명한 릴리스 APK를 만들고 `work\dist\ft1\` / `work\dist\ft2\`에 넣는다 (`work/dist/`는 git 제외, 실제 배포는 하지 않음).
  - `FarlandTactics-FT1-1.0.0.apk` (약 245MB) / `FarlandTactics-FT2-1.0.0.apk` (약 345MB, 2026-12-20). 게임 데이터·음성 패치·글꼴 포함, arm64-v8a + x86_64
  - `README.txt` (설치 안내, 원본 `scripts/dist/README-<ft1|ft2>.txt`), `install-<ft1|ft2>.cmd` (adb 설치), `SHA256.txt`
  - FT1·FT2는 같은 서명 키, 다른 패키지라 한 기기에 함께 설치된다
- 서명 키: `private/android/release.jks` + `keystore.properties` (storeFile, storePassword, keyAlias, keyPassword). **git 제외, 따로 백업**.
  같은 키로 서명해야 기존 설치 위에 업데이트할 수 있다. 개발용(debug) 빌드와 서명이 달라 서로 덮어 설치할 수 없다 (지우고 설치 = 세이브도 지워짐).
  키를 새로 만들 때: `python scripts/setup.py --key release` ([BUILD.md](BUILD.md) "서명 키").
- 버전: FT1·FT2 `versionName` 1.0.0, `versionCode` 1. 아이콘은 원본 Ft.exe 아이콘 (`private/android/ft1-res`, `ft2-res`, git 제외. 없으면 공개판 아이콘). 만들기: `python tools/make_icon.py private/ft1/Ft.exe 7 private/android/ft1-res` / `python tools/make_icon.py private/ft2/backup/Ft.exe 8 private/android/ft2-res`.
- 확인: 깨끗한 에뮬레이터에 설치 → 데이터 풀기 → 제목 화면.
- 출력 폴더·글꼴 폴더: `scripts\build-dist.cmd [ft1|ft2|all] [출력 폴더] [글꼴 폴더]` (2026-12-21).

### 공개판 (2026-12-21, docs/PUBLIC_DIST_PLAN.md P5)

```
scripts\build-dist.cmd pub [출력 폴더]     (예: pub dist2 → work\dist2\pub\)
```

- 제품 변형 `ft1pub` / `ft2pub`: 패키지 `org.ftport.pub.ft1` / `org.ftport.pub.ft2`, 이름 "FT1 Port" / "FT2 Port", 아이콘 `tools/make_pub_icon.py` (`app/src/ft?pub/res`).
  자산은 Noto 글꼴(`fonts-pub`)과 `app.txt`(게임·공개판·판)뿐, APK 약 14MB. 개인판과 함께 설치된다.
- 글꼴 (P6): APK는 `fonts-pub`(굴림 계열 Noto Sans KR, 바탕 계열 Noto Serif KR, `python tools/make_fonts_noto.py`).
  PC 도구로 꺼낸 데이터에 `fonts/fonts.txt`가 있고 파일이 모두 맞으면 그 글꼴(이용자 PC의 원본 굴림·바탕으로 만든 것)을 먼저 쓴다 (로그 "글꼴: …").
  묶음 폴더에 `gulim.ttc`·`batang.ttc`를 같이 넣고 고르면 가져오기 뒤에 앱이 FreeType으로 같은 `fonts/`를 만든다 (P6b, 로그 "원본 글꼴: 만듦").
  FreeType 소스는 Gradle이 `.sdl/freetype`에 준비한다 (데스크톱 빌드의 `_deps/freetype-src`가 있으면 복사).
- 액티비티 `org.ftport.engine.FtActivity` (SDLActivity + SAF 폴더·파일 고르기, 모든 변형 공통). 가져오기 화면은 네이티브 (`platform/desktop/android_import.h`, `engine/game/import_screen`).
- 서명 키: `private/android/pub.jks` + `keystore-pub.properties` (개인판 키와 따로, 2026-12-21 생성, RSA 4096, alias `ftportpub`). **git 제외, 따로 백업**. 잃으면 같은 앱으로 업데이트할 수 없다.
- 배포본: `FT1Port-1.0.0.apk`, `FT2Port-1.0.0.apk`, `ftimport.exe` (데스크톱 릴리스 빌드), `README.txt` (`scripts/dist/README-pub.txt`), `NOTICE.txt` (`tools/make_notice.py`), `SHA256.txt`.
- 에뮬레이터에서 확인하는 법: 묶음 폴더를 `adb push`로 `/sdcard/Download/`에 넣고, 가져오기 화면의 "폴더 고르기" → Download → 묶음 폴더 → "USE THIS FOLDER" → "ALLOW". Download 폴더 자체는 안드로이드가 고르지 못하게 한다.
- 세이브 옮기기: 릴리스는 디버그 불가라 `run-as`로 내부 저장소에 넣을 수 없다. 앱이 시작할 때 외부 앱 폴더(`/sdcard/Android/data/<패키지>/files`)의 `import/`에 있는 `saveNN.dat`·`settings.ini`를 내부 세이브 폴더로 옮기고, 내부 세이브를 `backup/`에 복사한다 (`android_support::sync_saves`). 2026-12-17 실기기의 개발용 세이브를 이 방법으로 릴리스 설치본에 옮겼다 (PC 백업: `private/backup/device_ft1_20261217/`).
