#include "game/rules.h"

#include <algorithm>
#include <cstdlib>
#include <stdexcept>

namespace ft {

namespace {
int16_t i16(int v) { return static_cast<int16_t>(static_cast<uint16_t>(v & 0xFFFF)); }
int sign(int v) { return (v > 0) - (v < 0); }

constexpr Item::Col kElemItem[3] = {Item::kElemFire, Item::kElemWind, Item::kElemLight};
constexpr Race::Col kElemRace[3] = {Race::kElemFire, Race::kElemWind, Race::kElemLight};

const Item& item(const GameTables& t, int i) { return t.items.at(static_cast<size_t>(i)); }
const Race& race(const GameTables& t, int i) { return t.races.at(static_cast<size_t>(i)); }
// FT2 FUN_00419b40: 장비 4칸 중 아이템 상태 열이 status인 것
bool has_item_status(const UnitRec& u, const GameTables& t, int status) {
  for (int slot : {uf::kWeapon, uf::kArmor, uf::kEquip1, uf::kEquip2})
    if (item(t, u[slot])[Item::kStatus] == status) return true;
  return false;
}

int sum_items(const UnitRec& u, const GameTables& t, Item::Col col, std::initializer_list<int> slots) {
  int s = 0;
  for (int slot : slots) s += item(t, u[slot])[col];
  return s;
}

int elem_total(const UnitRec& u, const GameTables& t, int k) {
  return sum_items(u, t, kElemItem[k], {uf::kWeapon, uf::kArmor, uf::kEquip1, uf::kEquip2}) +
         race(t, u[uf::kRace])[kElemRace[k]] + u[uf::kBuffElem0 + k];
}

void physical_base(const UnitRec& att, const UnitRec& dfn, const GameTables& t, int& a, int& d) {
  a = sum_items(att, t, Item::kAtk, {uf::kEquip2, uf::kEquip1, uf::kWeapon}) + att[uf::kBuffAtk] + att[uf::kAtk];
  d = sum_items(dfn, t, Item::kDef, {uf::kEquip1, uf::kEquip2, uf::kArmor}) + dfn[uf::kBuffDef] + dfn[uf::kDef];
}

void magic_base(const UnitRec& att, const UnitRec& dfn, const GameTables& t, int& a, int& d) {
  a = sum_items(att, t, Item::kInt, {uf::kWeapon, uf::kArmor, uf::kEquip1, uf::kEquip2}) + att[uf::kBuffInt] +
      att[uf::kInt];
  d = sum_items(dfn, t, Item::kRes, {uf::kWeapon, uf::kArmor, uf::kEquip1, uf::kEquip2}) + dfn[uf::kBuffRes] +
      dfn[uf::kRes];
}

int apply_element(int dmg, const ElemMod& mod) {
  if (!mod) return dmg;
  dmg = c_div((100 + mod->second) * dmg, 100);
  return dmg < 1 ? 1 : dmg;
}

// 기절, 석화, 냉동, 수면, 마비 (FT2는 상태 9도: FUN_004175b0 등)
bool incapacitated(int status, Game g) {
  return status == 1 || status == 4 || status == 5 || status == 3 || status == 8 || (g == Game::FT2 && status == 9);
}
// 주인공 번호: 상태이상이 걸리는 적 쪽 예외 (FT1 FUN_0043e8f3 10, FT2 FUN_00419bf0 8)
int lead_id(const GameTables& t) { return t.game == Game::FT2 ? 8 : 10; }
}  // namespace

int32_t Rng::next(int32_t n) {
  s1_ = (s1_ % 177) * 171 - (s1_ / 177) * 2;
  s2_ = (s2_ % 176) * 172 - (s2_ / 176) * 35;
  s3_ = (s3_ % 178) * 170 - (s3_ / 178) * 63;
  if (s1_ < 0) s1_ += 30269;
  if (s2_ < 0) s2_ += 30307;
  if (s3_ < 0) s3_ += 30323;
  const int32_t total = s1_ + s2_ + s3_;
  return n > 0 ? total % n : total;
}

int c_div(int a, int b) { return a / b; }  // C++도 0 방향 절사

int unit_x(const UnitRec& u) {
  return static_cast<int>(static_cast<uint32_t>(static_cast<uint16_t>(u[4])) | (static_cast<uint32_t>(u[5]) << 16));
}
int unit_y(const UnitRec& u) {
  return static_cast<int>(static_cast<uint32_t>(static_cast<uint16_t>(u[6])) | (static_cast<uint32_t>(u[7]) << 16));
}

void level_up(UnitRec& u, const Race& r, Rng* rng) {
  static constexpr std::pair<int, Race::Col> kOrder[] = {
      {uf::kMaxHp, Race::kHpUp}, {uf::kMaxMp, Race::kMpUp}, {uf::kAtk, Race::kAtkUp}, {uf::kDef, Race::kDefUp},
      {uf::kInt, Race::kIntUp},  {uf::kRes, Race::kResUp},  {uf::kAgi, Race::kAgiUp},
  };
  for (const auto& [field, col] : kOrder) {
    const int up = r[col];
    const int r1 = rng ? rng->next(3) - 1 : 0;
    if (u[field] + up + r1 < 1000) {
      const int r2 = rng ? rng->next(3) - 1 : 0;
      u[field] = i16(u[field] + up + r2);
    } else {
      u[field] = 999;
    }
  }
  if (u[uf::kStatus] != 1) {
    u[uf::kHp] = u[uf::kMaxHp];
    u[uf::kMp] = u[uf::kMaxMp];
  }
}

void learn_magic(UnitRec& u, const GameTables& t, Game game) {
  if (u[uf::kAi] != 0) return;
  if (game == Game::FT1 && u[uf::kRace] == 0xC) return;
  const uint32_t bit = 1u << ((static_cast<uint8_t>(u[uf::kId]) - 1u) & 0x1F);
  size_t k = uf::kMagic0;
  for (size_t i = 0; i < t.magic.size(); ++i) {
    const Magic& m = t.magic[i];
    const uint16_t learn = static_cast<uint16_t>(m[Magic::kLearnLevel]);
    if ((static_cast<uint16_t>(m[Magic::kUserMask]) & bit) == 0 || learn == 0 ||
        learn > static_cast<uint16_t>(u[uf::kLevel]))
      continue;
    if (k < u.size()) u[k] = static_cast<int16_t>(i);  // 원본은 칸 수를 검사하지 않는다
    ++k;
  }
}

int direction(int x1, int y1, int x2, int y2) {
  const int dx = x2 - x1, dy = y2 - y1;
  if (std::abs(dy) < std::abs(dx)) return dx < 0 ? 2 : 1;
  return dy < 0 ? 3 : 0;
}

int agi_total(const UnitRec& u, const GameTables& t) {
  return sum_items(u, t, Item::kAgi, {uf::kEquip2, uf::kEquip1, uf::kWeapon, uf::kArmor}) + u[uf::kAgi] +
         u[uf::kBuffAgi];
}

bool chance_roll(const UnitRec& a, const UnitRec& b, int base, Rng& rng, const GameTables& t) {
  if (base < 2) base = 1;
  if (incapacitated(b[uf::kStatus], t.game)) base *= 3;
  else if (b[uf::kDir] == a[uf::kDir]) base <<= 1;
  else if ((b[uf::kDir] ^ 3) != a[uf::kDir]) base += c_div(base, 2);
  int den = agi_total(b, t);
  if (den == 0) {
    if (t.game == Game::FT1) return false;  // FT1 원본은 0으로 나눠 죽는다 (민첩합 0)
    den = 1;                                // FT2 FUN_004175b0: 0이면 1로
  }
  int pct = c_div(agi_total(a, t) * base, den);
  if (pct < 2) pct = 1;
  return rng.next(100) < pct;
}

ElemMod element_modifier(const UnitRec& att, const UnitRec& dfn, const GameTables& t, const int src_elem[3]) {
  int best = -1, best_diff = -1;
  for (int k = 0; k < 3; ++k) {
    const int a = elem_total(att, t, k);
    if (a == 0) continue;
    const int d = elem_total(dfn, t, k);
    if (d == 0) continue;
    const int re = race(t, att[uf::kRace])[kElemRace[k]];
    if (sign(a) != sign(re) && sign(a) != sign(src_elem[k])) continue;
    if (std::abs(a - d) > best_diff) {
      best = k;
      best_diff = std::abs(a - d);
    }
  }
  if (best < 0) return std::nullopt;
  const int a = elem_total(att, t, best), d = elem_total(dfn, t, best);
  if ((a < 0) == (d < 0)) return std::make_pair(best, -c_div(std::abs(d) - std::abs(a) + 100, 4));  // 동속성: 감소
  return std::make_pair(best, c_div(std::abs(d - a), 2));  // 반속성: 증가
}

int exp_for_damage(const UnitRec& actor, const UnitRec& target, const GameTables& t, int damage) {
  const int base = race(t, target[uf::kRace])[Race::kExpValue];
  int e = c_div(base * damage, target[uf::kMaxHp]);
  if (target[uf::kHp] == 0) e += base;
  if (target[uf::kId] != lead_id(t)) e <<= 1;
  int pct = (target[uf::kLevel] - actor[uf::kLevel]) * 20 + 100;
  if (pct < 11) pct = 10;
  e = c_div(pct * e, 100);
  return e < 1 ? 1 : e;
}

AttackResult physical_attack(const UnitRec& att, UnitRec& dfn, int ax, int ay, const GameTables& t, Rng& rng,
                             int height_att, int height_def, bool charging, bool preset_flash) {
  const int dx = unit_x(dfn), dy = unit_y(dfn);
  const int facing = direction(ax, ay, dx, dy);
  int a, d;
  physical_base(att, dfn, t, a, d);
  int dmg = a - d >= 2 ? a - d : 1;
  const Item& weapon = item(t, att[uf::kWeapon]);
  const int src[3] = {weapon[Item::kElemFire], weapon[Item::kElemWind], weapon[Item::kElemLight]};
  AttackResult r;
  r.element = element_modifier(att, dfn, t, src);
  if (dfn[uf::kStatus] == 3) dfn[uf::kStatus] = 0;  // 수면은 공격받으면 깸
  if (!charging && chance_roll(att, dfn, 3, rng, t)) r.critical = true;
  if (!charging && !incapacitated(dfn[uf::kStatus], t.game) && chance_roll(dfn, att, 3, rng, t)) {
    dfn[uf::kDir] = i16(direction(dx, dy, ax, ay));
    r.hit = false;
    r.damage = kMiss;
    r.critical = false;
    return r;
  }
  const int wst = weapon[Item::kStatus];
  if ((dfn[uf::kAi] == 0 || dfn[uf::kId] == lead_id(t)) && wst != 0 && chance_roll(att, dfn, 20, rng, t)) {
    const int s = dfn[uf::kStatus];
    if (wst == 2 || wst == 3 || wst == 6 || wst == 7) {
      if (!incapacitated(s, t.game)) r.status = wst;
    } else if (wst == 4 || wst == 5) {
      if (!incapacitated(s, t.game) || s == 3 || s == 8) r.status = wst;
    } else if (wst == 8) {
      if (!incapacitated(s, t.game) || s == 3) r.status = wst;
    }
  }
  dmg = apply_element(dmg, r.element);
  int mult = charging ? 300 : 100;
  if (r.critical || preset_flash) mult += 80;  // 원본은 항목 +0x10(크리티컬 표시)을 본다
  if (dfn[uf::kDir] == facing) mult += 25;
  else if ((dfn[uf::kDir] ^ 3) != facing) mult += 15;
  mult += (height_att - height_def) * 2;
  dmg = c_div(dmg * mult, 100);
  if (dmg < 2) dmg = 1;
  if (dmg > dfn[uf::kHp]) dmg = dfn[uf::kHp];
  dfn[uf::kHp] = i16(dfn[uf::kHp] - dmg);
  if (dfn[uf::kHp] == 0) dfn[uf::kStatus] = 1;
  r.hit = true;
  r.damage = dmg;
  r.multiplier = mult;
  return r;
}

int magic_attack(const UnitRec& att, UnitRec& dfn, int magic_id, const GameTables& t) {
  const Magic& m = t.magic.at(static_cast<size_t>(magic_id));
  int a, d;
  if (m[Magic::kMpCost] < 1) physical_base(att, dfn, t, a, d);
  else magic_base(att, dfn, t, a, d);
  const int src[3] = {m[Magic::kElemFire], m[Magic::kElemWind], m[Magic::kElemLight]};
  const ElemMod elem = element_modifier(att, dfn, t, src);
  // 원본은 속성 3축이 모두 0이면 사거리 열까지 계속 찾는다
  int first = 0;
  for (Magic::Col c : {Magic::kElemFire, Magic::kElemWind, Magic::kElemLight, Magic::kRangeMin, Magic::kRangeMax}) {
    if (m[c] != 0) {
      first = m[c];
      break;
    }
  }
  if (first == 0) {
    // 원본은 레코드의 다음 워드(+0x22 이펙트 이름 12바이트, 그 뒤 열들)까지 0이 아닌 것을 찾는다
    std::string name = m.effect;
    name.resize(12, '\0');
    for (size_t k = 0; k + 1 < name.size() && first == 0; k += 2)
      first = static_cast<int16_t>(static_cast<uint8_t>(name[k]) | (static_cast<uint8_t>(name[k + 1]) << 8));
    for (Magic::Col c : {Magic::kSfx, Magic::kTarget, Magic::kArea, Magic::kUserMask})
      if (first == 0) first = m[c];
  }
  if (first == 0) throw std::runtime_error("magic: 속성값이 모두 0 (원본은 레코드 밖까지 읽음)");
  int dmg = a + std::abs(first) - d;
  if (dmg < 2) dmg = 1;
  dmg = apply_element(dmg, elem);
  if (dmg > dfn[uf::kHp]) dmg = dfn[uf::kHp];
  dfn[uf::kHp] = i16(dfn[uf::kHp] - dmg);
  if (dfn[uf::kHp] == 0) dfn[uf::kStatus] = 1;
  return dmg;
}

bool status_roll(const UnitRec& a, const UnitRec& b, int base, Rng& rng, const GameTables& t) {
  if (base < 2) base = 1;
  if (incapacitated(b[uf::kStatus], t.game)) base *= 3;
  else if (b[uf::kDir] == a[uf::kDir]) base <<= 1;
  else if ((b[uf::kDir] ^ 3) != a[uf::kDir]) base += c_div(base, 2);
  const auto both = [&](const UnitRec& u, Item::Col c1, Item::Col c2) {
    int s2 = 0;
    for (int slot : {uf::kWeapon, uf::kArmor, uf::kEquip1, uf::kEquip2}) s2 += item(t, u[slot])[c1] + item(t, u[slot])[c2];
    return s2;
  };
  const int num = both(a, Item::kInt, Item::kAgi) + a[uf::kAgi] + a[uf::kBuffInt] + a[uf::kInt] + a[uf::kBuffAgi];
  int den = both(b, Item::kRes, Item::kAgi) + b[uf::kAgi] + b[uf::kBuffRes] + b[uf::kBuffAgi] + b[uf::kRes];
  if (den == 0) {
    if (t.game == Game::FT1) return false;  // FT1 원본은 0으로 나눠 죽는다 (마항·민첩합 0)
    den = 1;                                // FT2 FUN_00417770: 0이면 1로
  }
  int pct = c_div(num * base, den);
  if (pct < 2) pct = 1;
  return rng.next(100) < pct;
}

namespace {
constexpr int kEffect = 90000, kNoEffect = 90006, kCured = 90007;
constexpr int kCounter = 0x34;  // +0x68: 상태이상 지속 카운터 (i32)
void set_counter(UnitRec& u) {
  u[kCounter] = 100;
  u[kCounter + 1] = 0;
}
int int_total(const UnitRec& u, const GameTables& t) {
  return sum_items(u, t, Item::kInt, {uf::kEquip2, uf::kEquip1, uf::kWeapon, uf::kArmor}) + u[uf::kBuffInt] + u[uf::kInt];
}
// 버프: 버프 = min(버프 + 능력/10 + 1, 능력/cap_div) (FT2 공격 버프 0x03은 능력/4)
void buff(UnitRec& u, int buff_field, int stat_field, int cap_div = 2) {
  const int v = u[buff_field] + c_div(u[stat_field], 10) + 1;
  u[buff_field] = i16(std::min(v, c_div(u[stat_field], cap_div)));
}
// FT2 FUN_004151d0의 마법 번호를 FT1 switch의 같은 처리 번호로 (FT2에만 있는 처리는 0x1000 + 번호, 없는 처리는 0)
int ft2_magic_case(int id) {
  switch (id) {
    case 0x13: return 0x0B;                 // 냉동
    case 0x0E: case 0x36: return 0x3F;      // +0x64 = 1
    case 0x1A: return 0x4A;                 // 마비 (바람 축)
    case 0x23: case 0x35: case 0x52: return 0x1000 + id;
    case 0x4E: case 0x54: case 0x55: case 0x56: case 0x57: case 0x58: case 0x59: return 0;
    default: return id;
  }
}
bool enemy_target(const UnitRec& d, const GameTables& t) { return d[uf::kAi] == 0 || d[uf::kId] == lead_id(t); }  // 상태이상이 걸리는 쪽
}  // namespace

void battle_calc(UnitRec& att, UnitRec& dfn, CalcEntry& e, int param, const GameTables& t, Rng& rng, int h_att,
                 int h_def, int target_slot, int first_result) {
  e.result = 0;
  const int st = dfn[uf::kStatus];
  const bool down = st == 1 || dfn[uf::kAi] == 7;
  const bool ft2 = t.game == Game::FT2;
  if (param > 999) {  // 아이템
    const Item& it = item(t, param - 1000);
    // FT2 능력 상승 0x483~0x488, 상태 풀기 0x48B (FT1 0x497~0x49C, 0x49F)
    int ip = param;
    if (ft2) ip = ip >= 0x483 && ip <= 0x488 ? ip + 0x14 : (ip == 0x48B ? 0x49F : (ip >= 0x497 && ip <= 0x49F ? 0 : ip));
    if (target_slot >= 10) return;  // 아군 칸(0~9번)에만
    if (down && it[Item::kStatus] != 1) {
      e.result = kNoEffect;
      return;
    }
    if (it[Item::kHealHp] > 0) {
      const int v = std::min<int>(it[Item::kHealHp], dfn[uf::kMaxHp] - dfn[uf::kHp]);
      e.result = -v;
      dfn[uf::kHp] = i16(dfn[uf::kHp] + v);
    }
    if (it[Item::kHealMp] > 0) {
      const int v = std::min<int>(it[Item::kHealMp], dfn[uf::kMaxMp] - dfn[uf::kMp]);
      dfn[uf::kMp] = i16(dfn[uf::kMp] + v);
      if (it[Item::kHealHp] == 0) e.result = -v;
    }
    const auto up = [&](int field, int code) {
      int v = dfn[field] + 5;
      if (v > 998) v = 999;
      dfn[field] = i16(v);
      e.result = code;
    };
    switch (ip) {
      case 0x3EE:
        e.result = dfn[uf::kStatus] == 0 ? kNoEffect : kCured;
        dfn[uf::kStatus] = 0;
        return;
      case 0x3EF:
        if (st == 1 || st == 3) {
          e.result = kCured;
          dfn[uf::kStatus] = 0;
        } else {
          e.result = kNoEffect;
        }
        return;
      case 0x3F0:
      case 0x3F1:
        if (st == 1 || st == 5) {
          e.result = kCured;
          dfn[uf::kStatus] = 0;
        } else {
          e.result = kNoEffect;
        }
        return;
      case 0x497: up(uf::kMaxHp, 90008); return;
      case 0x498: up(uf::kMaxMp, 90009); return;
      case 0x499: up(uf::kAtk, 90001); return;
      case 0x49A: up(uf::kDef, 90002); return;
      case 0x49B: up(uf::kInt, 90003); return;
      case 0x49C: up(uf::kRes, 90004); return;
      case 0x49F: dfn[uf::kStatus] = 0; return;
      default: break;
    }
    if (it[Item::kStatus] == 0) return;
    if (dfn[uf::kStatus] != it[Item::kStatus]) {
      e.result = kNoEffect;
      return;
    }
    if (e.result == 0) e.result = kCured;
    dfn[uf::kStatus] = 0;
    return;
  }
  // 축 k의 (행동자 속성합 − 대상 속성합)
  const auto ediff = [&](int k) { return elem_total(att, t, k) - elem_total(dfn, t, k); };
  const bool incap = incapacitated(st, t.game);
  bool damage = true;
  switch (ft2 ? ft2_magic_case(param) : param) {
    case 1:
    case 9:
    case 0x47:  // 냉동 녹이기 후 피해
      if (st == 5) dfn[uf::kStatus] = 0;
      break;
    case 2:
    case 10: {  // 냉동(2)·독(10) 치료
      const int cure = param == 2 ? 5 : 2;
      if (st == cure) {
        e.result = kCured;
        dfn[uf::kStatus] = 0;
      } else {
        e.result = kNoEffect;
      }
      damage = false;
      break;
    }
    case 3: buff(dfn, uf::kBuffAtk, uf::kAtk, ft2 ? 4 : 2); e.result = 90001; damage = false; break;
    case 0x21: buff(dfn, uf::kBuffDef, uf::kDef); e.result = 90002; damage = false; break;
    case 0x2C: buff(dfn, uf::kBuffRes, uf::kRes); e.result = 90004; damage = false; break;
    case 0x15: buff(dfn, uf::kBuffAgi, uf::kAgi); e.result = 90005; damage = false; break;
    case 5:
    case 0x33:  // 마비 (불 축)
      if (enemy_target(dfn, t) && (!incap || st == 3) && status_roll(att, dfn, ediff(0) + 0x1E, rng, t)) {
        set_counter(dfn);
        dfn[uf::kStatus] = 8;
      }
      break;
    case 0x0B:
    case 0x0C:
    case 0x48:
    case 0x4E:
    case 0x54:  // 냉동 (불 축)
      if (enemy_target(dfn, t) && (!incap || st == 3 || st == 8) && status_roll(att, dfn, 0x1E - ediff(0), rng, t)) {
        set_counter(dfn);
        dfn[uf::kStatus] = 5;
      }
      break;
    case 0x0D:
    case 0x2D:  // 상태 치료
      if (st == 1 || dfn[uf::kAi] == 7 || st == 0) {
        e.result = kNoEffect;
      } else {
        e.result = kCured;
        dfn[uf::kStatus] = 0;
      }
      damage = false;
      break;
    case 0x16:
    case 0x20:
    case 0x28:  // 회복
      if (!down) {
        const int v = std::min(int_total(att, t), dfn[uf::kMaxHp] - dfn[uf::kHp]);
        e.result = -v;
        dfn[uf::kHp] = i16(dfn[uf::kHp] + v);
      }
      damage = false;
      break;
    case 0x17:  // 침묵 (바람 축)
      if (enemy_target(dfn, t) && !incap && status_roll(att, dfn, ediff(1) + 0x28, rng, t)) {
        set_counter(dfn);
        dfn[uf::kStatus] = 6;
        e.result = kEffect;
      } else {
        e.result = kNoEffect;
      }
      damage = false;
      break;
    case 0x18:  // 수면 (바람 축). 성공해도 결과값은 0 (FT2는 90000)
      if (enemy_target(dfn, t) && !incap && status_roll(att, dfn, ediff(1) + 0x1E, rng, t)) {
        set_counter(dfn);
        dfn[uf::kStatus] = 3;
        if (ft2) e.result = kEffect;
      } else {
        e.result = kNoEffect;
      }
      damage = false;
      break;
    case 0x19:  // 다시 행동: +0x5C, +0x60 = 0
      for (int w = 0x2E; w <= 0x31; ++w) dfn[static_cast<size_t>(w)] = 0;
      e.result = kEffect;
      damage = false;
      break;
    case 0x1C:  // 침묵 (판정 없음)
      if (enemy_target(dfn, t) && !incap) {
        set_counter(dfn);
        dfn[uf::kStatus] = 6;
        e.result = kEffect;
      } else {
        e.result = kNoEffect;
      }
      damage = false;
      break;
    case 0x1F:  // 돌려세우기 (바람 축)
      if (incap || !status_roll(att, dfn, 0x3C - ediff(1), rng, t)) {
        e.result = kNoEffect;
      } else {
        dfn[uf::kDir] = att[uf::kDir];
        e.result = kEffect;
      }
      damage = false;
      break;
    case 0x22:
    case 0x49:
    case 0x55:  // 독 (바람 축)
      if (enemy_target(dfn, t) && !incap && status_roll(att, dfn, 0x28 - ediff(1), rng, t)) {
        set_counter(dfn);
        dfn[uf::kStatus] = 2;
      }
      break;
    case 0x29:  // 부활: 지력합/2 (최대 HP까지)
      if (down) {
        const int v = std::min(c_div(int_total(att, t), 2), static_cast<int>(dfn[uf::kMaxHp]));
        e.result = -v;
        dfn[uf::kHp] = i16(dfn[uf::kHp] + v);
        dfn[uf::kStatus] = 0;
      }
      damage = false;
      break;
    case 0x2F:  // 완전 회복
      e.result = -(dfn[uf::kMaxHp] - dfn[uf::kHp]);
      dfn[uf::kHp] = i16(dfn[uf::kHp] - e.result);
      dfn[uf::kStatus] = 0;
      damage = false;
      break;
    case 0x32:
    case 0x4B:
    case 0x57:  // 석화 (빛 축). 주인공 대상은 종족 0x2D(FT2 0x32)면 제외
      if ((dfn[uf::kAi] == 0 || (dfn[uf::kRace] != (ft2 ? 0x32 : 0x2D) && dfn[uf::kId] == lead_id(t))) && (!incap || st == 3 || st == 8) &&
          status_roll(att, dfn, 0x14 - ediff(2), rng, t)) {
        set_counter(dfn);
        dfn[uf::kStatus] = 4;
      }
      break;
    case 0x34:
    case 0x58:  // 매료 (빛 축)
      if (enemy_target(dfn, t) && !incap && status_roll(att, dfn, 0x32 - ediff(2), rng, t)) {
        set_counter(dfn);
        dfn[uf::kStatus] = 7;
      }
      break;
    case 0x35:  // 수면 (빛 축)
      if (enemy_target(dfn, t) && !incap && status_roll(att, dfn, 0x1E - ediff(2), rng, t)) {
        set_counter(dfn);
        dfn[uf::kStatus] = 3;
      }
      break;
    case 0x37:
    case 0x51:  // 흡수: 자기 자신 항목이면 0번 항목 피해만큼 회복
      if (&att == &dfn) {
        const int v = std::min(static_cast<int>(dfn[uf::kMaxHp] - dfn[uf::kHp]), first_result);
        e.result = -v;
        dfn[uf::kHp] = i16(dfn[uf::kHp] + v);
        return;
      }
      break;
    case 0x3F:  // 돌격 준비 (+0x64 = 1)
      dfn[0x32] = 1;
      dfn[0x33] = 0;
      e.result = kEffect;
      damage = false;
      break;
    case 0x40: {  // 희생: 행동자 기절, 대상 부활
      att[uf::kHp] = 0;
      att[uf::kStatus] = 1;
      const int v = std::min(c_div(int_total(att, t), 2), static_cast<int>(dfn[uf::kMaxHp]));
      e.result = -v;
      dfn[uf::kHp] = i16(dfn[uf::kHp] + v);
      dfn[uf::kStatus] = 0;
      damage = false;
      break;
    }
    case 0x4A:
    case 0x4F:
    case 0x52:
    case 0x56:
    case 0x59:  // 마비 (바람 축)
      if (enemy_target(dfn, t) && (!incap || st == 3) && status_roll(att, dfn, ediff(1) + 0x1E, rng, t)) {
        set_counter(dfn);
        dfn[uf::kStatus] = 8;
      }
      break;
    case 0x1023:  // FT2 LEVITATE: 상태 0이고 (필드가 아니거나 땅 종족·LEVITATE 장비 없음) → 상태 0xB, 카운터 (레벨+4)×5
      // 필드 모드 판정(DAT_004499bc == 1)은 전투 중 항상 참으로 본다
      if (st == 0 && race(t, dfn[uf::kRace])[Race::kMoveCost0] == 99 && !has_item_status(dfn, t, 0xB)) {
        dfn[uf::kStatus] = 0xB;
        const int v = (static_cast<uint16_t>(att[uf::kLevel]) + 4) * 5;
        dfn[kCounter] = i16(v & 0xFFFF);
        dfn[kCounter + 1] = i16(v >> 16);
        e.result = 90010;
      } else {
        e.result = kNoEffect;
      }
      return;
    case 0x1035:  // FT2 혼돈: 판정 성공하면 난수로 상태 (수면·침묵·독·마비·매료·냉동·석화)
      if (enemy_target(dfn, t) && !incap && status_roll(att, dfn, 0x1E - ediff(2), rng, t)) {
        set_counter(dfn);
        const int r = rng.next(100);
        if (r < 0x32) dfn[uf::kStatus] = 3;
        if (r < 0x28) dfn[uf::kStatus] = 6;
        if (r < 0x1E) dfn[uf::kStatus] = 2;
        if (r < 0x14) dfn[uf::kStatus] = 8;
        if (r < 10) dfn[uf::kStatus] = 7;
        if (r < 5) dfn[uf::kStatus] = 5;
        if (r < 1) dfn[uf::kStatus] = 4;
      }
      break;
    case 0x1052:  // FT2: 효과 표시만
      e.result = kEffect;
      return;
    default:
      break;
  }
  if (!damage) return;
  e.hit = 1;
  if (param == 0) {
    const bool charging = (static_cast<uint16_t>(att[0x32]) | (static_cast<uint32_t>(static_cast<uint16_t>(att[0x33])) << 16)) != 0;
    const AttackResult r = physical_attack(att, dfn, e.ax, e.ay, t, rng, h_att, h_def, charging, e.flash != 0);
    if (!r.hit) {
      e.flash = 0;
      e.hit = 0;
      e.result = kNoEffect;
      return;
    }
    if (r.critical) e.flash = 1;
    if (r.status) e.status = r.status;
    e.result = r.damage;
    return;
  }
  e.result = magic_attack(att, dfn, param, t);
}

bool is_special_magic_ft1(int id) {
  static constexpr int kIds[] = {1,  2,  3,  5,  9,  10, 11, 12, 13, 21, 22, 23, 24, 25, 28, 31,
                                 32, 33, 34, 40, 41, 44, 45, 47, 50, 51, 52, 53, 55, 63, 64, 71,
                                 72, 73, 74, 75, 78, 79, 81, 82, 84, 85, 86, 87, 88, 89};
  for (int k : kIds)
    if (k == id) return true;
  return false;
}

}  // namespace ft
