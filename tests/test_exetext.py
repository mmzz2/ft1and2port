"""Ft.exe에서 읽는 글 (P3, docs/PUBLIC_DIST_PLAN.md): 엔진이 실행할 때 Ft.exe에서 읽은 대화상자 템플릿과
메뉴 글이 Python PE 파서(tools/pe_resources.py)로 읽은 것과 같은지 (fttool exe-dump).

대화상자에는 엔진의 글 고침(tools/gen_dialogs.py의 TEXT_FIXES)이 들어간다.
"""

import struct
import subprocess
import sys
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO / "tools"))

pefile = pytest.importorskip("pefile")
from gen_dialogs import CLASSES, TEXT_FIXES, WANTED  # noqa: E402
from pe_resources import parse_dialog, read_sz_or_ord  # noqa: E402

from ftlib.buildpaths import FTTOOL  # noqa: E402
GAMES = {"ft1": REPO / "private" / "ft1", "ft2": REPO / "private" / "ft2"}

# 엔진이 찾는 메뉴 항목 (top 번호, 명령 번호, 팝업 글인지)
MENU_LOOKUPS = {
    "ft1": [(0, 40003), (0, 40004), (0, 40009), (0, 40010), (0, 40012), (0, 40028), (0, 40029), (0, 40030),
            (0, 40032), (2, 40018), (2, 40019), (3, 40020), (3, 40021), (3, 40022), (3, 40026), (3, 40031),
            (4, 40024), (4, 40025), (5, 40027)],
}
MENU_LOOKUPS["ft2"] = MENU_LOOKUPS["ft1"] + [(6, 40003), (6, 40004), (6, 40010), (6, 40012), (6, 40028),
                                             (6, 40029), (6, 40035)]
MENU_POPUPS = {"ft1": [(0, 40028)], "ft2": [(0, 40028), (6, 40028)]}

pytestmark = pytest.mark.skipif(not FTTOOL.exists(), reason="fttool 미빌드")


def resource(pe, rtype, rid):
    for t in pe.DIRECTORY_ENTRY_RESOURCE.entries:
        if t.id != rtype:
            continue
        for e in t.directory.entries:
            if e.id == rid:
                d = e.directory.entries[0].data.struct
                return pe.get_data(d.OffsetToData, d.Size)
    return None


def parse_menu_tree(data):
    """MENU 템플릿 → [(글, 명령 번호 또는 None, 자식 목록)]"""
    p = 4

    def level():
        nonlocal p
        items = []
        while p < len(data):
            flags = struct.unpack_from("<H", data, p)[0]
            p += 2
            if flags & 0x10:
                text, p = read_sz_or_ord(data, p)
                items.append((text, None, level()))
            else:
                mid = struct.unpack_from("<H", data, p)[0]
                p += 2
                text, p = read_sz_or_ord(data, p)
                items.append((text, mid, []))
            if flags & 0x80:
                break
        return items

    return level()


def find(items, cmd, parent=None):
    for text, mid, sub in items:
        if mid == cmd:
            return text, parent
        if sub:
            r = find(sub, cmd, text)
            if r:
                return r
    return None


def hx(s):
    return s.encode("cp949").hex().upper() if s else "-"


@pytest.mark.parametrize("game", ["ft1", "ft2"])
def test_exe_dump_matches_python(game):
    exe = GAMES[game] / "Ft.exe"
    if not exe.exists():
        pytest.skip("게임 데이터 없음")
    pe = pefile.PE(str(exe))
    lookups = [f"{t}:{c}" for t, c in MENU_LOOKUPS[game]] + [f"{t}:{c}:p" for t, c in MENU_POPUPS[game]]
    r = subprocess.run([str(FTTOOL), "exe-dump", str(GAMES[game]), *lookups], capture_output=True, text=True,
                       encoding="utf-8", errors="replace")
    assert r.returncode == 0, r.stderr
    got = r.stdout.splitlines()

    want = []
    for did in sorted(WANTED[game]):
        dl = parse_dialog(resource(pe, 5, did))
        x, y, w, h = dl["rect"]
        font, pt = dl.get("font") or ("", 0)
        want.append(f"D {did} {hx(dl['title'])} {dl['style']:08X} {x} {y} {w} {h} {hx(font)} {pt}")
        for c in dl["controls"]:
            cls = c["class"] if isinstance(c["class"], str) else CLASSES.get(c["class"], "?")
            cx, cy, cw, ch = c["rect"]
            text = c["text"] if isinstance(c["text"], str) else ""
            fix = TEXT_FIXES.get((game, did, text))
            if fix:
                text, cw = fix[0], fix[1] or cw
            cid = c["id"] if c["id"] < 0x10000 else -1
            if cid == 0xFFFF:
                cid = -1
            want.append(f"C {cid} {cls} {c['style']:08X} {hx(text)} {cx} {cy} {cw} {ch}")

    menu = parse_menu_tree(resource(pe, 4, 103))
    for t, c in MENU_LOOKUPS[game]:
        text, _ = find(menu[t][2], c)
        want.append(f"M {t}:{c} {hx(text)}")
    for t, c in MENU_POPUPS[game]:
        _, parent = find(menu[t][2], c)
        want.append(f"M {t}:{c}:p {hx(parent)}")
    assert got == want
