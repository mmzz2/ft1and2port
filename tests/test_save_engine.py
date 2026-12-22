"""엔진 세이브 (engine/game/state.cpp): 원본 세이브 읽기·쓰기, 새 게임부터 전투 시작 자동 저장까지.

원본 save30.dat는 원본 게임이 전투 시작(op 1D)에서 자동 저장한 파일이다. 엔진으로 새 게임부터 같은 지점까지
실행해 만든 세이브와 비교한다. 실행 중 값(시트 포인터·스프라이트 핸들), 저장 시각은 비교하지 않는다.
"""

import os
import struct
import subprocess
import sys
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO / "tools"))

import compare_event  # noqa: E402
from ftlib import savefmt  # noqa: E402

FTTOOL = compare_event.FTTOOL

pytestmark = [
    pytest.mark.skipif(not FTTOOL.exists(), reason="fttool 미빌드"),
    pytest.mark.skipif(not (REPO / "private" / "ft1" / "Save").is_dir(), reason="원본 게임 데이터 없음"),
]


def real_saves(game):
    return [f for f in sorted((REPO / "private" / game / "Save").glob("*.dat")) if f.stat().st_size]


def tool(*args, env=None):
    e = dict(os.environ)
    e.update(env or {})
    r = subprocess.run([str(FTTOOL), *map(str, args)], capture_output=True, env=e, timeout=600)
    return r.returncode, r.stdout.decode("utf-8", "replace")


@pytest.mark.parametrize("game", ["ft1", "ft2"])
def test_roundtrip_real_saves(game):
    files = real_saves(game)
    assert files
    for f in files:
        code, out = tool("save-roundtrip", game, f)
        assert code == 0 and out.strip() == "same", f.name


@pytest.mark.parametrize("game", ["ft1", "ft2"])
def test_engine_fields_match_python(game):
    for f in real_saves(game):
        s = savefmt.parse(f.read_bytes(), game)
        code, out = tool("save-dump", game, f)
        assert code == 0
        lines = {ln.split(" ", 1)[0] + (ln.split(" ")[1] if ln.startswith("unit ") else ""): ln
                 for ln in out.splitlines()}
        assert lines["event"] == f"event {s.stage} turn {s.turn} bgm {s.bgm} money {s.money}"
        assert lines["time"] == "time " + " ".join(map(str, s.saved_at))
        vars_ = s.vars + [0] * (100 - len(s.vars))
        assert lines["vars"] == "vars " + " ".join(map(str, vars_))
        assert lines["inventory"] == "inventory " + " ".join(map(str, s.inventory_raw))
        for u in s.units:
            assert lines[f"unit{u.index}"] == f"unit {u.index} " + " ".join(map(str, u.words))


def diff_offsets(game, a: bytes, b: bytes):
    L = savefmt.LAYOUT[game]
    skip = set(range(L["time"], L["time"] + 16))
    for u in range(savefmt.UNIT_COUNT):
        o = L["header"] + savefmt.UNIT_SIZE * u
        skip |= set(range(o + 2 * savefmt.RUNTIME_WORDS.start, o + 2 * savefmt.RUNTIME_WORDS.stop))
    assert len(a) == len(b)
    return [i for i in range(len(a)) if a[i] != b[i] and i not in skip]


def new_game_save(tmp_path, game, towns=""):
    out = tmp_path / f"{game}.dat"
    code, log = tool("new-game", REPO / "private" / game, REPO / "work" / "fonts" / game, 30, out, 3000, env={"FT_TOWN": towns})
    assert code == 0, log
    return out.read_bytes()


@pytest.mark.skipif(not (REPO / "work" / "fonts" / "ft1").is_dir(), reason="글꼴 없음")
def test_ft1_new_game_matches_original_battle_save(tmp_path):
    """FT1: 이벤트 1 begin → op 1D. 다른 곳은 레벨 2 적(유닛 13)의 레벨업 난수뿐이다.

    원본 난수는 프로세스 시작 뒤 호출 횟수(타이틀 화면 등)에 따라 달라 재현 대상이 아니다.
    """
    real = (REPO / "private" / "ft1" / "Save" / "save30.dat").read_bytes()
    eng = new_game_save(tmp_path, "ft1")
    o13 = savefmt.LAYOUT["ft1"]["header"] + savefmt.UNIT_SIZE * 13
    rng_fields = {o13 + 2 * w + k for w in (18, 19, 20, 21, 23, 24, 25, 26, 27) for k in (0, 1)}
    assert [hex(i) for i in diff_offsets("ft1", real, eng) if i not in rng_fields] == []


@pytest.mark.skipif(not (REPO / "work" / "fonts" / "ft2").is_dir(), reason="글꼴 없음")
def test_ft2_new_game_matches_original_battle_save(tmp_path):
    """FT2: 이벤트 0 begin → 마을 guild → guild → outfield → op 1D.

    남는 차이는 끝 블록 +4(메뉴 강조 켜기: 사용자가 윈도 메뉴로 바꾸는 설정)뿐이다.
    """
    real = (REPO / "private" / "ft2" / "Save" / "save30.dat").read_bytes()
    eng = new_game_save(tmp_path, "ft2", "guild,guild,outfield")
    extra = savefmt.LAYOUT["ft2"]["header"] + savefmt.UNIT_SIZE * savefmt.UNIT_COUNT
    assert [hex(i) for i in diff_offsets("ft2", real, eng) if i not in range(extra + 4, extra + 8)] == []
    assert struct.unpack_from("<i", eng, extra + 4)[0] == 0
