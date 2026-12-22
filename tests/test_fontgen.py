"""원본 글꼴 만들기 (game/fontgen, PC 도구 ftimport가 씀): C++ GDI 렌더링이 tools/make_fonts.py(개인판 fonts/)와
바이트까지 같은지. 같은 PC의 Windows 글꼴로 만든 fonts/가 있고 굴림·바탕이 있을 때만.
"""

import subprocess
import sys
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO / "tools"))
from ftlib.buildpaths import FTTOOL  # noqa: E402

pytestmark = [
    pytest.mark.skipif(sys.platform != "win32", reason="Windows 전용"),
    pytest.mark.skipif(not FTTOOL.exists(), reason="fttool 미빌드"),
]

PICK = {
    "ft1": ["gulimche_b_1", "gulimche_b_16", "gulimche_b_60", "batangche_bi_24", "batangche_b_19", "gulim_12", "gulim_b_16"],
    "ft2": ["batang_b_16", "batang_b_23", "batang_bi_57", "batang_bi_8", "gulim_b_16"],
}


@pytest.mark.parametrize("game", ["ft1", "ft2"])
def test_fontgen_matches_make_fonts(game, tmp_path):
    if not (REPO / "work" / "fonts" / game).is_dir() or not (REPO / "private" / game).is_dir():
        pytest.skip("fonts/ 또는 게임 폴더 없음")
    r = subprocess.run([str(FTTOOL), "font-gen", str(REPO / "private" / game), game, str(tmp_path), *PICK[game]],
                       capture_output=True, text=True, encoding="utf-8", errors="replace")
    assert r.returncode == 0, r.stderr
    for name in PICK[game]:
        assert (tmp_path / f"{name}.ftf").read_bytes() == (REPO / "work" / "fonts" / game / f"{name}.ftf").read_bytes(), name
