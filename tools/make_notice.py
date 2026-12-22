"""공개 배포본의 NOTICE.txt (라이선스 고지)를 만든다 (scripts/build-dist.cmd pub가 부름).

    python tools/make_notice.py <out.txt>

앱(APK): SDL3 (zlib), stb_vorbis (MIT / Public Domain), FreeType (FTL), Noto Sans KR·Noto Serif KR (SIL OFL 1.1).
PC 도구(ftimport.exe): libogg·libvorbis (BSD). 라이선스 전문은 받아 둔 소스(데스크톱 빌드의 _deps)와
third_party/stb, work/third_party/fonts (python scripts/setup.py --noto)에서 읽는다. 하나라도 없으면 실패한다.
"""

import sys
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
DEPS = REPO / "work" / "build" / "desktop" / "_deps"

HEAD = """FT1 Port / FT2 Port 및 ftimport.exe - 라이선스 고지
=====================================================

Farland Tactics 1·2를 위한 비공식 팬 제작 엔진입니다. 원작의 개발사·판매사와는 관계가 없으며,
원작의 게임 데이터·음악·글꼴·아이콘은 들어 있지 않습니다. 게임 데이터는 사용자가 가진 원본에서 가져옵니다.

FT1 Port·FT2 Port와 ftimport.exe는 GNU General Public License v3.0 이상(GPL-3.0-or-later)으로 배포합니다.
라이선스 전문은 함께 든 LICENSE.txt에 있습니다.

이 배포본에는 다음 소프트웨어와 글꼴이 들어 있습니다.

  앱 (FT1 Port, FT2 Port)
    - SDL3                       zlib License
    - stb_vorbis (Sean Barrett)  MIT License 또는 Public Domain (둘 중 선택)
    - FreeType                   FreeType License (FTL). Portions of this software are copyright (C) 2024
                                 The FreeType Project (www.freetype.org). All rights reserved.
    - Noto Sans KR               SIL Open Font License 1.1 (크기별 비트맵으로 바꿔 넣음)
    - Noto Serif KR              SIL Open Font License 1.1 (크기별 비트맵으로 바꿔 넣음)
  PC 도구 (ftimport.exe)
    - libogg, libvorbis (Xiph.Org Foundation)   BSD License
"""


def stb_license() -> str:
    t = (REPO / "third_party" / "stb" / "stb_vorbis.c").read_text(encoding="utf-8", errors="replace")
    i = t.rindex("This software is available under 2 licenses")
    return t[i:t.index("*/", i)].strip()


def main() -> int:
    if len(sys.argv) != 2:
        print(__doc__)
        return 2
    parts = [HEAD]
    sections = [
        ("SDL3", (DEPS / "sdl3-src" / "LICENSE.txt").read_text(encoding="utf-8")),
        ("stb_vorbis", stb_license()),
        ("FreeType (FTL)", (DEPS / "freetype-src" / "docs" / "FTL.TXT").read_text(encoding="utf-8", errors="replace")),
        ("Noto Sans KR", (REPO / "work" / "third_party" / "fonts" / "Noto_Sans_KR" / "OFL.txt").read_text(encoding="utf-8")),
        ("Noto Serif KR", (REPO / "work" / "third_party" / "fonts" / "Noto_Serif_KR" / "OFL.txt").read_text(encoding="utf-8")),
        ("libogg", (DEPS / "xiph_ogg-src" / "COPYING").read_text(encoding="utf-8")),
        ("libvorbis", (DEPS / "xiph_vorbis-src" / "COPYING").read_text(encoding="utf-8")),
    ]
    for name, text in sections:
        parts.append("\n" + "=" * 78 + "\n" + name + "\n" + "=" * 78 + "\n\n" + text.strip() + "\n")
    out = "".join(parts).replace("\r\n", "\n").replace("\n", "\r\n")
    Path(sys.argv[1]).write_bytes(b"\xef\xbb\xbf" + out.encode("utf-8"))
    return 0


if __name__ == "__main__":
    sys.exit(main())
