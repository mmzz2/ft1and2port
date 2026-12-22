"""APD 스프라이트 정의 파일 (`3DPA` / `2DPA`) 파서.

형식 명세: docs/formats/APD.md
"""

from __future__ import annotations

import struct
from dataclasses import dataclass, field

HEADER = struct.Struct("<4sIHHHH")  # magic, mem_size, n_bmp, n_frame, n_pose, n_anim
BMP_NAME_SIZE = 256
FRAME = struct.Struct("<BBHHHHhh6s")  # bmp, key, x, y, w, h, ox, oy, reserved
ANIM = struct.Struct("<32sHH")  # name, text_start, text_len

# 매직별 포즈 블록 크기와 최대 파트 수
POSE_LAYOUT = {
    b"3DPA": (520, 256),
    b"2DPA": (72, 32),
}


class ApdError(ValueError):
    pass


@dataclass
class Frame:
    bmp: int  # bmp_names 인덱스
    key: int  # 투명색 팔레트 인덱스
    x: int  # BMP 안의 잘라낼 영역
    y: int
    w: int
    h: int
    ox: int  # 스프라이트 기준점에서 그릴 위치 오프셋
    oy: int


@dataclass
class Pose:
    hx: int  # 용도 미확정 (항상 0)
    hy: int  # 용도 미확정 (8의 배수, 기준점 후보)
    hz: int  # 용도 미확정 (8의 배수, 기준점 후보)
    frames: list[int]  # 그리는 순서대로 프레임 인덱스


@dataclass
class Anim:
    name: str
    script: str  # CRLF 구분 텍스트 스크립트 (명령 의미는 APD.md 참조)


@dataclass
class Apd:
    magic: bytes
    mem_size: int
    bmp_names: list[str]
    frames: list[Frame]
    poses: list[Pose]
    anims: list[Anim]
    text: bytes = b""  # 애니메이션 스크립트 영역 원문
    trailing: int = 0  # 스크립트가 참조하지 않는 끝부분 바이트 수 (편집기 잔여물)
    anim_by_name: dict[str, Anim] = field(default_factory=dict)

    @property
    def pose_size(self) -> int:
        return POSE_LAYOUT[self.magic][0]

    def expected_mem_size(self) -> int:
        """헤더 u32 = 1024*BMP + 20*프레임 + 포즈블록*포즈 (메모리 할당 크기로 추정)."""
        return 1024 * len(self.bmp_names) + FRAME.size * len(self.frames) + self.pose_size * len(self.poses)


def _cstr(b: bytes) -> str:
    return b.split(b"\0", 1)[0].decode("cp949", "replace")


def parse(data: bytes) -> Apd:
    if len(data) < HEADER.size:
        raise ApdError("파일이 너무 짧음")
    magic, mem_size, nb, nf, np_, na = HEADER.unpack_from(data, 0)
    if magic not in POSE_LAYOUT:
        raise ApdError(f"알 수 없는 매직: {magic!r}")
    pose_size, max_parts = POSE_LAYOUT[magic]

    o = HEADER.size
    bmp_names = [_cstr(data[o + i * BMP_NAME_SIZE : o + (i + 1) * BMP_NAME_SIZE]) for i in range(nb)]
    o += BMP_NAME_SIZE * nb

    frames = []
    for i in range(nf):
        bmp, key, x, y, w, h, ox, oy, _ = FRAME.unpack_from(data, o + i * FRAME.size)
        frames.append(Frame(bmp, key, x, y, w, h, ox, oy))
    o += FRAME.size * nf

    poses = []
    for i in range(np_):
        base = o + i * pose_size
        hx, hy, hz, n = struct.unpack_from("<hhhH", data, base)
        if n > max_parts:
            raise ApdError(f"포즈 {i}: 파트 수 {n} > {max_parts}")
        parts = list(struct.unpack_from(f"<{n}H", data, base + 8))
        poses.append(Pose(hx, hy, hz, parts))
    o += pose_size * np_

    raw_anims = [ANIM.unpack_from(data, o + i * ANIM.size) for i in range(na)]
    o += ANIM.size * na
    text = data[o:]
    if len(data) < o:
        raise ApdError("애니메이션 표가 파일 끝을 넘음")

    anims = []
    used = 0
    for name, start, length in raw_anims:
        if start + length > len(text):
            raise ApdError(f"애니메이션 {_cstr(name)!r}: 텍스트 범위 초과")
        used = max(used, start + length)
        anims.append(Anim(_cstr(name), text[start : start + length].decode("cp949", "replace")))

    apd = Apd(magic, mem_size, bmp_names, frames, poses, anims, text[:used], len(text) - used)
    apd.anim_by_name = {a.name.upper(): a for a in anims}
    return apd
