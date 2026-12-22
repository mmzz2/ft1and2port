"""MAP 맵 파일 (`FM2`) 파서.

형식 명세: docs/formats/MAP.md. 좌표 체계와 그리기 규칙은 원본 exe에서 확인했다
(FT1: 맵 로드 FUN_00410c22, 셀 인덱스 FUN_004110c1, 셀 조회 FUN_00410369,
셀→화면 FUN_00411569, 맵 렌더 FUN_004103e3, 셀 그리기 FUN_00410907, 맵 크기 FUN_00415869).
"""

from __future__ import annotations

import struct
from dataclasses import dataclass

HEADER = struct.Struct("<4sIII")  # magic, W, H, n_tileset
TILESET_NAME_SIZE = 16
TILESET_TABLE = 0x40
CELL_HEADER = struct.Struct("<hBBBB")  # height, flag_a, flag_b, terrain, n_pieces
PIECE = struct.Struct("<BBHHHHhh")  # tileset, layer, x1, y1, x2, y2, ox, oy

CELL_W = 32  # 논리 좌표 1당 화면 x 이동 (다이아몬드 64x32 타일의 절반)
CELL_H = 16
HEIGHT_PX = 8  # 높이 1당 화면 y 이동 (위로)


class MapError(ValueError):
    pass


@dataclass
class Piece:
    tileset: int  # tileset_names 인덱스
    layer: int  # 0: 먼저 그림, 1: 같은 셀의 0번 조각들 뒤에 그림 (FUN_00410907의 패스)
    x1: int
    y1: int
    x2: int
    y2: int
    ox: int  # 셀 기준점에서의 그리기 오프셋
    oy: int

    @property
    def w(self) -> int:
        return self.x2 - self.x1

    @property
    def h(self) -> int:
        return self.y2 - self.y1

    @property
    def flag(self) -> int:  # 이전 이름 호환
        return self.layer


@dataclass
class Cell:
    x: int  # 논리 좌표 (0 .. W+H-2)
    y: int
    height: int  # 높이. 화면 y = 기준 − height × 8, 공격 배율·이동·AI에 사용
    flag_a: int  # 0/1, 의미 미확정
    flag_b: int  # 0/1, 의미 미확정
    terrain: int  # 지형 0..7 (종족 이동 비용, AI 지형 점수의 인덱스)
    pieces: list[Piece]


@dataclass
class GameMap:
    width: int  # W
    height: int  # H
    tileset_names: list[str]
    background: str  # 배경 BMP 이름 (없으면 ""). 팔레트 원본으로 쓰임 (MAP.md)
    params: tuple  # 0x20~0x2F i32 × 4 (0x28, 0x2C: 시작 스크롤 위치 추정)
    view_rect: tuple  # 0x30~0x3F i32 × 4 (left, top, right, bottom): 맵 픽셀 영역
    cells: list[Cell]  # 파일 저장 순서

    def __post_init__(self):
        self._by_xy = {(c.x, c.y): c for c in self.cells}

    @property
    def grid_size(self) -> int:
        return self.width + self.height - 1

    def cell(self, x: int, y: int) -> Cell | None:
        return self._by_xy.get((x, y))

    @property
    def origin(self) -> tuple[int, int]:
        """논리 (0,0)의 화면 좌표 (FUN_00415869의 _DAT_00460960/64)."""
        l, t, r, b = self.view_rect
        return (-(l - t) * CELL_W, -(t + l) * CELL_H)

    @property
    def pixel_size(self) -> tuple[int, int]:
        """맵 이미지 크기 (최소 640x480)."""
        l, t, r, b = self.view_rect
        w = (r - b) * CELL_W - (l - t) * CELL_W
        h = (r + b) * CELL_H - (t + l) * CELL_H
        return (max(w, 640), max(h, 480))

    def screen_pos(self, c: Cell) -> tuple[int, int]:
        """셀 기준점의 화면 좌표 (FUN_00411569). 높이를 반영한다."""
        ox, oy = self.origin
        return ((c.x - c.y) * CELL_W + ox, (c.x + c.y) * CELL_H + oy - c.height * HEIGHT_PX)

    def draw_order(self) -> list[Cell]:
        """FUN_004103e3의 순서: 대각선 x+y 오름차순, 같은 대각선에서 x 오름차순."""
        n = self.grid_size
        out = []
        for d in range(2 * n - 1):
            for x in range(n):
                c = self._by_xy.get((x, d - x))
                if c is not None:
                    out.append(c)
        return out


def valid_cell(x: int, y: int, w: int, h: int) -> bool:
    """논리 좌표 (x, y)에 셀이 있는지 (FUN_004110c1의 조건)."""
    n = w + h - 1
    if not (0 <= x < n and 0 <= y < n):
        return False
    return not (x + y < w - 1 or x + y > w - 3 + 2 * h or abs(x - y) > w - 1)


def cell_index(x: int, y: int, w: int, h: int) -> int:
    """(x, y)의 파일 저장 순서 (0부터). 셀이 없으면 -1 (FUN_004110c1 − 1)."""
    if not valid_cell(x, y, w, h):
        return -1
    m = min(w, h) * 2 - 1
    idx = 0
    for k in range(x):
        idx += min(min(k, w + h - k - 2) * 2 + 1, m)
    idx += (y + x - (w - 1)) if x < w else ((w - 1) - x + y)
    return idx


def cell_order(w: int, h: int) -> list[tuple[int, int]]:
    """저장 순서의 (x, y) 목록. 칸 수 = W*H + (W-1)*(H-1)."""
    n = w + h - 1
    pos = {}
    for x in range(n):
        for y in range(n):
            i = cell_index(x, y, w, h)
            if i >= 0:
                pos[i] = (x, y)
    return [pos[i] for i in range(len(pos))]


def _cstr(b: bytes) -> str:
    return b.split(b"\0", 1)[0].decode("cp949", "replace")


def parse(data: bytes) -> GameMap:
    if len(data) < TILESET_TABLE:
        raise MapError("파일이 너무 짧음")
    magic, w, h, nt = HEADER.unpack_from(data, 0)
    if magic != b"FM2\0":
        raise MapError(f"알 수 없는 매직: {magic!r}")
    background = _cstr(data[0x10:0x20])
    params = struct.unpack_from("<4i", data, 0x20)
    view_rect = struct.unpack_from("<4i", data, 0x30)
    names = [
        _cstr(data[TILESET_TABLE + i * TILESET_NAME_SIZE : TILESET_TABLE + (i + 1) * TILESET_NAME_SIZE])
        for i in range(nt)
    ]
    order = cell_order(w, h)
    n = len(order)
    if n != w * h + (w - 1) * (h - 1):
        raise MapError(f"셀 수 {n} != W*H+(W-1)*(H-1)")
    tbl = TILESET_TABLE + TILESET_NAME_SIZE * nt
    offsets = list(struct.unpack_from(f"<{n}I", data, tbl))
    if offsets and offsets[0] != tbl + 4 * n:
        raise MapError(f"셀 오프셋 표 크기 불일치: 첫 오프셋 {offsets[0]:#x}, 예상 {tbl + 4 * n:#x}")
    offsets.append(len(data))

    cells = []
    for i, (x, y) in enumerate(order):
        start, end = offsets[i], offsets[i + 1]
        hgt, fa, fb, terrain, k = CELL_HEADER.unpack_from(data, start)
        if end - start != CELL_HEADER.size + PIECE.size * k:
            raise MapError(f"셀 {i}: 블록 길이 {end - start}, 조각 {k}개와 불일치")
        pieces = [Piece(*PIECE.unpack_from(data, start + CELL_HEADER.size + PIECE.size * j)) for j in range(k)]
        cells.append(Cell(x, y, hgt, fa, fb, terrain, pieces))
    return GameMap(w, h, names, background, params, view_rect, cells)
