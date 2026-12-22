#include "game/battle.h"
#include "game/exetext.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>

namespace ft {

namespace {
// 유닛 레코드 바이트 오프셋 → i16 인덱스
constexpr int kMovedFlag = 0x2E;   // +0x5C (i32): 이동함
constexpr int kActedFlag = 0x30;   // +0x60 (i32): 행동함
constexpr int kCounter32 = 0x34;   // +0x68 (i32): 상태이상 지속 카운터
int32_t i32(const UnitRec& u, int w) {
  return static_cast<int32_t>(static_cast<uint16_t>(u[static_cast<size_t>(w)]) |
                              (static_cast<uint32_t>(static_cast<uint16_t>(u[static_cast<size_t>(w + 1)])) << 16));
}
bool incapacitated_move(int status) {  // 이동·지역 통제에서 빼는 상태 (기절·석화·냉동·수면·마비)
  return status == 1 || status == 4 || status == 5 || status == 3 || status == 8;
}
// 아이템 열 (+0x2A 최소 사거리, +0x2C 최대 사거리, +0x32 공격 방식)
constexpr Item::Col kRangeMin = Item::kC11;
constexpr Item::Col kRangeMax = Item::kRange;
constexpr Item::Col kAttackType = Item::kC15;
}  // namespace

const Race* BattleMap::race_of(const UnitRec& u) const {
  const size_t r = static_cast<uint16_t>(u[uf::kRace]);
  return r < t_.races.size() ? &t_.races[r] : nullptr;
}

const Item* BattleMap::item(int id) const {
  const size_t i = static_cast<uint16_t>(id);
  return i < t_.items.size() ? &t_.items[i] : nullptr;
}

int BattleMap::height(int x, int y) const {
  const MapCell* c = cell(x, y);
  return c ? c->height : 0;
}

bool BattleMap::step(int& x, int& y, int dir) const {
  switch (dir) {
    case 0: ++y; break;
    case 1: ++x; break;
    case 2: --x; break;
    case 3: --y; break;
    default: break;
  }
  const MapCell* c = cell(x, y);
  if (!c || c->flag_a != 0) return false;
  // FUN_00411569: 칸 → 맵 이미지 좌표 (높이 반영)
  const int sx = (x - y) * 0x20 + map_.origin_x();
  const int sy = (x + y) * 0x10 + map_.origin_y() - c->height * 8;
  return !(sx < 0x10 || sy < 8 || sx >= map_.pixel_width() - 0x10 || sy >= map_.pixel_height() - 8);
}

int BattleMap::unit_at(int x, int y) const {
  for (int i = 0; i < kUnits; ++i) {
    const UnitRec& u = units_[static_cast<size_t>(i)];
    if (present(u) && unit_x(u) == x && unit_y(u) == y) return i;
  }
  return -1;
}

int BattleMap::move_cost(const UnitRec& u, int x, int y) const {
  const MapCell* c = cell(x, y);
  if (!c) return 99;
  int terrain = c->flag_b == 0 ? c->terrain : 0;
  const int o = unit_at(x, y);
  if (o >= 0 && units_[static_cast<size_t>(o)][uf::kAi] != 7) terrain = 0;  // 유닛이 있는 칸은 지형 0 비용
  if (c->flag_a != 0) return 99;
  const Race* r = race_of(u);
  if (!r) return 0;
  // 원본은 terrain(u8)을 그대로 인덱스로 쓴다. 표 밖이면 다음 열을 읽지만 지형은 0~7뿐
  const int col = Race::kMoveCost0 + terrain;
  int cost = col < Race::kCount ? static_cast<uint16_t>(r->v[static_cast<size_t>(col)]) : 0;
  if (game == Game::FT2) {  // FUN_0041a120: 지형 0이면 LEVITATE 장비는 지형 1 비용, 상태 열 10인 장비는 1 덜
    if (terrain == 0 && has_item_status(u, 0xB)) cost = static_cast<uint16_t>((*r)[static_cast<Race::Col>(Race::kMoveCost0 + 1)]);
    if (has_item_status(u, 10)) cost = static_cast<uint16_t>(cost - 1);
  }
  // 치트 "아군 이동 거리 2배": 비용 절반 (올림, 못 가는 99는 그대로). 범위 표가 반경 10칸이라 그 이상은 못 감
  if (cheat_move2 && u[uf::kAi] == 0 && cost > 0 && cost < 99) return (cost + 1) / 2;
  return cost;
}

bool BattleMap::hostile(int a, int b) const {
  if (a == b) return false;
  const UnitRec& ua = units_[static_cast<size_t>(a)];
  const UnitRec& ub = units_[static_cast<size_t>(b)];
  if (ua[uf::kAi] == 7 || ub[uf::kAi] == 7 || ua[uf::kAi] == 1 || ub[uf::kAi] == 1) return false;
  return ((ub[uf::kAi] != 0) != (ua[uf::kAi] != 0)) != (ua[uf::kStatus] == 7);
}

bool BattleMap::zone_of_control(int slot, int x, int y) const {
  const UnitRec& u = units_[static_cast<size_t>(slot)];
  const Race* r = race_of(u);
  if (!r || (*r)[Race::kMoveCost0] != 99) return false;
  if (ignores_height(u)) return false;  // FT2 FUN_00413a40: LEVITATE도 영향 없음
  for (int d = 0; d < 4; ++d) {
    int nx = x, ny = y;
    if (!step(nx, ny, d)) continue;
    const int o = unit_at(nx, ny);
    if (o < 0) continue;
    const UnitRec& e = units_[static_cast<size_t>(o)];
    if (e[uf::kAi] == 7) continue;
    if (std::abs(height(x, y) - height(nx, ny)) < 8 && !incapacitated_move(e[uf::kStatus]) && hostile(slot, o))
      return true;
  }
  return false;
}

RangeCell* BattleMap::at(int dx, int dy) {
  if (!allocated_ || dx < -kRadius || dy < -kRadius || dx > kRadius || dy > kRadius) return nullptr;
  return &grid_[static_cast<size_t>((dy + kRadius) * kSize + dx + kRadius)];
}

const RangeCell* BattleMap::at(int dx, int dy) const { return const_cast<BattleMap*>(this)->at(dx, dy); }

void BattleMap::flood(int dx, int dy) {
  const UnitRec& u = units_[static_cast<size_t>(slot_)];
  const Race* r = race_of(u);
  RangeCell* here = at(dx, dy);
  const int cur = here->move;
  const int ux = unit_x(u), uy = unit_y(u);
  if (cur != 0x1E && zone_of_control(slot_, ux + dx, uy + dy)) {
    here->move = 1;  // 적과 맞닿은 칸에서는 멈춘다
    return;
  }
  const int h = height(ux + dx, uy + dy);
  const bool free_h = ignores_height(u);
  const int climb = free_h ? 99 : r ? static_cast<uint16_t>((*r)[Race::kClimb]) : 0;
  const int descend = free_h ? 99 : r ? static_cast<uint16_t>((*r)[Race::kDescend]) : 0;
  for (int d = 0; d < 4; ++d) {
    int nx = ux + dx, ny = uy + dy;
    if (!step(nx, ny, d)) continue;
    RangeCell* g = at(nx - ux, ny - uy);
    if (!g) continue;
    const int nh = height(nx, ny);
    if (nh - h > climb || h - nh > descend) continue;
    int v = cur - move_cost(u, nx, ny);
    if (static_cast<int>(g->move) < v) {
      if (v < 2) v = 1;
      g->move = static_cast<uint16_t>(v);
      if (v > 1) flood(nx - ux, ny - uy);
    }
  }
}

bool BattleMap::has_item_status(const UnitRec& u, int status) const {
  // FT2 FUN_00419b40(유닛, n): 장비 4칸 중 아이템 표 상태 열(+0x34)이 n인 것
  for (const size_t w : {size_t(uf::kWeapon), size_t(uf::kArmor), size_t(uf::kEquip1), size_t(uf::kEquip2)}) {
    const Item* it = item(u[w]);
    if (it && (*it)[Item::kStatus] == status) return true;
  }
  return false;
}

bool BattleMap::ignores_height(const UnitRec& u) const {
  if (game != Game::FT2) return false;
  const Race* r = race_of(u);
  if (r && (*r)[Race::kMoveCost0] != 99) return true;
  return u[uf::kStatus] == 0xB || has_item_status(u, 0xB);
}

int BattleMap::build(int slot, int param) {
  const bool had = allocated_;
  targets_.clear();  // 원본: DAT_004621b8 = 0
  grid_.fill(RangeCell{});
  allocated_ = true;
  slot_ = slot;
  const UnitRec& u = units_[static_cast<size_t>(slot)];
  ox_ = ax_ = unit_x(u);
  oy_ = ay_ = unit_y(u);
  int count = 0;
  if (param == 0) {
    at(0, 0)->move = 0x1E;
    // FT2 FUN_00413300: 상태 9도 움직이지 않는다
    if (u[uf::kAi] != 3 && i32(u, kMovedFlag) == 0 && !incapacitated_move(u[uf::kStatus]) &&
        !(game == Game::FT2 && u[uf::kStatus] == 9) && !had)
      flood(0, 0);
    if (i32(u, kActedFlag) == 0) {
      // 무기 사거리 안의 적 (FUN_0043f1b3(7): 칸 번호 순서). 공격 방식 3(활)이 아니면 높이 차 4 초과인
      // 유닛을 만나는 순간 나머지를 보지 않는다 (원본 그대로)
      const Item* w = item(u[uf::kWeapon]);
      const int lo = w ? static_cast<uint16_t>((*w)[kRangeMin]) : 0;
      const int hi = w ? static_cast<uint16_t>((*w)[kRangeMax]) : 0;
      const int type = w ? static_cast<uint16_t>((*w)[kAttackType]) : 0;
      for (int i = 0; i < kUnits; ++i) {
        const UnitRec& e = units_[static_cast<size_t>(i)];
        if (!present(e)) continue;
        const int ex = unit_x(e), ey = unit_y(e);
        const int dist = std::abs(ex - ox_) + std::abs(ey - oy_);
        if (dist < lo || dist > hi) continue;
        RangeCell* g = at(ex - ox_, ey - oy_);
        if (type != 3 && std::abs(height(ox_, oy_) - height(ex, ey)) > 4) break;
        if (hostile(slot, i) && g && (type != 1 || ex == ox_ || ey == oy_)) {
          g->mark = 1;
          ++count;
        }
      }
    }
  } else if (param < static_cast<int>(t_.magic.size())) {
    const Magic& m = t_.magic[static_cast<size_t>(param)];
    const int lo = static_cast<uint16_t>(m[Magic::kRangeMin]);
    const int hi = static_cast<uint16_t>(m[Magic::kRangeMax]);
    const uint16_t mark = m[Magic::kTarget] == 1 ? 2 : 1;
    switch (m[Magic::kArea]) {
      case 0:
      case 1:
      case 3:
        for (int dy = -kRadius; dy <= kRadius; ++dy)
          for (int dx = -kRadius; dx <= kRadius; ++dx) {
            const MapCell* c = cell(ox_ + dx, oy_ + dy);
            const int dist = std::abs(dx) + std::abs(dy);
            if (c && c->flag_a == 0 && lo <= dist && dist <= hi) at(dx, dy)->mark = mark;
          }
        break;
      case 2:
      case 5:
        // 직선 4방향. 최대 사거리 미만까지만 (원본 '<'), 0x3C·0x3E는 물·높이에서 멈춘다
        for (int d = 0; d < 4; ++d) {
          int x = ox_, y = oy_;
          for (int l = 1; l < hi; ++l) {
            const int prev_h = height(x, y);
            if (!step(x, y, d)) break;
            if (l < lo) continue;
            const MapCell* c = cell(x, y);
            if (param == 0x3C && (c->flag_b != 0 || c->height != prev_h)) break;
            if (param == 0x3E && (c->flag_b != 0 || prev_h < c->height)) break;
            at(x - ox_, y - oy_)->mark = mark;
          }
        }
        break;
      default:
        break;
    }
  } else {
    // 아이템 사거리: 0~9번 칸 유닛만 (적대 판정 없음)
    const Item* it = item(param - 1000);
    const int lo = it ? static_cast<uint16_t>((*it)[kRangeMin]) : 0;
    const int hi = it ? static_cast<uint16_t>((*it)[kRangeMax]) : 0;
    for (int i = 0; i < 10; ++i) {
      const UnitRec& e = units_[static_cast<size_t>(i)];
      if (!present(e)) continue;
      const int ex = unit_x(e), ey = unit_y(e);
      const int dist = std::abs(ex - ox_) + std::abs(ey - oy_);
      if (dist < lo || dist > hi) continue;
      if (RangeCell* g = at(ex - ox_, ey - oy_)) {
        g->mark = 2;
        ++count;
      }
    }
  }
  return count;
}

std::vector<int> BattleMap::path(int x, int y) const {
  std::vector<int> out;
  if (!allocated_) return out;
  const UnitRec& u = units_[static_cast<size_t>(slot_)];
  const Race* r = race_of(u);
  const bool free_h = ignores_height(u);
  const int climb = free_h ? 99 : r ? static_cast<uint16_t>((*r)[Race::kClimb]) : 0;
  const int descend = free_h ? 99 : r ? static_cast<uint16_t>((*r)[Race::kDescend]) : 0;
  int dx = x - ox_, dy = y - oy_;
  int last = 4;
  std::vector<int> back;
  while (dx != 0 || dy != 0) {
    const RangeCell* g = at(dx, dy);
    if (!g) break;
    const int h = height(ox_ + dx, oy_ + dy);
    int best = 4;
    int best_v = g->move;
    for (int d = 0; d < 4; ++d) {
      // 원본은 상대 좌표로 FUN_0043ee48을 부르고 결과를 버린다 (좌표만 옮김)
      int nx = dx, ny = dy;
      step(nx, ny, d);
      const RangeCell* p = at(nx, ny);
      const MapCell* c = cell(ox_ + nx, oy_ + ny);
      if (!p || !c) continue;
      if (h - c->height > climb || c->height - h > descend) continue;
      if (best_v < p->move || (p->move == best_v && last == d)) {
        best_v = p->move;
        best = d;
      }
    }
    if (best == 4) break;
    back.push_back(best ^ 3);
    step(dx, dy, best);
    last = best;
  }
  if (dx == 0 && dy == 0) out.assign(back.rbegin(), back.rend());
  return out;
}

CursorKind BattleMap::cursor(int x, int y) const {
  if (!allocated_) return CursorKind::None;
  const MapCell* c = cell(x, y);
  if (!c || c->flag_a != 0 || c->flag_b != 0) return CursorKind::None;
  const RangeCell* g = at(x - ax_, y - ay_);
  if (!g) return CursorKind::None;
  if (g->mark == 1) return CursorKind::Enemy;
  if (g->mark == 2) return CursorKind::Friend;
  if (g->move != 0) {
    const int o = unit_at(x, y);
    if (o < 0 || units_[static_cast<size_t>(o)][uf::kAi] == 7 || o == slot_) return CursorKind::Move;
  }
  return CursorKind::None;
}

int BattleMap::reachable_unit(int x, int y, int from_x, int from_y) const {
  int o = unit_at(x, y);
  if (std::abs(height(x, y) - height(from_x, from_y)) > 4) o = -1;
  if (o >= 0) {
    const UnitRec& e = units_[static_cast<size_t>(o)];
    if (e[uf::kStatus] == 1 || e[uf::kAi] == 7) o = -1;
  }
  return o;
}

void BattleMap::add_target(int slot, bool with_pos) {
  TargetEntry e;
  e.slot = slot;
  if (with_pos) {
    const UnitRec& u = units_[static_cast<size_t>(slot_)];
    e.ax = unit_x(u);
    e.ay = unit_y(u);
  }
  targets_.push_back(e);
}

int BattleMap::select_targets(int x, int y, int param) {
  UnitRec& u = units_[static_cast<size_t>(slot_)];
  const int ux = unit_x(u), uy = unit_y(u);
  if (ux != x || uy != y) u[uf::kDir] = static_cast<int16_t>(direction(ux, uy, x, y));
  const int dir = static_cast<uint16_t>(u[uf::kDir]);
  targets_.reset();
  if (param == 0) {
    const Item* w = item(u[uf::kWeapon]);
    const int type = w ? (*w)[kAttackType] : 0;
    switch (type) {
      case 0:
      case 3:
        add_target(unit_at(x, y), true);
        break;
      case 1: {  // 직선 관통: 바라보는 방향으로 최소~최대 거리 칸
        int px = ux, py = uy;
        const int lo = static_cast<uint16_t>((*w)[kRangeMin]);
        const int hi = static_cast<uint16_t>((*w)[kRangeMax]);
        for (int l = 1; l <= hi; ++l) {
          step(px, py, dir);
          if (l >= lo) add_target(reachable_unit(px, py, ux, uy), true);
        }
        break;
      }
      case 2: {  // 휘두르기: 방향별 세 칸 (DAT_00453ec0)
        static constexpr int kSweep[4][3] = {{2, 0, 1}, {3, 1, 0}, {0, 2, 3}, {1, 3, 2}};
        for (int i = 0; i < 3; ++i) {
          int px = ux, py = uy;
          step(px, py, kSweep[dir & 3][i]);
          add_target(reachable_unit(px, py, ux, uy), true);
        }
        break;
      }
      default:
        break;
    }
    return static_cast<int>(targets_.size());
  }
  grid_.fill(RangeCell{});  // 원본: 표를 0으로 (할당 여부는 그대로)
  if (param >= static_cast<int>(t_.magic.size())) {
    // 아이템: 그 칸 유닛 하나
    add_target(unit_at(x, y), false);
    const int s = targets_.back().slot;
    if (s >= 0) {
      fx_ = unit_x(units_[static_cast<size_t>(s)]);
      fy_ = unit_y(units_[static_cast<size_t>(s)]);
    }  // 빈 칸이면 원본은 빈 포인터를 읽어 죽는다. 엔진은 이펙트 칸을 그대로 둔다
    return static_cast<int>(targets_.size());
  }
  const Magic& m = t_.magic[static_cast<size_t>(param)];
  const int target_kind = m[Magic::kTarget];
  const auto wanted = [&](int o) {
    return target_kind == 2 || ((target_kind == 0) == hostile(slot_, o));
  };
  if (m[Magic::kArea] == 2) {
    // 직선: 바라보는 방향으로 한 칸씩 (최대 사거리까지, 옮길 수 없으면 멈춤)
    int px = ux, py = uy;
    for (int l = 1; l <= static_cast<uint16_t>(m[Magic::kRangeMax]); ++l) {
      const int prev_x = px, prev_y = py;
      if (!step(px, py, dir)) break;
      if (l == 1) {
        fx_ = px;
        fy_ = py;
      }
      int hd = height(px, py) - height(prev_x, prev_y);
      const MapCell* c = cell(px, py);
      if (param == 0x3C && (c->flag_b != 0 || hd != 0)) break;
      if (param == 0x3E) {
        hd = height(px, py) - height(ux, uy);
        if (hd > 0) break;
      }
      if (param == 0x4D && (c->flag_b != 0 || hd > 0)) break;
      if (l >= static_cast<uint16_t>(m[Magic::kRangeMin])) {
        if (RangeCell* g = at(px - ux, py - uy)) g->mark = 1;
        int o = unit_at(px, py);
        if (o >= 0) {
          const UnitRec& e = units_[static_cast<size_t>(o)];
          if (e[uf::kStatus] == 1 || e[uf::kAi] == 7 || (target_kind != 2 && !wanted(o))) o = -1;
        }
        add_target(o, true);
        if (param == 0x3E && o >= 0) {
          if (hd > -5) break;
          targets_.back().slot = -1;
        }
      }
    }
    if (param == 0x3E) {
      bool any = false;
      for (const auto& e : targets_) any = any || e.slot >= 0;
      if (!any) targets_.clear();
    }
    return static_cast<int>(targets_.size());
  }
  int lo = 0, radius = 0;
  int cx = x, cy = y;
  switch (m[Magic::kArea]) {
    case 1: {  // 범위: 레벨 − 습득 레벨이 10 미만 0칸, 20 미만 1칸, 그 이상 2칸 (FUN_00419e30)
      const int d = static_cast<uint16_t>(u[uf::kLevel]) - static_cast<uint16_t>(m[Magic::kLearnLevel]);
      radius = d < 10 ? 0 : (d < 20 ? 1 : 2);
      break;
    }
    case 3:
    case 5:
      cx = ux;
      cy = uy;
      lo = static_cast<uint16_t>(m[Magic::kRangeMin]);
      radius = static_cast<uint16_t>(m[Magic::kRangeMax]);
      break;
    case 4:
      radius = 9999;
      break;
    default:
      break;
  }
  ax_ = cx;
  ay_ = cy;
  if (m[Magic::kArea] == 5) {
    const bool vertical = dir == 3 || dir == 0;
    for (int c = -radius; c <= radius; ++c)
      if (lo <= std::abs(c) && std::abs(c) <= radius) {
        if (RangeCell* g = vertical ? at(0, c) : at(c, 0)) g->mark = 1;
      }
  } else if (m[Magic::kArea] != 4) {
    for (int dy = -radius; dy <= radius; ++dy)
      for (int dx = -radius; dx <= radius; ++dx)
        if (std::abs(dy) + std::abs(dx) <= radius) {
          if (RangeCell* g = at(dx, dy)) g->mark = 1;
        }
  }
  for (int i = 0; i < kUnits; ++i) {
    const UnitRec& e = units_[static_cast<size_t>(i)];
    // FT2 FUN_004129a0도 유닛 표를 직접 돌아 상태 9를 거르지 않는다
    if (e[uf::kId] == 0 || e[uf::kAi] == 7 || !wanted(i)) continue;
    const int ex = unit_x(e), ey = unit_y(e);
    const int dist = std::abs(ex - cx) + std::abs(ey - cy);
    if (dist < lo || dist > radius) continue;
    if (m[Magic::kArea] == 5) {
      if (ex != cx && ey != cy) continue;
      const int d = direction(cx, cy, ex, ey);
      if (dir != d && (dir ^ 3) != d) continue;
    }
    const bool revive = param == 0x29 || param == 0x40;  // 부활: 기절한 유닛만
    const bool down = e[uf::kStatus] == 1 || e[uf::kAi] == 7;
    if (revive != down) continue;
    if (param == 0x23 && game == Game::FT1) {  // FT2에는 이 조건(나는 종족만)이 없다
      const Race* r = race_of(e);
      if (!r || (*r)[Race::kMoveCost0] != 99) continue;
    }
    add_target(i, false);
  }
  fx_ = cx;
  fy_ = cy;
  if (param == 0x37 || param == 0x51) add_target(slot_, true);  // 자기 자신도
  return static_cast<int>(targets_.size());
}

std::vector<int> BattleMap::units_in(int x, int y, int lo, int hi) const {
  std::vector<int> out;
  for (int i = 0; i < kUnits; ++i) {
    const UnitRec& e = units_[static_cast<size_t>(i)];
    if (!present(e)) continue;
    const int d = std::abs(unit_x(e) - x) + std::abs(unit_y(e) - y);
    if (lo <= d && d <= hi) out.push_back(i);
  }
  return out;
}

bool BattleMap::can_attack_from(int x, int y, int slot, int target) const {
  const UnitRec& u = units_[static_cast<size_t>(slot)];
  const UnitRec& e = units_[static_cast<size_t>(target)];
  if (!hostile(slot, target) || e[uf::kStatus] == 1 || e[uf::kAi] == 7) return false;
  const Item* w = item(u[uf::kWeapon]);
  const int type = w ? (*w)[kAttackType] : 0;
  if (type != 3 && std::abs(height(x, y) - height(unit_x(e), unit_y(e))) > 4) return false;
  if (type == 1) return unit_x(e) == x || unit_y(e) == y;
  return true;
}

namespace {
// 행동불능 (FT2 FUN_0040bbd0은 상태 9도)
bool incap(int status, Game g) {
  return status == 1 || status == 4 || status == 5 || status == 3 || status == 8 || (g == Game::FT2 && status == 9);
}
constexpr int kTerrainScore[9] = {0, 10, 15, 20, 40, 15, 20, 10, 2};  // DAT_004552a0 (FT2 DAT_0044a3d0 같음)
constexpr int kNear = 4;                                            // DAT_0045526c
int16_t s16(int v) { return static_cast<int16_t>(v); }
}  // namespace

void BattleMap::ai_magic(int slot, int ai, int dx, int dy) {
  const UnitRec& u = units_[static_cast<size_t>(slot)];
  const int ux = unit_x(u), uy = unit_y(u);
  const int cx = ux + dx, cy = uy + dy;
  AiCell& sc = ai_at(dx, dy);
  for (int i = 0; i < 10; ++i) {
    const int mid = static_cast<uint16_t>(u[static_cast<size_t>(uf::kMagic0 + i)]);
    if (mid == 0 || i32(u, kActedFlag) != 0) continue;
    const int st = u[uf::kStatus];
    if (incap(st, game) || st == 6) continue;  // 침묵(6)도
    if (static_cast<size_t>(mid) >= t_.magic.size()) continue;
    const Magic& m = t_.magic[static_cast<size_t>(mid)];
    if (u[uf::kMp] < std::abs(static_cast<int>(m[Magic::kMpCost])) || mid == 0x1F) continue;
    int lo = 0, r = 0, alo = 0, arad = 0;
    const int target_kind = m[Magic::kTarget];
    const auto wanted = [&](int o) { return target_kind == 2 || ((target_kind == 0) == hostile(slot, o)); };
    switch (m[Magic::kArea]) {
      case 0:
        lo = static_cast<uint16_t>(m[Magic::kRangeMin]);
        r = static_cast<uint16_t>(m[Magic::kRangeMax]);
        break;
      case 1: {
        lo = static_cast<uint16_t>(m[Magic::kRangeMin]);
        r = static_cast<uint16_t>(m[Magic::kRangeMax]);
        const int d = static_cast<uint16_t>(u[uf::kLevel]) - static_cast<uint16_t>(m[Magic::kLearnLevel]);
        arad = d < 10 ? 0 : (d < 20 ? 1 : 2);
        break;
      }
      case 2: {
        const std::vector<int> es = units_in(cx, cy, static_cast<uint16_t>(m[Magic::kRangeMin]),
                                             static_cast<uint16_t>(m[Magic::kRangeMax]));
        if (es.empty() || mid == 0x3E) continue;
        int score[5] = {0, 0, 0, 0, 0};
        int tgt[4] = {-1, -1, -1, -1};
        for (int o : es) {
          const UnitRec& e = units_[static_cast<size_t>(o)];
          if (e[uf::kStatus] == 1 || e[uf::kAi] == 7 || o == slot || !wanted(o)) continue;
          const int ex = unit_x(e), ey = unit_y(e);
          if (ex != cx && ey != cy) continue;
          const int d = direction(cx, cy, ex, ey);
          if (!hostile(slot, o)) {
            score[d] -= 0x28;
          } else {
            if (mid == 0x4D) {  // 오르막을 만나면 닿지 않음
              int px = cx, py = cy;
              int k = std::abs(cx - ex) + std::abs(cy - ey);
              for (; k > 0; --k) {
                const int prev_h = height(px, py);
                if (!step(px, py, d)) break;
                if (prev_h < height(px, py)) break;
              }
              if (k > 0) continue;
            }
            score[d] += ai == 6 ? 0x28 : 0x14;
            const int est = e[uf::kStatus];
            if ((mid == 0x48 && est == 5) || (mid == 0x49 && est == 2) || (mid == 0x4A && est == 8) ||
                (mid == 0x4B && est == 4))
              score[d] -= 0x14;
          }
          tgt[d] = o;
        }
        int best = 4;
        for (int k = 0; k < 4; ++k)
          if (score[best] < score[k]) best = k;
        if (best != 4 && sc.magic < score[best]) {
          sc.magic_id = s16(mid);
          const UnitRec& e = units_[static_cast<size_t>(tgt[best])];
          sc.mx = unit_x(e);
          sc.my = unit_y(e);
          sc.magic = s16(score[best]);
        }
        continue;
      }
      case 3:
        alo = static_cast<uint16_t>(m[Magic::kRangeMin]);
        arad = static_cast<uint16_t>(m[Magic::kRangeMax]);
        break;
      case 4:
        arad = 9999;
        break;
      default:
        continue;
    }
    for (int ty = cy - r; ty <= cy + r; ++ty)
      for (int tx = cx - r; tx <= cx + r; ++tx) {
        const MapCell* c = cell(tx, ty);
        const int dist = std::abs(tx - cx) + std::abs(ty - cy);
        if (!c || c->flag_a != 0 || dist < lo || dist > r) continue;
        const std::vector<int> es = units_in(tx, ty, alo, arad);
        if (es.empty()) continue;
        int v = 0;
        for (int o : es) {
          const UnitRec& e = units_[static_cast<size_t>(o)];
          // 원본 조건은 '살아 있음 또는 대상 종류가 맞음' (OR)
          if (!((e[uf::kStatus] != 1 && e[uf::kAi] != 7) || wanted(o))) continue;
          const bool at_cell = unit_x(e) == tx && unit_y(e) == ty;
          const bool h = hostile(slot, o);
          const int est = e[uf::kStatus];
          const int maxhp = e[uf::kMaxHp], hp = e[uf::kHp];
          // FT2 FUN_0040bbd0에는 0x2F(완전 회복) 처리가 없다 (기본 처리로)
          switch (game == Game::FT2 && mid == 0x2F ? -1 : mid) {
            case 0x0D:
            case 0x2D:  // 상태 치료
              if (!h && est != 0) {
                switch (est) {
                  case 2: v = 0x3C; break;
                  case 3: v = 0x32; break;
                  case 4: v = 0x50; break;
                  case 5: v = 0x46; break;
                  case 7: v = 0x50; break;
                  case 8: v = 0x3C; break;
                  default: break;
                }
              }
              if (v > 0 && at_cell) ++v;
              break;
            case 0x20:
            case 0x28:  // 회복
              if (!h && est != 1 && e[uf::kAi] != 7 && hp < maxhp) v += c_div((maxhp - hp) * 100, maxhp);
              if (v > 0 && at_cell) ++v;
              break;
            case 0x29:  // 부활
              if (!h && (est == 1 || e[uf::kAi] == 7)) v = 100;
              break;
            case 0x2F:
              if (!h) {
                if (est == 1 || e[uf::kAi] == 7) v += 0x28;
                else v += c_div((maxhp - hp) * 10, maxhp);
              }
              break;
            case 0x37:
            case 0x51:  // 흡수: 자기 HP 손실
              // FT2 FUN_0040bbd0: 기절·상자 대상은 빼고
              if (u[uf::kHp] < u[uf::kMaxHp] && h && !(game == Game::FT2 && (est == 1 || e[uf::kAi] == 7)))
                v += (u[uf::kMaxHp] - u[uf::kHp]) - c_div(e[uf::kRes], 10);
              break;
            default:
              if (!h) {
                v -= ai == 6 ? 10 : 0x14;
              } else {
                v += ai == 6 ? 0x32 : 0x1E;
                if (at_cell) ++v;
                if (game == Game::FT2) {  // 이미 걸린 상태이상 (FT2 표)
                  if (((mid == 5 || mid == 0x0B || mid == 0x0C) && est == 8) || (mid == 0x18 && est == 3) ||
                      (mid == 0x32 && est == 2) || (mid == 0x34 && est == 7) || (mid == 0x4E && est == 5))
                    v -= 0x14;
                } else if (((mid == 0x0B || mid == 0x0C || mid == 0x4E) && est == 5) || (mid == 0x32 && est == 2) ||
                           (mid == 0x34 && est == 7) || (mid == 0x35 && est == 3)) {
                  v -= 0x14;
                }
              }
              break;
          }
        }
        if (v > 0 && dx == 0 && dy == 0) v += 5;
        v -= i * 10;
        if (sc.magic < v) {
          sc.magic_id = s16(mid);
          sc.mx = tx;
          sc.my = ty;
          sc.magic = s16(v);
        }
      }
  }
}

void BattleMap::ai_decide(int slot, int& out_x, int& out_y) {
  const UnitRec& u = units_[static_cast<size_t>(slot)];
  int ai = u[uf::kAi] == 0 ? 4 : static_cast<uint16_t>(u[uf::kAi]);
  if (ai != 6 && (i32(u, kActedFlag) != 0 || incap(u[uf::kStatus], game))) ai = 5;  // 행동했거나 행동불능이면 후퇴형
  ai_.fill(AiCell{});
  ai_attacks_.clear();
  const int ux = unit_x(u), uy = unit_y(u);
  const Item* w = item(u[uf::kWeapon]);
  for (int dy = -kRadius; dy <= kRadius; ++dy) {
    for (int dx = -kRadius; dx <= kRadius; ++dx) {
      AiCell& sc = ai_at(dx, dy);
      const int cx = ux + dx, cy = uy + dy;
      const int occ = unit_at(cx, cy);
      if (cursor(cx, cy) == CursorKind::None || (occ >= 0 && occ != slot)) {
        sc.move = -9999;
        continue;
      }
      const bool self = dx == 0 && dy == 0;
      if (!((i32(u, kMovedFlag) == 0 && !incap(u[uf::kStatus], game)) || self)) continue;
      if (self) {
        if (ai == 2) {
          sc.move = 10;
        } else if (ai == 5) {
          sc.move = 10;
          for (int o : units_in(cx, cy, 1, kNear))
            if (hostile(o, slot) && !incap(units_[static_cast<size_t>(o)][uf::kStatus], game)) sc.move = 0;
        }
      }
      {
        const MapCell* c = cell(cx, cy);
        const int t = c ? c->terrain : 0;
        const int ts = t < 9 ? kTerrainScore[t] : 0;
        sc.move = s16(c_div(ts, ai == 5 ? 5 : 10) + sc.move);
      }
      int k = 0;
      for (int o : units_in(cx, cy, 1, kNear)) {
        if (ai != 6 && hostile(slot, o) && !incap(units_[static_cast<size_t>(o)][uf::kStatus], game)) {
          sc.move = s16(sc.move - c_div(k * 3, 2));
          ++k;
        }
      }
      if (ai == 5 || k == 0) {
        int d = 999;
        for (int o = 0; o < kUnits; ++o) {
          const UnitRec& e = units_[static_cast<size_t>(o)];
          if (o == slot || e[uf::kId] == 0 || !hostile(slot, o) || e[uf::kStatus] == 1 || e[uf::kAi] == 7) continue;
          if (game == Game::FT2 && e[uf::kStatus] == 9) continue;  // FT2: 상태 9는 가장 가까운 적에서 뺀다
          d = std::min(d, std::abs(unit_x(e) - cx) + std::abs(unit_y(e) - cy));
        }
        if (ai == 6) d <<= 1;
        if (ai == 5) sc.move = s16(sc.move + s16(d));
        else sc.move = s16(sc.move - s16(s16(d) - kNear));
      }
      // 공격 점수
      if (i32(u, kActedFlag) == 0 && !incap(u[uf::kStatus], game)) {
        const std::vector<int> es = units_in(cx, cy, w ? static_cast<uint16_t>((*w)[kRangeMin]) : 0,
                                             w ? static_cast<uint16_t>((*w)[kRangeMax]) : 0);
        if (!es.empty()) {
          int base = ai == 5 ? 5 : (ai == 6 ? 0x28 : 0x14);
          if (ai == 2 && self) {
            sc.move = 0;  // 원본: 제자리 이동 점수를 0으로 덮어씀
            base += 10;
          }
          for (int o : es) {
            if (!can_attack_from(cx, cy, slot, o)) continue;
            size_t idx = 0;
            while (idx < ai_attacks_.size() && ai_attacks_[idx].slot != o) ++idx;
            if (idx == ai_attacks_.size()) {
              ai_attacks_.push_back(AiAttack{});
              ai_attacks_.back().slot = o;
            }
            const UnitRec& e = units_[static_cast<size_t>(o)];
            const int d = direction(cx, cy, unit_x(e), unit_y(e));
            int side = e[uf::kDir] == d ? 8 : (e[uf::kDir] == (d ^ 3) ? 0 : 4);
            if (e[uf::kStatus] == 7) base = 5;
            if (ai == 5) side >>= 2;
            if (u[uf::kAi] == 0 &&
                ((unit_x(e) == cx && ux == cx) || (unit_y(e) == cy && uy == cy)) &&
                std::abs(ux - cx) + std::abs(uy - cy) > 2)
              side += 0x28;
            AiAttack& a = ai_attacks_[idx];
            if (a.score < side + base) {
              a.x = cx;
              a.y = cy;
              a.score = side + base;
            }
            if (sc.attack < side + base) {
              sc.attack = s16(side + base);
              sc.attack_idx = static_cast<int32_t>(idx + 1);
            }
          }
        }
      }
      ai_magic(slot, ai, dx, dy);
    }
  }
  for (const AiAttack& a : ai_attacks_) {
    AiCell& sc = ai_at(a.x - ux, a.y - uy);
    if (sc.attack < a.score) sc.attack = s16(a.score);
  }
  for (AiCell& sc : ai_) sc.move = s16(sc.move + std::max(sc.attack, sc.magic));
  int best = -9999, best_d = 999;
  out_x = ux;
  out_y = uy;
  for (int dy = -kRadius; dy <= kRadius; ++dy)
    for (int dx = -kRadius; dx <= kRadius; ++dx) {
      const int v = ai_at(dx, dy).move;
      const int d = std::abs(dy) + std::abs(dx);
      if (v != -9999 && (best < v || (best == v && d < best_d))) {
        best = v;
        out_x = ux + dx;
        out_y = uy + dy;
        best_d = d;
      }
    }
}

ActionOutcome BattleMap::execute(int param, const std::vector<int>& path, Rng& rng) {
  ActionOutcome out;
  UnitRec& u = units_[static_cast<size_t>(slot_)];
  const Item* w = item(u[uf::kWeapon]);
  const int type = w ? (*w)[kAttackType] : 0;
  // 돌격: 아군, 돌격 준비(+0x64) 아님, 대상 있음, 경로 전체가 같은 방향 3칸 이상, 그 방향을 보고 있음
  size_t k = 0;
  while (k < path.size() && path[k] == path[0]) ++k;
  const int32_t ready = i32(u, 0x32);
  // FT2 FUN_00414cf0: 땅 종족이 떠 있으면(상태 0xB, LEVITATE 장비) 돌격하지 않는다
  const Race* rc = race_of(u);
  const bool floating = game == Game::FT2 && rc && (*rc)[Race::kMoveCost0] == 99 &&
                        (u[uf::kStatus] == 0xB || has_item_status(u, 0xB));
  if (u[uf::kAi] == 0 && ready == 0 && !targets_.empty() && k > 2 && k == path.size() && u[uf::kDir] == path[0] &&
      !floating) {
    out.charge = true;
    int x = unit_x(u), y = unit_y(u);
    int h = height(x, y);
    for (int d : path) {
      step(x, y, d);
      if (std::abs(h - height(x, y)) > 2) out.charge = false;  // 높이 차 2 초과 칸을 지나면 취소
      h = height(x, y);
    }
    if (type == 3) {  // 활: 이동 뒤 첫 대상과 거리 1이어야
      const int t0 = targets_[0].slot;
      const UnitRec& e = units_[static_cast<size_t>(t0 >= 0 ? t0 : slot_)];
      if (std::abs(unit_x(e) - x) + std::abs(unit_y(e) - y) != 1) out.charge = false;
    }
  }
  // 활이고 돌격이 아니면 첫 대상을 화살 경로에서 처음 맞는 유닛으로 (param과 무관)
  bow_aimed = -1;
  if (!targets_.empty() && targets_[0].slot >= 0 && type == 3 && !out.charge) {
    bow_aimed = targets_[0].slot;
    targets_[0].slot = bow_target(unit_x(u), unit_y(u), targets_[0].slot);
  }
  for (size_t i = 0; i < targets_.size(); ++i) {
    TargetEntry& te = targets_[i];
    if (te.slot < 0) continue;
    te.flash = out.charge ? 1 : 0;
    UnitRec& d = units_[static_cast<size_t>(te.slot)];
    CalcEntry ce;
    ce.ax = te.ax;
    ce.ay = te.ay;
    ce.hit = te.hit;
    ce.flash = te.flash;
    ce.status = te.status;
    try {
      battle_calc(u, d, ce, param, t_, rng, height(te.ax, te.ay), height(unit_x(d), unit_y(d)), te.slot,
                  targets_[0].result);
    } catch (const std::exception&) {
      // 속성값이 모두 0인 마법: 원본은 이펙트 이름 바이트까지 읽는다 (그런 마법은 데이터에 없음)
    }
    te.hit = ce.hit;
    te.flash = ce.flash;
    te.result = ce.result;
    te.status = ce.status;
  }
  // 경로대로 칸 이동 (FUN_0043ee48: 옮길 수 없는 칸이어도 좌표는 바뀜)
  int x = unit_x(u), y = unit_y(u);
  for (int d : path) step(x, y, d);
  u[4] = static_cast<int16_t>(x & 0xFFFF);
  u[5] = static_cast<int16_t>(static_cast<uint32_t>(x) >> 16);
  u[6] = static_cast<int16_t>(y & 0xFFFF);
  u[7] = static_cast<int16_t>(static_cast<uint32_t>(y) >> 16);
  if (!path.empty()) {
    u[kMovedFlag] = 1;
    u[kMovedFlag + 1] = 0;
    out.moved = true;
  }
  if (!targets_.empty()) {
    u[kActedFlag] = 1;
    u[kActedFlag + 1] = 0;
    out.acted = true;
  }
  return out;
}

namespace {
int ftol(double v) { return static_cast<int>(v); }  // __ftol: 0 방향 절사
// FUN_0042814d: 칸 경로. x87 단정밀도 누적, 소수부 0.5 이상이면 0에서 먼 쪽으로 반올림
void bow_line(int* xs, int* ys, int x0, int y0, int x1, int y1, int n) {
  const float sx = static_cast<float>(static_cast<double>(x1 - x0) / n);
  const float sy = static_cast<float>(static_cast<double>(y1 - y0) / n);
  float ax = static_cast<float>(x0), ay = static_cast<float>(y0);
  const auto pick = [](float a) {
    const int t = ftol(a);
    const float frac = std::fabs(static_cast<float>(static_cast<double>(a) - t));
    if (static_cast<double>(frac) < 0.5) return t;
    return t + (a <= 0.0f ? -1 : 1);
  };
  int i = 0;
  for (; i < n; ++i) {
    xs[i] = pick(ax);
    ys[i] = pick(ay);
    ax = static_cast<float>(static_cast<double>(ax) + sx);
    ay = static_cast<float>(static_cast<double>(ay) + sy);
  }
  xs[i] = x1;
  ys[i] = y1;
}
}  // namespace

bool BattleMap::bow_blocked(int sx, int sy, int tx, int ty) const {
  // FUN_0042eba3: 점 수 = clamp(trunc(sqrt(거리² + (|높이 차×8| >> 5)²)), 11, 255)
  const float dist = static_cast<float>(std::sqrt(static_cast<double>((ty - sy) * (ty - sy) + (tx - sx) * (tx - sx))));
  const int hs8 = height(sx, sy) * 8, ht8 = height(tx, ty) * 8;
  const int hd = std::abs(ht8 - hs8) >> 5;
  int n = ftol(std::sqrt(static_cast<double>(dist) * dist + static_cast<double>(static_cast<float>(hd * hd))));
  if (n > 0xFE) n = 0xFF;
  if (n < 0xC) n = 0xB;
  std::vector<int> xs(static_cast<size_t>(n) + 1), ys(static_cast<size_t>(n) + 1);
  bow_line(xs.data(), ys.data(), sx, sy, tx, ty, n);
  const int h0 = height(xs[0], ys[0]) * 8;
  if (dist < 2.0f && std::abs(ht8 - hs8) < 0x11) return false;
  for (int i = 1; i < n; ++i) {
    if (xs[static_cast<size_t>(i)] == xs[0] && ys[static_cast<size_t>(i)] == ys[0]) continue;
    const int hi = height(xs[static_cast<size_t>(i)], ys[static_cast<size_t>(i)]) * 8;
    if (std::abs(hi - h0) > 0x10) return true;
    if (xs[static_cast<size_t>(n)] == xs[static_cast<size_t>(i)] && ys[static_cast<size_t>(n)] == ys[static_cast<size_t>(i)]) continue;
    const int o = unit_at(xs[static_cast<size_t>(i)], ys[static_cast<size_t>(i)]);
    if (o >= 0 && o != anim_attacker) {
      const int h = sprite_height ? sprite_height(o) : 0;
      if (std::abs(hi + ftol(static_cast<double>(h) * 0.8) - h0) > 0x10) return true;
    }
  }
  return false;
}

int BattleMap::bow_target(int sx, int sy, int target, bool* stone, BowPath* path) const {
  if (stone) *stone = false;
  const UnitRec& te = units_[static_cast<size_t>(target)];
  const int tx = unit_x(te), ty = unit_y(te);
  const int d = direction(sx, sy, tx, ty);
  const bool flip = d == 2 || d == 1;
  // 거리 (FUN_004282d7: double sqrt → float)
  const float dist = static_cast<float>(std::sqrt(static_cast<double>((ty - sy) * (ty - sy) + (tx - sx) * (tx - sx))));
  const int hs8 = height(sx, sy) * 8, ht8 = height(tx, ty) * 8;
  const int hd = std::abs(ht8 - hs8) / 0x18;
  const double len = std::sqrt(static_cast<double>(dist) * static_cast<double>(dist) + static_cast<double>(hd * hd));
  int n = ftol(len * (game == Game::FT2 ? 1.5 : 2.3));  // FT2 FUN_00437b10은 1.5
  if (n >= 0xFF) n = 0xFF;
  int xs[260] = {}, ys[260] = {}, hs[260] = {}, arc[260] = {};
  bow_line(xs, ys, sx, sy, tx, ty, n);
  int h0 = height(xs[0], ys[0]) * 8;
  for (int i = 0; i <= n; ++i) hs[i] = height(xs[i], ys[i]) * 8;
  {  // FUN_004280d2: 0에서 시작하는 단정밀도 누적, 마지막 칸만 끝 높이 그대로
    const float step = static_cast<float>(static_cast<double>(ht8 - hs8) / n);
    float acc = 0.0f;
    int i = 0;
    for (; i < n; ++i) {
      arc[i] = ftol(acc);
      acc = static_cast<float>(static_cast<double>(acc) + step);
    }
    arc[i] = ht8;
  }
  // FT2 FUN_00438500: 상자(AI 7)는 화살 판정에서 유닛이 아니다
  const auto bow_unit = [&](int x, int y) {
    const int o = unit_at(x, y);
    return (game == Game::FT2 && o >= 0 && units_[static_cast<size_t>(o)][uf::kAi] == 7) ? -1 : o;
  };
  const auto same = [&](int a, int b) { return xs[a] == xs[b] && ys[a] == ys[b]; };
  const auto unit_h = [&](int slot) {
    const int h = sprite_height ? sprite_height(slot) : 0;
    return ftol(static_cast<double>(h) * 0.8);  // FUN_0042801f
  };
  bool blocked = false;
  if (!(dist < 2.0f) || std::abs(ht8 - hs8) > 0x10) {
    for (int i = 1; i < n; ++i) {
      if (same(i, 0)) continue;
      if (std::abs(hs[i] - h0) > 0x10) {
        blocked = true;
        break;
      }
      if (same(n, i)) continue;
      const int o = bow_unit(xs[i], ys[i]);
      if (o >= 0 && o != anim_attacker && std::abs(hs[i] + unit_h(o) - h0) > 0x10) {
        blocked = true;
        break;
      }
    }
  }
  // 막혔으면 최소 11칸. 원본은 높이 보간(arc)을 다시 계산하지 않아 처음 n을 넘는 칸은 스택에 남은 값을 쓴다.
  // 엔진은 0 (arc 배열을 0으로 시작)
  if (blocked && n < 12) n = 11;
  bow_line(xs, ys, sx, sy, tx, ty, n);
  h0 = height(xs[0], ys[0]) * 8;
  for (int i = 0; i <= n; ++i) hs[i] = height(xs[i], ys[i]) * 8;
  int peak = blocked ? ftol(static_cast<double>(dist) * 37.0 * 0.7) : 0;
  peak -= arc[n / 2];
  // 화면 좌표 차 (FUN_004115d0: 칸 → 화면, 높이 반영). 오른쪽(e·w) 방향이면 x 부호를 뒤집는다
  int dxs = ((tx - ty) - (sx - sy)) * 0x20;
  // y 이동량((tx+ty)−(sx+sy))×0x10 − 높이 차×8도 만들지만 판정에는 쓰지 않는다
  if (flip) dxs = -dxs;
  // FUN_004487fe: 화살 높이 z (음수가 위)
  int z[260] = {};
  {
    const float k = static_cast<float>(static_cast<double>(4 * peak) / (n * n));
    for (int i = 0; i < n; ++i) {
      const float t = static_cast<float>(static_cast<double>(n) / 2.0 - i);
      z[i] = static_cast<int16_t>(ftol(static_cast<double>(t) * static_cast<double>(t) * static_cast<double>(k) - peak));
    }
    z[n] = 0;
  }
  if (path) {  // FUN_004487fe의 x, y + z (화면 이동)
    const int hs_scr = hs8, ht_scr = ht8;
    const int dys = ((tx + ty) - (sx + sy)) * 0x10 - (ht_scr - hs_scr);
    const float fx = static_cast<float>(static_cast<double>(dxs) / n);
    const float fy = static_cast<float>(static_cast<double>(dys) / n);
    path->n = n;
    path->cx.assign(xs, xs + n + 1);
    path->cy.assign(ys, ys + n + 1);
    path->px.assign(static_cast<size_t>(n) + 1, 0);
    path->py.assign(static_cast<size_t>(n) + 1, 0);
    for (int k = 0; k < n; ++k) {
      path->px[static_cast<size_t>(k)] = static_cast<int16_t>(ftol(static_cast<double>(k) * fx));
      path->py[static_cast<size_t>(k)] = static_cast<int16_t>(ftol(static_cast<double>(k) * fy)) + z[k];
    }
    path->px[static_cast<size_t>(n)] = dxs;
    path->py[static_cast<size_t>(n)] = dys;
  }
  int result = 0, hit = -1, i = 1;
  for (; i < n; ++i) {
    if (same(i, 0)) continue;
    if (same(n, i)) continue;
    if (i >= 2 && same(i - 2, i) && same(i - 1, i)) continue;
    // i = n − 1이면 원본은 채우지 않은 n + 1번 칸(스택에 남은 값)을 읽는다. 엔진은 0
    // FT2 FUN_00437b10은 i = n − 1이면 이 검사를 하지 않는다
    if (!(game == Game::FT2 && i >= n - 1) && same(i + 2, i) && same(i + 1, i)) continue;
    const int level = h0 + 0x18 - z[i] + arc[i];
    if (level < hs[i]) {
      result = 1;  // 땅에 박힘
      break;
    }
    const int o = bow_unit(xs[i], ys[i]);
    if (o >= 0 && o != anim_attacker && level < hs[i] + unit_h(o)) {
      result = 2;
      hit = o;
      break;
    }
  }
  int target_out = -1;
  if (result == 0) target_out = bow_unit(xs[i], ys[i]);
  else if (result == 2) target_out = hit;
  bool st_hit = false;
  if (target_out >= 0) {
    const int st = units_[static_cast<size_t>(target_out)][uf::kStatus];
    if (st == 5 || st == 4) {
      if (stone) *stone = true;
      st_hit = true;
      target_out = -1;
    }
  }
  if (path) {
    path->stop = i;
    path->hit = target_out;
    (void)st_hit;
  }
  return target_out;
}

ResolveOutcome BattleMap::resolve(Rng& rng, Game game) {
  ResolveOutcome out;
  const bool ft2 = game == Game::FT2;
  const int lead = ft2 ? 8 : 10;
  UnitRec* actor = slot_ >= 0 ? &units_[static_cast<size_t>(slot_)] : nullptr;
  // FT2 FUN_00413fe0 단계 4: 대상마다 (ID 8 제외) BEAT/AFTER(대상 ID), 아군이 다른 아군에게 한 행동이면 ASSIST(행동자 ID).
  // 그 라벨이 없을 때만 대상이 쓰러졌고 행동자가 아군이면 WIN(행동자 ID). "A|B" = A가 없으면 B
  for (const TargetEntry& e : targets_) {
    if (!ft2) break;
    // 원본은 항목마다 DAT_004627d8(대상)·DAT_00462908(행동자)을 먼저 정한다 (빈 항목이면 대상 0)
    out.steps.push_back({e.slot, ""});
    if (e.slot < 0) continue;
    const UnitRec& u = units_[static_cast<size_t>(e.slot)];
    std::string group;
    char name[16];
    if (u[uf::kId] != 8) {
      if (e.slot == slot_ || !actor || (*actor)[uf::kAi] != 0 || u[uf::kAi] != 0)
        std::snprintf(name, sizeof name, u[uf::kStatus] == 1 ? "BEAT%02d" : "AFTER%02d", static_cast<uint16_t>(u[uf::kId]));
      else
        std::snprintf(name, sizeof name, "ASSIST%02d", static_cast<uint16_t>((*actor)[uf::kId]));
      group = name;
    }
    if (u[uf::kStatus] == 1 && actor && (*actor)[uf::kAi] == 0) {
      std::snprintf(name, sizeof name, "WIN%02d", static_cast<uint16_t>((*actor)[uf::kId]));
      group += group.empty() ? name : std::string("|") + name;
    }
    if (!group.empty()) out.labels.push_back(group);
    out.steps.back().second = group;
  }
  out.actor = slot_;
  // FT1 3단계: 적(AI ≠ 0, ID ≠ 10)마다 BEATnn(쓰러짐) / AFTERnn
  for (const TargetEntry& e : targets_) {
    if (ft2) break;
    if (e.slot < 0) continue;
    const UnitRec& u = units_[static_cast<size_t>(e.slot)];
    if (u[uf::kAi] == 0 || u[uf::kId] == 10) continue;
    char name[16];
    std::snprintf(name, sizeof name, u[uf::kStatus] == 1 ? "BEAT%02d" : "AFTER%02d", static_cast<uint16_t>(u[uf::kId]));
    out.labels.push_back(name);
  }
  // 4단계: HP 0인 적은 기절
  for (const TargetEntry& e : targets_) {
    if (e.slot < 0) continue;
    UnitRec& u = units_[static_cast<size_t>(e.slot)];
    if (u[uf::kAi] != 0 && u[uf::kHp] == 0) u[uf::kStatus] = 1;
  }
  // 6단계: 경험치 (행동자가 아군일 때만)
  int total = 0;
  if (!actor || (*actor)[uf::kAi] == 0) {
    int k = 7;
    for (const TargetEntry& e : targets_) {
      if (!actor || e.slot < 0 || e.result == 0) continue;
      const UnitRec& t = units_[static_cast<size_t>(e.slot)];
      int v;
      if (t[uf::kAi] == 0 || e.result > 89999) {  // 아군 대상·효과: 7, 3, 1, 1, …
        v = std::max(k, 1);
        k = std::max(k / 2, 1);
      } else {
        const Race* r = race_of(t);
        const int base = r ? (*r)[Race::kExpValue] : 0;
        v = c_div(base * e.result, t[uf::kMaxHp]);
        if (t[uf::kHp] == 0) v += base;
        if (t[uf::kId] != lead) v <<= 1;
        int pct = (static_cast<uint16_t>(t[uf::kLevel]) - static_cast<uint16_t>((*actor)[uf::kLevel])) * 0x14 + 100;
        if (pct < 0xB) pct = 10;
        v = c_div(pct * v, 100);
        if (v < 2) v = 1;
        if (e.slot < 10) v = 0;  // 아군 칸 유닛
      }
      total += v;
    }
  }
  if (cheat_exp4 && actor && (*actor)[uf::kAi] == 0) total *= 4;  // 치트 "경험치 획득 4배" (아군)
  out.exp = total;
  // 7단계: 남은 양/100씩(최소 1) 올리며, 한 번에 레벨업 하나씩 센다. 경험치 상한 9899
  if (total != 0 && actor) {
    int remain = total;
    while (true) {
      int step = remain / 100;
      if (step < 2) step = 1;
      if (remain < 0) break;
      remain -= step;
      if (remain < 0) continue;  // 다음 차례에 끝
      int v = (*actor)[uf::kExp] + step;
      if (v > 0x26AA) v = 0x26AB;
      (*actor)[uf::kExp] = static_cast<int16_t>(v);
      if ((static_cast<uint16_t>((*actor)[uf::kLevel]) + out.level_ups) * 100 <= (*actor)[uf::kExp]) ++out.level_ups;
    }
  }
  // 8단계: 쓰러진 적은 보물 상자(워드 14 아이템, 15 돈)가 되거나 지움. 살아 있으면 무기 상태이상
  for (const TargetEntry& e : targets_) {
    if (e.slot < 0) continue;
    UnitRec& u = units_[static_cast<size_t>(e.slot)];  // 이미 지운 칸이어도 원본처럼 그대로 진행
    if (u[uf::kStatus] == 1 && u[uf::kAi] != 0) {
      // FT2: 번호 8이 아닌 유닛은 결과 이벤트(BEAT 등)가 먼저 돈다. 원본 FUN_00413fe0은 단계 4 이벤트 뒤 단계 5·9에서
      // 처리하므로 엔진도 이벤트 뒤("#final" 앞, EventScene::battle_event_marker)로 미룬다
      if (ft2 && u[uf::kId] != lead) continue;
      if (u[14] == 0 && u[15] == 0) {
        if (u[uf::kId] == lead || static_cast<uint16_t>(u[uf::kId]) > 0x1E) {
          u = UnitRec{};
          out.removed.push_back(e.slot);
        }
      } else {
        u[uf::kStatus] = 0;
        u[uf::kAi] = 7;
        // 보물 상자 종족: 아이템 0x45 / 돈 0x46 (FT2 8 / 9)
        u[uf::kRace] = static_cast<int16_t>(ft2 ? (u[14] == 0 ? 9 : 8) : (u[14] == 0 ? 0x46 : 0x45));
      }
    } else if (e.status != 0 && !(ft2 && u[uf::kStatus] == 1)) {  // FT2: 기절했으면 무기 상태이상을 걸지 않음
      u[uf::kStatus] = static_cast<int16_t>(e.status);
    }
  }
  if (actor) {
    for (int i = 0; i < out.level_ups; ++i) {
      (*actor)[uf::kLevel] = static_cast<int16_t>((*actor)[uf::kLevel] + 1);
      if (const Race* r = race_of(*actor)) level_up(*actor, *r, &rng);
      learn_magic(*actor, t_, game);
    }
    if (ft2 && out.level_ups > 0) {  // FT2 단계 9: 이벤트 0번 파일의 levelupNN (행동자 ID)
      char name[16];
      std::snprintf(name, sizeof name, "levelup%02d", static_cast<uint16_t>((*actor)[uf::kId]));
      out.levelup_label = name;
    }
  }
  bool complete = false;
  check_end(out.game_over, complete);
  if (complete) out.labels.push_back("COMPLETE");
  return out;
}

bool BattleMap::ai_act(int slot, Rng& rng, const std::function<bool(int)>& talk, std::vector<int>* path_out,
                       int* param_out, ActionOutcome* outcome_out) {
  int param = 0;
  build(slot, 0);
  int x = 0, y = 0;
  ai_decide(slot, x, y);
  const std::vector<int> route = path(x, y);
  if (path_out) *path_out = route;
  UnitRec& u = units_[static_cast<size_t>(slot)];
  const int ux = unit_x(u), uy = unit_y(u);
  const AiCell& c = ai_cell(x - ux, y - uy);
  const auto set_pos = [&](int px, int py) {
    u[4] = static_cast<int16_t>(px & 0xFFFF);
    u[5] = static_cast<int16_t>(static_cast<uint32_t>(px) >> 16);
    u[6] = static_cast<int16_t>(py & 0xFFFF);
    u[7] = static_cast<int16_t>(static_cast<uint32_t>(py) >> 16);
  };
  if (c.magic_id == 0 || c.magic <= c.attack) {
    const int idx = c.attack_idx - 1;
    if (idx < 0) {
      // 가장 가까운 적을 바라봄. 원본은 최소 거리 변수를 초기화하지 않는다 (엔진은 아주 큰 값)
      int best = 0x7FFFFFFF;
      for (int o = 0; o < kUnits; ++o) {
        const UnitRec& e = units_[static_cast<size_t>(o)];
        if (o == slot || e[uf::kId] == 0 || !hostile(slot, o) || e[uf::kStatus] == 1 || e[uf::kAi] == 7) continue;
        if (game == Game::FT2 && e[uf::kStatus] == 9) continue;  // FT2 FUN_0040b970
        const int d = std::abs(unit_x(e) - x) + std::abs(unit_y(e) - y);
        if (d < best) {
          u[uf::kDir] = static_cast<int16_t>(direction(x, y, unit_x(e), unit_y(e)));
          best = d;
        }
      }
    } else {
      const UnitRec& e = units_[static_cast<size_t>(ai_attacks_[static_cast<size_t>(idx)].slot)];
      set_pos(x, y);  // 잠시 고른 칸으로 옮겨 대상 목록을 만든다
      select_targets(unit_x(e), unit_y(e), 0);
      set_pos(ux, uy);
      u[kActedFlag] = 1;
      u[kActedFlag + 1] = 0;
    }
  } else if (x == ux && y == uy) {
    select_targets(c.mx, c.my, c.magic_id);
    u[kActedFlag] = 1;
    u[kActedFlag + 1] = 0;
    param = c.magic_id;
    const int cost = std::abs(static_cast<int>(t_.magic[static_cast<size_t>(param)][Magic::kMpCost]));
    u[uf::kMp] = static_cast<int16_t>(u[uf::kMp] - cost);
  } else {
    u[uf::kDir] = static_cast<int16_t>(direction(x, y, c.mx, c.my));  // 먼저 옮기고 다음 차례에 마법
  }
  clear();
  if (param_out) *param_out = param;
  if (talk && battle_talk(talk) >= 0) {  // 대화 이벤트가 시작됨: 행동은 대화 뒤 (op 24 → FUN_004233ba(−1))
    pending_.active = true;
    pending_.slot = slot;
    pending_.param = param;
    pending_.route = route;
    return false;
  }
  const ActionOutcome oc = execute(param, route, rng);
  if (outcome_out) *outcome_out = oc;
  return true;
}

int BattleMap::enemy_step(Rng& rng, const std::function<bool(int)>& talk, EnemyAction* act) {
  while (enemy_cursor_ < kUnits) {
    const UnitRec& e = units_[static_cast<size_t>(enemy_cursor_)];
    if (e[uf::kId] == 0 || e[uf::kAi] == 1 || e[uf::kAi] == 7 || !hostile(enemy_cursor_, 0)) {
      ++enemy_cursor_;
      continue;
    }
    break;
  }
  if (enemy_cursor_ >= kUnits) {
    turn_reset();
    return 2;
  }
  const int slot = enemy_cursor_++;
  UnitRec& u = units_[static_cast<size_t>(slot)];
  if (incapacitated_move(u[uf::kStatus]) || (game == Game::FT2 && u[uf::kStatus] == 9)) return 0;  // FT2 FUN_0040b850
  const int32_t acted0 = i32(u, kActedFlag), moved0 = i32(u, kMovedFlag);
  if (act) {
    act->slot = slot;
    act->before = u;
  }
  ActionOutcome oc;
  pending_.active = false;
  if (!ai_act(slot, rng, talk, act ? &act->path : nullptr, act ? &act->param : nullptr, &oc)) {
    if (!pending_.active) return 0;
    pending_.acted0 = acted0;
    pending_.moved0 = moved0;
    return 3;
  }
  if (act) act->charge = oc.charge;
  // 이동만 했거나 행동만 했으면 같은 유닛을 한 번 더
  if (i32(u, kMovedFlag) != moved0 && i32(u, kActedFlag) == 0) --enemy_cursor_;
  if (i32(u, kActedFlag) != acted0 && i32(u, kMovedFlag) == 0) --enemy_cursor_;
  return 1;
}

int BattleMap::enemy_resume(Rng& rng, EnemyAction* act, bool run) {
  if (!pending_.active) return 0;
  pending_.active = false;
  if (!run) return 0;
  const ActionOutcome oc = execute(pending_.param, pending_.route, rng);
  if (act) act->charge = oc.charge;
  const UnitRec& u = units_[static_cast<size_t>(pending_.slot)];
  if (i32(u, kMovedFlag) != pending_.moved0 && i32(u, kActedFlag) == 0) --enemy_cursor_;
  if (i32(u, kActedFlag) != pending_.acted0 && i32(u, kMovedFlag) == 0) --enemy_cursor_;
  return 1;
}

void BattleMap::check_end(bool& game_over, bool& complete) const {
  int alive = 0;
  for (int i = 0; i < 10; ++i) {
    const UnitRec& u = units_[static_cast<size_t>(i)];
    if (u[uf::kId] != 0 && !incapacitated_move(u[uf::kStatus]) && !(game == Game::FT2 && u[uf::kStatus] == 9)) ++alive;
  }
  game_over = alive == 0;
  int enemies = 0;
  for (int i = 10; i < kUnits; ++i) {
    const UnitRec& u = units_[static_cast<size_t>(i)];
    if (game == Game::FT2 && u[uf::kStatus] == 9) continue;  // FT2 FUN_00413fe0 단계 10
    if (u[uf::kId] != 0 && u[uf::kHp] > 0 && u[uf::kAi] != 1 && u[uf::kAi] != 7) ++enemies;
  }
  complete = enemies == 0;
}

void BattleMap::turn_reset() {
  const auto decay = [](int16_t& v) {
    if (v != 0) v = static_cast<int16_t>((std::abs(static_cast<int>(v)) - 1) * (v < 0 ? -1 : 1));
  };
  for (UnitRec& u : units_) {
    if (u[uf::kId] == 0) continue;
    for (int w = kMovedFlag; w < kMovedFlag + 4; ++w) u[static_cast<size_t>(w)] = 0;
    const int maxmp = u[uf::kMaxMp];
    u[uf::kMp] = static_cast<int16_t>(std::min(c_div(maxmp + 9, 10) + u[uf::kMp], maxmp));
    for (int w = uf::kBuffAtk; w <= uf::kBuffAgi; ++w) decay(u[static_cast<size_t>(w)]);
  }
}

bool BattleMap::status_step(Rng& rng) {
  targets_.clear();
  while (true) {
    const int p = status_cursor_++;
    if (p >= kUnits) return true;  // 원본은 유닛 배열 뒤 메모리를 읽는다
    UnitRec& u = units_[static_cast<size_t>(p)];
    if (u[uf::kId] == 0) {
      if (p < status_end_) return true;  // 범위 안 빈 칸에서 끝 (범위 밖 유닛은 계속 처리됨)
      continue;
    }
    // 항목 0번은 지난 행동의 나머지 칸(+4·+8·+0x10·+0x18)을 그대로 둔다
    TargetEntry& e = targets_[0];
    int counter = i32(u, kCounter32);
    switch (u[uf::kStatus]) {
      case 2: {  // 독: 최대 HP/10 + 1 (HP까지)
        const int dmg = std::min(c_div(u[uf::kMaxHp], 10) + 1, static_cast<int>(u[uf::kHp]));
        e.slot = p;
        e.hit = 0;
        e.result = dmg;
        targets_.set_size(1);
        u[uf::kHp] = static_cast<int16_t>(u[uf::kHp] - dmg);
        if (u[uf::kHp] == 0) u[uf::kStatus] = 1;
        return false;
      }
      case 3:
      case 6:
        counter = std::max(counter - 0xF, 0);
        break;
      case 5:
      case 7:
      case 8:
        counter = std::max(counter - 10, 0);
        break;
      case 0xB:  // FT2 FUN_004179f0: LEVITATE는 20씩, 풀리면 결과 90011
        if (game != Game::FT2) {
          targets_.clear();
          return false;
        }
        counter = std::max(counter - 0x14, 0);
        break;
      default:
        targets_.clear();
        return false;
    }
    u[kCounter32] = static_cast<int16_t>(counter & 0xFFFF);
    u[kCounter32 + 1] = static_cast<int16_t>(static_cast<uint32_t>(counter) >> 16);
    if (counter < rng.next(100)) {
      e.slot = p;
      e.hit = 0;
      e.result = u[uf::kStatus] == 0xB ? 90011 : 90007;
      targets_.set_size(1);
      u[uf::kStatus] = 0;
    }
    return false;
  }
}

bool BattleMap::show_results() {
  if (targets_.empty()) return false;
  for (const TargetEntry& e : targets_) {
    if (e.slot < 0 || e.result >= 90000) continue;
    if (slot_ >= 0) {
      UnitRec& a = units_[static_cast<size_t>(slot_)];
      a[0x32] = 0;
      a[0x33] = 0;
    }
  }
  return true;
}

void BattleMap::pickup(int slot, const std::function<void(int)>& gold,
                       const std::function<bool(int, int)>& give, const std::function<void(int, int)>& notify) {
  const UnitRec& u = units_[static_cast<size_t>(slot)];
  const int ux = unit_x(u), uy = unit_y(u);
  for (int o : units_in(ux, uy, 0, 1)) {
    UnitRec& e = units_[static_cast<size_t>(o)];
    if (e[uf::kAi] != 7) continue;
    const int d = std::abs(ux - unit_x(e)) + std::abs(uy - unit_y(e));
    if (d == 0) {
      if (e[14] == 0) {
        if (gold) gold(e[15]);
        if (notify) notify(0, static_cast<uint16_t>(e[15]));
        e = UnitRec{};
      } else {
        const int it = static_cast<uint16_t>(e[14]);
        if (notify) notify(1, it);
        if (give && give(slot, e[14])) {
          e = UnitRec{};
          if (notify && game == Game::FT2) notify(4, it);  // FT2 FUN_004069b0: 이벤트 getNNN (아이템 번호)
        } else if (notify) {
          notify(2, 0);
        }
      }
    } else if (d == 1 && e[uf::kStatus] == (game == Game::FT2 ? 9 : 10)) {  // 숨은 오브젝트 (FT2 상태 9)
      e[uf::kStatus] = 0;  // 숨은 오브젝트 드러남
      if (notify) notify(3, 0);
    }
  }
}

void BattleTurn::handle_results() {
  last_resolve_ = ResolveOutcome{};
  if (!map_.show_results()) return;
  const ResolveOutcome o = map_.resolve(rng_, game_);
  last_resolve_ = o;
  if (hooks_.final_check && game_ == Game::FT2) {
    // FT2 FUN_00413fe0 단계 4: 대상마다 있는 라벨을 차례로 (이벤트가 끝나면 다음 대상). "A|B"는 A가 없을 때 B.
    // 단계 9: 레벨업하면 이벤트 0번 파일의 levelupNN. 단계 10은 final_check
    for (const auto& [target, g] : o.steps) {
      // 대상·행동자 표시 (특수 29·2A·2B·2E, 유닛 번호 24)
      if (hooks_.run_event) hooks_.run_event(-4, "#bevt " + std::to_string(target) + " " + std::to_string(o.actor));
      for (size_t p = 0, q; !g.empty() && p <= g.size(); p = q + 1) {
        q = g.find('|', p);
        if (q == std::string::npos) q = g.size();
        const std::string l = g.substr(p, q - p);
        if (hooks_.has_label && !hooks_.has_label(l)) continue;
        if (hooks_.run_event) hooks_.run_event(-1, l);
        break;
      }
    }
    if (!o.levelup_label.empty() && hooks_.run_event) hooks_.run_event(0, o.levelup_label);
    hooks_.final_check();
    return;
  }
  if (hooks_.final_check) {
    // 원본 FUN_004223ca: 단계 3에서 BEAT/AFTER마다 FUN_0042f0a0 — 이벤트가 실행 중이면 시작하지 않으므로 있는 첫 라벨
    // 하나만. 그 이벤트가 끝난 뒤 단계 8에서 GAMEOVER·COMPLETE를 판정 (이벤트가 바꾼 유닛 상태로)
    for (const std::string& l : o.labels) {
      if (l == "COMPLETE") continue;
      if (hooks_.has_label && !hooks_.has_label(l)) continue;
      if (hooks_.run_event) hooks_.run_event(-1, l);
      break;
    }
    hooks_.final_check();
    return;
  }
  for (const std::string& l : o.labels) {
    if (l == "COMPLETE") continue;
    if (hooks_.run_event) hooks_.run_event(-1, l);
  }
  if (o.game_over) {
    game_over_ = true;
    // FT1: 이벤트 99 ('c'). FT2 FUN_00413fe0 단계 10: FUN_0043cfb0(0, "GAMEOVER") = 이벤트 0번 파일의 gameover
    // (over1·over2 그림 → title 그림 → 특수 14로 이벤트 번호 0 → 불러오기). EVENT99의 "안녕 여러분" gameover는 쓰지 않는다
    if (hooks_.run_event) hooks_.run_event(map_.game == Game::FT2 ? 0 : 99, "GAMEOVER");
  }
  if (!o.labels.empty() && o.labels.back() == "COMPLETE" && hooks_.run_event) hooks_.run_event(-1, "COMPLETE");
}

void BattleTurn::status_phase(bool allies) {
  map_.begin_status(allies);
  while (!map_.status_step(rng_)) handle_results();
}

void BattleTurn::start_turn() {
  if (hooks_.save) hooks_.save(31);
  ++state_.turn;
  if (hooks_.turn_banner) hooks_.turn_banner(state_.turn + 1);
}

void BattleTurn::end_player_turn() {
  begin_end_turn();
  for (int guard = 0; guard < 100000; ++guard) {
    const Step r = step();
    if (r == Step::Done) break;
    if (r == Step::EnemyActed || r == Step::StatusResult) finish_action();
  }
}

void BattleTurn::begin_end_turn() {
  phase_ = Phase::EnemyStatus;
  map_.begin_status(false);  // 적(10~49번) 상태이상
}

BattleTurn::Step BattleTurn::step() {
  if (game_over_) {  // GAMEOVER 이벤트가 진행을 가져감
    phase_ = Phase::Idle;
    return Step::Done;
  }
  switch (phase_) {
    case Phase::Idle:
      return Step::Done;
    case Phase::EnemyStatus:
      if (!map_.status_step(rng_)) return map_.targets().empty() ? Step::Working : Step::StatusResult;
      map_.begin_enemy_turn();
      phase_ = Phase::Enemy;
      return Step::Working;
    case Phase::Enemy: {
      const auto talk = [this](int id) {
        char name[16];
        std::snprintf(name, sizeof name, "battle%02d", id);
        // 원본은 전투 대화 이벤트를 먼저 실행하고, 대화가 op 24로 끝나면 FUN_004233ba(−1)로 미룬 행동을 잇는다
        if (hooks_.has_label && hooks_.has_label(name) && hooks_.run_event) {
          hooks_.run_event(-1, name);
          return true;
        }
        return false;
      };
      action_ = BattleMap::EnemyAction{};
      const int r = map_.enemy_step(rng_, talk, &action_);
      if (r == 3) {  // 대화 이벤트 뒤에 행동 (화면이 이벤트를 다 돌린 뒤 다음 step)
        phase_ = Phase::EnemyTalk;
        return Step::Working;
      }
      if (r == 2) {  // 끝 (전원 초기화 포함)
        phase_ = Phase::AllyStatus;
        map_.begin_status(true);  // 아군(0~9번) 상태이상
        return Step::Working;
      }
      return r == 1 ? Step::EnemyActed : Step::Working;
    }
    case Phase::EnemyTalk: {
      phase_ = Phase::Enemy;
      const bool run = hooks_.talk_resume ? hooks_.talk_resume() : true;
      return map_.enemy_resume(rng_, &action_, run) == 1 ? Step::EnemyActed : Step::Working;
    }
    case Phase::AllyStatus:
      if (!map_.status_step(rng_)) return map_.targets().empty() ? Step::Working : Step::StatusResult;
      phase_ = Phase::Idle;
      start_turn();
      return Step::Done;
  }
  return Step::Done;
}

void BattleTurn::after_player_action(int slot) {
  handle_results();
  map_.pickup(
      slot,
      [this](int g) {
        int64_t v = static_cast<int64_t>(state_.money) + g;
        if (v > 999998) v = 999999;
        if (v < 1) v = 0;
        state_.money = static_cast<int32_t>(v);
      },
      [this](int who, int item) { return give_item_to(state_, t_, state_.units[static_cast<size_t>(who)], item, 1); },
      [this](int kind, int value) {
        if (kind == 4) {
          char label[16];
          std::snprintf(label, sizeof label, "get%03d", value);
          if (hooks_.run_event && (!hooks_.has_label || hooks_.has_label(label))) hooks_.run_event(-1, label);
          return;
        }
        if (!hooks_.message) return;
        char text[96];
        if (game_ == Game::FT2) {  // FT2 문구 (DAT_0044971c, DAT_00449768, DAT_00449738, DAT_0044970c)
          switch (kind) {
            case 0:
              std::snprintf(text, sizeof text, XS(0x00000000u, 0x0044971Cu, 25), value);
              break;
            case 1:
              std::snprintf(text, sizeof text, XS(0x00000000u, 0x00449768u, 21),
                            static_cast<size_t>(value) < t_.items.size() ? t_.items[static_cast<size_t>(value)].name.c_str() : "");
              break;
            case 2:
              hooks_.message(XS(0x00000000u, 0x00449738u, 37).c(), nullptr);
              return;
            default:
              hooks_.message(XS(0x00000000u, 0x0044970Cu, 12).c(), "find");
              return;
          }
          hooks_.message(text, "find");
          return;
        }
        switch (kind) {
          case 0:  // DAT_00452fd0 "%dGold를(을) 손에 넣었다"
            std::snprintf(text, sizeof text, XS(0x00452FD0u, 0x00000000u, 24), value);
            break;
          case 1:  // DAT_00452f94 "%s를(을) 손에 넣었다"
            std::snprintf(text, sizeof text, XS(0x00452F94u, 0x00000000u, 20),
                          static_cast<size_t>(value) < t_.items.size() ? t_.items[static_cast<size_t>(value)].name.c_str() : "");
            break;
          case 2:  // DAT_00452fac "그러나，더 이상 가질 수는 없었다" (소리 없음)
            hooks_.message(XS(0x00452FACu, 0x00000000u, 32).c(), nullptr);
            return;
          default:  // DAT_00452ff4 "뭔가 찾았다！"
            hooks_.message(XS(0x00452FF4u, 0x00000000u, 13).c(), "find");
            return;
        }
        hooks_.message(text, "find");  // 소리 find (상자보다 먼저)
      });
}

}  // namespace ft
