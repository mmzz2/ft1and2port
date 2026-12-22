import struct
import sys
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO / "tools"))

from ftlib import apd  # noqa: E402
from ftlib.resfs import GameFS  # noqa: E402


def build(magic=b"3DPA", frames=((0, 255, 0, 0, 8, 8, -4, -8),), poses=((0, 0, 32, [0]),), anims=(("F.STAND", b"P0\r\n"),)):
    pose_size, max_parts = apd.POSE_LAYOUT[magic]
    out = bytearray()
    mem = 1024 + 20 * len(frames) + pose_size * len(poses)
    out += apd.HEADER.pack(magic, mem, 1, len(frames), len(poses), len(anims))
    out += b"test.bmp".ljust(256, b"\0")
    for f in frames:
        out += apd.FRAME.pack(*f, b"\0" * 6)
    for hx, hy, hz, parts in poses:
        blk = struct.pack("<hhhH", hx, hy, hz, len(parts)) + struct.pack(f"<{len(parts)}H", *parts)
        out += blk.ljust(pose_size, b"\0")
    text = b""
    for name, script in anims:
        out += apd.ANIM.pack(name.encode().ljust(32, b"\0"), len(text), len(script))
        text += script
    return bytes(out + text + b"\0")


@pytest.mark.parametrize("magic", [b"3DPA", b"2DPA"])
def test_parse_synthetic(magic):
    a = apd.parse(build(magic))
    assert a.magic == magic
    assert a.bmp_names == ["test.bmp"]
    assert a.frames[0].w == 8 and a.frames[0].oy == -8 and a.frames[0].key == 255
    assert a.poses[0].frames == [0] and a.poses[0].hz == 32
    assert a.anim_by_name["F.STAND"].script == "P0\r\n"
    assert a.mem_size == a.expected_mem_size()
    assert a.trailing == 1


def test_bad_magic():
    with pytest.raises(apd.ApdError):
        apd.parse(b"XXXX" + b"\0" * 12)


def test_anim_text_out_of_range():
    data = bytearray(build())
    # 마지막 Anim 항목의 길이를 크게 바꾼다
    off = len(data) - len(b"P0\r\n") - 1 - 2
    data[off : off + 2] = struct.pack("<H", 999)
    with pytest.raises(apd.ApdError):
        apd.parse(bytes(data))


@pytest.mark.skipif(not (REPO / "private" / "ft1" / "Sprite").is_dir(), reason="원본 게임 데이터 없음")
@pytest.mark.parametrize("game", ["ft1", "ft2"])
def test_real_all_apd(game):
    files = sorted((REPO / "private" / game / "Sprite").glob("*.[Aa][Pp][Dd]"))
    assert files
    for f in files:
        a = apd.parse(f.read_bytes())
        assert a.mem_size == a.expected_mem_size(), f.name
        for p in a.poses:
            assert all(i < len(a.frames) for i in p.frames), f.name


@pytest.mark.skipif(not (REPO / "private" / "ft1" / "Sprite").is_dir(), reason="원본 게임 데이터 없음")
def test_resfs_trailing_dot_and_case():
    fs = GameFS(REPO / "private" / "ft1")
    assert fs.exists("SPRITE\\charm.bmp.")
    assert fs.read("sprite/char_00a.apd")[:4] == b"3DPA"
