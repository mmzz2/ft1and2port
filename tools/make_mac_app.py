"""맥 개인판 .app 만들기 (docs/APPLE_PLAN.md M2). 개인 사용 전용: 원본 게임 데이터가 들어간다.

    python3 tools/make_mac_app.py ft1          # work/dist/mac/Farland Tactics.app
    python3 tools/make_mac_app.py ft2 --out <폴더>

먼저 scripts/build-apple.sh macos로 ftdesktop을 빌드한다 (scripts/build-apple.sh macos-app ft1이 둘 다 한다).

    Contents/MacOS/ftport          work/build/macos/platform/desktop/ftdesktop
    Contents/Resources/            게임 자료 (tools/ftlib/appdata.py: app.txt, game/, fonts/<게임>/)
    Contents/Resources/app.icns    private/apple/<게임>.icns가 있으면 (tools/make_icon.py --icns)

ad-hoc 서명(codesign -s -)을 한다. 세이브·설정은 앱이 ~/Library/Application Support/FTPort/<게임>/에 쓴다.
"""

from __future__ import annotations

import argparse
import plistlib
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from ftlib.appdata import NAMES, VERSION, stage  # noqa: E402

REPO = Path(__file__).resolve().parent.parent


def info_plist(game: str, icon: bool) -> dict:
    p = {
        "CFBundleDevelopmentRegion": "ko",
        "CFBundleDisplayName": NAMES[game],
        "CFBundleName": NAMES[game],
        "CFBundleExecutable": "ftport",
        "CFBundleIdentifier": f"org.ftport.{game}",  # 안드로이드 개인판과 같음
        "CFBundleInfoDictionaryVersion": "6.0",
        "CFBundlePackageType": "APPL",
        "CFBundleShortVersionString": VERSION,
        "CFBundleVersion": "1",
        "LSMinimumSystemVersion": "12.0",
        "LSApplicationCategoryType": "public.app-category.strategy-games",
        "NSHighResolutionCapable": True,  # 레티나 (없으면 SDL_WINDOW_HIGH_PIXEL_DENSITY를 줘도 흐리게 확대됨)
        "NSSupportsAutomaticGraphicsSwitching": True,
    }
    if icon:
        p["CFBundleIconFile"] = "app"
    return p


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("game", choices=["ft1", "ft2"])
    ap.add_argument("--out", type=Path, default=REPO / "work" / "dist" / "mac")
    ap.add_argument("--exe", type=Path, default=REPO / "work" / "build" / "macos" / "platform" / "desktop" / "ftdesktop")
    args = ap.parse_args()
    if not args.exe.is_file():
        sys.exit(f"ftdesktop이 없습니다: {args.exe} (scripts/build-apple.sh macos)")

    app = args.out / f"{NAMES[args.game]}.app"
    part = args.out / f"{NAMES[args.game]}.app.part"
    shutil.rmtree(part, ignore_errors=True)
    contents = part / "Contents"
    (contents / "MacOS").mkdir(parents=True)
    res = contents / "Resources"
    res.mkdir()
    shutil.copy2(args.exe, contents / "MacOS" / "ftport")
    files, _ = stage(args.game, res)
    icns = REPO / "private" / "apple" / f"{args.game}.icns"
    if icns.is_file():
        shutil.copy2(icns, res / "app.icns")
    else:
        print(f"아이콘 없음 ({icns}): 기본 아이콘. 만들기: python3 tools/make_icon.py --icns {args.game}")
    with open(contents / "Info.plist", "wb") as f:
        plistlib.dump(info_plist(args.game, icns.is_file()), f)
    (contents / "PkgInfo").write_text("APPL????", encoding="ascii")
    subprocess.run(["codesign", "--force", "--sign", "-", str(part)], check=True)
    shutil.rmtree(app, ignore_errors=True)
    part.rename(app)
    size = sum(p.stat().st_size for p in app.rglob("*") if p.is_file())
    print(f"완료: {app} (게임 파일 {files}개, {size / 2**20:.0f} MB)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
