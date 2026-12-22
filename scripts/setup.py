"""저장소를 받은 뒤 빌드 준비: 폴더 만들기, 필요한 프로그램 점검, Noto 글꼴 받기, 서명 키 만들기 (docs/BUILD.md).

    python scripts/setup.py                 # private/·work/ 만들기 + 점검 (무엇을 빌드할 수 있는지 알려 줌)
    python scripts/setup.py --noto          # 공개판 글꼴 재료 Noto Sans KR·Noto Serif KR 받기 (work/third_party/fonts)
    python scripts/setup.py --key pub       # 공개판 서명 키 만들기 (private/android/pub.jks + keystore-pub.properties)
    python scripts/setup.py --key release   # 개인판 서명 키 만들기 (private/android/release.jks + keystore.properties)

점검만 하고 고치지는 않는다 (예외: Android SDK를 찾으면 platform/android/local.properties가 없을 때 만든다).
"""

from __future__ import annotations

import argparse
import hashlib
import importlib
import os
import secrets
import shutil
import subprocess
import sys
import urllib.request
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
PRIVATE = REPO / "private"
WORK = REPO / "work"
KEYS = PRIVATE / "android"

PY_PACKAGES = [("PIL", "Pillow"), ("numpy", "numpy"), ("pefile", "pefile"), ("unicorn", "unicorn"),
               ("pytest", "pytest"), ("fontTools", "fonttools")]
SDK_PLATFORM = "android-36"  # app/build.gradle compileSdk
SDK_NDK = "29.0.14206865"  # app/build.gradle ndkVersion
SDK_CMAKE = "3.31.6"  # app/build.gradle externalNativeBuild.cmake.version

# Noto: google/fonts 저장소의 가변 글꼴을 이 커밋으로 고정해 받고, fontTools로 정적 굵기를 만든다.
# 이렇게 만든 정적 글꼴로 뜬 fonts-pub은 Google Fonts 내려받기(static/)로 뜬 것과 바이트까지 같다 (68개 파일 확인).
NOTO_COMMIT = "ba5b6e57f9ba58c967fbe54dafb5eaa12fcc77c9"
NOTO_BASE = f"https://raw.githubusercontent.com/google/fonts/{NOTO_COMMIT}/ofl"
NOTO = {
    "Noto_Sans_KR": ("notosanskr", "NotoSansKR", "194018e6b2b293a7964f037b25c0249ce1418bc9ab3c971060a03aa57861e252",
                     "1c05c68c34f9708415aada51f17e1b0092d2cea709bf4a94cd38114f9e73d7d9"),
    "Noto_Serif_KR": ("notoserifkr", "NotoSerifKR", "11f8d5de6f1b79195efba3828aaa2ec95c1178f5ae976fb23c8d53250a9938f3",
                      "5e0da210fb04058a8c0087985d2d456b931c2579811a49655721d3cf0c36b6d6"),
}
NOTO_WEIGHTS = {"Regular": 400, "Medium": 500, "SemiBold": 600, "Bold": 700}  # tools/make_fonts_noto.py, make_pub_icon.py가 쓰는 것
NOTO_DIR = WORK / "third_party" / "fonts"

KEY_FILES = {"pub": ("pub.jks", "keystore-pub.properties", "ftportpub"),
             "release": ("release.jks", "keystore.properties", "ftport")}


def ok(flag: bool) -> str:
    return "OK " if flag else "-- "


# ---------------------------------------------------------------- 찾기

def find_sdk() -> Path | None:
    for v in ("ANDROID_HOME", "ANDROID_SDK_ROOT"):
        if os.environ.get(v) and Path(os.environ[v]).is_dir():
            return Path(os.environ[v])
    lp = REPO / "platform" / "android" / "local.properties"
    if lp.exists():
        for line in lp.read_text(encoding="utf-8", errors="replace").splitlines():
            if line.startswith("sdk.dir="):
                p = Path(line[8:].replace("\\:", ":").replace("\\\\", "\\"))
                if p.is_dir():
                    return p
    p = Path(os.environ.get("LOCALAPPDATA", "")) / "Android" / "Sdk"
    return p if p.is_dir() else None


def find_java() -> Path | None:
    cands = []
    if os.environ.get("JAVA_HOME"):
        cands.append(Path(os.environ["JAVA_HOME"]))
    cands.append(Path(os.environ.get("ProgramFiles", r"C:\Program Files")) / "Android" / "Android Studio" / "jbr")
    for c in cands:
        if (c / "bin" / "java.exe").exists() or (c / "bin" / "java").exists():
            return c
    return None


def java_major(home: Path) -> int:
    try:
        r = subprocess.run([str(home / "bin" / "java"), "-version"], capture_output=True, text=True, timeout=30)
        v = (r.stderr or r.stdout).split('"')[1]
        return int(v.split(".")[0])
    except Exception:
        return 0


def find_vs() -> Path | None:
    vswhere = Path(os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)")) / "Microsoft Visual Studio" / "Installer" / "vswhere.exe"
    if not vswhere.exists():
        return None
    # build-desktop.cmd와 같이: 2022(17.x)가 있으면 그것, 없으면 가장 새 것
    for ver in (["-version", "[17.0,18.0)"], []):
        r = subprocess.run([str(vswhere), "-latest", "-products", "*", *ver, "-requires",
                            "Microsoft.VisualStudio.Component.VC.Tools.x86.x64", "-property", "installationPath"],
                           capture_output=True, text=True)
        p = r.stdout.strip().splitlines()
        if p:
            return Path(p[0])
    return None


def find_desktop_cmake(sdk: Path | None) -> str | None:
    if os.environ.get("CMAKE_EXE"):
        return os.environ["CMAKE_EXE"]
    for v in ("4.1.2", "3.31.6"):
        if sdk and (sdk / "cmake" / v / "bin" / "cmake.exe").exists():
            return str(sdk / "cmake" / v / "bin" / "cmake.exe")
    return shutil.which("cmake")


# ---------------------------------------------------------------- 점검

def check() -> int:
    for d in (PRIVATE, KEYS, WORK):
        d.mkdir(parents=True, exist_ok=True)
    print(f"저장소: {REPO}")
    print("폴더: private/ (원본·개인 자료·서명 키), work/ (산출물). 둘 다 git 제외\n")

    print("[프로그램]")
    py_ok = sys.version_info >= (3, 10)
    print(f"  {ok(py_ok)}Python {sys.version.split()[0]} (3.10 이상)")
    missing = []
    for mod, pkg in PY_PACKAGES:
        try:
            importlib.import_module(mod)
        except ImportError:
            missing.append(pkg)
    print(f"  {ok(not missing)}Python 패키지" + (f": 없음 {', '.join(missing)} → pip install -r requirements.txt" if missing else ""))
    vs = find_vs()
    print(f"  {ok(vs is not None)}Visual Studio 2022 C++ 도구" + (f": {vs}" if vs else " (\"C++를 사용한 데스크톱 개발\")"))
    sdk = find_sdk()
    cmake = find_desktop_cmake(sdk)
    print(f"  {ok(cmake is not None)}CMake (데스크톱)" + (f": {cmake}" if cmake else ": Android SDK의 CMake를 설치하세요"))
    java = find_java()
    jmajor = java_major(java) if java else 0
    print(f"  {ok(jmajor >= 17)}JDK 17 이상" + (f": {java} ({jmajor})" if java else ": Android Studio를 설치하거나 JAVA_HOME을 정하세요"))
    print(f"  {ok(sdk is not None)}Android SDK" + (f": {sdk}" if sdk else ": Android Studio로 설치하세요"))
    sdk_ok = sdk is not None
    if sdk:
        for name, p in (("SDK Platform " + SDK_PLATFORM, sdk / "platforms" / SDK_PLATFORM),
                        ("NDK " + SDK_NDK, sdk / "ndk" / SDK_NDK), ("CMake " + SDK_CMAKE, sdk / "cmake" / SDK_CMAKE)):
            have = p.is_dir()
            sdk_ok &= have
            print(f"      {ok(have)}{name}" + ("" if have else "  (SDK Manager에서 설치. Gradle이 받을 수도 있음)"))
        lp = REPO / "platform" / "android" / "local.properties"
        if not lp.exists():
            lp.write_text("sdk.dir=" + str(sdk).replace("\\", "\\\\").replace(":", "\\:") + "\n", encoding="utf-8")
            print(f"      만듦: {lp.relative_to(REPO)}")
    keytool = java and ((java / "bin" / "keytool.exe").exists() or (java / "bin" / "keytool").exists())

    print("\n[원본 (private/)]")
    games = {}
    for g in ("ft1", "ft2"):
        have = (PRIVATE / g / "Ft.exe").exists()
        games[g] = have
        print(f"  {ok(have)}private/{g}/Ft.exe  ({'있음' if have else '원본 게임 폴더 전체를 private/' + g + '/에 복사'})")
    for g in ("ft1", "ft2"):
        print(f"  {ok((PRIVATE / f'{g}-voice-patch').is_dir())}private/{g}-voice-patch/  (선택: 음성 패치)")
    for g in ("ft1", "ft2"):
        print(f"  {ok((KEYS / f'{g}-res').is_dir())}private/android/{g}-res/  (선택: 개인판 아이콘, 없으면 공개판 아이콘)")
    keys = {k: (KEYS / v[1]).exists() and (KEYS / v[0]).exists() for k, v in KEY_FILES.items()}
    print(f"  {ok(keys['pub'])}private/android/pub.jks + keystore-pub.properties  (공개판 서명 키: --key pub)")
    print(f"  {ok(keys['release'])}private/android/release.jks + keystore.properties  (개인판 서명 키: --key release)")

    print("\n[산출물 (work/)]")
    noto = all((NOTO_DIR / d / "static" / f"{f}-{w}.ttf").exists() for d, (_, f, _, _) in NOTO.items() for w in NOTO_WEIGHTS)
    print(f"  {ok(noto)}work/third_party/fonts/Noto_*  (--noto)")
    pubf = all((WORK / "fonts-pub" / g / "OFL.txt").exists() for g in ("ft1", "ft2"))
    print(f"  {ok(pubf)}work/fonts-pub/ft1, ft2  (python tools/make_fonts_noto.py)")
    gdif = {g: (WORK / "fonts" / g).is_dir() for g in ("ft1", "ft2")}
    print(f"  {ok(all(gdif.values()))}work/fonts/ft1, ft2  (선택: 개인판 원본 모양 글꼴, python tools/make_fonts.py)")
    imp = (WORK / "build" / "desktop" / "platform" / "importer" / "ftimport.exe").exists()
    print(f"  {ok(imp)}work/build/desktop  (scripts\\build-desktop.cmd Release)")

    android = sdk_ok and jmajor >= 17
    print("\n[할 수 있는 것] (다음 단계는 docs/BUILD.md)")
    steps = []
    if missing:
        steps.append("pip install -r requirements.txt")
    if not imp:
        steps.append("scripts\\build-desktop.cmd Release")
    if not noto:
        steps.append("python scripts/setup.py --noto")
    if not pubf:
        steps.append("python tools/make_fonts_noto.py")
    if not keys["pub"]:
        steps.append("python scripts/setup.py --key pub" + ("" if keytool else "  (JDK의 keytool 필요)"))
    ready = android and imp and pubf and keys["pub"]
    print(f"  {ok(ready)}공개판 배포본: scripts\\build-dist.cmd pub  → work\\dist\\pub" +
          ("" if ready else "\n      먼저: " + " → ".join(steps) if steps else "\n      Android SDK·JDK를 갖추세요"))
    for g in ("ft1", "ft2"):
        fonts = gdif[g] or pubf
        r = android and games[g] and fonts and keys["release"]
        need = [s for s, c in ((f"private/{g} 원본", games[g]), ("글꼴 (work/fonts 또는 fonts-pub)", fonts),
                               ("python scripts/setup.py --key release", keys["release"]), ("Android SDK·JDK", android)) if not c]
        arg = "" if gdif[g] else " dist fonts-pub"
        print(f"  {ok(r)}개인판 {g.upper()}: scripts\\build-dist.cmd {g}{arg}  → work\\dist\\{g}" + ("" if r else "\n      필요: " + ", ".join(need)))
    print(f"  {ok(imp and any(games.values()))}테스트: python -m pytest tests  (원본이 없는 테스트는 건너뜀)")
    return 0


# ---------------------------------------------------------------- Noto

def fetch(url: str, sha: str) -> bytes:
    print(f"  받는 중 {url}")
    with urllib.request.urlopen(url, timeout=300) as r:
        data = r.read()
    got = hashlib.sha256(data).hexdigest()
    if got != sha:
        raise SystemExit(f"해시가 다릅니다: {url}\n  기대 {sha}\n  받음 {got}")
    return data


def noto() -> int:
    try:
        from fontTools.ttLib import TTFont
        from fontTools.varLib import instancer
    except ImportError:
        raise SystemExit("fontTools가 없습니다: pip install -r requirements.txt")
    import io
    for d, (slug, fam, sha, ofl_sha) in NOTO.items():
        out = NOTO_DIR / d
        (out / "static").mkdir(parents=True, exist_ok=True)
        var = fetch(f"{NOTO_BASE}/{slug}/{fam}%5Bwght%5D.ttf", sha)
        (out / f"{fam}-VariableFont_wght.ttf").write_bytes(var)
        (out / "OFL.txt").write_bytes(fetch(f"{NOTO_BASE}/{slug}/OFL.txt", ofl_sha))
        for name, w in NOTO_WEIGHTS.items():
            f = instancer.instantiateVariableFont(TTFont(io.BytesIO(var)), {"wght": w}, updateFontNames=True)
            f.save(out / "static" / f"{fam}-{name}.ttf")
            print(f"  만듦 {(out / 'static' / f'{fam}-{name}.ttf').relative_to(REPO)}")
    print("끝. 다음: python tools/make_fonts_noto.py")
    return 0


# ---------------------------------------------------------------- 서명 키

def make_key(kind: str) -> int:
    jks, props, alias = KEY_FILES[kind]
    KEYS.mkdir(parents=True, exist_ok=True)
    if (KEYS / jks).exists() or (KEYS / props).exists():
        raise SystemExit(f"이미 있습니다: private/android/{jks} 또는 {props}. 덮어쓰지 않습니다 (잃으면 같은 앱으로 업데이트할 수 없음)")
    java = find_java()
    keytool = shutil.which("keytool", path=str(java / "bin")) if java else shutil.which("keytool")
    if not keytool:
        raise SystemExit("keytool을 찾지 못했습니다 (JDK에 있음). JAVA_HOME을 정하세요")
    pw = secrets.token_urlsafe(18)
    name = "FT Port" if kind == "pub" else "FT Port (personal)"
    subprocess.run([keytool, "-genkeypair", "-keystore", str(KEYS / jks), "-storetype", "PKCS12", "-alias", alias,
                    "-keyalg", "RSA", "-keysize", "4096", "-validity", "10000",
                    "-storepass", pw, "-keypass", pw, "-dname", f"CN={name}"], check=True)
    (KEYS / props).write_text(
        "# 서명 키 (로컬 전용, git 제외). jks와 함께 백업하세요. 잃어버리면 같은 앱으로 업데이트 설치가 안 됩니다\n"
        f"storeFile={jks}\nstorePassword={pw}\nkeyAlias={alias}\nkeyPassword={pw}\n", encoding="utf-8")
    print(f"만듦: private/android/{jks}, private/android/{props} (비밀번호는 {props}에 있음). 두 파일을 따로 백업하세요.")
    return 0


def main() -> int:
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(errors="replace")
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--noto", action="store_true", help="Noto Sans KR·Serif KR 받기 (work/third_party/fonts)")
    ap.add_argument("--key", choices=list(KEY_FILES), help="서명 키 만들기 (private/android)")
    a = ap.parse_args()
    if a.noto:
        return noto()
    if a.key:
        return make_key(a.key)
    return check()


if __name__ == "__main__":
    sys.exit(main())
