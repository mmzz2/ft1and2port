"""엔진 전투·성장 규칙을 원본 기계어(unicorn)와 직접 비교 (엔진이 빌드되어 있을 때만)."""

import sys
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO / "tools"))

import compare_rules  # noqa: E402

pytestmark = [
    pytest.mark.skipif(not compare_rules.FTTOOL.exists(), reason="fttool 미빌드"),
    pytest.mark.skipif(not (REPO / "private" / "ft1" / "Ft.exe").exists(), reason="원본 exe 없음"),
]


def test_engine_rules_match_original_machine_code():
    pytest.importorskip("unicorn")
    assert compare_rules.compare(200) == {}
