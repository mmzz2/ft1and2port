"""엔진 소리 디코딩: WAV는 Python wave와 샘플 단위로, OGG는 총 샘플 수가 같은지 (엔진이 빌드되어 있을 때만)."""

import sys
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO / "tools"))

import compare_audio  # noqa: E402

pytestmark = [
    pytest.mark.skipif(not compare_audio.FTTOOL.exists(), reason="fttool 미빌드"),
    pytest.mark.skipif(not (REPO / "private" / "ft1" / "Map").is_dir(), reason="원본 게임 데이터 없음"),
]


def test_audio_decoding_matches_reference():
    assert compare_audio.compare("ft1") == 0
