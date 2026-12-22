#include "game/tables.h"

#include "core/gamefs.h"

namespace ft {

namespace {
template <typename T>
std::vector<T> parse_named(const Bytes& d, size_t size) {
  if (d.size() % size) throw FormatError("표: 크기가 레코드의 배수가 아님");
  std::vector<T> out;
  for (size_t o = 0; o < d.size(); o += size) {
    T r;
    r.name = rd_cstr(d, o, 20);
    for (size_t i = 0; i < r.v.size(); ++i) r.v[i] = rd_i16(d, o + 20 + i * 2);
    out.push_back(std::move(r));
  }
  return out;
}
}  // namespace

GameTables GameTables::parse(const Bytes& item, const Bytes& race, const Bytes& magic, Game game) {
  GameTables t;
  t.game = game;
  t.items = parse_named<Item>(item, 56);
  t.races = parse_named<Race>(race, 86);
  const size_t msize = game == Game::FT1 ? 54 : 64;
  if (magic.size() % msize) throw FormatError("magic.dat: 크기가 레코드의 배수가 아님");
  for (size_t o = 0; o < magic.size(); o += msize) {
    Magic m;
    m.name = rd_cstr(magic, o, 20);
    for (int i = 0; i < 7; ++i) m.v[i] = rd_i16(magic, o + 20 + i * 2);
    m.effect = rd_cstr(magic, o + 34, 12);
    for (int i = 0; i < 4; ++i) m.v[7 + i] = rd_i16(magic, o + 46 + i * 2);
    t.magic.push_back(std::move(m));
  }
  return t;
}

GameTables GameTables::load(const GameFS& fs) {
  return parse(fs.read_required("data/item.dat"), fs.read_required("data/race.dat"), fs.read_required("data/magic.dat"),
               detect_game(fs));
}

}  // namespace ft
