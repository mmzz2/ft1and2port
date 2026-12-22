"""엔진 소리 디코딩 검증.

- WAV: 엔진(load_wav)이 읽은 샘플을 Python wave 모듈 결과와 비교 (rate, 채널, 프레임 수, 샘플 합)
  8비트는 (v − 128) << 8로 16비트화한 값.
- OGG: 엔진(stb_vorbis)이 디코딩한 프레임 수를 OGG 마지막 페이지의 granule position(총 샘플 수)과 비교,
  rate·채널을 헤더와 비교.

    python tools/compare_audio.py
"""

from __future__ import annotations

import io
import struct
import subprocess
import sys
import wave
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from ftlib.resfs import GameFS  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
from ftlib.buildpaths import FTTOOL  # noqa: E402


def wav_ref(data: bytes):
    with wave.open(io.BytesIO(data)) as w:
        ch, sw, rate, n = w.getnchannels(), w.getsampwidth(), w.getframerate(), w.getnframes()
        raw = w.readframes(n)
    if sw == 1:
        total = sum((b - 128) << 8 for b in raw)
    else:
        total = sum(struct.unpack(f"<{len(raw) // 2}h", raw))
    return rate, ch, len(raw) // (sw * ch), total


def ogg_ref(data: bytes):
    # 식별 헤더: 첫 페이지의 패킷 "\x01vorbis" + version(4) + channels(1) + rate(4)
    i = data.find(b"\x01vorbis")
    ch = data[i + 11]
    rate = struct.unpack_from("<I", data, i + 12)[0]
    # 마지막 페이지의 granule position
    j = data.rfind(b"OggS")
    granule = struct.unpack_from("<q", data, j + 6)[0]
    return rate, ch, granule


def engine(game: str, names: list[str]) -> dict[str, list[str]]:
    out = {}
    for k in range(0, len(names), 40):
        chunk = names[k:k + 40]
        r = subprocess.run([str(FTTOOL), "audio-info", str(REPO / "private" / game), *chunk], capture_output=True, check=True)
        for line in r.stdout.decode().splitlines():
            parts = line.split()
            out[parts[0]] = parts[1:]
    return out


def compare(game: str) -> int:
    fs = GameFS(REPO / "private" / game)
    wavs = sorted(k for k in fs._index if k.startswith("wave/") and k.endswith(".wav"))
    oggs = sorted(k for k in fs._index if k.startswith("music/") and k.endswith(".ogg"))
    eng = engine(game, wavs + oggs)
    bad = 0
    for k in wavs:
        ref = wav_ref(fs.read(k))
        got = tuple(int(x) for x in eng[k])
        if got != ref:
            bad += 1
            print(f"  {game} {k}: ref={ref} eng={got}")
    for k in oggs:
        rate, ch, granule = ogg_ref(fs.read(k))
        r, c, frames, _ = (int(x) for x in eng[k])
        if (r, c, frames) != (rate, ch, granule):
            bad += 1
            print(f"  {game} {k}: ref={(rate, ch, granule)} eng={(r, c, frames)}")
    print(f"{game} audio: wav {len(wavs)}, ogg {len(oggs)}, mismatches {bad}")
    return bad


def main() -> int:
    return 1 if sum(compare(g) for g in ("ft1", "ft2")) else 0


if __name__ == "__main__":
    sys.exit(main())
