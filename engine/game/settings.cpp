#include "game/settings.h"

#include <sstream>

namespace ft {

namespace {
struct Key {
  const char* name;
  bool Settings::*flag;
};
const Key kKeys[] = {
    {"ExchangeButton", &Settings::exchange_button},
    {"DisableZoom", &Settings::disable_zoom},
    {"DisablePaletteAnime", &Settings::disable_palette_anime},
    {"DisableEffectAnime", &Settings::disable_effect_anime},
    {"DisableBattleEnemy", &Settings::disable_battle_enemy},
    {"DisableBattleFriend", &Settings::disable_battle_friend},
    {"EnablePermiation", &Settings::enable_permeation},  // 원본 철자 그대로
    {"CompleteFlag", &Settings::complete_flag},
    {"PadCursorGreen", &Settings::pad_cursor_green},
    {"CheatMove2", &Settings::cheat_move2},
    {"CheatExp4", &Settings::cheat_exp4},
};
}  // namespace

std::string Settings::to_text() const {
  std::ostringstream o;
  for (const Key& k : kKeys) o << k.name << '=' << ((this->*k.flag) ? 1 : 0) << '\n';
  o << "MusicDevice=" << music_device << '\n';
  return o.str();
}

Settings Settings::parse(const std::string& text) {
  Settings s;
  std::istringstream in(text);
  std::string line;
  while (std::getline(in, line)) {
    const size_t eq = line.find('=');
    if (eq == std::string::npos) continue;
    const std::string key = line.substr(0, eq);
    int v = 0;
    try {
      v = std::stoi(line.substr(eq + 1));
    } catch (const std::exception&) {
      continue;
    }
    for (const Key& k : kKeys)
      if (key == k.name) s.*k.flag = v != 0;
    if (key == "MusicDevice") s.music_device = v;
  }
  return s;
}

}  // namespace ft
