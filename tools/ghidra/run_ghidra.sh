#!/usr/bin/env bash
# 원본 exe를 Ghidra 헤드리스로 분석하고 ExportAll.java 결과를 work/extracted/re/<game>/ 에 저장한다.
#
# 사용: tools/ghidra/run_ghidra.sh ft1   (또는 ft2)
# 환경 변수 (없으면 private/env.sh에서 읽음, git 제외):
#   GHIDRA_HOME   Ghidra 설치 폴더 (12.2)
#   JAVA_HOME_GHIDRA  JDK 25 이상. Ghidra 12.2는 JDK 25 필요
#   GHIDRA_PROJ   Ghidra 프로젝트 폴더
set -euo pipefail

game="${1:?ft1 또는 ft2}"
repo="$(cd "$(dirname "$0")/../.." && pwd)"
case "$game" in
  ft1) exe="$repo/private/ft1/Ft.exe" ;;
  ft2) exe="$repo/private/ft2/backup/Ft.exe" ;;
  *) echo "unknown game: $game" >&2; exit 2 ;;
esac

[ -f "$repo/private/env.sh" ] && . "$repo/private/env.sh"
GHIDRA_HOME="${GHIDRA_HOME:?GHIDRA_HOME을 정하세요 (private/env.sh)}"
export JAVA_HOME="${JAVA_HOME_GHIDRA:?JAVA_HOME_GHIDRA를 정하세요 (private/env.sh)}"
GHIDRA_PROJ="${GHIDRA_PROJ:?GHIDRA_PROJ를 정하세요 (private/env.sh)}"
out="$repo/work/extracted/re/$game"
mkdir -p "$GHIDRA_PROJ" "$out"

"$GHIDRA_HOME/support/analyzeHeadless.bat" "$GHIDRA_PROJ" "FT_$game" \
  -import "$exe" -overwrite \
  -scriptPath "$repo/tools/ghidra" \
  -postScript ExportAll.java "$out" \
  -analysisTimeoutPerFile 1800
