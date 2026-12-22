// 전투 모드: 플레이어 입력(FUN_004125cf), 범위 표시(FUN_00410907 레이어 사이), 커서, 안내 글, 메뉴(FUN_00414e44).
// 계산은 BattleMap / BattleTurn (game/battle.*). 문서: docs/re/BATTLE_FLOW.md "플레이어 입력"
//
// 원본과 다른 점 (docs/KNOWN_ISSUES.md "전투 화면"):
//   - 메뉴·확인 창은 Win32 팝업 메뉴 대신 게임 화면 안 상자로 그린다 (항목·회색 조건·명령은 원본 그대로).
//   - 마법 애니메이션은 일반 경로만 (game/event_magic.cpp). 점프·화살·비행 연출, 타격 이펙트, 공격 소리는 아직 없다.
//   - 전투 대화·BEAT 이벤트는 행동 계산이 끝난 뒤 차례로 실행한다 (원본은 행동 전에·도중에 끼어든다).
#include <algorithm>
#include <cctype>
#include <string>
#include <cstdio>

#include "game/event_scene.h"
#include "game/exetext.h"

namespace ft {

namespace {
int32_t rec_i32(const UnitRec& u, int w) {
  return static_cast<int32_t>(static_cast<uint16_t>(u[static_cast<size_t>(w)]) |
                              (static_cast<uint32_t>(static_cast<uint16_t>(u[static_cast<size_t>(w + 1)])) << 16));
}
bool incap(int st) { return st == 1 || st == 4 || st == 5 || st == 3 || st == 8; }
bool iequal(const std::string& a, const std::string& b) {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); ++i)
    if (std::toupper(static_cast<unsigned char>(a[i])) != std::toupper(static_cast<unsigned char>(b[i]))) return false;
  return true;
}
constexpr int kMoved = 0x2E, kActed = 0x30;
// 원본 문자열 (CP949)
const ExeStr kMoveTo = XS(0x00452E68u, 0x00449578u, 6, 9);                              // 이동처
const ExeStr kOr = XS(0x00452E70u, 0x00449570u, 4);                                           // 또는
const ExeStr kTarget = XS(0x00452E78u, 0x00449564u, 13, 11);      // 공격하는 상대
const ExeStr kClickBlock = XS(0x00452E88u, 0x0044954Cu, 23, 23);  // 의 블럭을 클릭 하십시오
// PTR_DAT_00453420: FT1 스테이지별 클리어 조건 (CP949)
const ExeStr kClearCond[51] = {
    "",  // 0
    XS(0x00453408u, 0x00000000u, 18),  // 1
    XS(0x0045386Cu, 0x00000000u, 18),  // 2
    XS(0x00453880u, 0x00000000u, 39),  // 3
    XS(0x004538A8u, 0x00000000u, 25),  // 4
    XS(0x00453408u, 0x00000000u, 18),  // 5
    XS(0x004538C4u, 0x00000000u, 22),  // 6
    XS(0x004538DCu, 0x00000000u, 18),  // 7
    XS(0x0045386Cu, 0x00000000u, 18),  // 8
    XS(0x00453904u, 0x00000000u, 18),  // 9
    XS(0x00453918u, 0x00000000u, 28),  // 10
    XS(0x00453918u, 0x00000000u, 28),  // 11
    XS(0x00453408u, 0x00000000u, 18),  // 12
    XS(0x00453958u, 0x00000000u, 20),  // 13
    XS(0x00453408u, 0x00000000u, 18),  // 14
    XS(0x00453408u, 0x00000000u, 18),  // 15
    XS(0x00453970u, 0x00000000u, 18),  // 16
    XS(0x00453408u, 0x00000000u, 18),  // 17
    XS(0x00453408u, 0x00000000u, 18),  // 18
    XS(0x00453408u, 0x00000000u, 18),  // 19
    XS(0x00453904u, 0x00000000u, 18),  // 20
    XS(0x00453970u, 0x00000000u, 18),  // 21
    XS(0x00453958u, 0x00000000u, 20),  // 22
    XS(0x004538DCu, 0x00000000u, 18),  // 23
    XS(0x004539D8u, 0x00000000u, 20),  // 24
    XS(0x004539F0u, 0x00000000u, 22),  // 25
    XS(0x00453408u, 0x00000000u, 18),  // 26
    XS(0x00453408u, 0x00000000u, 18),  // 27
    XS(0x00453408u, 0x00000000u, 18),  // 28
    XS(0x00453408u, 0x00000000u, 18),  // 29
    XS(0x00453408u, 0x00000000u, 18),  // 30
    XS(0x00453408u, 0x00000000u, 18),  // 31
    XS(0x00453408u, 0x00000000u, 18),  // 32
    XS(0x00453408u, 0x00000000u, 18),  // 33
    XS(0x00453408u, 0x00000000u, 18),  // 34
    XS(0x00453408u, 0x00000000u, 18),  // 35
    XS(0x00453408u, 0x00000000u, 18),  // 36
    XS(0x00453408u, 0x00000000u, 18),  // 37
    XS(0x00453408u, 0x00000000u, 18),  // 38
    XS(0x00453408u, 0x00000000u, 18),  // 39
    XS(0x00453408u, 0x00000000u, 18),  // 40
    XS(0x00453408u, 0x00000000u, 18),  // 41
    XS(0x00453408u, 0x00000000u, 18),  // 42
    XS(0x00453408u, 0x00000000u, 18),  // 43
    XS(0x00453408u, 0x00000000u, 18),  // 44
    XS(0x00453408u, 0x00000000u, 18),  // 45
    XS(0x00453408u, 0x00000000u, 18),  // 46
    XS(0x00453408u, 0x00000000u, 18),  // 47
    XS(0x00453408u, 0x00000000u, 18),  // 48
    XS(0x00453408u, 0x00000000u, 18),  // 49
    XS(0x00453A08u, 0x00000000u, 18),  // 50
};
}  // namespace

bool EventScene::battle_begin() {
  if (!map_loaded_ || !tables_ok_) return false;
  export_units();
  battle_ = std::make_unique<Battle>();
  Battle& b = *battle_;
  b.map = std::make_unique<BattleMap>(field_.map(), tables_, state_.units);
  b.map->game = game_;
  apply_cheats();
  b.map->sprite_height = [this](int slot) {
    const auto& u = units_[static_cast<size_t>(slot)];
    return u ? pose_height(*u) : 0;
  };
  BattleHooks h;
  h.has_label = [this](const std::string& l) {
    for (const auto& x : battle_->labels)
      if (iequal(x, l)) return true;
    return false;
  };
  h.run_event = [this](int ev, const std::string& l) { battle_->events.emplace_back(ev, l); };
  h.final_check = [this]() { battle_->events.emplace_back(-2, "#final"); };
  h.talk_resume = [this]() { return battle_->last_end_op == 0x24; };
  h.save = [this](int slot) {
    // capture_state()는 장면 유닛을 상태로 내보내므로, 먼저 전투 상태(state_.units)를 장면에 맞춘다
    battle_sync();
    if (on_save) (void)on_save(slot, capture_state());
  };
  h.message = [this](const std::string& text, const char* sound) {
    battle_->banner_queue.emplace_back(text, sound);
  };
  h.turn_banner = [this](int t) {
    char text[32];
    std::snprintf(text, sizeof text, XS(0x0045310Cu, 0x004497ECu, 5, 4), t);  // 턴 %d (4초 또는 클릭)
    // FUN_00417dd7 단계 6 끝: myturn 소리(FUN_00436674) → 슬롯 31 저장 → 턴 + 1 → 글 상자. 저장은 바로 끝나므로 여기서 소리
    if (sound_) sound_->sound("myturn");
    battle_banner(text, 4);
  };
  b.turn = std::make_unique<BattleTurn>(*b.map, state_, tables_, state_.rng, game_, h);
  try {
    // parse 결과를 변수에 둔다 (임시 객체의 labels()를 바로 돌면 그 객체가 먼저 사라진다)
    const EventScript script = EventScript::parse(load_event(state_.event_no));
    for (const auto& l : script.labels()) b.labels.push_back(l.name);
  } catch (const std::exception&) {
  }
  if (system_sheet_.ok) {
    const auto start = [this](AnimPlayer& p, const char* name, uint8_t flags) {
      const int i = system_sheet_.sheet.apd().find_anim(name);
      if (i >= 0) p.start(system_sheet_.tables, i, flags);
    };
    start(b.tile_enemy, "ENEMY", kAnimStatic);
    start(b.tile_friend, "FRIEND", kAnimStatic);
    start(b.cursor, "CURSOR", kAnimPlay | kAnimLoop);
    for (int i = 0; i < 16; ++i) b.range_pal[static_cast<size_t>(i)] = system_sheet_.sheet.palette()[static_cast<size_t>(0xD0 + i)];
  }
  if (!number_sheet_ && fs_.exists("sprite/Number.apd")) {  // FUN_00421e12가 읽는 결과 숫자 시트
    load_sheet("Number.apd", kSlotCharacter, false);
    number_sheet_ = std::move(object_sheets_.back());
    object_sheets_.pop_back();
  }
  load_ui_bitmaps();
  // FUN_00440124(1): 종족 시트 표(DAT_00468240)를 비우고 모든 유닛을 필드 모드로 다시 만든다 (시트 글자 'a')
  for (auto& [race, sheet] : race_sheets_) retired_sheets_.push_back(std::move(sheet));
  race_sheets_.clear();
  battle_sync();
  return true;
}

void EventScene::battle_sync() {
  // 전투 계산은 state_.units를 바꾼다. 장면 유닛을 맞추고 필드 모드(FUN_0043e288, 모드 1)로 자세를 다시 만든다
  for (size_t i = 0; i < units_.size(); ++i) {
    const UnitRec& r = state_.units[i];
    if (r[uf::kId] == 0) {
      units_[i].reset();
      continue;
    }
    if (!units_[i] || units_[i]->u.id != r[uf::kId]) units_[i] = std::make_unique<Unit>();
    set_record(*units_[i], r);
    rebuild_sprite(*units_[i], false);
  }
}

void EventScene::battle_defeated_step9(int s) {
  // FT2 FUN_00413fe0 단계 9: 기절한 적(AI ≠ 0)은 보물이 있으면 보물 상자(상태 0, AI 7, 종족 아이템 8 / 돈 9),
  // 없으면 번호 8·30 초과만 지운다 (FUN_0041a9e0)
  UnitRec& r = state_.units[static_cast<size_t>(s)];
  if (r[uf::kId] == 0 || r[uf::kStatus] != 1 || r[uf::kAi] == 0) return;
  if (r[14] != 0 || r[15] != 0) {
    r[uf::kStatus] = 0;
    r[uf::kAi] = 7;
    r[uf::kRace] = static_cast<int16_t>(r[14] == 0 ? 9 : 8);
    if (Unit* u = units_[static_cast<size_t>(s)].get()) {
      set_record(*u, r);
      u->main_fade = SpriteFade{};
      u->shadow_fade = SpriteFade{};
      rebuild_sprite(*u, false);
    }
    return;
  }
  if (r[uf::kId] == 8 || static_cast<uint16_t>(r[uf::kId]) > 0x1E) {
    r = UnitRec{};
    units_[static_cast<size_t>(s)].reset();
  }
}

void EventScene::battle_sync_records() {
  // 레코드만 맞춘다 (자세는 그대로). 새로 생긴·바뀐 유닛만 만든다
  for (size_t i = 0; i < units_.size(); ++i) {
    const UnitRec& r = state_.units[i];
    if (r[uf::kId] == 0) {
      units_[i].reset();
      continue;
    }
    if (!units_[i] || units_[i]->u.id != r[uf::kId]) {
      units_[i] = std::make_unique<Unit>();
      set_record(*units_[i], r);
      rebuild_sprite(*units_[i], false);
      continue;
    }
    set_record(*units_[i], r);
  }
}

int EventScene::pose_height(const Unit& u) const {
  // FUN_0040c3ac: 지금 포즈의 경계 사각형 높이 (포즈 표 +0x10)
  if (!drawable(u)) return 0;
  const ApdData& apd = u.sheet->sheet.apd();
  const int pose = u.player.pose();
  if (pose < 0 || static_cast<size_t>(pose) >= apd.poses.size()) return 0;
  int top = 0x7FFF, bottom = -0x7FFF;
  for (uint16_t f : apd.poses[static_cast<size_t>(pose)].frames) {
    if (f >= apd.frames.size()) continue;
    const ApdFrame& fr = apd.frames[f];
    top = std::min<int>(top, fr.oy);
    bottom = std::max<int>(bottom, fr.oy + fr.h);
  }
  return bottom > top ? bottom - top : 0;
}

bool EventScene::screen_cell(int sx, int sy, int& x, int& y) const {
  // FUN_00411636: 맵 이미지 좌표의 점이 들어가는 칸. 앞줄(x+y 큰 쪽)부터, 마름모 |dy|×2 + |dx| < 0x21
  if (!map_loaded_) return false;
  if (force_cell_) {  // 게임패드: 커서 칸 그대로 (앞줄 높은 칸에 가려도)
    x = force_x_;
    y = force_y_;
    return true;
  }
  const MapData& m = field_.map();
  const int px = sx + scroll_x_, py = sy + scroll_y_;
  const int n = m.grid_size();
  for (int d = 2 * (m.width() + m.height()) - 4; d >= 0; --d) {
    for (int cx = 0, cy = d; cx < n && cy >= 0; ++cx, --cy) {
      const MapCell* c = m.cell(cx, cy);
      if (!c || c->flag_a != 0 || c->flag_b != 0) continue;
      const int ox = (cx - cy) * 0x20 + m.origin_x();
      const int oy = (cx + cy) * 0x10 + m.origin_y() - c->height * 8;
      if (std::abs(py - oy) * 2 + std::abs(px - ox) < 0x21) {
        x = cx;
        y = cy;
        return true;
      }
    }
  }
  return false;
}

bool EventScene::battle_input_ready() const {
  return battle_ && !battle_->event_running && battle_->events.empty() && battle_->banner.empty() &&
         battle_->banner_queue.empty() &&
         !battle_->anim.active && !battle_->magic.active && !battle_->turn_running && !battle_->result.active &&
         vm_.state() != EventVM::State::Running;
}

std::string EventScene::battle_wait_reason() const {
  if (!battle_) return "no battle";
  std::string r;
  const auto add = [&](bool c, const char* n) {
    if (c) r += std::string(r.empty() ? "" : ",") + n;
  };
  add(battle_->event_running, "event_running");
  add(!battle_->events.empty(), "events");
  add(!battle_->banner.empty(), "banner");
  add(!battle_->banner_queue.empty(), "banner_queue");
  add(battle_->anim.active, "anim");
  if (battle_->anim.active) {
    for (size_t i = 0; i < battle_->anim.actors.size(); ++i) {
      const auto& a = battle_->anim.actors[i];
      if (a.state == 0) continue;
      r += " [a" + std::to_string(i) + " st" + std::to_string(a.state) + " k" + std::to_string(a.kind) + " u" +
           std::to_string(a.unit) + " step" + std::to_string(a.cur) + "/" + std::to_string(a.steps.size()) +
           " f36 " + std::to_string(a.f36) + " anim " +
           std::to_string(a.cur < static_cast<int>(a.steps.size()) ? a.steps[static_cast<size_t>(a.cur)].anim : -1) +
           " slot " + std::to_string(battle_->anim.slot) + "]";
    }
  }
  add(battle_->magic.active, "magic");
  add(battle_->turn_running, "turn_running");
  add(battle_->result.active, "result");
  add(vm_.state() == EventVM::State::Running, "vm");
  return r;
}

int EventScene::battle_stage() const { return battle_ ? battle_->stage : -1; }

int EventScene::battle_move_cells() const {
  if (!battle_ || !battle_->map || !battle_->map->allocated()) return 0;
  int n = 0;
  for (int dy = -BattleMap::kRadius; dy <= BattleMap::kRadius; ++dy)
    for (int dx = -BattleMap::kRadius; dx <= BattleMap::kRadius; ++dx) {
      const RangeCell* c = battle_->map->at(dx, dy);
      if (c && c->move > 0 && (dx != 0 || dy != 0)) ++n;
    }
  return n;
}

const std::string& EventScene::battle_help() const {
  static const std::string kEmpty;
  return battle_ ? battle_->help : kEmpty;
}

void EventScene::battle_set_unit_pos(int slot, int x, int y) {
  UnitRec& r = state_.units[static_cast<size_t>(slot)];
  r[4] = static_cast<int16_t>(x & 0xFFFF);
  r[5] = static_cast<int16_t>(static_cast<uint32_t>(x) >> 16);
  r[6] = static_cast<int16_t>(y & 0xFFFF);
  r[7] = static_cast<int16_t>(static_cast<uint32_t>(y) >> 16);
}

void EventScene::battle_hover(int x, int y) {
  if (!battle_) return;
  Battle& b = *battle_;
  b.mouse_x = x;
  b.mouse_y = y;
  if (b.menus.active()) {
    b.menus.hover(x, y);
    return;
  }
  if (b.modal()) return;
  if (b.dragging) {  // 끌기: 가운데 = 시작 가운데 + (시작 마우스 − 지금 마우스) (FUN_004114b8)
    set_center(b.drag_cx + (b.drag_mx - x), b.drag_cy + (b.drag_my - y));
    b.hover = false;
    return;
  }
  int cx = 0, cy = 0;
  if (!force_cell_) b.pad_cursor_on = false;  // 마우스·터치로 가리킴: 원본대로 범위 칸에서만 커서
  b.hover = screen_cell(x, y, cx, cy) && (b.stage == 0 || b.map->cursor(cx, cy) != CursorKind::None);
  b.hover_x = cx;
  b.hover_y = cy;
  if (b.stage == 2 && b.sel >= 0) {
    // 단계 2: 유닛 화면 위치(칸 위 0x30) 기준 사분면으로 방향 (위·왼쪽 w, 위·오른쪽 n, 아래·오른쪽 e, 아래·왼쪽 s)
    const UnitRec& u = state_.units[static_cast<size_t>(b.sel)];
    int ux, uy;
    cell_pos(unit_x(u), unit_y(u), ux, uy);
    const int dx = x - (ux - scroll_x_), dy = y - (uy - scroll_y_ - 0x30);
    const int d = dy < 0 ? (dx < 0 ? 2 : 3) : (dx >= 0 ? 1 : 0);
    battle_key_dir(d);
  }
}

void EventScene::battle_key_dir(int dir) {
  if (!battle_ || battle_->stage != 2 || battle_->sel < 0) return;
  Battle& b = *battle_;
  if (b.dir_choice == dir) return;
  b.dir_choice = dir;
  state_.units[static_cast<size_t>(b.sel)][uf::kDir] = static_cast<int16_t>(dir);
  battle_sync();
}

void EventScene::battle_click(int x, int y) {
  if (!battle_input_ready()) return;
  Battle& b = *battle_;
  int cx = 0, cy = 0;
  const bool on_cell = screen_cell(x, y, cx, cy);
  BattleMap& m = *b.map;
  // 행동이 되지 않은 왼쪽 클릭: 단계 0·1·3이면 맵 끌기 시작 (WM_LBUTTONDOWN, 커서 0x69)
  const auto drag = [&] {
    if (b.stage != 0 && b.stage != 1 && b.stage != 3) return;
    b.dragging = true;
    b.drag_cx = scroll_x_ + 0x140;
    b.drag_cy = scroll_y_ + 0xF0;
    b.drag_mx = x;
    b.drag_my = y;
    b.hover = false;
  };
  switch (b.stage) {
    case 0: {
      if (!on_cell) return drag();
      const int s = m.unit_at(cx, cy);
      if (s < 0) return drag();
      const UnitRec& u = state_.units[static_cast<size_t>(s)];
      if (u[uf::kAi] == 7) return drag();
      if (u[uf::kAi] != 0) {  // 적: 정보 창 (FUN_00444a8a)
        battle_open_unit_info(s);
        return;
      }
      b.sel = s;
      const bool moved = rec_i32(u, kMoved) != 0, acted = rec_i32(u, kActed) != 0, in = incap(u[uf::kStatus]);
      if ((moved || in) && (acted || in)) {
        battle_open_menu();
        return;
      }
      if ((!moved && !in) || m.build(s, 0) != 0) {
        battle_command(0x66);
        return;
      }
      m.clear();
      battle_open_menu();
      return;
    }
    case 1: {
      if (!on_cell || m.cursor(cx, cy) == CursorKind::None) return drag();
      UnitRec& u = state_.units[static_cast<size_t>(b.sel)];
      if (unit_x(u) == b.orig_x && unit_y(u) == b.orig_y) b.path = m.path(b.orig_x, b.orig_y);
      const int o = m.unit_at(cx, cy);
      if (o >= 0 && m.hostile(b.sel, o)) {  // 그 자리에서 공격
        b.stage = 0;
        m.clear();
        m.select_targets(cx, cy, 0);
        battle_set_unit_pos(b.sel, b.orig_x, b.orig_y);
        battle_command(0x69);
        return;
      }
      battle_set_unit_pos(b.sel, cx, cy);  // 임시로 옮김 (FUN_0044038d)
      if (o != b.sel) b.path = m.path(cx, cy);
      b.targets = m.build(b.sel, 0);
      battle_sync();
      battle_command((b.targets == 0 || o == b.sel) ? 0x68 : 0x67);
      return;
    }
    case 2: {
      if (b.dir_choice == 4) return;
      // 원본 단계 2 클릭: 유닛 스프라이트를 먼저 다시 만들고(FUN_0043e288) 원래 칸으로 되돌린 뒤 0x69(실행),
      // 마지막에 방향 워드만 바꾼다. 실행 뒤에 스프라이트를 다시 만들면 걷기 연출 중 숨긴 본 스프라이트가
      // 다시 보여 유닛이 둘로 그려진다
      battle_sync();
      b.stage = 0;
      battle_set_unit_pos(b.sel, b.orig_x, b.orig_y);
      UnitRec& u = state_.units[static_cast<size_t>(b.sel)];
      u[kMoved] = 1;
      u[kMoved + 1] = 0;
      const int dir = b.dir_choice;
      const int sel = b.sel;
      battle_command(0x69);
      state_.units[static_cast<size_t>(sel)][uf::kDir] = static_cast<int16_t>(dir);
      return;
    }
    case 3:
      if (on_cell && m.cursor(cx, cy) != CursorKind::None) battle_magic_confirm(cx, cy);
      else drag();
      return;
    case 4:
      if (on_cell && m.cursor(cx, cy) != CursorKind::None) {
        UnitRec& u = state_.units[static_cast<size_t>(b.sel)];
        b.path = m.path(unit_x(u), unit_y(u));
        m.select_targets(cx, cy, b.param);
        b.stage = 0;
        m.clear();
        take_item(state_, tables_, b.param - 1000, 1);  // FUN_0043e7f2(아이템, 1)
        battle_command(0x69);
      }
      return;
    default:
      return;
  }
}

void EventScene::battle_magic_confirm(int cx, int cy) {
  // LAB_004132dc: 이동 없이 (cx, cy)를 겨눈 마법의 대상을 고르고 "여기에서 마법을 씁니까?" 확인
  Battle& b = *battle_;
  BattleMap& m = *b.map;
  UnitRec& u = state_.units[static_cast<size_t>(b.sel)];
  b.path = m.path(unit_x(u), unit_y(u));
  b.dir_saved = u[uf::kDir];
  const int n = m.select_targets(cx, cy, b.param);
  b.stage = 0;
  // 원본: 대상 고르기(FUN_0042060c)가 효과 범위를 범위 표에 적고, 표는 확인 메뉴가 끝난 뒤에야 놓는다
  // (FUN_004153fe 뒤 FUN_00420464). 그동안 범위 칸(공격 ENEMY / 아군 FRIEND)이 보인다
  battle_sync();
  // 왼쪽 위 안내 "여기에서 마법을 씁니까?" + 커서 자리의 팝업 [마법1] / [마법2] (FUN_004153fe: 고를 때까지 다시 띄움)
  b.help = XS(0x00452D38u, 0x00449658u, 23);  // 여기에서 마법을 씁니까? (FT2 "겁니까?")
  std::vector<w32::MenuItem> items;
  if (n > 0) items.push_back({exetext::menu_item(4, 40024), 0x9C58});  // [마법1] 마법을 사용하다(&C) 40024
  else items.push_back({exetext::menu_item(5, 40027), 0x9C5B});  // [마법2] 마법을 사용할 상대가 없다 40027
  items.push_back({exetext::menu_item(4, 40025), 0x9C59});  // 취소하다(&A) 40025
  b.menu_kind = 3;
  b.menus.open(ui_, std::move(items), b.mouse_x, b.mouse_y, true);
}

void EventScene::battle_right_click(int x, int y) {
  if (!battle_input_ready()) return;
  Battle& b = *battle_;
  BattleMap& m = *b.map;
  switch (b.stage) {
    case 0: {
      int cx, cy;
      b.sel = -1;
      if (screen_cell(x, y, cx, cy)) {
        const int s = m.unit_at(cx, cy);
        if (s >= 0) b.sel = s;
      }
      battle_open_menu();
      return;
    }
    case 1: {
      m.clear();
      const UnitRec& u = state_.units[static_cast<size_t>(b.sel)];
      if (unit_x(u) == b.orig_x && unit_y(u) == b.orig_y) {
        b.stage = 0;
        b.help.clear();
      } else {
        battle_set_unit_pos(b.sel, b.orig_x, b.orig_y);
        battle_sync();
        battle_command(0x66);
      }
      return;
    }
    case 2:
      battle_set_unit_pos(b.sel, b.orig_x, b.orig_y);
      state_.units[static_cast<size_t>(b.sel)][uf::kDir] = static_cast<int16_t>(b.dir_saved);
      b.stage = 0;
      flash(0x20, 0x70, 100, 0, b.now);
      battle_sync();
      battle_command(0x66);
      return;
    case 3:
    case 4:
      b.stage = 0;
      m.clear();
      b.help.clear();
      battle_sync();
      return;
    default:
      return;
  }
}

void EventScene::battle_command(int command) {
  if (!battle_) return;
  Battle& b = *battle_;
  BattleMap& m = *b.map;
  const auto center_on = [this](int x, int y) {
    int sx, sy;
    cell_pos(x, y, sx, sy);
    set_center(sx, sy);
  };
  if (command == 0x66 || command == 0x67) {
    if (b.sel < 0) return;
    UnitRec& u = state_.units[static_cast<size_t>(b.sel)];
    if (command == 0x66) {
      if (rec_i32(u, kMoved) != 0 && rec_i32(u, kActed) != 0) return;
      b.targets = m.build(b.sel, 0);
      if (rec_i32(u, kMoved) != 0 && b.targets == 0) {
        m.clear();
        return;
      }
      center_on(unit_x(u), unit_y(u));
      b.orig_x = unit_x(u);
      b.orig_y = unit_y(u);
    }
    b.stage = 1;
    b.help.clear();
    if (rec_i32(u, kMoved) == 0) b.help = kMoveTo;
    if (b.targets > 0) {
      if (!b.help.empty()) b.help += std::string(" ") + kOr.c() + " ";
      b.help += kTarget;
    }
    b.help += kClickBlock;
    b.param = 0;
    return;
  }
  if (command == 0x68) {
    b.stage = 2;
    flash(0x20, 0x70, 0x50, 0, b.now);  // FUN_00408349: 맵 색 80%
    m.clear();
    {
      const UnitRec& u = state_.units[static_cast<size_t>(b.sel)];
      cell_screen(unit_x(u), unit_y(u), b.arrow_x, b.arrow_y);
      b.arrow_y -= 0x30;
    }
    b.help = XS(0x00452EA0u, 0x00449534u, 19, 23);  // 방향을 지정하십시오
    b.dir_saved = state_.units[static_cast<size_t>(b.sel)][uf::kDir];
    b.dir_choice = 4;
    return;
  }
  if (command == 0x69) {
    flash(0x20, 0x70, 100, 0, b.now);  // 맵 색 되돌림
    battle_exec();
    return;
  }
  if (command == 40032) {  // 클리어 조건 (0x9C60): 단계 0에서 글 상자 (클릭까지)
    if (b.stage != 0) return;
    const int st = state_.event_no;
    if (game_ == Game::FT1 && st >= 0 && st < 51) battle_banner(kClearCond[st].str(), 0);
    // FT2: FUN_00430750(0, DAT_004627e0) = op 3E가 남긴 목표 글 (세이브 +0x1B4). 없으면 빈 글 상자 대신 아무것도 안 함
    if (game_ == Game::FT2 && !state_.objective.empty()) battle_banner(state_.objective, 0);
    return;
  }
  if (command == 40028 || command == 40029) {  // 불러오기 (0x9C5C) / 저장하기 (0x9C5D): 단계 0에서 DIALOG 143
    if (b.stage != 0) return;
    battle_menu_close();
    battle_open_save_dialog(command == 40029);
    return;
  }
  if (debug_ && command == 40090) {  // 엔진 추가: 게임패드 커서 색 바꾸기 (설정에 저장)
    battle_menu_close();
    settings_.pad_cursor_green = !settings_.pad_cursor_green;
    if (on_settings) on_settings(settings_);
    return;
  }
  if (debug_ && (command == 40091 || command == 40092)) {  // 엔진 추가 치트: 아군 이동 2배 / 경험치 4배 (켜고 끔, 설정에 저장)
    battle_menu_close();
    bool& f = command == 40091 ? settings_.cheat_move2 : settings_.cheat_exp4;
    f = !f;
    apply_cheats();
    if (on_settings) on_settings(settings_);
    return;
  }
  if (debug_ && (command == 40022 || command == 40031 || command == 40020 || command == 40026 || command == 40021)) {
    battle_menu_close();
    if (command == 40022) {  // 0x9C56 무적!: 아군(0~9칸) 레벨 99 + 레벨업 1번, HP·MP 999, 경험치 9999, 능력치 999, 상태 0
      if (sound_) sound_->sound("levelup");
      for (int i = 0; i < 10; ++i) {
        UnitRec& u = state_.units[static_cast<size_t>(i)];
        if (u[uf::kId] == 0) continue;
        u[uf::kLevel] = 99;
        if (static_cast<size_t>(static_cast<uint16_t>(u[uf::kRace])) < tables_.races.size()) {
          level_up(u, tables_.races[static_cast<size_t>(static_cast<uint16_t>(u[uf::kRace]))], &state_.rng);
          learn_magic(u, tables_, game_);
        }
        u[uf::kMaxHp] = u[uf::kHp] = 999;
        u[uf::kMaxMp] = u[uf::kMp] = 999;
        if (game_ == Game::FT1 || u[uf::kStatus] != 9) u[uf::kStatus] = 0;  // FT2 (원본 0x9C56): 상태 9는 그대로
        u[uf::kExp] = 9999;
        for (int k = uf::kAtk; k <= uf::kAgi; ++k) u[static_cast<size_t>(k)] = 999;
      }
      battle_sync_records();
    } else if (command == 40031) {  // 0x9C5F 돈 소유!: 소지금 + 999999 (최대 999999)
      if (sound_) sound_->sound("levelup");
      state_.money = 999999;
    } else if (command == 40020) {  // 0x9C54 강제 클리어: 지금 이벤트 파일의 complete
      b.events.emplace_back(-1, "complete");
    } else if (command == 40026) {  // 0x9C5A 턴 회복: 모든 유닛의 이동·행동 표시를 지우고 자세를 다시 만든다
      if (sound_) sound_->sound("levelup");
      for (auto& u : state_.units) {
        if (u[uf::kId] == 0) continue;
        u[0x2E] = u[0x2F] = u[0x30] = u[0x31] = 0;
      }
      battle_sync();
    } else {  // 0x9C55 맵 정보 표시 (켜고 끔)
      map_info_ = !map_info_;
    }
    return;
  }
  if (command == 40030) {  // 전체 지도 (0x9C5E): 단계 0. 열려 있으면 닫음
    if (b.satellite) {
      b.satellite = false;
      return;
    }
    if (b.stage != 0) return;
    battle_menu_close();
    battle_open_satellite();
    return;
  }
  if (command == 40010) {  // 유니트 일람 (0x9C4A): 단계 0에서 DIALOG 107
    if (b.stage != 0) return;
    battle_menu_close();
    battle_open_unit_list();
    return;
  }
  if (command == 0x6B) {  // BGM 선택: 단계 0에서 DIALOG 160 (클리어 보너스)
    if (b.stage != 0) return;
    battle_menu_close();
    battle_open_bgm_select();
    return;
  }
  if (command == 40012) {  // 환경 설정 (0x9C4C): 단계 0에서 DIALOG 109
    if (b.stage != 0) return;
    battle_menu_close();
    battle_open_settings();
    return;
  }
  if (command == 0x9C49) {  // 턴 종료: 단계 0에서만, 확인 창 (DIALOG 126, DAT_00452e1c "*턴을 종료해도 됩니까？")
    if (b.stage != 0) return;
    battle_menu_close();
    b.confirm.open(XS(0x00452E1Cu, 0x00449590u, 23, 24).c(),
                   what_ok_ ? &what_icon_ : nullptr);
    b.confirm_command = 0x19C49;
    return;
  }
  if (command == 0x19C49) {
    battle_menu_close();
    b.stage = 0;
    b.sel = -1;
    b.help.clear();
    b.turn->begin_end_turn();  // 적 턴은 battle_turn_tick이 한 걸음씩 (적 행동마다 애니메이션)
    b.turn_running = true;
    return;
  }
  if (command == 0x9C58) {  // 마법 확인: MP −|소모| 후 실행
    battle_menu_close();
    m.clear();  // FUN_00420464: 효과 범위 표를 놓음
    UnitRec& u = state_.units[static_cast<size_t>(b.sel)];
    u[uf::kMp] = static_cast<int16_t>(
        u[uf::kMp] - std::abs(static_cast<int>(tables_.magic[static_cast<size_t>(b.param)][Magic::kMpCost])));
    battle_exec();
    return;
  }
  if (command == 0x9C59 || command == 0x9C5B) {  // 취소 / "상대가 없다": 방향을 되돌림
    battle_menu_close();
    m.clear();       // FUN_00420464: 효과 범위 표를 놓음
    b.help.clear();  // FUN_0044a6c9(DAT_00454730): 안내 글 층을 지움
    state_.units[static_cast<size_t>(b.sel)][uf::kDir] = static_cast<int16_t>(b.dir_saved);
    battle_sync();
    return;
  }
  if (command / 1000 == 5 && b.sel >= 0) {  // 마법
    b.param = command - 5000;
    b.targets = m.build(b.sel, b.param);
    const UnitRec& u = state_.units[static_cast<size_t>(b.sel)];
    center_on(unit_x(u), unit_y(u));
    b.stage = 3;
    const int area = tables_.magic[static_cast<size_t>(b.param)][Magic::kArea];
    if (area != 3 && area != 4) {
      b.help = XS(0x00452EB4u, 0x00449510u, 31, 33);  // 마법을 쓰는 장소를 지정하십시오 (FT2 "마법을 걸 장소를 지정해 주십시오.")
      return;
    }
    // 자기 중심 범위: 커서 판정 없이 유닛 칸으로 바로 실행 확인
    battle_magic_confirm(unit_x(u), unit_y(u));
    return;
  }
  if (command / 1000 == 6 && b.sel >= 0) {  // 아이템
    b.param = command - 5000;
    b.targets = m.build(b.sel, b.param);
    const UnitRec& u = state_.units[static_cast<size_t>(b.sel)];
    center_on(unit_x(u), unit_y(u));
    b.stage = 4;
    b.help = XS(0x00452ED4u, 0x004494F0u, 28, 29);  // 사용하는 상대를 지정하십시오 (FT2 "사용할 상대를 지정해 주십시오")
    return;
  }
}

void EventScene::battle_exec() {
  // 명령 0x69: 전투 대화(FUN_0042327a)를 확인하고 행동 실행(FUN_004233ba), 결과 처리
  Battle& b = *battle_;
  BattleMap& m = *b.map;
  b.help.clear();
  const int talk = m.battle_talk([this](int id) {
    char name[16];
    std::snprintf(name, sizeof name, "battle%02d", id);
    for (const auto& x : battle_->labels)
      if (iequal(x, name)) return true;
    return false;
  });
  if (talk >= 0) {  // 원본: 대화 이벤트를 시작하고 행동은 멈춤. 대화가 op 24(end_battle)로 끝나면 FUN_004233ba(−1)
    char name[16];
    std::snprintf(name, sizeof name, "battle%02d", talk);
    b.events.emplace_back(-1, name);
    b.exec_pending = true;
    // 이동 칸을 고를 때 장면 유닛만 목적지로 옮겨 두었다 (레코드는 원래 칸으로 되돌림). 이벤트 시작이 장면을
    // 레코드로 내보내므로 먼저 장면을 레코드에 맞춘다. 대화 뒤에는 원래 칸에서 경로대로 실행한다
    const UnitRec& u = state_.units[static_cast<size_t>(b.sel)];
    b.exec_x = unit_x(u);
    b.exec_y = unit_y(u);
    battle_sync();
    return;
  }
  battle_exec_action();
}

void EventScene::battle_exec_action() {
  Battle& b = *battle_;
  BattleMap& m = *b.map;
  // 애니메이션용으로 실행 전 상태를 기억 (공격 번호: 무기 +0x30, 돌격 준비(+0x64)면 6 — FUN_0042ea33)
  const UnitRec before = state_.units[static_cast<size_t>(b.sel)];
  const std::vector<int> path = b.path;
  const ActionOutcome oc = m.execute(b.param, b.path, state_.rng);
  b.path.clear();
  battle_sync_records();  // 원본은 계산 뒤 자세를 다시 만들지 않는다 (애니메이션이 끝난 뒤 결과 처리에서)
  // FUN_004233ba: 대상이 있거나 경로가 있으면 무기는 공격 애니메이션(모드 2), 마법·아이템은 마법 애니메이션(모드 3)
  // 환경 설정 '전투 애니메이션 않음 아군'이면 애니메이션 없이 결과 (FUN_004233ba 끝)
  if ((path.empty() && m.targets().empty()) || settings_.disable_battle_friend)
    battle_show_results(0, b.sel);
  else if (b.param != 0)
    battle_start_magic_anim(b.sel, before, magic_of_param(b.param), false);
  else if (!battle_start_attack_anim(b.sel, before, path, false, oc.charge))
    battle_show_results(0, b.sel);
}

void EventScene::battle_turn_tick() {
  Battle& b = *battle_;
  if (!b.turn_running || b.anim.active || b.magic.active || b.result.active || !b.events.empty() || b.event_running ||
      !b.banner.empty() || vm_.state() == EventVM::State::Running)
    return;
  for (int guard = 0; guard < 200; ++guard) {
    const BattleTurn::Step r = b.turn->step();
    if (r == BattleTurn::Step::Done) {
      b.turn_running = false;
      battle_sync();
      return;
    }
    if (r == BattleTurn::Step::EnemyActed) {
      const BattleMap::EnemyAction& act = b.turn->last_action();
      battle_sync_records();
      if ((act.path.empty() && b.map->targets().empty()) || settings_.disable_battle_enemy)
        battle_show_results(1, act.slot);
      else if (act.param != 0)
        battle_start_magic_anim(act.slot, act.before, magic_of_param(act.param), true);
      else if (!battle_start_attack_anim(act.slot, act.before, act.path, true, act.charge))
        battle_show_results(1, act.slot);
      return;  // 한 행동씩 (이벤트가 생겼으면 다음 걸음 전에 실행)
    }
    if (r == BattleTurn::Step::StatusResult) {  // 독 피해·회복 숫자
      battle_sync();
      battle_show_results(2, -1);
      return;
    }
    if (!b.events.empty()) {
      // 적 전투 대화(battleNN)가 행동 앞에 걸림: AI가 정한 방향(대상 쪽, select_targets)은 레코드에만 있다.
      // 이벤트 시작의 export_units가 장면 유닛의 옛 방향으로 덮어써, 대화 뒤 공격이 허공을 향했다 (원본은 레코드 하나)
      battle_sync_records();
      return;
    }
  }
}

void EventScene::battle_after_action(int slot) {
  battle_->turn->after_player_action(slot);
  battle_sync();
}

void EventScene::battle_open_menu() {
  // FUN_00414e44: 메뉴 103의 [맵] 앞에 (고른 아군이 있으면) 행동·마법 ▶·도구 ▶·구분선을 넣어 커서 자리에 띄움
  Battle& b = *battle_;
  b.menu_kind = 1;
  std::vector<w32::MenuItem> items;
  char line[128];
  if (b.sel >= 0 && units_[static_cast<size_t>(b.sel)]) {
    const UnitRec& u = state_.units[static_cast<size_t>(b.sel)];
    if (debug_ || (u[uf::kAi] == 0 && u[uf::kStatus] != 7)) {  // 디버그 모드면 적도
      const bool in = incap(u[uf::kStatus]);
      const bool acted = rec_i32(u, kActed) != 0;
      const std::string name = box_.unit_display_name(units_[static_cast<size_t>(b.sel)]->u);
      // "%s의 행동\t(HP:%d/%d)" 0x66, 이동함이거나 행동 불능이면 회색
      std::snprintf(line, sizeof line, XS(0x00452F3Cu, 0x004496A8u, 20), name.c_str(), u[uf::kHp], u[uf::kMaxHp]);
      items.push_back({line, 0x66, !(rec_i32(u, kMoved) != 0 || in)});
      // "%s의 마법/특기\t(MP:%d/%d)" ▶ 항목 "%s\tMP:%d" (5000 + 마법, MP가 모자라면 회색)
      w32::MenuItem magic;
      for (int i = 0; i < 10; ++i) {
        const int id = static_cast<uint16_t>(u[static_cast<size_t>(uf::kMagic0 + i)]);
        if (id == 0 || static_cast<size_t>(id) >= tables_.magic.size()) continue;
        const Magic& mg = tables_.magic[static_cast<size_t>(id)];
        const int cost = std::abs(static_cast<int>(mg[Magic::kMpCost]));
        std::snprintf(line, sizeof line, "%s\tMP:%d", mg.name.c_str(), cost);
        magic.sub.push_back({line, 5000 + id, u[uf::kMp] >= cost});
      }
      if (!magic.sub.empty()) {
        std::snprintf(line, sizeof line, XS(0x00452F20u, 0x004496C0u, 25), name.c_str(), u[uf::kMp], u[uf::kMaxMp]);
        magic.text = line;
        magic.popup = true;
        magic.enabled = !(acted || in || u[uf::kStatus] == 6);
        items.push_back(std::move(magic));
      }
      // "도구를 사용하다(&U)" ▶ 항목 "%s\t%3d개" (6000 + 아이템)
      w32::MenuItem tools;
      for (size_t i = 1; i < tables_.items.size(); ++i) {
        const int n = item_count(state_, static_cast<int>(i));
        if (n <= 0) continue;
        std::snprintf(line, sizeof line, XS(0x00452EF4u, 0x00449700u, 8), tables_.items[i].name.c_str(), n);
        tools.sub.push_back({line, 6000 + static_cast<int>(i)});
      }
      if (!tools.sub.empty()) {
        tools.text = XS(0x00452F00u, 0x004496ECu, 19);
        tools.popup = true;
        tools.enabled = !(acted || in);
        items.push_back(std::move(tools));
      }
      w32::MenuItem sep;
      sep.separator = true;
      items.push_back(sep);
    }
  }
  // 메뉴 103 [맵]. 아직 없는 기능은 회색 (docs/UI_PLAN.md)
  items.push_back({exetext::menu_item(0, 40010), 40010, true});    // 유니트 일람
  items.push_back({exetext::menu_item(0, 40030), 40030, true});              // 전체 지도
  items.push_back({exetext::menu_item(0, 40009), 0x9C49, true});                     // 턴 종료
  items.push_back({exetext::menu_item(0, 40003), 40003, false});  // 전 화면 표시
  items.push_back({exetext::menu_item(0, 40032), 40032, true});        // 클리어 조건
  {
    w32::MenuItem sep;
    sep.separator = true;
    items.push_back(sep);
    w32::MenuItem sys;
    sys.text = exetext::menu_popup(0, 40028);  // [시스템(&S)]
    sys.popup = true;
    sys.sub.push_back({exetext::menu_item(0, 40028), 40028, true});        // 불러오기
    sys.sub.push_back({exetext::menu_item(0, 40029), 40029, true});        // 저장하기
    w32::MenuItem s2;
    s2.separator = true;
    sys.sub.push_back(s2);
    sys.sub.push_back({exetext::menu_item(0, 40012), 40012, true});      // 환경 설정
    sys.sub.push_back({exetext::menu_item(0, 40004), 40004, false});   // 게임 종료
    items.push_back(std::move(sys));
    if (debug_) {  // 디버그 모드: 메뉴 103의 하위 3 [디버그]를 "디버그 모드(&D)"로 끝에 붙인다
      w32::MenuItem dbg;
      dbg.text = XS(0x00452F54u, 0x00449698u, 15);
      dbg.popup = true;
      // FT2 메뉴 103 [디버그]는 같은 명령 번호에 이름만 다르다 (무적(&I) / 무적!(&I)): 게임마다 그 exe에서
      dbg.sub.push_back({exetext::menu_item(3, 40022), 40022, true});  // 무적!
      dbg.sub.push_back({exetext::menu_item(3, 40031), 40031, true});  // 돈 소유!
      dbg.sub.push_back({exetext::menu_item(3, 40020), 40020, true});     // 강제 클리어
      dbg.sub.push_back({exetext::menu_item(3, 40026), 40026, true});               // 턴 회복
      w32::MenuItem info{exetext::menu_item(3, 40021), 40021, true};  // 맵 정보 표시
      info.checked = map_info_;
      dbg.sub.push_back(info);
      w32::MenuItem green{"\xC6\xD0\xB5\xE5 \xC4\xBF\xBC\xAD \xC3\xCA\xB7\xCF(&G)", 40090, true};  // 패드 커서 초록 (엔진 추가)
      green.checked = settings_.pad_cursor_green;
      dbg.sub.push_back(green);
      w32::MenuItem move2{"\xBE\xC6\xB1\xBA \xC0\xCC\xB5\xBF \xB0\xC5\xB8\xAE 2\xB9\xE8(&W)", 40091, true};  // 아군 이동 거리 2배
      move2.checked = settings_.cheat_move2;
      dbg.sub.push_back(move2);
      w32::MenuItem exp4{"\xB0\xE6\xC7\xE8\xC4\xA1 \xC8\xB9\xB5\xE6 4\xB9\xE8(&X)", 40092, true};  // 경험치 획득 4배
      exp4.checked = settings_.cheat_exp4;
      dbg.sub.push_back(exp4);
      items.push_back(std::move(dbg));
    }
    if (settings_.complete_flag) items.push_back({XS(0x00452F7Cu, 0x00449678u, 12).c(), 0x6B, true});  // BGM 선택 (CompleteFlag)
  }
  b.menus.open(ui_, std::move(items), b.mouse_x, b.mouse_y);
}

std::vector<EventScene::BattleMenuItem> EventScene::battle_menu() const {
  // 검증용: 가장 깊은 메뉴의 항목 (구분선은 명령 −1)
  std::vector<BattleMenuItem> out;
  const UiLayer* L = ui_layer();
  if (!L || !L->menus.active()) return out;
  for (const auto& it : L->menus.items())
    out.push_back({it.text, it.separator ? -1 : (it.popup ? 0 : it.command), it.enabled, it.popup ? 1 : 0});
  return out;
}


void EventScene::draw_banner(Surface8& screen, const std::string& text) {
  // FUN_00408c41: 글 상자. x = (640 − (길이 × 8 + 0x30)) / 2, y = 0xD2, 창 (길이 + 3) / 2 × 1칸, 글 (x+0x12, y+0x12)
  TextRenderer& tr = box_.text_renderer();
  const int len = static_cast<int>(text.size());
  const int w = len * 8 + 0x30;
  const int x = (0x280 - w) / 2, y = 0xD2;
  draw_window(screen, x, y, (len + 3) / 2, 1);
  tr.set(0x10, 0x1E, 1);
  tr.draw(screen, x + 0x12, y + 0x12, text);
}

void EventScene::battle_banner(const std::string& text, int seconds) {
  // FUN_00408c41(초, 글): 화면 가운데 글 상자, 초가 0이면 클릭까지
  battle_->banner = text;
  battle_->banner_seconds = seconds;
  battle_->banner_until = 0;
}

void EventScene::battle_menu_close() {
  if (!battle_) return;
  battle_->menus.close();
  battle_->menu_kind = 0;
}

void EventScene::battle_menu_command(int cmd) {
  // 팝업 메뉴에서 고른 명령 (WM_COMMAND)
  Battle& b = *battle_;
  const int kind = b.menu_kind;
  b.menu_kind = 0;
  if (kind == 4) {  // 유니트 일람 장비 메뉴
    unit_list_menu_command(cmd);
    return;
  }
  if (kind == 3) {  // 마법 확인: 40024만 실행, 나머지는 취소
    battle_command(cmd == 0x9C58 ? 0x9C58 : 0x9C59);
    return;
  }
  battle_command(cmd);
}

bool EventScene::battle_menu_pick_index(int index) {
  if (event_ui_open() && event_ui_.menus.active()) {  // FT2 상점에서 연 유니트 일람의 장비 메뉴
    const int cmd = event_ui_.menus.pick(index);
    if (cmd > 0) {
      event_ui_.menus.close();
      const int kind = event_ui_.menu_kind;
      event_ui_.menu_kind = 0;
      if (kind == 4) unit_list_menu_command(cmd);
    }
    return true;
  }
  if (!battle_ && town_.active && town_ui_.menus.active()) {  // FT2 마을 팝업 메뉴
    const int cmd = town_ui_.menus.pick(index);
    if (cmd > 0) {
      town_ui_.menus.close();
      town_command(cmd);
    }
    return true;
  }
  if (!battle_ || !battle_->menus.active()) return false;
  const int cmd = battle_->menus.pick(index);
  if (cmd > 0) battle_menu_command(cmd);
  return true;
}

void EventScene::battle_mouse_up(int x, int y, bool right) {
  if (!battle_ || !battle_->dragging) return;
  if (battle_swap_buttons()) right = !right;  // WM_RBUTTONUP → WM_LBUTTONUP
  if (right) return;
  Battle& b = *battle_;
  set_center(b.drag_cx + (b.drag_mx - x), b.drag_cy + (b.drag_my - y));  // WM_LBUTTONUP
  b.dragging = false;
  battle_hover(x, y);
}

void EventScene::battle_mouse(int x, int y, bool right, bool double_click) {
  if (!battle_) return;
  Battle& b = *battle_;
  b.mouse_x = x;
  b.mouse_y = y;
  if (!b.banner.empty()) {
    b.banner.clear();
    return;
  }
  if (b.result.active) {
    battle_dismiss();
    return;
  }
  if (b.confirm.active()) {  // 확인 창: 단추만 (밖은 무시)
    const int id = b.confirm.click(ui_, x, y);
    if (id != 0) battle_dialog_button(id);
    return;
  }
  if (b.satellite) {  // 모드 6 (FUN_00408e60): 지도 안 왼쪽 클릭 = 그 자리로 화면 이동 후 닫기, 오른쪽 = 닫기
    const Rect& r = b.satellite_rect;
    if (!right) {
      if (x < r.x || y < r.y || x >= r.x + r.w || y >= r.y + r.h) return;
      const MapImage& img = field_.map_image();
      set_center((x - r.x) * img.pixels.width() / r.w, (y - r.y) * img.pixels.height() / r.h);
    }
    b.satellite = false;
    return;
  }
  if (b.menus.active()) {  // TPM_RIGHTBUTTON: 오른쪽 단추로도 고른다 (대화상자 안의 메뉴도 위)
    const int cmd = b.menus.click(x, y);
    if (cmd > 0) {
      battle_menu_command(cmd);
    } else if (cmd < 0) {
      b.menu_kind = 0;  // 메뉴 밖 (닫힘)
    }
    return;
  }
  if (b.dialog.active()) {  // 대화상자 (모달): 맨 위 것만
    battle_dialog_event(b.top().click(x, y, double_click));
    return;
  }
  battle_hover(x, y);
  if (battle_swap_buttons()) right = !right;  // 환경 설정 ExchangeButton (창 프로시저 앞에서 메시지를 바꿈)
  if (right) battle_right_click(x, y);
  else battle_click(x, y);
}

void EventScene::battle_dismiss() {
  if (!battle_) return;
  battle_->banner.clear();
  if (battle_->result.active && battle_->result.stage == 8) battle_->result.close_at = 0;  // 경험치 창 닫기 (클릭)
}

void EventScene::battle_tick(uint32_t now) {
  if (!battle_) return;
  Battle& b = *battle_;
  b.now = now;
  if (b.banner.empty() && !b.banner_queue.empty()) {  // 다음 글 상자 (소리를 먼저)
    const auto [text, sound] = b.banner_queue.front();
    b.banner_queue.erase(b.banner_queue.begin());
    if (sound && sound_) sound_->sound(sound);
    battle_banner(text, 0);
  }
  if (!b.banner.empty() && b.banner_seconds > 0) {  // FUN_00408c41: 초가 지나거나 클릭
    if (b.banner_until == 0) b.banner_until = now + static_cast<uint32_t>(b.banner_seconds) * 1000;
    if (now >= b.banner_until) b.banner.clear();
  }
  // 범위 칸 색 돌리기 (FUN_00410ad8): 단계 1~4, 7에서 60ms마다 0xD0~0xD7, 0xD8~0xDF를 한 칸씩
  if (((b.stage >= 1 && b.stage <= 4) || b.menu_kind == 3) && !settings_.disable_palette_anime &&
      now >= b.pal_tick + 60) {
    for (int g = 0; g < 16; g += 8) {
      const Rgb last = b.range_pal[static_cast<size_t>(g + 7)];
      for (int i = g + 7; i > g; --i) b.range_pal[static_cast<size_t>(i)] = b.range_pal[static_cast<size_t>(i - 1)];
      b.range_pal[static_cast<size_t>(g)] = last;
    }
    Palette p = fader_.shown();
    for (int i = 0; i < 16; ++i) p[static_cast<size_t>(0xD0 + i)] = b.range_pal[static_cast<size_t>(i)];
    fader_.fade(&p, 0xD0, 0x10, 0, now);  // FUN_0044a4b4(DAT_00473f00, 0xD0, 0x10, 0, 0)
    b.pal_tick = now;
  }
  b.cursor.update(system_sheet_.tables, now);
  battle_anim_tick();
  battle_magic_tick(now);
  battle_result_tick(now);
  battle_turn_tick();
  // 전투 중 이벤트: 하나씩 실행하고, 끝나면 장면 유닛을 전투 상태로 되돌린다
  if (vm_.state() != EventVM::State::Running) {
    if (b.event_running) {
      // 이벤트 끝 (원본 op 0 처리): 스프라이트·종족 시트를 모두 풀고(FUN_0043ffd5) 돌아간 모드(필드)로 다시 만든다.
      // 시트를 풀지 않으면 이벤트 중 읽은 이벤트용 시트('v')로 필드 자세(COMPLETE 등)를 찾게 된다
      b.event_running = false;
      export_units();
      for (auto& [race, sheet] : race_sheets_) retired_sheets_.push_back(std::move(sheet));
      race_sheets_.clear();
      b.last_end_op = vm_.end_op();
      if (state_.event_no == 0) {
        // 게임 오버·엔딩 (FT1 이벤트 99 GAMEOVER 끝의 특수 1E, FT2 EVENT17 끝의 특수 14가 이벤트 번호를 0으로):
        // 주 루프(FT1 FUN_00417dd7, FT2 필드 모드 FUN_00408b30)가 이벤트 번호 0을 보고 불러오기 대화상자
        // (FT1 FUN_00444885(−1), FT2 FUN_0041e6c0(−1))를 연다 = 제목 화면. 전투는 버린다
        title_begin(now);
        return;
      }
      battle_sync();
      if (b.exec_pending) {  // 플레이어 행동 앞의 전투 대화가 끝남: op 24면 행동, 아니면 버림
        b.exec_pending = false;
        if (b.last_end_op == 0x24) {
          battle_set_unit_pos(b.sel, b.exec_x, b.exec_y);
          battle_sync();
          battle_exec_action();
        } else {
          b.sel = -1;
          b.stage = 0;
        }
        return;
      }
    }
    // FT2 이벤트 뒤 단계 5에서 사라지는 유닛: 사라질 때까지 기다렸다가 지운다 (단계 6·9)
    if (!b.late_fading.empty()) {
      for (int s : b.late_fading) {
        const Unit* su = units_[static_cast<size_t>(s)].get();
        if (su && su->main_fade.mode != 0) return;
      }
      const std::vector<int> done = std::move(b.late_fading);
      b.late_fading.clear();
      for (int s : done) battle_defeated_step9(s);
    }
    // 애니메이션·결과 표시(경험치 창)·글 상자가 모두 끝난 뒤 (원본은 결과 표시가 끝나야 단계 5 행동 뒤 처리로 간다)
    if (!b.events.empty() && !b.anim.active && !b.magic.active && !b.result.active && b.banner.empty() &&
        b.banner_queue.empty()) {
      const auto [ev, label] = b.events.front();
      b.events.erase(b.events.begin());
      if (std::getenv("FT_EVDBG")) std::fprintf(stderr, "EV %d %s\n", ev, label.c_str());  // 검증: 이벤트 순서
      if (!label.empty() && label[0] == '#') {
        battle_event_marker(label);
        return;
      }
      export_units();
      if (start(ev < 0 ? state_.event_no : ev, label)) b.event_running = true;
    }
  }
}

void EventScene::battle_add_sprites(std::vector<SpriteDraw>& sprites) {
  Battle& b = *battle_;
  BattleMap& m = *b.map;
  if (!system_sheet_.ok || vm_.state() == EventVM::State::Running) return;
  // 범위 칸: 커서 판정이 있는 칸마다 ENEMY / FRIEND 첫 그림 (FUN_00410907, 레이어 0 다음)
  if ((b.stage != 0 || b.menu_kind == 3) && m.allocated()) {  // 마법 확인 메뉴 중에는 효과 범위
    for (int dy = -BattleMap::kRadius; dy <= BattleMap::kRadius; ++dy)
      for (int dx = -BattleMap::kRadius; dx <= BattleMap::kRadius; ++dx) {
        const int x = m.area_x() + dx, y = m.area_y() + dy;
        const CursorKind k = m.cursor(x, y);
        if (k == CursorKind::None) continue;
        AnimPlayer* tile = k == CursorKind::Enemy ? &b.tile_enemy : &b.tile_friend;
        SpriteDraw d;
        d.depth = x + y;
        d.mode = 1;
        d.draw = [this, tile, x, y](Surface8& dst) {
          int sx, sy;
          cell_pos(x, y, sx, sy);
          return system_sheet_.sheet.draw_pose(dst, tile->pose(), tile->draw_flip(), sx + tile->disp_x() - scroll_x_,
                                               sy + tile->disp_y() - scroll_y_);
        };
        sprites.push_back(std::move(d));
      }
  }
  act_sprites(sprites);                   // 공격 배우 (자기 인스턴스)
  battle_magic_sprites(sprites, false);  // 마법 효과: F.EFFECT 종류 5, B.EFFECT 종류 3
  if (b.result.active && number_sheet_ && number_sheet_->ok) {
    // 결과 숫자: 유닛 칸 화면 위치 + (8 − 16 × 자리, −0x40), 종류 5 (FUN_00421e12)
    for (auto& p : b.result.pops) {
      if (!p.shown || p.slot < 0 || !units_[static_cast<size_t>(p.slot)]) continue;
      const Unit* u = units_[static_cast<size_t>(p.slot)].get();
      SpriteDraw d;
      d.depth = u->u.x + u->u.y;
      d.mode = 5;
      AnimPlayer* pl = &p.player;
      const int dx = p.dx;
      const int ux = u->u.x, uy = u->u.y;
      d.draw = [this, pl, dx, ux, uy](Surface8& dst) {
        int sx, sy;
        cell_screen(ux, uy, sx, sy);
        return number_sheet_->sheet.draw_pose(dst, pl->pose(), pl->draw_flip(), sx + 8 - dx * 0x10 + pl->disp_x(),
                                              sy - 0x40 + pl->disp_y());
      };
      sprites.push_back(std::move(d));
    }
  }
  // 칸 커서: 원본은 가리킨 칸이 범위 칸일 때만 (마우스 포인터가 따로 보임). 게임패드는 포인터가 없으므로
  // 패드 칸에 늘 그린다 (엔진 추가, docs/FT1_FIXES.md 2번). 설정 PadCursorGreen이면 초록으로 (3번)
  const bool pad = b.pad_cursor_on && b.pad_x >= 0;
  if ((pad || b.hover) && battle_input_ready() && !b.menus.active() && !b.modal()) {
    const int x = pad ? b.pad_x : b.hover_x, y = pad ? b.pad_y : b.hover_y;
    const bool green = pad && settings_.pad_cursor_green;
    SpriteDraw d;
    d.depth = x + y;
    d.mode = 1;
    d.draw = [this, x, y, green](Surface8& dst) {
      int sx, sy;
      cell_pos(x, y, sx, sy);
      AnimPlayer& c = battle_->cursor;
      const int px = sx + c.disp_x() - scroll_x_, py = sy + c.disp_y() - scroll_y_;
      if (!green) return system_sheet_.sheet.draw_pose(dst, c.pose(), c.draw_flip(), px, py);
      // 초록: 임시 서피스에 그린 뒤 밝기에 따라 Windows 정적 색 250(00FF00) / 2(008000)로 바꿔 찍는다
      constexpr uint8_t kKey = 1;  // 커서 그림에 없는 색 (정적 색 800000)
      Surface8 tmp(dst.width(), dst.height(), kKey);
      const Rect r = system_sheet_.sheet.draw_pose(tmp, c.pose(), c.draw_flip(), px, py);
      const int x0 = std::max(r.x, 0), y0 = std::max(r.y, 0);
      const int x1 = std::min(r.x + r.w, dst.width()), y1 = std::min(r.y + r.h, dst.height());
      for (int yy = y0; yy < y1; ++yy) {
        const uint8_t* s = tmp.row(yy);
        uint8_t* o = dst.row(yy);
        for (int xx = x0; xx < x1; ++xx) {
          if (s[xx] == kKey) continue;
          const Rgb& col = palette_out_[s[xx]];
          o[xx] = (col.r * 3 + col.g * 6 + col.b) >= 1000 ? 250 : 2;
        }
      }
      return r;
    };
    sprites.push_back(std::move(d));
  }
}

void EventScene::battle_draw_ui(Surface8& screen) {
  Battle& b = *battle_;
  battle_magic_overlay(screen);
  TextRenderer& tr = box_.text_renderer();
  if (!b.help.empty() && (!b.menus.active() || b.menu_kind == 3) && vm_.state() != EventVM::State::Running) {
    // FUN_00411a61(0, 0, 길이/2 + 1, 1) + FUN_00407b06(0x10, 0x14): 왼쪽 위 안내 글 (크기 16, 색 0x1E, 테두리)
    draw_window(screen, 0, 0, static_cast<int>(b.help.size()) / 2 + 1, 1);
    tr.set(0x10, 0x1E, 1);
    tr.draw(screen, 0x10, 0x14, b.help);
  }
  if (b.stage == 2 && system_sheet_.ok) {
    // 방향 화살표 (FUN_004125cf LAB_00413c22): 네 방향 모두, 고른 방향은 "S." 그림
    static const char* const kDir[4] = {"SOUTH", "EAST", "WEST", "NORTH"};
    for (int d = 0; d < 4; ++d) {
      const std::string name = std::string(d == b.dir_choice ? "S." : "") + "TURN_" + kDir[d];
      const int idx = system_sheet_.sheet.apd().find_anim(name);
      if (idx < 0) continue;
      AnimPlayer p;
      p.start(system_sheet_.tables, idx, kAnimStatic);
      system_sheet_.sheet.draw_pose(screen, p.pose(), p.draw_flip(), b.arrow_x + p.disp_x(), b.arrow_y + p.disp_y());
    }
  }
  if (!b.banner.empty()) draw_banner(screen, b.banner);
  const Battle::Result& r = b.result;
  if (map_info_ && b.hover) {
    // 디버그 맵 정보 (WM_MOUSEMOVE, DAT_0045286c): (0x10, 0x14) "X:%3d Y:%3d", (0x10, 0x28) "H:%3d L:%3d" (칸 높이, 지형),
    // (0x10, 0x3C) "Surface:%d" (원본 DirectDraw 서피스 수, 엔진은 읽은 시트 수). 크기 0x10, 색 0x1E, 테두리
    char t[48];
    const MapCell* c = field_.map().cell(b.hover_x, b.hover_y);
    tr.set(0x10, 0x1E, 1);
    std::snprintf(t, sizeof t, "X:%3d Y:%3d", b.hover_x, b.hover_y);
    tr.draw(screen, 0x10, 0x14, t);
    std::snprintf(t, sizeof t, "H:%3d L:%3d", c ? c->height : 0, c ? c->terrain : 0);
    tr.draw(screen, 0x10, 0x28, t);
    std::snprintf(t, sizeof t, "Surface:%d", static_cast<int>(race_sheets_.size() + object_sheets_.size()));
    tr.draw(screen, 0x10, 0x3C, t);
  }
  battle_draw_info(screen);
  battle_draw_dialog(screen);   // 대화상자 (저장·불러오기 …)
  b.menus.draw(screen, ui_);   // Win32 팝업 메뉴 (TrackPopupMenu)
  b.confirm.draw(screen, ui_);  // 확인 창 (DIALOG 126)
  if (r.active && r.exp_window) {
    // FUN_004231ef(160, 300): 창 0x13×4, "%3d포인트 경험치가 입수됐다", 올랐으면 "레벨 %d로 올랐다!"
    // FT2 FUN_00414b90: 같은 배치, 글은 "%3d포인트의 경험치를 얻었다.", "레벨%d(으)로 올랐다!"
    const int x = 0xA0, y = 0x12C;
    draw_window(screen, x, y, 0x13, 4);
    char text[80];
    std::snprintf(text, sizeof text, XS(0x00453FB0u, 0x0044A0B8u, 27, 28),
                  r.exp_total);  // %3d포인트 경험치가 입수됐다
    tr.set(0x10, 0x1E, 1);
    tr.draw(screen, x + 0x10, y + 0x14, text);
    if (r.lv_count > 0) {
      std::snprintf(text, sizeof text, XS(0x00453FCCu, 0x0044A0A0u, 17, 20), r.level + r.lv_count);  // 레벨 %d로 올랐다!
      tr.draw(screen, x + 0x10, y + 0x28, text);
    }
    if (wall_ok_) {  // 막대: WALL.BMP (0xA0,0xB0)~(0x136,0xC0) 바탕 두 칸, 채움 (0xA0,0xA0) 폭 = (경험치 % 100) × 3
      screen.blit(wall_.pixels, Rect{0xA0, 0xB0, 0x96, 0x10}, x + 0x14, y + 0x40, 5);
      screen.blit(wall_.pixels, Rect{0xA0, 0xB0, 0x96, 0x10}, x + 0xAA, y + 0x40, 5);
      const int fill = (r.exp_value % 100) * 3;
      if (fill > 0) screen.blit(wall_.pixels, Rect{0xA0, 0xA0, std::min(fill, 0x96), 0x10}, x + 0x14, y + 0x40, 5);
      if (fill > 0x96) screen.blit(wall_.pixels, Rect{0xA0, 0xA0, fill - 0x96, 0x10}, x + 0xAA, y + 0x40, 5);
    }
  }
}

void EventScene::battle_draw_info(Surface8& screen) {
  // FUN_0043e9d7: 커서 칸의 유닛 정보 (AI 7 제외). 마우스가 왼쪽 반(x < 0x141)이면 오른쪽(0x15C), 아니면 왼쪽(0)에
  Battle& b = *battle_;
  if (!b.hover || !battle_input_ready() || b.menus.active() || b.modal() || !b.help.empty()) return;
  const int s = b.map->unit_at(b.hover_x, b.hover_y);
  if (s < 0 || !units_[static_cast<size_t>(s)]) return;
  const UnitRec& r = state_.units[static_cast<size_t>(s)];
  if (r[uf::kAi] == 7) return;
  const int x0 = b.mouse_x < 0x141 ? 0x15C : 0;
  draw_window(screen, x0, 0x178, 0x10, 4);
  const int race = static_cast<uint16_t>(r[uf::kRace]);
  // FT1 FUN_0043e9d7은 종족 0x42·0x47·0x48의 그림을 뺀다. FT2(FUN_00419… 0x15C/0x1C8)는 빼지 않는다: FT2의 0x42는
  // 엔젤, 0x48은 앨비스(16일째)라 정보 창에 그림이 비었다 (3차 플레이 테스트 23번)
  if (game_ == Game::FT2 || (race != 0x42 && race != 0x47 && race != 0x48)) {
    // 레코드 사본을 방향 0(남)으로 다시 만든 본 스프라이트의 지금 그림을 (x0+0x30, 0x1C8)에
    Unit tmp;
    set_record(tmp, r);
    tmp.u.dir = 0;
    rebuild_sprite(tmp, false);
    if (drawable(tmp)) {
      // FT2 FUN_0042f030(…, 자름 (0, 0xF0)–(0x280, 0x1E0)): 화면 아래 절반만. 큰 그림(세라프 등)이 창 위로 넘치지 않게
      Surface8 top;
      if (game_ == Game::FT2) {
        top = Surface8(screen.width(), 0xF0, 0);
        top.blit(screen, Rect{0, 0, screen.width(), 0xF0}, 0, 0);
      }
      tmp.sheet->sheet.draw_pose(screen, tmp.player.pose(), tmp.player.draw_flip(), x0 + 0x30 + tmp.player.disp_x(),
                                 0x1C8 + tmp.player.disp_y());
      if (game_ == Game::FT2) screen.blit(top, Rect{0, 0, top.width(), top.height()}, 0, 0);
    }
  }
  TextRenderer& tr = box_.text_renderer();
  tr.set(0x10, 0x1E, 1);
  char line[64];
  std::snprintf(line, sizeof line, "%-14s", box_.unit_display_name(units_[static_cast<size_t>(s)]->u).c_str());
  tr.draw(screen, x0 + 0x58, 400, line);
  // 상태 이름 (PTR_DAT_004534f0)
  static const ExeStr kStatus[11] = {XS(0x00453A1Cu, 0x00449E98u, 4), XS(0x00453A24u, 0x00449E90u, 4), XS(0x00453A2Cu, 0x00449E8Cu, 2), XS(0x00453A30u, 0x00449E88u, 2),
                                          XS(0x00453A34u, 0x00449E80u, 4), XS(0x00453A3Cu, 0x00449E78u, 4), XS(0x00453A44u, 0x00449E70u, 4),
                                          XS(0x00453A4Cu, 0x00449E68u, 4), XS(0x00453A54u, 0x00449E60u, 4), "", ""};
  const int st = static_cast<uint16_t>(r[uf::kStatus]);
  tr.draw(screen, x0 + 0xE8, 400, st < 11 ? kStatus[st].c() : "");
  // HP·MP 막대: WALL.BMP (최대 = (0,0xC0)/(0xA0,0xB0), 지금 = (0,0xB0)/(0xA0,0xA0), 폭 최대 0x96), 글 오른쪽 끝 + (0, 2)
  // FT2 FUN_00419c..(0x1A4/0x1B8): MP 글은 x0+0x53 (HP보다 5px 왼쪽, "M"이 "H"보다 넓어 막대 시작이 맞음), 막대 최대 0x82.
  // 엔진 글꼴은 두 글자 폭 차이가 원본과 달라, FT2는 MP 막대를 HP 막대와 같은 x에서 시작한다 (엔진 보정, 2차 17번)
  const bool ft2 = game_ == Game::FT2;
  const int cap = ft2 ? 0x82 : 0x96;
  int hp_bx = -1;
  const auto bar = [&](int lx, int y, const char* label, int sx_max, int sy_max, int sx_cur, int sy_cur, int vmax, int vcur) {
    const Rect lr = tr.draw(screen, lx, y, label);
    if (!wall_ok_) return;
    int bx = lr.x + lr.w;
    if (ft2) {
      if (hp_bx < 0) hp_bx = bx;
      else bx = hp_bx;
    }
    const int by = lr.y + 2;
    const int wm = std::min(std::max(vmax, 0), cap), wc = std::min(std::max(vcur, 0), cap);
    if (wm > 0) screen.blit(wall_.pixels, Rect{sx_max, sy_max, wm, 0x10}, bx, by, 5);
    if (wc > 0) screen.blit(wall_.pixels, Rect{sx_cur, sy_cur, wc, 0x10}, bx, by, 5);
  };
  bar(x0 + 0x58, 0x1A4, "HP", 0, 0xC0, 0, 0xB0, r[uf::kMaxHp], r[uf::kHp]);
  bar(x0 + (ft2 ? 0x53 : 0x58), 0x1B8, "MP", 0xA0, 0xB0, 0xA0, 0xA0, r[uf::kMaxMp], r[uf::kMp]);
}

void EventScene::draw_window(Surface8& screen, int x, int y, int w, int h) {
  // FUN_00411a61: system.apd 포즈 2·5·6 (위), 3·0x12·7 (가운데 h줄), 4·9·8 (아래), 16px 칸, (x+2, y+2)부터
  if (!system_sheet_.ok) return;
  const SpriteSheet& sh = system_sheet_.sheet;
  const int x0 = x + 2;
  int yy = y + 2;
  const auto row = [&](int left, int mid, int right) {
    sh.draw_pose(screen, left, 0, x0, yy);
    int xx = x0;
    for (int i = 0; i < w; ++i) {
      xx += 0x10;
      sh.draw_pose(screen, mid, 0, xx, yy);
    }
    sh.draw_pose(screen, right, 0, xx + 0x10, yy);
  };
  row(2, 5, 6);
  for (int r = 0; r < h; ++r) {
    yy += 0x10;
    row(3, 0x12, 7);
  }
  yy += 0x10;
  row(4, 9, 8);
}

void EventScene::battle_show_results(int kind, int slot) {
  // FUN_00421e12: 대상 목록의 결과를 숫자 스프라이트로. 피해 B_POP_n(양수), 회복 POP_n, 결과 코드는 이름
  Battle& b = *battle_;
  Battle::Result& r = b.result;
  r = Battle::Result{};
  r.kind = kind;
  r.slot = slot;
  if (!b.map->show_results()) {
    battle_result_finish();
    return;
  }
  r.active = true;
  r.t0 = b.now;
  const AnimTables* tabs = number_sheet_ && number_sheet_->ok ? &number_sheet_->tables : nullptr;
  for (const TargetEntry& e : b.map->targets()) {
    if (e.slot < 0) continue;
    const auto add = [&](int dx, const std::string& name) {
      Battle::Pop p;
      p.slot = e.slot;
      p.dx = dx;
      const int idx = tabs ? number_sheet_->sheet.apd().find_anim(name) : -1;
      if (idx < 0) return;
      p.player.start(*tabs, idx, kAnimStatic);
      if (dx == 0) {  // 일의 자리는 바로 (FUN_0040cf2d(…, 1))
        p.player.start(*tabs, idx, kAnimPlay);
        p.shown = true;
      }
      r.pops.push_back(std::move(p));
    };
    int v = e.result;
    if (v < 90000) {
      const std::string prefix = v < 1 ? "" : "B_";
      v = std::abs(v);
      for (int d = 0; d < 3; ++d) {
        if (d == 0 || v % 10 > 0 || v / 10 > 0) add(d, prefix + "POP_" + std::to_string(v % 10));
        v /= 10;
      }
    } else {
      static const char* const kCode[] = {"STR_UP!", "DEF_UP!", "WIS_UP!", "MGR_UP!", "AGR_UP!",
                                          "MISS!",   "WELL",    "HP_UP!",  "MP_UP!",
                                          "FLY_HIGH!", "LANDING!"};  // FT2 FUN_00413c90: 90010 띄우기, 90011 내려옴
      if (v >= 90001 && v <= (game_ == Game::FT2 ? 90011 : 90009)) add(0, kCode[v - 90001]);
    }
  }
}

void EventScene::battle_result_tick(uint32_t now) {
  Battle& b = *battle_;
  Battle::Result& r = b.result;
  if (!r.active) return;
  if (number_sheet_ && number_sheet_->ok)
    for (auto& p : r.pops)
      if (p.shown) p.player.update(number_sheet_->tables, now);
  switch (r.stage) {
    case 0:
    case 1:  // 100ms마다 다음 자리 (FUN_004223ca 기본 단계)
      if (now - r.t0 > 99) {
        ++r.stage;
        for (auto& p : r.pops)
          if (p.dx == r.stage && !p.shown) {
            p.player.start(number_sheet_->tables, p.player.anim(), kAnimPlay);
            p.shown = true;
          }
        r.t0 = now;
      }
      return;
    case 2:  // 숫자 애니메이션이 끝날 때까지
      for (const auto& p : r.pops)
        if (p.shown && p.player.active()) return;
      r.stage = 3;
      r.t0 = now;
      return;
    case 3:  // 1초 뒤 숫자를 지움
      if (now - r.t0 < 1000) return;
      r.pops.clear();
      r.stage = 4;
      return;
    case 4: {  // HP 0인 적: ID 10이나 30 초과면 사라지는 효과 (FUN_0040d6de(…, 8, 100, 1, 1))
      for (const TargetEntry& e : b.map->targets()) {
        if (e.slot < 0) continue;
        const UnitRec& u = state_.units[static_cast<size_t>(e.slot)];
        if (u[uf::kAi] == 0 || u[uf::kHp] != 0) continue;
        if (u[uf::kId] == (game_ == Game::FT2 ? 8 : 10) || static_cast<uint16_t>(u[uf::kId]) > 0x1E) {
          if (Unit* su = units_[static_cast<size_t>(e.slot)].get()) {
            su->main_fade.start(8, 100, true, now);
            su->shadow_fade.start(8, 100, true, now);
            r.fading.push_back(e.slot);
          }
        }
      }
      r.stage = 5;
      return;
    }
    case 5:  // 사라질 때까지
      for (int s : r.fading) {
        const Unit* su = units_[static_cast<size_t>(s)].get();
        if (su && su->main_fade.mode != 0) return;
      }
      battle_result_finish();
      return;
    case 7: {  // 경험치 창: 20ms마다 남은 양/100(최소 1)씩 (FUN_004223ca 단계 7)
      if (now - r.exp_tick < 0x14) return;
      r.exp_tick = now;
      int step = r.exp_remain / 100;
      if (step < 2) step = 1;
      if (r.exp_remain < 0) {
        r.stage = 8;  // FUN_00408c41(4): 4초 또는 클릭
        r.close_at = now + 4000;
        return;
      }
      r.exp_remain -= step;
      if (r.exp_remain < 0) return;
      r.exp_value = std::min(r.exp_value + step, 9899);
      if ((r.level + r.lv_count) * 100 <= r.exp_value) {
        ++r.lv_count;
        if (sound_) sound_->voice("levelup");  // DAT_004621d8: 따로 만든 버퍼 (FUN_00436610)
      }
      // DAT_004621a0: meter 버퍼 (창을 열 때 FUN_00436afa, 볼륨 −800 = FUN_0043692b). 레벨업 소리와 따로 겹쳐 난다
      if (sound_) sound_->voice("meter", -800);
      return;
    }
    case 8:
      if (now >= r.close_at) r.active = false;
      return;
    default:
      return;
  }
}

void EventScene::battle_result_finish() {
  // 행동 뒤 처리 (계산은 BattleTurn): 플레이어 행동이면 보물 줍기까지, 끝나면 경험치 창
  Battle& b = *battle_;
  Battle::Result& r = b.result;
  int exp_before = 0, level_before = 0;
  const bool ally_actor = r.slot >= 0 && r.kind != 2 && state_.units[static_cast<size_t>(r.slot)][uf::kAi] == 0;
  if (r.slot >= 0) {
    exp_before = state_.units[static_cast<size_t>(r.slot)][uf::kExp];
    level_before = state_.units[static_cast<size_t>(r.slot)][uf::kLevel];
  }
  if (r.kind == 0) b.turn->after_player_action(r.slot);
  else b.turn->finish_action();
  battle_sync();
  const ResolveOutcome& o = b.turn->last_resolve();
  r.active = false;
  if (ally_actor && o.exp > 0) {
    // 경험치 창은 BEAT/AFTER 이벤트 뒤, GAMEOVER·COMPLETE 판정 앞 (원본 단계 3 → 5~7 → 8)
    b.pending_exp = Battle::PendingExp{r.slot, o.exp, exp_before, level_before};
    // FT2: 레벨업 대사(이벤트 0 levelupNN)는 경험치 창 뒤 (FUN_00413fe0 단계 8 → 9)
    auto it = b.events.end();
    for (auto i = b.events.begin(); i != b.events.end(); ++i)
      if (i->second == "#final" || (i->first == 0 && i->second.rfind("levelup", 0) == 0)) {
        it = i;
        break;
      }
    b.events.insert(it, {-3, "#exp"});
  }
}

void EventScene::battle_debug_place(int slot, int x, int y) {
  if (!battle_ || slot < 0 || slot >= 50) return;
  UnitRec& u = state_.units[static_cast<size_t>(slot)];
  u[4] = static_cast<int16_t>(x);  // i32 x (워드 4·5), y (워드 6·7)
  u[5] = 0;
  u[6] = static_cast<int16_t>(y);
  u[7] = 0;
  battle_sync();
}

void EventScene::battle_debug_defeat() {
  if (!battle_) return;
  for (int i = 0; i < 10; ++i) {
    UnitRec& u = state_.units[static_cast<size_t>(i)];
    if (u[uf::kId] == 0) continue;
    u[uf::kHp] = 0;
    u[uf::kStatus] = 1;
  }
  battle_sync();
  battle_->events.emplace_back(-2, "#final");
}

void EventScene::battle_event_marker(const std::string& marker) {
  Battle& b = *battle_;
  if ((marker == "#exp" || marker == "#final") && game_ == Game::FT2 && !b.bevt_targets.empty()) {
    // 단계 5는 경험치 창(단계 7) 앞: 결과 이벤트 뒤 첫 표시에서
    // FT2 FUN_00413fe0: 결과 이벤트(단계 4) 뒤 단계 5에서 HP 0인 적을 기절로 다시 만들고, 번호 8이나 30 초과면 동작을
    // 재생하며 사라지게 한다 (FUN_0042e0f0(…, 1), FUN_0042e3e0(…, 8, 100)). 단계 9에서 보물(워드 14·15)이 있으면 보물
    // 상자, 없으면 번호 8·30 초과만 지운다. 번호 8인 적은 이벤트가 없어 엔진이 결과 계산에서 처리했다 (BattleMap::resolve).
    // EVENT11 beat24: 돗펠원화가 특수 2A로 종족 0x40, 특수 11로 번호 8 → 녹는 DOWN_DAMAGE P0~16을 재생하며 사라짐
    export_units();
    for (int s : b.bevt_targets) {
      const UnitRec& r = state_.units[static_cast<size_t>(s)];
      Unit* u = units_[static_cast<size_t>(s)].get();
      if (!u || r[uf::kAi] == 0 || r[uf::kHp] != 0 || r[uf::kStatus] != 1) continue;
      if (std::find(b.late_fading.begin(), b.late_fading.end(), s) != b.late_fading.end()) continue;
      if (r[uf::kId] == 8 || static_cast<uint16_t>(r[uf::kId]) > 0x1E) {
        rebuild_sprite(*u, false);
        u->player.resume();
        u->main_fade.start(8, 100, true, b.now);
        u->shadow_fade.start(8, 100, true, b.now);
        b.late_fading.push_back(s);
      } else {
        battle_defeated_step9(s);
      }
    }
    b.bevt_targets.clear();
    if (!b.late_fading.empty()) {
      b.events.insert(b.events.begin(), {marker == "#exp" ? -3 : -2, marker});  // 사라진 뒤 경험치 창·판정
      return;
    }
  }
  if (marker == "#exp") {
    const Battle::PendingExp& p = b.pending_exp;
    Battle::Result& r = b.result;
    r.active = true;
    r.slot = p.slot;
    r.exp_window = true;
    r.stage = 7;
    r.exp_total = p.exp;
    r.exp_remain = p.exp;
    r.exp_value = p.exp_before;
    r.level = p.level_before;
    r.lv_count = 0;
    r.exp_tick = b.now;
    return;
  }
  if (marker.rfind("#bevt ", 0) == 0) {  // FT2 결과 이벤트의 대상·행동자 (FUN_00413fe0 단계 4)
    std::sscanf(marker.c_str() + 6, "%d %d", &bevt_target_, &bevt_actor_);
    if (bevt_target_ >= 0) b.bevt_targets.push_back(bevt_target_);
    return;
  }
  if (marker == "#final") {
    // 단계 8: 이벤트가 바꾼 상태로 판정. GAMEOVER를 시작했으면 COMPLETE는 시작하지 않는다 (FUN_0042f0a0)
    bool game_over = false, complete = false;
    b.map->check_end(game_over, complete);
    if (game_over) {
      b.turn->set_game_over();
      b.events.emplace_back(game_ == Game::FT2 ? 0 : 99, "GAMEOVER");  // FT2 FUN_00413fe0 단계 10: 이벤트 0번 파일
    } else if (complete) {
      b.events.emplace_back(-1, "COMPLETE");
    }
  }
}

}  // namespace ft
