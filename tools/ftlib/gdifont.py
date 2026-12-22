"""Windows GDI 글꼴 렌더링 (원본의 CreateFontA + TextOutA 재현용, Windows 전용).

원본은 8bpp DirectDraw 서피스의 DC에 흰색·투명 배경으로 TextOutA를 하고,
배경이 아닌 픽셀을 모두 글자로 취급한다. 8bpp에서는 안티에일리어싱이 없으므로
1bpp DIB에 그린 결과와 같다.

- GdiFont.extent(text): GetTextExtentPoint32 (cx, cy)
- GdiFont.render(text, w, h, x, y): (w, h) 캔버스의 (x, y)에 TextOut한 마스크 (bytes, 0/1)
- GdiFont.glyph(ch): 한 글자의 (advance, left, top, w, h, mask). left/top은 TextOut 원점 기준
"""

from __future__ import annotations

import ctypes
from ctypes import wintypes

gdi32 = ctypes.WinDLL("gdi32", use_last_error=True)

HANGUL_CHARSET = 0x81
NONANTIALIASED_QUALITY = 3
TRANSPARENT = 1
BLACKNESS = 0x00000042


class BITMAPINFOHEADER(ctypes.Structure):
    _fields_ = [
        ("biSize", wintypes.DWORD),
        ("biWidth", wintypes.LONG),
        ("biHeight", wintypes.LONG),
        ("biPlanes", wintypes.WORD),
        ("biBitCount", wintypes.WORD),
        ("biCompression", wintypes.DWORD),
        ("biSizeImage", wintypes.DWORD),
        ("biXPelsPerMeter", wintypes.LONG),
        ("biYPelsPerMeter", wintypes.LONG),
        ("biClrUsed", wintypes.DWORD),
        ("biClrImportant", wintypes.DWORD),
    ]


class BITMAPINFO1(ctypes.Structure):
    _fields_ = [("bmiHeader", BITMAPINFOHEADER), ("bmiColors", wintypes.DWORD * 2)]


gdi32.CreateCompatibleDC.restype = wintypes.HDC
gdi32.CreateCompatibleDC.argtypes = [wintypes.HDC]
gdi32.CreateDIBSection.restype = wintypes.HBITMAP
gdi32.CreateDIBSection.argtypes = [
    wintypes.HDC, ctypes.c_void_p, wintypes.UINT, ctypes.POINTER(ctypes.c_void_p), wintypes.HANDLE, wintypes.DWORD,
]
gdi32.SelectObject.restype = wintypes.HGDIOBJ
gdi32.SelectObject.argtypes = [wintypes.HDC, wintypes.HGDIOBJ]
gdi32.DeleteObject.argtypes = [wintypes.HGDIOBJ]
gdi32.DeleteDC.argtypes = [wintypes.HDC]
gdi32.CreateFontW.restype = wintypes.HFONT
gdi32.CreateFontW.argtypes = [ctypes.c_int] * 5 + [wintypes.DWORD] * 8 + [wintypes.LPCWSTR]
gdi32.GetTextExtentPoint32W.argtypes = [wintypes.HDC, wintypes.LPCWSTR, ctypes.c_int, ctypes.POINTER(wintypes.SIZE)]
gdi32.TextOutW.argtypes = [wintypes.HDC, ctypes.c_int, ctypes.c_int, wintypes.LPCWSTR, ctypes.c_int]
gdi32.SetTextColor.argtypes = [wintypes.HDC, wintypes.DWORD]
gdi32.SetBkMode.argtypes = [wintypes.HDC, ctypes.c_int]
gdi32.PatBlt.argtypes = [wintypes.HDC] + [ctypes.c_int] * 4 + [wintypes.DWORD]
gdi32.GdiFlush.argtypes = []
gdi32.GetTextFaceW.argtypes = [wintypes.HDC, ctypes.c_int, wintypes.LPWSTR]
gdi32.GetOutlineTextMetricsW.argtypes = [wintypes.HDC, wintypes.UINT, ctypes.c_void_p]
gdi32.GetOutlineTextMetricsW.restype = wintypes.UINT


class GdiFont:
    """CreateFont(height, 0, 0, 0, weight, italic, 0, 0, charset, 0, 0, quality, pitch, face)."""

    def __init__(self, face: str, height: int, weight: int = 700, italic: bool = False,
                 charset: int = HANGUL_CHARSET, pitch: int = 2):
        self.face, self.height, self.weight, self.italic = face, height, weight, italic
        self.dc = gdi32.CreateCompatibleDC(None)
        self.font = gdi32.CreateFontW(height, 0, 0, 0, weight, int(italic), 0, 0, charset, 0, 0,
                                      NONANTIALIASED_QUALITY, pitch, face)
        if not self.font:
            raise OSError("CreateFontW failed")
        self._old_font = gdi32.SelectObject(self.dc, self.font)
        gdi32.SetTextColor(self.dc, 0xFFFFFF)
        gdi32.SetBkMode(self.dc, TRANSPARENT)
        self._bmp = None
        self._bits = None
        self._cw = self._ch = 0
        buf = ctypes.create_unicode_buffer(64)
        gdi32.GetTextFaceW(self.dc, 64, buf)
        self.selected_face = buf.value

    def close(self):
        if self.dc:
            gdi32.SelectObject(self.dc, self._old_font)
            gdi32.DeleteObject(self.font)
            if self._bmp:
                gdi32.DeleteObject(self._bmp)
            gdi32.DeleteDC(self.dc)
            self.dc = None

    def __enter__(self):
        return self

    def __exit__(self, *exc):
        self.close()

    @property
    def ascent(self) -> int:
        """GetOutlineTextMetrics의 otmAscent (FT2 대화창 줄 높이에 쓰임)."""
        buf = ctypes.create_string_buffer(2048)
        if not gdi32.GetOutlineTextMetricsW(self.dc, len(buf), buf):
            raise OSError("GetOutlineTextMetricsW failed")
        return int.from_bytes(buf.raw[100:104], "little", signed=True)  # OUTLINETEXTMETRICW.otmAscent

    def extent(self, text: str) -> tuple[int, int]:
        sz = wintypes.SIZE()
        gdi32.GetTextExtentPoint32W(self.dc, text, len(text), ctypes.byref(sz))
        return sz.cx, sz.cy

    def _canvas(self, w: int, h: int):
        w = (w + 31) // 32 * 32
        if w <= self._cw and h <= self._ch:
            return
        w, h = max(w, self._cw), max(h, self._ch)
        bi = BITMAPINFO1()
        bi.bmiHeader.biSize = ctypes.sizeof(BITMAPINFOHEADER)
        bi.bmiHeader.biWidth = w
        bi.bmiHeader.biHeight = -h  # top-down
        bi.bmiHeader.biPlanes = 1
        bi.bmiHeader.biBitCount = 1
        bi.bmiColors[0] = 0x000000
        bi.bmiColors[1] = 0xFFFFFF
        bits = ctypes.c_void_p()
        bmp = gdi32.CreateDIBSection(self.dc, ctypes.byref(bi), 0, ctypes.byref(bits), None, 0)
        if not bmp:
            raise OSError("CreateDIBSection failed")
        gdi32.SelectObject(self.dc, bmp)
        if self._bmp:
            gdi32.DeleteObject(self._bmp)
        self._bmp, self._bits, self._cw, self._ch = bmp, bits, w, h

    def render(self, text: str, w: int, h: int, x: int = 0, y: int = 0) -> bytes:
        """(w, h) 캔버스의 (x, y)에 TextOut. 행 우선 0/1 바이트열."""
        self._canvas(w, h)
        gdi32.PatBlt(self.dc, 0, 0, self._cw, self._ch, BLACKNESS)
        gdi32.TextOutW(self.dc, x, y, text, len(text))
        gdi32.GdiFlush()
        return self._mask(w, h).tobytes()

    def _mask(self, w: int, h: int):
        import numpy as np

        stride = self._cw // 8
        raw = np.frombuffer(ctypes.string_at(self._bits, stride * self._ch), dtype=np.uint8)
        bits = np.unpackbits(raw.reshape(self._ch, stride), axis=1)
        return np.ascontiguousarray(bits[:h, :w])

    def glyph(self, ch: str):
        """(advance, cy, left, top, w, h, mask). 비어 있으면 w = h = 0."""
        import numpy as np

        adv, cy = self.extent(ch)
        pad = self.height * 2 + 8
        cw, chh = adv + pad * 2, cy + pad * 2
        m = np.frombuffer(self.render(ch, cw, chh, pad, pad), dtype=np.uint8).reshape(chh, cw)
        ys, xs = np.nonzero(m)
        if len(xs) == 0:
            return adv, cy, 0, 0, 0, 0, b""
        x0, x1, y0, y1 = xs.min(), xs.max(), ys.min(), ys.max()
        if x0 == 0 or y0 == 0 or x1 == cw - 1 or y1 == chh - 1:
            raise ValueError(f"glyph {ch!r} touches canvas edge")
        sub = m[y0:y1 + 1, x0:x1 + 1]
        return adv, cy, int(x0) - pad, int(y0) - pad, int(x1 - x0 + 1), int(y1 - y0 + 1), sub.tobytes()
