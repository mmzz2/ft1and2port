// 전투 맵 계산: 이동 범위, 사거리, 경로, 커서 종류 (FT1 원본 함수를 그대로 옮김).
// 원본 대조: tools/compare_battle.py (unicorn으로 원본 함수를 실행해 21×21 표·경로를 비교)
// 문서: docs/re/BATTLE_FLOW.md
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "game/mapdata.h"
#include "game/rules.h"
#include "game/state.h"
#include "game/tables.h"

namespace ft {

// 범위 표 한 칸 (FUN_004203f9: 유닛 칸 중심 21×21, 4바이트)
struct RangeCell {
  uint16_t move = 0;  // 남은 이동력 (중심 30, 0이면 갈 수 없음)
  uint16_t mark = 0;  // 1 = 공격·마법 대상 칸, 2 = 아군 대상(회복 마법·아이템)
};

// 대상 목록 항목 (DAT_00461940, 7 dword). 유닛이 없으면 slot = −1 (빈 칸에 휘두른 경우 등)
struct TargetEntry {
  int slot = -1;
  int ax = 0, ay = 0;  // 행동한 유닛 칸 (원본이 채우는 경우만, 아니면 0)
  int hit = 0;         // +0xC
  int flash = 0;       // +0x10: 크리티컬·돌격 표시
  int result = 0;      // +0x14: 피해(양수)·회복(음수)·결과 코드(90001~)
  int status = 0;      // +0x18: 무기 상태이상 후보
};

// 대상 목록 (DAT_00461940: 50항목 배열 + 개수 DAT_004621b8). 원본처럼 개수만 0으로 하면 항목 내용은 남는다
class TargetList {
 public:
  void clear() { n_ = 0; }  // 개수만 (build, 대상 없음)
  void reset() {            // memset (FUN_0042060c 시작)
    e_.fill(TargetEntry{});
    n_ = 0;
  }
  void push_back(const TargetEntry& t) {
    if (n_ < static_cast<int>(e_.size())) e_[static_cast<size_t>(n_++)] = t;
  }
  bool empty() const { return n_ == 0; }
  size_t size() const { return static_cast<size_t>(n_); }
  void set_size(int n) { n_ = n; }
  TargetEntry& operator[](size_t i) { return e_[i]; }
  const TargetEntry& operator[](size_t i) const { return e_[i]; }
  TargetEntry& back() { return e_[static_cast<size_t>(n_ - 1)]; }
  const TargetEntry* begin() const { return e_.data(); }
  const TargetEntry* end() const { return e_.data() + n_; }

 private:
  std::array<TargetEntry, 50> e_{};
  int n_ = 0;
};

// FUN_004223ca 결과 (행동 뒤 처리)
struct ResolveOutcome {
  std::vector<std::string> labels;  // 순서대로 실행할 이벤트 라벨: BEATnn(쓰러짐)·AFTERnn, 끝의 COMPLETE
  bool game_over = false;           // 아군 0~9번이 모두 행동불능: 이벤트 99의 GAMEOVER
  int exp = 0;                      // 행동자가 얻은 경험치 (표시 전 합)
  int level_ups = 0;
  std::vector<int> removed;         // 지운 유닛 칸 (FUN_0043fd45)
  std::string levelup_label;        // FT2: 레벨업하면 이벤트 0번 파일의 levelupNN
  // FT2 단계 4: 대상 항목마다 (대상 칸, "라벨|대체 라벨") — 이벤트 직전에 대상·행동자를 정한다
  std::vector<std::pair<int, std::string>> steps;
  int actor = -1;
};

// FUN_004233ba 결과 (화면 쪽이 애니메이션에 쓰는 값)
struct ActionOutcome {
  bool charge = false;  // 돌격 이동 공격
  bool moved = false;
  bool acted = false;
};

// 적 AI 점수 표 한 칸 (DAT_00462998: dx 우선 21×21, 0x14바이트)
struct AiCell {
  int16_t move = 0;       // 이동 점수 (−9999 = 갈 수 없음). 끝에 max(공격, 마법)을 더한다
  int16_t attack = 0;     // 공격 점수
  int16_t magic = 0;      // 마법 점수
  int16_t magic_id = 0;   // 고른 마법
  int32_t attack_idx = 0; // 공격 목록 번호 + 1 (0 = 없음)
  int32_t mx = 0, my = 0; // 마법을 겨눌 칸
};

// 공격 목록 항목 (DAT_00464c10, 0x10바이트): 그 대상을 가장 높은 점수로 칠 수 있는 칸
struct AiAttack {
  int x = 0, y = 0, score = 0;
  int slot = -1;
};

// 커서 종류 (FUN_00420497이 system 커서 동작 이름으로 돌려주는 것)
enum class CursorKind { None, Enemy, Friend, Move };

class BattleMap {
 public:
  static constexpr int kRadius = 10;
  static constexpr int kSize = 2 * kRadius + 1;
  static constexpr int kUnits = 50;

  BattleMap(const MapData& map, const GameTables& t, std::array<UnitRec, kUnits>& units)
      : map_(map), t_(t), units_(units) {}

  Game game = Game::FT1;  // FT2 규칙 차이 (docs/re/FT2_BATTLE.md)
  // FT2 필드: 나는 종족(종족 지형 0 비용 ≠ 99), 상태 0xB(LEVITATE), 장비에 LEVITATE(FUN_00419b40(유닛, 0xB))면
  // 오르내림 한계 99 (FUN_004137d0 / FUN_00412570)
  bool ignores_height(const UnitRec& u) const;
  bool has_item_status(const UnitRec& u, int status) const;
  // 위치·범위 검색에 보이는 유닛 (FT2 FUN_0041a300: 상태 9면 번호 8이 아닌 한 없는 것으로)
  bool present(const UnitRec& u) const {
    return u[uf::kId] != 0 && !(game == Game::FT2 && u[uf::kStatus] == 9 && u[uf::kId] != 8);
  }

  // FUN_00410320: 칸 (없으면 nullptr)
  const MapCell* cell(int x, int y) const { return map_.cell(x, y); }
  // FUN_0043ee48: (x, y)를 방향 dir로 한 칸 옮기고, 그 칸이 있고 막히지 않았으며(flag_a = 0)
  // 화면 가장자리(좌우 0x10, 위아래 8) 안쪽이면 true. 실패해도 좌표는 옮겨진다
  bool step(int& x, int& y, int dir) const;
  // FUN_0043f1b3(5): 그 칸의 유닛 칸 번호 (없으면 −1)
  int unit_at(int x, int y) const;
  // FUN_0043ef4d: 칸에 들어가는 비용 (종족 이동 비용 표)
  int move_cost(const UnitRec& u, int x, int y) const;
  // FUN_00421c35: 지형 0 비용이 99인 종족이 (x, y)에서 적과 맞닿아 있는지 (지역 통제)
  bool zone_of_control(int slot, int x, int y) const;
  // FUN_0043f089: a가 b를 적으로 보는지 (같은 칸 번호면 false)
  bool hostile(int a, int b) const;

  // FUN_00421305(유닛, param): 범위 표를 새로 만든다. 돌려주는 값은 표시한 대상 수.
  //   param 0 = 이동 + 무기 공격 대상, 1~(마법 수−1) = 마법 사거리, 1000 + 아이템 = 아이템 사거리(아군 0~9번)
  //   원본은 이전 표가 남아 있으면(이미 이동함) 이동 범위를 다시 퍼뜨리지 않는다
  int build(int slot, int param);
  // 엔진 추가 치트 (디버그 모드 메뉴, 설정에 저장): 아군 이동 비용 절반 / 아군 경험치 4배
  bool cheat_move2 = false;
  bool cheat_exp4 = false;
  // FUN_00420464: 표를 버린다
  void clear() { allocated_ = false; }
  bool allocated() const { return allocated_; }
  // FUN_004203f9: 중심 기준 상대 칸 (범위 밖이면 nullptr)
  RangeCell* at(int dx, int dy);
  const RangeCell* at(int dx, int dy) const;
  int origin_x() const { return ox_; }
  int area_x() const { return ax_; }  // 커서 판정 기준 (DAT_004621a8)
  int area_y() const { return ay_; }
  int origin_y() const { return oy_; }
  // FUN_00420110: 중심에서 (x, y)까지의 방향 목록 (0=s 1=e 2=w 3=n). 원본은 30칸 배열, 나머지는 4
  std::vector<int> path(int x, int y) const;
  // FUN_00420497: 커서를 (x, y)에 둘 때의 종류
  CursorKind cursor(int x, int y) const;
  // FUN_0042060c(x, y, param): (x, y)를 겨눈 행동의 대상 목록을 만든다. 돌려주는 값은 항목 수.
  //   param 0 = 무기(공격 방식별), 마법 번호, 1000 + 아이템. 유닛이 (x, y)를 바라보게 방향을 바꾸고,
  //   마법이면 범위 표를 범위 모양으로 다시 채운다 (커서 기준점 = 범위 중심)
  int select_targets(int x, int y, int param);
  const TargetList& targets() const { return targets_; }
  TargetList& targets() { return targets_; }
  // DAT_00460b18/1c: 이펙트를 그릴 칸 (FUN_00419e93)
  int effect_x() const { return fx_; }
  int effect_y() const { return fy_; }
  // FUN_0043be28: 적 AI가 갈 칸을 고른다. 먼저 build(slot, 0)을 불러 둔다 (커서 판정에 범위 표를 씀)
  void ai_decide(int slot, int& x, int& y);
  const AiCell& ai_cell(int dx, int dy) const {
    return ai_[static_cast<size_t>((dx + kRadius) * kSize + dy + kRadius)];
  }
  const std::vector<AiAttack>& ai_attacks() const { return ai_attacks_; }
  // FUN_0042327a: 전투 대화. 대상 목록에서 행동자와 적대이고 둘 다 ID 10이 아니며 둘 다 아군은 아닌 쌍마다
  //   적 쪽 ID로 has_label("battleNN")을 물어 처음 있는 ID를 돌려준다 (없으면 −1)
  template <class F>
  int battle_talk(F&& has_label) const;
  // FUN_004233ba(param)의 계산 부분: 돌격 판정, 대상마다 battle_calc, 경로대로 칸 이동, 이동함·행동함.
  //   path는 FUN_00420110이 만든 방향 목록. 활(공격 방식 3)의 화살 경로로 대상 바꾸기(FUN_00427491)는 아직 없음
  ActionOutcome execute(int param, const std::vector<int>& path, Rng& rng);
  // --- 턴 흐름 (docs/re/BATTLE_FLOW.md) ---
  // FUN_0043baae: 적 AI 한 번 (칸 결정 → 경로 → 공격·마법 대상 → 행동 실행). talk(id)가 true면(전투 대화
  //   라벨 battleNN이 있음) 실행하지 않고 false. path는 고른 경로 (FUN_00420110)
  bool ai_act(int slot, Rng& rng, const std::function<bool(int)>& talk, std::vector<int>* path = nullptr,
              int* param = nullptr, ActionOutcome* outcome = nullptr);
  // FUN_0043b8e0: begin_enemy_turn()은 순회 위치를 0으로, enemy_step()은 행동할 유닛 하나를 처리 (끝이면 true,
  //   이때 turn_reset()까지 함)
  void begin_enemy_turn() { enemy_cursor_ = 0; }
  // 반환: 0 = 이 유닛은 행동하지 않음, 1 = 행동 실행함 (대상 목록이 새로 만들어짐), 2 = 적 턴 끝
  // act가 있으면 행동한 유닛·param·경로·행동 전 레코드를 넣는다 (애니메이션용)
  struct EnemyAction {
    int slot = -1;
    int param = 0;
    std::vector<int> path;
    UnitRec before{};
    bool charge = false;  // 돌격 이동 공격 (애니메이션용)
  };
  //   3 = 전투 대화(battleNN)가 있어 행동을 미룸 (대화가 op 24로 끝나면 enemy_resume으로 실행, FUN_004233ba(−1))
  int enemy_step(Rng& rng, const std::function<bool(int)>& talk, EnemyAction* act = nullptr);
  // 미룬 적 행동: run이면 실행하고 1 (같은 유닛 한 번 더 규칙도), 아니면 버리고 0
  int enemy_resume(Rng& rng, EnemyAction* act, bool run);
  // 결과 처리 단계 8의 판정 (FUN_004223ca): 아군 0~9번이 모두 행동불능이면 game_over,
  //   10~49번에 HP > 0이고 AI가 1·7이 아닌 유닛이 없으면 complete
  void check_end(bool& game_over, bool& complete) const;
  // FUN_00440530: 모든 유닛 이동함·행동함 = 0, MP 회복 (최대/10 올림), 버프 1씩 0 쪽으로
  void turn_reset();
  // FUN_004271ba(p) + FUN_00427224: 상태이상 턴 처리. allies면 0~9번부터, 아니면 10번부터. 한 번에 유닛 하나,
  //   끝이면 true. 결과(독 피해, 회복 90007)는 대상 목록 0번 항목
  void begin_status(bool allies) {
    slot_ = -1;
    status_cursor_ = allies ? 0 : 10;
    status_end_ = allies ? 10 : kUnits;
  }
  bool status_step(Rng& rng);
  // FUN_00421e12의 계산 부분: 결과가 있으면 true. 피해·회복이 있으면 행동자 돌격 준비(+0x64)를 0으로
  bool show_results();
  // FUN_00415505: 아군이 행동한 뒤 그 유닛 칸의 보물 상자(AI 7)를 줍고, 옆 칸의 숨은 오브젝트(상태 10)를 드러냄.
  //   gold(돈), item(아이템 주기, 실패하면 false)
  // notify(종류, 값): 원본이 띄우는 글 상자 (FUN_00408c41) — 0 돈(값), 1 아이템(번호), 2 더 가질 수 없음, 3 숨은 것을 찾음
  void pickup(int slot, const std::function<void(int)>& gold, const std::function<bool(int slot, int item)>& item,
              const std::function<void(int kind, int value)>& notify = nullptr);

  // FUN_004223ca: 행동 뒤 처리 (전투 단계 5). 쓰러짐 이벤트, 경험치, 보물 상자, 무기 상태이상, 레벨업, 승패
  ResolveOutcome resolve(Rng& rng, Game game);
  // FUN_00427491 → FUN_00427571: (sx, sy)에서 target 유닛 칸으로 쏜 화살이 맞는 유닛 (없으면 −1).
  //   막힌 경로면 포물선으로 쏘고, 땅이나 다른 유닛에 먼저 닿을 수 있다. 석화·냉동 유닛에 맞으면 −1, stone = true
  // path가 있으면 화살 애니메이션용 경로 (FUN_00427571의 출력)
  struct BowPath {
    int n = 0;                // 점 수
    int stop = 0;             // 멈춘 점 (*param_6)
    int hit = -1;             // 맞은 유닛 (DAT_00454404), 석화·냉동이면 −1
    std::vector<int> cx, cy;  // 칸 (0..n)
    std::vector<int> px, py;  // 화면 이동 (FUN_004487fe: x, y + 높이)
  };
  int bow_target(int sx, int sy, int target, bool* stone = nullptr, BowPath* path = nullptr) const;
  // FUN_0042eba3: (sx, sy)에서 (tx, ty)로 곧게 쏠 수 없으면(높이·유닛에 막힘) true. 화살 공격 번호 = 이것 + 1
  bool bow_blocked(int sx, int sy, int tx, int ty) const;
  // 유닛 본 스프라이트의 지금 프레임 높이 (FUN_0040c3ac의 높이). 화살이 유닛에 맞는지 볼 때 × 0.8
  std::function<int(int slot)> sprite_height;
  // DAT_004543e0: 마지막 공격 애니메이션(FUN_0042a1b9)의 공격자. 화살 경로에서 이 유닛은 건너뛴다
  int anim_attacker = -1;
  // DAT_004621e0: 활로 바꾸기 전의 첫 대상 (execute에서, 없으면 −1). 화살 애니메이션이 이 유닛을 겨눈다
  int bow_aimed = -1;
  int acting_slot() const { return slot_; }
  void set_acting_slot(int slot) { slot_ = slot; }

 private:
  void flood(int dx, int dy);  // FUN_00421a03
  const Race* race_of(const UnitRec& u) const;
  const Item* item(int id) const;
  int height(int x, int y) const;

  const MapData& map_;
  const GameTables& t_;
  std::array<UnitRec, kUnits>& units_;
  std::array<RangeCell, kSize * kSize> grid_{};
  bool allocated_ = false;
  int slot_ = -1;          // DAT_004621cc
  int ox_ = 0, oy_ = 0;    // DAT_00461eb8/bc: 표를 만들 때의 유닛 칸
  int ax_ = 0, ay_ = 0;    // DAT_004621a8/ac: 커서 판정 기준
  int fx_ = 0, fy_ = 0;    // DAT_00460b18/1c
  int enemy_cursor_ = 0;   // DAT_00464f30
  struct PendingAct {  // 전투 대화로 미룬 적 행동 (FUN_004233ba(−1)이 쓰는 전역들)
    bool active = false;
    int slot = -1, param = 0;
    std::vector<int> route;
    int32_t acted0 = 0, moved0 = 0;
  } pending_;
  int status_cursor_ = 0, status_end_ = 0;  // DAT_00461ec0, DAT_004621bc
  TargetList targets_;
  std::array<AiCell, kSize * kSize> ai_{};
  std::vector<AiAttack> ai_attacks_;
  AiCell& ai_at(int dx, int dy) { return ai_[static_cast<size_t>((dx + kRadius) * kSize + dy + kRadius)]; }
  // FUN_0043f1b3(7): (x, y)에서 거리 lo~hi인 유닛 칸 번호 (칸 번호 순서)
  std::vector<int> units_in(int x, int y, int lo, int hi) const;
  bool can_attack_from(int x, int y, int slot, int target) const;  // FUN_0043d82d
  void ai_magic(int slot, int ai, int dx, int dy);
  // 대상 칸 유닛: 높이 차 4 초과면 없음, 기절·오브젝트도 없음 (무기 직선·휘두르기)
  int reachable_unit(int x, int y, int from_x, int from_y) const;
  void add_target(int slot, bool with_pos);
};

template <class F>
int BattleMap::battle_talk(F&& has_label) const {
  const UnitRec& a = units_[static_cast<size_t>(slot_)];
  for (const TargetEntry& e : targets_) {
    if (e.slot < 0 || !hostile(slot_, e.slot)) continue;
    const UnitRec& b = units_[static_cast<size_t>(e.slot)];
    const int lead = game == Game::FT2 ? 8 : 10;  // 주인공은 말 걸기 없음 (FT2 FUN_00414c10은 8)
    if (a[uf::kId] == lead || b[uf::kId] == lead || (a[uf::kAi] == 0 && b[uf::kAi] == 0)) continue;
    const int id = b[uf::kAi] == 0 ? static_cast<uint16_t>(a[uf::kId]) : static_cast<uint16_t>(b[uf::kId]);
    if (has_label(id)) return id;
  }
  return -1;
}

// 전투 진행 (FUN_00417dd7의 전투 단계 5·6·7을 애니메이션 없이 바로). 이벤트·저장·표시는 hooks로 내보낸다
struct BattleHooks {
  std::function<bool(const std::string& label)> has_label;               // 지금 이벤트 파일에 라벨이 있는지
  std::function<void(int event_no, const std::string& label)> run_event;  // event_no −1 = 지금 이벤트 파일
  std::function<void(int slot)> save;                                     // 자동 저장 (턴 시작 슬롯 31)
  std::function<void(int turn)> turn_banner;                              // "턴 %d" (FUN_00408c41, 4초 또는 클릭)
  std::function<void(const std::string& text, const char* sound)> message;  // 글 상자 (FUN_00408c41, 클릭까지) + 소리
  // 있으면 원본 순서: 결과 처리는 BEAT/AFTER 이벤트(있는 첫 라벨 하나)만 내고, GAMEOVER·COMPLETE 판정은 그 이벤트가
  // 끝난 뒤 화면 쪽이 부른다 (check_end). 없으면 계산 직후 판정해 함께 낸다 (검증 도구)
  std::function<void()> final_check;
  // 적 전투 대화가 끝난 뒤: 미룬 행동을 실행할지 (대화가 op 24 end_battle로 끝났으면 true). 없으면 늘 실행
  std::function<bool()> talk_resume;
};

class BattleTurn {
 public:
  BattleTurn(BattleMap& map, GameState& state, const GameTables& t, Rng& rng, Game game, BattleHooks hooks)
      : map_(map), state_(state), t_(t), rng_(rng), game_(game), hooks_(std::move(hooks)) {}
  // 메뉴 "턴 끝"(0x9C49) 확인 뒤: 적 상태이상 → 적 턴 → 전원 초기화 → 아군 상태이상 → 다음 턴 시작
  void end_player_turn();
  // 같은 진행을 한 걸음씩 (화면이 적 행동마다 애니메이션을 넣을 수 있게). begin_end_turn() 뒤 step()을 Done까지.
  //   EnemyActed면 last_action()을 애니메이션으로 보여 준 뒤 finish_action()(결과 표시·행동 뒤 처리)
  // StatusResult: 상태이상 처리에 결과(독 피해·회복)가 있음 → 화면이 숫자를 보인 뒤 finish_action()
  enum class Step { Done, Working, EnemyActed, StatusResult };
  void begin_end_turn();
  Step step();
  const BattleMap::EnemyAction& last_action() const { return action_; }
  void finish_action() { handle_results(); }
  // 마지막 행동 뒤 처리 결과 (경험치 창 등 화면용)
  const ResolveOutcome& last_resolve() const { return last_resolve_; }
  bool running() const { return phase_ != Phase::Idle; }
  // 플레이어 행동(execute) 뒤: 결과 표시·행동 뒤 처리, 보물 줍기 (FUN_00415505)
  void after_player_action(int slot);
  // 행동 뒤 처리 결과에 GAMEOVER가 있었는지
  bool game_over() const { return game_over_; }
  void set_game_over() { game_over_ = true; }  // final_check가 아군 전멸을 판정했을 때

 private:
  void handle_results();
  void status_phase(bool allies);
  void start_turn();

  BattleMap& map_;
  GameState& state_;
  const GameTables& t_;
  Rng& rng_;
  Game game_;
  BattleHooks hooks_;
  bool game_over_ = false;
  enum class Phase { Idle, EnemyStatus, Enemy, EnemyTalk, AllyStatus } phase_ = Phase::Idle;
  BattleMap::EnemyAction action_;
  ResolveOutcome last_resolve_;
};

}  // namespace ft
