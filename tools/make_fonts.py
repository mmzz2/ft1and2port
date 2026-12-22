"""엔진용 비트맵 글꼴(.ftf)을 Windows GDI로 만든다 (Windows 전용).

원본은 GDI 글꼴(FT1 굴림체·바탕체, FT2 바탕)로 글자를 그린다. 엔진은 Android에서도
같은 결과를 내야 하므로, 이 PC의 GDI가 그린 글리프를 그대로 떠서 파일로 둔다.
글꼴 파일은 Windows 글꼴에서 나온 것이라 저장소에 넣지 않는다 (/fonts/는 .gitignore).

    python tools/make_fonts.py            # fonts/ft1, fonts/ft2 생성
    python tools/make_fonts.py --game ft1

.ftf 형식 (리틀 엔디언):
    "FTF2", u16 요청 높이, u16 cy(GetTextExtentPoint32 높이), i16 otmAscent, u16 0, u32 글리프 수
    글리프 × n (코드 오름차순, 16바이트):
        u16 코드 (CP949: 1바이트 글자는 그 값, 2바이트 글자는 lead << 8 | trail)
        i16 advance, i16 left, i16 top (TextOut 원점 기준), u16 w, u16 h, u32 비트맵 오프셋
    비트맵: 행마다 (w + 7) / 8 바이트, MSB가 왼쪽 픽셀
"""

from __future__ import annotations

import argparse
import re
import struct
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))

from ftlib import event  # noqa: E402
from ftlib.resfs import GameFS  # noqa: E402

REPO = Path(__file__).resolve().parent.parent

# 원본이 요청하는 크기: 기본 16, 제목 48·60, 이벤트 [Snn] (1, 8, 10, 12, 14, 16, 20, 24, 32, 48)
SIZES = [1, 8, 10, 12, 14, 16, 20, 24, 32, 48, 60]

# 게임별 글꼴 (파일 이름, 글꼴 이름, 굵기, 기울임). 엔진 text.cpp의 선택 규칙과 맞춘다.
FONTS = {
    "ft1": [("gulimche_b", "굴림체", 700, False), ("batangche_bi", "바탕체", 700, True)],
    "ft2": [("batang_b", "바탕", 700, False), ("batang_bi", "바탕", 700, True)],
}
# Win32 모양 UI (엔진 win32ui.cpp): 메뉴 = 굴림 9pt(12px), 대화상자 System 글꼴 = 한국어 Windows 시스템 글꼴(16px, 굵게)
UI_FONTS = [("gulim", "굴림", 400, False, [12]), ("gulim_b", "굴림", 700, False, [16])]
# 비주얼 장면(op 34, 엔진 visual.cpp)의 글 (FUN_00404af3): 스타일 0~2 굴림체, 3~4 바탕체, 굵게.
# 크기 0x12·0x18·0x24, /L = ×1.2, /S = ×0.8 (24 → 28, 19)
EXTRA_FONTS = {
    "ft1": [
        ("gulimche_b", "굴림체", 700, False, [18, 19, 28, 36]),
        ("batangche_b", "바탕체", 700, False, [18, 19, 24, 28, 36]),
        ("batangche_bi", "바탕체", 700, True, [18, 19, 28, 36]),
    ],
    # FT2 비주얼 장면 크레딧 (data\STAFF.LST /SIZE:23·26·28/, 글꼴은 늘 바탕)
    # 에피소드 제목 (op 3B, FUN_004420b0): "N일째" 0x2D, 「이름」 0x276 / 이름 길이 (최대 0x3C) → 35·37·45·48·57·60
    "ft2": [("batang_b", "바탕", 700, False, [23, 26, 28]), ("batang_bi", "바탕", 700, True, [35, 37, 45, 57])],
}


# 게임 데이터(이벤트 대사)에만 나오는 글자: 아래 기본 행 밖의 CP949 글자.
# 원본 폴더가 없을 때(공개판만 빌드할 때) 이 목록을 쓴다. 원본과 같은지는 tests/test_fonts_pub.py가 본다
DATA_CHARS = {"ft1": "", "ft2": "\ud07f"}


def game_fs(game: str) -> GameFS | None:
    """private/<game> 원본 폴더 (없으면 None)"""
    d = REPO / "private" / game
    return GameFS(d) if d.is_dir() else None


def charset(fs: GameFS | None, game: str) -> list[str]:
    """글꼴에 넣을 글자: ASCII, KS X 1001 기호·자모·한글 행, 게임 데이터에 나오는 글자 (fs가 None이면 DATA_CHARS)"""
    chars: set[str] = {chr(c) for c in range(0x20, 0x7F)}
    # KS X 1001 기호·자모 행(0xA1~0xAC)과 한글 행(0xB0~0xC8)
    for lead in list(range(0xA1, 0xAD)) + list(range(0xB0, 0xC9)):
        for trail in range(0xA1, 0xFF):
            try:
                chars.add(bytes([lead, trail]).decode("cp949"))
            except UnicodeDecodeError:
                pass
    # 게임 데이터에 나오는 글자 (한자 등)
    if fs is None:
        chars.update(DATA_CHARS[game])
    for key in list(fs._index) if fs is not None else []:
        if re.match(r"data/event\d+\.dat$", key):
            for ins in event.parse(fs.read(key), game).instrs:
                for a in ins.args:
                    if isinstance(a, str):
                        chars.update(a)
    return sorted(c for c in chars if _code(c) is not None)


def _code(ch: str) -> int | None:
    try:
        b = ch.encode("cp949")
    except UnicodeEncodeError:
        return None
    if len(b) == 1:
        return b[0]
    if len(b) == 2:
        return b[0] << 8 | b[1]
    return None


def build(face: str, height: int, weight: int, italic: bool, chars: list[str]) -> bytes:
    from ftlib.gdifont import GdiFont  # Windows 전용 (글자 목록 charset은 다른 OS에서도 씀)

    with GdiFont(face, height, weight, italic) as f:
        if f.selected_face != face:
            raise RuntimeError(f"글꼴 {face}이(가) 없습니다 (선택된 글꼴: {f.selected_face})")
        cy = f.extent("A")[1]
        ascent = f.ascent
        entries = []
        blob = bytearray()
        for ch in sorted(chars, key=_code):
            adv, gcy, left, top, w, h, mask = f.glyph(ch)
            assert gcy == cy
            entries.append(struct.pack("<HhhhHHI", _code(ch), adv, left, top, w, h, len(blob)))
            if w:
                blob += np.packbits(np.frombuffer(mask, dtype=np.uint8).reshape(h, w), axis=1).tobytes()
    head = b"FTF2" + struct.pack("<HHhHI", height, cy, ascent, 0, len(entries))
    return head + b"".join(entries) + bytes(blob)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--game", choices=["ft1", "ft2"], action="append")
    ap.add_argument("--out", default=str(REPO / "work" / "fonts"))
    args = ap.parse_args()
    for game in args.game or ["ft1", "ft2"]:
        chars = charset(game_fs(game), game)
        out = Path(args.out) / game
        out.mkdir(parents=True, exist_ok=True)
        for name, face, weight, italic in FONTS[game]:
            for h in SIZES:
                data = build(face, h, weight, italic, chars)
                (out / f"{name}_{h}.ftf").write_bytes(data)
            print(f"{game} {name}: {len(chars)} glyphs x {len(SIZES)} sizes")
        for name, face, weight, italic, sizes in UI_FONTS + EXTRA_FONTS[game]:
            for h in sizes:
                (out / f"{name}_{h}.ftf").write_bytes(build(face, h, weight, italic, chars))
            print(f"{game} {name}: {len(chars)} glyphs x {len(sizes)} sizes")
    return 0


if __name__ == "__main__":
    sys.exit(main())
