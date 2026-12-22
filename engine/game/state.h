// 게임 진행 상태와 세이브 파일 (save\save%02d.dat). 형식: docs/formats/SAVE.md
//
// 원본 대응:
//   FT1 저장 FUN_004446e7, 불러오기·새 게임 FUN_00444885 (인자 −2 = 새 게임)
//   FT2 저장 FUN_0041e530, 불러오기·새 게임 FUN_0041e6c0
//   유닛 배치 FUN_0043f9c5 (FT2 FUN_0041a7f0)
#pragma once

#include <array>
#include <cstdint>
#include <string>

#include "core/bytes.h"
#include "game/rules.h"
#include "game/tables.h"
#include "game/text.h"

namespace ft {

// FT2 끝 블록 DAT_0044c680 (180바이트): 마을 화면 상태
struct TownState {
  int32_t highlight = 0;           // +0x04 DAT_0044c684: 메뉴 강조 켜기 (메뉴 0x9C63)
  std::array<int32_t, 20> hover{};  // +0x08 DAT_0044c688: 마우스가 올라간 메뉴 항목
  std::array<int32_t, 20> menu{};   // +0x58 DAT_0044c6d8: 메뉴 항목 사용 가능 (특수 0A)
  int32_t evening = 0;              // +0xA8 DAT_0044c728: 시간대 2
  int32_t flag_c72c = 0;            // +0xAC DAT_0044c72c (특수 22)
  int32_t night = 0;                // +0xB0 DAT_0044c730: 시간대 3
  // FUN_00442300: 0이 아니면 시간대를 정하고, 현재 시간대 코드(1 낮, 2 저녁, 3 밤)를 돌려준다
  int time_of_day(int set = 0);
};

// SYSTEMTIME (연, 월, 요일, 일, 시, 분, 초, ms)
using SaveTime = std::array<uint16_t, 8>;

struct GameState {
  Game game = Game::FT1;
  int event_no = 0;  // FT1 DAT_0045281c, FT2 DAT_00449214: 지금 이벤트 파일 번호 (목록의 Stage)
  int turn = 0;      // FT1 DAT_00452820, FT2 DAT_0044921c (FT2 −1 = 마을)
  int bgm = -1;      // FT1 DAT_00452830, FT2 DAT_00449230: 재생 중인 BGM 번호
  int32_t money = 0;
  std::array<int16_t, 100> vars{};        // 이벤트 변수. FT1은 0~25(a~z)만 쓴다
  std::array<int16_t, 162> inventory{};  // FT1 DAT_00468368: (번호, 개수) × 80 + 4바이트
  std::array<UnitRec, 50> units{};        // FT1 DAT_00472530, FT2 DAT_00462930
  std::string episode;    // FT2 DAT_00462810 (op 3B), CP949
  std::string objective;  // FT2 DAT_004627e0 (op 3E), CP949
  TownState town;         // FT2
  Rng rng;                // FUN_004074ed (프로세스에서 한 번 시드)
};

// 새 게임 (불러오기 다이얼로그 −2): 유닛·마을 상태를 지우고 소지금 200.
// 변수·소지품은 원본도 지우지 않는다. 시작 이벤트는 start_event()
void new_game(GameState& s, Game game);

// 시작할 이벤트와 라벨. 새 게임: FT1 (1, "begin"), FT2 (0, "begin").
// 불러온 뒤: FT1 (event_no, "Restart"), FT2는 턴이 음수(마을)면 0번 이벤트
struct EventEntry {
  int event_no = 0;
  std::string label;
};
EventEntry new_game_entry(Game game);
EventEntry restart_entry(const GameState& s);

// 세이브 파일. 원본과 같은 바이트를 쓴다 (FT2는 변수 200바이트를 헤더에 쓴 뒤 시각·소지금·소지품으로
// 덮어쓰므로 변수 25번부터는 원본처럼 그 바이트가 그대로 돌아온다)
Bytes write_save(const GameState& s, const SaveTime& time);
// FormatError: 크기·블록 크기가 다름. 빈 슬롯은 0바이트
GameState read_save(const Bytes& data, Game game, SaveTime* time = nullptr);

// 목록 한 줄 (FUN_00443e24): 슬롯, 이벤트 번호, 턴(+1, 최대 999), FT2 에피소드 제목
struct SaveSummary {
  int event_no = 0, turn = 0;
  std::string episode;
  SaveTime time{};
};
SaveSummary summarize_save(const Bytes& data, Game game);

// 유닛 배치 (FUN_0043f9c5 / FT2 FUN_0041a7f0). stage%03d.dat 28바이트 레코드를 124바이트로 넓힌 것을 받는다.
// 아군(AI 0)은 0~9에서 같은 ID를 찾아 위치·방향·상태만 바꾸고, 없으면 빈 칸에 새로 만든다.
// 새 유닛은 종족 표로 능력치를 채우고 레벨까지 레벨업한다 (적은 난수 사용). 반환: 칸 번호, 자리가 없으면 −1
int place_unit(GameState& s, const UnitRec& rec, const GameTables& t);

// op 16 아이템 주기 (FT1 FUN_0043e666, FT2 FUN_004199d0). 종류(+0x2E) 0·1·2인 장비는 칸 0 유닛의
// 남은 장비 칸(워드 14~17)의 빈 곳에, 그 밖은 소지품의 같은 번호(없으면 빈 칸)에 더한다.
// 합이 FT1 99, FT2 9999를 넘으면 실패. 반환: 성공
bool give_item(GameState& s, const GameTables& t, int item, int count);
// FUN_0043e666(유닛, 아이템, 수): 장비(종류 0·1·2)는 그 유닛의 남은 장비 칸(워드 14~17)에, 그 밖은 소지품에
bool give_item_to(GameState& s, const GameTables& t, UnitRec& unit, int item, int count);
// op 17 아이템 빼기 (FT1 FUN_0043e7f2, FT2 FUN_00419ab0). 장비 종류는 아무것도 하지 않는다
void take_item(GameState& s, const GameTables& t, int item, int count);
// 소지 개수 (FT1 FUN_0043edf1)
int item_count(const GameState& s, int item);

// stage%03d.dat 레코드 (28바이트) → 배치용 124바이트 레코드 (FUN_0043fd6c: +0x18의 4바이트를 +0x1C로 옮김)
UnitRec stage_record(const Bytes& data, size_t off);

}  // namespace ft
