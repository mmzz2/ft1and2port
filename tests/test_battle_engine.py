"""엔진 전투 맵 계산(이동 범위·사거리·경로·커서)과 FT2 유닛 스프라이트를 원본 기계어(unicorn)와 비교."""

import os
import struct
import subprocess
import sys
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO / "tools"))

import compare_battle  # noqa: E402
import compare_sprite  # noqa: E402

pytestmark = [
    pytest.mark.skipif(not compare_battle.FTTOOL.exists(), reason="fttool 미빌드"),
    # 대부분 원본 게임 데이터로 엔진을 돌린다 (docs/BUILD.md 7절). 원본이 없으면 파일 전체를 건너뛴다
    pytest.mark.skipif(not all((REPO / "private" / g / "Ft.exe").exists() for g in ("ft1", "ft2")),
                       reason="private/ft1, ft2 원본 없음"),
]


def test_battle_map_matches_original(monkeypatch):
    pytest.importorskip("unicorn")
    if not (REPO / "private" / "ft1" / "Ft.exe").exists():
        pytest.skip("원본 exe 없음")
    monkeypatch.setattr(sys, "argv", ["compare_battle.py", "-n", "2", "--maps", "8"])
    assert compare_battle.main() == 0


def test_ft2_battle_map_matches_original(monkeypatch):
    # FT2 규칙(상태 9 제외, 비행/LEVITATE 높이·ZOC 무시, 상태 열 10 비용 -1)을 FT2 원본 기계어와 비교
    pytest.importorskip("unicorn")
    if not (REPO / "private" / "ft2" / "backup" / "Ft.exe").exists():
        pytest.skip("FT2 원본 exe 없음")
    import compare_battle_ft2
    monkeypatch.setattr(sys, "argv", ["compare_battle_ft2.py", "-n", "2", "--maps", "12"])
    assert compare_battle_ft2.main() == 0


def test_ft2_free_battles():
    # FT2 새 게임 → 마을 → 출격(outfield) → 전투 → 강제 클리어(complete) → 경험치 배분(DIALOG 162) → 마을, 두 번
    if not (REPO / "private" / "ft2" / "DATA").exists():
        pytest.skip("FT2 자료 없음")
    env = dict(os.environ, FT_MAXBATTLES="2", FT_TOWNPICK="outfield")
    r = subprocess.run([str(compare_battle.FTTOOL), "playthrough", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"), "1", "1"],
                       capture_output=True, env=env, timeout=900)
    out = r.stdout.decode("cp949", "replace")
    assert r.returncode == 0, out[-2000:]
    assert "stage 1 max battles" in out and "battles 2" in out
    assert out.count("] -> outfield") == 2


def test_ft2_story_town_picks():
    # FT2 이야기 진행: 마을에서 지금 이벤트 파일에 라벨이 있는 항목을 덜 간 순으로 골라 (여관·길드 대화로 출격 조건을
    # 채움) 1장을 끝낸다. 전체(1~17장 → 엔딩 스태프 롤 → 특수 14 이벤트 번호 0 → 제목)는 수동 검증 (문서 참고)
    if not (REPO / "private" / "ft2" / "DATA").exists():
        pytest.skip("FT2 자료 없음")
    r = subprocess.run([str(compare_battle.FTTOOL), "playthrough", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"), "1", "1"],
                       capture_output=True, timeout=900)
    out = r.stdout.decode("cp949", "replace")
    assert r.returncode == 0, out[-2000:]
    assert "stage 1 done" in out and "STUCK" not in out
    assert "] -> inn" in out and "] -> guild" in out and "] -> outfield" in out


def test_ft2_sprite_matches_original(monkeypatch):
    pytest.importorskip("unicorn")
    if not (REPO / "private" / "ft2" / "Ft.exe").exists():
        pytest.skip("원본 exe 없음")
    monkeypatch.setattr(sys, "argv", ["compare_sprite.py", "-n", "300"])
    assert compare_sprite.main() == 0


def test_battle_sim_reaches_game_over():
    """세이브 30(FT1 1번 전투 시작)에서 플레이어가 턴만 넘기면 적 AI가 아군을 쓰러뜨려 GAMEOVER에 이른다."""
    import subprocess

    save = next((p for p in (REPO / "private" / "ft1" / "Save").iterdir() if p.name.lower() == "save30.dat"), None)
    if save is None:
        pytest.skip("세이브 없음")
    r = subprocess.run([str(compare_battle.FTTOOL), "battle-sim", str(REPO / "private" / "ft1"), str(save), "STAGE01", "30"],
                       capture_output=True, check=True)
    out = r.stdout.decode("utf-8", "replace")
    assert "save 31" in out and "banner turn 2" in out
    assert "event 99 GAMEOVER" in out


def test_battle_input_flow(tmp_path):
    """전투 입력: 유닛 선택 → 이동 → 늑대 공격 → 메뉴에서 턴 종료 → 적 턴 (원본 입력 단계 그대로)."""
    import subprocess

    save = next((p for p in (REPO / "private" / "ft1" / "Save").iterdir() if p.name.lower() == "save30.dat"), None)
    if save is None:
        pytest.skip("세이브 없음")
    out_bmp = tmp_path / "b.bmp"
    args = [str(compare_battle.FTTOOL), "render-battle", str(REPO / "private" / "ft1"), str(REPO / "work" / "fonts" / "ft1"), str(save),
            str(out_bmp), "C:31,20", "C:28,19"]
    r = subprocess.run(args, capture_output=True, check=True)
    out = r.stdout.decode("utf-8", "replace")
    assert "stage 1" in out  # 옮긴 뒤 공격 대상 고르기
    r = subprocess.run(args + ["C:27,19"], capture_output=True, check=True)
    out = r.stdout.decode("utf-8", "replace")
    assert "slot 14 id 10 (27,19) hp 12/25" in out  # 늑대 피해
    assert "slot 0 id 1 (28,19) hp 34/34 st 0 exp 7 lv 1 moved 1 acted 1" in out
    # 빈 칸 오른쪽 클릭 = 메뉴 103 [맵] (2번 턴 종료) → 확인 창(DIALOG 126) 예
    r = subprocess.run(args + ["C:27,19", "R:25,25", "m:2", "b:6"], capture_output=True, check=True)
    out = r.stdout.decode("utf-8", "replace")
    assert "save 31" in out and "turn 1" in out
    assert "moved 1" not in out  # 적 턴 끝에 모두 초기화


def test_battle_magic_anim(tmp_path):
    """마법 애니메이션: 마법사로 바꾼 레온이 프레임 버스트를 늑대에게. 시전 동작 → 효과 → 결과 표시 뒤 입력으로 돌아온다."""
    import struct
    import subprocess

    save = next((p for p in (REPO / "private" / "ft1" / "Save").iterdir() if p.name.lower() == "save30.dat"), None)
    if save is None:
        pytest.skip("세이브 없음")
    d = bytearray(save.read_bytes())
    o = 0x194  # 0번 유닛 레코드
    for i, v in ((1, 4), (2, 25), (20, 200), (21, 200), (28, 1), (29, 9)):  # 마법사, Lv25, MP 200, 마법 1·9
        struct.pack_into("<h", d, o + 2 * i, v)
    msave = tmp_path / "magic30.dat"
    msave.write_bytes(d)
    base = [str(compare_battle.FTTOOL), "render-battle", str(REPO / "private" / "ft1"), str(REPO / "work" / "fonts" / "ft1"), str(msave)]
    # 시전 a 동안(300ms)은 효과가 없고 화면 팔레트도 그대로, 끝나면 늑대가 피해를 입고 행동함
    mid = subprocess.run(base + [str(tmp_path / "a.bmp"), "R:31,20", "m:1", "m:0", "C:27,19", "p:300", "m:0"],
                         capture_output=True, check=True).stdout.decode("utf-8", "replace")
    end = subprocess.run(base + [str(tmp_path / "b.bmp"), "R:31,20", "m:1", "m:0", "C:27,19", "m:0", "w:8000"],
                         capture_output=True, check=True).stdout.decode("utf-8", "replace")
    assert "slot 0 id 1 (31,20) hp 34/34 st 0 exp" in end and "acted 1" in end
    assert "slot 14 id 10 (27,19) hp 22/25" in end
    assert "anim 3 fx 13 started 0" in mid  # 범위 2 (Lv25 − 습득 1 ≥ 20): 13칸, 시전 a 동안은 시작 안 함
    assert "anim 3" not in end
    assert "stage 0" in mid and "stage 0" in end
    # 피닉스(자기 중심 범위 3): 대상 클릭 없이 확인 메뉴, phoenix 1개 + 불꽃 10×5개
    ph = subprocess.run(base + [str(tmp_path / "c.bmp"), "R:31,20", "m:1", "m:1", "p:2000", "m:0"],
                        capture_output=True, check=True).stdout.decode("utf-8", "replace")
    assert "anim 3 fx 51" in ph


def test_new_game_to_battle_with_stage_title(tmp_path):
    """새 게임 → 이벤트 1 → op 1D: 스테이지 제목에서 클릭을 기다리고(저장 전), 클릭하면 슬롯 30 저장 뒤 전투 1."""
    import os
    import subprocess

    if not (REPO / "private" / "ft1" / "Ft.exe").exists():
        pytest.skip("게임 없음")
    base = [str(compare_battle.FTTOOL), "render-battle", str(REPO / "private" / "ft1"), str(REPO / "work" / "fonts" / "ft1"), "new"]
    env = dict(os.environ, FT_TITLE="1")
    t = subprocess.run(base + [str(tmp_path / "t.bmp")], capture_output=True, check=True, env=env)
    assert b"save 30" not in t.stdout  # 제목 클릭 전에는 저장하지 않음
    r = subprocess.run(base + [str(tmp_path / "b.bmp")], capture_output=True, check=True)
    out = r.stdout.decode("utf-8", "replace")
    assert "save 30" in out and "stage 0" in out
    assert "slot 0 id 1 (31,20) hp 34/34" in out


def test_save_load_dialog(tmp_path):
    """DIALOG 143: 시스템 ▶ 저장하기 → 빈 슬롯에 저장 (find + "저장했습니다"), 덮어쓰기는 확인 창, 불러오기로 되돌림."""
    import os
    import shutil
    import subprocess

    save = next((p for p in (REPO / "private" / "ft1" / "Save").iterdir() if p.name.lower() == "save30.dat"), None)
    if save is None:
        pytest.skip("세이브 없음")
    sv = tmp_path / "sv"
    sv.mkdir()
    shutil.copy(save, sv / "save02.dat")
    env = dict(os.environ, FT_SAVE_DIR=str(sv))
    base = [str(compare_battle.FTTOOL), "render-battle", str(REPO / "private" / "ft1"), str(REPO / "work" / "fonts" / "ft1"), str(save)]

    def run(*acts):
        r = subprocess.run(base + [str(tmp_path / "o.bmp"), *acts], capture_output=True, check=True, env=env)
        return r.stdout.decode("utf-8", "replace")

    # 빈 칸 오른쪽 클릭 → 메뉴 6 시스템 ▶ → 1 저장하기
    assert "dialog 143" in run("R:25,25", "m:6", "m:1")
    out = run("R:25,25", "m:6", "m:1", "l:2", "b:1")  # 데이터가 있는 슬롯 3: 덮어쓰기 확인 창
    assert "dialog 143" in out and "save 2" not in out
    out = run("R:25,25", "m:6", "m:1", "l:4", "b:1")  # 빈 슬롯 5
    assert "save 4" in out and (sv / "save04.dat").exists()
    # 늑대를 친 뒤 불러오기 (두 번 누름) → 저장한 상태
    out = run("C:31,20", "C:28,19", "C:27,19", "R:25,25", "m:6", "m:0", "L:2")
    assert "slot 14 id 10 (27,19) hp 25/25" in out
    assert "slot 0 id 1 (31,20) hp 34/34 st 0 exp 0 lv 1 moved 0" in out


def test_settings_dialog(tmp_path):
    """DIALOG 109 환경 설정: 적군 전투 애니메이션 않음 → 적 턴에 공격 애니메이션 없음, 클릭 변경 → 오른쪽 클릭이 선택."""
    import subprocess

    save = next((p for p in (REPO / "private" / "ft1" / "Save").iterdir() if p.name.lower() == "save30.dat"), None)
    if save is None:
        pytest.skip("세이브 없음")
    base = [str(compare_battle.FTTOOL), "render-battle", str(REPO / "private" / "ft1"), str(REPO / "work" / "fonts" / "ft1"), str(save),
            str(tmp_path / "o.bmp")]

    def run(*acts):
        return subprocess.run(base + list(acts), capture_output=True, check=True).stdout.decode("utf-8", "replace")

    assert "dialog 109" in run("R:25,25", "m:6", "m:3")  # 시스템 ▶ 환경 설정
    assert "anim 2" in run("R:25,25", "m:2", "p:2000", "b:6")
    assert "anim" not in run("R:25,25", "m:6", "m:3", "b:1013", "b:1", "R:25,25", "m:2", "p:2000", "b:6")
    assert "stage 1" in run("R:25,25", "m:6", "m:3", "b:1009", "b:1", "R:31,20")  # 오른쪽 클릭 = 유닛 선택
    assert "stage 1" not in run("R:25,25", "m:6", "m:3", "b:1009", "b:2", "R:31,20")  # 취소면 그대로


def test_enemy_info_dialog(tmp_path):
    """적 왼쪽 클릭(단계 0) = DIALOG 144 (일반 유닛) / 145 (이름 있는 유닛, 얼굴 그림), 닫다(1064)로 닫힘."""
    import struct
    import subprocess

    save = next((p for p in (REPO / "private" / "ft1" / "Save").iterdir() if p.name.lower() == "save30.dat"), None)
    if save is None:
        pytest.skip("세이브 없음")
    d = bytearray(save.read_bytes())
    struct.pack_into("<h", d, 0x194 + 14 * 124, 12)  # 늑대(칸 14)를 이름 있는 유닛 번호 12로
    named = tmp_path / "named.dat"
    named.write_bytes(d)

    def run(sv, *acts):
        args = [str(compare_battle.FTTOOL), "render-battle", str(REPO / "private" / "ft1"), str(REPO / "work" / "fonts" / "ft1"), str(sv),
                str(tmp_path / "o.bmp"), *acts]
        return subprocess.run(args, capture_output=True, check=True).stdout.decode("utf-8", "replace")

    assert "dialog 144" in run(save, "C:27,19")
    assert "dialog 145" in run(named, "C:27,19")
    out = run(save, "C:27,19", "b:1064", "C:31,20")
    assert "dialog" not in out and "stage 1" in out


def test_unit_list_dialog(tmp_path):
    """DIALOG 107 유니트 일람: 메뉴 0번, 탭 4쪽(능력·장비·특기·도구), 두 번 누름 = 이동(닫힘), 닫다 뒤 맵 입력."""
    import subprocess

    save = next((p for p in (REPO / "private" / "ft1" / "Save").iterdir() if p.name.lower() == "save30.dat"), None)
    if save is None:
        pytest.skip("세이브 없음")
    base = [str(compare_battle.FTTOOL), "render-battle", str(REPO / "private" / "ft1"), str(REPO / "work" / "fonts" / "ft1"), str(save),
            str(tmp_path / "o.bmp")]

    def run(*acts):
        return subprocess.run(base + list(acts), capture_output=True, check=True).stdout.decode("utf-8", "replace")

    assert "dialog 107" in run("R:25,25", "m:0")
    for t in range(4):
        assert "dialog 107" in run("R:25,25", "m:0", "l:1", f"t:{t}")
    assert "dialog" not in run("R:25,25", "m:0", "L:2")
    out = run("R:25,25", "m:0", "b:1005", "C:31,20")
    assert "dialog" not in out and "stage 1" in out


def test_unit_list_equipment_actions(tmp_path):
    """유니트 일람 3-B: 무기 두 번 누름 → 벗다/팔다/건네주다 메뉴, 상점에 팔다 = 가격/2, 도구 쪽 팔다(DIALOG 153) = 가격 × 개수."""
    import subprocess

    save = next((p for p in (REPO / "private" / "ft1" / "Save").iterdir() if p.name.lower() == "save30.dat"), None)
    if save is None:
        pytest.skip("세이브 없음")
    base = [str(compare_battle.FTTOOL), "render-battle", str(REPO / "private" / "ft1"), str(REPO / "work" / "fonts" / "ft1"), str(save),
            str(tmp_path / "o.bmp")]

    def run(*acts):
        return subprocess.run(base + list(acts), capture_output=True, check=True).stdout.decode("utf-8", "replace")

    unit_list = ("R:25,25", "m:0", "t:1")
    out = run(*unit_list, "S:1035,0")  # 무기 칸 두 번
    assert "menu 0 40015" in out and "menu 1 40017" in out and "menu 2 2 " in out
    # 벗은 뒤 소지품 칸을 두 번 누르면 장비하다
    assert "menu 0 40016" in run(*unit_list, "S:1035,0", "m:0", "S:1032,0")
    assert "money 230" in run(*unit_list, "S:1035,0", "m:1", "m:0")  # 쇼트소드 60 / 2
    out = run("R:25,25", "m:0", "t:3", "s:1023,0", "b:1089", "v:2")
    assert "dialog 153" in out and "money 200" in out
    assert "money 290" in run("R:25,25", "m:0", "t:3", "s:1023,0", "b:1089", "v:2", "b:1")  # 약초 30 × 3
    # 게임패드: 유니트 목록 → 오른쪽(소지품) → 위로 장비 칸들 → 탭. 한 줄 장비 칸은 A = 두 번 누름
    to_weapon = ("g:r",) + ("g:u",) * 8
    assert "focus 1035" in run(*unit_list, *to_weapon)
    assert "focus 1022" in run(*unit_list, *to_weapon, "g:u") and "focus 1035" in run(*unit_list, *to_weapon, "g:u", "g:d")
    assert "focus 1002" in run(*unit_list, *to_weapon, "g:l")  # 왼쪽 = 유니트 목록 (탭 머리가 아니라)
    assert "menu 0 40015" in run(*unit_list, *to_weapon, "g:a")  # 벗다 메뉴
    off = (*unit_list, *to_weapon, "g:a", "g:d", "g:a")  # 벗다 → 소지품으로
    assert "menu 0 40016" in run(*off, *["g:d"] * 5, "g:a")  # 소지품 첫 줄 A → 장비하다 메뉴


def test_satellite_view(tmp_path):
    """4단계 전체 지도 (메뉴 1번, 게임 모드 6): 지도 밖 클릭은 무시, 안쪽 클릭 = 그 자리로 이동 후 닫기, 오른쪽 = 닫기."""
    import subprocess

    save = next((p for p in (REPO / "private" / "ft1" / "Save").iterdir() if p.name.lower() == "save30.dat"), None)
    if save is None:
        pytest.skip("세이브 없음")
    base = [str(compare_battle.FTTOOL), "render-battle", str(REPO / "private" / "ft1"), str(REPO / "work" / "fonts" / "ft1"), str(save),
            str(tmp_path / "o.bmp")]

    def run(*acts):
        return subprocess.run(base + list(acts), capture_output=True, check=True).stdout.decode("utf-8", "replace")

    assert "satellite" in run("R:25,25", "m:1")
    assert "satellite" in run("R:25,25", "m:1", "c:300,20")  # 위쪽 검은 띠 (지도 밖)
    assert "satellite" not in run("R:25,25", "m:1", "c:150,150")
    out = run("R:25,25", "m:1", "r:300,300", "C:31,20")
    assert "satellite" not in out and "stage 1" in out


def test_stage_clear_sprites(tmp_path):
    """스테이지 1 클리어: 마지막 적 처치 → 경험치 창 → complete 이벤트. 불러오기의 Restart(op 30 to_map)와
    이벤트 끝에서 종족 시트를 풀어, 이벤트용 시트로 필드 자세를 찾는 '애니메이션 없음'이 나오지 않는다."""
    import os
    import struct
    import subprocess

    save = next((p for p in (REPO / "private" / "ft1" / "Save").iterdir() if p.name.lower() == "save30.dat"), None)
    if save is None:
        pytest.skip("세이브 없음")
    d = bytearray(save.read_bytes())
    for i in range(10, 50):  # 늑대(칸 14, HP 1)만 남긴다
        o = 0x194 + i * 124
        if i == 14:
            struct.pack_into("<h", d, o + 19 * 2, 1)
        else:
            struct.pack_into("<h", d, o, 0)
    last = tmp_path / "last.dat"
    last.write_bytes(d)
    args = [str(compare_battle.FTTOOL), "render-battle", str(REPO / "private" / "ft1"), str(REPO / "work" / "fonts" / "ft1"), str(last),
            str(tmp_path / "o.bmp"), "C:31,20", "C:28,19", "C:27,19", "w:20000"]
    out = subprocess.run(args, capture_output=True, check=True, env=dict(os.environ, FT_LOG="1")).stdout.decode(
        "utf-8", "replace")
    assert "log op 30" not in out
    assert "애니메이션 없음" not in out


def test_gamepad_input(tmp_path):
    """게임패드 (엔진 추가): 칸 커서·A 선택·B 메뉴·메뉴/대화상자 방향 조작·START 턴 종료 확인 창·Y 정보·X 전체 지도."""
    import subprocess

    save = next((p for p in (REPO / "private" / "ft1" / "Save").iterdir() if p.name.lower() == "save30.dat"), None)
    if save is None:
        pytest.skip("세이브 없음")
    base = [str(compare_battle.FTTOOL), "render-battle", str(REPO / "private" / "ft1"), str(REPO / "work" / "fonts" / "ft1"), str(save),
            str(tmp_path / "o.bmp")]

    def run(*acts):
        return subprocess.run(base + list(acts), capture_output=True, check=True).stdout.decode("utf-8", "replace")

    out = run("g:a", "g:l", "g:l", "g:l", "g:a")  # 레온 선택 → 왼쪽(−x) 세 칸 → 이동 → 방향 지정
    assert "pad 28,20" in out and "stage 2" in out
    # 방향 지정을 A로 확정해도 패드로 고른 방향이 남는다 (위 n=3, 오른쪽 e=1, 아래 s=0, 왼쪽 w=2)
    for key, d in (("u", 3), ("r", 1), ("d", 0), ("l", 2)):
        out = run("g:a", "g:l", "g:l", "g:l", "g:a", f"g:{key}", "g:a")
        assert f"slot 0 id 1 (28,20) hp 34/34 st 0 exp 0 lv 1 moved 1 acted 0 dir {d}" in out
    # 빈 칸에서 B = 메뉴 103, 위로 두 번(마지막은 늘 켜진 디버그 모드, 그 앞 시스템) → 오른쪽(하위) → 아래(저장하기) → A = DIALOG 143, B = 닫기
    assert "dialog 143" in run("g:d", "g:d", "g:b", "g:u", "g:u", "g:r", "g:d", "g:a")
    assert "dialog" not in run("g:d", "g:d", "g:b", "g:u", "g:u", "g:r", "g:d", "g:a", "g:b")
    assert "turn 0" in run("g:s", "g:r", "g:a")  # START → 확인 창 오른쪽(아니오)
    assert "turn 1" in run("g:s", "g:a")  # 예 (기본)
    assert "dialog 107" in run("g:y")  # 아군 → 유니트 일람
    assert "dialog 144" in run("g:l", "g:l", "g:l", "g:l", "g:u", "g:y")  # 늑대 → 정보 창
    assert "satellite" in run("g:x") and "satellite" not in run("g:x", "g:b")


def test_title_screen(tmp_path):
    """FT1 제목 화면: title.bmp + 불러오기 대화상자 (가장 새 슬롯 선택). 처음부터 = 새 게임, 두 번 누름·A = 불러오기, 취소·B = 끝."""
    import os
    import shutil
    import subprocess

    save = next((p for p in (REPO / "private" / "ft1" / "Save").iterdir() if p.name.lower() == "save30.dat"), None)
    if save is None:
        pytest.skip("세이브 없음")
    sv = tmp_path / "sv"
    sv.mkdir()
    shutil.copy(save, sv / "save03.dat")
    env = dict(os.environ, FT_SAVE_DIR=str(sv))
    base = [str(compare_battle.FTTOOL), "render-battle", str(REPO / "private" / "ft1"), str(REPO / "work" / "fonts" / "ft1"), "title",
            str(tmp_path / "o.bmp")]

    def run(*acts):
        return subprocess.run(base + list(acts), capture_output=True, check=True, env=env).stdout.decode("utf-8")

    assert "title 1 quit 0 event 0 dialog 143" in run()
    assert "title 0 quit 0 event 1" in run("b:3")  # 처음부터
    assert "title 0 quit 0 event 1" in run("L:3")  # 슬롯 4 (save03) 불러오기 (Stage 1)
    assert "title 0 quit 0 event 1" in run("g:a")  # 처음 고른 가장 새 슬롯
    assert "quit 1" in run("b:2") and "quit 1" in run("g:b")


def test_cheat_mode(tmp_path):
    """치트(디버그) 모드: 엔진은 늘 켜져 있어 메뉴 끝에 [디버그 모드] (무적·돈·강제 클리어·턴 회복·맵 정보), 적도 유닛 메뉴.
    L+R 단축키는 없다 (눌러도 그대로)."""
    import subprocess

    save = next((p for p in (REPO / "private" / "ft1" / "Save").iterdir() if p.name.lower() == "save30.dat"), None)
    if save is None:
        pytest.skip("세이브 없음")
    base = [str(compare_battle.FTTOOL), "render-battle", str(REPO / "private" / "ft1"), str(REPO / "work" / "fonts" / "ft1"), str(save),
            str(tmp_path / "o.bmp")]

    def run(*acts):
        return subprocess.run(base + list(acts), capture_output=True, check=True).stdout.decode("utf-8", "replace")

    out = run("R:25,25", "m:7")
    assert "menu 0 40022" in out and "menu 4 40021" in out
    assert "hp 999/999 st 0 exp 9999 lv 99" in run("R:25,25", "m:7", "m:0")
    assert "money 999999" in run("R:25,25", "m:7", "m:1")
    assert "moved 0 acted 0" in run("C:31,20", "C:28,19", "C:27,19", "R:25,25", "m:7", "m:3")
    assert "menu 0 102" in run("R:27,19")  # 늑대의 행동
    assert "menu 0 40022" in run("g:C", "g:C", "R:25,25", "m:7")  # L+R을 눌러도 꺼지지 않음
    # 엔진 추가: SELECT = 턴 회복 (디버그 모드)
    attack = ("C:31,20", "C:28,19", "C:27,19", "w:3000")
    assert "(28,19) hp 34/34 st 0 exp 7 lv 1 moved 0 acted 0" in run(*attack, "g:e")
    # 엔진 추가 켜고 끔: 아군 이동 거리 2배 (지형 비용 절반) / 경험치 획득 4배
    out = run("R:25,25", "m:7")
    assert "menu 6 40091" in out and "menu 7 40092" in out
    cells = lambda o: int(next(l for l in o.splitlines() if "move cells" in l).split()[-1])
    assert cells(run("C:31,20")) == 61 and cells(run("R:25,25", "m:7", "m:6", "C:31,20")) == 136
    assert "slot 0 id 1 (22,20)" in run("R:25,25", "m:7", "m:6", "C:31,20", "C:22,20", "w:3000")
    assert "(28,19) hp 34/34 st 0 exp 28 lv 1" in run("R:25,25", "m:7", "m:7", *attack[:3])


def test_shop(tmp_path):
    """상점 (op 31, DIALOG 150): 소모품은 개수(151)로 소지품에, 장비는 사람(152)의 소지품 칸에. 나가기는 확인 창."""
    import os
    import subprocess

    save = next((p for p in (REPO / "private" / "ft1" / "Save").iterdir() if p.name.lower() == "save30.dat"), None)
    if save is None:
        pytest.skip("세이브 없음")
    env = dict(os.environ, FT_SHOP="1,3,7,10,11,12,20,21,22,40,41,42,60,61,62,100,101,102")
    base = [str(compare_battle.FTTOOL), "render-battle", str(REPO / "private" / "ft1"), str(REPO / "work" / "fonts" / "ft1"), str(save),
            str(tmp_path / "o.bmp")]

    def run(*acts):
        return subprocess.run(base + list(acts), capture_output=True, check=True, env=env).stdout.decode("utf-8")

    assert "dialog 150 ui 1 money 200" in run()
    out = run("l:0", "b:2", "v:2", "b:1")  # 약초 3개 (30 × 3)
    assert "money 110" in out and "inv 1 x9" in out
    out = run("l:3", "b:2", "l:1", "b:1")  # 쇼트소드 (60)를 랄프에게
    assert "money 140" in out and "unit 1 items 20 100 0 0 10 0 0 0" in out
    assert "ui 0" in run("b:1078", "b:6")  # 나가기 예
    assert "dialog 150 ui 1" in run("g:b", "g:a")  # 게임패드 B → 확인 창 (아니오가 기본)


def test_shop_description_padding(tmp_path):
    """상점 설명(1077, SS_SUNKEN): 테두리 안쪽 여백(왼 5, 위 4). 원래 글꼴로 넘치는 긴 설명은 작은 글꼴로 다 보인다."""
    import os
    import subprocess

    from PIL import Image

    save = next((p for p in (REPO / "private" / "ft1" / "Save").iterdir() if p.name.lower() == "save30.dat"), None)
    if save is None:
        pytest.skip("세이브 없음")
    for item in (17, 8):  # 플레임 소드 (원본 글꼴 7줄) / 브랜디 (5줄)
        out = tmp_path / f"d{item}.bmp"
        subprocess.run([str(compare_battle.FTTOOL), "render-battle", str(REPO / "private" / "ft1"), str(REPO / "work" / "fonts" / "ft1"),
                        str(save), str(out)], capture_output=True, check=True, env=dict(os.environ, FT_SHOP=str(item)))
        im = Image.open(out).convert("RGB")
        black = lambda x0, y0, x1, y1: sum(1 for y in range(y0, y1) for x in range(x0, x1)
                                           if im.getpixel((x, y)) == (0, 0, 0))
        assert im.getpixel((113, 351)) == (0, 0, 0)  # 테두리 안쪽 선 (상자 112,350)
        assert black(114, 352, 117, 440) == 0 and black(114, 352, 396, 354) == 0  # 왼쪽·위 여백
        assert black(396, 352, 397, 440) == 0  # 오른쪽 테두리에도 안 닿음
        assert black(117, 354, 396, 442) > 300
        if item == 17:
            assert black(120, 424, 300, 442) > 0  # 마지막 줄 (공격력+42…)이 박스 안에  # 마지막 줄 (공격력+42…)이 박스 안에


def test_shop_items_persist(tmp_path):
    """이벤트 상점에서 산 장비가 다음 스테이지에도 남는다 (상점이 장면 유닛 기록과 맞춤)."""
    import subprocess

    out = subprocess.run([str(compare_battle.FTTOOL), "playthrough", str(REPO / "private" / "ft1"), str(REPO / "work" / "fonts" / "ft1"),
                          "1", "3"], capture_output=True, check=True, timeout=600,
                         env=dict(__import__("os").environ, FT_SHOPBUY="1")).stdout.decode("utf-8", "replace")
    lines = out.splitlines()
    i = next(k for k, l in enumerate(lines) if "bought:" in l)
    nxt = next(l for l in lines[i + 1:] if l.strip().startswith("next: eq"))
    ralf = nxt.split("eq ", 1)[1].split("|")[1].split(",")
    assert ralf[4] == "10"  # 랄프 소지품 첫 칸 = 쇼트소드


def test_visual_scenes(tmp_path):
    """FT1 op 34 비주얼 장면: 원본 시간표대로 진행·종료하고, 그림이 화면에 나온다."""
    import subprocess

    from PIL import Image

    def run(index, times):
        out = subprocess.run([str(compare_battle.FTTOOL), "render-visual", str(REPO / "private" / "ft1"), str(REPO / "work" / "fonts" / "ft1"),
                              str(index), str(tmp_path / f"v{index}"), ",".join(map(str, times))],
                             capture_output=True, check=True).stdout.decode("utf-8")
        return out

    # 지도 위 비행: 장면 시계 9000ms에 페이드가 끝나면 끝 (FUN_00438c0e)
    out = run(1, [3000])
    assert "t 6000 type 1 sub 0 step 3" in out and "end 9040" in out
    assert len(Image.open(tmp_path / "v1_3000.bmp").getcolors(1 << 20)) > 100
    # 회상 (장면 6): 8초 이동
    assert "end 8048" in run(10, [4000])
    assert len(Image.open(tmp_path / "v10_4000.bmp").getcolors(1 << 20)) > 100
    # 장면 3 부분 2: 끝 화면은 0x4D 한 색
    out = run(7, [1500])
    assert "end 1392" in out
    assert len(Image.open(tmp_path / "v7_1500.bmp").getcolors(16)) == 1
    # 스태프 롤 (장면 7): 120초 흘린 뒤 2초
    out = run(11, [60000])
    assert "end 122048" in out
    assert len(Image.open(tmp_path / "v11_60000.bmp").getcolors(1 << 20)) > 2


def test_special_end_ops(tmp_path):
    """FT1 특수 2E(소지금)·33(글 상자, 클릭까지 멈춤)·37(종료 글 상자 → 검게 → 제목 화면)."""
    import subprocess

    def run(event, label, clicks):
        return subprocess.run([str(compare_battle.FTTOOL), "render-event", str(REPO / "private" / "ft1"), str(REPO / "work" / "fonts" / "ft1"),
                               str(event), label, str(clicks), str(tmp_path / "o.bmp")],
                              capture_output=True, check=True).stdout.decode("utf-8", errors="replace")

    out = run(19, "begin", 57)  # 촌장: 20000 GOLD
    assert "money 20000" in out
    assert "banner 20" in out and "GOLD" in out
    out = run(50, "complete", 17)  # 스태프 롤 뒤 특수 37
    assert "banner " in out and "title" not in out
    out = run(50, "complete", 999)
    assert "title" in out and "state 0" in out


def test_game_over(tmp_path):
    """게임 오버: 이벤트 99 GAMEOVER (맵 놓음 → gameover 그림 → 클릭 → 특수 1E 이벤트 번호 0) 뒤 제목 화면 불러오기 대화상자."""
    import subprocess

    save = next((p for p in (REPO / "private" / "ft1" / "Save").iterdir() if p.name.lower() == "save30.dat"), None)
    if save is None:
        pytest.skip("세이브 없음")
    base = [str(compare_battle.FTTOOL), "render-battle", str(REPO / "private" / "ft1"), str(REPO / "work" / "fonts" / "ft1"), str(save),
            str(tmp_path / "o.bmp")]

    def run(*acts):
        return subprocess.run(base + list(acts), capture_output=True, check=True).stdout.decode("cp949", "replace")

    out = run("G")
    assert "battle 0 event 0" in out and "title dialog 143" in out
    from PIL import Image
    run("p:3500", "G")  # 클릭 대기 중: 그림을 닫아도 gameover 그림이 남는다
    assert len(Image.open(tmp_path / "o.bmp").getcolors(1 << 20)) > 100
    assert "battle 1 event 1" in run("G", "b:3", "w:500")  # 처음부터


def test_clear_bonus(tmp_path):
    """클리어 보너스: CompleteFlag가 있으면 제목 화면 L+R(원본 시작 때 Shift) → DIALOG 124 스테이지 선택 → 소지금 20000으로
    그 스테이지 begin. 전투 메뉴 끝에 BGM 선택(0x6B → DIALOG 160)."""
    import os
    import subprocess

    def run(env, save, *acts):
        e = dict(os.environ)
        e.update(env)
        return subprocess.run([str(compare_battle.FTTOOL), "render-battle", str(REPO / "private" / "ft1"), str(REPO / "work" / "fonts" / "ft1"),
                               save, str(tmp_path / "o.bmp")] + list(acts), capture_output=True, check=True,
                              env=e).stdout.decode("utf-8", errors="replace")

    on = {"FT_COMPLETE": "1"}
    assert "dialog 143" in run({}, "title", "g:C")  # 플래그 없음: 그대로
    assert "dialog 124" in run(on, "title", "g:C")
    assert "title 0 quit 0 event 25 dialog 0 ui 0 money 20000" in run(on, "title", "g:C", "l:24", "b:1")
    assert "title 0 quit 0 event 1 dialog 0 ui 0 money 20000" in run(on, "title", "g:C", "b:1")  # 처음 값 1
    assert "dialog 143" in run(on, "title", "g:C", "b:2")  # 취소 → 불러오기
    save = next((p for p in (REPO / "private" / "ft1" / "Save").iterdir() if p.name.lower() == "save30.dat"), None)
    if save is None:
        pytest.skip("세이브 없음")
    assert "BGM" not in run({}, str(save), "r:320,240")
    out = run(on, str(save), "r:320,240")
    assert "menu 8 107 BGM" in out
    assert "dialog 160" in run(on, str(save), "r:320,240", "m:8", "l:3")


def test_voice_patch_channel(tmp_path):
    # 음성 패치는 대사 음성을 op 10 효과음(하위 폴더 이름 'stage02\\guild\\21', 4.3초)으로 튼다. 원본은 효과음 버퍼가
    # 하나라 음성이 반복 효과음을 끊고, 멈추는 명령이 없어 창이 닫혀도 끝까지 나온다 (패치 안내 "알려진 문제" 2).
    # 엔진 보정: 음성은 따로 된 채널, 대화창이 모두 닫히면(얼굴 0 두 번) 멈춤
    save = REPO / "private" / "ft2" / "Save" / "save08.dat"
    if not (REPO / "private" / "ft2-voice-patch").exists() or not save.exists():
        pytest.skip("FT2 음성 패치·세이브 없음")
    env = dict(os.environ, FT_CLICK_MS="500", FT_SAVE=str(save), FT_PATCH=str(REPO / "private" / "ft2-voice-patch"), FT_SFXLOG="1")

    def run(label, secs, click="500", ev="2"):
        r = subprocess.run([str(compare_battle.FTTOOL), "event-audio", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"), ev,
                            label, str(secs), str(tmp_path / "a.wav")], capture_output=True,
                           env=dict(env, FT_CLICK_MS=click), timeout=300)
        return [l.split() for l in r.stdout.decode("cp949", "replace").splitlines() if l.startswith(("sfx ", "voice "))]

    # 길드: 음성 20 → 21, 창이 닫히는 0x36D~0x370 뒤에 음성이 멈춤 (전에는 6.4초까지)
    v = [l for l in run("hurry!", 8) if l[0] == "voice"]
    assert v[0][:2] == ["voice", "on"] and v[0][4] == "815", v
    assert v[1][1] == "off" and 0x370 <= int(v[1][4]) < 0x3A0 and int(v[1][2]) < 4000, v
    # 2일차 교회: '*church'(반복 효과음, 배경 소리)가 대사 음성에 끊기지 않고 마지막 sound ''(0x3C35)까지
    sfx = [l for l in run("church", 45, "1500") if l[0] == "sfx"]
    assert sfx[0][1] == "on" and sfx[1][1] == "off" and int(sfx[1][2]) > 30000, sfx
    # 3장 훔쳐보기 쪽 전투 (2차 19번, 3차 2번): 패치 음성이 한 줄씩 밀려 있다 (패치 안내 "알려진 문제 1"). 음성 인식으로
    # 확인: Amarry 01 = 사라 음성(2.3초), Aangry 10 = 카린 음성, Aangry 11 = 알 음성, Aangry 03~09 = Amarry 복사본.
    # 맞는 파일로 바꾸고 없으면 글만.
    # beat04(사라, Aangry 06 → Amarry 01): 2.3초 음성 (전에는 1.35초 다른 음성)
    v = [l for l in run("beat04", 6, click="4000", ev="3") if l[0] == "voice"]
    assert v[0][1] == "on" and v[1][1] == "off" and 2200 < int(v[1][2]) - int(v[0][2]) < 2400, v
    # beat18(카린 대사, Aangry 11 = 알 음성): 음성 없음
    assert not [l for l in run("beat18", 6, ev="3") if l[0] == "voice"]
    # beat19(유닛 18·19가 있는 전투에서만 끝까지 돈다: 검증은 docs/FT2_PLAYTEST_ISSUES.md 23번)



def test_ft2_flashback_voices(tmp_path):
    # 3차 플레이 테스트 17번: 음성 패치 EVENT07 roof_fall 카린 회상 장면은 stage07\\outdoor 41~49(+48.1)이 패치 폴더에
    # 있지만 스크립트가 40 다음 바로 50을 튼다. 엔진이 음성 인식으로 맞춘 대사(글 명령 뒤 pc)에 붙인다
    src = REPO / "private" / "ft2" / "Save" / "save08.dat"
    if not (REPO / "private" / "ft2-voice-patch").exists() or not src.exists():
        pytest.skip("FT2 음성 패치·세이브 없음")
    data = bytearray(src.read_bytes())
    al = 0x1D4 + 124
    for slot, uid, race in ((2, 3, 2), (3, 4, 3), (4, 5, 4)):
        o = 0x1D4 + 124 * slot
        data[o:o + 124] = data[al:al + 124]
        struct.pack_into("<hh", data, o, uid, race)
    save = tmp_path / "q7.dat"
    save.write_bytes(bytes(data))
    r = subprocess.run([str(compare_battle.FTTOOL), "event-audio", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"), "7",
                        "roof_fall", "122", str(tmp_path / "a.wav")], capture_output=True, timeout=600,
                       env=dict(os.environ, FT_CLICK_MS="300", FT_SAVE=str(save), FT_MAP="53",
                                FT_PATCH=str(REPO / "private" / "ft2-voice-patch"), FT_SFXLOG="1"))
    on = [int(l.split()[4]) for l in r.stdout.decode("cp949", "replace").splitlines() if l.startswith("voice on")]
    # 40(0x1D06 뒤) 다음: 41(42는 41에 이어서), 43, 44, 45, 46, 47(48이 이어서), 48.1, 49. 전에는 50(0x206C)까지 없었다
    flash = [pc for pc in on if 0x1D40 < pc < 0x2030]
    assert len(flash) == 8 and flash[0] < 0x1DBB and flash[-1] >= 0x2015, on


def test_ft2_bgm_once(tmp_path):
    # 3차 플레이 테스트 5번: FT2 FUN_00404100은 CD 트랙 BGM 0·3·0x15·0x18을 반복 표시 0으로 보내 한 번만 재생한다
    # (MM_MCINOTIFY에서 반복 표시가 있어야 다시 틂). EVENT01 gohome의 T.T.가 사라지는 장면 bgm 3(Track05, 46초)이
    # 전에는 다음 bgm 1까지 계속 반복됐다
    save = REPO / "private" / "ft2" / "Save" / "save00.dat"
    if not save.exists():
        pytest.skip("FT2 세이브 없음")
    r = subprocess.run([str(compare_battle.FTTOOL), "event-audio", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"), "1",
                        "gohome", "112", str(tmp_path / "a.wav")], capture_output=True, check=True, timeout=600,
                       env=dict(os.environ, FT_SAVE=str(save), FT_CLICK_MS="1500", FT_SFXLOG="1"))
    bgm = [l.split() for l in r.stdout.decode("cp949", "replace").splitlines() if l.startswith("bgm ")]
    assert [b[1] for b in bgm] == ["on", "off", "on"], bgm
    assert int(bgm[1][4]) < 0xB9C <= int(bgm[2][4]), bgm  # 끝난 뒤 다음 bgm 1(0xB9C)에서 다시


def test_ft2_town_highlight_and_overwrite_pad(tmp_path):
    # 3차 플레이 테스트 7번: "갈 수 있는 장소 표시"가 켜져 있으면 마을에 들어오자마자 이름이 뜬다 (전에는 마우스
    # 움직임·방향키를 기다림). 9번: 마을에서 저장 덮어쓰기 확인 창을 게임패드로 (기본 단추는 원본대로 아니오)
    src = REPO / "private" / "ft2" / "Save" / "save08.dat"
    if not src.exists():
        pytest.skip("FT2 세이브 없음")
    data = bytearray(src.read_bytes())
    struct.pack_into("<h", data, 0x26, -1)  # 턴 −1: 마을에서 다시 시작
    struct.pack_into("<i", data, 0x1D4 + 124 * 50 + 4, 1)  # 끝 블록 +4: 갈 수 있는 장소 표시
    save = tmp_path / "town.dat"
    save.write_bytes(bytes(data))

    def run(*acts):
        return subprocess.run([str(compare_battle.FTTOOL), "render-town", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"),
                               str(save), str(tmp_path / "o.bmp")] + list(acts), capture_output=True, check=True,
                              timeout=300).stdout.decode("cp949", "replace")

    lines = run().splitlines()
    menu = next(l for l in lines if l.startswith("menu ")).split()[1:]
    hover = next(l for l in lines if l.startswith("hover")).split()[1:]
    assert hover == menu and "1" in hover, (menu, hover)
    m = ["g:s", "g:u", "g:r", "g:d", "g:a"]  # 메뉴 → 시스템 → 저장하기
    first = m + ["g:a", "w:5000"]            # 칸 1에 저장
    again = m + ["g:u", "g:a"]               # 다시 칸 1 → 덮어쓰기 확인
    assert run(*first, *again, "g:a").count("save slot 0") == 1  # A = 아니오
    assert run(*first, *again, "g:r", "g:a").count("save slot 0") == 2  # 오른쪽 → 예
    # 11번: 마을 저장은 "어트랙터" (턴 −1), 전투 1턴 저장은 Turn1. 전에는 summarize_save의 턴 + 1에 목록이 또 1을
    # 더해 마을이 Turn1, 전투 1턴이 Turn2로 보였다
    out = run(*first, *m)
    row = next(l for l in out.splitlines() if l.startswith("row  1:"))
    assert "어트랙터" in row, row
    b1 = tmp_path / "b1"
    b1.mkdir()
    env0 = dict(os.environ, FT_DUMP_STAGE="1", FT_DUMP_FILE=str(tmp_path / "b1.dat"), FT_TOWNPICK="outfield")
    subprocess.run([str(compare_battle.FTTOOL), "playthrough", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"), "1", "1"],
                   capture_output=True, env=env0, timeout=900)
    out = subprocess.run([str(compare_battle.FTTOOL), "render-battle", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"),
                          str(tmp_path / "b1.dat"), str(tmp_path / "o.bmp"), "w:3000", "X:40029", "g:a", "w:3000",
                          "X:40029"], capture_output=True, check=True, timeout=600,
                         env=dict(os.environ, FT_SAVE_DIR=str(b1))).stdout.decode("cp949", "replace")
    row = next(l for l in out.splitlines() if l.startswith("row  1:"))
    assert "Turn1 " in row, row

def test_ft2_pad_unit_list_menu_and_town_pick(tmp_path):
    # 2차 플레이 테스트 13번: 상점에서 연 유니트 일람의 장비 팝업 메뉴가 떠 있을 때 게임패드 방향은 메뉴로 간다
    # (전에는 대화상자로 가서 무기 → 방어구 → 장비1로 포커스가 넘어갔다). 무기 칸 A → 아래(벗는다) → A = 소지품으로
    pil = pytest.importorskip("PIL.Image")
    if not (REPO / "private" / "ft2" / "DATA").exists():
        pytest.skip("FT2 자료 없음")
    save = tmp_path / "b1.dat"
    env0 = dict(os.environ, FT_DUMP_STAGE="1", FT_DUMP_FILE=str(save), FT_TOWNPICK="outfield")
    subprocess.run([str(compare_battle.FTTOOL), "playthrough", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"), "1", "1"],
                   capture_output=True, env=env0, timeout=900)
    assert save.exists()
    env = dict(os.environ, FT_UNITS="1", FT_SHOP="1,2")
    out = subprocess.run([str(compare_battle.FTTOOL), "render-battle", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"),
                          str(save), str(tmp_path / "u.bmp"), "b:1079", "g:R", "g:r", "g:u", "g:u", "g:u", "g:a", "g:d",
                          "g:a"], capture_output=True, env=env, timeout=600).stdout.decode("cp949", "replace")
    assert "unit 0 items 0 112 0 0 30 0 0 0" in out, out[-1500:]
    # 14번: 마을에서 게임패드로 고른 장소는 이름에 패드 테두리 ("모두 강조"여도 구별). 마우스를 움직이면 없음
    town = REPO / "private" / "ft2" / "Save" / "save08.dat"  # 2일차 마을, 모두 강조 켜짐
    if not town.exists():
        pytest.skip("FT2 세이브 없음")

    def blue(*acts):
        bmp = tmp_path / "t.bmp"
        subprocess.run([str(compare_battle.FTTOOL), "render-town", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"), str(town),
                        str(bmp)] + list(acts), capture_output=True, check=True, timeout=600)
        im = pil.open(bmp).convert("RGB")
        return sum(1 for x in range(460, 525) for y in range(160, 212) if im.getpixel((x, y)) == (0, 0, 255))

    assert blue("g:r") > 100  # 여관 (이름 468,168 ~ 514,204)
    assert blue("g:r", "m:100,100") == 0


def test_ft2_unit_list_money_and_full_map(tmp_path):
    # 2차 플레이 테스트 15번: FT2 도구 쪽 소지금 값(1085, 쪽 x 112~137 DLU)이 탭(폭 129 DLU) 밖으로 나가 잘렸다.
    # 라벨·값을 왼쪽으로 옮기고 오른쪽 정렬해 999999 여섯 자리가 탭 안에 다 보인다
    pil = pytest.importorskip("PIL.Image")
    if not (REPO / "private" / "ft2" / "DATA").exists():
        pytest.skip("FT2 자료 없음")
    save = tmp_path / "s2.dat"
    env0 = dict(os.environ, FT_DUMP_STAGE="2", FT_DUMP_FILE=str(save))
    subprocess.run([str(compare_battle.FTTOOL), "playthrough", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"), "1", "2"],
                   capture_output=True, env=env0, timeout=900)
    assert save.exists()

    def render(name, *acts):
        bmp = tmp_path / name
        subprocess.run([str(compare_battle.FTTOOL), "render-battle", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"),
                        str(save), str(bmp)] + list(acts), capture_output=True, check=True, timeout=600)
        return pil.open(bmp).convert("RGB")

    im = render("m.bmp", "X:40031", "R:25,25", "m:0", "t:3")  # 부자 → 유니트 일람 → 도구
    cols = [x for x in range(520, 584) if any(im.getpixel((x, y)) == (0, 0, 0) for y in range(310, 332))]
    runs = sum(1 for i, x in enumerate(cols) if i == 0 or x != cols[i - 1] + 1)
    assert runs == 6 and cols[-1] < 580, cols
    # 16번: FT2 전체 지도 (FUN_00401070)는 배경 BMP의 같은 맵 좌표 영역을 축소해 깔고 맵 조각을 겹친다.
    # 스테이지 2 창고는 배경이 바닥·벽이라 FT1처럼 배경을 축소 없이 두면 바닥이 빠지고 깨져 보였다
    im = render("v.bmp", "g:x")
    floor = sum(1 for x in range(0, 640, 4) for y in range(40, 440, 4)
                if (lambda c: c[0] - c[2] > 100 and c[1] < 150)(im.getpixel((x, y))))
    assert floor > 3500, floor  # 고치기 전 1515, 뒤 4406
    # 17번: 커서 위 유닛 미니 정보창 (FT2 FUN_00419c..): HP·MP 막대가 같은 x에서 시작, 최대 폭 0x82
    im = render("h.bmp", "g:R")  # 다음 아군으로 커서 (마우스가 왼쪽 반이라 창은 오른쪽 0x15C)

    def bar(y):
        xs = [x for x in range(360, 640) if (lambda c: c[0] < 120 and (c[1] > 150 or c[2] > 200))(im.getpixel((x, y)))]
        return xs[0], xs[-1]

    hp, mp = bar(0x1A4 + 6), bar(0x1B8 + 6)
    assert hp[0] == mp[0] and hp[1] - hp[0] + 1 == 0x82, (hp, mp)


def test_ft2_game_over_and_map26(tmp_path):
    # 2차 플레이 테스트 18번: FT2 게임 오버는 이벤트 0번 파일의 gameover (FUN_00413fe0 단계 10 → FUN_0043cfb0(0,
    # "GAMEOVER")): GAME OVER 그림(over1) → 클릭 → title 그림 → 특수 14 → 제목 화면 불러오기. 전에는 FT1처럼
    # 이벤트 99(마지막 대사 뒤 특수 13 게임 종료 메시지)
    pil = pytest.importorskip("PIL.Image")
    if not (REPO / "private" / "ft2" / "DATA").exists():
        pytest.skip("FT2 자료 없음")
    save = tmp_path / "b1.dat"
    env0 = dict(os.environ, FT_DUMP_STAGE="1", FT_DUMP_FILE=str(save), FT_TOWNPICK="outfield")
    subprocess.run([str(compare_battle.FTTOOL), "playthrough", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"), "1", "1"],
                   capture_output=True, env=env0, timeout=900)
    assert save.exists()

    def run(*acts):
        return subprocess.run([str(compare_battle.FTTOOL), "render-battle", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"),
                               str(save), str(tmp_path / "o.bmp")] + list(acts), capture_output=True, check=True,
                              timeout=600).stdout.decode("cp949", "replace")

    out = run("G")
    assert "battle 0 event 0" in out and "title dialog 143" in out
    # 3차 플레이 테스트 3번: 게임패드 L/R은 FT2 상태 9(숨김) 아군을 건너뛴다. 3장 훔쳐보기 뒤 전투는 카린·아리스
    # 아군 칸이 상태 9·(0, 0)이라 전에는 알 혼자인데 R이 (0, 0)으로 갔다. 카린(칸 1)을 그렇게 만든 세이브로 확인
    data = bytearray(save.read_bytes())
    o = 0x1D4 + 124 * 1
    struct.pack_into("<h", data, o + 16, 9)
    struct.pack_into("<ii", data, o + 8, 0, 0)
    hidden = tmp_path / "hidden.dat"
    hidden.write_bytes(bytes(data))
    out = subprocess.run([str(compare_battle.FTTOOL), "render-battle", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"),
                          str(hidden), str(tmp_path / "o.bmp"), "g:R", "g:R"], capture_output=True, check=True,
                         timeout=600).stdout.decode("cp949", "replace")
    assert "pad 36,19" in out, out
    # 3차 플레이 테스트 8번: 처음 커서도 같은 아군 조건. 첫 아군(알, 칸 0)이 숨으면 방향키 첫 입력이 (0, 0)이 아니라
    # 카린(35, 18)에서 시작해 아래로 한 칸 (전에는 맵 밖 (0, 0)에 커서가 생겨 방향키가 안 먹었다)
    data = bytearray(save.read_bytes())
    struct.pack_into("<h", data, 0x1D4 + 16, 9)
    struct.pack_into("<ii", data, 0x1D4 + 8, 0, 0)
    hidden.write_bytes(bytes(data))
    out = subprocess.run([str(compare_battle.FTTOOL), "render-battle", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"),
                          str(hidden), str(tmp_path / "o.bmp"), "g:d"], capture_output=True, check=True,
                         timeout=600).stdout.decode("cp949", "replace")
    assert "pad 35,19" in out, out
    # 3차 플레이 테스트 1번: 실제 전멸(아군 기절 → 단계 8 판정 "#final")도 같은 경로. 전에는 여기만 이벤트 99였다
    out = run("K")
    assert "battle 0 event 0" in out and "title dialog 143" in out
    run("p:6000", "G")  # over1: 위쪽 파란 GAME OVER 글자
    im = pil.open(tmp_path / "o.bmp").convert("RGB")
    c = im.getpixel((450, 75))
    assert len(im.getcolors(1 << 20)) > 150 and c[2] > c[0] + 60, c
    # 20번: 맵 26(3장 사라 전투)의 타일셋 st26e는 왼쪽 위가 풀(보통 색)이라 FT2 규칙으로 color key가 0xF9(빨강)이고,
    # 그 자리에 배경(호수에 비친 하늘)이 보인다. 전에는 빨강이 그대로 그려졌다
    bmp = tmp_path / "m.bmp"
    subprocess.run([str(compare_battle.FTTOOL), "render-map", str(REPO / "private" / "ft2"), "STAGE26", str(bmp)], check=True,
                   capture_output=True, timeout=120)
    im = pil.open(bmp).convert("RGB")
    assert not any(im.getpixel((x, y)) == (255, 0, 0) for x in range(0, 960, 4) for y in range(0, 704, 4))
    assert im.getpixel((100, 650)) == (24, 24, 32)  # 빈 곳 (배경이 비침)
    # 3차 플레이 테스트 4번: 맵 26의 배경 돌리기(0x1A)가 다른 맵으로 가도 남아 3장 뒤 길드·여관 등의 배경이 밀렸다.
    # 맵 26을 먼저 깔고 길드(맵 25)를 열어도 맵 26 없이 연 화면과 같아야 한다
    save08 = REPO / "private" / "ft2" / "Save" / "save08.dat"
    if save08.exists():
        shots = []
        for m in ("", "26"):
            subprocess.run([str(compare_battle.FTTOOL), "render-event", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"), "3",
                            "guild", "@3000", str(tmp_path / f"g{m}.bmp")], capture_output=True, check=True, timeout=300,
                           env=dict(os.environ, FT_SAVE=str(save08), **({"FT_MAP": m} if m else {})))
            shots.append(pil.open(tmp_path / f"g{m}.bmp").convert("RGB").tobytes())
        assert shots[0] == shots[1]
        # 3차 플레이 테스트 6번: FT2 맵 읽기(FUN_00402e10)는 스크롤을 (0, 0)으로 되돌린다. 마을 화면에서 바로 여는
        # EVENT04 goodnight(맵 17, 카메라 명령 없음)이 앞 장면의 스크롤로 왼쪽 위에 그려졌다
        shots = []
        for sc in ("", "200,150"):
            subprocess.run([str(compare_battle.FTTOOL), "render-event", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"), "4",
                            "goodnight", "@4000", str(tmp_path / "n.bmp")], capture_output=True, check=True, timeout=300,
                           env=dict(os.environ, FT_SAVE=str(save08), **({"FT_SCROLL": sc} if sc else {})))
            shots.append(pil.open(tmp_path / "n.bmp").convert("RGB").tobytes())
        assert shots[0] == shots[1]
    # 같은 규칙으로 바뀌는 다른 맵은 42(5장 배 선실)뿐: 창문·바닥 구멍의 빨강이 투명
    subprocess.run([str(compare_battle.FTTOOL), "render-map", str(REPO / "private" / "ft2"), "STAGE42", str(bmp)], check=True,
                   capture_output=True, timeout=120)
    im = pil.open(bmp).convert("RGB")
    assert not any(im.getpixel((x, y)) == (255, 0, 0) for x in range(0, 704, 2) for y in range(0, 480, 2))


def test_ft2_clear_bonus_and_cheats(tmp_path):
    """FT2 클리어 보너스 (WinMain FUN_0040d1e0): CompleteFlag면 DIALOG 124 (17스테이지, 표 0x449A08) → 소지금 20000으로
    그 스테이지 fraud. BGM 선택(0x6B → DIALOG 160, 25곡 표 0x449290)은 전투·마을 팝업 끝. 치트(디버그) 메뉴는 FT1과 같은
    명령 번호, 이름 무적(&I)·부자(&R). 클리어 조건(0x9C60)은 op 3E 목표 글."""
    if not (REPO / "private" / "ft2" / "DATA").exists():
        pytest.skip("FT2 자료 없음")

    def run(cmd, env, save, *acts):
        e = dict(os.environ)
        e.update(env)
        return subprocess.run([str(compare_battle.FTTOOL), cmd, str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"), save,
                               str(tmp_path / "o.bmp")] + list(acts), capture_output=True, check=True, env=e,
                              timeout=600).stdout.decode("cp949", errors="replace")

    on = {"FT_COMPLETE": "1"}
    assert "dialog 143" in run("render-battle", {}, "title", "g:C")
    assert "dialog 124" in run("render-battle", on, "title", "g:C")
    assert "title 0 quit 0 event 17 dialog 0 ui 0 money 20000" in run("render-battle", on, "title", "g:C", "l:16", "b:1")
    out = run("render-town", on, "new", "r:300,300")
    assert "menu 107" in out and "menu 107" not in run("render-town", {}, "new", "r:300,300")
    assert "dialog 160" in run("render-town", on, "new", "r:300,300", "p:5")
    # 전투: 새 게임 → 1장 전투 시작 세이브
    save = tmp_path / "b1.dat"
    env0 = dict(os.environ, FT_DUMP_STAGE="1", FT_DUMP_FILE=str(save), FT_TOWNPICK="outfield")
    subprocess.run([str(compare_battle.FTTOOL), "playthrough", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"), "1", "1"],
                   capture_output=True, env=env0, timeout=900)
    assert save.exists()
    out = run("render-battle", {}, str(save), "g:C", "R:25,25", "m:7")
    assert "menu 0 40022 \uBB34\uC801(&I)" in out and "menu 1 40031 \uBD80\uC790(&R)" in out
    assert "hp 999/999 st 0 exp 9999 lv 99" in run("render-battle", {}, str(save), "g:C", "R:25,25", "m:7", "m:0")
    assert "money 999999" in run("render-battle", {}, str(save), "g:C", "R:25,25", "m:7", "m:1")
    assert "menu 4 40032 " in run("render-battle", {}, str(save), "R:25,25")  # 클리어 조건 켜짐


def test_full_playthrough():
    """FT1 전체 진행: 새 게임 → 50스테이지 (전투마다 턴 종료 2번 + 치트 강제 클리어, 상점은 나감) → 26 끝 2F 저장 →
    제목 화면에서 불러와 2부 → 50 엔딩(특수 37) → 제목 화면. 멈춤 없이 끝까지 가는지."""
    import subprocess

    r = subprocess.run([str(compare_battle.FTTOOL), "playthrough", str(REPO / "private" / "ft1"), str(REPO / "work" / "fonts" / "ft1")],
                       capture_output=True, timeout=600)
    out = r.stdout.decode("utf-8", errors="replace")
    assert r.returncode == 0, out[-2000:]
    assert "STUCK" not in out
    assert "save slot 0 event 26" in out and "stage 26 -> title, load slot 0" in out
    assert "stage 50 -> title (end)" in out
    for n in range(1, 50):
        assert f"stage {n} done" in out


def test_final_boss_complete(tmp_path):
    """최종 스테이지(이벤트 50): 보스(유닛 12) 공격 → 전투 대화 battle12(행동 전) → 공격 → BEAT12(남은 적 제거) →
    경험치 → 판정 → COMPLETE(엔딩). 판정이 BEAT 이벤트 뒤라 한 번에 엔딩으로 간다 (docs/FT1_FIXES.md 1번)."""
    import os
    import subprocess

    save = REPO / "private" / "backup" / "device_ft1_20261217" / "ft1" / "save30.dat"
    if not save.exists():
        pytest.skip("최종 스테이지 세이브 없음 (실기기 세이브 백업)")
    env = dict(os.environ, FT_EVDBG="1")
    r = subprocess.run([str(compare_battle.FTTOOL), "render-battle", str(REPO / "private" / "ft1"), str(REPO / "work" / "fonts" / "ft1"),
                        str(save), str(tmp_path / "o.bmp"), "g:C", "X:40022", "P:0,19,23", "C:19,23", "C:18,23"],
                       capture_output=True, check=True, env=env)
    ev = [l for l in r.stderr.decode("utf-8", "replace").splitlines() if l.startswith("EV ")]
    assert ev == ["EV -1 battle12", "EV -1 BEAT12", "EV -3 #exp", "EV -2 #final", "EV -1 COMPLETE"], ev


def test_long_stage_titles(tmp_path):
    """스테이지 시작 제목: 이름이 글자 버퍼(640)보다 넓으면 통째로 빠지던 문제 (13·16·22). 엔진은 화면 안에 들게 줄인다."""
    import os
    import subprocess

    from PIL import Image

    env = dict(os.environ, FT_TITLESHOT=str(tmp_path))
    out = subprocess.run([str(compare_battle.FTTOOL), "playthrough", str(REPO / "private" / "ft1"), str(REPO / "work" / "fonts" / "ft1"), "13",
                          "16"], capture_output=True, check=True, env=env, timeout=600).stdout.decode("utf-8", "replace")
    for n in (13, 14, 15, 16):
        assert f"title {n} pal1E 252,252,252" in out
        im = Image.open(tmp_path / f"title_{n:02d}.bmp").convert("RGB")
        # 가운데 줄 (y 210~270): 흰 글자가 있고 양 끝 8px에는 없다 (잘리지 않음)
        white = lambda x0, x1: sum(1 for y in range(205, 275) for x in range(x0, x1) if min(im.getpixel((x, y))) > 240)
        assert white(8, 632) > 500 and white(0, 8) == 0 and white(632, 640) == 0, n


def test_slope_walk_lift(tmp_path):
    """엔진 추가: 높이 차 16 이하 걸음(28,20 높이 2 → 27,20 높이 4)은 높이를 걸음 중간에 나눠 오른다
    (원본은 칸이 바뀔 때 한 번에 16px 튐: y 448 → 440 → 416)."""
    import subprocess

    save = next((p for p in (REPO / "private" / "ft1" / "Save").iterdir() if p.name.lower() == "save30.dat"), None)
    if save is None:
        pytest.skip("세이브 없음")
    base = [str(compare_battle.FTTOOL), "render-battle", str(REPO / "private" / "ft1"), str(REPO / "work" / "fonts" / "ft1"), str(save),
            str(tmp_path / "o.bmp")]

    def pos(t):
        out = subprocess.run(base + ["C:31,20", "C:27,20", f"p:{t}", "C:27,19"], capture_output=True,
                             check=True).stdout.decode("utf-8", "replace")
        return next(l for l in out.splitlines() if "actor0" in l).split()[-1]

    assert [pos(t) for t in (400, 560, 640, 720)] == ["896,464", "864,448", "848,432", "832,416"]
    # 15스테이지 2단(높이 4 = 32px) 점프 (32,29) → (33,29): 원본 코드대로면 중간에 기준 칸이 바뀌어 한 칸 앞 (928,608)
    # 까지 갔다가 제자리로 돌아온다. 엔진은 단계 시작 칸 기준으로 그려 도착 칸 (896,624)에서 끝난다
    import os

    st15 = tmp_path / "st15.dat"
    env = dict(os.environ, FT_DUMP_STAGE="15", FT_DUMP_FILE=str(st15))
    subprocess.run([str(compare_battle.FTTOOL), "playthrough", str(REPO / "private" / "ft1"), str(REPO / "work" / "fonts" / "ft1"), "1", "15"],
                   capture_output=True, check=True, env=env, timeout=600)
    base[4] = str(st15)

    def pos15(t):
        out = subprocess.run(base + ["C:31,31", "C:33,29", f"p:{t}", "C:33,29"], capture_output=True,
                             check=True).stdout.decode("utf-8", "replace")
        return next((l for l in out.splitlines() if "actor0" in l), " -").split()[-1]

    seen = [pos15(t) for t in range(640, 1184, 32)]
    assert seen[-1] == "896,624" and "928,608" not in seen and "880,624" in seen


def test_talk_after_move_keeps_position(tmp_path):
    """이동 칸을 고른 뒤(임시 이동) 전투 대화가 있는 적을 공격: 대화 뒤 경로를 원래 칸에서 한 번만 걷는다.
    (고치기 전에는 임시 위치에서 경로를 다시 걸어 보스를 지나쳐 (17,23)에 서서 겹쳐 보였다)"""
    import subprocess

    save = REPO / "private" / "backup" / "device_ft1_20261217" / "ft1" / "save30.dat"
    if not save.exists():
        pytest.skip("최종 스테이지 세이브 없음 (실기기 세이브 백업)")
    out = subprocess.run([str(compare_battle.FTTOOL), "render-battle", str(REPO / "private" / "ft1"), str(REPO / "work" / "fonts" / "ft1"),
                          str(save), str(tmp_path / "o.bmp"), "g:C", "X:40022", "P:0,21,23", "C:21,23", "C:19,23",
                          "p:6000", "C:18,23"], capture_output=True, check=True).stdout.decode("utf-8", "replace")
    assert "slot 0 id 1 (19,23)" in out


def test_enemy_attack_after_talk_faces_target(tmp_path):
    """적 턴 전투 대화(battle12) 뒤 제자리 공격: AI가 정한 대상 쪽 방향으로 공격한다.
    (고치기 전에는 대화 이벤트 시작의 export_units가 옛 방향(1)으로 되돌려 보스가 허공을 공격했다)"""
    import subprocess

    save = REPO / "private" / "backup" / "device_ft1_20261217" / "ft1" / "save30.dat"
    if not save.exists():
        pytest.skip("최종 스테이지 세이브 없음 (실기기 세이브 백업)")
    # 보스(칸 14, (18,23), 처음 방향 1)의 아래(18,24)·왼쪽(17,23)에 아군을 두고 턴 끝
    for pos, want in (("18,24", 0), ("17,23", 2)):
        out = subprocess.run([str(compare_battle.FTTOOL), "render-battle", str(REPO / "private" / "ft1"), str(REPO / "work" / "fonts" / "ft1"),
                              str(save), str(tmp_path / "o.bmp"), f"P:0,{pos}", "X:40009", "b:6", "w:30000"],
                             capture_output=True, check=True, timeout=600).stdout.decode("utf-8", "replace")
        boss = [l.split() for l in out.splitlines() if l.strip().startswith("attack slot 14 ")]
        assert boss and boss[0][4] == str(want) and boss[0][-1] == pos, out[-800:]


def test_ft2_permeation_checker(tmp_path):
    """FT2 환경설정 "장해물에 숨어도 보임"(EnablePermiation, 0x3F7): 필드 모드에서 유닛을 가리는 칸 조각을 체크무늬로
    다시 그린다 (FUN_004037b0 → FUN_00402a20 비트 4). Shift(FT_PEEK)도 같다. 유닛과 겹치지 않는 곳은 그대로"""
    from PIL import Image, ImageChops

    save = REPO / "private" / "ft2" / "save" / "save06.dat"
    if not save.exists():
        pytest.skip("FT2 세이브 없음")

    def shot(name, **env):
        out = tmp_path / f"{name}.bmp"
        subprocess.run([str(compare_battle.FTTOOL), "render-battle", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"),
                        str(save), str(out)], capture_output=True, check=True, timeout=300, env=dict(os.environ, **env))
        return Image.open(out).convert("RGB")

    off, on, peek = shot("off"), shot("on", FT_SETTINGS="EnablePermiation=1"), shot("peek", FT_PEEK="1")
    box = ImageChops.difference(off, on).getbbox()
    assert box is not None and (box[2] - box[0]) * (box[3] - box[1]) < 640 * 480 // 50  # 유닛 주변만
    assert ImageChops.difference(on, peek).getbbox() is None
    # 바뀐 픽셀은 체크무늬: 바뀐 픽셀끼리 가로로 붙어 있지 않다
    d = ImageChops.difference(off, on).convert("L").load()
    changed = {(x, y) for x in range(box[0], box[2]) for y in range(box[1], box[3]) if d[x, y]}
    assert changed and not any((x + 1, y) in changed for x, y in changed)


def test_pad_cursor_outside_range(tmp_path):
    """게임패드 커서: 유닛을 고른 뒤 이동 범위 밖으로 옮겨도 패드 칸에 커서를 그린다. PadCursorGreen이면 초록
    (Windows 정적 색 250 = 00FF00). 마우스로 가리키면 원본대로 범위 칸에서만."""
    import os
    import subprocess

    from PIL import Image

    save = next((p for p in (REPO / "private" / "ft1" / "Save").iterdir() if p.name.lower() == "save30.dat"), None)
    if save is None:
        pytest.skip("세이브 없음")

    def green_pixels(env, *acts):
        out = tmp_path / "o.bmp"
        subprocess.run([str(compare_battle.FTTOOL), "render-battle", str(REPO / "private" / "ft1"), str(REPO / "work" / "fonts" / "ft1"),
                        str(save), str(out)] + list(acts), capture_output=True, check=True, env=dict(os.environ, **env))
        return sum(1 for p in Image.open(out).convert("RGB").getdata() if p == (0, 255, 0))

    moves = ["g:a"] + ["g:l"] * 7  # 랄프 선택 → 왼쪽 7칸 (범위 밖, 다리 위)
    assert green_pixels({"FT_PADGREEN": "1"}, *moves) > 50
    assert green_pixels({}, *moves) == 0  # 기본은 원본 커서 색
    assert green_pixels({"FT_PADGREEN": "1"}, *(moves + ["h:100,100"])) == 0  # 마우스로 가리키면 패드 커서 끔


def test_magic_area_and_pad_skip(tmp_path):
    """마법 확인 메뉴 동안 효과 범위(원본 FUN_0042060c가 적은 표, 메뉴 뒤 FUN_00420464로 놓음)를 그리고, 취소하면
    안내 글과 범위가 사라진다. 게임패드 커서는 막힌 칸을 건너 같은 방향의 가장 가까운 칸으로."""
    import struct
    import subprocess

    from PIL import Image

    save = next((p for p in (REPO / "private" / "ft1" / "Save").iterdir() if p.name.lower() == "save30.dat"), None)
    if save is None:
        pytest.skip("세이브 없음")
    d = bytearray(save.read_bytes())
    for i, v in ((1, 4), (2, 25), (20, 200), (21, 200), (28, 1), (29, 9)):  # 마법사 Lv25, 프레임 버스트·피닉스
        struct.pack_into("<h", d, 0x194 + 2 * i, v)
    msave = tmp_path / "m.dat"
    msave.write_bytes(d)
    base = [str(compare_battle.FTTOOL), "render-battle", str(REPO / "private" / "ft1"), str(REPO / "work" / "fonts" / "ft1")]

    def run(sv, *acts):
        out = tmp_path / "o.bmp"
        txt = subprocess.run(base + [str(sv), str(out)] + list(acts), capture_output=True,
                             check=True).stdout.decode("utf-8", "replace")
        im = Image.open(out).convert("RGB")
        reds = sum(1 for (r, g, b) in im.getdata() if r > 200 and g < 170 and b < 170 and r - g > 60)
        return txt, reds

    plain, base_red = run(msave)
    txt, red = run(msave, "R:31,20", "m:1", "m:0", "C:27,19")  # 프레임 버스트 → 확인 메뉴
    assert "40024" in txt and red > base_red + 800  # 빨간 효과 범위 칸
    txt, red = run(msave, "R:31,20", "m:1", "m:0", "C:27,19", "m:1")  # 취소하다
    assert "help ''" in txt and red < base_red + 500
    pad = lambda *a: [l for l in run(save, *a)[0].splitlines() if l.startswith("  pad")][0]
    assert pad("g:d", "g:d", *["g:l"] * 5) == "  pad 26,22"
    assert pad("g:d", "g:d", *["g:l"] * 6) == "  pad 23,22"  # (25,22)·(24,22) 막힘 → 건너뜀


def test_ft2_title_screen(tmp_path):
    """FT2 제목 화면: TITLE.BMP + FT2 원본 DIALOG 143 (처음부터 = 8000). 세이브 줄은 FT2 형식("N일째 TurnN 에피소드")."""
    import os
    import subprocess

    if not (REPO / "private" / "ft2").exists():
        pytest.skip("FT2 데이터 없음")
    env = dict(os.environ, FT_SAVE_DIR=str(REPO / "private" / "ft2" / "Save"))

    def run(*acts):
        return subprocess.run([str(compare_battle.FTTOOL), "render-battle", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"),
                               "title", str(tmp_path / "t.bmp")] + list(acts), capture_output=True, check=True,
                              env=env).stdout.decode("utf-8", "replace")

    assert "title 1 quit 0 event 0 dialog 143" in run()
    assert "title 0 quit 0 event 0 dialog 0 ui 0 money 200" in run("b:8000")  # 처음부터 → event00 begin
    assert "title 0 quit 0 event 2" in run("L:8")  # save08 (2일째) 불러오기
    assert "quit 1" in run("b:2")


def test_ft2_town(tmp_path):
    """FT2 마을 (게임 모드 9): 새 게임 → 오프닝 → op 0x36으로 마을. 항목 강조(마우스), 빈 곳 = 갈 수 있는 장소 표시,
    오른쪽 클릭 = 시스템 메뉴, 저장(턴 −1), 항목 고르기 → 이벤트 → 다시 마을. 게임패드 방향 = 항목 사이 이동."""
    import subprocess

    if not (REPO / "private" / "ft2").exists():
        pytest.skip("FT2 데이터 없음")

    def run(*acts):
        return subprocess.run([str(compare_battle.FTTOOL), "render-town", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"),
                               "new", str(tmp_path / "t.bmp")] + list(acts), capture_output=True,
                              check=True).stdout.decode("utf-8", "replace")

    out = run()
    assert "town 1 event 1 turn -1" in out and "menu 0 1 1 0" in out  # 여관·길드만
    assert "hover 0 1 0 0" in run("m:457,199")  # 여관 위
    assert "highlight 1" in run("c:10,10") and "hover 0 1 1 0" in run("c:10,10")
    assert "menu 40035" in run("r:300,300")
    assert "save slot 0 turn -1" in run("r:300,300", "p:4", "p:1", "L:0")
    assert "town 1 event 1" in run("c:457,199", "w:30000")  # 여관 → 마을
    assert "hover 0 1 0" in run("g:r") and "hover 0 0 1" in run("g:r", "g:l")


def test_ft2_event_specials(tmp_path):
    """FT2 특수 명령 (3단계): 09 보수 → 경험치 배분(DIALOG 162) → 레벨업·마법 습득 글, 08 예/아니오(DIALOG 163),
    25 아이템 습득, 2C 돈, 13 게임 끝 → 제목 화면."""
    import os
    import subprocess

    if not (REPO / "work" / "fonts" / "ft2").is_dir():
        pytest.skip("글꼴 없음")
    save = REPO / "private" / "ft2" / "save" / "save08.dat"

    def run(ev, label, n=200, **env):
        e = dict(os.environ, **env)
        r = subprocess.run([str(compare_battle.FTTOOL), "render-event", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"),
                            str(ev), label, str(n), str(tmp_path / "o.bmp")], capture_output=True, check=True, env=e)
        return r.stdout.decode("cp949", "replace")

    out = run(1, "complete")
    msgs = [l.strip() for l in out.splitlines() if l.strip().startswith(("msg ", "ui "))]
    assert msgs[:3] == ["msg 200Gold의 보수를 받다", "ui 162 press 1", "msg 카린(은)는 레벨3(으)로 올랐다!"]
    assert "msg 카린(은)는 멜트(을)를 기억했다!" in msgs and "msg 알(은)는 레벨3(으)로 올랐다!" in msgs
    # 예면 rest_in_peace(다음 날, 페이드·대기)를 거쳐 늦게 끝난다
    t = {a: int(run(1, "goodnight", 1, FT_YESNO=a).split("time ")[1].split()[0]) for a in ("6", "7")}
    assert t["6"] > t["7"] + 2000
    assert "msg 카린(은)는 프라잉다가(을)를 손에 넣었다" in run(10, "john_grow", FT_SAVE=str(save), FT_MAP="10")
    out = run(3, "alice_welcome")
    assert "msg 1000Gold(을)를 손에 넣었다" in out and "money 1000" in out
    out = run(99, "gameover", 50, FT_SAVE=str(save))
    assert "msg 게임을 종료합니다. 수고하셨습니다." in out and "title" in out.split()


def test_ft2_visual_scenes(tmp_path):
    """FT2 비주얼 장면 (op 34, VisualPlayer2): 오프닝 부분 0~17이 원본 시각표(DAT_0044a8e8)대로 넘어가고,
    장면 7은 3초, 엔딩(12)은 크레딧 뒤 200초에 끝난다."""
    import subprocess

    if not (REPO / "work" / "fonts" / "ft2").is_dir():
        pytest.skip("글꼴 없음")

    def run(index, times):
        out = subprocess.run([str(compare_battle.FTTOOL), "render-visual", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"),
                              str(index), str(tmp_path / "v"), times], capture_output=True, check=True,
                             timeout=600).stdout.decode("utf-8", "replace")
        return {(int(l.split()[5]), int(l.split()[7])): int(l.split()[1]) for l in out.splitlines() if l.startswith("t ")}

    op = run(0, "170000")
    starts = {}
    for (part, _), t in op.items():
        starts[part] = min(t, starts.get(part, t))
    assert sorted(p for p in starts if p < 100) == list(range(18))
    # 부분 n+1 = 부분 n 끝 시각(장면 시계) + 페이드 시간 근처
    for p, end in enumerate([9000, 24000, 32000, 45000, 53000, 57000, 62000, 66000, 71000, 76000, 85000,
                             93000, 97000, 103000, 108000, 128000, 139000]):
        assert end <= starts[p + 1] <= end + 6000, (p, starts[p + 1])
    assert max(t for (part, _), t in op.items() if part == 100) > 160000
    s7 = run(27, "4000")
    assert 2900 <= s7[(100, 0)] <= 3200
    ed = run(32, "205000")
    assert 199000 <= ed[(100, 0)] <= 202000 and (0, 0xB) in ed and (0, 100) in ed


def test_ft1_voice_patch_event26(tmp_path):
    """FT1 음성 패치 EVENT26.DAT의 잘못된 정수 표시(special.2D 135의 0x80 → 0x93)를 읽을 때 고친다.
    고치지 않으면 리안이 일행을 돌려보낸 뒤 (uint)(−109 × 1000)ms를 기다려 멈춘다 (원본도 같음)."""
    import os
    import subprocess

    patch = REPO / "private" / "ft1-voice-patch"
    if not (patch / "Data" / "EVENT26.DAT").exists():
        pytest.skip("음성 패치 없음")
    out = subprocess.run([str(compare_battle.FTTOOL), "render-event", str(REPO / "private" / "ft1"), str(REPO / "work" / "fonts" / "ft1"), "26",
                          "begin", "2000", str(tmp_path / "o.bmp")], capture_output=True, check=True, timeout=600,
                         env=dict(os.environ, FT_PATCH=str(patch))).stdout.decode("cp949", "replace")
    assert "title" in out.split() and "end_op 0" in out
    # 게임 끝 → 제목 화면의 불러오기 목록 줄(WALL.BMP)이 system.apd 색으로 (검은 점투성이가 아님)
    from PIL import Image

    subprocess.run([str(compare_battle.FTTOOL), "render-event", str(REPO / "private" / "ft1"), str(REPO / "work" / "fonts" / "ft1"), "26",
                    "begin", "19", str(tmp_path / "t.bmp"), "3000"], capture_output=True, check=True, timeout=600,
                   env=dict(os.environ, FT_PATCH=str(patch)))
    im = Image.open(tmp_path / "t.bmp").convert("RGB")
    px = [im.getpixel((x, y)) for y in range(80, 420, 4) for x in range(60, 560, 4)]
    assert sum(1 for p in px if max(p) < 60) < len(px) // 10


def test_ft2_battle_event_units():
    # FT2 결과 이벤트의 대상·공격자 (FUN_00413fe0 단계 4 → 특수 29·2A·2E, 유닛 번호 24 = 대상)
    save = REPO / "private" / "ft2" / "save" / "save08.dat"  # 칸 0 = 1번, 칸 1 = 2번(알루)
    if not save.exists():
        pytest.skip("FT2 세이브 없음")

    def run(ev, label, bevt):
        env = dict(os.environ, FT_SAVE=str(save), FT_BEVT=bevt, FT_UNITS="1")
        r = subprocess.run([str(compare_battle.FTTOOL), "render-event", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"),
                            str(ev), label, "0", str(REPO / "work" / "build" / "bevt.bmp")], capture_output=True, env=env, timeout=300)
        out = r.stdout.decode("cp949", "replace")
        units = {}
        for line in out.splitlines():
            w = line.split()
            if len(w) > 3 and w[0] == "unit" and w[2] == "race":
                units[int(w[1])] = int(w[3])
        last = [l for l in out.splitlines() if l.startswith("last:")][-1].split()
        return units, last

    # EVENT12 beat22: 공격자가 2번이면 beat_by_alu(8536)로, 아니면 다른 대사(8152 뒤)로
    _, last = run(12, "beat22", "0 1")
    assert "8536" in last
    _, last = run(12, "beat22", "1 0")
    assert "8152" in last and "8536" not in last
    # EVENT11 beat24: 특수 2A(대상 종족 0x40), 특수 11 24(대상 → 번호 8, 기절)
    units, _ = run(11, "beat24", "1 0")
    assert units.get(8) == 0x40 and 2 not in units
    # EVENT11 after24: 특수 29 (아군 공격자면 대상이 공격자 종족으로)
    units, _ = run(11, "after24", "1 0")
    assert units.get(2) == 0


def test_ft2_town_unit_list():
    # FT2 마을 팝업 메뉴 → 유니트 일람 (DIALOG 107, FUN_004041e0). 장비 쪽 무기 칸 두 번 누름 → 장비 메뉴 → 벗는다
    save = REPO / "private" / "ft2" / "save" / "save08.dat"
    if not save.exists():
        pytest.skip("FT2 세이브 없음")
    base = [str(compare_battle.FTTOOL), "render-town", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"), str(save),
            str(REPO / "work" / "build" / "town_ul.bmp"), "r:300,300", "p:2"]
    r = subprocess.run(base, capture_output=True, timeout=300)
    out = r.stdout.decode("cp949", "replace")
    assert "dialog 107" in out, out[-1500:]
    # 무기(1035) 두 번 누름 → 장비 메뉴 0번 '벗는다' → 무기가 소지품으로 (FT_UNITS 없이 save-dump 대신 다시 열어 확인은 어렵다:
    # 메뉴가 닫히고 일람이 남아 있는지만 본다)
    r = subprocess.run(base + ["t:1", "S:1035,0", "p:0"], capture_output=True, timeout=300)
    out = r.stdout.decode("cp949", "replace")
    assert "dialog 107" in out


def test_ft2_shop():
    # FT2 상점 (op 31, DIALOG 150 FUN_004410d0): 사기 8001, 유니트 일람 1079 → 장비 쪽 무기 벗기 → 닫으면 상점으로
    save = REPO / "private" / "ft2" / "save" / "save08.dat"
    if not save.exists():
        pytest.skip("FT2 세이브 없음")
    env = dict(os.environ, FT_SAVE=str(save), FT_ACTIONS="b:1079 t:1 S:1035,0 p:0 b:1005")
    r = subprocess.run([str(compare_battle.FTTOOL), "render-event", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"), "0",
                        "weapon", "6", str(REPO / "work" / "build" / "ft2_shop.bmp")], capture_output=True, env=env, timeout=300)
    out = r.stdout.decode("cp949", "replace")
    acts = [l.split()[1] for l in out.splitlines() if l.startswith("  ui ")]
    assert acts == ["150", "107", "107", "107", "107"], out[-1500:]
    # 닫은 뒤 다시 상점이 대기 중 (기본 단추 = 사기 8001)
    env["FT_ACTIONS"] = "b:1079 b:1005"
    r = subprocess.run([str(compare_battle.FTTOOL), "render-event", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"), "0",
                        "weapon", "4", str(REPO / "work" / "build" / "ft2_shop.bmp")], capture_output=True, env=env, timeout=300)
    out = r.stdout.decode("cp949", "replace")
    assert "ui 150 press 8001" in out, out[-1500:]


def test_ft2_magic_anims(tmp_path):
    # FT2 마법 연출 (FUN_00432950·FUN_00434880): FT2 전용 연출이 시작되고 끝까지 진행된다. 카린(0칸)의 마법 1을 바꿔 시전
    if not (REPO / "private" / "ft2" / "DATA").exists():
        pytest.skip("FT2 자료 없음")
    save = tmp_path / "ft2_battle1.dat"  # 새 게임 → 첫 전투 시작 (playthrough FT_DUMP_STAGE)
    env0 = dict(os.environ, FT_DUMP_STAGE="1", FT_DUMP_FILE=str(save), FT_TOWNPICK="outfield")
    subprocess.run([str(compare_battle.FTTOOL), "playthrough", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"), "1", "1"],
                   capture_output=True, env=env0, timeout=900)
    assert save.exists()
    base = [str(compare_battle.FTTOOL), "render-battle", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"),
            str(save), str(tmp_path / "m.bmp"), "P:10,36,17", "P:11,35,20", "P:12,34,19", "R:36,19", "m:1",
            "m:0"]

    def run(mid, acts, extra=""):
        env = dict(os.environ, FT_SETW=f"0:28={mid},0:21=200,0:2=30,0:20=200" + extra)
        r = subprocess.run(base + acts, capture_output=True, env=env, timeout=600)
        return r.stdout.decode("cp949", "replace")

    # 화염(fx 10), 큰눈보라(100), 번개폭풍(20), 붕괴(20), 운석(20), 저주, 미사일, 별낙하(80)
    for mid, fx in ((9, 10), (0x13, 100), (0x1A, 20), (0x1D, 20), (0x27, 20), (0x35, 4), (0x4E, 9), (0x53, 80)):
        mid_out = run(mid, ["p:2500", "m:0"])
        assert f"anim 3 fx {fx}" in mid_out, (hex(mid), mid_out[-800:])
        end_out = run(mid, ["m:0", "w:30000"])
        assert "anim 3" not in end_out, hex(mid)
    # 천사 소환: 숨은(상태 9) 13칸이 시전자 둘레로 나와 상태 0, 시전자 방향
    out = run(0x52, ["m:0", "w:30000"], ",13:8=9")
    line = [l for l in out.splitlines() if l.startswith("  slot 13 ")][0]
    assert " st 0 " in line and "dir 2" in line and "(32,26)" not in line


def test_ft2_town_leave_keeps_town_picture(tmp_path):
    # 마을 → 여관 → 마을 → 무기상점: 장소를 고른 직후는 마지막 마을 화면이 어두워진다.
    # (전에는 맵이 없어 검은 바탕에 지난 장면(여관)의 유닛만 보였다)
    pil = pytest.importorskip("PIL.Image")
    save = REPO / "private" / "ft2" / "save" / "save08.dat"
    if not save.exists():
        pytest.skip("FT2 세이브 없음")
    out = tmp_path / "tw.bmp"
    subprocess.run([str(compare_battle.FTTOOL), "render-town", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"), str(save),
                    str(out), "c:450,200", "w:15000", "c:160,250", "w:30"], capture_output=True, timeout=600, check=True)
    im = pil.open(out).convert("L")
    lit = sum(1 for v in im.getdata() if v > 20)
    assert lit > im.width * im.height // 2  # 대부분 마을 그림


def test_ft2_face_over_town_picture(tmp_path):
    # 새 게임 오프닝 → 여관 뒤 마을 그림(CG, op 32) 위의 카린 대사 (15번째 클릭).
    # CG가 0x20~0xEF를 그림 색으로 바꾸므로 얼굴을 띄울 때 공통 64색(0x90~0xCF)을 되돌려야 한다
    # (전에는 얼굴이 거의 검게 나왔다: 밝은 점 약 11%)
    pil = pytest.importorskip("PIL.Image")
    if not (REPO / "private" / "ft2" / "DATA").is_dir():
        pytest.skip("FT2 데이터 없음")
    out = tmp_path / "face.bmp"
    r = subprocess.run([str(compare_battle.FTTOOL), "render-event", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"), "0",
                        "begin", "15", str(out)], capture_output=True, text=True, encoding="utf-8",
                       errors="replace", timeout=600, check=True)
    assert "pc 1819" in r.stdout  # 0x71B: 그 대사의 클릭 대기
    face = pil.open(out).convert("L").crop((420, 320, 620, 470))
    bright = sum(1 for v in face.getdata() if v > 100)
    assert bright > face.width * face.height * 0.4


def test_ft2_town_save_dialog_rows_without_title(tmp_path):
    # 제목 화면을 거치지 않은 새 게임(--new)의 첫 마을에서 시스템 → 저장하기: 목록 줄 바탕(WALL.BMP 회색)이 보여야 한다
    # (전에는 WALL.BMP를 읽지 않아 바탕이 검고 글자가 어두웠다: 목록 영역 평균 밝기 0)
    pil = pytest.importorskip("PIL.Image")
    if not (REPO / "private" / "ft2" / "DATA").is_dir():
        pytest.skip("FT2 데이터 없음")
    out = tmp_path / "save.bmp"
    r = subprocess.run([str(compare_battle.FTTOOL), "render-town", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"), "new",
                        str(out), "r:320,240", "p:4", "p:1"], capture_output=True, timeout=600, check=True)
    assert b"dialog 143" in r.stdout
    rows = pil.open(out).convert("L").crop((60, 50, 560, 420))
    data = list(rows.getdata())
    assert sum(data) / len(data) > 150


def test_ft2_episode_title_and_objective(tmp_path):
    # op 3B (정수 ≠ 0): 오프닝 뒤 마을 그림 위 "1일째" + 「에피소드 제목」 (흰 글자, 16번째 클릭 = 그 뒤 클릭 대기)
    # op 3E: 첫 전투 앞 목표 글 상자 (클릭까지)
    pil = pytest.importorskip("PIL.Image")
    if not (REPO / "private" / "ft2" / "DATA").is_dir():
        pytest.skip("FT2 데이터 없음")
    tool = [str(compare_battle.FTTOOL), "render-event", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2")]
    out = tmp_path / "title.bmp"
    r = subprocess.run(tool + ["0", "begin", "16", str(out)], capture_output=True, timeout=600, check=True)
    log = r.stdout.decode("utf-8", errors="replace")
    assert "pc 1877" in log and "op 3B" not in log  # 0x755: 제목 뒤 클릭 대기, 미구현 기록 없음
    area = pil.open(out).convert("RGB").crop((60, 110, 600, 280))
    assert sum(1 for p in area.getdata() if min(p) > 240) > 1000  # 제목 글자 (없으면 약 40)
    r = subprocess.run(tool + ["1", "outfield", "3", str(tmp_path / "obj.bmp")], capture_output=True, timeout=600,
                       check=True)
    # 글 상자 글은 원본 바이트(CP949) 그대로 찍힌다 (목표 글: 한글 뒤 "!?")
    import re
    msg = re.findall(rb"msg (\S+!\?)", r.stdout)
    assert msg and len(msg[0]) > 8 and any(c >= 0x80 for c in msg[0]) and msg[0].decode("cp949"), msg
    assert b"op 3E" not in r.stdout


def test_ft2_speaker_name_and_unit_wait(tmp_path):
    # op 3D: 카페 "웨이트레스" (얼굴 14번 대사의 이름표, EVENT01 gohome 43번째 클릭 = 0x1202 클릭 대기)
    # op 3F: 레벨업 대사 levelup01: levelup1 동작이 끝날 때까지 기다린 뒤 다시 만들고 levelup2 (0xE42에서 기다림)
    pil = pytest.importorskip("PIL.Image")
    save = REPO / "private" / "ft2" / "save" / "save08.dat"
    if not save.exists():
        pytest.skip("FT2 세이브 없음")
    env = dict(os.environ, FT_SAVE=str(save), FT_MAP="25")
    tool = [str(compare_battle.FTTOOL), "render-event", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2")]
    out = tmp_path / "name.bmp"
    r = subprocess.run(tool + ["1", "gohome", "43", str(out)], capture_output=True, timeout=600, check=True, env=env)
    assert b"pc 4610" in r.stdout and b"op 3D" not in r.stdout
    name = pil.open(out).convert("RGB").crop((240, 34, 400, 58))
    assert sum(1 for p in name.getdata() if p == (255, 221, 153)) > 150  # 이름표 글자색 0x1A (없으면 0)
    waits = []
    for t in (1500, 3500):
        r = subprocess.run(tool + ["0", "levelup01", "@%d" % t, str(tmp_path / "lv.bmp")], capture_output=True,
                           timeout=600, check=True, env=env)
        assert b"op 3F" not in r.stdout
        waits.append(r.stdout.decode("utf-8", errors="replace").strip().splitlines()[-1])
    assert waits[0].endswith("pc 3650")  # levelup1 재생 중: op 3F에서 기다림
    assert waits[1].endswith("pc 3687")  # 끝까지 진행


def test_ft2_battle_talk_enemy_turn_flag(tmp_path):
    # 특수 20 = (전투 입력 상태 == 7, 적 턴). EVENT03 battle18: 적 턴이 아니면 대사를 건너뛰고 op 24(end_battle)로 끝난다
    # (0x26ED 특수 20 → 0x26F0 jump_eq 0 → 0x273C op 24). 미구현 기록(특수 20·op 24)이 없어야 한다
    save = REPO / "private" / "ft2" / "save" / "save08.dat"
    if not save.exists():
        pytest.skip("FT2 세이브 없음")
    env = dict(os.environ, FT_SAVE=str(save))
    r = subprocess.run([str(compare_battle.FTTOOL), "render-event", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"), "3",
                        "battle18", "5", str(tmp_path / "b18.bmp")], capture_output=True, timeout=600, check=True, env=env)
    out = r.stdout.decode("utf-8", errors="replace")
    assert "end_op 36" in out  # '$'로 끝남 → 미룬 행동을 잇는다
    assert "last: 9947 9951 9965 9968 10044" in out
    assert "op 00.20" not in out and "op 24" not in out  # 미구현 기록 형식: op 번호[.특수 번호]


def test_ft2_kicked_unit_flies_away(tmp_path):
    # EVENT00 begin: 카린(14,21)이 알(13,21)을 차면 특수 1A 'f.event04'로 알이 날아간다. 원본 배우(FUN_00411f40)는
    # 유닛 방향 1·2면 좌우 반전 → 카린 반대쪽(화면 왼쪽 위)으로. 반전이 없으면 (+51, −35)로 카린 쪽으로 갔다
    if not (REPO / "private" / "ft2" / "DATA").is_dir():
        pytest.skip("FT2 데이터 없음")
    env = dict(os.environ, FT_UNITS="1")
    r = subprocess.run([str(compare_battle.FTTOOL), "render-event", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"), "0",
                        "begin", "@193000", str(tmp_path / "k.bmp")], capture_output=True, timeout=600, check=True, env=env)
    line = next(l for l in r.stdout.decode("utf-8", errors="replace").splitlines() if l.startswith("  unit 2 "))
    assert "cell 13,21" in line and "disp -51,-35" in line
    # 그림자도 따라간다 (FUN_00410e10): x = 그려진 x, y = 칸 y(240) − 바닥 기울기 25. 고치기 전에는 칸(352, 240)에 남았다
    r = subprocess.run([str(compare_battle.FTTOOL), "walk-trace", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"), "0",
                        "begin", "2", "193000"], capture_output=True, timeout=600, check=True)
    last = r.stdout.decode("utf-8", errors="replace").strip().splitlines()[-1].split()
    assert last[1:3] == ["301", "205"] and last[5:8] == ["shadow", "301", "215"]


def test_ft2_chain_event_clears_message_box(tmp_path):
    # EVENT00 begin 끝: 마을 이동 설명의 마지막 대사 뒤 얼굴 지우기 없이 op 3C로 EVENT01 → town (picture 'Town00' 8 페이드).
    # 원본 FUN_0043cfb0은 새 이벤트를 시작하며 글 표면을 지운다. 지우지 않으면 창이 남은 채 얼굴이 서서히 검게 변했다
    if not (REPO / "private" / "ft2" / "DATA").is_dir():
        pytest.skip("FT2 데이터 없음")
    from PIL import Image, ImageChops, ImageStat

    def bottom(ms):
        out = tmp_path / f"t{ms}.bmp"
        subprocess.run([str(compare_battle.FTTOOL), "render-event", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"), "0",
                        "begin", f"@{ms}", str(out)], capture_output=True, timeout=600, check=True)
        return Image.open(out).convert("RGB").crop((0, 380, 640, 480))

    # 페이드 중(220.4초)과 끝난 뒤(222.6초)의 화면 아래(대화창 자리)가 거의 같다. 고치기 전 차이 242, 고친 뒤 19
    diff = sum(ImageStat.Stat(ImageChops.difference(bottom(220400), bottom(222600))).mean)
    assert diff < 80


def test_ft2_unit_list_row_sprites(tmp_path):
    # 유니트 일람 왼쪽 목록의 캐릭터 그림. 원본 FUN_004196f0은 모드를 전역 게임 모드(DAT_004499bc)로 정한다:
    # 상점(이벤트, 모드 4)에서는 이벤트 모드 → 'v' 시트의 SET, 마을(모드 9)에서는 필드 모드 → COMPLETE.
    # 마을에 들어갈 때(FUN_00442370(1)) 종족 시트를 풀고 필드 모드로 다시 만들므로 마을에서는 'a' 시트다.
    # 전에는 둘 다 'v' 시트에서 COMPLETE를 찾아 그림이 없었다 (채도 높은 점 0개 → 약 1300개)
    save = REPO / "private" / "ft2" / "save" / "save08.dat"
    if not save.exists():
        pytest.skip("FT2 세이브 없음")
    from PIL import Image

    def colorful(path):
        im = Image.open(path).convert("RGB").crop((60, 50, 110, 210))  # 카린·알 줄의 그림 자리
        return sum(1 for r, g, b in im.getdata() if max(r, g, b) - min(r, g, b) > 60)

    shop = tmp_path / "shop.bmp"
    env = dict(os.environ, FT_SAVE=str(save), FT_ACTIONS="b:1079")
    subprocess.run([str(compare_battle.FTTOOL), "render-event", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"), "0",
                    "weapon", "2", str(shop)], capture_output=True, env=env, timeout=600, check=True)
    assert colorful(shop) > 500
    town = tmp_path / "town.bmp"
    subprocess.run([str(compare_battle.FTTOOL), "render-town", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"), str(save),
                    str(town), "r:300,300", "p:2"], capture_output=True, timeout=600, check=True)
    assert colorful(town) > 500


def test_ft2_opening_ship_bow_layers(tmp_path):
    # 오프닝 부분 1 (op 34 1, FUN_00420fa0): 뱃머리(레이어 3, 창 y 0x60)·난간(레이어 4, 0xD0)은 깃발 0x240(y 왕복, 오프셋)으로
    # 흔들린다. 다시 놓을 때(FUN_00428090) 기준은 레이어 창 +0xA0 = 화면 전체(0, 0)이고 y는 오프셋(+0xB2)만큼이다.
    # 전에는 마지막 set_image 대상(y 0x60)에 오프셋 0x60을 더해 갑판이 아래로 밀리고 카린이 바다 위에 떠 보였다
    # (y 300~380 띠의 바다색 점: 전 약 3~4만 → 후 2500 이하)
    if not (REPO / "private" / "ft2" / "DATA").is_dir():
        pytest.skip("FT2 데이터 없음")
    from PIL import Image

    subprocess.run([str(compare_battle.FTTOOL), "render-visual", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"), "1",
                    str(tmp_path / "p"), "500,2000,7000"], capture_output=True, timeout=600, check=True)
    for t in (500, 2000, 7000):
        im = Image.open(tmp_path / f"p_{t}.bmp").convert("RGB").crop((0, 300, 640, 380))
        sea = sum(1 for r, g, b in im.getdata() if b > r + 40 and b > g)
        assert sea < 8000, (t, sea)


def test_ft2_unit_list_bar_start(tmp_path):
    # 유니트 일람 줄: 막대는 글자 사각형 오른쪽 끝에서 시작. 원본은 "HP"를 0x40, "MP"를 0x3B에 써서 두 막대 시작을 맞춘다
    # (LAB_0041d190). 전에는 MP도 0x40이라 MP 막대가 5픽셀 오른쪽(HP 178, MP 183)이었다
    save = REPO / "private" / "ft2" / "save" / "save08.dat"
    if not save.exists():
        pytest.skip("FT2 세이브 없음")
    from PIL import Image

    out = tmp_path / "ul.bmp"
    subprocess.run([str(compare_battle.FTTOOL), "render-town", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"), str(save),
                    str(out), "r:300,300", "p:2"], capture_output=True, timeout=600, check=True)
    im = Image.open(out).convert("RGB")

    def start(y0, y1):  # 첫 줄(카린)의 HP(초록)·MP(파랑) 막대 왼쪽 끝
        def bar(c):
            return (c[1] > c[0] + 50 and c[1] > c[2] + 30) or c[2] > c[0] + 80
        return min(x for y in range(y0, y1) for x in range(150, 330) if bar(im.getpixel((x, y))))

    assert start(80, 100) == start(100, 120)


def test_ft2_confirm_picture_palette(tmp_path):
    # 확인 창(가게 나가기·턴 종료)의 루루 그림: 원본(LAB_00430080)은 what.bmp 색 10~0x49를 0x90~0xCF(공통 64색)로 옮겨 그린다.
    # 전에는 색 번호를 그대로 써서 파랑·분홍으로 깨졌다 (그림 자리의 초록 모자 점 0 → 약 440)
    save = REPO / "private" / "ft2" / "save" / "save08.dat"
    if not save.exists():
        pytest.skip("FT2 세이브 없음")
    from PIL import Image

    out = tmp_path / "ex.bmp"
    subprocess.run([str(compare_battle.FTTOOL), "render-town", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"), str(save),
                    str(out), "c:450,200", "w:15000", "c:160,250", "w:3000", "b:1078", "w:100"],
                   capture_output=True, timeout=600, check=True)
    im = Image.open(out).convert("RGB").crop((170, 190, 240, 280))
    green = sum(1 for c in im.getdata() if c[1] > c[2] + 40 and c[1] >= c[0] - 10)
    blue = sum(1 for c in im.getdata() if c[2] > c[1] + 60)
    assert green > 200 and blue < 100, (green, blue)


def test_ft2_sea_maps(tmp_path):
    # 3차 플레이 테스트 12번: FT2 맵 0x21·0x2A(5일차 보트하우스 앞·안)는 배경이 없고 FUN_004072f0이 바다 그림
    # St33c~h.bmp 6장을 200ms마다 넘기며 화면에 0x154×0xAA 간격으로 깐다. 전에는 이걸 안 해서 바다 자리가 검었다
    from PIL import Image
    out = tmp_path / "o.bmp"
    subprocess.run([str(compare_battle.FTTOOL), "render-event", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"), "5",
                    "outfield", "0", str(out)], capture_output=True, check=True, timeout=300)
    im = Image.open(out).convert("RGB")
    sea = [im.getpixel((630, y)) for y in range(200, 470, 10)]  # 다리 오른쪽 아래 물
    assert all(sum(p) > 60 for p in sea), sea
    assert all(p[2] > p[0] for p in sea), sea  # 파란 물


def test_ft2_flyer_move(tmp_path):
    # 3차 플레이 테스트 13번: FT2 나는 종족의 이동은 FUN_0043be00 → TAKE_OFF1·TAKE_OFF2(FUN_0043c560), 칸마다 FLY1·FLY2
    # (FUN_0043bec0), TOUCH_DOWN2. 엔진이 FT1 이름(JUMP·RUN·DOWN)을 찾아 라딧슈(종족 4, char_04b에는 없음)는 순간이동했다
    if not (REPO / "private" / "ft2" / "DATA").exists():
        pytest.skip("FT2 자료 없음")
    save = tmp_path / "b1.dat"
    env0 = dict(os.environ, FT_DUMP_STAGE="1", FT_DUMP_FILE=str(save), FT_TOWNPICK="outfield")
    subprocess.run([str(compare_battle.FTTOOL), "playthrough", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"), "1", "1"],
                   capture_output=True, env=env0, timeout=900)
    assert save.exists()

    def actor(ms):  # 카린(칸 0)을 종족 4로 바꿔 (36,19) → (33,19) 이동, ms 뒤 배우 위치
        out = subprocess.run([str(compare_battle.FTTOOL), "render-battle", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"),
                              str(save), str(tmp_path / "o.bmp"), "C:36,19", "C:33,19", f"p:{ms}", "C:33,19"],
                             capture_output=True, check=True, timeout=600,
                             env=dict(os.environ, FT_SETW="0:1=4")).stdout.decode("cp949", "replace")
        line = next((l for l in out.splitlines() if "actor0" in l), None)
        assert line, out[-800:]
        return tuple(int(v) for v in line.split()[-1].split(","))

    start, up, mid = actor(100), actor(900), actor(1500)
    assert up[0] == start[0] and up[1] < start[1] - 0x20, (start, up)  # 제자리에서 날아오름
    assert mid[0] < start[0], (start, mid)                               # 날아서 왼쪽 칸으로


def test_ft2_john_evade_pose(tmp_path):
    # 3차 플레이 테스트 18번: 존(종족 37, char_37a)에는 DEFENSE가 없다. 원본은 번호 -1을 검사하지 않고 동작 표 앞 메모리를
    # 읽는데, 원본 게임에서는 빗맞을 때 엎드린 모습(F.DEAD P18 / B.DEAD P19)이었다. 엔진은 그 단계를 건너뛰어 서 있었다
    if not (REPO / "private" / "ft2" / "DATA").exists():
        pytest.skip("FT2 자료 없음")
    save = tmp_path / "b1.dat"
    env0 = dict(os.environ, FT_DUMP_STAGE="1", FT_DUMP_FILE=str(save), FT_TOWNPICK="outfield")
    subprocess.run([str(compare_battle.FTTOOL), "playthrough", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"), "1", "1"],
                   capture_output=True, env=env0, timeout=900)
    assert save.exists()
    # 적 칸 10을 존(종족 37, 민첩 999: 반드시 빗맞음)으로 바꿔 카린 (36,19) 옆 (35,19)에 두고 공격, 300ms 뒤
    out = subprocess.run([str(compare_battle.FTTOOL), "render-battle", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"),
                          str(save), str(tmp_path / "o.bmp"), "R:36,19", "m:0", "p:300", "C:35,19"],
                         capture_output=True, check=True, timeout=600,
                         env=dict(os.environ, FT_SETW="10:1=37,10:4=35,10:6=19,10:27=999")).stdout.decode("cp949", "replace")
    line = next((l for l in out.splitlines() if l.strip().startswith("react")), "")
    assert "10:F.DEAD" in line, out[-800:]


def test_ft2_doppel_melts_after_beat_event(tmp_path):
    # 3차 플레이 테스트 19번: EVENT11 beat24(돗펠원화가 쓰러짐)는 특수 2A(종족 0x40)·11(번호 8, 기절)을 한다. 원본 FUN_00413fe0은
    # 이 이벤트(단계 4) 뒤 단계 5에서 번호 8인 적의 동작(종족 0x40 DOWN_DAMAGE: 녹아 줄어듦)을 재생하며 사라지게 하고, 단계 9에서
    # 보물이 있으면 보물 상자, 없으면 지운다. 엔진은 이 처리를 이벤트 전에 해서 인간형 슬라임으로 남았다
    if not (REPO / "private" / "ft2" / "DATA").exists():
        pytest.skip("FT2 자료 없음")
    save = tmp_path / "st11.dat"
    env0 = dict(os.environ, FT_DUMP_STAGE="11", FT_DUMP_FILE=str(save))
    subprocess.run([str(compare_battle.FTTOOL), "playthrough", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"), "1", "11"],
                   capture_output=True, env=env0, timeout=1800)
    assert save.exists()

    def run(slot):  # 돗펠원화 칸을 알 (19,34) 옆 (19,33)에 두고 알이 공격, 9초 뒤
        out = subprocess.run([str(compare_battle.FTTOOL), "render-battle", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"),
                              str(save), str(tmp_path / "o.bmp"), "R:19,34", "m:0", "C:19,33", "w:9000"],
                             capture_output=True, check=True, timeout=600,
                             env=dict(os.environ, FT_SETW=f"{slot}:4=19,{slot}:6=33")).stdout.decode("cp949", "replace")
        return next((l.split() for l in out.splitlines() if l.strip().startswith(f"slot {slot} ")), None)

    assert run(13) is None                    # 보물 없음: 지움 (전에는 번호 8, 상태 1로 남음)
    u = run(10)                               # 아이템 9: 보물 상자 (상태 0)
    assert u and u[u.index("st") + 1] == "0", u


def test_ft2_battle_start_camera(tmp_path):
    # FT2 op 1D/35 (FUN_0043d1f0 case 0x35 끝): 상태 9가 아닌 첫 칸으로 카메라를 곧바로 옮기고 글 면을 지운다.
    # EVENT05 macdogal은 camera_to 41 36 뒤 바로 전투 시작이라, 전에는 카메라가 (41,36)에 남았다
    src = REPO / "private" / "ft2" / "Save" / "save08.dat"
    if not src.exists():
        pytest.skip("FT2 세이브 없음")
    data = bytearray(src.read_bytes())
    al = 0x1D4 + 124
    for slot, uid, race in ((2, 3, 2), (3, 4, 3)):  # 아리스·사라 자리 (장면이 위치를 정함)
        o = 0x1D4 + 124 * slot
        data[o:o + 124] = data[al:al + 124]
        struct.pack_into("<hh", data, o, uid, race)
    save = tmp_path / "m5.dat"
    save.write_bytes(bytes(data))
    out = subprocess.run([str(compare_battle.FTTOOL), "render-event", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"), "5",
                          "macdogal", "200", str(tmp_path / "o.bmp")], capture_output=True, check=True, timeout=300,
                         env=dict(os.environ, FT_SAVE=str(save), FT_UNITS="1")).stdout.decode("cp949", "replace")
    line = next(l for l in out.splitlines() if l.startswith("clicks "))
    assert "end_op 255" in line and line.endswith("scroll 832,608"), line  # 카린 (44,36) 가운데 (전: 736,560)


def test_ft2_quake_shake(tmp_path):
    # 3차 플레이 테스트 14번: FT2 특수 17(지진 세기 a)은 FUN_00408580이 그릴 때마다 스크롤을 x += rand(a+1) − a/2,
    # y += rand(2a+1) − a만큼 옮겨 그린다. EVENT07 roar의 베히모스 등장 지진(special.17 6)이 전에는 흔들리지 않았다
    import numpy as np
    from PIL import Image
    src = REPO / "private" / "ft2" / "Save" / "save08.dat"
    if not src.exists():
        pytest.skip("FT2 세이브 없음")
    data = bytearray(src.read_bytes())
    al = 0x1D4 + 124
    for slot, uid, race in ((2, 3, 2), (3, 4, 3), (4, 5, 4)):  # 아리스·사라·라딧슈 (장면이 방향을 정함)
        o = 0x1D4 + 124 * slot
        data[o:o + 124] = data[al:al + 124]
        struct.pack_into("<hh", data, o, uid, race)
    save = tmp_path / "q7.dat"
    save.write_bytes(bytes(data))

    def frame(predraw):
        out = tmp_path / f"k{predraw}.bmp"
        subprocess.run([str(compare_battle.FTTOOL), "render-event", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"), "7",
                        "roar", "5", str(out)], capture_output=True, check=True, timeout=300,
                       env=dict(os.environ, FT_SAVE=str(save), FT_MAP="53", FT_PREDRAW=str(predraw)))
        return np.asarray(Image.open(out).convert("L"), dtype=int)

    a, b = frame(0), frame(1)  # 지진 대사 (지진 세기 6) 화면을 한 번 / 두 번 그림
    best = min((np.abs(a[100 + dy:300 + dy, 100 + dx:540 + dx] - b[100:300, 100:540]).mean(), dx, dy)
               for dy in range(-12, 13) for dx in range(-6, 7))
    assert best[0] < 1 and (best[1], best[2]) != (0, 0), best  # 맵이 통째로 몇 px 옮겨짐


def test_ft2_mine_cart_map(tmp_path):
    # 3차 플레이 테스트 15번: FT2 맵 0x36(EVENT08 광차 전투)은 FUN_004072f0이 맵 아래에 흐르는 바닥(St54d), 철교(St54c),
    # 광차(St54b 4프레임)를 50ms마다 움직여 그린다. 전에는 이게 없어 검은 바탕에 광차만 보였다
    import numpy as np
    from PIL import Image
    src = REPO / "private" / "ft2" / "Save" / "save08.dat"
    if not src.exists():
        pytest.skip("FT2 세이브 없음")
    data = bytearray(src.read_bytes())
    al = 0x1D4 + 124
    for slot, uid, race in ((2, 3, 2), (3, 4, 3), (4, 5, 4), (5, 6, 5)):
        o = 0x1D4 + 124 * slot
        data[o:o + 124] = data[al:al + 124]
        struct.pack_into("<hh", data, o, uid, race)
    save = tmp_path / "q8.dat"
    save.write_bytes(bytes(data))

    def frame(extra):
        out = tmp_path / f"m{extra}.bmp"
        subprocess.run([str(compare_battle.FTTOOL), "render-event", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"), "8",
                        "begin", "39", str(out), str(extra)], capture_output=True, check=True, timeout=300,
                       env=dict(os.environ, FT_SAVE=str(save)))
        return np.asarray(Image.open(out).convert("RGB"), dtype=int)

    a, b = frame(0), frame(400)  # 목표 글 상자 (맵 54, 전투 시작 직전)
    ground = a[20:120, 20:180]  # 왼쪽 위: 동굴 바닥 (갈색)
    assert ground.mean() > 40 and ground[..., 0].mean() > ground[..., 2].mean() + 15, ground.mean(axis=(0, 1))
    assert np.abs(a[300:480] - b[300:480]).mean() > 5  # 바닥·철교가 흐름


def test_ft2_visual_hides_text_layer(tmp_path):
    # 3차 플레이 테스트 16번: FT2 비주얼 장면(op 34, 게임 모드 8)은 FUN_0042a380이 장면 레이어만 그려 내보내고 글 면은
    # 합치지 않는다. EVENT07 roof_fall에서 알이 카린을 부른 뒤 장면 27(카린 그림) 위에 그 글이 덧그려졌다
    import numpy as np
    from PIL import Image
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
    out = tmp_path / "v.bmp"
    # 시각 지정(클릭 대기는 바로 넘김): 알의 대사(0x1AD5) 뒤 장면 27이 보이는 때
    r = subprocess.run([str(compare_battle.FTTOOL), "render-event", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"), "7",
                        "roof_fall", "@129496", str(out)], capture_output=True, check=True, timeout=300,
                       env=dict(os.environ, FT_SAVE=str(save), FT_MAP="53")).stdout.decode("cp949", "replace")
    assert "pc 6917" in r, r[-300:]  # 장면 27 재생 중 (op 34 뒤 대기)
    im = np.asarray(Image.open(out).convert("RGB"), dtype=int)
    assert im.mean() > 40  # 카린 그림
    text = im[80:118, 270:370]  # 그 대사 자리: 글자색 252와 그림자 18
    assert (text == [252, 252, 252]).all(axis=2).sum() + (text == [18, 18, 18]).all(axis=2).sum() < 50


def test_ft2_sea_battle_map(tmp_path):
    # 3차 플레이 테스트 20번: FT2 맵 0x30·0x39(14일째 해상 결전)는 FUN_004072f0이 바다 그림(0x39는 St57f~k) 6장을 200ms마다
    # 바꿔 배경 자리에 맞춰 맵 아래에 깐다. 전에는 이게 없어 배 바깥이 검게 나왔다
    import numpy as np
    from PIL import Image
    if not (REPO / "private" / "ft2" / "DATA").exists():
        pytest.skip("FT2 자료 없음")
    save = tmp_path / "st14.dat"
    env0 = dict(os.environ, FT_DUMP_STAGE="14", FT_DUMP_FILE=str(save))
    subprocess.run([str(compare_battle.FTTOOL), "playthrough", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"), "1", "14"],
                   capture_output=True, env=env0, timeout=1800)
    assert save.exists()
    subprocess.run([str(compare_battle.FTTOOL), "render-battle", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"),
                    str(save), str(tmp_path / "o.bmp"), "w:300"], capture_output=True, check=True, timeout=600)
    a = np.asarray(Image.open(tmp_path / "o.bmp").convert("RGB")).astype(int)
    r = a[400:480, 560:640]  # 오른쪽 아래 배 바깥: 바다 (파랑)
    assert (r[..., 2] > r[..., 0] + 40).mean() > 0.9


def test_ft2_picture_hides_message_layer(tmp_path):
    # 3차 플레이 테스트 21번: FT2 op 32(그림)는 백버퍼를 지우고 그림만 내보내며 글 면은 다음 대사·얼굴 명령까지 합치지 않는다.
    # EVENT15 comp_field 끝은 위 대화창(알)을 닫지 않고 'Town20'을 다시 띄운 뒤 special.07(어둡게)·「암흑가」 제목을 낸다.
    # 전에는 대화창이 검은 얼굴로 남아 제목과 같이 보였다
    import numpy as np
    from PIL import Image
    save = REPO / "private" / "ft2" / "Save" / "save08.dat"
    if not save.exists():
        pytest.skip("FT2 세이브 없음")
    subprocess.run([str(compare_battle.FTTOOL), "render-event", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"), "15",
                    "comp_field", "6", str(tmp_path / "o.bmp")], capture_output=True, check=True, timeout=600,
                   env=dict(os.environ, FT_SAVE=str(save)))
    a = np.asarray(Image.open(tmp_path / "o.bmp").convert("RGB")).astype(int)[40:160, 40:220]  # 위 대화창 얼굴 자리
    assert (a.sum(2) < 15).mean() < 0.1


def test_ft2_storm_sky_map(tmp_path):
    # 3차 플레이 테스트 22번: FT2 맵 0x23·0x24·0x25·0x4E(16일째 앨비스 전투 맵 37 등)는 FUN_004072f0이 배경 BMP 대신 검은 바탕에
    # 번개(St35c)와 흐르는 구름 띠 11줄(st35b, 색 키는 (0x27F, 0x1AF) 픽셀)을 그린다. 전에는 하늘이 검었다.
    # 번개 번쩍임(팔레트)은 전투 조작(모드 1)에서만: 이벤트 중에 번쩍이면 wait_fade가 풀리지 않는다
    import numpy as np
    from PIL import Image
    save = REPO / "private" / "ft2" / "Save" / "save08.dat"
    if not save.exists():
        pytest.skip("FT2 세이브 없음")
    out = subprocess.run([str(compare_battle.FTTOOL), "render-event", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"), "16",
                          "begin", "300", str(tmp_path / "o.bmp")], capture_output=True, check=True, timeout=600,
                         env=dict(os.environ, FT_SAVE=str(save))).stdout.decode("cp949", "replace")
    assert "end_op 255" in out  # battle_start까지 (막히지 않음)
    a = np.asarray(Image.open(tmp_path / "o.bmp").convert("RGB")).astype(int)[0:30, 450:640]  # 오른쪽 위 하늘
    assert ((a[..., 0] > 200) & (a[..., 1] < 60)).mean() == 0  # 색 키 빨강이 보이지 않음
    assert ((abs(a[..., 0] - a[..., 2]) < 50) & (a.sum(2) > 150)).mean() > 0.5  # 회색 구름


def test_ft2_info_window_angel_portrait(tmp_path):
    # 3차 플레이 테스트 23번: 커서 유닛 정보 창에서 FT1(FUN_0043e9d7)은 종족 0x42·0x47·0x48의 그림을 빼지만 FT2는 빼지 않는다.
    # FT2의 0x42는 엔젤, 0x48은 앨비스라 그림이 비었다. FT2는 그림을 화면 아래 절반(y ≥ 0xF0)으로 잘라 그린다
    import numpy as np
    from PIL import Image
    if not (REPO / "private" / "ft2" / "DATA").exists():
        pytest.skip("FT2 자료 없음")
    save = tmp_path / "st14.dat"
    subprocess.run([str(compare_battle.FTTOOL), "playthrough", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"), "1", "14"],
                   capture_output=True, timeout=1800, env=dict(os.environ, FT_DUMP_STAGE="14", FT_DUMP_FILE=str(save)))
    assert save.exists()
    subprocess.run([str(compare_battle.FTTOOL), "render-battle", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"), str(save),
                    str(tmp_path / "o.bmp"), "w:300", "H:37,29", "w:100"], capture_output=True, check=True, timeout=600,
                   env=dict(os.environ, FT_SETW="10:1=66"))  # 칸 10 (37,29)을 엔젤로
    a = np.asarray(Image.open(tmp_path / "o.bmp").convert("RGB")).astype(int)[0x190:0x1D8, 0x16C:0x1AC]
    assert (a.sum(2) > 600).mean() > 0.05  # 창 왼쪽 그림 자리에 엔젤 (흰 옷·금발)


def test_ft2_cloud_sea_map(tmp_path):
    # 3차 플레이 테스트 24번: FT2 맵 0x45(17일째 손 바이스 전투 맵 69)는 FUN_004072f0이 St69c~h 6장을 띠 3줄(y 0x110·0x150·0x190)로
    # 두 장씩 번갈아 이어 배경 위·맵 아래에 깔고 게임 틱마다 흘린다. 전에는 배경(행성) 아래가 검었다
    import numpy as np
    from PIL import Image
    save = REPO / "private" / "ft2" / "Save" / "save08.dat"
    if not save.exists():
        pytest.skip("FT2 세이브 없음")
    subprocess.run([str(compare_battle.FTTOOL), "render-event", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"), "17",
                    "restart_sornvice", "5", str(tmp_path / "o.bmp"), "2000"], capture_output=True, check=True, timeout=600,
                   env=dict(os.environ, FT_SAVE=str(save)))
    a = np.asarray(Image.open(tmp_path / "o.bmp").convert("RGB")).astype(int)[420:480]  # 화면 아래: 흰 구름
    assert (a.sum(2) > 450).mean() > 0.8


def test_ft2_storm_bolts_in_battle_only(tmp_path):
    # 1차 클리어 뒤 요청 1번: 맵 0x23~0x25·0x4E의 번개 그림(색 키 없는 64×192)은 전투 조작 중에만 그린다. 이벤트의 하얀
    # 번쩍임 때 번개 칸의 검은 바탕이 흰 네모로 보였다. 전투 중에는 그대로 맵 아래 허공에 친다
    import struct
    import numpy as np
    from PIL import Image
    if not (REPO / "private" / "ft2" / "DATA").exists():
        pytest.skip("FT2 자료 없음")
    save = tmp_path / "st14.dat"
    subprocess.run([str(compare_battle.FTTOOL), "playthrough", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"), "1", "14"],
                   capture_output=True, timeout=1800, env=dict(os.environ, FT_DUMP_STAGE="14", FT_DUMP_FILE=str(save)))
    assert save.exists()
    d = bytearray(save.read_bytes())
    struct.pack_into("<h", d, 4, 16)  # 16일째 전투로 (restart가 맵 37을 읽음)
    save16 = tmp_path / "st16.dat"
    save16.write_bytes(bytes(d))
    subprocess.run([str(compare_battle.FTTOOL), "render-battle", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"), str(save16),
                    str(tmp_path / "o.bmp"), "w:300"], capture_output=True, check=True, timeout=600)
    a = np.asarray(Image.open(tmp_path / "o.bmp").convert("RGB")).astype(int)[0xA0:]
    assert ((a[..., 2] > 200) & (a[..., 0] < 150) & (a[..., 1] < 200)).sum() > 500  # 푸른 번개


def test_ft2_town_pad_frame_not_left_on_leave(tmp_path):
    # 1차 클리어 뒤 요청 2번: 마을에서 게임패드로 고른 장소의 파란 테두리(엔진 추가)를 떠날 때 남기는 마을 화면에 그리지 않는다.
    # 시스템 색이라 장소 이벤트가 화면을 검게 해도 남았다
    pil = pytest.importorskip("PIL.Image")
    town = REPO / "private" / "ft2" / "Save" / "save08.dat"
    if not town.exists():
        pytest.skip("FT2 세이브 없음")
    bmp = tmp_path / "t.bmp"
    subprocess.run([str(compare_battle.FTTOOL), "render-town", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"), str(town),
                    str(bmp), "g:r", "g:a", "w:50"], capture_output=True, check=True, timeout=600)
    im = pil.open(bmp).convert("RGB")
    assert sum(1 for x in range(460, 525) for y in range(160, 212) if im.getpixel((x, y)) == (0, 0, 255)) == 0


def test_ft2_unit_list_pad_frame_inside_dialog(tmp_path):
    # 1차 클리어 뒤 요청 3번: FT2 유니트 일람 장비 칸은 컨트롤이 창보다 넓어, 게임패드 포커스 테두리가 창 오른쪽 밖으로
    # 나갔다. 테두리(바깥 4px 포함)를 창 안쪽에 맞춘다
    pil = pytest.importorskip("PIL.Image")
    if not (REPO / "private" / "ft2" / "DATA").exists():
        pytest.skip("FT2 자료 없음")
    save = tmp_path / "b1.dat"
    env0 = dict(os.environ, FT_DUMP_STAGE="1", FT_DUMP_FILE=str(save), FT_TOWNPICK="outfield")
    subprocess.run([str(compare_battle.FTTOOL), "playthrough", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"), "1", "1"],
                   capture_output=True, env=env0, timeout=900)
    assert save.exists()
    bmp = tmp_path / "u.bmp"
    subprocess.run([str(compare_battle.FTTOOL), "render-battle", str(REPO / "private" / "ft2"), str(REPO / "work" / "fonts" / "ft2"), str(save),
                    str(bmp), "b:1079", "g:R", "g:r"], capture_output=True, check=True, timeout=600,
                   env=dict(os.environ, FT_UNITS="1", FT_SHOP="1,2"))
    im = pil.open(bmp).convert("RGB")
    blue = lambda xs: sum(1 for x in xs for y in range(190, 240) if im.getpixel((x, y)) == (0, 0, 255))
    assert blue(range(380, 590)) > 100  # 장비2 칸에 테두리
    assert blue(range(590, 640)) == 0   # 창 밖에는 없음
