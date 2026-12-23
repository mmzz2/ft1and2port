"""tools/saves.py: 기기 없이 확인할 수 있는 부분 (기기 고르기, 패키지 고르기, 복원할 파일 모으기)."""

import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import saves  # noqa: E402


def test_parse_devices():
    out = ("List of devices attached\n"
           "emulator-5554          device product:sdk model:sdk_gphone64 transport_id:1\n"
           "ABC123                 unauthorized usb:1-1 transport_id:2\n\n")
    assert saves.parse_devices(out) == [("emulator-5554", "device"), ("ABC123", "unauthorized")]


def test_pick_device():
    assert saves.pick_device([("a", "device")], None) == "a"
    assert saves.pick_device([("a", "device"), ("b", "unauthorized")], None) == "a"
    assert saves.pick_device([("a", "device"), ("b", "device")], "b") == "b"
    with pytest.raises(saves.ToolError, match="여러 대"):
        saves.pick_device([("a", "device"), ("b", "device")], None)
    with pytest.raises(saves.ToolError, match="없습니다"):
        saves.pick_device([], None)
    with pytest.raises(saves.ToolError, match="unauthorized"):
        saves.pick_device([("b", "unauthorized")], "b")


def test_pick_packages():
    inst = {"org.ftport.pub.ft1", "org.ftport.ft2", "org.ftport.pub.ft2"}
    assert saves.pick_packages(inst, "ft1", None) == ["org.ftport.pub.ft1"]
    assert saves.pick_packages(inst, "ft2", None) == ["org.ftport.pub.ft2", "org.ftport.ft2"]
    assert saves.pick_packages(inst, "ft2", "personal") == ["org.ftport.ft2"]
    assert saves.pick_packages(inst, None, "pub") == ["org.ftport.pub.ft1", "org.ftport.pub.ft2"]
    with pytest.raises(saves.ToolError):
        saves.pick_packages(inst, "ft1", "personal")


def test_collect_sources(tmp_path):
    (tmp_path / "save01.dat").write_bytes(b"x")
    (tmp_path / "SAVE02.DAT").write_bytes(b"x")
    (tmp_path / "settings.ini").write_text("")
    (tmp_path / "notes.txt").write_text("")
    names = [p.name.lower() for p in saves.collect_sources([str(tmp_path)])]
    assert names == ["save01.dat", "save02.dat", "settings.ini"]
    with pytest.raises(saves.ToolError, match="세이브 파일 이름"):
        saves.collect_sources([str(tmp_path / "notes.txt")])
    with pytest.raises(saves.ToolError, match="없는 경로"):
        saves.collect_sources([str(tmp_path / "nope")])
