import struct
import sys
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO / "tools"))

from ftlib import event  # noqa: E402


def build(labels, code: bytes) -> bytes:
    head = b""
    size = sum(len(n) + 5 for n, _ in labels)
    for name, rel in labels:
        head += name.encode() + b"\0" + struct.pack("<I", size + rel)
    return head + code


def test_labels_and_basic_ops():
    code = (
        b"\xff\x04\x01a\0"  # face_l 1 'a'
        + b"\xff\x06" + "안녕]".encode("cp949") + b"\0"  # text
        + b"\xff\x18\x00"  # key_wait 0
        + b"\xff\x01\x80" + struct.pack("<i", 1000)  # wait 1000 (i32)
        + b"\xff\x04\x00"  # face_l 0 (문자열 없음)
        + b"\xff\x12\xfe\xff\x00\x00\x0a"  # 인자 안의 0xFF(-1)도 순차 파싱으로 처리
        + b"\xff\x31\x01\x02\x80" + struct.pack("<i", 200) + b"\x00"  # 목록
        + b"\xff\x00\x05\x01\x02"  # special.05 unit 1, 2 (ft1)
        + b"\xff\xff"  # end
    )
    s = event.parse(build([("begin", 0), ("complete", 5)], code), "ft1")
    assert s.labels[0][0] == "begin" and s.labels[1][1] == s.code_start + 5
    assert s.raw_count == 0
    ops = [(i.op, i.args) for i in s.instrs]
    assert ops[0] == (0x04, [1, "a"])
    assert ops[1] == (0x06, ["안녕]"])
    assert ops[3] == (0x01, [1000])
    assert ops[4] == (0x04, [0])
    assert ops[5] == (0x12, [-2, -1, 0, 0, 10])
    assert ops[6] == (0x31, [[1, 2, 200]])
    assert s.instrs[7].sub == 0x05 and s.instrs[7].args == [1, 2]
    assert ops[8] == (0xFF, [])


def test_unit_zero_skips_remaining_args():
    # 원본은 유닛을 못 찾으면 나머지 인자를 읽지 않는다 (FT2 EVENT15의 'FF 1F 00')
    code = b"\xff\x1f\x00\xff\x1f\x01\x03\xff\x09"
    s = event.parse(build([("begin", 0)], code), "ft2")
    assert [(i.op, i.args) for i in s.instrs] == [(0x1F, [0]), (0x1F, [1, 3]), (0x09, [])]


def test_non_ff_after_instruction_is_stop():
    # 무조건 점프 뒤의 바이트: 원본은 명령 시작이 0xFF가 아니면 이벤트를 끝낸다
    code = b"\xff\x20next\0:\0\xff\x09"
    s = event.parse(build([("begin", 0), ("next", 11)], code), "ft2")
    assert s.instrs[0].op == 0x20 and s.instrs[0].args == ["next"]
    assert s.instrs[1].name == "STOP" and s.instrs[1].raw == b":\0"
    assert s.instrs[2].op == 0x09
    assert s.stop_count == 1 and s.raw_count == 0


def test_var_set_ft1_variants():
    code = b"\xff\x29a\0\x05\xff\x29b\0a\0"
    s = event.parse(build([("begin", 0)], code), "ft1")
    assert s.instrs[0].args == ["a", 5] and s.instrs[1].args == ["b", "a"]


def test_unknown_op_becomes_raw_and_resyncs():
    code = b"\xff\xee\x01\x02\xff\x09"
    s = event.parse(build([("begin", 0)], code), "ft1")
    assert s.instrs[0].raw == b"\x01\x02"
    assert s.instrs[1].op == 0x09 and s.instrs[1].raw is None


def test_bad_label_table():
    with pytest.raises(event.EventError):
        event.parse(b"begin\0\x01\0\0\0", "ft1")


@pytest.mark.skipif(not (REPO / "private" / "ft1" / "Data").is_dir(), reason="원본 게임 데이터 없음")
@pytest.mark.parametrize("game,pattern,max_stop", [("ft1", "Data/EVENT*.DAT", 0), ("ft2", "DATA/EVENT*.dat", 1)])
def test_real_events(game, pattern, max_stop):
    files = sorted((REPO / "private" / game).glob(pattern))
    assert files
    raw = stop = 0
    for f in files:
        s = event.parse(f.read_bytes(), game)
        raw += s.raw_count
        if f.name.upper() != "EVENT98.DAT":  # 쓰이지 않는 옛 파일: 최종 exe에 없는 특수 0x63을 22번 씀
            stop += s.stop_count
    assert raw == 0
    assert stop <= max_stop  # FT2 EVENT07: goto 뒤의 실행되지 않는 바이트
