"""엔진 글자 출력을 실제 GDI 참조 구현과 비교 (Windows, 엔진·글꼴이 준비되어 있을 때만)."""

import sys
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO / "tools"))

pytestmark = [
    pytest.mark.skipif(sys.platform != "win32", reason="GDI 필요"),
    pytest.mark.skipif(not (REPO / "private" / "ft1" / "Map").is_dir(), reason="원본 게임 데이터 없음"),
    pytest.mark.skipif(not (REPO / "work" / "fonts" / "ft1").is_dir(), reason="글꼴 미생성 (tools/make_fonts.py)"),
]


def test_glyph_advances_sum_to_string_extent():
    from ftlib.gdifont import GdiFont

    with GdiFont("굴림체", 16) as f:
        s = "가나다\u3000라마바사!] ABC"
        assert f.extent(s)[0] == sum(f.extent(c)[0] for c in s)


def test_text_matches_gdi_reference():
    import compare_text

    if not compare_text.FTTOOL.exists():
        pytest.skip("fttool 미빌드")
    assert compare_text.compare("ft1", 400) == 0
    assert compare_text.compare("ft2", 400) == 0
