"""앱 가져오기의 원본 글꼴 만들기 (game/fontgen_ft, FreeType): 이용자가 넣은 gulim.ttc·batang.ttc로 만든 글꼴이
GDI로 만든 개인판 fonts/와 얼마나 같은지.

글꼴 안 비트맵이 있는 크기는 바이트까지 같고, 나머지도 글자 목록·칸 높이·기준선·너비가 같다 (모양만 몇 픽셀씩 다름).
이 PC에 굴림·바탕 파일과 fonts/, 게임 폴더가 있을 때만.
"""

import struct
import subprocess
import sys
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO / "tools"))
from ftlib.buildpaths import FTTOOL  # noqa: E402
WINFONTS = Path("C:/Windows/Fonts")
TTC = [WINFONTS / "gulim.ttc", WINFONTS / "batang.ttc"]

pytestmark = [
    pytest.mark.skipif(not FTTOOL.exists(), reason="fttool 미빌드"),
    pytest.mark.skipif(not all(p.exists() for p in TTC), reason="굴림·바탕 글꼴 파일 없음"),
]

# 글꼴 안 비트맵(11~25px)을 그대로 쓰는 크기 (기울임은 외곽선이라 빠짐)
SAME = {
    "ft1": ["gulim_12", "gulim_b_16", "gulimche_b_12", "gulimche_b_14", "gulimche_b_16", "gulimche_b_20",
            "gulimche_b_24", "batangche_b_24"],
    "ft2": ["gulim_12", "gulim_b_16", "batang_b_12", "batang_b_14", "batang_b_16", "batang_b_20", "batang_b_24"],
}


def read_ftf(path: Path):
    d = path.read_bytes()
    assert d[:4] == b"FTF2"
    size, cy, asc, _, n = struct.unpack_from("<HHhHI", d, 4)
    glyphs = {}
    for i in range(n):
        code, adv, left, top, w, h, off = struct.unpack_from("<HhhhHHI", d, 16 + i * 16)
        glyphs[code] = (adv, left, top, w, h)
    return size, cy, asc, glyphs


def run(*args, check=True):
    return subprocess.run([str(FTTOOL), *map(str, args)], capture_output=True, text=True, encoding="utf-8",
                          errors="replace", check=check)


@pytest.mark.parametrize("game", ["ft1", "ft2"])
def test_fontgen_ttf_close_to_gdi(game, tmp_path):
    if not (REPO / "work" / "fonts" / game).is_dir() or not (REPO / "private" / game).is_dir():
        pytest.skip("fonts/ 또는 게임 폴더 없음")
    out = tmp_path / "fonts"
    assert run("font-gen-ttf", REPO / "private" / game, game, out, *TTC).stdout.strip() == "ok"
    gdi = REPO / "work" / "fonts" / game
    names = sorted(p.name for p in gdi.glob("*.ftf"))
    assert names == sorted(p.name for p in out.glob("*.ftf"))
    # fonts.txt: 엔진이 쓰는 목록 (fonts-which가 이 폴더를 고름)
    listed = (out / "fonts.txt").read_text().split("\n")
    assert listed[0] == "ftfonts 1" and len([l for l in listed[1:] if l]) == len(names)
    for n in names:
        a, b = read_ftf(gdi / n), read_ftf(out / n)
        assert a[:3] == b[:3], n                      # 크기·칸 높이·기준선
        assert a[3].keys() == b[3].keys(), n           # 글자 목록
        adv_bad = sum(a[3][c][0] != b[3][c][0] for c in a[3])
        assert adv_bad <= len(a[3]) * 0.04, (n, adv_bad)  # 너비 (큰 바탕 굵게 57·60만 3% 남짓 다름)
    for n in SAME[game]:
        assert (out / f"{n}.ftf").read_bytes() == (gdi / f"{n}.ftf").read_bytes(), n


def test_fontgen_ttf_missing_face(tmp_path):
    # 바탕 파일 없이 FT2 (바탕 필요): 만들지 않고 이유를 알린다
    if not (REPO / "private" / "ft2").is_dir():
        pytest.skip("게임 폴더 없음")
    r = run("font-gen-ttf", REPO / "private" / "ft2", "ft2", tmp_path / "fonts", TTC[0], check=False)
    assert r.returncode != 0 and "바탕" in (r.stdout + r.stderr)
    assert not (tmp_path / "fonts").exists() and not (tmp_path / "fonts.part").exists()
