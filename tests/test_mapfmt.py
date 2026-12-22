import struct
import sys
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO / "tools"))

from ftlib import mapfmt  # noqa: E402
from ftlib.resfs import GameFS  # noqa: E402


@pytest.mark.parametrize("w,h", [(20, 22), (25, 30), (25, 40), (3, 2)])
def test_cell_order_shape(w, h):
    order = mapfmt.cell_order(w, h)
    assert len(order) == w * h + (w - 1) * (h - 1)
    assert len(set(order)) == len(order)
    n = w + h - 1
    assert all(0 <= x < n and 0 <= y < n for x, y in order)
    assert all(mapfmt.valid_cell(x, y, w, h) for x, y in order)
    # 원본 인덱스 공식: x 열 단위, 열 안에서 y 오름차순
    assert order == sorted(order)
    assert [mapfmt.cell_index(x, y, w, h) for x, y in order] == list(range(len(order)))


def build(w=2, h=2, pieces_per_cell=None):
    order = mapfmt.cell_order(w, h)
    n = len(order)
    names = [b"tiles.bmp"]
    out = bytearray(mapfmt.HEADER.pack(b"FM2\0", w, h, len(names)))
    out += b"bg.bmp".ljust(16, b"\0")
    out += struct.pack("<4i4i", 1, 1, 0, 0, 0, w - 1, 2 * w - 2, h - 1)
    for nm in names:
        out += nm.ljust(16, b"\0")
    tbl = len(out)
    blocks = []
    for i in range(n):
        k = (pieces_per_cell or {}).get(i, 0)
        blk = mapfmt.CELL_HEADER.pack(i, 0, 0, 3, k)
        for _ in range(k):
            blk += mapfmt.PIECE.pack(0, 1, 0, 0, 64, 32, -32, -16)  # layer 1
        blocks.append(blk)
    pos = tbl + 4 * n
    offs = []
    for blk in blocks:
        offs.append(pos)
        pos += len(blk)
    out += struct.pack(f"<{n}I", *offs)
    for blk in blocks:
        out += blk
    return bytes(out)


def test_parse_synthetic():
    m = mapfmt.parse(build(pieces_per_cell={0: 1, 3: 2}))
    assert (m.width, m.height) == (2, 2)
    assert m.tileset_names == ["tiles.bmp"]
    assert m.background == "bg.bmp"
    assert len(m.cells) == 5
    c0 = m.cells[0]
    assert (c0.x, c0.y) == mapfmt.cell_order(2, 2)[0] and c0.terrain == 3
    assert c0.pieces[0].w == 64 and c0.pieces[0].layer == 1
    assert len(m.cells[3].pieces) == 2
    assert m.cell(*mapfmt.cell_order(2, 2)[3]) is m.cells[3]
    # 그리기 순서는 대각선 x+y 오름차순
    d = [c.x + c.y for c in m.draw_order()]
    assert d == sorted(d)
    # 높이 1당 8픽셀 위로
    c = m.cells[3]
    assert m.screen_pos(c)[1] == (c.x + c.y) * 16 + m.origin[1] - c.height * 8


def test_bad_block_length():
    data = bytearray(build(pieces_per_cell={0: 1}))
    # 첫 셀의 조각 수를 2로 바꾸면 블록 길이와 맞지 않는다
    tbl = 0x40 + 16
    first = struct.unpack_from("<I", data, tbl)[0]
    data[first + 5] = 2
    with pytest.raises(mapfmt.MapError):
        mapfmt.parse(bytes(data))


@pytest.mark.skipif(not (REPO / "private" / "ft1" / "Map").is_dir(), reason="원본 게임 데이터 없음")
@pytest.mark.parametrize("game", ["ft1", "ft2"])
def test_real_all_maps(game):
    fs = GameFS(REPO / "private" / game)
    files = sorted(p.name for p in (REPO / "private" / game / "Map").iterdir() if p.suffix.lower() == ".map")
    assert files
    sizes = {}
    for name in files:
        m = mapfmt.parse(fs.read("map/" + name))
        for ts in m.tileset_names:
            if ts not in sizes:
                sizes[ts] = fs.image("map/" + ts).size
        for c in m.cells:
            for pc in c.pieces:
                tw, th = sizes[m.tileset_names[pc.tileset]]
                assert pc.x2 <= tw and pc.y2 <= th, (name, pc)
