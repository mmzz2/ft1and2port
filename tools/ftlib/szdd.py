"""SZDD(Microsoft COMPRESS.EXE / LZ32.dll) 압축 해제.

원본 게임은 LZ32.dll(LZOpenFile/LZRead)로 이 형식의 파일을 읽는다.

헤더 (14바이트, little-endian)
    0  char[8]  매직 'SZDD' 88 F0 27 33
    8  u8       압축 모드, 항상 'A' (0x41)
    9  u8       원래 파일명 확장자의 마지막 글자 (보통 0)
   10  u32      압축 해제 후 크기

본문: LZSS
    - 4096바이트 링 버퍼, 공백(0x20)으로 초기화, 쓰기 위치는 4096-16에서 시작
    - 제어 바이트 1개가 다음 8개 항목을 LSB부터 설명
        비트 1 = 리터럴 1바이트
        비트 0 = 2바이트 참조: pos = b0 | ((b1 & 0xF0) << 4), len = (b1 & 0x0F) + 3
"""

from __future__ import annotations

import struct

MAGIC = b"SZDD\x88\xf0\x27\x33"
HEADER_SIZE = 14
WINDOW_SIZE = 4096
WINDOW_MASK = WINDOW_SIZE - 1


class SzddError(ValueError):
    pass


def is_szdd(data: bytes) -> bool:
    return data[:8] == MAGIC


def read_header(data: bytes) -> tuple[int, int, int]:
    """(mode, missing_char, uncompressed_size) 반환."""
    if len(data) < HEADER_SIZE or not is_szdd(data):
        raise SzddError("SZDD 헤더가 아님")
    mode, missing, size = struct.unpack_from("<BBI", data, 8)
    if mode != 0x41:
        raise SzddError(f"지원하지 않는 압축 모드: 0x{mode:02x}")
    return mode, missing, size


def decompress(data: bytes, *, strict: bool = True) -> bytes:
    """SZDD 데이터를 풀어 원본 바이트를 반환.

    strict=True면 결과 크기가 헤더 값과 다를 때 SzddError를 던진다.
    """
    _, _, expected = read_header(data)

    window = bytearray(b" " * WINDOW_SIZE)
    wpos = WINDOW_SIZE - 16
    out = bytearray()
    src = data
    i = HEADER_SIZE
    n = len(src)

    while i < n:
        control = src[i]
        i += 1
        for bit in range(8):
            if i >= n:
                break
            if control & (1 << bit):
                b = src[i]
                i += 1
                out.append(b)
                window[wpos] = b
                wpos = (wpos + 1) & WINDOW_MASK
            else:
                if i + 1 >= n:
                    # 끝에 남은 반쪽 참조는 원본 LZ32도 무시한다.
                    i = n
                    break
                b0 = src[i]
                b1 = src[i + 1]
                i += 2
                mpos = b0 | ((b1 & 0xF0) << 4)
                mlen = (b1 & 0x0F) + 3
                for _ in range(mlen):
                    b = window[mpos]
                    mpos = (mpos + 1) & WINDOW_MASK
                    out.append(b)
                    window[wpos] = b
                    wpos = (wpos + 1) & WINDOW_MASK

    if len(out) > expected:
        del out[expected:]
    if strict and len(out) != expected:
        raise SzddError(f"크기 불일치: 헤더 {expected}, 실제 {len(out)}")
    return bytes(out)


def load(data: bytes) -> bytes:
    """SZDD면 풀고, 아니면 그대로 반환 (원본 LZOpenFile 동작과 같음)."""
    return decompress(data) if is_szdd(data) else data
