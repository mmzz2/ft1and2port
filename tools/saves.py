"""안드로이드 기기의 FT1/FT2 세이브 백업·복원 (adb).

  python tools/saves.py list               기기에 설치된 앱과 세이브 보기
  python tools/saves.py backup [ft1|ft2]   세이브를 PC로 (기본: 설치된 앱 모두)
  python tools/saves.py restore ft1 <폴더 또는 파일...>   PC의 세이브를 기기로

기기가 여러 대 연결돼 있으면 -s <시리얼>로 고른다 (adb devices로 확인).
공개판(org.ftport.pub.*)과 개인판(org.ftport.*) 중 설치된 쪽을 찾는다. 둘 다 있으면 --pub / --personal.

앱은 릴리스 빌드라 내부 저장소를 adb로 읽을 수 없다. 대신 앱이 시작할 때
  - 외부 앱 폴더 files/import/의 saveNN.dat·settings.ini를 내부 세이브로 옮기고 (같은 이름은 덮어씀)
  - 내부 세이브를 files/backup/에 복사한다 (platform/desktop/android_support.h sync_saves).
그래서 이 도구는 앱을 다시 시작해 그 일을 하게 한 뒤 결과를 확인한다.
앱을 강제로 종료하므로, 게임 중이라면 먼저 게임 안에서 저장하세요.

백업은 private/saves/device/<패키지>/<날짜-시각>/에 쌓인다 (-o로 바꿀 수 있음).
복원 전에는 기기의 지금 세이브를 먼저 백업한다.
"""

from __future__ import annotations

import argparse
import os
import re
import shutil
import subprocess
import sys
import time
from datetime import datetime
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]
BACKUP_ROOT = REPO / "private" / "saves" / "device"
PACKAGES = {
    "ft1": {"pub": "org.ftport.pub.ft1", "personal": "org.ftport.ft1"},
    "ft2": {"pub": "org.ftport.pub.ft2", "personal": "org.ftport.ft2"},
}
SAVE_RE = re.compile(r"^(save\d\d\.dat|settings\.ini)$")
WAIT_S = 90  # 새로 설치한 개인판은 첫 시작 때 게임 데이터를 푸느라 수십 초 걸린다


class ToolError(Exception):
    pass


def is_save_name(name: str) -> bool:
    return bool(SAVE_RE.match(name))


def find_adb() -> str:
    adb = shutil.which("adb")
    if adb:
        return adb
    exe = "adb.exe" if sys.platform == "win32" else "adb"
    for v in ("ANDROID_HOME", "ANDROID_SDK_ROOT"):
        if os.environ.get(v):
            p = Path(os.environ[v]) / "platform-tools" / exe
            if p.is_file():
                return str(p)
    raise ToolError("adb를 찾지 못했습니다. Android SDK platform-tools를 PATH에 넣거나 ANDROID_HOME을 정하세요.")


def parse_devices(out: str) -> list[tuple[str, str]]:
    """adb devices -l 출력 → [(시리얼, 상태)]"""
    devs = []
    for line in out.splitlines()[1:]:
        parts = line.split()
        if len(parts) >= 2:
            devs.append((parts[0], parts[1]))
    return devs


def pick_device(devs: list[tuple[str, str]], want: str | None) -> str:
    if want:
        for s, st in devs:
            if s == want:
                if st != "device":
                    raise ToolError(f"{s} 상태가 {st}입니다 (USB 디버깅 허용을 확인하세요).")
                return s
        raise ToolError(f"{want} 기기가 연결돼 있지 않습니다.")
    ready = [s for s, st in devs if st == "device"]
    if not devs:
        raise ToolError("연결된 기기가 없습니다. USB 디버깅을 켜고 연결하세요.")
    if not ready:
        raise ToolError("기기가 준비되지 않았습니다: " + ", ".join(f"{s}({st})" for s, st in devs))
    if len(ready) > 1:
        raise ToolError("기기가 여러 대입니다. -s로 고르세요: " + ", ".join(ready))
    return ready[0]


def pick_packages(installed: set[str], game: str | None, edition: str | None) -> list[str]:
    games = [game] if game else list(PACKAGES)
    eds = [edition] if edition else ["pub", "personal"]
    found = [PACKAGES[g][e] for g in games for e in eds if PACKAGES[g][e] in installed]
    if not found:
        what = game or "FT1/FT2"
        raise ToolError(f"기기에 {what} 앱이 설치돼 있지 않습니다.")
    return found


class Device:
    def __init__(self, adb: str, serial: str):
        self.adb = adb
        self.serial = serial

    def run(self, *args: str, check: bool = True) -> str:
        r = subprocess.run([self.adb, "-s", self.serial, *args], capture_output=True, text=True,
                           encoding="utf-8", errors="replace")
        if check and r.returncode != 0:
            raise ToolError(f"adb {' '.join(args)} 실패: {(r.stderr or r.stdout).strip()}")
        return r.stdout

    def sh(self, cmd: str) -> str:
        return self.run("shell", cmd, check=False)

    def model(self) -> str:
        return self.sh("getprop ro.product.model").strip()

    def installed(self) -> set[str]:
        out = self.sh("pm list packages org.ftport")
        return {line.split(":", 1)[1].strip() for line in out.splitlines() if line.startswith("package:")}

    def files(self, pkg: str) -> str:
        return f"/sdcard/Android/data/{pkg}/files"

    def list_saves(self, pkg: str, sub: str) -> dict[str, tuple[int, int]]:
        """이름 → (크기, 수정 시각 epoch)"""
        out = self.sh(f"cd {self.files(pkg)}/{sub} 2>/dev/null && stat -c '%s %Y %n' * 2>/dev/null")
        res = {}
        for line in out.splitlines():
            parts = line.split(None, 2)
            if len(parts) == 3 and parts[0].isdigit() and is_save_name(parts[2]):
                res[parts[2]] = (int(parts[0]), int(parts[1]))
        return res

    def now(self) -> int:
        out = self.sh("date +%s").strip()
        return int(out) if out.isdigit() else 0

    def stop(self, pkg: str) -> None:
        self.sh(f"am force-stop {pkg}")

    def start(self, pkg: str) -> None:
        self.sh(f"monkey -p {pkg} -c android.intent.category.LAUNCHER 1")


def restart_and_wait(dev: Device, pkg: str, done) -> bool:
    """앱을 다시 시작하고 done()이 참이 될 때까지 기다린다."""
    dev.stop(pkg)
    t0 = dev.now()
    dev.start(pkg)
    end = time.time() + WAIT_S
    started = False
    while time.time() < end:
        time.sleep(1)
        if done(t0):
            return True
        running = bool(dev.sh(f"pidof {pkg}").strip())
        if started and not running:
            return False  # 앱이 꺼졌다 (가져오기 화면에서 닫았거나 오류)
        started |= running
    return False


def refresh_backup(dev: Device, pkg: str) -> bool:
    """앱을 다시 시작해 files/backup을 지금 세이브로 새로 만든다. 세이브가 없으면 False."""
    def fresh(t0: int) -> bool:
        # 앱은 세이브를 모두 덮어 복사하므로, 새로 만든 파일은 시작 시각 뒤의 수정 시각을 갖는다
        cur = dev.list_saves(pkg, "backup")
        return any(n.startswith("save") and m >= t0 for n, (_, m) in cur.items())
    ok = restart_and_wait(dev, pkg, fresh)
    dev.stop(pkg)
    return ok


def do_backup(dev: Device, pkg: str, out_root: Path, refresh: bool) -> Path | None:
    fresh = True
    if refresh:
        print(f"  {pkg}: 앱을 다시 시작해 백업을 새로 만드는 중...")
        fresh = refresh_backup(dev, pkg)
    saves = dev.list_saves(pkg, "backup")
    if not saves:
        print(f"  {pkg}: 세이브가 없습니다 (또는 게임 데이터를 아직 가져오지 않았습니다).")
        return None
    if not fresh:
        print("    앱이 백업을 새로 만들지 않아, 기기에 남아 있던 백업을 가져옵니다 (최신이 아닐 수 있음).")
    dest = out_root / pkg / datetime.now().strftime("%Y%m%d-%H%M%S")
    dest.mkdir(parents=True, exist_ok=True)
    for name in sorted(saves):
        try:
            dev.run("pull", f"{dev.files(pkg)}/backup/{name}", str(dest / name))
        except ToolError as e:
            (dest / name).unlink(missing_ok=True)
            if not any(dest.iterdir()):
                dest.rmdir()
            if "Permission denied" in str(e):
                raise ToolError(f"{pkg}: 앱이 만든 백업 파일을 adb가 읽을 수 없습니다. "
                                "백업 파일을 읽을 수 있게 고친 새 버전 앱으로 업데이트하세요 (앱 업데이트는 세이브를 지우지 않음).") from e
            raise
    print(f"  {pkg}: {len(saves)}개 → {dest}")
    return dest


def collect_sources(paths: list[str]) -> list[Path]:
    files: dict[str, Path] = {}
    for p in map(Path, paths):
        if p.is_dir():
            for f in sorted(p.iterdir()):
                if f.is_file() and is_save_name(f.name.lower()):
                    files[f.name.lower()] = f
        elif p.is_file():
            if not is_save_name(p.name.lower()):
                raise ToolError(f"{p.name}: 세이브 파일 이름이 아닙니다 (saveNN.dat 또는 settings.ini).")
            files[p.name.lower()] = p
        else:
            raise ToolError(f"{p}: 없는 경로입니다.")
    if not files:
        raise ToolError("복원할 세이브 파일(saveNN.dat, settings.ini)이 없습니다.")
    return [files[k] for k in sorted(files)]


def do_restore(dev: Device, pkg: str, sources: list[Path], out_root: Path) -> None:
    print("복원 전에 기기의 지금 세이브를 백업합니다.")
    do_backup(dev, pkg, out_root, refresh=True)
    imp = f"{dev.files(pkg)}/import"
    dev.sh(f"mkdir -p {imp}")
    for f in sources:
        dev.run("push", str(f), f"{imp}/{f.name.lower()}")
    print(f"  {len(sources)}개를 넣었습니다: " + ", ".join(f.name.lower() for f in sources))
    print("  앱을 다시 시작해 불러오게 하는 중...")
    ok = restart_and_wait(dev, pkg, lambda t0: not dev.list_saves(pkg, "import"))
    if ok:
        print("  복원했습니다. 앱이 열려 있습니다 (가장 최근 슬롯부터 시작).")
    else:
        left = ", ".join(sorted(dev.list_saves(pkg, "import")))
        print(f"  앱이 아직 가져가지 않았습니다 ({left}). 데이터를 가져온 뒤 앱을 켜면 그때 불러옵니다.")


def do_list(dev: Device, pkgs: list[str]) -> None:
    for pkg in pkgs:
        saves = dev.list_saves(pkg, "backup")
        if saves:
            last = max(m for _, m in saves.values())
            print(f"  {pkg}: 세이브 {len(saves)}개 (앱을 마지막으로 켠 {datetime.fromtimestamp(last):%Y-%m-%d %H:%M} 기준)")
            print("    " + ", ".join(sorted(saves)))
        else:
            print(f"  {pkg}: 세이브 없음")
        waiting = dev.list_saves(pkg, "import")
        if waiting:
            print("    불러오기 대기 중 (import): " + ", ".join(sorted(waiting)))


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description="안드로이드 기기의 FT1/FT2 세이브 백업·복원",
                                 formatter_class=argparse.RawDescriptionHelpFormatter, epilog=__doc__)
    common = argparse.ArgumentParser(add_help=False)
    common.add_argument("-s", "--serial", help="기기 시리얼 (여러 대 연결됐을 때)")
    ed = common.add_mutually_exclusive_group()
    ed.add_argument("--pub", dest="edition", action="store_const", const="pub", help="공개판만")
    ed.add_argument("--personal", dest="edition", action="store_const", const="personal", help="개인판만")
    sub = ap.add_subparsers(dest="cmd", required=True)
    p = sub.add_parser("list", parents=[common], help="설치된 앱과 세이브 보기")
    p.add_argument("game", nargs="?", choices=list(PACKAGES))
    p = sub.add_parser("backup", parents=[common], help="기기 → PC")
    p.add_argument("game", nargs="?", choices=list(PACKAGES))
    p.add_argument("-o", "--out", type=Path, default=BACKUP_ROOT, help=f"저장할 곳 (기본 {BACKUP_ROOT})")
    p.add_argument("--no-restart", action="store_true", help="앱을 다시 시작하지 않고 기기의 백업 폴더를 그대로 가져옴")
    p = sub.add_parser("restore", parents=[common], help="PC → 기기")
    p.add_argument("game", choices=list(PACKAGES))
    p.add_argument("src", nargs="+", help="세이브 폴더 또는 saveNN.dat 파일")
    p.add_argument("-o", "--out", type=Path, default=BACKUP_ROOT, help="복원 전 백업을 저장할 곳")
    a = ap.parse_args(argv)
    sys.stdout.reconfigure(line_buffering=True)

    try:
        adb = find_adb()
        r = subprocess.run([adb, "devices", "-l"], capture_output=True, text=True)
        dev = Device(adb, pick_device(parse_devices(r.stdout), a.serial))
        pkgs = pick_packages(dev.installed(), a.game, a.edition)
        print(f"기기: {dev.serial} ({dev.model()})")
        if a.cmd == "list":
            do_list(dev, pkgs)
        elif a.cmd == "backup":
            for pkg in pkgs:
                do_backup(dev, pkg, a.out, refresh=not a.no_restart)
        else:
            if len(pkgs) > 1:
                raise ToolError("공개판과 개인판이 둘 다 있습니다. --pub 또는 --personal로 고르세요.")
            do_restore(dev, pkgs[0], collect_sources(a.src), a.out)
    except ToolError as e:
        print(f"오류: {e}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
