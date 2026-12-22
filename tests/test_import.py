"""원본 가져오기 (fttool import): DOSBox 이미지 묶음에서 꺼낸 게임 폴더가 맞는지.

묶음(other-version/FT?_Win95_260819)과 엔진이 있을 때만. 꺼낸 파일은 Python FAT16 리더(tools/fat16.py)와,
지금 데이터(ft1/·ft2/)와 겹치는 파일은 그 파일과 바이트가 같아야 하고, CD 음악 트랙은 지금 OGG와 샘플 수가 같아야 한다.
"""

import os
import shutil
import subprocess
import sys
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO / "tools"))

from fat16 import Fat  # noqa: E402

from ftlib.buildpaths import FTTOOL  # noqa: E402
BUNDLES = {
    "ft1": (REPO / "private" / "other-version" / "FT1_Win95_260819", "FTactics"),
    "ft2": (REPO / "private" / "other-version" / "FT2_Win95_260819", "FT"),
}

pytestmark = [
    pytest.mark.skipif(not FTTOOL.exists(), reason="fttool 미빌드"),
    pytest.mark.skipif(not all(b.is_dir() for b, _ in BUNDLES.values()), reason="이미지 묶음 없음"),
]


def run(*args, env=None, check=True):
    return subprocess.run([str(FTTOOL), *map(str, args)], capture_output=True, text=True, encoding="utf-8",
                          errors="replace", env=env, check=check)


@pytest.fixture(scope="module")
def imported(tmp_path_factory):
    base = tmp_path_factory.mktemp("import")
    out = {}
    for game, (bundle, _) in BUNDLES.items():
        run("import", bundle, base / game, game)
        out[game] = base / game
    return out


@pytest.mark.parametrize("game", ["ft1", "ft2"])
def test_import_files_match_image_and_current_data(imported, game):
    bundle, root = BUNDLES[game]
    fat = Fat(str(bundle / "image.img"))
    ours = {}
    for dp, _, fn in os.walk(REPO / "private" / game):
        for f in fn:
            ours[os.path.relpath(os.path.join(dp, f), REPO / "private" / game).replace("\\", "/").upper()] = os.path.join(dp, f)
    n = same = 0
    for p, info in fat.walk(root):
        rel = p[len(root) + 1:]
        if info is None or "/" not in rel or rel.upper().startswith("SAVE/"):
            continue
        data = fat.read_file(info)
        assert (imported[game] / rel).read_bytes() == data, rel
        n += 1
        o = ours.get(rel.upper())
        if o is not None:
            assert Path(o).read_bytes() == data, rel
            same += 1
    assert n > 3000 and same > 1400
    assert not (imported[game] / "Save").exists()
    assert (imported[game] / "Ft.exe").stat().st_size > 300000
    assert run("import-check", imported[game]).stdout.startswith("ok ")


@pytest.mark.parametrize("game", ["ft1", "ft2"])
def test_import_music_tracks_match_current_ogg(imported, game):
    oggs = sorted(p.name for p in (REPO / "private" / game / "MUSIC").glob("Track*.ogg"))
    wavs = sorted(p.name for p in (imported[game] / "MUSIC").glob("Track*.wav"))
    assert [w[:-4] for w in wavs] == [o[:-4] for o in oggs]
    a = run("audio-info", REPO / "private" / game, *[f"MUSIC/{o}" for o in oggs]).stdout.split("\n")
    b = run("audio-info", imported[game], *[f"MUSIC/{w}" for w in wavs]).stdout.split("\n")
    frames = lambda lines: [l.split()[1:4] for l in lines if l.strip()]  # noqa: E731
    if game == "ft2":
        assert frames(a) == frames(b)  # rate ch frames (샘플 단위까지 같은 길이)
    else:
        # FT1의 지금 OGG는 다른 CD 추출본: 트랙마다 앞뒤 무음 길이가 달라 0~6초 차이
        for x, y in zip(frames(a), frames(b)):
            assert x[:2] == y[:2] and abs(int(x[2]) - int(y[2])) < 44100 * 6


def test_import_check_detects_damage(imported, tmp_path):
    d = tmp_path / "ft2"
    shutil.copytree(imported["ft2"], d, ignore=shutil.ignore_patterns("MUSIC"))
    r = run("import-check", d, check=False)
    assert r.returncode == 1 and "Track02.wav" in r.stdout
    shutil.copytree(imported["ft2"] / "MUSIC", d / "MUSIC")
    assert run("import-check", d).returncode == 0
    victim = next((d / "Map").iterdir())
    victim.write_bytes(victim.read_bytes()[:-1])
    r = run("import-check", d, check=False)
    assert r.returncode == 1 and victim.name in r.stdout
    (d / "ftimport.txt").unlink()
    assert run("import-check", d, check=False).returncode == 1


def test_import_picked_bundle_and_folder(imported, tmp_path):
    # 앱의 폴더 고르기 (안드로이드 가져오기 화면과 같은 코드): 묶음 폴더(위 폴더를 골라도 됨)와 꺼낸 폴더
    r = run("import-picked", BUNDLES["ft2"][0].parent, tmp_path / "b", "ft2", check=False)
    # other-version에는 두 묶음이 있어 가장 얕은 것을 고른다 (둘 다 1단계라 어느 쪽이든 게임을 확인)
    assert "kind bundle" in r.stdout
    r = run("import-picked", BUNDLES["ft2"][0], tmp_path / "b", "ft2")
    assert "kind bundle" in r.stdout and "ok FT2_Win95_260819" in r.stdout
    r = run("import-picked", imported["ft1"], tmp_path / "f", "ft1")
    assert "kind folder" in r.stdout and "ok FT1_Win95_260819" in r.stdout
    assert run("import-check", tmp_path / "f").stdout.startswith("ok ")
    # 다른 게임의 꺼낸 폴더: 오류, 아무것도 남지 않음
    r = run("import-picked", imported["ft1"], tmp_path / "g", "ft2", check=False)
    assert r.returncode == 1 and "다른 게임" in r.stdout
    assert not [p for p in tmp_path.iterdir() if p.name.startswith("g")]
    # 아무것도 없는 폴더
    (tmp_path / "empty").mkdir()
    r = run("import-picked", tmp_path / "empty", tmp_path / "e", "ft2", check=False)
    assert "kind none" in r.stdout and r.returncode == 1


def test_import_wrong_game_leaves_nothing(tmp_path):
    out = tmp_path / "x"
    r = run("import", BUNDLES["ft2"][0], out, "ft1", check=False)
    assert r.returncode != 0
    assert not out.exists() and not (tmp_path / "x.part").exists()


def test_import_ft2_playthrough_matches_current_data(imported):
    a = run("playthrough", imported["ft2"], REPO / "work" / "fonts" / "ft2", 1, 4,
            env=dict(os.environ, FT_IMPORT="voice=0")).stdout
    b = run("playthrough", REPO / "private" / "ft2", REPO / "work" / "fonts" / "ft2", 1, 4).stdout
    assert a == b and "battles" in a


def test_import_ft1_playthrough_matches_current_data(imported):
    # FT1 이미지의 Data에는 이벤트가 없다: 판본 구성이 EvntN(음성 없음)을 Data로 덧씌운다
    env = dict(os.environ, FT_IMPORT="voice=0")
    a = run("playthrough", imported["ft1"], REPO / "work" / "fonts" / "ft1", 1, 4, env=env).stdout
    b = run("playthrough", REPO / "private" / "ft1", REPO / "work" / "fonts" / "ft1", 1, 4).stdout
    assert a == b and "battles" in a


@pytest.mark.parametrize("opts", ["voice=1", "voice=1,hard=1"])
def test_import_ft1_variants_play(imported, opts):
    a = run("playthrough", imported["ft1"], REPO / "work" / "fonts" / "ft1", 1, 4,
            env=dict(os.environ, FT_IMPORT=opts)).stdout
    assert "stage 4" in a and "battles" in a


def test_import_variant_overlays(imported):
    def which(game, opts, *rel):
        out = run("fs-which", imported[game], *rel, env=dict(os.environ, FT_IMPORT=opts)).stdout.split("\n")
        return [l.split(" ", 1)[1].rsplit("/", 2)[-2].upper() for l in out if l.strip()]
    rel = ("data/event01.dat", "data/item.dat", "data/race.dat")
    assert which("ft1", "voice=0", *rel) == ["EVNTN", "DATA", "DATA"]
    assert which("ft1", "voice=1", *rel) == ["EVNTV", "DATA", "DATA"]
    assert which("ft1", "voice=1,hard=1", *rel) == ["EVNTV", "DATH", "DATH"]
    assert which("ft2", "voice=0", "data/event07.dat", "data/item.dat") == ["DATA", "DATA"]
    assert which("ft2", "voice=1", "data/event07.dat", "data/item.dat") == ["VDAT", "VDAT"]
    # ftoptions.txt가 없으면 음성 있음
    assert which("ft2", "", "data/event07.dat") == ["VDAT"]


def test_import_wav_bgm_plays_like_ogg(imported, tmp_path):
    # 가져온 CD 트랙(WAV)으로 BGM: EVENT01 gohome의 한 번만 재생되는 bgm 3(Track05)이 OGG와 같은 때 끝난다
    save = REPO / "private" / "ft2" / "Save" / "save00.dat"
    if not save.exists():
        pytest.skip("FT2 세이브 없음")
    logs = []
    for d, opts in ((REPO / "private" / "ft2", ""), (imported["ft2"], "voice=0")):
        env = dict(os.environ, FT_SAVE=str(save), FT_CLICK_MS="1500", FT_SFXLOG="1", FT_IMPORT=opts)
        r = run("event-audio", d, REPO / "work" / "fonts" / "ft2", 1, "gohome", 112, tmp_path / "a.wav", env=env)
        logs.append([l for l in r.stdout.splitlines() if l.startswith("bgm ")])
        pcm = (tmp_path / "a.wav").read_bytes()[44 + 44100 * 4 * 5:44 + 44100 * 4 * 6]
        assert max(abs(int.from_bytes(pcm[i:i + 2], "little", signed=True)) for i in range(0, len(pcm), 2)) > 1000
    assert logs[0] == logs[1] and [b.split()[1] for b in logs[1]] == ["on", "off", "on"], logs


def test_import_ft2_new_voice_events_play_flashback_once(imported, tmp_path):
    # 묶음의 음성 이벤트(VDAT)는 shinvee 0.9v보다 새 판: EVENT07 roof_fall 회상 음성(stage07\outdoor 41~49)을
    # 스크립트가 직접 튼다. 엔진의 회상 음성 보정(ft2_flashback_voice)은 꺼져 같은 음성이 겹치지 않아야 한다
    import struct
    src = REPO / "private" / "ft2" / "Save" / "save08.dat"
    if not src.exists():
        pytest.skip("FT2 세이브 없음")
    data = bytearray(src.read_bytes())
    al = 0x1D4 + 124
    for slot, uid, race in ((2, 3, 2), (3, 4, 3), (4, 5, 4)):
        o = 0x1D4 + 124 * slot
        data[o:o + 124] = data[al:al + 124]
        struct.pack_into("<hh", data, o, uid, race)
    save = tmp_path / "q7.dat"
    save.write_bytes(bytes(data))
    env = dict(os.environ, FT_CLICK_MS="300", FT_SAVE=str(save), FT_MAP="53", FT_SFXLOG="1", FT_IMPORT="voice=1")
    r = run("event-audio", imported["ft2"], REPO / "work" / "fonts" / "ft2", 7, "roof_fall", 122, tmp_path / "a.wav", env=env)
    on = [int(l.split()[4]) for l in r.stdout.splitlines() if l.startswith("voice on")]
    # VDAT EVENT07: 음성 명령 40(7664) 41(7797) 42(7878) 43(7954) 44(8090) 45(8169) 46(8256) 47(8327) 48(8384)
    # 48.1(8490) 49(8620). 클릭 300ms라 이어지는 것은 합쳐져 9번, 모두 음성 명령 바로 뒤
    flash = [pc for pc in on if 7650 < pc < 8700]
    assert flash == [7720, 7848, 7934, 8015, 8219, 8298, 8381, 8564, 8659], on


from ftlib.buildpaths import FTIMPORT  # noqa: E402

GDI = sys.platform == "win32"  # ftimport는 Windows에서만 원본 글꼴(fonts/)을 만든다


@pytest.mark.skipif(not FTIMPORT.exists(), reason="ftimport 미빌드")
def test_pc_importer_zip_roundtrip(imported, tmp_path):
    # PC 도구 기본: 음악 OGG 압축 + store ZIP. 앱 쪽 코드(extract_store_zip)로 풀면 검사를 통과하고,
    # OGG는 원음 WAV와 샘플 수가 같다
    import zipfile
    r = subprocess.run([str(FTIMPORT), str(BUNDLES["ft1"][0]), str(tmp_path / "ft1"), "--ft1"], capture_output=True,
                       timeout=600)
    assert r.returncode == 0, r.stdout.decode("utf-8", "replace")
    zp = tmp_path / "ft1.zip"
    assert zp.exists() and not (tmp_path / "ft1").exists() and not (tmp_path / "ft1-tmp").exists()
    with zipfile.ZipFile(zp) as z:
        assert z.testzip() is None
        assert all(i.compress_type == zipfile.ZIP_STORED for i in z.infolist())
        assert not [n for n in z.namelist() if n.endswith(".wav") and n.startswith("MUSIC/")]
    assert run("import-zip", zp, tmp_path / "x").stdout.startswith("ok FT1_Win95_260819")
    tracks = sorted(p.stem for p in (tmp_path / "x" / "MUSIC").glob("*.ogg"))
    a = run("audio-info", tmp_path / "x", *[f"MUSIC/{t}.ogg" for t in tracks]).stdout.split("\n")
    b = run("audio-info", imported["ft1"], *[f"MUSIC/{t}.wav" for t in tracks]).stdout.split("\n")
    frames = lambda lines: [l.split()[1:4] for l in lines if l.strip()]  # noqa: E731
    assert len(tracks) == 26 and frames(a) == frames(b)
    # 원본 글꼴: 이 PC의 GDI로 만든 fonts/가 들어 있고, 개인판 글꼴(tools/make_fonts.py)과 바이트까지 같다
    fdir = tmp_path / "x" / "fonts"
    assert run("fonts-which", tmp_path / "x").stdout.strip() == (fdir.as_posix() if GDI else "-")
    if GDI and (REPO / "work" / "fonts" / "ft1").is_dir():
        mine = sorted(p.name for p in (REPO / "work" / "fonts" / "ft1").glob("*.ftf"))
        assert mine == sorted(p.name for p in fdir.glob("*.ftf"))
        assert all((fdir / n).read_bytes() == (REPO / "work" / "fonts" / "ft1" / n).read_bytes() for n in mine)
    # 꺼낸 데이터로 진행
    out = run("playthrough", tmp_path / "x", REPO / "work" / "fonts" / "ft1", 1, 2, env=dict(os.environ, FT_IMPORT="voice=0"))
    assert "stage 2" in out.stdout
    # 앱의 폴더 고르기 (import-picked): ZIP이 든 폴더를 고름. 기존 데이터는 검사를 통과한 뒤에만 바뀐다
    pick = tmp_path / "pick" / "Download"
    pick.mkdir(parents=True)
    zp.rename(pick / zp.name)
    (tmp_path / "app").mkdir()
    (tmp_path / "app" / "keep.txt").write_text("old")
    r = run("import-picked", tmp_path / "pick", tmp_path / "app", "ft2", check=False)
    assert "kind zip" in r.stdout and "다른 게임" in r.stdout and r.returncode == 1
    assert (tmp_path / "app" / "keep.txt").exists() and not (tmp_path / "app.new").exists()
    r = run("import-picked", tmp_path / "pick", tmp_path / "app", "ft1")
    assert "kind zip" in r.stdout and "ok FT1_Win95_260819" in r.stdout
    assert not (tmp_path / "app" / "keep.txt").exists() and run("import-check", tmp_path / "app").stdout.startswith("ok ")
    assert run("fonts-which", tmp_path / "app").stdout.strip() == ((tmp_path / "app" / "fonts").as_posix() if GDI else "-")
    zp = pick / zp.name

    # 망가진 ZIP: 내용 1바이트를 바꾸면 CRC 오류, 아무것도 남지 않음
    data = bytearray(zp.read_bytes())
    data[len(data) // 2] ^= 0xFF
    bad = tmp_path / "bad.zip"
    bad.write_bytes(bytes(data))
    r = run("import-zip", bad, tmp_path / "y", check=False)
    assert r.returncode != 0 and not (tmp_path / "y").exists() and not (tmp_path / "y.part").exists()


@pytest.mark.skipif(not FTIMPORT.exists(), reason="ftimport 미빌드")
def test_pc_importer_folder_wav(tmp_path):
    r = subprocess.run([str(FTIMPORT), str(BUNDLES["ft2"][0]), str(tmp_path / "ft2"), "--folder", "--wav"],
                       capture_output=True, timeout=600)
    assert r.returncode == 0, r.stdout.decode("utf-8", "replace")
    assert len(list((tmp_path / "ft2" / "MUSIC").glob("*.wav"))) == 25
    assert run("import-check", tmp_path / "ft2").stdout.startswith("ok FT2_Win95_260819")
    # 원본 글꼴: 목록과 다르면(망가짐) 쓰지 않는다 (앱 글꼴로). --no-fonts면 넣지 않는다
    fdir = tmp_path / "ft2" / "fonts"
    if GDI:
        assert run("fonts-which", tmp_path / "ft2").stdout.strip() == fdir.as_posix()
        with open(fdir / "batang_b_16.ftf", "ab") as f:
            f.write(b"x")
        assert run("fonts-which", tmp_path / "ft2").stdout.strip() == "-"
        (fdir / "batang_b_16.ftf").unlink()
    else:
        assert not fdir.exists()
    assert run("fonts-which", tmp_path / "ft2").stdout.strip() == "-"
    # 다른 게임으로 지정하면 오류, 아무것도 남지 않음
    r = subprocess.run([str(FTIMPORT), str(BUNDLES["ft2"][0]), str(tmp_path / "z"), "--ft1"], capture_output=True,
                       timeout=600)
    assert r.returncode == 1 and "다른 게임" in r.stdout.decode("utf-8", "replace")
    assert not [p for p in tmp_path.iterdir() if p.name.startswith("z")]


WINFONTS = [Path("C:/Windows/Fonts/gulim.ttc"), Path("C:/Windows/Fonts/batang.ttc")]


@pytest.mark.skipif(not all(p.exists() for p in WINFONTS), reason="굴림·바탕 글꼴 파일 없음")
def test_import_picked_bundle_with_windows_fonts(tmp_path):
    # 앱에서 이미지 묶음 폴더에 gulim.ttc·batang.ttc를 같이 넣고 고르면 FreeType으로 원본 글꼴을 만들어 쓴다
    # (묶음은 크니 같은 드라이브에 하드 링크로 고른 폴더를 꾸민다)
    pick = REPO / "work" / "build" / "pytest-pick-fonts"
    shutil.rmtree(pick, ignore_errors=True)
    try:
        src = BUNDLES["ft2"][0]
        for p in src.rglob("*"):
            if p.is_file():
                (pick / p.relative_to(src)).parent.mkdir(parents=True, exist_ok=True)
                os.link(p, pick / p.relative_to(src))
        (pick / "fonts").mkdir()
        for f in WINFONTS:
            shutil.copy(f, pick / "fonts" / f.name.upper())  # 이름 대소문자는 상관없음
        r = run("import-picked", pick, tmp_path / "app", "ft2")
        assert "kind bundle" in r.stdout and "ok FT2_Win95_260819" in r.stdout and "fonts made" in r.stdout, r.stdout
        fdir = tmp_path / "app" / "fonts"
        assert run("fonts-which", tmp_path / "app").stdout.strip() == fdir.as_posix()
        assert not [p for p in fdir.iterdir() if p.suffix.lower() in (".ttc", ".ttf")]  # 글꼴 파일은 남기지 않음
        if (REPO / "work" / "fonts" / "ft2").is_dir():
            for n in ["gulim_12.ftf", "batang_b_16.ftf"]:  # 글꼴 안 비트맵 크기: GDI와 같음
                assert (fdir / n).read_bytes() == (REPO / "work" / "fonts" / "ft2" / n).read_bytes(), n
    finally:
        shutil.rmtree(pick, ignore_errors=True)
