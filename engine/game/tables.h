// 게임 표: data\item.dat, race.dat, magic.dat. 형식: docs/formats/TABLES.md
// 열 이름은 tools/ftlib/tables.py와 같다.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "core/bytes.h"
#include "game/text.h"

namespace ft {

class GameFS;

// ITEM: 이름 20 + i16 × 18 (56바이트)
struct Item {
  enum Col {
    kPrice, kHealHp, kHealMp, kAtk, kDef, kInt, kRes, kAgi, kElemFire, kElemWind, kElemLight,
    kC11, kRange, kKind, kC14, kC15, kStatus, kEquipMask, kCount
  };
  std::string name;  // CP949
  std::array<int16_t, kCount> v{};
  int16_t operator[](Col c) const { return v[c]; }
};

// RACE: 이름 20 + i16 × 33 (86바이트)
struct Race {
  enum Col {
    kExpValue, kHp, kHpUp, kMp, kMpUp, kAtk, kAtkUp, kDef, kDefUp, kInt, kIntUp, kRes, kResUp, kAgi, kAgiUp,
    kElemFire, kElemWind, kElemLight, kC18, kClimb, kDescend,
    kMoveCost0, kMagic1 = kMoveCost0 + 8, kMagic2, kMagic3, kMagic4, kCount
  };
  std::string name;
  std::array<int16_t, kCount> v{};
  int16_t operator[](Col c) const { return v[c]; }
};

// MAGIC: 이름 20 + i16 × 7 + 이펙트 이름 12 + i16 × 4 (FT1 54바이트, FT2 64바이트)
struct Magic {
  enum Col { kLearnLevel, kMpCost, kElemFire, kElemWind, kElemLight, kRangeMin, kRangeMax, kSfx, kTarget, kArea, kUserMask, kCount };
  std::string name, effect;
  std::array<int16_t, kCount> v{};
  int16_t operator[](Col c) const { return v[c]; }
};

struct GameTables {
  std::vector<Item> items;
  std::vector<Race> races;
  std::vector<Magic> magic;
  Game game = Game::FT1;

  static GameTables parse(const Bytes& item, const Bytes& race, const Bytes& magic, Game game);
  static GameTables load(const GameFS& fs);  // 없으면 FormatError
};

}  // namespace ft
