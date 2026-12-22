# 데이터 형식 명세

| 형식 | 문서 | 상태 |
|---|---|---|
| SZDD (LZ32 압축) | [SZDD.md](SZDD.md) | 해독 완료 |
| BMP | (표준) | 확인 완료. 전부 8bpp 팔레트, 비압축, bottom-up |
| APD (`3DPA`/`2DPA`) | [APD.md](APD.md) | 구조·애니메이션 문법 해독 완료 |
| MAP (`FM2`) | [MAP.md](MAP.md) | 좌표 체계·그리기 규칙 exe 확인 (이전 셀 배치 정정) |
| EVENT 스크립트 | [EVENT.md](EVENT.md) | 인코딩 해독 완료 (FT1 100%, FT2 99.99%), 명령 의미 대부분 미확정 |
| 테이블 DAT (ITEM/MAGIC/RACE/STAGE/GRPLIST/VSLLST), 텍스트 | [TABLES.md](TABLES.md) | 레코드 구조 해독, 열 의미 대부분 확정 |
| 세이브 | [SAVE.md](SAVE.md) | 블록 구조·주요 필드 해독, 플래그 영역 미확정 |
| 리소스 통계 | [INVENTORY.md](INVENTORY.md) | 자동 생성 |

## 다음 단계에서 확인할 관찰 사항

- **투명색:** 스프라이트는 APD 프레임마다 팔레트 인덱스로 지정합니다([APD.md](APD.md)). 맵 타일셋은 BMP 왼쪽 위 픽셀의 팔레트 인덱스입니다(exe 확인, [MAP.md](MAP.md)).
- **파일명 대소문자:** 실제 파일명은 대문자·소문자가 섞여 있고(`STAGE001.DAT`와 `EVENT00.dat` 등), exe는 소문자 경로(`data\stage%03d.dat`)로 엽니다. Windows는 대소문자를 구분하지 않지만 Android 파일 시스템은 구분하므로, 엔진은 **대소문자 무시 파일 조회**가 필요합니다. 파일명 끝의 `.`도 무시해야 합니다. 이 규칙은 `tools/ftlib/resfs.py`에 구현했습니다.
- **FT2 `Midi/*.LZH`:** LHA 압축 파일 1개. 게임이 쓰는지 아직 모릅니다(exe에 LHA 관련 문자열 없음).
- **세이브 샘플:** 슬롯 32개 중 FT1은 2개, FT2는 10개만 데이터가 있고 모두 게임 초반입니다. 진행된 세이브가 있으면 미확정 필드를 더 찾을 수 있습니다.
