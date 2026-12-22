"""공개 배포판 글꼴: Noto Sans KR·Noto Serif KR(OFL)로 엔진용 비트맵 글꼴(.ftf)을 만든다 (docs/PUBLIC_DIST_PLAN.md 5절).

원본 글꼴(굴림체·바탕체·바탕, tools/make_fonts.py가 Windows GDI로 뜬 fonts/ft?)은 배포할 수 없으므로,
같은 파일 이름·크기·글자 목록으로 Noto 글리프를 떠서 fonts-pub/ft?에 둔다 (git 제외).
굴림·굴림체 → Noto Sans KR, 바탕·바탕체 → Noto Serif KR (명조, P6).
APK에 들어가며, PC 도구가 원본 글꼴로 만든 글꼴(game/fontgen.h)을 함께 가져오면 그쪽을 쓴다.
원본 .ftf는 읽지 않는다. 배치가 원본과 맞도록 칸 크기는 GDI 규칙을 따른다:

- 줄 높이 cy = 요청 높이 (1이면 2), 기준선 otmAscent = floor(높이 × 0.86 + 0.4) (원본 굴림·바탕과 같은 값).
- 고정폭(FT1 굴림체·바탕체): 반각 = ceil(높이/2) + 굵게, 전각 = 2 × ceil(높이/2) + 굵게 (굵게 = 1, GDI 합성 굵게의 1px).
- 가변폭(FT2 바탕, UI 굴림): 한글·자모·한자 = 줄 높이 + 굵게, 그 밖의 글자는 Noto 폭.
- 칸 밖으로 나오는 글리프(영문 아랫부분, 고정폭보다 넓은 글자)는 칸에 맞게 조금 줄인다.
- 글리프는 칸 가운데, 기울임은 기준선 기준으로 기울인다 (GDI 합성 기울임처럼).

    python tools/make_fonts_noto.py              # fonts-pub/ft1, fonts-pub/ft2
    python tools/make_fonts_noto.py --game ft2 --out <폴더>

.ftf 형식은 tools/make_fonts.py와 같다.
"""

from __future__ import annotations

import argparse
import math
import shutil
import struct
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageFont

sys.path.insert(0, str(Path(__file__).resolve().parent))

from make_fonts import EXTRA_FONTS, FONTS, SIZES, UI_FONTS, _code, charset, game_fs  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
NOTO = REPO / "work" / "third_party" / "fonts" / "Noto_Sans_KR"
SERIF = REPO / "work" / "third_party" / "fonts" / "Noto_Serif_KR"
SERIF_FACES = {"바탕", "바탕체"}


# 굵기: 원본 GDI 합성 굵게(1px 번짐)와 화면으로 비교해 골랐다. Bold는 원본보다 훨씬 굵다.
# 명조는 작은 크기에서 가는 획이 끊기므로 14px까지 Bold
def face_file(face: str, weight: int, h: int) -> Path:
    if face in SERIF_FACES:
        return SERIF / "static" / ("NotoSerifKR-Bold.ttf" if h <= 14 else "NotoSerifKR-SemiBold.ttf")
    if weight < 700:
        return NOTO / "static" / "NotoSansKR-Regular.ttf"
    return NOTO / "static" / ("NotoSansKR-SemiBold.ttf" if h <= 20 else "NotoSansKR-Medium.ttf")


FIXED = {"굴림체", "바탕체"}
ITALIC_SLANT = 0.22  # 기준선 위 1px마다 오른쪽으로 (GDI 합성 기울임과 비슷하게)
THRESHOLD = 110  # 회색 글리프 → 1비트 (0~255)


def ascent_of(h: int) -> int:
    return 2 if h <= 1 else math.floor(h * 0.86 + 0.4)


def is_wide(ch: str) -> bool:
    o = ord(ch)
    return 0xAC00 <= o <= 0xD7A3 or 0x3130 <= o <= 0x318F or 0x4E00 <= o <= 0x9FFF or 0xF900 <= o <= 0xFAFF


def fit(g: np.ndarray, top: int, left: int, cy: int, width: int | None) -> tuple[np.ndarray, int, int]:
    """칸(세로 0~cy, 고정폭이면 가로 0~width) 밖으로 나오는 잉크는 글리프를 조금 줄여 칸에 넣는다.

    원본 글꼴의 글리프는 모두 칸 안에 있다. Noto는 영문 아랫부분(g·j·p)·괄호 등이 1~2px 길고,
    고정폭 반각 칸보다 넓은 글자(M·W·%·@)가 있다."""
    ink = g >= THRESHOLD
    rows = np.flatnonzero(ink.any(axis=1))
    cols = np.flatnonzero(ink.any(axis=0))
    if not len(rows):
        return g, top, left
    g = g[rows[0]:rows[-1] + 1, cols[0]:cols[-1] + 1]
    top += int(rows[0])
    left += int(cols[0])
    gh, gw = g.shape
    nh, nw = gh, gw
    if top < 0 or top + gh > cy:
        nh = min(gh, cy)
        top = min(max(top, 0), cy - nh)
    if width is not None and (left < 0 or left + gw > width):
        nw = min(gw, width)
        left = min(max(left, 0), width - nw)
    if (nh, nw) != (gh, gw):
        g = np.asarray(Image.fromarray(g).resize((nw, nh), Image.LANCZOS))
    return g, top, left


def build(face: str, h: int, weight: int, italic: bool, chars: list[str]) -> bytes:
    font = ImageFont.truetype(str(face_file(face, weight, h)), max(h, 1))
    pa, _ = font.getmetrics()  # Pillow 원점(위) → 기준선
    bold = 1 if weight >= 700 else 0
    cy = max(h, 2)
    asc = ascent_of(h)
    half = (h + 1) // 2
    entries = []
    blob = bytearray()
    for ch in sorted(chars, key=_code):
        wide = len(ch.encode("cp949")) == 2
        noto_adv = font.getlength(ch)
        if face in FIXED:
            adv = (2 * half if wide else half) + bold
        elif is_wide(ch):
            adv = cy + bold
        else:
            adv = max(1, round(noto_adv)) + bold
        mask, (ox, oy) = font.getmask2(ch, mode="L")
        w, gh = mask.size
        left = top = 0
        bits = b""
        if w and gh:
            g = np.asarray(mask, dtype=np.uint8).reshape(gh, w)
            top = oy - pa + asc
            left = ox + int(round((adv - bold - noto_adv) / 2))
            g, top, left = fit(g, top, left, cy, adv if face in FIXED else None)
            a = g >= THRESHOLD
            gh, w = a.shape
            if italic:
                shifts = [round((asc - (top + r)) * ITALIC_SLANT) for r in range(gh)]
                lo, hi = min(shifts), max(shifts)
                b = np.zeros((gh, w + hi - lo), dtype=bool)
                for r, s in enumerate(shifts):
                    b[r, s - lo:s - lo + w] = a[r]
                a, left = b, left + lo
            rows = np.flatnonzero(a.any(axis=1))
            cols = np.flatnonzero(a.any(axis=0))
            if len(rows):
                a = a[rows[0]:rows[-1] + 1, cols[0]:cols[-1] + 1]
                top += int(rows[0])
                left += int(cols[0])
                gh, w = a.shape
                bits = np.packbits(a.astype(np.uint8), axis=1).tobytes()
            else:
                w = gh = 0
        else:
            w = gh = 0
        entries.append(struct.pack("<HhhhHHI", _code(ch), adv, left, top, w, gh, len(blob)))
        blob += bits
    head = b"FTF2" + struct.pack("<HHhHI", h, cy, asc, 0, len(entries))
    return head + b"".join(entries) + bytes(blob)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--game", choices=["ft1", "ft2"], action="append")
    ap.add_argument("--out", default=str(REPO / "work" / "fonts-pub"))
    args = ap.parse_args()
    for game in args.game or ["ft1", "ft2"]:
        chars = charset(game_fs(game), game)  # 원본이 없으면 make_fonts.DATA_CHARS
        out = Path(args.out) / game
        out.mkdir(parents=True, exist_ok=True)
        jobs = [(n, f, w, i, SIZES) for n, f, w, i in FONTS[game]] + UI_FONTS + EXTRA_FONTS[game]
        for name, face, weight, italic, sizes in jobs:
            for h in sizes:
                (out / f"{name}_{h}.ftf").write_bytes(build(face, h, weight, italic, chars))
            print(f"{game} {name}: {len(chars)} glyphs x {len(sizes)} sizes")
        shutil.copy(NOTO / "OFL.txt", out / "OFL.txt")
        shutil.copy(SERIF / "OFL.txt", out / "OFL-NotoSerifKR.txt")
    return 0


if __name__ == "__main__":
    sys.exit(main())
