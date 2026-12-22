"""데이터 테이블을 CSV로 내보낸다 (UTF-8 BOM, 엑셀에서 바로 열림).

사용법:
    python tools/table_dump.py ft1          # extracted/ft1/tables/*.csv
    python tools/table_dump.py ft2
"""

from __future__ import annotations

import argparse
import csv
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from ftlib import tables  # noqa: E402
from ftlib.resfs import GameFS  # noqa: E402

REPO = Path(__file__).resolve().parent.parent


def write_records(path: Path, records, descs=None, desc_offset=0):
    cols = list(records[0].values.keys()) if records else []
    with path.open("w", encoding="utf-8-sig", newline="") as f:
        w = csv.writer(f)
        w.writerow(["index", "name"] + cols + (["description"] if descs is not None else []))
        for r in records:
            row = [r.index, r.name] + [r.values[c] for c in cols]
            if descs is not None:
                k = r.index + desc_offset
                row.append(descs[k].replace("\n", " / ").strip(" /") if k < len(descs) else "")
            w.writerow(row)


def write_dicts(path: Path, rows, extra_cols=()):
    if not rows:
        return
    cols = list(extra_cols) + [c for c in rows[0].keys() if c not in extra_cols]
    with path.open("w", encoding="utf-8-sig", newline="") as f:
        w = csv.DictWriter(f, fieldnames=cols)
        w.writeheader()
        w.writerows(rows)


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description="데이터 테이블 CSV 내보내기")
    ap.add_argument("game", choices=["ft1", "ft2"])
    args = ap.parse_args(argv)

    fs = GameFS(REPO / "private" / args.game)
    out = REPO / "work" / "extracted" / args.game / "tables"
    out.mkdir(parents=True, exist_ok=True)

    items = tables.parse_items(fs.read("data/item.dat"))
    write_records(out / "item.csv", items, tables.parse_descriptions(fs.read("data/itemcom.dat")))
    magic = tables.parse_magic(fs.read("data/magic.dat"), args.game)
    write_records(out / "magic.csv", magic, tables.parse_descriptions(fs.read("data/magiccom.dat")))
    races = tables.parse_races(fs.read("data/race.dat"))
    write_records(out / "race.csv", races, tables.parse_descriptions(fs.read("data/racecom.dat")),
                  tables.RACE_DESC_OFFSET)

    stage_rows = []
    data_dir = next(p for p in (REPO / "private" / args.game).iterdir() if p.is_dir() and p.name.lower() == "data")
    for p in sorted(data_dir.iterdir()):
        if p.name.lower().startswith("stage") and p.suffix.lower() == ".dat":
            for i, u in enumerate(tables.parse_stage(fs.read("data/" + p.name))):
                stage_rows.append({"file": p.stem.upper(), "slot": i, **u})
    write_dicts(out / "stage.csv", stage_rows)

    vis_name = "grplist.dat" if args.game == "ft1" else "vsllst.dat"
    write_dicts(out / "visuals.csv", tables.parse_visuals(fs.read("data/" + vis_name)))

    if fs.exists("data/sample.dat"):
        write_records(out / "sample.csv", tables.parse_samples(fs.read("data/sample.dat")))

    print(f"items={len(items)} magic={len(magic)} races={len(races)} stage_units={len(stage_rows)} -> {out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
