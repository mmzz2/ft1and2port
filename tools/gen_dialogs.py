"""원본 Ft.exe의 대화상자 템플릿을 엔진용 C++ 표로 만든다 (engine/game/dialog_res_ft1.inc).

    python tools/gen_dialogs.py private/ft1/Ft.exe engine/game/dialog_res_ft1.inc
    python tools/gen_dialogs.py private/ft2/backup/Ft.exe engine/game/dialog_res_ft2.inc --game ft2

글은 CP949 바이트 그대로 \\x 이스케이프. 좌표는 대화상자 단위(DLU).
"""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

import pefile

sys.path.insert(0, str(Path(__file__).resolve().parent))
from pe_resources import parse_dialog  # noqa: E402

WANTED = {
    "ft1": [107, 109, 117, 118, 119, 121, 124, 143, 144, 145, 150, 151, 152, 153, 160],
    # FT2: 리소스 전부 (tools/pe_resources.py로 덤프)
    "ft2": [107, 109, 117, 118, 119, 121, 124, 126, 143, 144, 145, 147, 150, 151, 152, 153, 154, 156, 160, 162, 163],
}
# 원본 한국어판 글 고침 (엔진 추가): (게임, 대화상자, 원래 글) → (새 글, 새 폭 DLU 또는 None)
TEXT_FIXES = {
    ("ft1", 119, "방구"): ("방어구", 28),  # 유니트 일람 - 장비: 방구 → 방어구 (목록이 x 35부터라 폭 28까지 넓힘)
    # FT2 한국어판 장비 쪽: 이름표가 한 칸씩 어긋나 있다 (1036 방어구 칸에 '소지물', 1037 장비1에 '방패',
    # 1034 장비2에 '장비1', 1032 소지품에 '장비2'). 칸 내용에 맞춘다 (원본과 다른 점)
    ("ft2", 119, "소지물"): ("방어구", 25),
    ("ft2", 119, "방패"): ("장비1", 0),
    ("ft2", 119, "장비1"): ("장비2", 0),
    ("ft2", 119, "장비2"): ("소지품", 0),
}

CLASSES = {0x80: "BUTTON", 0x81: "EDIT", 0x82: "STATIC", 0x83: "LISTBOX", 0x84: "SCROLLBAR", 0x85: "COMBOBOX"}


def esc(s) -> str:
    if isinstance(s, int):
        return ""
    b = str(s).encode("cp949")
    out = []
    prev_hex = False
    for c in b:
        ch = chr(c)
        if c >= 0x80 or c < 0x20 or ch in '"\\':
            out.append("\\x%02X" % c)
            prev_hex = True
        else:
            if prev_hex and ch in "0123456789abcdefABCDEF":
                out.append('" "')  # 이스케이프 뒤의 16진 글자 끊기
            out.append(ch)
            prev_hex = False
    return '"' + "".join(out) + '"'


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("exe", type=Path)
    ap.add_argument("out", type=Path)
    ap.add_argument("--game", choices=["ft1", "ft2"], default="ft1")
    a = ap.parse_args()
    wanted = WANTED[a.game]
    prefix = "kFt2" if a.game == "ft2" else "k"
    pe = pefile.PE(str(a.exe))
    dialogs = {}
    for t in pe.DIRECTORY_ENTRY_RESOURCE.entries:
        if t.id != pefile.RESOURCE_TYPE["RT_DIALOG"]:
            continue
        for e in t.directory.entries:
            if e.id not in wanted:
                continue
            d = e.directory.entries[0].data.struct
            dialogs[e.id] = parse_dialog(pe.get_data(d.OffsetToData, d.Size))
    lines = ["// tools/gen_dialogs.py가 원본 Ft.exe 대화상자 템플릿에서 만든 파일. 고치지 말 것", ""]
    for did in wanted:
        dl = dialogs[did]
        lines.append(f"static const DialogControl {prefix}Dlg{did}Controls[] = {{")
        for c in dl["controls"]:
            cls = c["class"] if isinstance(c["class"], str) else CLASSES.get(c["class"], "?")
            x, y, w, h = c["rect"]
            text = c["text"]
            fix = TEXT_FIXES.get((a.game, did, text)) if isinstance(text, str) else None
            if fix:
                text = fix[0]
                w = fix[1] or w
            cid = c["id"] if c["id"] < 0x10000 else -1
            if cid == 0xFFFF:
                cid = -1
            lines.append(f'    {{{cid}, "{cls}", 0x{c["style"]:08X}u, {esc(text)}, {x}, {y}, {w}, {h}}},')
        lines.append("};")
    lines.append("")
    lines.append(f"static const DialogTemplate {prefix}DialogTemplates[] = {{")
    for did in wanted:
        dl = dialogs[did]
        x, y, w, h = dl["rect"]
        n = len(dl["controls"])
        font, pt = dl.get("font") or ("", 0)
        lines.append(f"    {{{did}, {esc(dl['title'])}, 0x{dl['style']:08X}u, {x}, {y}, {w}, {h}, {prefix}Dlg{did}Controls, {n}, "
                     f"{esc(font)}, {pt}}},")
    lines.append("};")
    a.out.write_text("\n".join(lines) + "\n", encoding="utf-8")
    return 0


if __name__ == "__main__":
    sys.exit(main())
