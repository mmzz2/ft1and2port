"""파일 내용(필요하면 경로)으로 리소스 종류를 판별한다."""

from __future__ import annotations

from pathlib import PurePath

# 매직 → 종류
_MAGICS: list[tuple[bytes, str]] = [
    (b"BM", "bmp"),
    (b"3DPA", "apd3"),
    (b"2DPA", "apd2"),
    (b"FM2\x00", "map"),
    (b"RIFF", "wav"),
    (b"MThd", "midi"),
    (b"OggS", "ogg"),
    (b"MZ", "pe"),
    (b"begin\x00", "event"),
]


def detect(data: bytes, path: str | PurePath | None = None) -> str:
    """압축이 풀린 데이터의 종류를 문자열로 반환한다.

    매직으로 판별되지 않으면 경로(폴더, 파일명)로 추정한다.
    """
    for magic, kind in _MAGICS:
        if data.startswith(magic):
            if kind == "wav" and data[8:12] != b"WAVE":
                break
            return kind

    # LHA 아카이브: 2바이트 헤더 길이/체크섬 뒤에 '-lh?-'
    if data[2:5] == b"-lh" and data[6:7] == b"-":
        return "lzh"

    if path is not None:
        p = PurePath(path)
        name = p.name.lower()
        parent = p.parent.name.lower()
        if parent == "save" and name.startswith("save"):
            return "save" if data else "save-empty"
        if parent == "data":
            if name.startswith("stage"):
                return "stage"
            if name.startswith("event"):
                return "event"
            if name.endswith(".txt") or name.endswith(".lst"):
                return "text"
            return "table"
        if name.endswith(".txt"):
            return "text"
    return "unknown"
