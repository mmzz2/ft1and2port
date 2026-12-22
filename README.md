# ft1ft2-android-port

파랜드 택틱스 1·2 (Windows 한국어판)를 안드로이드로 옮기는 개인용 엔진 재구현 프로젝트입니다.

- 계획: [docs/PORTING_PLAN.md](docs/PORTING_PLAN.md)
- 데이터 형식: [docs/formats/](docs/formats/README.md)
- 실행 파일 분석: [docs/re/](docs/re/README.md)
- 엔진 (C++/SDL3): [docs/ENGINE.md](docs/ENGINE.md) — `scripts\build-desktop.cmd`로 빌드
- 맥·아이폰 이식 계획: [docs/APPLE_PLAN.md](docs/APPLE_PLAN.md)
- **빌드 안내 (필요한 프로그램, 원본 위치, APK 만들기): [docs/BUILD.md](docs/BUILD.md)** — 처음 받았으면 `python scripts/setup.py`
- 원본 게임 데이터는 `private/ft1/`, `private/ft2/`에 두고 사용합니다. 저장소에는 포함하지 않습니다(`.gitignore`).

## 폴더

git에 넣지 않는 것은 루트의 두 폴더에만 둡니다.

| 폴더 | 내용 |
|---|---|
| `private/` | 원본과 개인 자료 (저작물·비밀, 공개하지 않음): `ft1/`, `ft2/` 게임 데이터, `ft1-voice-patch/`, `ft2-voice-patch/` 음성 패치, `other-version/` 다른 판본, `saves/` 데스크톱 세이브, `backup/` 기기 세이브 백업, `android/` 서명 키·개인판 아이콘, `docs/` exe 리소스 덤프 |
| `work/` | 다시 만들 수 있는 산출물: `build/` (CMake, `build/desktop`), `dist/`·`dist2/` 배포본, `extracted/` 추출·디컴파일 결과, `fonts/`·`fonts-pub/` 비트맵 글꼴, `third_party/fonts/` 받은 글꼴(Noto) |

데스크톱 실행은 `--data private/ft1`처럼 게임 폴더를 주면 세이브(`private/saves/ft1`)와 음성 패치(`private/ft1-voice-patch`)를 옆에서, 글꼴을 `work/fonts/ft1`에서 찾습니다. 도구(`tools/*.py`)는 게임 이름(`ft1`, `ft2`)만 받습니다.

## 도구 (Python 3.10 이상, `pip install -r requirements.txt`)

```sh
python tools/dump_resources.py          # 두 게임 리소스를 work/extracted/에 풀고 PNG 변환, INVENTORY.md 갱신
python tools/szdd.py FILE... -o OUTDIR  # SZDD 파일 개별 압축 해제
python tools/apd_view.py ft1 CHAR_00A --info  # 스프라이트 포즈 시트 렌더링
python tools/map_view.py ft1 STAGE01 --info   # 맵 렌더링 (--all: 전체)
python tools/event_dump.py ft1 EVENT01         # 이벤트 스크립트 디스어셈블 (--all: 전체 저장)
python tools/save_dump.py ft1 0                # 세이브 파일 덤프
python tools/table_dump.py ft1                 # 아이템·마법·종족·스테이지 테이블 CSV
python tools/verify_rules.py ft1 -n 2000       # 전투 규칙 참조 구현을 원본 기계어와 대조 (unicorn)
python3 tools/make_mac_app.py ft1               # 맥 개인판 .app (scripts/build-apple.sh macos-app, docs/APPLE_PLAN.md)
python -m pytest tests                  # 테스트
```

## 라이선스

이 저장소의 코드·도구·문서는 [GNU General Public License v3.0 이상](LICENSE) (GPL-3.0-or-later)입니다.

- 원작(파랜드 택틱스 1·2)의 게임 데이터·음악·그림·글꼴은 들어 있지 않고, 이 라이선스의 대상도 아닙니다. 원작의 권리는 원저작권자에게 있습니다.
- 함께 쓰는 외부 코드는 각자의 라이선스를 따릅니다: SDL3 (zlib), stb_vorbis (MIT / Public Domain), FreeType (FTL), libogg·libvorbis (BSD). 공개판 글꼴은 Noto Sans KR·Noto Serif KR (SIL OFL 1.1). 배포본의 고지는 `tools/make_notice.py`가 만듭니다.
