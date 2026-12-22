// 환경 설정 (DIALOG 109, FUN_00411c75). 원본은 레지스트리 HKCU\Software\...\Farland Tactics\Field 값.
// 엔진은 플랫폼이 텍스트 파일(키=값 줄)로 보관한다
#pragma once

#include <string>

namespace ft {

struct Settings {
  bool exchange_button = false;        // ExchangeButton (DAT_00452858): 단계 0에서 왼쪽·오른쪽 단추 바꿈
  bool disable_zoom = false;           // DisableZoom (DAT_0045285c): 전체 화면에서만 (창 모드는 늘 켬·회색)
  bool disable_palette_anime = false;  // DisablePaletteAnime (DAT_00452860): 범위 색 돌리기·맵 팔레트 애니메이션
  bool disable_effect_anime = false;   // DisableEffectAnime (DAT_0045282c): 필드 효과·유닛 대기 애니메이션
  bool disable_battle_enemy = false;   // DisableBattleEnemy (DAT_00452824): 적 행동의 공격·마법 애니메이션
  bool disable_battle_friend = false;  // DisableBattleFriend (DAT_00452828): 아군 행동의 공격·마법 애니메이션
  // FT2 EnablePermiation (DAT_0044922c, 대화상자 0x3F7 "장해물에 숨어도 보임"): 필드 모드에서 유닛을 가리는 칸 조각을
  // 체크무늬로 반투명하게 다시 그린다 (FUN_004037b0 → FUN_00402a20 비트 4). Shift를 누르고 있어도 같다
  bool enable_permeation = false;
  bool pad_cursor_green = false;       // 엔진 추가: 게임패드 커서를 초록으로 (기본 = 원본 노란 CURSOR)
  bool cheat_move2 = false;            // 엔진 추가 (디버그 모드): 아군 이동 거리 2배 (지형 비용 절반)
  bool cheat_exp4 = false;             // 엔진 추가 (디버그 모드): 아군 경험치 획득 4배
  bool complete_flag = false;          // [main] CompleteFlag: 엔딩(특수 37)에서 1. 클리어 보너스·전투 메뉴 0x6B
  int music_device = 0;                // MusicDevice: 0 MIDI, 2 CD-DA (엔진은 음원이 하나라 값만 보관)

  std::string to_text() const;
  static Settings parse(const std::string& text);
};

}  // namespace ft
