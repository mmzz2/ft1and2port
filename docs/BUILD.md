# 빌드 안내: 저장소를 받은 뒤 APK 만들기

저장소를 새로 받은(clone) 상태에서 시작해 `work\dist\` 아래에 APK 배포본을 만드는 방법입니다.
저장소에는 코드만 있고 원본 게임 데이터, 글꼴, 서명 키, 빌드 결과는 없습니다. 이것들은 git에 넣지 않는 두 폴더(`private/`, `work/`)에 직접 준비합니다.

## 1. 무엇을 만들 수 있나

| 결과 | 명령 | 출력 | 원본 게임 데이터 |
|---|---|---|---|
| **공개판** APK 2개 + PC 도구 | `scripts\build-dist.cmd pub` | `work\dist\pub\` | 필요 없음 (이용자가 앱에서 가져옴) |
| **개인판** FT1 / FT2 APK (데이터 포함) | `scripts\build-dist.cmd ft1` / `ft2` / `all` | `work\dist\ft1\`, `work\dist\ft2\` | 필요 (`private/ft1`, `private/ft2`) |
| 데스크톱 실행 파일·도구 | `scripts\build-desktop.cmd Release` | `work\build\desktop\` | 실행할 때 필요 |
| 맥 실행 파일·도구 (개인 사용, [APPLE_PLAN.md](APPLE_PLAN.md)) | `scripts/build-apple.sh macos` | `work/build/macos/` | 실행할 때 필요. 글꼴은 Windows에서 만든 `work/fonts`를 복사 |
| 맥 개인판 앱 (데이터 포함) | `scripts/build-apple.sh macos-app` (`ft1`/`ft2`/`all`) | `work/dist/mac/` | 필요 (`private/ft1`, `private/ft2`). 아이콘은 먼저 `python3 tools/make_icon.py --icns` |
| iOS 개인판 앱 (시뮬레이터) | `scripts/build-apple.sh ios-sim` (`ft1`/`ft2`/`all`) | `work/build/ios-sim/` → 시뮬레이터에 설치·실행 | 필요 (`private/ft1`, `private/ft2`) |
| iOS 개인판 앱 (실기기) | `scripts/build-apple.sh ios-device` (`ft1`/`ft2`/`all`) | `work/build/ios-device/` → 연결된 아이폰에 설치 | 필요. 개인 무료 Apple 계정을 Xcode에 추가 (유료(조직) 팀 금지), 아이콘은 먼저 `python3 tools/make_icon.py --ios`, 7일마다 다시 설치 |
| 개발용 APK (서명 키 없이) | `platform\android\gradlew.bat assembleFt1pubDebug` 등 | `platform\android\app\build\outputs\apk\` | 개인판 변형만 필요 |

공개판 배포본의 구성은 다음과 같습니다.
- `FT1Port-1.0.0.apk`, `FT2Port-1.0.0.apk` (각 약 17MB, 게임 데이터 없음)
- `ftimport.exe` (원본 설치 폴더나 CD 이미지에서 데이터를 꺼내는 PC 도구)
- `README.txt`, `NOTICE.txt`, `LICENSE.txt`, `SHA256.txt`

## 2. 필요한 프로그램

빌드는 **Windows 10/11 (64비트)** 에서 합니다. 스크립트가 `cmd`이고, 개인판 글꼴은 Windows GDI로 만듭니다.

| 프로그램 | 버전 | 쓰는 곳 | 설치 |
|---|---|---|---|
| Git | 아무 버전 | 저장소 받기 | <https://git-scm.com> |
| Python | 3.10 이상 | 글꼴 만들기, 고지 만들기, 점검, 테스트 | <https://www.python.org>. 설치 뒤 `pip install -r requirements.txt` (Pillow, numpy, pefile, unicorn, pytest, fonttools) |
| Visual Studio | 2022 (더 새 판도 됨) | 데스크톱·`ftimport.exe` 빌드 (MSVC) | Community로 충분. 워크로드 **"C++를 사용한 데스크톱 개발"** |
| Android Studio | 최신 | JDK(`jbr`, 17 이상), Android SDK | <https://developer.android.com/studio> |
| Android SDK 구성 요소 | Platform **36**, NDK **29.0.14206865**, CMake **3.31.6** | APK 빌드 (`platform/android/app/build.gradle`) | Android Studio → Settings → Android SDK의 *SDK Platforms*와 *SDK Tools* ("Show Package Details"를 켜면 판을 고를 수 있음) |
| (선택) SDK Platform-Tools | | `adb`로 기기에 설치 | SDK Tools에서 |

- **CMake·Ninja (데스크톱 빌드)**
  - `scripts\build-desktop.cmd`는 Android SDK의 CMake(4.1.2나 3.31.6)와 그 옆의 Ninja를 씁니다.
  - SDK 위치는 `ANDROID_HOME` 환경 변수, 없으면 `%LOCALAPPDATA%\Android\Sdk`입니다.
  - SDK에 CMake가 없으면 Visual Studio에 들어 있는 cmake·ninja를 씁니다.
  - 다른 CMake를 쓰려면 `set CMAKE_EXE=…\cmake.exe`로 지정합니다.
- **Visual Studio**
  - `vswhere`로 찾고, 2022가 있으면 2022를 씁니다.
  - 직접 지정하려면 `set VCVARS=…\vcvars64.bat`입니다.
- **JDK:** `JAVA_HOME`을 쓰고, 없으면 Android Studio 기본 설치 위치(`C:\Program Files\Android\Android Studio\jbr`)를 씁니다.
- **Android SDK 위치 (Gradle):**
  - `platform/android/local.properties`의 `sdk.dir`이나 `ANDROID_HOME`에서 읽습니다.
  - `python scripts/setup.py`가 SDK를 찾으면 `local.properties`를 만들어 줍니다.
- **인터넷 (첫 빌드):** 첫 빌드 때 다음을 내려받습니다.
  - SDL 3.4.22, FreeType 2.13.3, libogg·libvorbis (CMake FetchContent)
  - Gradle과 Android 플러그인
  - Noto 글꼴 (`--noto`)

## 3. 폴더 구성

```
<저장소>/
  engine/ platform/ tools/ tests/ docs/ scripts/ third_party/stb/   ← git
  private/          ← git 제외: 원본, 개인 자료, 서명 키 (공개하면 안 되는 것)
    ft1/            FT1 원본 설치 폴더 전체 (Ft.exe, Data/, Map/, Sprite/, Bmp/, Wave/, MUSIC/, Midi/ …)
    ft2/            FT2 원본 설치 폴더 전체 (Ft.exe, DATA/, Map/, Sprite/, bmp/, Wave/, MUSIC/ …)
    ft1-voice-patch/, ft2-voice-patch/   (선택) 음성 패치: Data/·Wave/ 를 게임 위에 덧씌움
    android/        서명 키 (pub.jks, keystore-pub.properties, release.jks, keystore.properties)
                    (선택) 개인판 아이콘 ft1-res/, ft2-res/ (tools/make_icon.py)
    saves/          데스크톱 세이브 (실행하면 생김)
  work/             ← git 제외: 다시 만들 수 있는 산출물 (지워도 다시 만들면 됨)
    build/desktop/  데스크톱 빌드 (ftdesktop.exe, fttool.exe, ftimport.exe)
    third_party/fonts/Noto_Sans_KR, Noto_Serif_KR   공개판 글꼴 재료 (setup.py --noto)
    fonts-pub/ft1, ft2   공개판 글꼴 (Noto로 만든 것)
    fonts/ft1, ft2       개인판 글꼴 (Windows 굴림·바탕으로 만든 것)
    dist/           배포본 (build-dist.cmd)
    extracted/      도구의 추출·덤프 결과
```

- **원본 폴더:** 게임을 설치한 폴더를 통째로 복사하면 됩니다.
  - 엔진이 읽는 것은 `Ft.exe`와 하위 폴더입니다.
  - APK에는 하위 폴더와 `Ft.exe`만 들어가고, `backup/`·`Save/`와 최상위의 다른 파일은 빠집니다.
  - FT2 분석 도구 일부는 패치 전 실행 파일 `private/ft2/backup/Ft.exe`를 씁니다 (없어도 빌드는 됩니다).
- **폴더 만들기:** `python scripts/setup.py`를 실행하면 `private/`, `private/android/`, `work/`가 만들어집니다.

## 4. 공개판 만들기 (원본 없이)

```bat
git clone <저장소 주소> ft1ft2-android-port
cd ft1ft2-android-port
pip install -r requirements.txt

rem 폴더 만들기 + 점검 (무엇이 빠졌는지 알려 줌)
python scripts\setup.py
rem ftimport.exe (배포본에 들어감). 첫 빌드는 소스 내려받기로 몇 분
scripts\build-desktop.cmd Release
rem Noto Sans KR·Serif KR 받기 → work\third_party\fonts
python scripts\setup.py --noto
rem 공개판 글꼴 → work\fonts-pub\ft1, ft2 (몇 분)
python tools\make_fonts_noto.py
rem 공개판 서명 키 → private\android (처음 한 번, 백업할 것)
python scripts\setup.py --key pub
rem → work\dist\pub\  (출력 폴더 이름 바꾸기: build-dist.cmd pub dist2 → work\dist2\pub)
scripts\build-dist.cmd pub
```

- **Noto 글꼴:**
  - google/fonts 저장소의 가변 글꼴을 고정한 커밋으로 받습니다. 해시도 확인합니다.
  - 받은 가변 글꼴에서 fontTools로 정적 굵기(Regular, Medium, SemiBold, Bold)를 만듭니다.
  - Google Fonts에서 "Download family"로 받은 zip을 `work/third_party/fonts/Noto_Sans_KR`, `Noto_Serif_KR`에 풀어도 결과는 같습니다.
- **글자 목록:** 원본이 없어도 공개판 글꼴의 글자 목록은 같습니다.
  - 원본 대사에만 나오는 글자는 `tools/make_fonts.py`의 `DATA_CHARS`에 적혀 있습니다 (FT2의 1자).
- **처음 실행 후:** 앱을 처음 실행하면 데이터 가져오기 화면이 나옵니다. 이용 방법은 `scripts/dist/README-pub.txt`(배포본의 `README.txt`)에 있습니다.

## 5. 개인판 만들기 (원본 데이터를 APK에 넣음)

자기 기기에서만 쓰는 판입니다. 원본 데이터가 들어가므로 **배포하면 안 됩니다**.

1. 원본 설치 폴더를 `private/ft1/`, `private/ft2/`에 복사합니다. 음성 패치가 있으면 `private/ft1-voice-patch/`, `private/ft2-voice-patch/`에 둡니다.
2. 글꼴을 준비합니다. 다음 둘 중 하나입니다.
   - **원본 모양 (권장):** `python tools\make_fonts.py` → `work\fonts\ft1`, `ft2`.
     - Windows의 굴림·바탕 글꼴로 만듭니다.
     - 한국어 Windows에는 기본으로 있습니다.
     - 다른 언어 Windows에서는 설정 → 시스템 → 선택적 기능 → "한국어 추가 글꼴"을 설치합니다.
   - **Noto 글꼴:** 4절의 `work\fonts-pub`를 그대로 씁니다. 이때는 `build-dist.cmd`에 세 번째 인자를 줍니다: `scripts\build-dist.cmd ft1 dist fonts-pub`.
3. 서명 키를 만듭니다 (처음 한 번): `python scripts\setup.py --key release`.
4. 빌드합니다. 셋 중 하나를 실행합니다.
   - `scripts\build-dist.cmd ft1` → `work\dist\ft1\`
   - `scripts\build-dist.cmd ft2` → `work\dist\ft2\`
   - `scripts\build-dist.cmd all` → 둘 다
   - APK에 게임 데이터가 들어가 FT1은 약 245MB, FT2는 약 345MB입니다.
   - 설치는 같이 나오는 `install-ft1.cmd` / `install-ft2.cmd`(adb)로 합니다.
5. (선택) 원본 아이콘을 쓸 수 있습니다. 없으면 공개판 아이콘을 씁니다.
   - FT1: `python tools\make_icon.py private\ft1\Ft.exe 7 private\android\ft1-res`
   - FT2: `python tools\make_icon.py private\ft2\backup\Ft.exe 8 private\android\ft2-res`

## 6. 서명 키

- **어디에 쓰나:** 릴리스 APK는 서명 키로 서명합니다.
  - 같은 키로 서명한 APK만 이미 설치된 앱 위에 업데이트할 수 있습니다.
  - **키를 잃으면 이용자는 앱을 지우고(세이브도 지워짐) 다시 설치해야 하므로**, `private/android/`의 키 파일을 따로 백업하세요.
- **어떤 키를 쓰나:**

  | 판 | 키 파일 | 만들기 |
  |---|---|---|
  | 공개판 | `pub.jks` + `keystore-pub.properties` | `python scripts\setup.py --key pub` |
  | 개인판 | `release.jks` + `keystore.properties` | `python scripts\setup.py --key release` |

  - `setup.py`는 JDK의 `keytool`로 RSA 4096 키를 만들고, 무작위 비밀번호를 `.properties`에 적습니다.
  - 이미 키 파일이 있으면 덮어쓰지 않습니다.
- **이미 키가 있을 때:** 그 파일들을 `private/android/`에 복사합니다. `.properties` 형식은 다음과 같고, `storeFile`은 `private/android/` 기준 경로입니다.
  ```
  storeFile=pub.jks
  storePassword=…
  keyAlias=…
  keyPassword=…
  ```

## 7. 개발용 빌드와 실행

- **개발용 APK (서명 키 없이 디버그 서명):**
  ```bat
  cd platform\android
  rem → app\build\outputs\apk\ft1pub\debug\app-ft1pub-debug.apk
  gradlew.bat assembleFt1pubDebug
  rem 개인판 FT2를 연결된 기기에 바로 설치 (private\ft2와 work\fonts\ft2 필요)
  gradlew.bat installFt2Debug
  ```
  - Android Studio에서는 `platform/android` 폴더를 엽니다.
  - 디버그 서명과 릴리스 서명은 서로 덮어 설치할 수 없습니다.
- **데스크톱 실행:** `work\build\desktop\platform\desktop\ftdesktop.exe --data private\ft1`
  - 세이브는 `private/saves/ft1`에 생깁니다.
  - 음성 패치는 `private/ft1-voice-patch`를 씁니다.
  - 글꼴은 `work/fonts/ft1`에서 찾습니다.
  - 자세한 옵션은 [ENGINE.md](ENGINE.md)에 있습니다.
- **기기의 세이브 백업·복원 (adb):**
  ```bat
  python tools\saves.py list
  rem → private\saves\device\<패키지>\<날짜-시각>\
  python tools\saves.py backup
  rem 넣기 전에 기기의 지금 세이브를 먼저 백업함
  python tools\saves.py restore ft1 private\saves\ft1
  ```
  - 앱을 강제 종료했다가 다시 켜서 세이브를 꺼내거나 넣습니다. 게임 중이면 먼저 게임 안에서 저장하세요.
  - 기기가 여러 대 연결돼 있으면 `-s <시리얼>`로 고릅니다.
  - 공개판과 개인판이 둘 다 깔려 있으면 `--pub` 또는 `--personal`로 고릅니다.
  - 1.0.0 앱은 백업 파일을 adb가 읽을 수 없게 만들어서 backup이 실패합니다. 다음 버전 앱에서 고쳤습니다.
- **테스트:** `python -m pytest tests`
  - 데스크톱 빌드가 필요합니다.
  - 원본·글꼴이 없는 테스트는 건너뜁니다. 원본 없이 받은 그대로면 31개 통과, 나머지는 건너뜀입니다.
  - 모든 테스트를 돌리려면 `private/ft1`, `private/ft2`, `work/fonts`, `work/fonts-pub`가 있어야 합니다.

## 8. 문제 해결

| 증상 | 해결 |
|---|---|
| `Visual Studio 2022 C++ tools not found` | Visual Studio Installer에서 "C++를 사용한 데스크톱 개발"을 설치하거나 `set VCVARS=…\vcvars64.bat` |
| `'cmake'은(는) … 아닙니다` / CMake를 못 찾음 | Android SDK Tools에서 CMake 3.31.6 설치, 또는 `set CMAKE_EXE=…` |
| `JDK를 찾지 못했습니다` | `set JAVA_HOME=C:\Program Files\Android\Android Studio\jbr` |
| Gradle: `SDK location not found` | `python scripts\setup.py` (SDK를 찾으면 `local.properties`를 만듦) 또는 `ANDROID_HOME` 설정 |
| Gradle: NDK·CMake 판이 없다 | SDK Manager에서 NDK 29.0.14206865, CMake 3.31.6 설치 |
| `work\fonts-pub\ft1가 없습니다` | `python scripts\setup.py --noto` → `python tools\make_fonts_noto.py` |
| `ftimport.exe가 없습니다` | `scripts\build-desktop.cmd Release` |
| `private\android\keystore-pub.properties가 없습니다` | `python scripts\setup.py --key pub` (또는 기존 키 복사) |
| 개인판: `Ft.exe not found in …private\ft1` | 원본 설치 폴더 전체를 `private\ft1\`에 복사 |
| `make_fonts.py`가 굴림·바탕을 못 찾음 | 한국어 추가 글꼴 설치 (5절), 또는 Noto 글꼴로 빌드 |

막히면 `python scripts\setup.py`를 다시 실행하세요. 빠진 것과 다음 단계를 알려 줍니다.
