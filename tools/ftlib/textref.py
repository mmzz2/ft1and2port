"""원본 글자 출력 함수의 참조 구현 (FT1 FUN_00407b06, FT2 같은 구조의 FUN_0042f9xx).

실제 GDI(gdifont.GdiFont)로 문자열 전체를 그린 뒤, 원본이 640×480 임시 서피스에서 하는
블릿 순서를 그대로 따라 테두리·그림자와 색을 만든다. 엔진(engine/game/text.cpp)은
글리프를 조합해서 같은 결과를 내야 한다.

원본 순서 (cx, cy = 문자열 크기 + 3):
 1. 임시 서피스 (0, 0, cx, 2cy)를 0xFE로 채움 (color key 0xFE)
 2. (0, cy)에 흰색·투명 배경으로 TextOut → 아래 절반에 글자
 3. 스타일 1·3: 아래 절반을 (2,2) (1,2) (2,1) (3,2) (2,3)에 키 블릿, 그다음 (1,1,cx,cy)를 (0,0)에 키 블릿
    스타일 2: 아래 절반을 (0,0)에 키 블릿
 4. 위 절반의 0xFE 아닌 픽셀 = 테두리색(0x10, 스타일 2는 0xF8), 아래 절반 = 글자색
 5. 아래 절반을 (1,1)에 키 블릿
 6. (0, 0, cx, cy)를 대상 (x, y)에 키 블릿
같은 서피스 안의 블릿은 원본 영역을 먼저 복사해 둔 것처럼 동작한다 (겹침이 앞에서 읽힌 뒤에만 써짐).
"""

from __future__ import annotations

import numpy as np

KEY = 0xFE
SCRATCH_W, SCRATCH_H = 640, 480
TEXT_WHITE = 0xFF  # GDI 흰색. 0xFE가 아니기만 하면 된다


def _self_blit(s: np.ndarray, sx: int, sy: int, sw: int, sh: int, dx: int, dy: int) -> None:
    """같은 서피스 안의 color key 블릿 (원본 영역 스냅샷 기준, 대상 범위로 잘림)."""
    src = s[sy:sy + sh, sx:sx + sw].copy()
    h, w = s.shape
    x0, y0 = max(0, -dx), max(0, -dy)
    x1, y1 = min(sw, w - dx), min(sh, h - dy)
    if x1 <= x0 or y1 <= y0:
        return
    part = src[y0:y1, x0:x1]
    dst = s[dy + y0:dy + y1, dx + x0:dx + x1]
    m = part != KEY
    dst[m] = part[m]


def render_block(font, text: str, color: int, style: int, outline: int | None = None,
                 game: str = "ft1") -> np.ndarray:
    """원본 순서를 따라 만든 (cy, cx) 블록. 투명 = 0xFE.

    FT2(FUN_0042f830): 폭 = 글자 폭 + 0x21. 폭을 잰 뒤 '_' → ' ', '*' → ','로 바꿔 그린다.
    """
    ex, ey = font.extent(text)
    cx, cy = ex + (0x21 if game == "ft2" else 3), ey + 3
    if game == "ft2":
        text = text.replace("_", " ").replace("*", ",")
    s = np.full((SCRATCH_H, SCRATCH_W), 0x55, dtype=np.uint8)  # 채우지 않은 영역 = 이전 내용
    s[0:2 * cy, 0:cx] = KEY
    # GDI는 서피스 전체(640×480)로 잘라서 그린다
    mask = np.frombuffer(font.render(text, SCRATCH_W, SCRATCH_H - cy, 0, 0), dtype=np.uint8)
    mask = mask.reshape(SCRATCH_H - cy, SCRATCH_W)
    s[cy:][mask != 0] = TEXT_WHITE
    if outline is None:
        outline = 0xF8 if style == 2 else 0x10
    if style in (1, 3):
        for dx, dy in ((2, 2), (1, 2), (2, 1), (3, 2), (2, 3)):
            _self_blit(s, 0, cy, cx, cy, dx, dy)
        _self_blit(s, 1, 1, cx - 1, cy - 1, 0, 0)
    elif style == 2:
        _self_blit(s, 0, cy, cx, cy, 0, 0)
    up = s[0:cy, 0:cx]
    up[up != KEY] = outline
    lo = s[cy:2 * cy, 0:cx]
    lo[lo != KEY] = color
    _self_blit(s, 0, cy, cx, cy, 1, 1)
    return s[0:cy, 0:cx].copy()
