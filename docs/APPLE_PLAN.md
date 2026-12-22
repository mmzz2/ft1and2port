# 맥·아이폰 이식 계획

2026-12-22 작성. 지금은 Windows(데스크톱, 개발용)와 안드로이드(개인판·공개판 APK)만 됩니다. 같은 엔진(`ftcore`)과 실행부(`platform/desktop/main.cpp`)로 **macOS 앱**과 **iOS(아이폰·아이패드) 앱**을 더합니다.
FT1·FT2를 따로 만드는 것은 안드로이드와 같습니다 ([ANDROID.md](ANDROID.md)). 맥·iOS는 **개인 사용만** 합니다: 원본 데이터를 넣은 개인판만 만들고, 공개판(이용자가 가져오기, [PUBLIC_DIST_PLAN.md](PUBLIC_DIST_PLAN.md))과 배포는 하지 않습니다 (2026-12-22 결정).

## 0. 지금 상태 (2026-12-22, 이 맥에서 확인)

Xcode 27.2, Homebrew CMake로 저장소 뿌리 `CMakeLists.txt`를 그대로 빌드해 보았습니다 (Unix Makefiles, arm64).

| 대상 | 결과 |
|---|---|
| `ftcore` (엔진), SDL3 3.4.22, FreeType | **빌드됨.** 고칠 것 없음 (clang `-Wmissing-field-initializers` 경고만, `event_battle.cpp`) |
| `fttool` | **빌드·실행됨.** `fttool playthrough private/ft1 work/fonts/ft1 1 1` → 1장 전투까지 멈춤 없이 끝 ("stage 1 done … turns 2") |
| `ftdesktop` | **빌드됨** (Mach-O arm64). 창 실행은 아직 안 해 봄 |
| `ftimport` (PC 가져오기 도구) | **빌드 안 됨.** `platform/importer/main.cpp:238`이 `ft::fontgen::make_fonts`를 부르는데 이 함수는 GDI 전용(`#ifdef _WIN32`)이라 없음 |

이미 플랫폼과 상관없게 되어 있는 것:

- 8비트 프레임버퍼 → RGBA 텍스처 → `SDL_SetRenderLogicalPresentation` 레터박스. 화면 크기·밀도와 상관없음.
- 파일 읽기: `_WIN32`가 아니면 `fopen`·`fseeko`·`pread` (안드로이드가 이미 쓰는 길).
- 오디오: SDL 오디오 + stb_vorbis + WAV 스트림. MIDI는 쓰지 않음.
- 터치 → 마우스(`android_support::TouchMouse`)와 게임패드(`gamepad_input.h`)는 SDL 이벤트만 씀. JNI는 쓰지 않음.
- 공개판 글꼴: Noto 비트맵 글꼴(앱에 넣음)과 FreeType으로 이용자 글꼴 만들기(`fontgen_ft`). GDI 없이 됨.
- 가져오기 코어(`ft::import_picked`, `FatImage`, `pe`): C++만 씀.

플랫폼에 묶인 것 (새로 만들거나 나눌 것):

| 무엇 | 지금 | 맥·iOS에서 |
|---|---|---|
| 데이터·세이브 위치 | 데스크톱: `--data` 인자 / 안드로이드: 자산을 내부 저장소로 풀기 (`prepare_data`) | 앱 번들(읽기 전용)에서 바로 읽기, 세이브는 `SDL_GetPrefPath` (맥 Application Support, iOS 앱 Documents) |
| 앱 정보 (`app.txt`: 게임·공개판·버전) | APK 자산 | 번들 Resources |
| 가져오기 화면의 파일 고르기 | Java SAF(`FtActivity`) + JNI (`android_import.h`) | 맥: `SDL_ShowOpenFolderDialog`. iOS: "파일" 앱 공유 폴더, 다음으로 문서 고르기 창 (4절) |
| 세이브 백업·가져오기 (`sync_saves`) | 외부 앱 폴더 `import/`·`backup/` | iOS: Documents (파일 앱에 보임). 맥: Application Support 아래 같은 이름 |
| 뒤로 가기 = 오른쪽 클릭 | `SDLK_AC_BACK` | iOS에는 뒤로 가기 단추가 없음 → 다른 동작 필요 (결정 3) |
| 앱 수명 (백그라운드) | 안드로이드는 프로세스가 남아 이어짐 (REMAINING_WORK 12번) | iOS는 백그라운드 앱을 자주 끝냄 (결정 4) |
| 빌드 스크립트 | `scripts/*.cmd` (Windows) | `scripts/build-apple.sh` 새로 만듦 |
| 개인판 글꼴 생성 (`tools/make_fonts.py`) | Windows GDI | 맥에서는 만들 수 없음 → Windows에서 만든 `work/fonts/ft?`를 복사 (같은 Windows 글꼴이면 바이트까지 같음) |

## 1. 결정 (2026-12-22)

| # | 질문 | 결정 | 따라오는 것 |
|---|---|---|---|
| 1 | iOS 배포 | **없음. 개인 사용** (Xcode로 내 기기에 설치) | App Store·TestFlight·공개판 가져오기(I3)는 하지 않음 |
| 2 | Apple 개발자 계정 | **무료 개인 계정** (Xcode "Personal Team"). **유료(조직) 팀은 쓰지 않음** (2026-12-22 결정: 개인 사용) | 기기에 설치한 앱은 7일 뒤 만료 → 다시 설치. 무료 계정은 앱 ID 수가 제한되므로 FT1·FT2 두 개만 씀. 번들 ID가 이미 쓰이고 있으면 개인 접미사를 붙임. `tools/ios_team.py`가 무료 팀인지 확인하고 아니면 빌드를 멈춤 |
| 3 | iOS 오른쪽 클릭 (취소·메뉴) | 0.5초 **길게 누르기**(지금 그대로) + **두 손가락 탭** 추가 | |
| 4 | iOS 백그라운드 | 1차는 **소리·그리기 멈춤만**. 실기기에서 앱이 자주 끝나면 자동 저장 검토 | |
| 5 | 맥 버전 | **개인 사용** | ad-hoc 서명(`codesign -s -`), 공증·`.dmg` 없음. 공개판 `.app`(M3) 하지 않음. 이 맥의 CPU(arm64)용만 빌드 |
| 6 | 최소 OS | macOS 12, iOS 15 (임시) | SDL3 지원 범위를 확인한 뒤 정함 |
| 7 | 글꼴 | **Windows에서 만든 `work/fonts/ft?`** (GDI, 원본 글꼴) | 맥에서는 다시 만들 수 없음. 글꼴 목록이 바뀌면 Windows에서 다시 만들어 복사 |

## 2. 구조

`platform/desktop/main.cpp` 하나가 Windows·맥·안드로이드·iOS를 모두 맡습니다. 처음에는 플랫폼별 "호스트" 파일로 크게 나누려 했지만, 실제로 필요한 차이가 작아 헤더 몇 개로 충분했습니다 (2026-12-22):

```
platform/desktop/
  main.cpp              공통 실행부. FT_TOUCH = 안드로이드·iOS (터치 → 마우스, 창 키 없음), opt.app = 앱으로 실행
  apple_app.h           맥·iOS: 번들 자료(app.txt, game/, fonts/) 찾기, 세이브 위치 (맥 Application Support, iOS Documents)
  touch_input.h         TouchMouse (안드로이드 android_support.h에서 옮김, 안드로이드·iOS 공통)
  android_support.h     안드로이드: 자산 풀기, 앱 정보, 세이브 가져오기·백업 (TouchMouse는 using으로 그대로)
  android_import.h      안드로이드 공개판 가져오기 (JNI·SAF)
  gamepad_input.h       그대로
  CMakeLists.txt        데스크톱 ftdesktop, iOS는 앱 대상 ftios_ft1·ftios_ft2 + 자료 대상 ftios_*_data
platform/apple/
  Info-iOS.plist.in     iOS Info.plist (맥 .app의 Info.plist는 tools/make_mac_app.py가 만듦)
tools/ftlib/appdata.py  맥·iOS 앱에 넣을 게임 자료 (안드로이드 Gradle PrepareGameAssets와 같은 규칙, 바뀐 파일만)
tools/make_mac_app.py   맥 .app
scripts/build-apple.sh  macos | macos-app | ios-sim (| ios-device: I4)
```

- Xcode 프로젝트는 저장소에 넣지 않고 CMake로 만듭니다 (`cmake -G Xcode`, iOS는 `-DCMAKE_SYSTEM_NAME=iOS`). SDL3·FreeType은 CMake가 받아 iOS 정적 빌드를 합니다.
- 실행 방식: SDL3는 iOS에서도 지금 같은 `main()`과 주 루프를 지원합니다 (`SDL_main`). 콜백 방식(`SDL_MAIN_USE_CALLBACKS`)으로 바꾸지 않았습니다.
- 안드로이드 확인: 이 맥에는 프로젝트가 쓰는 NDK 29가 없어 Gradle 빌드는 못 하고, NDK 28로 `libmain.so`(arm64)를 직접 컴파일해 경고·오류 없음을 확인 (2026-12-22). 기기 확인은 Windows PC에서.

## 3. 맥 (macOS)

### M0 빌드 기반 (2026-12-22 끝)

| 할 일 | 결과 |
|---|---|
| `ftimport` 빌드 고치기 | GDI 글꼴 만들기(`make_fonts`)를 `#ifdef _WIN32`로 묶음. 다른 OS에서는 "글꼴 만들기는 Windows에서만" 알리고 글꼴 없이 계속 |
| clang 경고 정리 | `MenuItem::sub{}`(초기화 누락 45건), `EventScene` 초기화 차례(`ui_`가 먼저 선언됨), 안 쓰는 `MapViewer::fs_`·`frame`. 우리 코드 경고 0건 |
| `scripts/build-apple.sh macos [Release\|Debug]` | `work/build/macos`. Ninja가 있으면 Ninja, 없으면 make. 기본은 이 맥의 CPU만 (`ARCHS="arm64;x86_64"`로 유니버설) |
| 테스트·비교 도구의 fttool 위치 | `tools/ftlib/buildpaths.py`의 `FTTOOL` 하나로 모음 (Windows `work/build/desktop`, 맥 `work/build/macos`, 환경 변수 `FT_TOOL`). `tools/compare_*.py`와 `tests/`가 이것을 씀. GDI가 필요한 테스트(`test_fontgen`, GDI 글자 폭)는 원래대로 Windows에서만 |
| 맥에서 `python3 -m pytest tests` | 아래 "M0 테스트 결과" |
| Windows와 결과 같음 확인 | **남음.** 같은 세이브로 `fttool playthrough`를 Windows와 맥에서 돌려 로그를 비교 (Windows PC 필요) |

M0 테스트 결과 (2026-12-22, 이 맥, `python3 -m pytest tests`): **161개 통과, 8개 건너뜀, 실패 0** (약 4분 30초).
건너뛴 것은 모두 Windows 전용입니다: GDI 글꼴(`test_fontgen` 2, `test_text` 2)과 Windows 글꼴 파일 `C:/Windows/Fonts/gulim.ttc`·`batang.ttc`가 필요한 FreeType 비교(`test_fontgen_ft` 3, `test_import` 1).
맥에서 고친 테스트: `test_make_fonts`(`make_fonts.py`가 GDI 모듈을 글꼴을 만들 때만 불러오게 함), `test_import`의 ftimport 두 개(글꼴 확인은 Windows에서만, 다른 OS에서는 `fonts/`가 없어야 함).

### M1 개발용 실행 (2026-12-22, 직접 조작 확인만 남음)

```sh
scripts/build-apple.sh macos
work/build/macos/platform/desktop/ftdesktop --data private/ft1 --title
work/build/macos/platform/desktop/ftdesktop --data private/ft2 --load 30 --fullscreen
```

| 항목 | 결과 |
|---|---|
| 레티나 | 맥에서는 창을 `SDL_WINDOW_HIGH_PIXEL_DENSITY`로 만들어 실제 픽셀로 그림. 처음 창 크기는 화면(메뉴 막대·Dock 제외)에 들어가는 가장 큰 정수 배율. 이 맥(1710×1107포인트, 픽셀 밀도 2)은 4배 = 1280×960포인트(2560×1920픽셀). 저장한 화면의 모든 픽셀이 4×4 블록으로 고르게 커짐을 확인. 주의: 맥의 화면 배율은 `SDL_GetDisplayContentScale`(늘 1)이 아니라 디스플레이 모드의 `pixel_density` |
| 창 크기 바꾸기·전체 화면 | 지금까지처럼 레터박스 + 최근접 보간. 전체 화면은 노치 아래 1710×1073포인트, 배율 4.47이라 픽셀 크기가 4~5로 조금 고르지 않음 (정수 배율로 할지는 플레이해 보고 정함) |
| 전체 화면 키 | F4(원본 "전 화면 표시" 가속키)와 맥 ⌃⌘F로 켜고 끔. `--fullscreen`이면 전체 화면으로 시작. 창 초록 단추도 됨 (SDL 기본). Windows 데스크톱에도 같은 F4가 생김 |
| 화면 | FT1·FT2 제목 화면(불러오기 대화상자), FT1 전투(창·전체 화면), FT2 전투를 확인. 전체 화면으로 바뀔 때 가짜 마우스·키 입력은 없음 |
| 소리 | `coreaudio`, 장치 44100Hz 2ch로 열림 (로그). 실제로 들리는지는 직접 확인 |
| 종료 | ⌘Q와 창 닫기 = SDL_EVENT_QUIT → 종료. Esc 종료는 개발용 그대로 (M2 앱에서 끔) |
| 메뉴 막대 | SDL 기본 메뉴(앱 이름·종료) |
| 개발용 화면 저장 | `FT_SHOT=<파일.bmp>` (`FT_SHOT_MS`, 기본 3000ms 뒤): 창에 실제로 낸 화면(확대 포함, 레터박스 여백 제외)을 한 번 저장. 화면 녹화 권한 없이 확인용 |

맥에서 직접 확인할 것 (자동으로 할 수 없음):
- 마우스: 클릭, 트랙패드 두 손가락 클릭(오른쪽 클릭), 휠(전투 대화상자), 끌기(FT2 경험치 막대)
- 키보드: 맥 키보드의 F1~F12는 fn과 함께 누름. **F11(환경 설정)은 macOS "데스크탑 보기"와 겹침** → 전투 메뉴의 시스템 항목으로 열거나 시스템 설정에서 그 단축키를 끔. Ctrl = 빨리 넘기기
- 게임패드 (SDL GameController, 연결된 패드가 있으면)
- 소리: BGM·효과음·음성 패치

### M2 개인판 `.app` (2026-12-22, 직접 플레이 확인만 남음)

```sh
scripts/build-apple.sh macos-app          # 둘 다 (ft1 / ft2 하나만도 됨) → work/dist/mac/
python3 tools/make_icon.py --icns         # 아이콘 (처음 한 번, private/apple/ft1.icns·ft2.icns)
```

| 항목 | 값 |
|---|---|
| 번들 | `Farland Tactics.app`·`Farland Tactics 2.app` (안드로이드 앱 이름과 같음), 번들 ID `org.ftport.ft1`·`org.ftport.ft2`, 실행 파일 `Contents/MacOS/ftport`(= ftdesktop) |
| 만드는 도구 | `tools/make_mac_app.py <게임>`. 안드로이드 `PrepareGameAssets`와 같은 규칙: 원본 하위 폴더(backup·Save 제외) + Ft.exe, 그 위에 음성 패치 하위 폴더(같은 경로는 대소문자 무시하고 패치로), `fonts/<게임>/`, `app.txt`. 확인: 패치 파일 FT1 1649개·FT2 2428개가 모두 패치판과 같음 (FT2 패치 맨 위의 `voicePatch.txt`는 안드로이드처럼 빠짐) |
| 데이터 | 번들 `Contents/Resources/`에서 바로 읽음 (`mac_app.h`: `SDL_GetBasePath`에 `app.txt`와 `game/`이 있으면 앱 모드) |
| 세이브·설정 | `~/Library/Application Support/FTPort/<게임>/` (`SDL_GetPrefPath`). 개발용 세이브(`private/saves/<게임>`)는 옮기지 않음. 이어 하려면 그 폴더의 `save*.dat`·`settings.ini`를 복사 |
| 크기 | FT1 272MB, FT2 361MB |
| 앱 모드 | 인자 없이 번들로 실행되면 제목 화면부터. Esc로 끝내지 않음, 개발용 F5(슬롯 0 저장) 없음 (전투 F5 = 원본 저장하기는 그대로), 창 제목 = 앱 이름. 안드로이드도 같은 `opt.app`을 씀 (안드로이드에서 개발용 F5도 꺼짐) |
| 아이콘 | `tools/make_icon.py --icns`: 원본 Ft.exe 아이콘(32×32, FT1 7번·FT2 `backup/Ft.exe` 8번, 안드로이드와 같음)을 macOS 아이콘 격자(1024 중 824 흰 둥근 사각형)에 정수 배율로. 원작 그림이라 `private/apple/`에 둠 |
| 서명 | ad-hoc (`codesign -s -`), `codesign --verify --deep --strict` 통과. 이 맥에서 만들어 쓰므로 격리 표시가 붙지 않음 |
| 최소 OS | macOS 12 (`CMAKE_OSX_DEPLOYMENT_TARGET`, `LSMinimumSystemVersion`) |
| 확인 | 번들 실행 파일과 `open`(Finder 더블클릭과 같은 길)으로 FT1·FT2 제목 화면(빈 세이브 목록)까지. 레티나 4배 창, 소리 장치 열림 |

직접 확인할 것: Finder에서 더블클릭 → 처음부터 → 첫 전투에서 저장 → 끝냈다가 다시 열어 불러오기, 환경 설정이 남는지, Dock 아이콘.
앱은 `work/dist/mac/`에서 바로 열어도 되고 `/Applications`로 옮겨도 됩니다.

### M3 공개판 `.app`

하지 않음 (결정 5: 개인 사용).

## 4. 아이폰·아이패드 (iOS)

### I0 시뮬레이터에서 실행 (2026-12-22 끝)

```sh
scripts/build-apple.sh ios-sim            # FT1·FT2 빌드 → iPhone 17 Pro 시뮬레이터에 설치 → FT1 실행
scripts/build-apple.sh ios-sim ft2        # 하나만 (SIM_DEVICE="iPad Pro 13-inch (M5)"처럼 기기 바꾸기)
```

| 항목 | 결과 |
|---|---|
| 빌드 | `work/build/ios-sim` (Xcode 생성기, arm64 시뮬레이터, iOS 15 이상). 처음 구성은 SDL3·FreeType을 받아 약 3분, 다시 빌드는 몇 초 |
| 앱 | `FT1.app`·`FT2.app`, 이름 "Farland Tactics"·"Farland Tactics 2", 번들 ID `org.ftport.ft1`·`ft2` (`FT_IOS_BUNDLE_PREFIX`로 바꿀 수 있음). 시뮬레이터용은 로컬 서명(ad-hoc) |
| 자료 | 번들 맨 위에 `app.txt`·`game/`·`fonts/` (맥과 같은 `appdata.py`). 자료 대상 `ftios_*_data`가 앱보다 먼저 돌고, 무엇이든 바뀌면 도장 소스(`ftios_*_data_stamp.c`)를 고쳐 써서 앱을 다시 링크·서명함. Xcode는 실행 파일이 그대로면 서명을 건너뛰어, 나중에 넣은 자료 때문에 봉인이 깨지기 때문 (처음 빌드·자료만 바뀜·그대로 세 경우 모두 `codesign --verify --deep --strict` 통과) |
| Info.plist | 가로만, 전체 화면(분할 화면 끔), 상태 막대 숨김, 실행 화면(`UILaunchScreen`: 없으면 옛 해상도 호환 모드), 파일 공유(Documents가 "파일" 앱·Finder에 보임), 아이패드 마우스(`UIApplicationSupportsIndirectInputEvents`) |
| 화면 | iPhone 17 Pro 가로 874×402포인트(2622×1206픽셀, 밀도 3). 640×480을 높이에 맞춰 가운데 (약 2.5배, 좌우 여백) |
| 세이브 | 앱 Documents. `xcrun simctl get_app_container <기기> org.ftport.ft1 data`의 `Documents/`에 `save30.dat`를 넣고 `--load 30`으로 실행해 FT1 1장 전투 화면까지 확인 |
| 확인 | FT1·FT2 제목 화면(불러오기 대화상자), FT1 전투. 소리 장치 coreaudio 44.1kHz로 열림 |

남은 것: 시뮬레이터에서 마우스(=터치)로 처음부터 1장 전투까지 직접 진행 (I1 터치 작업과 같이).

### I1 화면과 터치 (2026-12-22, 시뮬레이터에서 직접 조작 확인만 남음)

| 항목 | 내용 |
|---|---|
| 방향 | 가로만 (`SDL_HINT_ORIENTATIONS` = `LandscapeLeft LandscapeRight`, Info.plist도) |
| 화면 | 640×480(4:3)을 높이에 맞춰 가운데에 레터박스. iPhone 17 Pro 시뮬레이터는 좌우 여백 약 500픽셀이라 다이내믹 아일랜드가 여백 안에 들어감. 실기기에서 다시 확인 |
| 홈 표시줄 | `SDL_HINT_IOS_HIDE_HOME_INDICATOR` = `2`: 숨기고, 아래 가장자리를 한 번 쓸어서는 나가지 않음 (두 번 쓸어야 홈으로) |
| 터치 | `touch_input.h` `TouchMouse` (안드로이드와 같음): 짧게 누름 = 왼쪽 클릭, 0.5초 = 오른쪽 클릭, 끌기 = 왼쪽 끌기 |
| 두 손가락 탭 | **오른쪽 클릭** (결정 3). 첫 손가락이 닿아 있고 끌기·길게 누르기 전에 둘째 손가락이 닿으면, 어느 손가락이든 먼저 뗄 때 첫 손가락 자리에 오른쪽 클릭 (왼쪽 클릭은 내지 않음). 두 손가락 중에는 끌기·길게 누르기를 시작하지 않음. 안드로이드에도 같이 생김. 가짜 터치 이벤트로 7가지 경우를 확인 (탭, 두 손가락 두 순서, 그 뒤 탭, 두 손가락 + 움직임·오래, 끌기 중 둘째 손가락 = 무시, 길게 누른 뒤 둘째 손가락 = 무시) |
| 게임패드 | SDL 게임패드 (MFi·Xbox·PlayStation 패드). `gamepad_input.h` 그대로. 시뮬레이터에서 "게임패드 연결"이 로그에 나옴 |
| 아이패드 | 같은 앱 (`TARGETED_DEVICE_FAMILY` 1,2). 분할 화면 끔 (`UIRequiresFullScreen`), 마우스·트랙패드 (`UIApplicationSupportsIndirectInputEvents`) |

시뮬레이터에서 직접 확인할 것: 마우스 클릭 = 터치. 두 손가락은 ⌥(Option)를 누른 채 클릭.

### I2 앱 수명과 소리 (2026-12-22)

| 항목 | 내용 |
|---|---|
| 백그라운드 | `main.cpp` `AppLife`: 비활성·백그라운드(`SDL_EVENT_WILL_ENTER_BACKGROUND`)가 되면 소리 장치를 바로 멈추고, 게임 갱신·그리기를 쉼 (iOS는 백그라운드에서 GPU를 쓰면 앱을 끝냄). 돌아오면(`DID_ENTER_FOREGROUND`) 소리를 다시 켬. 알림은 이벤트 감시(`SDL_AddEventWatch`)로 받음: iOS는 멈춘 동안 큐를 처리하지 않아 큐로 받으면 멈춤·재개가 돌아온 뒤 한꺼번에 옴 |
| 게임 시계 | 멈춰 있던 시간만큼 빼서 `scene.update`에 넘김. 엔진은 절대 시각으로 연출·대기를 재므로 빼지 않으면 돌아왔을 때 그동안의 시간이 한꺼번에 지나감. 안드로이드에도 같이 적용 |
| 확인 | 시뮬레이터: FT1 실행 → 설정 앱 열기 → 다시 FT1. 로그 "앱 멈춤" → "앱 다시 시작 (멈춘 시간 4.7초)", 돌아온 화면 정상. 처음 보고된 문제: 홈으로 나가도 BGM이 계속 들림 |
| 오디오 세션 | `SDL_HINT_AUDIO_CATEGORY` = `AVAudioSessionCategorySoloAmbient`: 무음 스위치를 따르고, 다른 앱 음악은 멈추고, 백그라운드에서는 소리 없음. 힌트가 없으면 SDL3(3.4.22)은 문서("ambient")와 달리 Playback(무음 스위치 무시, 다른 소리와 섞음)을 씀 |
| 설정 파일 | `settings.ini`는 바뀔 때 바로 씀 (원래 그대로) |
| 진행 보존 | 결정 4: 1차는 하지 않음. 실기기에서 앱이 자주 끝나는지 보고 정함 |

### I3 공개판 가져오기

하지 않음 (결정 1: 개인 사용). 개인판 데이터는 번들에 넣습니다.
세이브를 맥·안드로이드와 주고받는 길로 `UIFileSharingEnabled`를 켜서 Documents(세이브 폴더)를 "파일" 앱과 Finder에 보이게 합니다 (안드로이드 `sync_saves`의 `import/`·`backup/`와 같은 배치).

### I4 실기기 (2026-12-22, 설치까지)

```sh
python3 tools/make_icon.py --ios          # 아이콘 (처음 한 번, private/apple/ft1.xcassets·ft2.xcassets)
scripts/build-apple.sh ios-device         # FT1·FT2 빌드 → 연결된 아이폰에 설치 (7일마다 다시)
```

| 항목 | 내용 |
|---|---|
| 서명 | 개인 무료 팀(Personal Team)만. `tools/ios_team.py`가 Xcode 설정의 `isFreeProvisioningTeam`을 보고, `FT_IOS_TEAM`이 없으면 하나뿐인 무료 팀을 고르고, 유료 팀이면 멈춤. Xcode 자동 서명(`-allowProvisioningUpdates -allowProvisioningDeviceRegistration`)이 개인 팀 아래에 앱 ID·개발 프로필을 만들고 기기를 등록 |
| 확인 | FT1·FT2 서명 팀 = 개인 팀, `embedded.mobileprovision`의 팀 이름 = 개인, 만료 7일 뒤 (처음 설치 2026-12-22 → 2026-12-29). 아이폰 실기기에 두 앱 설치됨 |
| 처음 실행 | 아이폰 설정 → 일반 → VPN 및 기기 관리 → 개발자 앱(Apple Development: 개인 Apple ID) → 신뢰. 안 하면 "신뢰하지 않는 개발자"로 실행이 막힘 |
| 7일 만료 | 만료되면 앱이 열리지 않음. 같은 명령으로 다시 설치 (앱을 지우지 않고 덮어쓰면 Documents의 세이브가 남음) |
| 아이콘 | 안드로이드 적응형과 같은 모양: 흰 정사각형(모서리는 iOS가 깎음)에 원본 Ft.exe 아이콘을 정수 배율 20(640px/1024, 안드로이드 46dp/72dp와 같은 비율). `tools/make_icon.py --ios`가 `private/apple/<게임>.xcassets`(원작 그림이라 git 제외)를 만들고, 있으면 CMake가 앱에 넣음 (`ASSETCATALOG_COMPILER_APPICON_NAME`). 시뮬레이터 홈 화면에서 확인 |
| 크기 | 앱 FT1 약 276MB, FT2 약 365MB (USB 설치) |

플레이 확인 (직접): 안드로이드 3차 플레이 테스트와 같은 목록 ([FT2_PLAYTEST_ISSUES.md](FT2_PLAYTEST_ISSUES.md)). 특히 터치, 두 손가락 탭, 홈 표시줄, 백그라운드 뒤 복귀(실기기는 오래 두면 iOS가 앱을 끝낼 수 있음 → 결정 4), 무음 스위치, 배터리·발열.

## 5. 순서와 확인 방법

| 단계 | 할 일 | 끝났다는 기준 |
|---|---|---|
| 1 | M0 빌드 기반 | **끝 (2026-12-22)**, Windows 로그 비교만 남음. `scripts/build-apple.sh macos`로 네 대상 모두 빌드, 맥에서 테스트 통과 |
| 2 | 호스트 나누기 (2절) | **미룸.** 맥은 `mac_app.h` 하나로 충분했음. iOS(I0)에서 안드로이드와 겹치는 부분(터치·앱 정보)이 생길 때 나눔. 끝 기준: 안드로이드 FT1·FT2 디버그 APK가 전처럼 동작 |
| 3 | M1 + M2 | **끝 (2026-12-22)**, 직접 플레이 확인만 남음. 두 `.app`이 제목 화면부터 열림, 세이브·설정은 Application Support |
| 4 | I0 + I1 | **끝 (2026-12-22)**: 시뮬레이터에서 FT1·FT2 제목 화면, FT1 전투 화면, 두 손가락 탭, 홈 표시줄. 남은 것: 시뮬레이터에서 1장 전투까지 직접 터치로 진행 |
| 5 | I2 | **시뮬레이터 끝 (2026-12-22)**: 홈으로 나가면 소리 멈춤, 돌아오면 멈춘 자리부터. 실기기는 I4에서 |
| 6 | I4 | **설치까지 끝 (2026-12-22)**: 개인 팀으로 서명해 아이폰 실기기에 FT1·FT2 설치. 남은 것: 실기기에서 FT1·FT2 처음부터 첫 전투 몇 개, 이후 엔딩까지 |

맥 작업(1~3)은 iOS의 기반이기도 해서 먼저 합니다. 1~2단계는 Windows 빌드와 안드로이드 빌드를 깨지 않는지 매번 확인해야 하므로, 할 수 있으면 Windows PC에서도 `scripts\build-desktop.cmd`와 `gradlew assembleFt1Debug`를 돌립니다.

## 6. 위험

| 위험 | 대응 |
|---|---|
| iOS가 백그라운드 앱을 끝내 진행이 사라짐 | I2에서 실제 빈도를 보고 결정 4를 다시 봄. 원본 저장 시점(전투 시작 = 슬롯 30 등)은 그대로 남음 |
| 무료 계정 7일 만료 | 주마다 다시 설치 (세이브는 앱 Documents에 남음. 앱을 지우지 않고 덮어 설치) |
| 맥에서 개인판 글꼴을 다시 만들 수 없음 | `work/fonts`를 Windows에서 복사. 글꼴 목록(`make_fonts.py SIZES`)이 바뀌면 Windows에서 다시 만들어 복사해야 함 |
| 아이폰 화면이 작아 글자·칸이 작음 | 640×480을 그대로 확대하므로 아이폰 가로에서 세로 약 390pt. 칸 누르기가 어려우면 확대 보기는 별도 과제로 |
