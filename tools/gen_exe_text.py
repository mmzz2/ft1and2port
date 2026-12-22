"""엔진 소스의 원본 exe 글(CP949 문자열 리터럴)을 XS(FT1 주소, FT2 주소, 길이)로 바꾼다.

    python tools/gen_exe_text.py [--dry-run] [파일...]

공개 배포판은 exe에서 옮긴 글을 엔진에 넣지 않고 사용자의 Ft.exe에서 읽는다 (docs/PUBLIC_DIST_PLAN.md 4절,
engine/game/exetext.h). 이어 붙은 리터럴("가" "나")은 하나로 본다. CP949 바이트(0x80 이상)가 있는 것만.
exe의 .data/.rdata에서 NUL로 끝나는 같은 글을 먼저 찾고, 없으면 긴 글의 일부를 찾는다.
어느 exe에도 없는 글(메뉴·대화상자 리소스, Windows 글, 엔진이 더한 글)은 그대로 두고 목록만 출력한다.
"""
from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

import pefile

REPO = Path(__file__).resolve().parent.parent
EXES = {"ft1": REPO / "private" / "ft1" / "Ft.exe", "ft2": REPO / "private" / "ft2" / "backup" / "Ft.exe"}
SKIP = {"dialog_res_ft1.inc", "dialog_res_ft2.inc", "import_table.inc", "cp949_table.inc"}


class Exe:
    def __init__(self, path: Path):
        self.pe = pefile.PE(str(path))
        self.data = path.read_bytes()
        self.base = self.pe.OPTIONAL_HEADER.ImageBase
        self.secs = [(s.PointerToRawData, s.SizeOfRawData, s.VirtualAddress, s.Name.rstrip(b"\0"))
                     for s in self.pe.sections]

    def va(self, off: int) -> int | None:
        for raw, size, rva, name in self.secs:
            if raw <= off < raw + size and name in (b".data", b".rdata", b"DATA", b"CONST"):
                return self.base + rva + off - raw
        return None

    def find(self, b: bytes) -> int:
        """NUL로 끝나는 같은 글 (앞이 NUL이거나 파일 처음), 없으면 아무 곳. 데이터 영역만. 없으면 0"""
        for want_whole in (True, False):
            pat = b + b"\0" if want_whole else b
            start = 0
            while True:
                i = self.data.find(pat, start)
                if i < 0:
                    break
                start = i + 1
                if want_whole and i > 0 and self.data[i - 1] != 0:
                    continue
                v = self.va(i)
                if v is not None:
                    return v
        return 0


def unescape(body: str) -> bytes:
    out = bytearray()
    i = 0
    while i < len(body):
        c = body[i]
        if c != "\\":
            out += c.encode("utf-8")
            i += 1
            continue
        n = body[i + 1]
        if n == "x":
            m = re.match(r"[0-9A-Fa-f]+", body[i + 2:])
            out.append(int(m.group(0), 16) & 0xFF)
            i += 2 + len(m.group(0))
        elif n in "01234567":
            m = re.match(r"[0-7]{1,3}", body[i + 1:])
            out.append(int(m.group(0), 8) & 0xFF)
            i += 1 + len(m.group(0))
        else:
            out += {"n": b"\n", "t": b"\t", "r": b"\r", "\\": b"\\", '"': b'"', "'": b"'", "?": b"?",
                    "a": b"\a", "b": b"\b", "f": b"\f", "v": b"\v"}[n]
            i += 2
    return bytes(out)


def literal_runs(src: str):
    """(시작, 끝, 바이트) : 공백만 사이에 둔 문자열 리터럴 묶음. 주석·문자 리터럴·전처리 #include는 건너뜀"""
    i, n = 0, len(src)
    run = None  # [start, end, bytes, ok]
    line_start = True
    while i < n:
        c = src[i]
        if src.startswith("//", i):
            j = src.find("\n", i)
            i = n if j < 0 else j
            continue
        if src.startswith("/*", i):
            j = src.find("*/", i + 2)
            i = n if j < 0 else j + 2
            continue
        if c == "#" and line_start:  # 전처리 줄 (#include "...")
            j = src.find("\n", i)
            if run:
                yield run
                run = None
            i = n if j < 0 else j
            continue
        if c == "\n":
            line_start = True
            i += 1
            continue
        if c in " \t\r":
            i += 1
            continue
        line_start = False
        if c == "'":
            j = i + 1
            while src[j] != "'":
                j += 2 if src[j] == "\\" else 1
            if run:
                yield run
                run = None
            i = j + 1
            continue
        if c == '"':
            prev = src[i - 1] if i > 0 else ""
            if prev.isalnum() or prev == "_":  # u8"", L"", R"" 등: 바꾸지 않음
                raw = prev == "R"
                if raw:
                    m = re.match(r'"([^(]*)\(', src[i:])
                    end = src.find(")" + m.group(1) + '"', i)
                    i = end + len(m.group(1)) + 2
                else:
                    j = i + 1
                    while src[j] != '"':
                        j += 2 if src[j] == "\\" else 1
                    i = j + 1
                if run:
                    yield run
                    run = None
                continue
            j = i + 1
            while src[j] != '"':
                j += 2 if src[j] == "\\" else 1
            b = unescape(src[i + 1:j])
            if run:
                run[1] = j + 1
                run[2] += b
            else:
                run = [i, j + 1, b]
            i = j + 1
            continue
        if run:
            yield run
            run = None
        i += 1
    if run:
        yield run


def process(path: Path, exes: dict, dry: bool, report: list) -> int:
    raw = path.read_bytes().decode("utf-8")
    crlf = "\r\n" in raw
    src = raw.replace("\r\n", "\n")
    out = []
    last = 0
    count = 0
    for start, end, b in literal_runs(src):
        if not any(x >= 0x80 for x in b):
            continue
        v1, v2 = exes["ft1"].find(b), exes["ft2"].find(b)
        line = src.count("\n", 0, start) + 1
        if not v1 and not v2:
            report.append(f"{path.relative_to(REPO).as_posix()}:{line}: exe에 없음: {b.decode('cp949', 'replace')!r}")
            continue
        out.append(src[last:start])
        out.append(f"XS(0x{v1:08X}u, 0x{v2:08X}u, {len(b)})")
        last = end
        count += 1
    out.append(src[last:])
    if count and not dry:
        text = "".join(out)
        if crlf:
            text = text.replace("\n", "\r\n")
        path.write_bytes(text.encode("utf-8"))
    return count


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--dry-run", action="store_true")
    ap.add_argument("files", nargs="*", type=Path)
    a = ap.parse_args()
    exes = {k: Exe(p) for k, p in EXES.items()}
    files = a.files or sorted(p for p in (REPO / "engine").rglob("*") if p.suffix in (".cpp", ".h", ".inc"))
    report = []
    total = 0
    for f in files:
        if f.name in SKIP or f.name == "exetext.h":
            continue
        n = process(f.resolve(), exes, a.dry_run, report)
        if n:
            print(f"{f.relative_to(REPO).as_posix() if f.is_absolute() else f}: {n}")
        total += n
    print(f"바꾼 글 {total}개")
    for r in report:
        print(r)
    return 0


if __name__ == "__main__":
    sys.exit(main())
