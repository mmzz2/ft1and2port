#!/usr/bin/env bash
# run_ghidra.sh로 만든 프로젝트에서 지정 주소들을 함수로 만들어 디컴파일한다 (다시 분석하지 않음).
#
# 사용: tools/ghidra/decompile_at.sh ft2 <출력 파일> 440730 430080 ...
# 환경 변수는 run_ghidra.sh와 같다 (private/env.sh).
set -euo pipefail

game="${1:?ft1 또는 ft2}"
out="${2:?출력 파일}"
shift 2
repo="$(cd "$(dirname "$0")/../.." && pwd)"
[ -f "$repo/private/env.sh" ] && . "$repo/private/env.sh"
GHIDRA_HOME="${GHIDRA_HOME:?GHIDRA_HOME을 정하세요 (private/env.sh)}"
export JAVA_HOME="${JAVA_HOME_GHIDRA:?JAVA_HOME_GHIDRA를 정하세요 (private/env.sh)}"
GHIDRA_PROJ="${GHIDRA_PROJ:?GHIDRA_PROJ를 정하세요 (private/env.sh)}"

"$GHIDRA_HOME/support/analyzeHeadless.bat" "$GHIDRA_PROJ" "FT_$game" \
  -process Ft.exe -noanalysis \
  -scriptPath "$repo/tools/ghidra" \
  -postScript DecompileAt.java "$out" "$@"
