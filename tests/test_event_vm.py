"""엔진 이벤트 VM: 정적 디코딩이 Python 파서와 같은지, 라벨 실행이 명령 경계를 지키는지 (일부 파일)."""

import re
import sys
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO / "tools"))

import compare_event  # noqa: E402
from ftlib import event  # noqa: E402
from ftlib.resfs import GameFS  # noqa: E402

pytestmark = [
    pytest.mark.skipif(not compare_event.FTTOOL.exists(), reason="fttool 미빌드"),
    pytest.mark.skipif(not (REPO / "private" / "ft1" / "Map").is_dir(), reason="원본 게임 데이터 없음"),
]


@pytest.mark.parametrize("game", ["ft1", "ft2"])
def test_decode_matches_python(game):
    fs = GameFS(REPO / "private" / game)
    for name in compare_event.events(game)[:4]:
        sc = event.parse(fs.read("data/" + name), game)
        eng = compare_event.run("event-decode", REPO / "private" / game, name).splitlines()
        assert eng == [compare_event.py_line(i) for i in sc.instrs], name


def test_ft1_event01_runs_to_end_on_boundaries():
    fs = GameFS(REPO / "private" / "ft1")
    name = next(n for n in compare_event.events("ft1") if re.search(r"0*1\.", n))
    starts = {i.offset for i in event.parse(fs.read("data/" + name), "ft1").instrs}
    out = compare_event.run("event-run", REPO / "private" / "ft1", name, "begin", 20000).splitlines()
    assert out[-1].startswith("end ended")
    assert all(int(x) in starts for x in out[:-1])
