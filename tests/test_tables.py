import struct
import sys
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO / "tools"))

from ftlib import tables  # noqa: E402
from ftlib.resfs import GameFS  # noqa: E402


def test_column_counts_match_record_sizes():
    assert len(tables.ITEM_COLS) == (tables.ITEM_SIZE - tables.NAME_SIZE) // 2
    assert len(tables.RACE_COLS) == (tables.RACE_SIZE - tables.NAME_SIZE) // 2
    assert len(tables.MAGIC_COLS_A) == 7 and len(tables.MAGIC_COLS_B) == 4


def test_parse_named_synthetic():
    rec = "약초".encode("cp949").ljust(20, b"\0") + struct.pack("<18h", 30, 20, *([0] * 16))
    items = tables.parse_items(rec * 2)
    assert items[1].name == "약초" and items[1]["price"] == 30 and items[1]["heal_hp"] == 20


def test_descriptions_synthetic():
    texts = ["", "첫째\n", "둘째"]
    body = b""
    offs = []
    base = 4 * len(texts)
    for t in texts:
        offs.append(base + len(body))
        body += t.encode("cp949") + b"\0"
    data = struct.pack(f"<{len(texts)}I", *offs) + body
    assert tables.parse_descriptions(data) == texts


def test_stage_and_visual_synthetic():
    unit = tables.STAGE_UNIT.pack(1, 0, 1, 2, 31, 20, 0, 0, 10, 101, 1, 240)
    assert tables.parse_stage(unit * 2)[1]["x"] == 31
    vis = tables.VISUAL.pack(1, 0, 3, b"V_010_0A", 16, 10, 112)
    assert tables.parse_visuals(vis)[0]["name"] == "V_010_0A"


@pytest.mark.skipif(not (REPO / "private" / "ft1" / "Data").is_dir(), reason="원본 게임 데이터 없음")
@pytest.mark.parametrize("game,n_items,n_magic,n_races,vis,item1", [
    ("ft1", 200, 90, 73, "grplist.dat", "약초"),
    ("ft2", 180, 84, 74, "vsllst.dat", "허브"),
])
def test_real_tables_cross_reference(game, n_items, n_magic, n_races, vis, item1):
    fs = GameFS(REPO / "private" / game)
    items = tables.parse_items(fs.read("data/item.dat"))
    magic = tables.parse_magic(fs.read("data/magic.dat"), game)
    races = tables.parse_races(fs.read("data/race.dat"))
    assert (len(items), len(magic), len(races)) == (n_items, n_magic, n_races)
    assert items[1].name == item1 and items[1]["heal_hp"] == 20

    # 설명문 칸 수는 레코드 수 이상
    assert len(tables.parse_descriptions(fs.read("data/itemcom.dat"))) >= n_items
    assert len(tables.parse_descriptions(fs.read("data/magiccom.dat"))) >= n_magic
    assert len(tables.parse_descriptions(fs.read("data/racecom.dat"))) >= n_races + tables.RACE_DESC_OFFSET

    # 종족의 마법 번호는 MAGIC 범위 안
    for r in races:
        for k in ("magic1", "magic2", "magic3", "magic4"):
            assert 0 <= r[k] < n_magic, (r.name, k, r[k])

    # 이펙트 이름은 실제 APD (비어 있거나 '0'이면 이펙트 없음)
    missing = [m["effect"] for m in magic if m["effect"] not in ("", "0") and not fs.exists(f"sprite/{m['effect']}.apd")]
    assert len(missing) <= 3, missing

    # 스테이지 유닛의 종족·장비 번호는 테이블 범위 안
    data_dir = next(p for p in (REPO / "private" / game).iterdir() if p.is_dir() and p.name.lower() == "data")
    n_units = 0
    for p in data_dir.iterdir():
        if p.name.lower().startswith("stage") and p.suffix.lower() == ".dat":
            for u in tables.parse_stage(fs.read("data/" + p.name)):
                n_units += 1
                assert 0 <= u["race"] < n_races, (p.name, u)
                for k in ("weapon", "armor", "drop_item?"):
                    assert 0 <= u[k] < n_items, (p.name, k, u)
    assert n_units > 0

    assert len(tables.parse_visuals(fs.read("data/" + vis))) > 100
