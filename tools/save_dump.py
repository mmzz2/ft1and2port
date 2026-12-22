"""세이브 파일 내용을 사람이 읽을 수 있게 출력한다.

사용법:
    python tools/save_dump.py ft1 0          # save00.dat
    python tools/save_dump.py ft2 --all      # 비어 있지 않은 모든 슬롯 요약
"""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from ftlib import savefmt  # noqa: E402
from ftlib.resfs import GameFS  # noqa: E402

REPO = Path(__file__).resolve().parent.parent


def describe(s: savefmt.Save, verbose: bool = True) -> str:
    t = s.saved_at
    head = (f"stage={s.stage} turn={s.turn} bgm={s.bgm} money={s.money} "
            f"saved={t[0]:04d}-{t[1]:02d}-{t[3]:02d} {t[4]:02d}:{t[5]:02d}:{t[6]:02d}")
    if s.episode_name:
        head += f" episode={s.episode_name!r}"
    if s.objective:
        head += f" objective={s.objective!r}"
    lines = [head]
    if not verbose:
        return head
    lines.append("items: " + ", ".join(f"{i}x{n}" for i, n in s.items if i))
    lines.append("vars: " + ", ".join(f"{i}={v}" for i, v in enumerate(s.vars) if v))
    if s.town:
        lines.append(f"town: highlight={s.town.highlight} evening={s.town.evening} night={s.town.night} "
                     f"c72c={s.town.flag_c72c} menu={[i for i, v in enumerate(s.town.menu) if v]}")
    lines.append("units:")
    for u in s.units:
        if u.empty:
            continue
        f = {n.rstrip("?"): u.words[i] for i, n in savefmt.UNIT_FIELDS}
        lines.append(
            f"  #{u.index:2d} id={f['id']:3d} race={f['race']:3d} Lv{f['level']:<3d} pos=({u.x},{u.y}) dir={f['dir']} "
            f"st={u.status} ai={u.ai} HP {f['hp']}/{f['max_hp']} MP {f['mp']}/{f['max_mp']} exp={f['exp']} "
            f"atk/def/int/res/agi={f['atk']}/{f['def']}/{f['int']}/{f['res']}/{f['agi']} "
            f"wpn={f['weapon']} arm={f['armor']} eq={f['equip1']},{f['equip2']} "
            f"magic={[m for m in u.magic if m]} tail={[w for w in u.words[38:0x36] if w]}"
        )
    return "\n".join(lines)


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description="세이브 파일 덤프")
    ap.add_argument("game", choices=["ft1", "ft2"])
    ap.add_argument("slot", nargs="?", type=int)
    ap.add_argument("--all", action="store_true")
    args = ap.parse_args(argv)

    fs = GameFS(REPO / "private" / args.game)
    slots = range(32) if args.all else [args.slot]
    for slot in slots:
        rel = f"save/save{slot:02d}.dat"
        if not fs.exists(rel):
            continue
        data = fs.read(rel)
        if not data:
            continue
        s = savefmt.parse(data, args.game)
        print(f"[{rel}] " + describe(s, verbose=not args.all))
    return 0


if __name__ == "__main__":
    sys.exit(main())
