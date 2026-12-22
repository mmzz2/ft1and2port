#include "game/state.h"

#include <algorithm>
#include <cstring>

namespace ft {

namespace {

constexpr size_t kUnitBytes = 124;
constexpr size_t kUnitsBytes = kUnitBytes * 50;  // 0x1838
constexpr size_t kFt1Header = 0x194;
constexpr size_t kFt2Header = 0x1D4;
constexpr size_t kFt2Extra = 0xB4;

struct Layout {
  size_t header, vars, vars_bytes, time, bgm, money, inventory;
};
constexpr Layout kFt1{kFt1Header, 0x08, 0x32, 0x3A, 0x4A, 0x4C, 0x50};
constexpr Layout kFt2{kFt2Header, 0x28, 200, 0x5A, 0x6A, 0x6C, 0x70};
const Layout& layout(Game g) { return g == Game::FT1 ? kFt1 : kFt2; }

void wr16(Bytes& b, size_t o, int v) {
  b[o] = static_cast<uint8_t>(v);
  b[o + 1] = static_cast<uint8_t>(v >> 8);
}
void wr32(Bytes& b, size_t o, int32_t v) {
  const auto u = static_cast<uint32_t>(v);
  for (int i = 0; i < 4; ++i) b[o + i] = static_cast<uint8_t>(u >> (8 * i));
}
void wrstr(Bytes& b, size_t o, const std::string& s, size_t max) {  // lstrcpyA (31자 + NUL까지만 쓴다)
  const size_t n = std::min(s.size(), max - 1);
  std::memcpy(b.data() + o, s.data(), n);
  b[o + n] = 0;
}

size_t file_size(Game g) {
  return g == Game::FT1 ? kFt1Header + kUnitsBytes : kFt2Header + kUnitsBytes + kFt2Extra;
}

void check(const Bytes& d, Game g) {
  if (d.size() != file_size(g)) throw FormatError("세이브: 파일 크기 " + std::to_string(d.size()));
  if (rd_u32(d, 0) != layout(g).header) throw FormatError("세이브: 헤더 크기가 다름");
  if (g == Game::FT2 && rd_u32(d, kFt2Header + kUnitsBytes) != kFt2Extra)
    throw FormatError("세이브: 끝 블록 크기가 다름");
}

}  // namespace

int TownState::time_of_day(int set) {
  if (set != 0) {
    night = set == 3;
    evening = set == 2;
  }
  if (night == 0) return evening == 0 ? 1 : 2;
  return 3;
}

void new_game(GameState& s, Game game) {
  s.game = game;
  for (auto& u : s.units) u.fill(0);
  s.money = 200;
  s.town = TownState{};
  if (game == Game::FT1) {
    s.event_no = 1;
    s.turn = 0;
  } else {
    s.turn = -1;  // DAT_0044921c = −1 (event_no는 그대로: 프로세스 시작 값 0)
  }
}

EventEntry new_game_entry(Game game) { return game == Game::FT1 ? EventEntry{1, "begin"} : EventEntry{0, "begin"}; }

EventEntry restart_entry(const GameState& s) {
  if (s.game == Game::FT2 && s.turn < 0) return {0, "Restart"};
  return {s.event_no, "Restart"};
}

Bytes write_save(const GameState& s, const SaveTime& time) {
  const Layout& L = layout(s.game);
  Bytes b(file_size(s.game), 0);
  wr32(b, 0, static_cast<int32_t>(L.header));
  wr16(b, 4, s.event_no);
  if (s.game == Game::FT1) {
    wr16(b, 6, s.turn);
  } else {
    wrstr(b, 6, s.episode, 32);
    wr16(b, 0x26, s.turn);
    wrstr(b, 0x1B4, s.objective, 32);
  }
  // 원본 순서: 변수 → 소지품 → 시각 → BGM → 소지금 (FT2는 뒤의 것이 변수 25번부터를 덮는다)
  for (size_t i = 0; i < L.vars_bytes / 2; ++i) wr16(b, L.vars + 2 * i, s.vars[i]);
  for (size_t i = 0; i < s.inventory.size(); ++i) wr16(b, L.inventory + 2 * i, s.inventory[i]);
  for (size_t i = 0; i < 8; ++i) wr16(b, L.time + 2 * i, time[i]);
  wr16(b, L.bgm, s.bgm);
  wr32(b, L.money, s.money);
  for (size_t u = 0; u < 50; ++u)
    for (size_t w = 0; w < 62; ++w) wr16(b, L.header + u * kUnitBytes + 2 * w, s.units[u][w]);
  if (s.game == Game::FT2) {
    const size_t o = kFt2Header + kUnitsBytes;
    wr32(b, o, static_cast<int32_t>(kFt2Extra));
    wr32(b, o + 0x04, s.town.highlight);
    for (size_t i = 0; i < 20; ++i) wr32(b, o + 0x08 + 4 * i, s.town.hover[i]);
    for (size_t i = 0; i < 20; ++i) wr32(b, o + 0x58 + 4 * i, s.town.menu[i]);
    wr32(b, o + 0xA8, s.town.evening);
    wr32(b, o + 0xAC, s.town.flag_c72c);
    wr32(b, o + 0xB0, s.town.night);
  }
  return b;
}

GameState read_save(const Bytes& d, Game game, SaveTime* time) {
  check(d, game);
  const Layout& L = layout(game);
  GameState s;
  s.game = game;
  s.event_no = rd_i16(d, 4);
  if (game == Game::FT1) {
    s.event_no = rd_u16(d, 4);  // FT1: u32의 아래 16비트 (DAT_0045281c = & 0xFFFF)
    s.turn = rd_u16(d, 6);
  } else {
    s.episode = rd_cstr(d, 6, 32);
    s.turn = rd_i16(d, 0x26);
    s.objective = rd_cstr(d, 0x1B4, 32);
  }
  for (size_t i = 0; i < L.vars_bytes / 2; ++i) s.vars[i] = rd_i16(d, L.vars + 2 * i);
  for (size_t i = 0; i < s.inventory.size(); ++i) s.inventory[i] = rd_i16(d, L.inventory + 2 * i);
  if (time)
    for (size_t i = 0; i < 8; ++i) (*time)[i] = rd_u16(d, L.time + 2 * i);
  s.bgm = rd_i16(d, L.bgm);
  s.money = rd_i32(d, L.money);
  for (size_t u = 0; u < 50; ++u)
    for (size_t w = 0; w < 62; ++w) s.units[u][w] = rd_i16(d, L.header + u * kUnitBytes + 2 * w);
  if (game == Game::FT2) {
    const size_t o = kFt2Header + kUnitsBytes;
    s.town.highlight = rd_i32(d, o + 0x04);
    for (size_t i = 0; i < 20; ++i) s.town.hover[i] = rd_i32(d, o + 0x08 + 4 * i);
    for (size_t i = 0; i < 20; ++i) s.town.menu[i] = rd_i32(d, o + 0x58 + 4 * i);
    s.town.evening = rd_i32(d, o + 0xA8);
    s.town.flag_c72c = rd_i32(d, o + 0xAC);
    s.town.night = rd_i32(d, o + 0xB0);
  }
  return s;
}

SaveSummary summarize_save(const Bytes& d, Game game) {
  SaveSummary r;
  const GameState s = read_save(d, game, &r.time);
  r.event_no = s.event_no;
  r.turn = std::min(s.turn + 1, 999);
  r.episode = s.episode;
  return r;
}

namespace {
bool equipment_kind(const GameTables& t, int item) {
  if (item < 0 || static_cast<size_t>(item) >= t.items.size()) return false;  // 원본은 범위 검사 없음
  const int k = t.items[static_cast<size_t>(item)][Item::kKind];
  return k == 0 || k == 1 || k == 2;
}
int stack_limit(Game g) { return g == Game::FT1 ? 100 : 10000; }  // FT1 "99 < 합"이면 실패, FT2 "합 < 10000"
}  // namespace

bool give_item(GameState& s, const GameTables& t, int item, int count) {
  return give_item_to(s, t, s.units[0], item, count);  // 인자로 유닛 배열 처음(DAT_00472530)을 넘긴다
}

bool give_item_to(GameState& s, const GameTables& t, UnitRec& u, int item, int count) {
  if (equipment_kind(t, item)) {
    for (size_t w = 14; w < 18; ++w) {
      if (u[w] == 0) {
        u[w] = static_cast<int16_t>(item);
        return true;
      }
    }
    return false;
  }
  size_t i = 0;
  while (i < 80 && s.inventory[2 * i] != item) ++i;
  if (i == 80) {
    i = 0;
    while (i < 80 && s.inventory[2 * i] != 0) ++i;
  }
  if (i == 80 || s.inventory[2 * i + 1] + count >= stack_limit(s.game)) return false;
  s.inventory[2 * i] = static_cast<int16_t>(item);
  s.inventory[2 * i + 1] = static_cast<int16_t>(s.inventory[2 * i + 1] + count);
  return true;
}

void take_item(GameState& s, const GameTables& t, int item, int count) {
  if (equipment_kind(t, item)) return;
  size_t i = 0;
  while (i < 80 && s.inventory[2 * i] != item) ++i;
  if (i == 80) return;
  if (s.inventory[2 * i + 1] + count >= stack_limit(s.game)) return;  // 원본 조건 그대로 (합으로 검사)
  s.inventory[2 * i + 1] = static_cast<int16_t>(s.inventory[2 * i + 1] - count);
  if (s.inventory[2 * i + 1] < 1) {
    s.inventory[2 * i] = 0;
    s.inventory[2 * i + 1] = 0;
  }
}

int item_count(const GameState& s, int item) {
  for (size_t i = 0; i < 80; ++i)
    if (s.inventory[2 * i] == item) return s.inventory[2 * i + 1];
  return 0;
}

UnitRec stage_record(const Bytes& d, size_t off) {
  UnitRec r{};
  for (size_t w = 0; w < 14; ++w) r[w] = rd_i16(d, off + 2 * w);
  r[14] = r[12];  // memcpy(+0x1C, +0x18, 4); memset(+0x18, 0, 4)
  r[15] = r[13];
  r[12] = r[13] = 0;
  return r;
}

int place_unit(GameState& s, const UnitRec& rec, const GameTables& t) {
  const bool ally = rec[uf::kAi] == 0;
  const int hi = ally ? 10 : 50;
  int slot = -1;
  if (ally) {
    for (int i = 0; i < 10 && slot < 0; ++i)
      if (static_cast<uint16_t>(s.units[i][uf::kId]) == static_cast<uint16_t>(rec[uf::kId])) slot = i;
  }
  if (slot >= 0) {
    UnitRec& u = s.units[slot];
    u[4] = rec[4];
    u[5] = rec[5];
    u[6] = rec[6];
    u[7] = rec[7];
    u[uf::kDir] = rec[uf::kDir];
    u[uf::kStatus] = rec[uf::kStatus];
  } else {
    for (int i = ally ? 0 : 10; i < hi && slot < 0; ++i)
      if (s.units[i][uf::kId] == 0) slot = i;
    if (slot < 0) return -1;
    UnitRec& u = s.units[slot];
    u = rec;
    const auto race = static_cast<uint16_t>(u[uf::kRace]);
    if (race < t.races.size() && u[uf::kAi] != 7) {
      const Race& r = t.races[race];
      u[uf::kMaxHp] = u[uf::kHp] = r[Race::kHp];
      u[uf::kMaxMp] = u[uf::kMp] = r[Race::kMp];
      u[uf::kAtk] = r[Race::kAtk];
      u[uf::kDef] = r[Race::kDef];
      u[uf::kInt] = r[Race::kInt];
      u[uf::kRes] = r[Race::kRes];
      u[uf::kAgi] = r[Race::kAgi];
      const bool enemy = u[uf::kAi] != 0;
      for (int lv = 1; lv < static_cast<uint16_t>(rec[uf::kLevel]); ++lv) {
        level_up(u, r, enemy ? &s.rng : nullptr);
        learn_magic(u, t, s.game);
      }
      if (u[uf::kStatus] == 1) {
        u[uf::kHp] = 0;
      } else if (u[uf::kStatus] != 0) {
        u[0x34] = 100;
        u[0x35] = 0;
      }
      u[uf::kExp] = static_cast<int16_t>((u[uf::kLevel] - 1) * 100);
      // 이름 없는 유닛은 종족의 마법 4개 (FT1 ID > 9, FT2 ID > 7)
      if (static_cast<uint16_t>(u[uf::kId]) > (s.game == Game::FT1 ? 9 : 7)) {
        u[uf::kMagic0 + 0] = r[Race::kMagic1];
        u[uf::kMagic0 + 1] = r[Race::kMagic2];
        u[uf::kMagic0 + 2] = r[Race::kMagic3];
        u[uf::kMagic0 + 3] = r[Race::kMagic4];
      }
    }
    for (size_t w = 0x38; w < 0x3E; ++w) u[w] = 0;  // 스프라이트 핸들
  }
  UnitRec& u = s.units[slot];
  u[0x2E] = 1;  // +0x5C = 1, +0x60 = 1 (i32)
  u[0x2F] = 0;
  u[0x30] = 1;
  u[0x31] = 0;
  return slot;
}

}  // namespace ft
