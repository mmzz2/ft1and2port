"""C++ 엔진 출력과 Python 참조 도구 비교 (엔진이 빌드되어 있을 때만)."""

import subprocess
import sys
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO / "tools"))

import compare_engine  # noqa: E402
from ftlib import szdd  # noqa: E402

TOOL = compare_engine.DEFAULT_TOOL
pytestmark = [
    pytest.mark.skipif(not TOOL.exists(), reason="fttool 미빌드 (scripts/build-desktop.cmd)"),
    pytest.mark.skipif(not (REPO / "private" / "ft1" / "Map").is_dir(), reason="원본 게임 데이터 없음"),
]


def test_szdd_matches_python(tmp_path):
    for src in sorted((REPO / "private" / "ft1" / "Map").glob("STAGE0*.MAP"))[:5]:
        out = tmp_path / (src.name + ".out")
        subprocess.run([str(TOOL), "szdd", str(src), str(out)], check=True)
        assert out.read_bytes() == szdd.decompress(src.read_bytes())


def test_map_render_matches_python():
    compared, bad = compare_engine.compare_maps(TOOL, limit=8)
    assert compared == 16
    assert bad == []
