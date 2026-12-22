"""C++ 엔진(fttool)의 출력을 Python 참조 도구와 비교한다.

사용법:
    python tools/compare_engine.py [--limit N] [--tool <fttool 경로>] (기본: ftlib/buildpaths.py)

- 맵 렌더링: fttool render-map 결과와 tools/map_view.py 결과를 픽셀 단위로 비교
  (두 게임 모두 배경 포함). 두 쪽 모두 원본처럼 화면 팔레트 하나(마지막 타일셋, 없으면 배경)로 칠한다.
"""

from __future__ import annotations

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from ftlib import mapfmt  # noqa: E402
from ftlib.resfs import GameFS  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
from ftlib.buildpaths import FTTOOL as DEFAULT_TOOL  # noqa: E402
KNOWN_PALETTE_DIFF: set[tuple[str, str]] = set()  # map_view가 원본처럼 화면 팔레트 하나로 칠하므로 없음


def map_names(game: str) -> list[str]:
    return sorted(p.name for p in (REPO / "private" / game / "Map").iterdir() if p.suffix.lower() == ".map")


def compare_maps(tool: Path, limit: int | None = None) -> tuple[int, list[tuple]]:
    from PIL import Image, ImageChops

    import map_view

    compared, bad = 0, []
    with tempfile.TemporaryDirectory() as tmp:
        for game in ("ft1", "ft2"):
            fs = GameFS(REPO / "private" / game)
            names = map_names(game)
            if limit:
                names = names[:limit]
            for name in names:
                out = Path(tmp) / f"{game}_{name}.bmp"
                args = [str(tool), "render-map", str(REPO / "private" / game), name, str(out)]
                args.append("--bg")  # 원본은 두 게임 모두 배경을 깐다
                r = subprocess.run(args, capture_output=True, text=True)
                if r.returncode != 0:
                    bad.append((game, name, "tool error", r.stderr.strip()))
                    continue
                with Image.open(out) as im:
                    eng = im.convert("RGB")
                m = mapfmt.parse(fs.read("map/" + name))
                ref = map_view.render(fs, m, bg=True).convert("RGB")
                compared += 1
                if eng.size != ref.size:
                    bad.append((game, name, "size", eng.size, ref.size))
                    continue
                bbox = ImageChops.difference(eng, ref).getbbox()
                if bbox and (game, name.lower()) not in KNOWN_PALETTE_DIFF:
                    bad.append((game, name, "pixels", bbox))
    return compared, bad


def apd_names(game: str) -> list[str]:
    return sorted(p.name for p in (REPO / "private" / game / "Sprite").iterdir() if p.suffix.lower() == ".apd")


def compare_apd_compile(tool: Path, limit: int | None = None) -> tuple[int, list]:
    """fttool apd-compile 출력과 apdanim(원본 대조 완료) 결과를 비교."""
    import struct

    from ftlib import apd as apdmod
    from ftlib import apdanim

    compared, bad = 0, []
    for game in ("ft1", "ft2"):
        names = apd_names(game)[:limit] if limit else apd_names(game)
        for name in names:
            a = apdmod.parse((REPO / "private" / game / "Sprite" / name).read_bytes())
            t = apdanim.Tables()
            ok = apdanim.compile_apd(t, 0, [(x.name, x.script.encode("cp949", "replace")) for x in a.anims])
            lines = [f"ok {int(ok)}"]
            if ok:
                for i in range(len(a.anims)):
                    r = t.anims[i]
                    lines.append(f"A {i} {r.first} {r.count} {r.name_id}")
                for i, st in enumerate(t.steps):
                    bx, by = struct.unpack("<II", struct.pack("<ff", st.vx, st.vy))
                    lines.append(f"S {i} {st.first} {st.count} {bx:08x} {by:08x} {st.dx} {st.dy} {st.no_move}")
                for i, f in enumerate(t.frames):
                    lines.append(f"F {i} {f.duration} {f.pose} {f.param} {f.pflag} {f.flip} {f.marker}")
            r = subprocess.run([str(tool), "apd-compile", str(REPO / "private" / game), name], capture_output=True, text=True)
            compared += 1
            got = r.stdout.splitlines()
            if r.returncode != 0 or got != lines:
                first = next((i for i, (x, y) in enumerate(zip(got, lines)) if x != y), min(len(got), len(lines)))
                bad.append((game, name, "compile", got[first:first + 1], lines[first:first + 1]))
    return compared, bad


def compare_apd_play(tool: Path, limit: int | None = None, per_apd: int = 3) -> tuple[int, list]:
    """fttool apd-play 상태와 apdanim.Player(원본 대조 완료)를 비교."""
    import random

    from ftlib import apd as apdmod
    from ftlib import apdanim

    rnd = random.Random(11)
    flag_cases = [0x03, 0x01, 0x13, 0x23, 0x43, 0x33, 0x81]
    compared, bad = 0, []
    for game in ("ft1", "ft2"):
        names = apd_names(game)[:limit] if limit else apd_names(game)
        for name in names:
            a = apdmod.parse((REPO / "private" / game / "Sprite" / name).read_bytes())
            t = apdanim.Tables()
            if not a.anims or not apdanim.compile_apd(
                    t, 0, [(x.name, x.script.encode("cp949", "replace")) for x in a.anims]):
                continue
            for ai in rnd.sample(range(len(a.anims)), min(per_apd, len(a.anims))):
                flags = rnd.choice(flag_cases)
                times, now = [], 1000
                for _ in range(60):
                    now += rnd.choice([16, 17, 33, 50, 100, 250])
                    times.append(now)
                pl = apdanim.Player()
                pl.start(t, ai, flags)
                exp = []
                for now in times:
                    r = pl.update(t, now)
                    vals = [pl.step, pl.frame, pl.counter, pl.acc_x, pl.acc_y, pl.disp_x, pl.disp_y,
                            pl.t0 & 0xFFFFFFFF, pl.elapsed, pl.flags, pl.mode, pl.pose, pl.flip, pl.active]
                    exp.append(" ".join(map(str, [int(r)] + vals)))
                out = subprocess.run([str(tool), "apd-play", str(REPO / "private" / game), name, str(ai), hex(flags)]
                                     + [str(x) for x in times], capture_output=True, text=True)
                compared += 1
                if out.stdout.splitlines() != exp:
                    bad.append((game, name, a.anims[ai].name, hex(flags), "play"))
    return compared, bad


def compare_poses(tool: Path, limit: int | None = None, per_apd: int = 2) -> tuple[int, list]:
    """fttool render-pose와 apd_view.render_pose_rgba를 픽셀 비교 (반전 0~3)."""
    import random

    from PIL import Image, ImageChops

    import apd_view
    from ftlib import apd as apdmod

    rnd = random.Random(5)
    compared, bad = 0, []
    with tempfile.TemporaryDirectory() as tmp:
        for game in ("ft1", "ft2"):
            fs = GameFS(REPO / "private" / game)
            names = apd_names(game)[:limit] if limit else apd_names(game)
            for name in names:
                a = apdmod.parse((REPO / "private" / game / "Sprite" / name).read_bytes())
                if not a.poses or len({n.lower().rstrip(".") for n in a.bmp_names}) != 1:
                    continue  # BMP가 여러 장이면 팔레트가 서로 다를 수 있어 제외
                for pi in rnd.sample(range(len(a.poses)), min(per_apd, len(a.poses))):
                    flip = rnd.randint(0, 3)
                    out = Path(tmp) / "pose.bmp"
                    subprocess.run([str(tool), "render-pose", str(REPO / "private" / game), name, str(pi), str(flip),
                                    str(out)], check=True, capture_output=True)
                    with Image.open(out) as im:
                        eng = im.convert("RGB")
                    ref = Image.new("RGBA", (256, 256), (24, 24, 32, 255))
                    ref.alpha_composite(apd_view.render_pose_rgba(fs, a, pi, flip))
                    compared += 1
                    if ImageChops.difference(eng, ref.convert("RGB")).getbbox():
                        bad.append((game, name, pi, flip, "pose"))
    return compared, bad


def main(argv=None) -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--tool", type=Path, default=DEFAULT_TOOL)
    ap.add_argument("--limit", type=int)
    args = ap.parse_args(argv)
    if not args.tool.exists():
        print(f"fttool 없음: {args.tool} (scripts\\build-desktop.cmd 또는 scripts/build-apple.sh macos로 빌드)")
        return 2
    all_bad = []
    for label, fn in (("maps", compare_maps), ("apd compile", compare_apd_compile),
                      ("apd play", compare_apd_play), ("poses", compare_poses)):
        compared, bad = fn(args.tool, args.limit)
        print(f"{label}: compared {compared}, mismatches {len(bad)}")
        for b in bad[:10]:
            print("  ", b)
        all_bad += bad
    return 1 if all_bad else 0


if __name__ == "__main__":
    sys.exit(main())
