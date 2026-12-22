import struct
import sys
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO / "tools"))

from ftlib import szdd  # noqa: E402
from ftlib.detect import detect  # noqa: E402


def make(body: bytes, size: int) -> bytes:
    return szdd.MAGIC + struct.pack("<BBI", 0x41, 0, size) + body


def test_literals_only():
    data = make(bytes([0xFF]) + b"ABCDEFGH" + bytes([0x03]) + b"IJ", 10)
    assert szdd.decompress(data) == b"ABCDEFGHIJ"


def test_backreference_overlapping():
    # 리터럴 'abc' 3개 후, 쓰기 시작 위치(0xFF0)에서 6바이트 복사 → 겹치는 복사
    body = bytes([0b00000111]) + b"abc" + bytes([0xF0, 0xF3])
    assert szdd.decompress(make(body, 9)) == b"abcabcabc"


def test_backreference_to_initial_spaces():
    # 링 버퍼는 공백으로 초기화되어 있다
    body = bytes([0x00, 0x00, 0x00])
    assert szdd.decompress(make(body, 3)) == b"   "


def test_size_mismatch_strict():
    data = make(bytes([0x01]) + b"A", 5)
    with pytest.raises(szdd.SzddError):
        szdd.decompress(data)
    assert szdd.decompress(data, strict=False) == b"A"


def test_not_szdd():
    assert not szdd.is_szdd(b"BM....")
    assert szdd.load(b"BM....") == b"BM...."
    with pytest.raises(szdd.SzddError):
        szdd.decompress(b"BM....")


def test_detect():
    assert detect(b"BM\x00\x00") == "bmp"
    assert detect(b"FM2\x00rest") == "map"
    assert detect(b"3DPA") == "apd3"
    assert detect(b"RIFF\x00\x00\x00\x00WAVE") == "wav"
    assert detect(b"\x2b\x00-lh5-") == "lzh"
    assert detect(b"\x01\x00", "Data/STAGE001.DAT") == "stage"
    assert detect(b"", "Save/save05.dat") == "save-empty"


@pytest.mark.skipif(not (REPO / "private" / "ft1" / "Map").is_dir(), reason="원본 게임 데이터 없음")
def test_real_ft1_maps():
    files = sorted((REPO / "private" / "ft1" / "Map").glob("*.MAP"))
    assert files
    for f in files:
        raw = szdd.decompress(f.read_bytes())  # strict: 헤더 크기와 일치해야 함
        assert raw.startswith(b"FM2\x00"), f.name
