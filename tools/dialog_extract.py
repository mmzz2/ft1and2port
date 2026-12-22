"""이벤트 스크립트에서 대화 명령만 뽑아 엔진 대화 미리보기 스크립트로 만든다.

이벤트 VM이 엔진에 들어오기 전까지 ftdesktop --dialog / fttool render-message로 대화창을
확인하는 용도다. 분기·호출은 따르지 않고 라벨부터 파일 순서대로 face_top/face_bottom/text/
set_string(FT2 주인공 이름)/wait_click만 옮긴다.

    python tools/dialog_extract.py ft1 event01.dat > out/dlg.txt
    python tools/dialog_extract.py ft1 event01.dat --label begin --until complete
"""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from ftlib import event  # noqa: E402
from ftlib.resfs import GameFS  # noqa: E402

REPO = Path(__file__).resolve().parent.parent


def extract(game: str, name: str, label: str | None = None, until: str | None = None) -> list[str]:
    fs = GameFS(REPO / "private" / game)
    sc = event.parse(fs.read("data/" + name), game)
    labels = {n.lower(): off for n, off in sc.labels}
    start = labels[label.lower()] if label else 0
    end = labels[until.lower()] if until else None
    out = []
    for ins in sc.instrs:
        if ins.offset < start or (end is not None and ins.offset >= end):
            continue
        if ins.name in ("face_top", "face_bottom"):
            face = ins.args[0]
            expr = ins.args[1] if len(ins.args) > 1 and ins.args[1] else ""
            out.append(f"{ins.name} {face} {expr}".rstrip())
        elif ins.name == "text":
            out.append("text " + ins.args[0].encode("cp949").hex())
        elif ins.name == "set_string":
            out.append("name " + ins.args[0].encode("cp949").hex())
        elif ins.name == "wait_click":
            out.append("click")
    return out


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("game", choices=["ft1", "ft2"])
    ap.add_argument("event")
    ap.add_argument("--label")
    ap.add_argument("--until")
    args = ap.parse_args()
    sys.stdout.write("\n".join(extract(args.game, args.event, args.label, args.until)) + "\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
