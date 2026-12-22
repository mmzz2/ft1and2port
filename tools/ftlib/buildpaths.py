"""빌드한 엔진 도구(fttool, ftimport) 위치.

- Windows: work/build/desktop (scripts/build-desktop.cmd)
- 맥: work/build/macos (scripts/build-apple.sh macos)
- 그 밖: work/build/<sys.platform>
fttool은 환경 변수 FT_TOOL이 있으면 그 경로를 쓴다.
"""

import os
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]


def build_dir() -> Path:
    name = {"win32": "desktop", "darwin": "macos"}.get(sys.platform, sys.platform)
    return REPO / "work" / "build" / name


def _exe(name: str) -> str:
    return name + ".exe" if sys.platform == "win32" else name


FTTOOL = (Path(os.environ["FT_TOOL"]) if os.environ.get("FT_TOOL")
          else build_dir() / "platform" / "tool" / _exe("fttool"))
FTIMPORT = build_dir() / "platform" / "importer" / _exe("ftimport")
