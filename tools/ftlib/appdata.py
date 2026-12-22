"""맥·iOS 개인판 앱에 넣을 게임 자료 (docs/APPLE_PLAN.md M2, I0). 개인 사용 전용: 원본 게임 데이터가 들어간다.

배치는 안드로이드 개인판 자산(platform/android/app/build.gradle PrepareGameAssets)과 같다:

    app.txt          "game ft1\\npub 0\\nversion 1.0.0\\n"
    game/            private/<게임>의 하위 폴더(backup, Save 제외) + Ft.exe,
                     그 위에 private/<게임>-voice-patch의 하위 폴더 (같은 경로는 대소문자 무시하고 패치로)
    fonts/<게임>/     work/fonts/<게임> (Windows에서 tools/make_fonts.py로 만든 것)

엔진은 platform/desktop/apple_app.h가 이것을 찾는다.

    python3 tools/ftlib/appdata.py ft1 <자료 폴더>    # 바뀐 파일만 복사
    (iOS 빌드는 platform/desktop/CMakeLists.txt가 --xcode, --stamp로 부른다)
"""

from __future__ import annotations

import os
import shutil
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
VERSION = "1.0.0"
NAMES = {"ft1": "Farland Tactics", "ft2": "Farland Tactics 2"}  # 안드로이드 app_name과 같음
SKIP_DIRS = {"backup", "save"}


def skip_name(n: str) -> bool:
    # 안드로이드 자산과 같은 규칙 (숨김 파일, Thumbs.db, ~로 끝나는 것)
    return n.startswith(".") or n.lower() == "thumbs.db" or n.endswith("~")


def _walk(src: Path, rel: str, plan: dict[str, tuple[str, Path]]) -> None:
    """src 아래 파일을 plan에 넣는다: 소문자 경로 → (처음 쓴 경로, 원본). 나중 것(패치)이 원본을 바꾼다."""
    for f in sorted(src.iterdir(), key=lambda p: p.name):
        if skip_name(f.name):
            continue
        r = f"{rel}/{f.name}" if rel else f.name
        if f.is_dir():
            _walk(f, r, plan)
        else:
            keep = plan[r.lower()][0] if r.lower() in plan else r
            plan[r.lower()] = (keep, f)


def plan(game: str) -> dict[str, tuple[str, Path]]:
    """넣을 파일: 소문자 경로 → (자료 폴더 안 경로, 원본 파일)."""
    gdir = REPO / "private" / game
    if not (gdir / "Ft.exe").is_file():
        sys.exit(f"원본 게임 폴더가 없습니다: {gdir} (Ft.exe)")
    fonts = REPO / "work" / "fonts" / game
    if not any(fonts.glob("*.ftf")):
        sys.exit(f"글꼴이 없습니다: {fonts} (Windows에서 python tools/make_fonts.py로 만들어 복사)")
    p: dict[str, tuple[str, Path]] = {}
    for d in sorted(gdir.iterdir(), key=lambda x: x.name):
        if d.is_dir() and not skip_name(d.name) and d.name.lower() not in SKIP_DIRS:
            _walk(d, "game/" + d.name, p)
    p["game/ft.exe"] = ("game/Ft.exe", gdir / "Ft.exe")
    patch = REPO / "private" / f"{game}-voice-patch"
    if patch.is_dir():
        for d in sorted(patch.iterdir(), key=lambda x: x.name):
            if d.is_dir() and not skip_name(d.name):
                _walk(d, "game/" + d.name, p)
    _walk(fonts, f"fonts/{game}", p)
    return p


def stage(game: str, dest: Path) -> tuple[int, int]:
    """dest(앱의 자료 폴더)에 넣는다. 크기·수정 시각이 같은 파일은 건너뛰고, 목록에 없는 game/·fonts/ 파일은 지운다.
    반환: (전체 파일 수, 복사하거나 지운 수)."""
    p = plan(game)
    want = {keep for keep, _ in p.values()} | {"app.txt"}
    copied = 0
    for keep, src in p.values():
        dst = dest / keep
        st = src.stat()
        try:
            d = dst.stat()
            if d.st_size == st.st_size and int(d.st_mtime) == int(st.st_mtime):
                continue
        except FileNotFoundError:
            pass
        dst.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(src, dst)
        copied += 1
    for top in ("game", "fonts"):
        for f in sorted((dest / top).rglob("*"), reverse=True) if (dest / top).is_dir() else []:
            rel = f.relative_to(dest).as_posix()
            if f.is_file() and rel not in want:
                f.unlink()
                copied += 1
            elif f.is_dir() and not any(f.iterdir()):
                f.rmdir()
    info = f"game {game}\npub 0\nversion {VERSION}\n"
    if not (dest / "app.txt").is_file() or (dest / "app.txt").read_text(encoding="utf-8") != info:
        (dest / "app.txt").write_text(info, encoding="utf-8")
        copied += 1
    return len(p) + 1, copied


def main() -> int:
    import argparse
    import time

    ap = argparse.ArgumentParser(description="앱 자료 넣기 (바뀐 파일만)")
    ap.add_argument("game", choices=sorted(NAMES))
    ap.add_argument("dest", nargs="?", type=Path, help="자료 폴더")
    ap.add_argument("--xcode", nargs=2, metavar=("BINARY_DIR", "APP"),
                    help="Xcode 빌드 (iOS): BINARY_DIR/$CONFIGURATION$EFFECTIVE_PLATFORM_NAME/APP 번들 맨 위")
    ap.add_argument("--stamp", type=Path, help="바뀐 것이 있으면 고쳐 쓸 소스 파일 (앱 다시 링크·서명)")
    a = ap.parse_args()
    if a.xcode:
        out = Path(a.xcode[0]) / (os.environ["CONFIGURATION"] + os.environ.get("EFFECTIVE_PLATFORM_NAME", "")) / a.xcode[1]
    elif a.dest:
        out = a.dest
    else:
        ap.error("자료 폴더나 --xcode")
    out.mkdir(parents=True, exist_ok=True)
    total, changed = stage(a.game, out)
    print(f"자료 {out}: 파일 {total}개, 바뀐 것 {changed}개")
    if a.stamp and changed:
        a.stamp.write_text(f"/* tools/ftlib/appdata.py --stamp: {time.time_ns()} */\n", encoding="utf-8")
    return 0


if __name__ == "__main__":
    sys.exit(main())
