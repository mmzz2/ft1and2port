"""공개 배포판 글꼴 (P4·P6, tools/make_fonts_noto.py → fonts-pub): Noto Sans KR·Serif KR로 뜬 .ftf가 원본 글꼴(fonts)과
같은 파일·글자 목록·줄 높이·기준선을 갖고, 고정폭 칸 폭이 같으며, 글리프가 칸 안에 있는지.
엔진이 그 글꼴로 대사 화면을 그리는지도 본다.

fonts-pub은 생성물(git 제외)이라 없으면 건너뛴다: python tools/make_fonts_noto.py
"""

import struct
import subprocess
import sys
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parent.parent
ORIG = REPO / "work" / "fonts"
PUB = REPO / "work" / "fonts-pub"
sys.path.insert(0, str(REPO / "tools"))
from ftlib.buildpaths import FTTOOL  # noqa: E402
FIXED = ("gulimche_", "batangche_")

pytestmark = pytest.mark.skipif(not PUB.is_dir() or not ORIG.is_dir(), reason="fonts-pub 또는 fonts 없음")


def load(p):
    d = p.read_bytes()
    assert d[:4] == b"FTF2"
    h, cy, asc, _, n = struct.unpack_from("<HHhHI", d, 4)
    g = {}
    for i in range(n):
        c, adv, left, top, w, hh, off = struct.unpack_from("<HhhhHHI", d, 16 + i * 16)
        g[c] = (adv, left, top, w, hh)
    return (h, cy, asc), g


@pytest.mark.parametrize("game", ["ft1", "ft2"])
def test_pub_fonts_match_layout(game):
    files = sorted(p.name for p in (ORIG / game).glob("*.ftf"))
    assert files and files == sorted(p.name for p in (PUB / game).glob("*.ftf"))
    assert (PUB / game / "OFL.txt").exists() and (PUB / game / "OFL-NotoSerifKR.txt").exists()
    for name in files:
        (head_o, go), (head_p, gp) = load(ORIG / game / name), load(PUB / game / name)
        assert head_o == head_p, name
        assert set(go) == set(gp), name
        cy = head_p[1]
        for c, (adv, left, top, w, h) in gp.items():
            if name.startswith(FIXED):
                assert adv == go[c][0], (name, hex(c))
            if w:
                assert 0 <= top and top + h <= cy, (name, hex(c))
                if name.startswith(FIXED) and "_bi_" not in name:
                    assert 0 <= left and left + w <= adv, (name, hex(c))


@pytest.mark.skipif(not FTTOOL.exists(), reason="fttool 미빌드")
@pytest.mark.parametrize("game", ["ft1", "ft2"])
def test_engine_draws_with_pub_fonts(game, tmp_path):
    out = tmp_path / "o.bmp"
    subprocess.run([str(FTTOOL), "render-event", str(REPO / "private" / game), str(PUB / game), "1", "begin", "3", str(out)],
                   capture_output=True, check=True)
    assert out.stat().st_size > 300000
