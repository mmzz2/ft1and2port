"""tools/make_fonts.py 글자 목록: 원본이 없을 때(공개판만 빌드할 때, docs/BUILD.md) 쓰는 DATA_CHARS가
원본 이벤트 대사에서 모은 글자 목록과 같은지."""

import sys
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO / "tools"))

import make_fonts  # noqa: E402


@pytest.mark.parametrize("game", ["ft1", "ft2"])
def test_charset_without_originals_matches(game):
    fs = make_fonts.game_fs(game)
    if fs is None:
        pytest.skip(f"private/{game} 없음")
    assert make_fonts.charset(fs, game) == make_fonts.charset(None, game)
