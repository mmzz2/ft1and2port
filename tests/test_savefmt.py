import struct
import sys
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO / "tools"))

from ftlib import savefmt  # noqa: E402


def build_ft1():
    L = savefmt.LAYOUT["ft1"]
    hdr = bytearray(L["header"])
    struct.pack_into("<IHH", hdr, 0, L["header"], 3, 7)
    struct.pack_into("<3h", hdr, L["vars"], 5, 0, -2)
    struct.pack_into("<8H", hdr, L["time"], 2026, 12, 3, 9, 10, 11, 12, 13)
    struct.pack_into("<hi", hdr, L["bgm"], 4, 1234)
    struct.pack_into("<4h", hdr, L["items"], 1, 6, 7, 2)
    units = bytearray(savefmt.UNIT_SIZE * savefmt.UNIT_COUNT)
    w = [0] * 62
    w[0], w[1], w[2], w[3] = 1, 0, 5, 2
    w[18], w[19] = 40, 35
    w[28] = 3
    struct.pack_into("<62h", units, 0, *w)
    struct.pack_into("<ii", units, 8, 27, 20)
    return bytes(hdr + units)


def test_parse_synthetic_ft1():
    s = savefmt.parse(build_ft1(), "ft1")
    assert (s.stage, s.turn, s.bgm, s.money) == (3, 7, 4, 1234)
    assert s.vars[:3] == [5, 0, -2] and len(s.vars) == 25
    assert s.saved_at[:2] == (2026, 12)
    assert s.items[:3] == [(1, 6), (7, 2), (0, 0)]
    u = s.units[0]
    assert (u.x, u.y) == (27, 20)
    assert u.get("level") == 5 and u.get("hp") == 35 and u.get("max_hp") == 40
    assert u.magic[0] == 3
    assert s.units[1].empty


def test_size_checks():
    with pytest.raises(savefmt.SaveError):
        savefmt.parse(b"", "ft1")
    with pytest.raises(savefmt.SaveError):
        savefmt.parse(build_ft1()[:-1], "ft1")


@pytest.mark.skipif(not (REPO / "private" / "ft1" / "Save").is_dir(), reason="원본 게임 데이터 없음")
@pytest.mark.parametrize("game", ["ft1", "ft2"])
def test_real_saves(game):
    n = 0
    for f in sorted((REPO / "private" / game / "Save").glob("*.dat")):
        data = f.read_bytes()
        if not data:
            continue
        s = savefmt.parse(data, game)
        assert s.saved_at[0] >= 1997
        assert not s.units[0].empty
        n += 1
    assert n > 0
