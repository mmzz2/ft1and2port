#!/bin/sh
# 맥·iOS 빌드 (docs/APPLE_PLAN.md). Windows의 scripts/build-desktop.cmd에 해당한다.
#
#   scripts/build-apple.sh macos [Release|Debug]     엔진·ftdesktop·fttool·ftimport → work/build/macos
#   scripts/build-apple.sh macos-app [ft1|ft2|all]   위 Release 빌드 + 개인판 .app → work/dist/mac (tools/make_mac_app.py)
#   scripts/build-apple.sh ios-sim [ft1|ft2|all]     iOS 앱(Xcode 생성기) → work/build/ios-sim, 시뮬레이터에 설치하고 실행
#                                                    (SIM_DEVICE="iPhone 17 Pro"가 기본, 꺼져 있으면 켬)
#   scripts/build-apple.sh ios-device [ft1|ft2|all]  실기기용 → work/build/ios-device, 연결된 아이폰에 설치
#                                                    서명: 개인 무료 팀만 (tools/ios_team.py가 확인, 유료 팀 금지).
#                                                    FT_IOS_TEAM=<팀 ID>, IOS_DEVICE=<기기 UDID> (없으면 연결된 첫 기기)
#                                                    무료 계정은 설치한 앱이 7일 뒤 만료 → 다시 실행
#
# 필요: Xcode(명령줄 도구), CMake 3.22 이상 (brew install cmake). Ninja가 있으면 쓰고 없으면 make.
# 이 맥의 CPU용으로만 만든다 (개인 사용). 다른 CPU도 넣으려면 ARCHS="arm64;x86_64" 환경 변수.
set -eu

REPO=$(cd "$(dirname "$0")/.." && pwd)
TARGET=${1:-macos}
CONFIG=${2:-Release}

build_macos() {
    BUILD="$REPO/work/build/macos"
    if command -v ninja >/dev/null 2>&1; then GEN=Ninja; else GEN="Unix Makefiles"; fi
    set -- -DCMAKE_BUILD_TYPE="$CONFIG" -DCMAKE_OSX_DEPLOYMENT_TARGET=12.0
    if [ -n "${ARCHS:-}" ]; then set -- "$@" -DCMAKE_OSX_ARCHITECTURES="$ARCHS"; fi
    # 다른 생성기로 만든 캐시가 있으면 지우고 다시 (Ninja를 나중에 설치한 경우 등)
    if [ -f "$BUILD/CMakeCache.txt" ] && ! grep -q "CMAKE_GENERATOR:INTERNAL=$GEN\$" "$BUILD/CMakeCache.txt"; then
      rm -rf "$BUILD"
    fi
    cmake -S "$REPO" -B "$BUILD" -G "$GEN" "$@"
    cmake --build "$BUILD" --config "$CONFIG" -j "$(sysctl -n hw.ncpu)"
    echo "완료: $BUILD/platform/desktop/ftdesktop, $BUILD/platform/tool/fttool"
}

# $1 = sim | device, $2 = 게임 목록, $3 = 개발 팀 (device)
build_ios() {
    if [ "$1" = sim ]; then SDK=iphonesimulator; else SDK=iphoneos; fi
    BUILD="$REPO/work/build/ios-$1"
    cmake -S "$REPO" -B "$BUILD" -G Xcode -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_SYSROOT=$SDK \
      -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=15.0 -DFT_BUILD_TOOLS=OFF -DFT_BUILD_IMPORTER=OFF \
      -DFT_IOS_TEAM="${3:-}"
    TARGETS=""
    for g in $2; do TARGETS="$TARGETS --target ftios_$g"; done
    EXTRA=""
    # 실기기: Xcode 자동 서명이 개인 팀 아래에 앱 ID·개발 프로필을 만들고 연결된 기기를 등록하게 한다
    [ "$1" = device ] && EXTRA="-allowProvisioningUpdates -allowProvisioningDeviceRegistration"
    # shellcheck disable=SC2086
    cmake --build "$BUILD" --config Release $TARGETS -- -sdk $SDK -quiet $EXTRA
    APPDIR="$BUILD/platform/desktop/Release-$SDK"
}

games() {
    if [ "${1:-all}" = all ]; then echo "ft1 ft2"; else echo "$1"; fi
}

case "$TARGET" in
  macos)
    build_macos
    ;;
  macos-app)
    GAMES=$(games "${2:-all}")
    CONFIG=Release
    build_macos
    for g in $GAMES; do python3 "$REPO/tools/make_mac_app.py" "$g"; done
    ;;
  ios-sim)
    GAMES=$(games "${2:-all}")
    build_ios sim "$GAMES"
    DEV=${SIM_DEVICE:-iPhone 17 Pro}
    xcrun simctl boot "$DEV" 2>/dev/null || true
    xcrun simctl bootstatus "$DEV" -b >/dev/null
    open -a Simulator
    for g in $GAMES; do
      xcrun simctl install "$DEV" "$APPDIR/$(echo "$g" | tr a-z A-Z).app"
      echo "설치: $DEV org.ftport.$g"
    done
    FIRST=${GAMES%% *}
    xcrun simctl launch --terminate-running-process "$DEV" "org.ftport.$FIRST"
    ;;
  ios-device)
    GAMES=$(games "${2:-all}")
    TEAM=$(python3 "$REPO/tools/ios_team.py" "${FT_IOS_TEAM:-}") || exit 1  # 무료 개인 팀만
    echo "서명 팀: $TEAM (개인 무료 팀)"
    build_ios device "$GAMES" "$TEAM"
    DEV=${IOS_DEVICE:-$(xcrun devicectl list devices 2>/dev/null | awk '/physical/ && /available/ && /iPhone|iPad/ {for (i=1;i<=NF;i++) if ($i ~ /^[0-9A-F]{8}-[0-9A-F]{16}$/) {print $i; exit}}')}
    if [ -z "$DEV" ]; then
      echo "연결된 아이폰·아이패드가 없습니다. 빌드 결과: $APPDIR" >&2
      exit 1
    fi
    for g in $GAMES; do
      xcrun devicectl device install app --device "$DEV" "$APPDIR/$(echo "$g" | tr a-z A-Z).app"
    done
    ;;
  *)
    echo "사용법: $0 macos [Release|Debug] | macos-app [ft1|ft2|all] | ios-sim [ft1|ft2|all] | ios-device [ft1|ft2|all]" >&2
    exit 2
    ;;
esac
