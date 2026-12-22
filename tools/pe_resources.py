"""원본 exe의 메뉴·다이얼로그 리소스를 텍스트로 덤프한다.

사용법:
    python tools/pe_resources.py ft1/Ft.exe [-o private/docs/re/ft1_resources.md]  (원작 글이라 저장소 밖 private/에)

Win32 UI(메뉴, 다이얼로그)를 게임 내부 UI로 다시 만들 때 기능 목록으로 쓴다.
문자열은 리소스 언어에 맞춰 CP949로 해석한다 (한국어판).
"""

from __future__ import annotations

import argparse
import struct
import sys
from pathlib import Path

import pefile

CTRL_CLASS = {0x80: "BUTTON", 0x81: "EDIT", 0x82: "STATIC", 0x83: "LISTBOX", 0x84: "SCROLLBAR", 0x85: "COMBOBOX"}


def read_sz_or_ord(data: bytes, p: int):
    """다이얼로그 템플릿의 sz_Or_Ord 필드 (UTF-16)."""
    w = struct.unpack_from("<H", data, p)[0]
    if w == 0x0000:
        return "", p + 2
    if w == 0xFFFF:
        return struct.unpack_from("<H", data, p + 2)[0], p + 4
    end = p
    while struct.unpack_from("<H", data, end)[0] != 0:
        end += 2
    return data[p:end].decode("utf-16-le", "replace"), end + 2


def align4(p: int) -> int:
    return (p + 3) & ~3


def parse_dialog(data: bytes) -> dict:
    sig = struct.unpack_from("<HH", data, 0)
    if sig == (1, 0xFFFF):  # DLGTEMPLATEEX
        _, _, help_id, ex_style, style, n, x, y, cx, cy = struct.unpack_from("<HHIIIHhhhh", data, 0)
        p = 26
        ex = True
    else:
        style, ex_style, n, x, y, cx, cy = struct.unpack_from("<IIHhhhh", data, 0)
        p = 18
        ex = False
    menu, p = read_sz_or_ord(data, p)
    cls, p = read_sz_or_ord(data, p)
    title, p = read_sz_or_ord(data, p)
    font = None
    if style & 0x40:  # DS_SETFONT
        if ex:
            size, weight, italic, charset = struct.unpack_from("<HHBB", data, p)
            p += 6
        else:
            size = struct.unpack_from("<H", data, p)[0]
            p += 2
        face, p = read_sz_or_ord(data, p)
        font = (face, size)
    ctrls = []
    for _ in range(n):
        p = align4(p)
        if ex:
            _, ex_style_c, style_c, cx_, cy_, cw, ch, cid = struct.unpack_from("<IIIhhhhI", data, p)
            p += 24
        else:
            style_c, ex_style_c, cx_, cy_, cw, ch, cid = struct.unpack_from("<IIhhhhH", data, p)
            p += 18
        ccls, p = read_sz_or_ord(data, p)
        ctext, p = read_sz_or_ord(data, p)
        extra = struct.unpack_from("<H", data, p)[0]
        p += 2 + extra
        if isinstance(ccls, int):
            ccls = CTRL_CLASS.get(ccls, hex(ccls))
        ctrls.append({"id": cid, "class": ccls, "text": ctext, "rect": (cx_, cy_, cw, ch), "style": style_c})
    return {"title": title, "rect": (x, y, cx, cy), "style": style, "font": font, "controls": ctrls}


def parse_menu(data: bytes) -> list[str]:
    """표준 MENU 템플릿 → 들여쓰기 문자열 목록."""
    p = 4  # MENUHEADER
    lines = []
    depth = 0
    stack = []
    while p < len(data):
        flags = struct.unpack_from("<H", data, p)[0]
        p += 2
        if flags & 0x10:  # MF_POPUP
            text, p = read_sz_or_ord(data, p)
            lines.append("  " * depth + f"[{text}]")
            stack.append(flags & 0x80)
            depth += 1
            continue
        mid = struct.unpack_from("<H", data, p)[0]
        p += 2
        text, p = read_sz_or_ord(data, p)
        lines.append("  " * depth + (f"{mid:5d}  {text}" if text else "  ----"))
        if flags & 0x80:  # MF_END
            while True:
                depth -= 1
                if not stack:
                    return lines
                end_popup = stack.pop()
                if not end_popup:
                    break
    return lines


def dump(path: Path) -> str:
    pe = pefile.PE(str(path))
    out = [f"# {path.as_posix()} 리소스", ""]
    for t in pe.DIRECTORY_ENTRY_RESOURCE.entries:
        tid = t.id
        if tid not in (pefile.RESOURCE_TYPE["RT_MENU"], pefile.RESOURCE_TYPE["RT_DIALOG"]):
            continue
        for e in t.directory.entries:
            name = e.name.string.decode() if e.name else e.id
            for lang in e.directory.entries:
                d = lang.data.struct
                data = pe.get_data(d.OffsetToData, d.Size)
                if tid == pefile.RESOURCE_TYPE["RT_MENU"]:
                    out += [f"## MENU {name}", "", "```"] + parse_menu(data) + ["```", ""]
                else:
                    dlg = parse_dialog(data)
                    out.append(f"## DIALOG {name} — {dlg['title']!r} {dlg['rect'][2]}x{dlg['rect'][3]} font={dlg['font']}")
                    out.append("")
                    out.append("| id | class | text | x,y,w,h |")
                    out.append("|---:|---|---|---|")
                    for c in dlg["controls"]:
                        text = str(c["text"]).replace("|", "\\|").replace("\n", " ")
                        out.append(f"| {c['id']} | {c['class']} | {text} | {','.join(map(str, c['rect']))} |")
                    out.append("")
    return "\n".join(out)


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description="메뉴·다이얼로그 리소스 덤프")
    ap.add_argument("exe", type=Path)
    ap.add_argument("-o", "--out", type=Path)
    args = ap.parse_args(argv)
    text = dump(args.exe)
    if args.out:
        args.out.parent.mkdir(parents=True, exist_ok=True)
        args.out.write_text(text, encoding="utf-8", newline="\n")
        print(args.out)
    else:
        sys.stdout.buffer.write(text.encode("utf-8"))
    return 0


if __name__ == "__main__":
    sys.exit(main())
