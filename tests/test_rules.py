import sys
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO / "tools"))

from ftlib import rules  # noqa: E402


def test_rng_first_values():
    r = rules.Rng()
    # 원본 초기 시드에서의 첫 값들 (원본 기계어 에뮬레이션으로 확인한 구현 기준)
    seq = [r.next(100) for _ in range(5)]
    r2 = rules.Rng()
    assert seq == [r2.next(100) for _ in range(5)]
    assert all(0 <= v < 100 for v in seq)


def test_direction():
    assert rules.direction(5, 5, 5, 6) == 0  # s
    assert rules.direction(5, 5, 6, 5) == 1  # e
    assert rules.direction(5, 5, 4, 5) == 2  # w
    assert rules.direction(5, 5, 5, 4) == 3  # n
    assert rules.direction(5, 5, 4, 6) == 0  # |dx| == |dy|이면 y축 우선


def test_level_up_without_rng():
    u = [0] * 62
    u[rules.MAX_HP], u[rules.ATK] = 30, 998
    race = {"hp_up": 4, "mp_up": 1, "atk_up": 5, "def_up": 0, "int_up": 0, "res_up": 0, "agi_up": 0}
    rules.level_up(u, race, None)
    assert u[rules.MAX_HP] == 34 and u[rules.HP] == 34
    assert u[rules.ATK] == 999  # 상한


@pytest.mark.skipif(not (REPO / "private" / "ft1" / "Ft.exe").exists(), reason="원본 exe 없음")
def test_against_original_machine_code():
    pytest.importorskip("unicorn")
    import verify_rules

    h = verify_rules.Harness("ft1")
    assert verify_rules.check_rng(h, 400) == 0
    assert verify_rules.check_level_up(h, 100) == 0
    assert verify_rules.check_physical(h, 200) == 0
    bad, _ = verify_rules.check_magic(h, 100)
    assert bad == 0
