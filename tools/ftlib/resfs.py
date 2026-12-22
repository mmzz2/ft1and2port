"""원본 게임 폴더에서 리소스를 찾는 파일 시스템 계층.

원본은 Windows에서 동작하므로 다음 규칙을 따른다. 엔진도 같은 규칙이 필요하다.
- 경로 대소문자를 구분하지 않는다.
- 파일명 끝의 '.'은 무시한다 (Win32 경로 정규화). 예: APD 안의 'Charm.bmp.'
- 구분자는 '\\'와 '/' 모두 허용한다.
- SZDD 압축 파일은 LZ32처럼 자동으로 푼다.
"""

from __future__ import annotations

import io
import os
from functools import lru_cache
from pathlib import Path

from . import szdd


class GameFS:
    def __init__(self, root: str | os.PathLike):
        self.root = Path(root)
        self._index: dict[str, Path] = {}
        for dirpath, _, files in os.walk(self.root):
            for f in files:
                p = Path(dirpath) / f
                rel = p.relative_to(self.root).as_posix()
                self._index[self._norm(rel)] = p

    @staticmethod
    def _norm(rel: str) -> str:
        parts = rel.replace("\\", "/").split("/")
        return "/".join(part.rstrip(".").lower() for part in parts if part)

    def find(self, rel: str) -> Path | None:
        return self._index.get(self._norm(rel))

    def exists(self, rel: str) -> bool:
        return self.find(rel) is not None

    def read(self, rel: str) -> bytes:
        """압축을 푼 내용을 반환. 없으면 FileNotFoundError."""
        p = self.find(rel)
        if p is None:
            raise FileNotFoundError(rel)
        return _read_cached(p)

    def image(self, rel: str):
        """PIL 이미지(팔레트 모드)로 연다."""
        from PIL import Image

        return _image_cached(self, rel, Image)


@lru_cache(maxsize=256)
def _read_cached(p: Path) -> bytes:
    return szdd.load(p.read_bytes())


def _image_cached(fs: GameFS, rel: str, Image):
    # id(fs)는 GameFS가 사라진 뒤 새 객체에 다시 쓰일 수 있어 다른 게임의 그림이 섞인다. 폴더 경로로 구분한다
    key = (str(fs.root.resolve()), fs._norm(rel))
    img = _IMG_CACHE.get(key)
    if img is None:
        img = Image.open(io.BytesIO(fs.read(rel)))
        img.load()
        _IMG_CACHE[key] = img
    return img


_IMG_CACHE: dict = {}
