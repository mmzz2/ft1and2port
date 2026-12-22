#include "game/event_scene.h"
#include "game/exetext.h"
#include "game/rules.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <ctime>

namespace ft {

// ---------------------------------------------------------------- PaletteFader

void PaletteFader::fade(const Palette* src, int start, int count, int speed, uint32_t now) {
  const int end = std::min(256, start + count);
  for (int i = start; i < end; ++i) from_[i] = dest_[i];
  for (int i = start; i < end; ++i) dest_[i] = src ? (*src)[i] : target[i];
  if (speed == 0) {
    for (int i = start; i < end; ++i) {
      from_[i] = dest_[i];
      shown_[i] = dest_[i];
    }
    step_ = 128;
    return;
  }
  speed_ = speed;
  t0_ = now;
  step_ = 0;
}

void PaletteFader::update(uint32_t now) {
  if (step_ == 128) return;
  const uint32_t t = speed_ ? (now - t0_) / static_cast<uint32_t>(speed_) : 128;
  step_ = static_cast<int>(std::min<uint32_t>(t & 0xFFFF, 128));
  if (step_ >= 128) {
    step_ = 128;
    from_ = dest_;
    for (int i = 10; i < 246; ++i) shown_[i] = dest_[i];
    return;
  }
  auto mix = [&](uint8_t a, uint8_t b) {
    const int v = (static_cast<int>(b) - static_cast<int>(a)) * step_;
    return static_cast<uint8_t>(a + v / 128);  // C 나눗셈 (0 쪽으로 버림)
  };
  for (int i = 10; i < 246; ++i) {
    shown_[i] = Rgb{mix(from_[i].r, dest_[i].r), mix(from_[i].g, dest_[i].g), mix(from_[i].b, dest_[i].b)};
  }
}

void EventScene::SpriteFade::tick(uint32_t now) {
  if (mode == 0) return;
  if (!(t0 + interval < now)) return;  // 원본: 간격이 지났거나 효과 옵션이 꺼져 있으면(미지원) 한 단계
  if (mode == 1) {
    ++level;
    if (target < level || level > 8) {
      mode = 0;
      level = target > 7 ? 8 : target;
      return;
    }
  } else {
    --level;
    if (level < target || level < 0) {
      mode = 0;
      level = target < 1 ? 0 : target;
      return;
    }
  }
  t0 = now;
}

// ---------------------------------------------------------------- EventScene

EventScene::EventScene(const GameFS& fs, FontLibrary& fonts)
    : ui_(fonts), fs_(fs), game_(detect_game(fs)), field_(fs), box_(fs, fonts), vm_(game_) {  // 선언 차례 (ui_가 먼저)
  state_.game = game_;
  fonts_lib_ = &fonts;
  exetext::load(fs, game_ == Game::FT2);  // 원본 글·대화상자·메뉴는 게임 폴더의 Ft.exe에서 읽는다
  w32::select_dialog_templates(game_ == Game::FT2);  // 원본 대화상자 표 (FT1 / FT2 Ft.exe)
  box_.find_unit = [this](int id) -> const StageUnit* {
    Unit* u = find(id);
    return u ? &u->u : nullptr;
  };
  // system.apd를 읽을 때 목표 팔레트에 들어가는 구간 (FUN_00440306)
  const Palette& sp = box_.system_palette();
  for (int i = 0x90; i < 0xD0; ++i) fader_.target[i] = sp[i];
  for (int i = 0x10; i < 0x20; ++i) fader_.target[i] = sp[i];
  try {
    system_sheet_.sheet =
        SpriteSheet::load(fs, "system.apd", {{0xD0, 0x5A, 0x10}, {0x90, 10, 0x40}, {0x10, 0x4A, 0x10}});
    std::vector<std::pair<std::string, std::string>> anims;
    for (const auto& an : system_sheet_.sheet.apd().anims) anims.emplace_back(an.name, an.script);
    system_sheet_.ok = compile_apd(system_sheet_.tables, 0, anims);
  } catch (const std::exception&) {
    system_sheet_.ok = false;
  }
  try {
    tables_ = GameTables::load(fs);
    tables_ok_ = true;
  } catch (const std::exception&) {
    tables_ok_ = false;
  }
}

Bytes EventScene::load_event(int n) {
  char path[32];
  std::snprintf(path, sizeof path, "data/event%02d.dat", n);
  auto data = fs_.read(path);
  if (!data) return Bytes{};
  Bytes& b = *data;
  // 회상 음성 보정(ft2_flashback_voice)은 그 음성을 틀지 않는 EVENT07(shinvee 0.9v)에만. 새 판 음성 이벤트
  // (가져온 묶음의 VDAT)는 스크립트가 stage07\outdoor\41~49를 직접 튼다
  static const char kOutdoor41[] = "outdoor\\41";
  ft2_flashback_fix_ = game_ == Game::FT2 && n == 7 &&
                       std::search(b.begin(), b.end(), kOutdoor41, kOutdoor41 + sizeof kOutdoor41 - 1) == b.end();
  if (game_ == Game::FT1 && n == 26) {
    // 엔진 보정: FT1 음성 패치(ft1-voice-patch)의 EVENT26.DAT은 begin 끝의 special.2D 135(타이머 135초까지 대기)의
    // 4바이트 정수 표시 0x80을 0x93으로 잘못 적었다. 원본 FUN_0043180b도 이것을 1바이트 −109로 읽어
    // (uint)(−109 × 1000)ms를 기다리므로 리안이 일행을 돌려보낸 뒤 멈춘다. 원본 데이터(0x80)로 되돌린다
    static const uint8_t kBad[] = {0x00, 0x2D, 0x93, 0x87, 0x00, 0x00, 0x00};
    for (size_t i = 0; i + sizeof kBad <= b.size(); ++i)
      if (std::equal(std::begin(kBad), std::end(kBad), b.begin() + static_cast<std::ptrdiff_t>(i))) b[i + 2] = 0x80;
  }
  return std::move(b);
}

void EventScene::event_chained() {
  // FUN_0043cfb0: 새 이벤트를 시작하며 글 표면(DAT_004499d0)을 색 0으로 지운다 (FUN_00418230). 마지막 대사 뒤에
  // 얼굴 지우기 없이 이어지는 곳(EVENT00 begin 끝 → EVENT01 → town)에서 대화창이 사라진다. 지우지 않으면
  // 창이 남은 채 마을 페이드(picture 'Town00' 8)로 얼굴이 서서히 검게 변했다
  box_.clear();
  if (sound_) sound_->stop_voice_sfx();
}

bool EventScene::start(int event_no, const std::string& label) {
  Bytes data = load_event(event_no);
  if (data.empty()) return false;
  box_.clear();
  if (sound_) sound_->stop_voice_sfx();
  next_ = Next::None;
  return vm_.start(EventScript::parse(std::move(data)), label);
}

UnitRec EventScene::record(const Unit& x) {
  UnitRec r = x.rec;
  const StageUnit& u = x.u;
  r[uf::kId] = u.id;
  r[uf::kRace] = u.race;
  r[uf::kLevel] = u.level;
  r[uf::kDir] = u.dir;
  r[4] = static_cast<int16_t>(u.x & 0xFFFF);
  r[5] = static_cast<int16_t>(static_cast<uint32_t>(u.x) >> 16);
  r[6] = static_cast<int16_t>(u.y & 0xFFFF);
  r[7] = static_cast<int16_t>(static_cast<uint32_t>(u.y) >> 16);
  r[uf::kStatus] = u.status;
  r[uf::kAi] = u.ai;
  r[uf::kWeapon] = u.weapon;
  r[uf::kArmor] = u.armor;
  r[uf::kEquip1] = u.drop_item;
  r[uf::kEquip2] = u.gold;
  r[0x2E] = static_cast<int16_t>(x.f5c & 0xFFFF);
  r[0x2F] = static_cast<int16_t>(static_cast<uint32_t>(x.f5c) >> 16);
  r[0x30] = static_cast<int16_t>(x.f60 & 0xFFFF);
  r[0x31] = static_cast<int16_t>(static_cast<uint32_t>(x.f60) >> 16);
  return r;
}

void EventScene::set_record(Unit& x, const UnitRec& r) {
  auto i32 = [&](size_t w) {
    return static_cast<int32_t>(static_cast<uint16_t>(r[w]) | (static_cast<uint32_t>(static_cast<uint16_t>(r[w + 1])) << 16));
  };
  x.rec = r;
  StageUnit& u = x.u;
  u.id = r[uf::kId];
  u.race = r[uf::kRace];
  u.level = r[uf::kLevel];
  u.dir = r[uf::kDir];
  u.x = i32(4);
  u.y = i32(6);
  u.status = r[uf::kStatus];
  u.ai = r[uf::kAi];
  u.weapon = r[uf::kWeapon];
  u.armor = r[uf::kArmor];
  u.drop_item = r[uf::kEquip1];
  u.gold = r[uf::kEquip2];
  x.f5c = i32(0x2E);
  x.f60 = i32(0x30);
}

void EventScene::export_units() {
  // 빈 칸은 지운다. 단 ID 0인 레코드는 그대로 둔다 (아이템 주기가 빈 칸 0에 장비를 쓸 수 있다)
  for (size_t i = 0; i < units_.size(); ++i) {
    if (units_[i]) state_.units[i] = record(*units_[i]);
    else if (state_.units[i][uf::kId] != 0) state_.units[i] = UnitRec{};
  }
}

void EventScene::import_units(bool event_mode) {
  for (size_t i = 0; i < units_.size(); ++i) {
    units_[i].reset();
    if (state_.units[i][uf::kId] == 0) continue;
    units_[i] = std::make_unique<Unit>();
    set_record(*units_[i], state_.units[i]);
  }
  for (auto& u : units_)
    if (u) rebuild_sprite(*u, event_mode);
}

void EventScene::refresh_all_sprites(bool event_mode) {
  // 다른 유닛이 아직 가리킬 수 있어 시트는 보관해 두고 표만 비운다
  for (auto& [race, sheet] : race_sheets_) retired_sheets_.push_back(std::move(sheet));
  race_sheets_.clear();
  for (auto& u : units_)
    if (u) rebuild_sprite(*u, event_mode);
}

const GameState& EventScene::capture_state() {
  export_units();
  if (game_ == Game::FT1) {
    for (size_t i = 0; i < 26; ++i) state_.vars[i] = vm_.vars()[i];
  } else {
    for (size_t i = 0; i < state_.vars.size(); ++i) state_.vars[i] = vm_.vars2()[i];
  }
  return state_;
}

void EventScene::request_save(int slot) {
  capture_state();
  if (on_save) (void)on_save(slot, state_);
}

bool EventScene::new_game() {
  battle_.reset();  // 전투 끝
  town_leave();
  title_ = false;
  // FUN_00444885(−2) / FUN_0041e6c0(−2): 스프라이트 해제, 유닛 지우기, 소지금 200, 맵 없음, 첫 이벤트 begin
  ft::new_game(state_, game_);
  for (auto& u : units_) u.reset();
  map_loaded_ = false;
  const EventEntry e = new_game_entry(game_);
  return start(e.event_no, e.label);
}

bool EventScene::load_game(const GameState& s) {
  battle_.reset();  // 전투 끝
  town_leave();
  title_ = false;
  const Rng rng = state_.rng;  // 난수는 프로세스 상태라 세이브에 없다
  state_ = s;
  state_.game = game_;
  state_.rng = rng;
  if (game_ == Game::FT1) {
    for (size_t i = 0; i < 25; ++i) vm_.vars_mut()[i] = state_.vars[i];  // memcpy 0x32 (z는 그대로)
  } else {
    for (size_t i = 0; i < state_.vars.size(); ++i) vm_.vars2()[i] = state_.vars[i];
  }
  // FUN_00444885: 스프라이트·종족 시트를 풀고(FUN_0043ffd5) 레코드만 복사한다. FT1 Restart 라벨은 곧 op 30(to_map)으로
  // 필드 모드 스프라이트를 만든다. 엔진은 여기서 미리 만들어 두는데, 이벤트 모드로 만들면 이벤트 시트('v')가 남으므로 필드 모드로
  for (auto& [race, sheet] : race_sheets_) retired_sheets_.push_back(std::move(sheet));
  race_sheets_.clear();
  import_units(game_ != Game::FT1);
  map_loaded_ = false;
  const EventEntry e = restart_entry(state_);
  const bool ok = start(e.event_no, e.label);
  if (sound_ && state_.bgm > 0) sound_->bgm(state_.bgm, bgm_loops(state_.bgm));  // 0번은 원본도 틀지 않는다
  return ok;
}

bool EventScene::start_next_stage() {
  battle_.reset();  // 전투 끝
  // FT1 FUN_00417dd7 앞부분 / FT2 같은 자리: DAT_00454584가 서 있으면 이벤트 번호 + 1의 begin
  ++state_.event_no;
  return start(state_.event_no, "begin");
}

bool EventScene::town_choose(const std::string& label) {
  // 마우스 강조를 지우고 메뉴를 닫은 뒤 FUN_0043cfb0(DAT_00449214, 라벨), 실패하면 0번
  state_.town.hover.fill(0);
  if (start(state_.event_no, label)) return true;
  return start(0, label);
}

namespace {
// DAT_0045333c: FT1 스테이지 이름 (CP949)
const ExeStr kStageName[51] = {
    "",  // 0

    XS(0x00453594u, 0x00000000u, 4),  // 1

    XS(0x0045359Cu, 0x00000000u, 13),  // 2

    XS(0x004535ACu, 0x00000000u, 4),  // 3

    XS(0x004535B4u, 0x00000000u, 13),  // 4

    XS(0x004535C4u, 0x00000000u, 11),  // 5

    XS(0x004535D0u, 0x00000000u, 14),  // 6

    XS(0x004535E0u, 0x00000000u, 9),  // 7

    XS(0x004535ECu, 0x00000000u, 11),  // 8

    XS(0x004535F8u, 0x00000000u, 4),  // 9

    XS(0x00453600u, 0x00000000u, 11),  // 10

    XS(0x0045360Cu, 0x00000000u, 4),  // 11

    XS(0x00453614u, 0x00000000u, 7),  // 12

    XS(0x0045361Cu, 0x00000000u, 21),  // 13

    XS(0x00453634u, 0x00000000u, 18),  // 14

    XS(0x00453648u, 0x00000000u, 9),  // 15

    XS(0x00453654u, 0x00000000u, 20),  // 16

    XS(0x0045366Cu, 0x00000000u, 11),  // 17

    XS(0x00453678u, 0x00000000u, 11),  // 18

    XS(0x00453684u, 0x00000000u, 13),  // 19

    XS(0x00453694u, 0x00000000u, 4),  // 20

    XS(0x0045369Cu, 0x00000000u, 11),  // 21

    XS(0x004536A8u, 0x00000000u, 20),  // 22

    XS(0x004536C0u, 0x00000000u, 9),  // 23

    XS(0x004536CCu, 0x00000000u, 11),  // 24

    XS(0x004536D8u, 0x00000000u, 4),  // 25

    XS(0x004536E0u, 0x00000000u, 13),  // 26

    XS(0x004536F0u, 0x00000000u, 16),  // 27

    XS(0x00453704u, 0x00000000u, 11),  // 28

    XS(0x00453710u, 0x00000000u, 14),  // 29

    XS(0x00453720u, 0x00000000u, 13),  // 30

    XS(0x00453730u, 0x00000000u, 13),  // 31

    XS(0x00453740u, 0x00000000u, 13),  // 32

    XS(0x00453750u, 0x00000000u, 13),  // 33

    XS(0x00453760u, 0x00000000u, 13),  // 34

    XS(0x00453770u, 0x00000000u, 13),  // 35

    XS(0x00453780u, 0x00000000u, 13),  // 36

    XS(0x00453790u, 0x00000000u, 13),  // 37

    XS(0x004537A0u, 0x00000000u, 13),  // 38

    XS(0x004537B0u, 0x00000000u, 14),  // 39

    XS(0x004537C0u, 0x00000000u, 14),  // 40

    XS(0x004537D0u, 0x00000000u, 14),  // 41

    XS(0x004537E0u, 0x00000000u, 14),  // 42

    XS(0x004537F0u, 0x00000000u, 14),  // 43

    XS(0x00453800u, 0x00000000u, 14),  // 44

    XS(0x00453810u, 0x00000000u, 14),  // 45

    XS(0x00453820u, 0x00000000u, 14),  // 46

    XS(0x00453830u, 0x00000000u, 14),  // 47

    XS(0x00453840u, 0x00000000u, 14),  // 48

    XS(0x00453850u, 0x00000000u, 14),  // 49

    XS(0x00453860u, 0x00000000u, 4),  // 50

};
}  // namespace

const char* ft1_stage_name(int stage) { return stage > 0 && stage < 51 ? kStageName[stage].c() : ""; }

namespace {
}  // namespace

// "게임을 종료합니다．수고했습니다" (DAT_004546C0, DAT_004546E0)
const ExeStr EventScene::kGameEndText =
    XS(0x004546C0u, 0x00000000u, 31);

void EventScene::stage_title_text(int stage) {
  char buf[64];
  if (stage == 0x32) std::snprintf(buf, sizeof buf, "Final Stage");
  else std::snprintf(buf, sizeof buf, "Stage %d  ", stage);
  stage_title1_ = buf;
  stage_title2_ = std::string("[") + (stage >= 0 && stage < 51 ? kStageName[stage].c() : "") + "]";
}

void EventScene::draw_stage_title(Surface8& screen) {
  // FUN_00432b9a: 바탕체 기울임 테두리, 색 0x1E
  TextRenderer& tr = box_.text_renderer();
  tr.set(0x30, 0x1E, 3);
  tr.draw(screen, 100, 0x78, stage_title1_);
  tr.set(0x3C, 0x1E, 3);
  // 엔진 보정 (원본과 다름): 긴 이름(13·16·22 등)은 0x3C 크기로 화면보다 넓어 양쪽이 잘린다. 화면 안에 들 때까지 줄임
  for (const int size : {48, 36}) {
    if (tr.font().measure(stage_title2_) + 3 <= 0x280 - 16) break;
    tr.set(size, -1, -1);
  }
  const int cx = tr.font().measure(stage_title2_) + 3, cy = tr.font().line_height() + 3;
  tr.draw(screen, (0x280 - cx) / 2, (0x1E0 - cy) / 2, stage_title2_);
}

void EventScene::draw_event_ui(Surface8& screen) {
  if (event_ui_.dialog.active() && event_ui_.dialog.template_id() == 162) {
    exp_draw(screen);
    return;
  }
  if (!event_ui_.dialog.active() && event_ui_.confirm.active()) {  // FT2 특수 08 예/아니오만
    event_ui_.confirm.draw(screen, ui_);
    return;
  }
  if (event_ui_.dialog.active() && (event_ui_.dialog.template_id() == 143 || event_ui_.dialog.template_id() == 107)) {
    // 143 특수 2F 저장, 107 FT2 상점에서 연 유니트 일람 (그 장비 메뉴도)
    battle_draw_dialog(screen);
    event_ui_.confirm.draw(screen, ui_);
    event_ui_.menus.draw(screen, ui_);
  } else {
    shop_draw(screen);
  }
}

void EventScene::set_all_sprites_visible(bool v) {
  // FUN_004400d8 → FUN_0044006d: 유닛마다 +0x70(본)·+0x74(그림자)·+0x78(상태 아이콘) 인스턴스의 표시 (FUN_0040ce7d)
  for (auto& u : units_)
    if (u) u->main_visible = u->shadow_visible = u->icon_visible = v;
}

void EventScene::click() {
  if (visual2_ && visual2_->active()) {  // FT2 FUN_004270b0: 오프닝(장면 0)만 키·클릭으로 끝
    visual2_->skip();
    return;
  }
  if (!event_banner_.empty()) {  // FUN_00408c41의 모드 7: 클릭·키로 끝
    event_banner_.clear();
    return;
  }
  vm_.click();
}

void EventScene::game_end_to_title(uint32_t now) {
  // 원본은 WM_DESTROY로 프로그램을 끝낸다. 엔진은 다시 켠 것처럼 제목 화면으로 (FT1)
  game_end_ = 0;
  event_banner_.clear();
  vm_.stop();
  picture_ = false;
  picture_visual2_ = false;
  visual_.reset();
  visual2_.reset();
  event_ui_ = UiLayer{};
  if (sound_) {
    sound_->bgm(-1);
    sound_->sound("");
  }
  title_begin(now);  // FT2도 제목 화면으로 (원본은 창을 닫는다)
}

void EventScene::stage_title_begin(uint32_t now) {
  // 카메라를 0번 유닛으로 (FUN_00411569 + FUN_004114b8)
  if (units_[0]) {
    int sx, sy;
    cell_pos(units_[0]->u.x, units_[0]->u.y, sx, sy);
    set_center(sx, sy);
  }
  // FUN_00432b9a: "Stage %d  " (50이면 "Final Stage") 크기 0x30, "[이름]" 크기 0x3C 가운데. 색 0x1E, 스타일 3
  stage_title_text(state_.event_no);
  stage_title_ = true;
  flash(0x20, 0xd0, 0x3c, 0, now);  // 맵·유닛 60% (곧바로)
  if (sound_) sound_->sound("myturn");
}

void EventScene::stage_title_end(uint32_t now) {
  stage_title_ = false;
  flash(0x20, 0xd0, 100, 0, now);
  battle_start(true);  // case 0x35로 이어짐
}

void EventScene::battle_start(bool restore) {
  // FT1 FUN_0042f3a4 case 0x1D/0x35 (둘 다 회복), FT2 FUN_0043d1f0 case 0x1D(회복)/0x35
  export_units();
  for (auto& r : state_.units) {
    if (r[uf::kId] == 0) continue;
    if (game_ == Game::FT1 || restore) {
      r[uf::kHp] = r[uf::kMaxHp];
      r[uf::kMp] = static_cast<int16_t>(r[uf::kMaxMp] / 2);
    }
    if (game_ == Game::FT1) {
      if (r[uf::kStatus] != 10) r[uf::kStatus] = 0;
    } else {
      if (r[uf::kHp] == 0 || r[uf::kStatus] == 1) {
        r[uf::kHp] = 1;
        r[uf::kStatus] = 0;
      }
      if (r[uf::kStatus] != 9) r[uf::kStatus] = 0;
      for (size_t w = 0x26; w <= 0x2A; ++w) r[w] = 0;  // 능력 보정
    }
    for (size_t w = 0x2E; w <= 0x33; ++w) r[w] = 0;  // +0x5C, +0x60, +0x64
  }
  for (size_t i = 0; i < units_.size(); ++i)
    if (units_[i]) set_record(*units_[i], state_.units[i]);
  if (game_ == Game::FT2) {
    state_.turn = 0;
    // FUN_0043d1f0 case 0x35 끝: 상태 9(숨음)가 아닌 첫 칸으로 카메라를 곧바로 (FUN_00403540 → FUN_004034b0),
    // 글 면(DAT_004499d0)을 지우고 다시 그림 (FUN_00418230, FUN_00408580)
    size_t i = 0;
    while (i + 1 < state_.units.size() && state_.units[i][uf::kStatus] == 9) ++i;
    int sx, sy;
    cell_pos(unit_x(state_.units[i]), unit_y(state_.units[i]), sx, sy);
    set_center(sx, sy);
    box_.clear();
  }
  request_save(30);
  if (next_ != Next::NextStage) next_ = Next::Battle;
}

EventScene::Sheet* EventScene::load_sheet(const std::string& apd, PaletteSlot slot, bool set_target) {
  auto s = std::make_unique<Sheet>();
  try {
    s->sheet = SpriteSheet::load(fs_, apd, slot);
    std::vector<std::pair<std::string, std::string>> anims;
    for (const auto& an : s->sheet.apd().anims) anims.emplace_back(an.name, an.script);
    s->ok = compile_apd(s->tables, 0, anims);
  } catch (const std::exception&) {
    s->ok = false;
  }
  if (s->ok && set_target) {  // 로더 콜백: 목표 팔레트의 해당 구간
    for (int i = slot.dst; i < slot.dst + slot.count; ++i) fader_.target[i] = s->sheet.palette()[i];
  }
  if (s->ok && s->sheet.has_z()) {  // 'z' BMP는 콜백과 상관없이 0xD0~0xDF (FUN_0040a9f8)
    for (int i = 0xD0; i < 0xE0; ++i) fader_.target[i] = s->sheet.z_palette()[i];
  }
  Sheet* p = s.get();
  object_sheets_.push_back(std::move(s));
  return p;
}

EventScene::Sheet* EventScene::race_sheet(int race, char letter) {
  auto it = race_sheets_.find(race);
  if (it != race_sheets_.end()) return it->second.get();  // 원본: 종족별로 한 번만 읽음 (글자 무관)
  char name[32];
  std::snprintf(name, sizeof name, "char_%02d%c.apd", race, letter);
  // FT1은 대형 종족(0x42, 0x47, 0x48)만 맵 팔레트 구간, FT2는 모두 일반 캐릭터 구간 (FUN_004196c0)
  const bool large = game_ == Game::FT1 && (race == 0x42 || race == 0x47 || race == 0x48);
  Sheet* s = load_sheet(name, large ? kSlotLarge : kSlotCharacter);
  // load_sheet은 오브젝트 목록에 넣으므로 종족 표로 옮긴다
  std::unique_ptr<Sheet> owned = std::move(object_sheets_.back());
  object_sheets_.pop_back();
  race_sheets_[race] = std::move(owned);
  return s;
}

EventScene::Unit* EventScene::find(int id) {
  if (id == 0) return nullptr;
  for (auto& u : units_) {
    if (u && u->u.id == id) return u.get();
  }
  return nullptr;
}

// FT2: 번호 24는 결과 대상이 있으면 있는 유닛 (FUN_0043f190으로 읽는 명령의 인자 검사)
bool EventScene::unit_exists(int id) { return find_arg(id) != nullptr || find(id) != nullptr; }

EventScene::Unit* EventScene::find_arg(int id) {
  // FT2 FUN_0043f190: 이벤트 명령의 유닛 번호 24(0x18)는 전투 결과 이벤트의 대상 (DAT_004627d8)
  if (game_ == Game::FT2 && id == 0x18)
    return bevt_target_ >= 0 && bevt_target_ < 50 ? units_[static_cast<size_t>(bevt_target_)].get() : nullptr;
  return find(id);
}

EventScene::Unit* EventScene::add_unit(const UnitRec& rec) {
  // FUN_0043f9c5 (place_unit): 아군은 같은 ID의 위치·방향·상태만, 새 유닛은 능력치를 채운다
  export_units();
  if (!tables_ok_) return nullptr;
  const int slot = place_unit(state_, rec, tables_);
  if (slot < 0) return nullptr;
  if (!units_[slot] || units_[slot]->u.id != rec[uf::kId]) units_[slot] = std::make_unique<Unit>();
  set_record(*units_[slot], state_.units[static_cast<size_t>(slot)]);
  return units_[slot].get();
}

void EventScene::play(Unit& u, const std::string& anim, uint8_t flags) {
  if (!u.sheet || !u.sheet->ok) return;
  int ai = u.sheet->sheet.apd().find_anim(anim);
  if (ai < 0) {  // 원본도 애니메이션이 없으면 로그만 남긴다 (FUN_0043d9d0 → FUN_00407210)
    log_.push_back("애니메이션 없음: 유닛 " + std::to_string(u.u.id) + " 종족 " + std::to_string(u.u.race) + " '" + anim + "'");
    return;
  }
  if (game_ == Game::FT2 && (flags & kAnimFlipX)) {
    // FT2 FUN_0042d520: 좌우 반전이면 "<이름>#"(반전된 그림)이 있을 때 그것을 반전 없이 쓴다
    const int hash = u.sheet->sheet.apd().find_anim(anim + "#");
    if (hash >= 0) {
      ai = hash;
      flags = static_cast<uint8_t>(flags & ~kAnimFlipX);
    }
  }
  u.player.start(u.sheet->tables, ai, flags);
  u.player_sheet = u.sheet;
  u.has_sprite = true;
}

void EventScene::rebuild_sprite(Unit& u, bool event_mode) {
  u.shadow_follow = false;
  // FUN_0043e288 → FUN_0043d9d0 (이벤트 모드 = 모드 4). 오브젝트 종족(FT1 0x44, FT2 7)은 그대로 둔다
  if (game_ == Game::FT2) {
    build_sprite_ft2(u, ft2_sheet_letter(u, event_mode), event_mode);
    return;
  }
  if (u.u.race == object_race()) return;
  const bool large = u.u.race == 0x42 || u.u.race == 0x47 || u.u.race == 0x48;
  const char letter = (event_mode && u.u.id != 10 && u.u.id < 30 && !large) ? 'v' : 'a';
  u.sheet = race_sheet(u.u.race, letter);
  u.player_sheet = nullptr;  // 새로 시작할 때까지 이전 애니메이션 상태를 쓰지 않는다
  u.has_sprite = false;
  u.walking = false;
  // 새 인스턴스는 모두 보이게 만든다 (FUN_0043d9d0의 FUN_0040ce7d(…, 1)). 투명도·기준점도 새로
  u.main_visible = u.shadow_visible = u.icon_visible = true;
  u.main_fade = SpriteFade{};
  u.shadow_fade = SpriteFade{};
  u.pos_override = false;
  u.draw_kind = -1;
  // 이름 있는 유닛(번호 10이 아니고 30 미만)이고 +0x5C, +0x60이 모두 0이 아님
  const bool named = event_mode && u.u.id != 10 && u.u.id < 30 && u.f5c != 0 && u.f60 != 0;
  const int ai = u.u.ai;
  uint8_t flags = 0;
  const std::string prefix = direction_anim_name(u.u.dir, "", flags);  // "F."/"B.", e·w면 0x10
  if (large) flags = 0;
  flags |= kAnimStatic;  // 기본: 첫 프레임만
  const auto loop = [&] { flags = static_cast<uint8_t>((flags & ~kAnimStatic) | kAnimPlay | kAnimLoop); };
  const int st = (!named || u.u.status == 10) ? u.u.status : 0;
  std::string name;
  switch (st) {
    case 0:
    case 6:
    case 7:
      if (ai == 7 || large || !named) {
        if (u.f5c == 0 || u.f60 == 0 || ai == 7) {
          name = "STAND";
          loop();  // 이벤트 모드: 반복 재생
        } else if (ai == 0) {
          name = "COMPLETE";
        } else {
          name = "STAND";
        }
      } else {
        name = "SET";
      }
      break;
    case 4:
      name = "S/DAMAGE";
      break;
    case 5:
      name = "A/DAMAGE";
      break;
    case 10:
      if (ai == 7) {
        name = "HIDE";
        loop();
      }  // 아니면 등장 전 유닛: 본 스프라이트 없음
      break;
    default:
      name = "DOWN_DAMAGE";
      break;
  }
  if (!name.empty()) play(u, prefix + name, flags);

  // 상태 아이콘 (+0x78): 상태 1(아군만 DEAD), 2 POISON, 3 SLEEP, 6 MUTE, 7 CHARM. 반복 재생
  const char* icon = nullptr;
  switch (st) {
    case 1: icon = ai == 0 ? "DEAD" : nullptr; break;
    case 2: icon = "POISON"; break;
    case 3: icon = "SLEEP"; break;
    case 6: icon = "MUTE"; break;
    case 7: icon = "CHARM"; break;
    default: break;
  }
  set_icon(u, icon, -0x38);
  // 그림자 (+0x74): 종족 표 +0x38. 피격 자세면 크기를 한 단계 키우고, 상태 10이면 없음
  int size = race_shadow(u.u.race);
  if (st == 10) size = 0;
  else if ((st != 0 && st != 6 && st != 7) && size != 0) size += size < 0 ? -1 : 1;
  set_shadow(u, size);
}

std::string EventScene::debug_sprite(const UnitRec& rec, int map_no, bool event_mode) {
  // 검증용 (tools/compare_sprite.py): 시트 캐시를 비우고 유닛 하나의 스프라이트를 만들어 결과를 글로
  race_sheets_.clear();
  map_no_ = map_no;
  Unit u;
  set_record(u, rec);
  rebuild_sprite(u, event_mode);
  const auto anim_name = [](const Sheet* sh, const SpriteSheet& sheet, int idx) -> std::string {
    if (!sh || idx < 0 || static_cast<size_t>(idx) >= sheet.apd().anims.size()) return "-";
    return sheet.apd().anims[static_cast<size_t>(idx)].name;
  };
  std::string out = "main ";
  if (u.has_sprite && u.sheet) out += anim_name(u.sheet, u.sheet->sheet, u.player.anim()) + " " + std::to_string(u.player.flags());
  else out += "- 0";
  out += " icon ";
  if (u.has_icon) out += anim_name(&system_sheet_, system_sheet_.sheet, u.icon.anim()) + " " + std::to_string(u.icon_y_offset);
  else out += "- 0";
  out += " shadow ";
  out += u.has_shadow ? anim_name(&system_sheet_, system_sheet_.sheet, u.shadow.anim()) : std::string("-");
  return out;
}

char EventScene::ft2_sheet_letter(const Unit& u, bool event_mode) {
  // FT2 FUN_004196f0: 이벤트 중이고 번호가 8이 아니며 30 미만, 종족 0x17·0x48·0x49가 아니면 'v'
  const int race = u.u.race;
  const bool v = event_mode && u.u.id != 8 && u.u.id < 0x1E && race != 0x17 && race != 0x48 && race != 0x49;
  return v ? 'v' : 'a';
}

bool EventScene::ft2_levitating(const Unit& u) const {
  // FT2 FUN_00419b40(유닛, 0xB): 장비 4칸(워드 10~13) 중 아이템 표 +0x34(상태 열)가 11인 것이 있는지
  if (!tables_ok_) return false;
  for (const int v : {u.u.weapon, u.u.armor, u.u.drop_item, u.u.gold}) {
    const size_t id = static_cast<uint16_t>(v);
    if (id < tables_.items.size() && tables_.items[id][Item::kStatus] == 0xB) return true;
  }
  return false;
}

void EventScene::build_sprite_ft2(Unit& u, char letter, bool event_mode) {
  // FT2 FUN_00419060(유닛, 시트 글자). 종족이 표 개수보다 크거나 7(오브젝트)이면 아무것도 하지 않는다
  const int race = u.u.race;
  if (race == 7 || race < 0 || (tables_ok_ && static_cast<size_t>(race) > tables_.races.size())) return;
  // 이름 있는 유닛: 이벤트 중, 번호 8이 아니고 30 미만, +0x5C와 +0x60이 모두 0이 아님
  const bool named = event_mode && u.u.id != 8 && u.u.id < 0x1E && u.f5c != 0 && u.f60 != 0;
  // 서 있는 자세 반복 재생: 이벤트 중이거나 설정 [Field] DisableEffectAnime(DAT_00449228)가 0. 설정 기본값은 0
  const bool loop_stand = true;
  int shadow = race_shadow(race) & 0xFFFF;  // 종족 표 +0x38 (u16)
  Sheet* sheet = race_sheet(race, letter);  // 종족별로 한 번만 읽는다 (DAT_0045ead0)
  if (!sheet || !sheet->ok) return;         // 원본은 시트를 못 읽으면 0을 돌려주고 아무것도 바꾸지 않는다
  u.sheet = sheet;
  u.player_sheet = nullptr;
  u.has_sprite = false;
  u.walking = false;
  u.main_visible = u.shadow_visible = u.icon_visible = true;
  u.main_fade = SpriteFade{};
  u.shadow_fade = SpriteFade{};
  u.pos_override = false;
  u.draw_kind = -1;
  uint8_t flags = 0;
  std::string name = direction_anim_name(u.u.dir, "", flags);  // FUN_0041a290: "F."/"B.", e·w면 0x10
  if (race == 0x17 || race == 0x49) flags = 0;                // 좌우 반전 없음
  flags |= kAnimStatic;
  const auto loop = [&] { flags = static_cast<uint8_t>((flags & ~kAnimStatic) | kAnimPlay | kAnimLoop); };
  const int ai = u.u.ai;
  int st;
  if (named) st = u.u.status == 9 ? 9 : 0;
  else if (u.u.status == 0 && ft2_levitating(u)) st = 0xB;
  else st = u.u.status;
  const auto grow = [&] {
    if (shadow != 0) ++shadow;  // 피격·쓰러짐 자세는 그림자 한 단계 크게
  };
  bool has_name = true;
  switch (st) {
    case 0:
    case 6:
    case 7:
      if (ai == 7 || race == 0x17 || race == 0x49 || !named) {
        if (u.f5c == 0 || u.f60 == 0 || ai == 7) {
          name += "STAND";
          if (loop_stand) loop();
        } else {
          name += ai == 0 ? "COMPLETE" : "STAND";
        }
      } else {
        name += "SET";
      }
      break;
    case 1:  // 기절: 아군은 DEAD, 그 밖은 DOWN_DAMAGE
      name += ai == 0 ? "DEAD" : "DOWN_DAMAGE";
      grow();
      break;
    case 4:
      name += "S/DAMAGE";
      grow();
      break;
    case 5:
      name += "A/DAMAGE";
      grow();
      break;
    case 9:  // 숨김(등장 전): AI 7이면 HIDE 반복, 아니면 본 스프라이트 없음. 그림자 없음
      shadow = 0;
      if (ai == 7) {
        name += "HIDE";
        loop();
      } else {
        has_name = false;
      }
      break;
    case 0xB:  // 공중 부양 장비: LEVITATE, 그림자 한 단계 작게
      name += "LEVITATE";
      if (loop_stand) loop();
      if (shadow != 0) --shadow;
      break;
    default:
      name += "DOWN_DAMAGE";
      grow();
      break;
  }
  if (has_name) {
    // 먼저 "<이름>#"을 좌우 반전 없이, 없으면 "<이름>"을 원래 플래그로 (FUN_0042df50 두 번)
    const int hash_idx = u.sheet->sheet.apd().find_anim(name + "#");
    if (hash_idx >= 0) {
      u.player.start(u.sheet->tables, hash_idx, static_cast<uint8_t>(flags & ~kAnimFlipX));
      u.player_sheet = u.sheet;
      u.has_sprite = true;
    } else {
      play(u, name, flags);
    }
  }
  // 상태 아이콘 (+0x78): 1(아군만 DEAD, 칸 위 −0x10), 2 POISON, 3 SLEEP, 6 MUTE, 7 CHARM (칸 위 −0x38)
  const char* icon = nullptr;
  switch (st) {
    case 1: icon = ai == 0 ? "DEAD" : nullptr; break;
    case 2: icon = "POISON"; break;
    case 3: icon = "SLEEP"; break;
    case 6: icon = "MUTE"; break;
    case 7: icon = "CHARM"; break;
    default: break;
  }
  set_icon(u, icon, st == 1 ? -0x10 : -0x38);
  // 그림자 (+0x74): 맵 0x45(stage69)에서는 없음
  if (map_no_ == 0x45) shadow = 0;
  set_shadow(u, shadow);
}

int EventScene::race_shadow(int race) const {
  if (tables_ok_ && race >= 0 && static_cast<size_t>(race) < tables_.races.size())
    return tables_.races[static_cast<size_t>(race)][Race::kC18];
  return 0;
}

void EventScene::set_icon(Unit& u, const char* icon, int y_offset) {
  // 상태 아이콘 (+0x78): system.apd, 종류 5, 반복 재생
  u.has_icon = false;
  u.icon_y_offset = y_offset;
  if (icon && system_sheet_.ok) {
    const int ai_idx = system_sheet_.sheet.apd().find_anim(icon);
    if (ai_idx >= 0) {
      u.icon.start(system_sheet_.tables, ai_idx, kAnimPlay | kAnimLoop);
      u.has_icon = true;
    }
  }
}

void EventScene::set_shadow(Unit& u, int size) {
  // 그림자 (+0x74): 1 SMALL, 2 MIDDLE, 3 LARGE, 그 밖 HUGE (".M"), 0이면 없음. 첫 프레임 고정
  u.has_shadow = false;
  if (size != 0 && system_sheet_.ok) {
    const char* kSize[] = {"SMALL", "MIDDLE", "LARGE"};
    const std::string sname = std::string(size >= 1 && size <= 3 ? kSize[size - 1] : "HUGE") + ".M";
    const int ai_idx = system_sheet_.sheet.apd().find_anim(sname);
    if (ai_idx >= 0) {
      u.shadow.start(system_sheet_.tables, ai_idx, kAnimStatic);
      u.has_shadow = true;
    } else {
      log_.push_back("애니메이션 없음: system.apd '" + sname + "'");
    }
  }
}

void EventScene::attach_last_sheet(Unit& u) {
  // op 07/21 공통 (FUN_0042f3a4 case 0x21): 시트 = DAT_00454588, 새 스프라이트 인스턴스는 애니메이션 없음
  // (번호 −1 → 그려지지 않음). 보조 스프라이트(+0x74)는 숨긴다
  u.sheet = last_object_sheet_;
  u.player_sheet = nullptr;
  u.has_sprite = false;
  u.walking = false;
  u.shadow_visible = false;  // FUN_0040ce7d(+0x74, 0): 숨기기만 (인스턴스는 남음)
}

void EventScene::clear_pos_overrides() {
  for (auto& u : units_)
    if (u) u->pos_override = false;
}

void EventScene::cell_pos(int x, int y, int& sx, int& sy) const {
  const MapData& m = field_.map();
  sx = (x - y) * 32 + m.origin_x();
  sy = (x + y) * 16 + m.origin_y();
  if (const MapCell* c = m.cell(x, y)) sy -= c->height * 8;
}

void EventScene::set_center(int cx, int cy) {
  // FUN_004114b8: v = 중심 − 반화면 (1보다 작으면 0), 맵 크기 − 화면과 비교해 작은 쪽
  const Surface8& img = field_.map_image().pixels;
  const int vx = cx - 0x140 < 1 ? 0 : cx - 0x140;
  const int vy = cy - 0xF0 < 1 ? 0 : cy - 0xF0;
  scroll_x_ = std::min(vx, img.width() - 0x280);
  scroll_y_ = std::min(vy, img.height() - 0x1E0);
}

void EventScene::load_map(int n) {
  if (n < 0) {  // FUN_00410c22(−1): 맵 자원만 놓고 성공 (팔레트는 그대로)
    map_loaded_ = false;
    map_released_ = true;
    picture_screen_ = Surface8(640, 480, 0);  // 이후 화면 = 마지막으로 띄운 그림 (원본은 다시 그리지 않음)
    return;
  }
  char name[32];
  std::snprintf(name, sizeof name, "STAGE%02d", n);
  try {
    field_.load(name, -1, true);  // 두 게임 모두 배경을 깐다
    map_loaded_ = true;
    map_released_ = false;
    map_no_ = n;  // FT2 DAT_00449218
    if (game_ == Game::FT2 && (n == 0x21 || n == 0x2A || n == 0x30 || n == 0x39)) field_.load_sea_frames(n);
    if (game_ == Game::FT2 && (n == 0x23 || n == 0x24 || n == 0x25 || n == 0x4E)) {
      field_.load_storm();
      storm_tick_ = static_cast<uint64_t>(now_) * 60 / 1000;
    }
    if (game_ == Game::FT2 && n == 0x45) {
      field_.load_cloud_sea();
      storm_tick_ = static_cast<uint64_t>(now_) * 60 / 1000;
    }
    if (game_ == Game::FT2 && n == 0x36) {
      field_.load_mine_cart();
      mine_tick_ms_ = now_;
    }
    // FT2 FUN_00402e10: 맵을 읽고 나면 스크롤(DAT_0044ea18·1c)을 (0, 0)으로. 안 하면 마을 화면 등 앞 장면의 스크롤이
    // 남아 카메라를 옮기지 않는 장면(EVENT04 goodnight의 맵 17)이 엉뚱한 곳을 보인다 (3차 플레이 테스트 6번)
    if (game_ == Game::FT2) scroll_x_ = scroll_y_ = 0;
  } catch (const std::exception& e) {
    log_.push_back(std::string("load_map 실패: ") + e.what());
    return;
  }
  const Palette& mp = field_.palette();
  for (int i = 0x20; i < 0x90; ++i) fader_.target[i] = mp[i];
  for (int i = 0; i < 10; ++i) fader_.target[i] = mp[i];
  for (int i = 246; i < 256; ++i) fader_.target[i] = mp[i];
}

void EventScene::load_units(int n) {
  // FUN_0043fd6c: 10~49번 유닛 제거, 종족 시트 0x12~0x48 해제, 오브젝트 APD 해제 후 배치 추가
  for (int i = 10; i < 50; ++i) units_[i].reset();
  for (auto it = race_sheets_.begin(); it != race_sheets_.end();) {
    if (it->first >= 0x12 && it->first < 0x49) it = race_sheets_.erase(it);
    else ++it;
  }
  for (auto& u : units_) {
    if (u) {
      u->sheet = nullptr;
      u->player_sheet = nullptr;
    }
  }
  object_sheets_.clear();
  retired_sheets_.clear();
  last_object_sheet_ = nullptr;
  char path[32];
  std::snprintf(path, sizeof path, "data/stage%03d.dat", n);
  if (auto data = fs_.read(path)) {
    for (size_t o = 0; o + 28 <= data->size(); o += 28) {
      if (!add_unit(stage_record(*data, o))) break;  // 자리가 없으면 원본도 멈춘다
    }
  }
  for (auto& u : units_) {
    if (u) rebuild_sprite(*u);
  }
}

void EventScene::reset_scene() {
  // op 23: 스프라이트·시트 해제, 오브젝트 APD 해제, 모든 유닛 스프라이트 다시 만듦
  race_sheets_.clear();
  object_sheets_.clear();
  retired_sheets_.clear();
  last_object_sheet_ = nullptr;
  for (auto& u : units_) {
    if (!u) continue;
    u->sheet = nullptr;
    u->player_sheet = nullptr;
    u->has_sprite = false;
    u->f5c = u->f60 = 1;  // op 23: +0x5C = +0x60 = 1
    // 오브젝트 레코드는 남고 시트만 없어져 그려지지 않는다 (op 21이 다시 붙일 수 있음)
  }
  for (auto& u : units_) {
    if (u) rebuild_sprite(*u);
  }
}

bool EventScene::face(bool top, int face, char expr) {
  picture_box_hidden_ = false;
  const bool ok = box_.face(top, face, expr) == MessageBox::Result::Done;
  if (face == 0 && sound_ && box_.blank()) sound_->stop_voice_sfx();  // 대화창이 모두 닫힘: 음성 패치 음성도 멈춤
  // 얼굴 띠 16색은 곧바로 화면에 (FUN_0044a4b4(0, 0xD0/0xE0, 0x10, 0, 0))
  Palette p{};
  box_.apply_palette(p, true);
  if (ok && box_.shown_face(top) == face && face != 0) {
    // 얼굴을 읽으면 공통 64색을 목표 팔레트에 (FT1 FUN_00449f04 / FT2 FUN_00417d50(face, 0x90, 0x40)).
    // CG(op 32)가 0x20~0xEF를 그림 색으로 바꿔 두었어도 얼굴 색이 돌아온다. FT2는 CG·비주얼 장면 중
    // (DAT_00462610)이면 곧바로 화면에 (FUN_004180d0(0, 0x90, 0x40, 0, 0)). FT1은 다음 페이드 때 반영
    for (int i = 0x90; i < 0xD0; ++i) fader_.target[i] = p[i];
    if (game_ == Game::FT2 && picture_) fader_.fade(nullptr, 0x90, 0x40, 0, 0);
  }
  const int base = top ? 0xD0 : 0xE0;
  for (int i = base; i < base + 16; ++i) fader_.target[i] = p[i];
  if (ok && face != 0 && expr >= 'a') fader_.fade(nullptr, base, 16, 0, 0);
  return ok;
}

namespace {
// FT2 음성 패치(shinvee 0.9v) EVENT07 roof_fall 카린 회상 장면: 패치 폴더에 stage07\outdoor 41~49(+48.1)이 있지만
// 패치 스크립트는 40 다음 바로 50을 틀어 이 대사들은 글만 나온다. 음성 인식으로 대사를 맞춰 엔진에서 붙인다.
// 열쇠 = 글 명령 뒤 pc와 글 길이 (패치된 EVENT07에만 맞음. 파일이 없으면 sound()가 아무것도 안 함)
const char* ft2_flashback_voice(size_t pc_after, size_t len) {
  static const struct { size_t pc; size_t len; const char* voice; } kVoices[] = {
      {0x1DA2, 20, "stage07\\outdoor\\41"},    // 노라
      {0x1DBB, 3, "stage07\\outdoor\\42"},     // 카심 (비명)
      {0x1DDB, 17, "stage07\\outdoor\\43"},    // 카심 (4.5초에 걸쳐 글이 늘어남)
      {0x1E90, 28, "stage07\\outdoor\\44"},    // 카린
      {0x1EC1, 19, "stage07\\outdoor\\45"},    // 노라
      {0x1F02, 18, "stage07\\outdoor\\46"},    // 비명
      {0x1F39, 23, "stage07\\outdoor\\47"},    // 노라
      {0x1F64, 30, "stage07\\outdoor\\48"},    // 카린
      {0x1FC4, 41, "stage07\\outdoor\\48.1"},  // 카린
      {0x2015, 15, "stage07\\outdoor\\49"},    // 마지막 대사
  };
  for (const auto& v : kVoices)
    if (v.pc == pc_after && v.len == len) return v.voice;
  return nullptr;
}
}  // namespace

void EventScene::text(std::string_view line) {
  if (ft2_flashback_fix_ && sound_)
    if (const char* v = ft2_flashback_voice(vm_.pc(), line.size())) sound_->sound(v);
  picture_box_hidden_ = false;
  box_.text(line);
}

bool EventScene::unit_busy(int id) {
  Unit* u = find_arg(id);
  if (!u) return false;
  // FUN_0040bab8: 애니메이션 인스턴스가 재생 중인지 (반복 재생도 포함), FUN_00402d45: 걷는 중
  return u->walking || (drawable(*u) && u->player.active());
}

void EventScene::start_walk_step(Unit& u) {
  if (u.step >= u.path.size()) {
    // FUN_0040173c (걷기 끝): 표시 오프셋을 0으로 하고 마지막 칸에 둔다. 자세는 마지막 걷기 프레임 그대로
    u.player.set_offset(0, 0);
    u.walking = false;
    return;
  }
  const int dir = u.path[u.step];
  uint8_t flags = 0;
  const std::string base = u.walk_name + (u.step % 2 == 0 ? "1" : "2");
  const std::string anim = direction_anim_name(dir, base, flags);
  play(u, anim, static_cast<uint8_t>(flags | kAnimPlay));
}

void EventScene::note(const EventCommand& c) {
  char buf[64];
  std::snprintf(buf, sizeof buf, "op %02X", c.op);
  std::string s = buf;
  if (c.sub >= 0) {
    std::snprintf(buf, sizeof buf, ".%02X", c.sub);
    s += buf;
  }
  for (int v : c.ints) s += " " + std::to_string(v);
  for (const auto& t : c.strs) s += " '" + t + "'";
  log_.push_back(s);
  if (log_.size() > 200) log_.erase(log_.begin());
}

void EventScene::command(const EventCommand& c, uint32_t now) {
  static const Palette kBlack{};
  // FT2 FUN_0043d1f0에서 유닛 인자를 FUN_0043f190으로 읽는 명령 (번호 24 = 결과 대상)
  const bool arg_unit = game_ == Game::FT2 && (c.op == 0x07 || c.op == 0x08 || c.op == 0x0D || c.op == 0x11 ||
                                              c.op == 0x15 || c.op == 0x19 || c.op == 0x1A || c.op == 0x1C ||
                                              c.op == 0x1F || c.op == 0x21 || c.op == 0x25 || c.op == 0x26 ||
                                              c.op == 0x3F);
  Unit* u = c.ints.empty() ? nullptr : (arg_unit ? find_arg(c.ints[0]) : find(c.ints[0]));
  switch (c.op) {
    case 0x02:  // 목표 팔레트로 (밝아짐)
      fader_.fade(nullptr, 10, 0xEC, c.ints[0], now);
      return;
    case 0x03:  // 검정으로
      fader_.fade(&kBlack, 10, 0xEC, c.ints[0], now);
      return;
    case 0x07:  // FUN_0043e327: 종족 시트를 지정 글자로 다시 읽음 → 그 시트가 "마지막 APD"(DAT_00454588)
      if (u && !c.strs.empty() && !c.strs[0].empty()) {
        const int race = u->u.race;
        Sheet* old = nullptr;
        if (auto it = race_sheets_.find(race); it != race_sheets_.end()) {
          old = it->second.get();
          retired_sheets_.push_back(std::move(it->second));  // 다른 유닛이 아직 가리킬 수 있어 보관
          race_sheets_.erase(it);
        }
        Sheet* fresh = nullptr;
        if (game_ == Game::FT2) {
          // FT2 FUN_00419750: 시트를 해제하고 FUN_00419060(유닛, 글자)로 자세·아이콘·그림자까지 다시 만든 뒤
          // 마지막 APD = 유닛 시트(+0x6C). 이어서 case 0x21 뒷부분(아래 attach)으로 내려간다
          build_sprite_ft2(*u, c.strs[0][0], true);
          if (auto it = race_sheets_.find(race); it != race_sheets_.end()) fresh = it->second.get();
          last_object_sheet_ = u->sheet;
        } else {
          fresh = race_sheet(race, c.strs[0][0]);
          last_object_sheet_ = fresh;
          // FUN_0043e327 → FUN_0043d9d0: 새 시트로 유닛 스프라이트 전체(본·그림자·상태 아이콘)를 이벤트 모드로
          // 다시 만든다 (시트는 종족별 캐시라 방금 읽은 것). 이름 있는 유닛은 상태 아이콘이 없어지므로
          // 기절(특수 14)의 천사 아이콘이 여기서 사라진다. 본 스프라이트는 아래 attach가 새 시트로 바꾼다
          rebuild_sprite(*u, true);
        }
        // 원본은 같은 시트 슬롯에 다시 읽으므로, 같은 종족 유닛은 지금 애니메이션 번호 그대로 새 시트로 그려진다
        for (auto& o : units_) {
          if (!o || o.get() == u || o->sheet != old || !old) continue;
          o->sheet = fresh;
          if (o->player_sheet == old && fresh && fresh->ok &&
              o->player.anim() < static_cast<int>(fresh->tables.anims.size())) {
            o->player.start(fresh->tables, o->player.anim(), o->player.flags());
            o->player_sheet = fresh;
          } else {
            o->player_sheet = nullptr;
            o->has_sprite = false;
          }
        }
        attach_last_sheet(*u);
      }
      return;
    case 0x21:  // 유닛 스프라이트를 마지막으로 읽은 APD로 (애니메이션은 다음 op 08에서)
      if (game_ == Game::FT2) {
        // FT2: 유닛이 있으면 자기 시트(+0x6C) 그대로 새 인스턴스, 없으면 종족 7·AI 1 유닛을 만들고 마지막 APD
        if (!u) {
          UnitRec rec{};
          rec[uf::kId] = static_cast<int16_t>(c.ints[0]);
          rec[uf::kRace] = 7;
          rec[uf::kAi] = 1;
          u = add_unit(rec);
          if (!u) return;
          u->sheet = last_object_sheet_;
        }
        u->player_sheet = nullptr;
        u->has_sprite = false;
        u->walking = false;
        u->shadow_visible = false;
        return;
      }
      if (u) attach_last_sheet(*u);
      return;
    case 0x08:
      if (u) {
        std::string name = c.strs[0];
        uint8_t flags = static_cast<uint8_t>(kAnimPlay | (c.ints[1] != 0 ? kAnimFlipX : 0));
        if (!name.empty() && name[0] == '*') {
          flags |= kAnimLoop;
          name = name.substr(1);
        }
        play(*u, name, flags);
        u->main_visible = true;    // FUN_0040ce7d(+0x70, 1)
        u->shadow_visible = true;  // FUN_0040ce7d(+0x74, 1)
      }
      return;
    case 0x0A:
      load_map(c.ints[0]);
      return;
    case 0x0E:  // BGM (음수 = 정지). FUN_004123b2: 번호를 기록 (음수는 −1)
      state_.bgm = c.ints[0] < 0 ? -1 : c.ints[0];
      if (!sound_) break;
      sound_->bgm(c.ints[0], bgm_loops(c.ints[0]));
      return;
    case 0x0F:  // BGM 페이드 (ms, 방향)
      if (!sound_) break;
      sound_->bgm_fade(c.ints[0], c.ints[1], now);
      return;
    case 0x10:  // 효과음
      if (!sound_) break;
      sound_->sound(c.strs[0]);
      return;
    case 0x1B:  // 페이드가 끝난 뒤: 나가는 페이드였으면 정지
      if (!sound_) break;
      if (sound_->last_fade_dir() == 0) {
        sound_->bgm(-1);
        state_.bgm = -1;
      }
      return;
    case 0x0B:
      load_units(c.ints[0]);
      return;
    case 0x16:  // 아이템 주기 (번호, 개수)
    case 0x17:  // 아이템 빼기
      if (!tables_ok_) break;
      export_units();
      if (c.op == 0x16) give_item(state_, tables_, c.ints[0], c.ints[1]);
      else take_item(state_, tables_, c.ints[0], c.ints[1]);
      if (units_[0]) set_record(*units_[0], state_.units[0]);
      return;
    case 0x0C: {
      clear_pos_overrides();  // FUN_004114b8 → FUN_0044038d
      int sx, sy;
      cell_pos(c.ints[0], c.ints[1], sx, sy);
      set_center(sx, sy);
      return;
    }
    case 0x0D:
      clear_pos_overrides();
      if (u) {
        int sx, sy;
        cell_pos(u->u.x, u->u.y, sx, sy);
        set_center(sx, sy);
      }
      return;
    case 0x3F:  // FT2: 유닛 대기 끝 (VM이 기다림). op 11과 같이 FUN_004196f0 → 그림자(+0x74)를 유닛 칸으로
      if (game_ != Game::FT2) break;
      [[fallthrough]];
    case 0x11:  // 대기 끝: 서 있는 모습으로 (FUN_0043e288). 그림자는 엔진에서 유닛 칸을 따라 그린다
      if (u) rebuild_sprite(*u);
      return;
    case 0x3D:  // FT2: 화자 이름 (DAT_00462168). 얼굴 14번 대사의 이름표 ("요리사" 등, op 06). 세이브에는 없음
      if (game_ != Game::FT2) break;
      box_.hero_name = c.strs[0];
      return;
    case 0x12:
      scroll_dx_ = c.ints[0];
      scroll_dy_ = c.ints[1];
      if (c.ints[2] == 0 && c.ints[3] == 0) {
        scroll_tx_ = scroll_ty_ = -1;
      } else {
        cell_pos(c.ints[2], c.ints[3], scroll_tx_, scroll_ty_);
      }
      scroll_dist_ = 0;
      scroll_interval_ = static_cast<uint32_t>(c.ints[4]);
      scroll_last_ = now;
      return;
    case 0x13:
    case 0x14: {
      // 오브젝트: 종족 0x44(FT2 7), AI 1인 유닛 + APD 시트 (ID < 1000 / < 4000 / 그 이상에 따라 팔레트 구간)
      const bool with_apd = c.op == 0x13;
      const int id = c.ints[0];
      Sheet* sh = last_object_sheet_;
      if (with_apd) {
        if (object_sheets_.size() >= 20) return;
        const PaletteSlot slot = id < 1000 ? kSlotCharacter : (id < 4000 ? kSlotLarge : kSlotEffect);
        // 콜백: ID < 1000 FUN_0043499e, < 4000 FUN_004349be는 픽셀만 재배치하고 팔레트는 그대로 둔다.
        // 4000 이상 FUN_0043496b만 0xD0~0xEF를 목표 팔레트에 넣는다
        sh = load_sheet(c.strs[0] + ".apd", slot, id >= 4000);
        last_object_sheet_ = sh;
      }
      UnitRec rec{};
      rec[uf::kId] = static_cast<int16_t>(id);
      rec[uf::kRace] = static_cast<int16_t>(object_race());
      rec[uf::kAi] = 1;
      if (c.ints[1] > 0) rec[4] = static_cast<int16_t>(c.ints[1]), rec[5] = static_cast<int16_t>(c.ints[1] >> 16);
      if (c.ints[2] > 0) rec[6] = static_cast<int16_t>(c.ints[2]), rec[7] = static_cast<int16_t>(c.ints[2] >> 16);
      Unit* o = add_unit(rec);
      if (o && sh && sh->ok) {
        // FUN_0040c47c로 만든 새 인스턴스는 애니메이션 번호가 −1이라 op 08이 올 때까지 그려지지 않는다
        o->sheet = sh;
        o->player_sheet = nullptr;
        o->has_sprite = false;
      }
      return;
    }
    case 0x15:
      for (auto& s : units_) {
        if (s && s.get() == u) s.reset();
      }
      return;
    case 0x19:
      if (u) {
        u->path.clear();
        for (char ch : c.strs[1]) {
          switch (ch | 0x20) {
            case 's': u->path.push_back(0); break;
            case 'e': u->path.push_back(1); break;
            case 'w': u->path.push_back(2); break;
            case 'n': u->path.push_back(3); break;
            default: break;
          }
        }
        if (!u->path.empty()) u->u.dir = static_cast<int16_t>(u->path.back());
        u->walk_name = c.strs[0];
        u->main_visible = true;    // FUN_00402a70: 걷는 스프라이트 표시
        u->shadow_visible = true;  // case 0x19: FUN_0040ce7d(+0x74, 1)
        u->step = 0;
        u->walking = !u->path.empty();
        start_walk_step(*u);
      }
      return;
    case 0x1C:
      if (u) {
        u->u.x = c.ints[1];
        u->u.y = c.ints[2];
      }
      clear_pos_overrides();  // FUN_0044038d
      return;
    case 0x1F:
      if (u) {
        if (c.ints[1] != 4) u->u.dir = static_cast<int16_t>(c.ints[1]);
        rebuild_sprite(*u);
      }
      return;
    case 0x23:
      reset_scene();
      return;
    case 0x31:  // 상점 (DIALOG 150, FT1 FUN_00431896 / FT2 FUN_004410d0). 닫힐 때까지 VM이 멈춘다 (modal_open)
      shop_open(c.ints);
      return;
    case 0x30:  // to_map: 스프라이트·종족 시트를 풀고 필드 모드로 다시 만든 뒤 이벤트 모드로
      // (FT1 FUN_00440124(1), FT2 FUN_0041ab80 → FUN_00419790 → FUN_0041ac40(1))
      refresh_all_sprites(false);
      return;
    case 0x1D:  // 전투 시작: FT1은 제목·클릭 대기 뒤 회복·상태 정리·슬롯 30 저장 (stage_title_end)
      if (game_ == Game::FT1) {
        stage_title_begin(now);
        return;
      }
      battle_start(true);  // FT2는 제목·클릭 대기 없음 (FUN_0043d1f0 case 0x1D → 0x35)
      return;
    case 0x35:
      battle_start(false);
      return;
    case 0xFF:  // 이벤트 끝 (원본 default: 이벤트 자원 정리)
      return;
    case 0x24:  // 전투 대화 끝 '$': 이벤트 끝과 같고, 끝난 명령이 '$'이면 미룬 행동을 잇는다
      // (FT1 FUN_004233ba(−1), FT2 FUN_00414cf0(−1)). VM이 end_op로 남기고 battle_exec·BattleTurn이 이어 간다
      return;
    case 0x25:
      if (u) {
        Unit* b = arg_unit ? find_arg(c.ints[1]) : find(c.ints[1]);
        if (b) {  // FUN_0043f017(b → a)
          const int dx = u->u.x - b->u.x, dy = u->u.y - b->u.y;
          b->u.dir = static_cast<int16_t>(std::abs(dy) < std::abs(dx) ? (dx < 0 ? 2 : 1) : (dy < 0 ? 3 : 0));
          rebuild_sprite(*b);
        }
      }
      return;
    case 0x26:
      // FUN_0040cc83(+0x70, x, y): 본 스프라이트의 화면 기준점(+0x2E/+0x30)을 (x, y)로. 칸 기준 보정이 아니라 화면 좌표다
      // (EVENT02 독수리 (540, 60), EVENT99 (320, 72) 등). 다음 화면 이동·다시 놓기(FUN_0044038d)까지 그 자리
      if (u) {
        u->pos_override = true;
        u->over_x = c.ints[1] + scroll_x_;  // 그릴 때 스크롤을 빼므로 맵 좌표로 둔다
        u->over_y = c.ints[2] + scroll_y_;
      }
      return;
    case 0x00:
      if (game_ == Game::FT1) special_ft1(c, u, now);
      else special_ft2(c, now);
      return;
    case 0x1E:  // 스테이지 끝: 다음 스테이지 플래그, 10~49번 유닛 제거, 턴 0 (변수 초기화는 VM)
      for (int i = 10; i < 50; ++i) units_[i].reset();
      state_.turn = 0;
      next_ = Next::NextStage;
      return;
    case 0x36:  // FT2: 이벤트를 끝내고 마을로 (DAT_0044921c = −1)
      if (game_ != Game::FT2) break;
      state_.turn = -1;
      next_ = Next::Town;
      town_enter(now);  // 게임 모드 9 (docs/re/FT2_FLOW.md)
      return;
    case 0x3B:  // FT2: 에피소드 제목 (DAT_00462810). 뒤 정수가 0이 아니면 제목 표시 (FUN_004420b0)
      if (game_ != Game::FT2) break;
      state_.episode = c.strs[0];
      if (c.ints[0] != 0) ft2_episode_title();
      return;
    case 0x3E:  // FT2: 목표 (DAT_004627e0) 저장 + 글 상자 FUN_00430750(0, 목표): 소리 없이 클릭까지
      if (game_ != Game::FT2) break;
      state_.objective = c.strs[0];
      ft2_message(state_.objective, nullptr, 0);
      return;
    case 0x32: {  // CG 표시 (FUN_0042f3a4 case 0x32)
      auto data = fs_.read("bmp/" + c.strs[0] + ".bmp");
      if (!data) {
        note(c);
        return;
      }
      IndexedImage img = load_bmp(*data);
      relocate_palette(img, 0x20, 10, 0xD0);
      saved_target_ = fader_.target;  // FUN_0044a117(0x4624B0, 0, 0x100)
      picture_screen_ = Surface8(640, 480, 0);
      const Surface8& p = img.pixels;
      picture_screen_.blit(p, Rect{0, 0, p.width(), p.height()}, (640 - p.width()) / 2, (480 - p.height()) / 2);
      for (int i = 0x20; i < 0xF0; ++i) fader_.target[i] = img.palette[i];  // FUN_0044a064(…, 0x20, 0xD0)
      fader_.fade(nullptr, 10, 0xEC, c.ints[0], now);
      picture_ = true;
      picture_visual2_ = false;
      // FT2 FUN_0043d1f0 case 0x32: 백버퍼를 지우고(FUN_00418230) 그림만 그려 내보낸다(FUN_004189a0). 글 면(DAT_004499d0)은
      // 그대로 두지만 다음 대사·얼굴 명령(FUN_00408580)까지 합치지 않는다. EVENT15 끝 'Town20' 다시 띄우기 뒤 남은 위 대화창이
      // special.07로 검게 변한 채 「암흑가」 제목과 같이 보였다 (3차 플레이 테스트 21번)
      picture_box_hidden_ = game_ == Game::FT2;
      if (game_ == Game::FT1) set_all_sprites_visible(false);  // FUN_004400d8(0)
      return;
    }
    case 0x34:  // FT1 비주얼 장면: 목표 팔레트 저장, 그림 모드(맵을 그리지 않음), 게임 모드 8 (FUN_0043b871)
      if (c.ints.empty()) break;
      saved_target_ = fader_.target;  // FUN_0044a117(0x4624B0, 0, 0x100) / FT2 FUN_00417e70(0x4621D0, 0, 0x100)
      set_all_sprites_visible(false);  // FUN_004400d8(0) / FT2 FUN_0041ac10(0)
      if (!visual_begin(c.ints[0], now)) note(c);
      return;
    case 0x33:  // CG 닫기: 저장한 목표 팔레트 10~245 복원 (반영은 다음 페이드)
      for (int i = 10; i < 246; ++i) fader_.target[i] = saved_target_[i];
      picture_ = false;
      picture_visual2_ = false;
      set_all_sprites_visible(true);  // FUN_004400d8(1) / FT2 FUN_0041ac10(1): 모든 유닛의 본·그림자·아이콘 보임
      return;
    default:
      note(c);
      return;
  }
  note(c);  // 소리 장치가 없을 때의 소리 명령
}

Palette EventScene::target_tinted(int lo, int hi, int pr, int pg, int pb) const {
  Palette p = fader_.target;
  for (int i = lo; i < hi; ++i) {
    p[i].r = static_cast<uint8_t>(std::min(255, p[i].r * pr / 100));
    p[i].g = static_cast<uint8_t>(std::min(255, p[i].g * pg / 100));
    p[i].b = static_cast<uint8_t>(std::min(255, p[i].b * pb / 100));
  }
  return p;
}

void EventScene::flash(int start, int count, int pct, int speed, uint32_t now) {
  // FUN_00408349: 목표 팔레트 구간을 pct%로 (바이트로 잘림) 바꿔 페이드
  Palette p = fader_.target;
  for (int i = start; i < start + count && i < 256; ++i) {
    p[i].r = static_cast<uint8_t>(p[i].r * pct / 100);
    p[i].g = static_cast<uint8_t>(p[i].g * pct / 100);
    p[i].b = static_cast<uint8_t>(p[i].b * pct / 100);
  }
  fader_.fade(&p, start, count, speed, now);
}

// FUN_00432cce (FT1 특수 명령). 원본이 쓰는 팔레트 버퍼는 목표 팔레트(DAT_004693c0)를 B,G,R로 읽은 것
void EventScene::special_ft1(const EventCommand& c, Unit* /*first*/, uint32_t now) {
  static const Palette kWhite = [] {
    Palette p;
    for (auto& e : p) e = Rgb{255, 255, 255};
    return p;
  }();  // DAT_00469D20
  static const Palette kBlack{};  // DAT_0046A120
  auto arg = [&](size_t i) { return i < c.ints.size() ? c.ints[i] : 0; };
  auto unit_arg = [&]() -> Unit* { return c.ints.empty() ? nullptr : find(c.ints[0]); };
  auto by_id = [&](int id) { return find(id); };
  auto hide_all = [](Unit& x, bool v) { x.main_visible = x.icon_visible = x.shadow_visible = v; };
  switch (c.sub) {
    case 0x01:  // 유닛 번호 99 초과를 10으로 (10~49번 칸)
      for (int i = 10; i < 50; ++i)
        if (units_[i] && units_[i]->u.id > 99) units_[i]->u.id = 10;
      return;
    case 0x02:  // 그림자 인스턴스 제거
      if (Unit* u = unit_arg()) u->has_shadow = false;
      return;
    case 0x03:  // +0x5C = +0x60 = i, 자세 다시 만들기
      if (Unit* u = unit_arg()) {
        u->f5c = u->f60 = arg(1);
        rebuild_sprite(*u);
      }
      return;
    case 0x05:  // 본 스프라이트·상태 아이콘·그림자 표시/숨김
      if (Unit* u = unit_arg()) hide_all(*u, arg(1) != 0);
      return;
    case 0x06:  // 적·NPC(번호 10 또는 30 초과) 중 상태 1이 아닌 유닛 제거
      for (int i = 10; i < 50; ++i) {
        auto& x = units_[i];
        if (x && (x->u.id == 10 || x->u.id > 0x1E) && x->u.status != 1) x.reset();
      }
      return;
    case 0x07:  // 아군: +0x5C = +0x60 = 0, 자세 다시 만들기 후 재생 멈춤
      for (int i = 0; i < 10; ++i) {
        if (!units_[i]) continue;
        units_[i]->f5c = units_[i]->f60 = 0;
        rebuild_sprite(*units_[i]);
        units_[i]->player.pause();
      }
      return;
    case 0x08:  // 목표 팔레트 0x10~0x1F 즉시
      fader_.fade(nullptr, 0x10, 0x10, 0, now);
      return;
    case 0x09: {  // 붉은 색조 (R 120%, G·B 80%), 0x20~0xCF, 페이드 0x10~0xEF
      Palette p = target_tinted(0x20, 0xD0, 120, 80, 80);
      fader_.fade(&p, 0x10, 0xE0, arg(0), now);
      return;
    }
    case 0x0A:
      box_.clear_speaker_back_line();
      return;
    case 0x0B:  // 백버퍼 지우고 표시: 엔진은 매 프레임 다시 그리므로 효과 없음
      return;
    case 0x0D:  // 날짜가 1996-11-22 이전이면 sale1, 이후면 sale2 (고정 첫 프레임)
      if (Unit* u = unit_arg()) {
        const std::time_t t = std::time(nullptr);
        const std::tm* lt = std::localtime(&t);
        const int ymd = (lt->tm_year + 1900) * 10000 + (lt->tm_mon + 1) * 100 + lt->tm_mday;
        play(*u, ymd < 19961122 ? "sale1" : "sale2", kAnimStatic);
        u->main_visible = true;
      }
      return;
    case 0x0E:  // 모든 유닛 제거
      for (auto& x : units_) x.reset();
      return;
    case 0x0F:  // 모든 유닛을 (15, 24) 방향 2로. 지정 유닛만 다시 만들고 나머지는 숨김
      if (Unit* u = unit_arg()) {
        for (auto& x : units_) {
          if (!x) continue;
          x->u.x = 15;
          x->u.y = 24;
          x->u.dir = 2;
          if (x.get() == u) rebuild_sprite(*x);
          else hide_all(*x, false);
        }
      }
      return;
    case 0x10:  // 유닛 9의 칸에서 나타남: 기준점 = 유닛 9 칸, 단계 8 → 200ms마다 0까지
    case 0x11:  // 유닛 9의 칸에서 사라짐: 기준점 = 유닛 9 칸, 200ms마다 8까지
      if (Unit* u = unit_arg()) {
        if (Unit* nine = by_id(9)) {
          cell_pos(nine->u.x, nine->u.y, u->over_x, u->over_y);
          u->pos_override = true;
        }
        if (c.sub == 0x10) {
          u->main_fade.level = 8;  // FUN_0040d4ad(main, 8)
          u->main_fade.start(0, 200, false, now);
        } else {
          u->main_fade.start(8, 200, true, now);
        }
      }
      return;
    case 0x12:  // 주문 동작 cast1a (방향 접두어, 재생)
    case 0x13:  // cast1b (반복) + 본 스프라이트·그림자가 200ms마다 사라짐
      if (Unit* u = unit_arg()) {
        uint8_t fl = 0;
        const std::string name = direction_anim_name(u->u.dir, c.sub == 0x12 ? "cast1a" : "cast1b", fl);
        play(*u, name, static_cast<uint8_t>(fl | kAnimPlay | (c.sub == 0x13 ? kAnimLoop : 0)));
        u->main_visible = u->shadow_visible = true;
        if (c.sub == 0x13) {
          u->main_fade.start(8, 200, true, now);
          u->shadow_fade.start(8, 200, true, now);
        }
      }
      return;
    case 0x14:  // 유닛 9: AI 0, 상태 1(기절), HP 0, 필드 모드로 다시 만들기
      if (Unit* u = by_id(9)) {
        u->u.ai = 0;
        u->u.status = 1;
        u->rec[uf::kHp] = 0;
        rebuild_sprite(*u, false);
      }
      return;
    case 0x15:  // 유닛 15: event 동작 반복
      if (Unit* u = by_id(15)) {
        uint8_t fl = 0;
        play(*u, direction_anim_name(u->u.dir, "event", fl), static_cast<uint8_t>(fl | kAnimPlay | kAnimLoop));
        u->main_visible = u->shadow_visible = true;
      }
      return;
    case 0x16:  // 유닛 14 등장: 단계 8 → 200ms마다 0까지 (본 스프라이트·그림자)
    case 0x1F:  // 지정 유닛: 200ms마다 8까지 사라짐
      if (Unit* u = c.sub == 0x16 ? by_id(14) : unit_arg()) {
        u->main_visible = u->shadow_visible = true;
        if (c.sub == 0x16) {
          u->main_fade.level = u->shadow_fade.level = 8;
          u->main_fade.start(0, 200, false, now);
          u->shadow_fade.start(0, 200, false, now);
        } else {
          u->main_fade.start(8, 200, true, now);
          u->shadow_fade.start(8, 200, true, now);
        }
      }
      return;
    case 0x17:  // 0x10~0xEF 흰색 즉시
      fader_.fade(&kWhite, 0x10, 0xE0, 0, now);
      return;
    case 0x18:  // 아군(0~9번)이 지정 유닛 쪽을 보게
      if (Unit* u = unit_arg()) {
        for (int i = 0; i < 10; ++i) {
          if (!units_[i] || units_[i].get() == u) continue;
          units_[i]->u.dir = static_cast<int16_t>(direction(units_[i]->u.x, units_[i]->u.y, u->u.x, u->u.y));
          rebuild_sprite(*units_[i]);
        }
      }
      return;
    case 0x04:  // 0x20~0x8F를 60%로 속도 16 + 효과음 magic04 (볼륨 −1400 = −14dB)
      flash(0x20, 0x70, 60, 0x10, now);
      if (sound_) sound_->sound("magic04", -1400);
      return;
    case 0x19:  // 흰색 즉시 + 0x90~0xCF 20% + 화면 갱신 + 효과음 magic04
      fader_.fade(&kWhite, 0x10, 0xE0, 0, now);
      flash(0x90, 0x40, 20, 0, now);
      if (sound_) sound_->sound("magic04");
      return;
    case 0x1A:  // 0x90~0xCF를 a%로, 속도 b
      flash(0x90, 0x40, arg(0), arg(1), now);
      return;
    case 0x1B:  // 유닛 9 HP 0
      if (Unit* u = by_id(9)) u->rec[uf::kHp] = 0;
      return;
    case 0x1C: {  // 푸른 색조 (R·G 60%, B 90%), 0x90~0xCF
      Palette p = target_tinted(0x90, 0xD0, 60, 60, 90);
      fader_.fade(&p, 0x10, 0xE0, arg(0), now);
      return;
    }
    case 0x1D:  // 유닛 7: 종족 13, 레벨 +2, 경험치 +200, 레벨업 2번 (FUN_0043f433(u, 1, 0): 난수 사용)
      if (Unit* u = by_id(7)) {
        u->u.race = 13;
        u->u.level = static_cast<int16_t>(u->u.level + 2);
        UnitRec r = record(*u);
        r[uf::kExp] = static_cast<int16_t>(r[uf::kExp] + 200);
        if (tables_ok_ && static_cast<size_t>(r[uf::kRace]) < tables_.races.size()) {
          for (int k = 0; k < 2; ++k) {
            level_up(r, tables_.races[static_cast<size_t>(r[uf::kRace])], &state_.rng);
            learn_magic(r, tables_, game_);
          }
        }
        set_record(*u, r);
      }
      return;
    case 0x1E:  // 목표 0x20~0x8F = 지금 도착 팔레트(FUN_0044a194 → FUN_0044a064), 10~245 즉시 반영. 이벤트 번호 0
      for (int i = 0x20; i < 0x90; ++i) fader_.target[i] = fader_.dest()[i];
      fader_.fade(nullptr, 10, 0xEC, 0, now);
      state_.event_no = 0;
      return;
    case 0x20:  // 기절(상태 1, HP 0), 시트 다시 읽고 필드 모드로 자세
      if (Unit* u = unit_arg()) {
        u->u.status = 1;
        u->rec[uf::kHp] = 0;
        race_sheets_.erase(u->u.race);
        rebuild_sprite(*u, false);
      }
      return;
    case 0x21:  // 땀 아이콘 (+0x78): system.apd "<F./B.>sweat", 칸 위치
      if (Unit* u = unit_arg()) {
        uint8_t fl = 0;
        const std::string name = direction_anim_name(u->u.dir, "sweat", fl);
        const int ai_idx = system_sheet_.ok ? system_sheet_.sheet.apd().find_anim(name) : -1;
        if (ai_idx >= 0) {
          u->icon.start(system_sheet_.tables, ai_idx, static_cast<uint8_t>(fl | kAnimPlay));
          u->has_icon = true;
          u->icon_visible = true;
          u->icon_y_offset = 0;
        }
      }
      return;
    case 0x22: {  // 녹색 계열 색조 + 유닛 16 연출(미구현)
      Palette p = fader_.target;
      for (int i = 0x20; i < 0xD0; ++i) {
        const int b = p[i].b * 60 / 100;
        const int g = std::min(255, p[i].g * 80 / 100);
        const int r = std::min(255, p[i].r + (b >> 1));
        p[i] = Rgb{static_cast<uint8_t>(r), static_cast<uint8_t>(g), static_cast<uint8_t>(b)};
      }
      fader_.fade(&p, 0x10, 0xE0, arg(0), now);
      if (Unit* u = by_id(16)) {  // 유닛 16 등장: 단계 8 → 200ms마다 0까지
        u->main_visible = u->shadow_visible = true;
        u->main_fade.level = u->shadow_fade.level = 8;
        u->main_fade.start(0, 200, false, now);
        u->shadow_fade.start(0, 200, false, now);
      }
      return;
    }
    case 0x23:
    case 0x24:
    case 0x25: {  // 0xD0~0xEF 즉시 색조 (23: 22와 같은 식, 24: 붉게, 25: 푸르게)
      Palette p = fader_.target;
      for (int i = 0xD0; i < 0xF0; ++i) {
        if (c.sub == 0x23) {
          const int b = p[i].b * 60 / 100;
          p[i] = Rgb{static_cast<uint8_t>(std::min(255, p[i].r + (b >> 1))),
                     static_cast<uint8_t>(std::min(255, p[i].g * 80 / 100)), static_cast<uint8_t>(b)};
        } else if (c.sub == 0x24) {
          p[i] = Rgb{static_cast<uint8_t>(std::min(255, p[i].r * 120 / 100)), static_cast<uint8_t>(p[i].g * 80 / 100),
                     static_cast<uint8_t>(p[i].b * 80 / 100)};
        } else {
          p[i] = Rgb{static_cast<uint8_t>(p[i].r * 60 / 100), static_cast<uint8_t>(p[i].g * 60 / 100),
                     static_cast<uint8_t>(p[i].b * 90 / 100)};
        }
      }
      fader_.fade(&p, 0xD0, 0x20, 0, now);
      return;
    }
    case 0x26:  // 0x20~0x8F 검정으로 속도 8 (원본은 끝날 때까지 멈춤)
      fader_.fade(&kBlack, 0x20, 0x70, 8, now);
      return;
    case 0x27:  // 목표 0x90~0xCF로 속도 i
      fader_.fade(nullptr, 0x90, 0x40, arg(0), now);
      return;
    case 0x28:
      global_473ee4_ = arg(0);
      return;
    case 0x29:  // 0x10~0xEF 흰색으로 속도 i
      fader_.fade(&kWhite, 0x10, 0xE0, arg(0), now);
      return;
    case 0x0C:  // FUN_0043b8e0(1): 적 턴 순회 위치를 처음(DAT_00472530)으로. 엔진 적 턴은 매번 처음부터 돌아 할 일 없음 (이벤트에서 안 씀)
      return;
    case 0x2A:  // FUN_00432b9a: 검은 화면에 스테이지 제목, 목표 팔레트 저장, 0x10~0x1F(글자색)를 속도 i로, 그림 모드
      stage_title_text(state_.event_no);
      picture_screen_ = Surface8(640, 480, 0);
      draw_stage_title(picture_screen_);
      saved_target_ = fader_.target;
      fader_.fade(nullptr, 0x10, 0x10, arg(0), now);
      set_all_sprites_visible(false);  // FUN_004400d8(0)
      picture_ = true;
      picture_visual2_ = false;
      return;
    case 0x2E:  // FUN_0043e629: 소지금 += i (0 ~ 999999)
      state_.money = std::clamp(state_.money + arg(0), 0, 999999);
      return;
    case 0x33:  // FUN_00408c41(0, 글): 화면 가운데 글 상자, 클릭까지 멈춤
      if (!c.strs.empty()) event_banner_ = c.strs[0];
      return;
    case 0x2F:  // 게임 종료: 저장한 0x10~0x1F·0x90~0xCF를 바로, 창 닫기, 글 상자, 검게, WM_DESTROY
    case 0x37:  // 엔딩: 같은 글 상자 + [main] CompleteFlag = 1 기록 후 종료
      fader_.fade(&saved_target_, 0x10, 0x10, 0, now);
      fader_.fade(&saved_target_, 0x90, 0x40, 0, now);
      if (c.sub == 0x37) {
        settings_.complete_flag = true;
        if (on_settings) on_settings(settings_);
        event_banner_ = kGameEndText;
        game_end_ = 1;
      } else {
        // FUN_00410c22(−1): 맵을 놓음 (화면은 다시 그리지 않음). FUN_004446e7(−1): 저장 대화상자 (DIALOG 143 저장).
        // 이 세이브(이벤트 26, 변수 a = 0)를 불러오면 Restart가 2부(start)로 이어진다
        map_loaded_ = false;
        map_released_ = true;
        if (!picture_) picture_screen_ = Surface8(640, 480, 0);
        UiLayer* keep = battle_ ? nullptr : &event_ui_;
        if (keep) {
          battle_open_save_dialog_on(*keep, true);
          game_end_ = 3;  // 대화상자가 닫히면 글 상자
        } else {
          event_banner_ = kGameEndText;
          game_end_ = 1;
        }
      }
      return;
    case 0x2B:  // 유닛 26, 27 기절
      for (int id : {26, 27})
        if (Unit* u = by_id(id)) u->u.status = 1;
      return;
    case 0x30:  // 0x20~0xEF를 60%로 속도 i (원본은 끝날 때까지 멈춤)
      flash(0x20, 0xD0, 60, arg(0), now);
      return;
    case 0x31: {  // 푸른 색조 0x20~0xCF
      Palette p = target_tinted(0x20, 0xD0, 60, 60, 90);
      fader_.fade(&p, 0x10, 0xE0, arg(0), now);
      return;
    }
    case 0x32:  // 유닛 7 종족 15
      if (Unit* u = by_id(7)) u->u.race = 15;
      return;
    case 0x34: {  // 맵 배경 팔레트 + 0xD0~0xDF 짙은 파랑 + 0x90~0xCF 푸른 색조
      Palette p = target_tinted(0x90, 0xD0, 60, 60, 90);
      if (field_.map_image().has_background) {
        const Palette& bp = field_.map_image().background.palette;
        for (int i = 0x20; i < 0x90; ++i) p[i] = bp[i];
      }
      for (int i = 0xD0; i < 0xE0; ++i) p[i] = Rgb{0, 0, 0x1E};
      fader_.fade(&p, 0x10, 0xE0, arg(0), now);
      return;
    }
    case 0x35: {  // 0xE0~0xEF 즉시 푸른 색조
      Palette p = target_tinted(0xE0, 0xF0, 60, 60, 90);
      fader_.fade(&p, 0xE0, 0x10, 0, now);
      return;
    }
    case 0x36: {  // 0xD0~0xDF (R·G 30%, B 60%) 속도 i
      Palette p = target_tinted(0xD0, 0xE0, 30, 30, 60);
      fader_.fade(&p, 0xD0, 0x10, arg(0), now);
      return;
    }
    default:
      note(c);  // 04, 10, 11 등
      return;
  }
}

// FUN_0043f1c0 (FT2 특수 명령, backup/Ft.exe). FT1과 번호 체계가 다르다
void EventScene::special_ft2(const EventCommand& c, uint32_t now) {
  static const Palette kWhite = [] {
    Palette p;
    for (auto& e : p) e = Rgb{255, 255, 255};
    return p;
  }();  // DAT_00464170
  static const Palette kBlack{};
  auto arg = [&](size_t i) { return i < c.ints.size() ? c.ints[i] : 0; };
  // FT2 특수 명령 FUN_0043f1c0에서 FUN_0043f190으로 유닛을 읽는 것 (번호 24 = 결과 대상)
  const bool arg_unit = c.sub == 0x02 || c.sub == 0x03 || c.sub == 0x05 || c.sub == 0x0B || c.sub == 0x0D ||
                        c.sub == 0x0E || c.sub == 0x0F || c.sub == 0x10 || c.sub == 0x11 || c.sub == 0x1A ||
                        c.sub == 0x1F || c.sub == 0x21 || c.sub == 0x24 || c.sub == 0x25 || c.sub == 0x2B ||
                        c.sub == 0x2E || c.sub == 0x2F || c.sub == 0x30;
  auto unit_arg = [&]() -> Unit* {
    return c.ints.empty() ? nullptr : (arg_unit ? find_arg(c.ints[0]) : find(c.ints[0]));
  };
  auto set_flag = [&](bool v) {
    if (c.flag_out) *c.flag_out = v ? 1 : 0;
  };
  auto show = [](Unit& x, bool v) { x.main_visible = x.icon_visible = x.shadow_visible = v; };
  auto incapacitated = [](int s) { return s == 1 || s == 4 || s == 5 || s == 3 || s == 8; };
  switch (c.sub) {
    case 0x01:  // 10~49번 칸에서 AI 1인 유닛(오브젝트) 제거 (레코드 +0x12 = 워드 9)
      for (int i = 10; i < 50; ++i)
        if (units_[i] && units_[i]->u.ai == 1) units_[i].reset();
      return;
    case 0x02:  // 그림자 끄기(0) / 없으면 LARGE.M으로 만들기
      if (Unit* u = unit_arg()) {
        if (arg(1) == 0) {
          u->has_shadow = false;
        } else if (!u->has_shadow && system_sheet_.ok) {
          const int ai = system_sheet_.sheet.apd().find_anim("LARGE.M");
          if (ai >= 0) {
            u->shadow.start(system_sheet_.tables, ai, kAnimStatic);
            u->has_shadow = u->shadow_visible = true;
          }
        }
      }
      return;
    case 0x03:  // +0x5C = +0x60 = i, 자세 다시 만들기
      if (Unit* u = unit_arg()) {
        u->f5c = u->f60 = arg(1);
        rebuild_sprite(*u);
      }
      return;
    case 0x05:  // 지정 유닛만 다시 만들고 아군 칸(0~9)의 나머지는 숨김
      if (Unit* u = unit_arg()) {
        for (int i = 0; i < 10; ++i) {
          if (!units_[i]) continue;
          if (units_[i].get() == u) rebuild_sprite(*u);
          else show(*units_[i], false);
        }
        clear_pos_overrides();  // FUN_0041ae20: 모든 스프라이트를 유닛 칸에 다시 놓음
      }
      return;
    case 0x07:  // 0x20~0xCF를 60%로 속도 i
      flash(0x20, 0xB0, 60, arg(0), now);
      return;
    case 0x08:  // 예/아니오 질문 (대화상자 0x7E/0xA3, FUN_00430020)
      ft2_special_08(c);
      return;
    case 0x09:  // 보수(돈 + 글) → 경험치 배분(DIALOG 162) → 레벨업 글
      ft2_special_09(c);
      return;
    case 0x13:  // 게임 끝: "게임을 종료합니다. 수고하셨습니다." → CompleteFlag = 1 → 창 닫기 (엔진: 제목 화면)
      ft2_message(XS(0x00000000u, 0x0044C454u, 34).c(), nullptr, 0);
      event_seq_.push_back([this](uint32_t t) {
        settings_.complete_flag = true;
        if (on_settings) on_settings(settings_);
        game_end_to_title(t);
      });
      return;
    case 0x1A:  // FUN_00411fe0 + FUN_004122a0: 유닛 본 스프라이트(+0x70)로 이름 그대로의 동작을 칸 위치에서 한 번 재생
      // 배우 이름·플래그 FUN_00411f40: 접두사 없음(FUN_00412120이 비트 2를 켬), 플래그 1, 유닛 방향이 1·2면 | 0x10
      // (좌우 반전). 반전하지 않으면 동작의 이동량이 반대가 된다 (EVENT00 begin: 카린에게 차인 알이 카린 쪽으로 날아감)
      if (Unit* u = unit_arg(); u && !c.strs.empty()) {
        const bool flip = u->u.dir == 1 || u->u.dir == 2;
        play(*u, c.strs[0], static_cast<uint8_t>(kAnimPlay | (flip ? kAnimFlipX : 0)));
        u->main_visible = true;
        u->shadow_follow = true;
      }
      return;
    case 0x28:  // 모든 유닛: HP 최대, MP 최대의 절반, 상태 0 (9 제외), +0x64 = 0
      export_units();
      for (size_t i = 0; i < 50; ++i) {
        UnitRec& r = state_.units[i];
        if (r[uf::kId] == 0) continue;
        r[uf::kHp] = r[uf::kMaxHp];
        r[uf::kMp] = static_cast<int16_t>(r[uf::kMaxMp] / 2);
        if (r[uf::kStatus] != 9) r[uf::kStatus] = 0;
        r[0x32] = r[0x33] = 0;
        if (units_[i]) set_record(*units_[i], r);
      }
      return;
    case 0x29:
    case 0x2A:
    case 0x2B:
    case 0x2E:
      ft2_battle_unit_special(c);
      return;
    case 0x2C: {  // 돈 + i, register 소리, "%dGold(을)를 손에 넣었다"
      state_.money = std::clamp(state_.money + arg(0), 0, 999999);
      char buf[64];
      std::snprintf(buf, sizeof buf, XS(0x00000000u, 0x0044C3F4u, 24), arg(0));
      ft2_message(buf, "register", 0);
      return;
    }
    case 0x37:  // [main] CompleteFlag = 1
      settings_.complete_flag = true;
      if (on_settings) on_settings(settings_);
      return;
    case 0x0B:  // 땀 아이콘 (FT1 특수 21과 같음)
      if (Unit* u = unit_arg()) {
        uint8_t fl = 0;
        const std::string name = direction_anim_name(u->u.dir, "sweat", fl);
        const int ai = system_sheet_.ok ? system_sheet_.sheet.apd().find_anim(name) : -1;
        if (ai >= 0) {
          u->icon.start(system_sheet_.tables, ai, static_cast<uint8_t>(fl | kAnimPlay));
          u->has_icon = u->icon_visible = true;
          u->icon_y_offset = 0;
        }
      }
      return;
    case 0x0C:  // 적 칸에서 번호 8·0x18·30 초과이고 (HP 0이거나 상태 1이 아닌) 유닛 제거. HP는 전투 단계
      for (int i = 10; i < 50; ++i) {
        auto& x = units_[i];
        if (x && (x->u.id == 8 || x->u.id == 0x18 || x->u.id > 0x1E) && (x->rec[uf::kHp] == 0 || x->u.status != 1))
          x.reset();
      }
      return;
    case 0x0D:  // 표시 후 간격 i마다 사라짐
      if (Unit* u = unit_arg()) {
        u->main_visible = u->shadow_visible = true;
        u->main_fade.start(8, static_cast<uint32_t>(arg(1)), true, now);
        u->shadow_fade.start(8, static_cast<uint32_t>(arg(1)), true, now);
      }
      return;
    case 0x0E:  // 단계 8에서 간격 i마다 나타남
      if (Unit* u = unit_arg()) {
        u->main_fade.level = u->shadow_fade.level = 8;
        u->main_fade.start(0, static_cast<uint32_t>(arg(1)), false, now);
        u->shadow_fade.start(0, static_cast<uint32_t>(arg(1)), false, now);
      }
      return;
    case 0x0F:  // 표시/숨김. 상태 9이고 AI가 1이 아니며 표시면 상태 0으로 다시 만듦
      if (Unit* u = unit_arg()) {
        if (u->u.status == 9 && u->u.ai != 1 && arg(1) != 0) {
          u->u.status = 0;
          rebuild_sprite(*u);
        }
        show(*u, arg(1) != 0);
      }
      return;
    case 0x10:  // 아군 칸이 지정 유닛 쪽을 보게
      if (Unit* u = unit_arg()) {
        for (int i = 0; i < 10; ++i) {
          if (!units_[i] || units_[i].get() == u) continue;
          units_[i]->u.dir = static_cast<int16_t>(direction(units_[i]->u.x, units_[i]->u.y, u->u.x, u->u.y));
          rebuild_sprite(*units_[i]);
        }
      }
      return;
    case 0x11:  // 일반 유닛(8)으로, HP 0, 상태 1
      if (Unit* u = unit_arg()) {
        u->u.id = 8;
        u->u.status = 1;
        u->rec[uf::kHp] = 0;
        rebuild_sprite(*u);
      }
      return;
    case 0x12:  // 모든 유닛 표시/숨김. 상태 9이고 표시면 상태 0으로 다시 만듦
      for (auto& x : units_) {
        if (!x) continue;
        if (x->u.status == 9 && arg(0) != 0) {
          x->u.status = 0;
          rebuild_sprite(*x);
        }
        show(*x, arg(0) != 0);
      }
      return;
    case 0x14:  // 목표 0x10~0x1F, 0x90~0xCF 즉시. 이벤트 번호 0
      fader_.fade(nullptr, 0x10, 0x10, 0, now);
      fader_.fade(nullptr, 0x90, 0x40, 0, now);
      state_.event_no = 0;
      return;
    case 0x15:  // 백버퍼 지우고 표시: 효과 없음
      return;
    case 0x16:  // 10~245 흰색으로 속도 i
      fader_.fade(&kWhite, 10, 0xEC, arg(0), now);
      return;
    case 0x18:  // 목표 0x10~0x1F로 속도 i
      fader_.fade(nullptr, 0x10, 0x10, arg(0), now);
      return;
    case 0x19: {  // 붉은 색조 (FT1 09)
      Palette p = target_tinted(0x20, 0xD0, 120, 80, 80);
      fader_.fade(&p, 0x10, 0xE0, arg(0), now);
      return;
    }
    case 0x1D:  // 0xD0~0xEF를 둘째 인자 %로, 속도 첫째 인자
      flash(0xD0, 0x20, arg(1), arg(0), now);
      return;
    case 0x1E:  // 목표 0x90~0xCF로 속도 i
      fader_.fade(nullptr, 0x90, 0x40, arg(0), now);
      return;
    case 0x1F:  // 본 스프라이트 기준점을 32픽셀 위로
      if (Unit* u = unit_arg()) u->off_y -= 0x20;
      return;
    case 0x20:  // 같음 = (DAT_00449278 == 7) (FUN_00402610)
      // 전투 입력 상태 7 = 적 턴: 턴 종료(메뉴 0x9C49, 예)에서 이전 상태 DAT_0044dc48 = 7로 두었다가 되돌린 값이고,
      // FUN_00408b30이 적 AI(FUN_0040b850)를 돌리다 끝나면 6 → 0 (다음 턴). 전투 대화(FUN_00414c10)는 아군 명령
      // (FUN_004042e0, 상태 0)과 적 AI(FUN_0040b970, 상태 7) 양쪽에서 열리고, 대화 중에도 이 값은 그대로다.
      // 엔진의 적 턴 진행(turn_running)이 같은 구간이다 (EVENT03 battle18·19: 적이 걸어온 대화만)
      set_flag(battle_ && battle_->turn_running);
      return;
    case 0x21:  // 그리기 종류: i = 0이면 1(먼저), 아니면 5(나중)
      if (Unit* u = unit_arg()) u->draw_kind = arg(1) == 0 ? 1 : 5;
      return;
    case 0x23: {  // 같음 = 유닛 1 또는 2가 행동 가능 (상태 1·4·5·3·8·9가 아님)
      auto ok = [&](int id) {
        Unit* u = find(id);
        return u && !incapacitated(u->u.status) && u->u.status != 9;
      };
      set_flag(ok(1) || ok(2));
      return;
    }
    case 0x24:  // 상태 8
      if (Unit* u = unit_arg()) {
        u->u.status = 8;
        rebuild_sprite(*u);
      }
      return;
    case 0x25:  // 아이템 습득 (FUN_004199d0): 성공이면 find 소리 + "%s(은)는 %s(을)를 손에 넣었다", 아니면 "…더이상 가지고 있지 않았다"
      if (Unit* u = unit_arg()) {
        export_units();
        const size_t slot = static_cast<size_t>(std::find_if(units_.begin(), units_.end(),
                                                             [&](const auto& p) { return p.get() == u; }) - units_.begin());
        UnitRec& r = state_.units[slot < 50 ? slot : 0];
        const int item = arg(1);
        const bool ok = slot < 50 && give_item_to(state_, tables_, r, item, 1);
        if (ok && slot < 50) set_record(*u, r);
        set_flag(ok);
        char buf[128];
        const std::string who = unit_name(record(*u));
        if (ok) {
          const std::string what = item >= 0 && static_cast<size_t>(item) < tables_.items.size() ? tables_.items[static_cast<size_t>(item)].name : "";
          std::snprintf(buf, sizeof buf, XS(0x00000000u, 0x0044C434u, 29),
                        who.c_str(), what.c_str());
          ft2_message(buf, "find", 0);
        } else {
          std::snprintf(buf, sizeof buf, XS(0x00000000u, 0x0044C410u, 34),
                        who.c_str());
          ft2_message(buf, nullptr, 0);
        }
      }
      return;
    case 0x26:  // 0x20~0x8F를 0%(검정)로 속도 i
      flash(0x20, 0x70, 0, arg(0), now);
      return;
    case 0x27:  // 모든 그림자 숨김
      for (auto& x : units_)
        if (x) x->shadow_visible = false;
      return;
    case 0x2D: {  // 녹색 계열 색조 (FT1 22 식)
      Palette p = fader_.target;
      for (int i = 0x20; i < 0xD0; ++i) {
        const int b = p[i].b * 60 / 100;
        p[i] = Rgb{static_cast<uint8_t>(std::min(255, p[i].r + (b >> 1))),
                   static_cast<uint8_t>(std::min(255, p[i].g * 80 / 100)), static_cast<uint8_t>(b)};
      }
      fader_.fade(&p, 0x10, 0xE0, arg(0), now);
      return;
    }
    case 0x2F:  // 같음 = 기절(상태 1)도 AI 7도 아님
      if (Unit* u = unit_arg()) set_flag(!(u->u.status == 1 || u->u.ai == 7));
      return;
    case 0x30:  // HP 회복, 상태 0 (스프라이트는 다음에 다시 만들 때)
      if (Unit* u = unit_arg()) {
        u->rec[uf::kHp] = u->rec[uf::kMaxHp];
        u->u.status = 0;
      }
      return;
    case 0x31: {  // 푸른 색조 0x20~0xCF
      Palette p = target_tinted(0x20, 0xD0, 60, 60, 90);
      fader_.fade(&p, 0x10, 0xE0, arg(0), now);
      return;
    }
    case 0x32: {  // 0xD0~0xEF 즉시 푸른 색조
      Palette p = target_tinted(0xD0, 0xF0, 60, 60, 90);
      fader_.fade(&p, 0xD0, 0x20, 0, now);
      return;
    }
    case 0x35:
    case 0x36: {  // 0x20~0x8F를 흰색 쪽으로 절반, 0x10~0x1F·0x90~0xCF(35는 0xD0~0xEF도) 40%
      Palette p = fader_.target;
      for (int i = 0x20; i < 0x90; ++i) {
        p[i] = Rgb{static_cast<uint8_t>((p[i].r + 255) / 2), static_cast<uint8_t>((p[i].g + 255) / 2),
                   static_cast<uint8_t>((p[i].b + 255) / 2)};
      }
      fader_.fade(&p, 0x20, 0x70, 0, now);
      flash(0x10, 0x10, 40, 0, now);
      flash(0x90, 0x40, 40, 0, now);
      if (c.sub == 0x35) flash(0xD0, 0x20, 40, 0, now);
      return;
    }
    case 0x38:  // 행동 가능한(또는 AI 7) 유닛의 애니메이션 멈춤
    case 0x39:  // … 다시 재생
      for (auto& x : units_) {
        if (!x) continue;
        const int s = x->u.status;
        if (x->u.ai == 7 || (!incapacitated(s) && s != 9)) {
          if (c.sub == 0x38) x->player.pause();
          else x->player.resume();
        }
      }
      return;
    case 0x04:  // 마을 메뉴 표 [a] = b (FUN_00442360, 인덱스 검사 없음)
      if (arg(0) >= 0 && arg(0) < 20) state_.town.menu[static_cast<size_t>(arg(0))] = arg(1);
      return;
    case 0x0A:  // 시간대 (FUN_00442300): 2 = 저녁, 3 = 밤, 그 밖(≠0) = 낮
      state_.town.time_of_day(arg(0));
      return;
    case 0x34:  // 변수[i] = 지금 시간대 코드 (FUN_00442300(0))
      if (c.value_out) *c.value_out = state_.town.time_of_day(0);
      return;
    case 0x33:  // 슬롯 i에 저장 (FUN_0041e530)
      request_save(arg(0));
      return;
    case 0x17:
      global_44923c_ = arg(0);
      return;
    case 0x22:
      state_.town.flag_c72c = arg(0);
      return;
    default:
      note(c);
      return;
  }
  (void)kBlack;
}

int EventScene::quake_rand(int n) {
  // FUN_0042f410과 같은 식 (Wichmann-Hill). 원본은 게임 난수를 프레임마다 쓰지만, 엔진은 그리기 횟수가 결과
  // (적 레벨업 등)를 바꾸지 않도록 따로 둔다
  int* r = quake_rng_;
  r[0] = (r[0] % 0xB1) * 0xAB - (r[0] / 0xB1) * 2;
  r[1] = (r[1] % 0xB0) * 0xAC - (r[1] / 0xB0) * 0x23;
  r[2] = (r[2] % 0xB2) * 0xAA - (r[2] / 0xB2) * 0x3F;
  if (r[0] < 0) r[0] += 0x763D;
  if (r[1] < 0) r[1] += 0x7663;
  if (r[2] < 0) r[2] += 0x7673;
  const int v = r[0] + r[1] + r[2];
  return n > 0 ? v % n : v;
}

void EventScene::update_scroll(uint32_t now) {
  // 인터프리터 앞부분: 간격마다 한 번 이동, 막히거나 목표에서 멀어지면 끝
  if (scroll_interval_ == 0 || now <= scroll_last_ + scroll_interval_) return;
  const int cx = scroll_x_ + 0x140, cy = scroll_y_ + 0xF0;
  set_center(cx + scroll_dx_, cy + scroll_dy_);
  const int nx = scroll_x_ + 0x140, ny = scroll_y_ + 0xF0;
  if (cx == nx && cy == ny) scroll_interval_ = 0;
  if (scroll_tx_ >= 0) {
    const uint32_t ddx = static_cast<uint32_t>(std::abs(cx - scroll_tx_));
    const uint32_t ddy = static_cast<uint32_t>(std::abs(cy - scroll_ty_));
    const uint32_t dist = ddy * ddy + ddx * ddx;
    if (scroll_dist_ != 0 && scroll_dist_ < dist) scroll_interval_ = 0;
    scroll_dist_ = dist;
  }
  scroll_last_ = now;
}

bool EventScene::visual_begin(int index, uint32_t now) {
  if (game_ == Game::FT2) {  // FUN_00427060 + 모드 8 (FUN_00420480)
    if (!visual2_) visual2_ = std::make_unique<VisualPlayer2>(fs_, *fonts_lib_, fader_, sound_, state_.rng);
    if (!visual2_->begin(index, now)) return false;
    picture_ = true;  // DAT_00462610 = 1
    picture_visual2_ = true;
    picture_screen_ = visual2_->screen();
    return true;
  }
  if (!visual_) visual_ = std::make_unique<VisualPlayer>(fs_, *fonts_lib_, fader_, sound_, state_.rng);
  if (!visual_->begin(index, now)) return false;
  picture_ = true;  // DAT_004628f0 = 1: 장면이 끝난 뒤에도 op 33까지 마지막 화면이 남는다
  picture_visual2_ = false;
  picture_screen_ = visual_->screen();
  return true;
}

void EventScene::update(uint32_t now, bool ctrl) {
  now_ = now;
  if (game_ == Game::FT2 && map_loaded_ && (map_no_ == 0x17 || map_no_ == 0x1A || map_no_ == 0x34))
    field_.set_background_shift(static_cast<int>(now / 100));  // FUN_004072f0: 100ms마다 배경 줄을 1px 돌림
  else  // 원본은 배경 그림 자체를 돌리고 맵을 읽을 때 새로 읽는다: 다른 맵에서는 돌리지 않은 배경 (3차 플레이 테스트 4번)
    field_.set_background_shift(0);
  // FUN_004072f0 case 0x21/0x2A: 바다 그림 6장을 200ms마다 넘긴다 (5일차 보트하우스 앞·안, 3차 플레이 테스트 12번)
  if (field_.sea_frame_count() > 0) field_.set_sea_frame(static_cast<int>((now / 200) % 6));
  // FUN_004072f0 case 0x36: 49ms 넘게 지났으면 한 번 움직인다 (광차 전투, 3차 플레이 테스트 15번)
  if (field_.mine_cart() && now - mine_tick_ms_ > 0x31) {
    mine_tick_ms_ = now;
    field_.mine_cart_tick();
  }
  // FUN_004072f0 case 0x23·0x24·0x25·0x4E (16일째 앨비스 전투 등, 3차 플레이 테스트 22번): FUN_00408a50이 부를 때마다(게임 틱,
  // 이 경우는 DAT_004493cc를 고치지 않음) 구름 띠를 흘리고 번개를 바꾼다. FUN_00408a50은 모드 1(전투 조작)과 모드 4(이벤트, 그림
  // 중이 아닐 때)에서만 불리고 공격(2)·마법(3) 연출 중에는 멈춘다. 새 번개가 치면 모드 1일 때만 0x20~0x8F를 번개 그림 색으로 곧바로
  // 바꾸고 0x20~0xCF를 속도 2로 목표 팔레트에 되돌린다 (FUN_004180d0(번개 색, 0x20, 0x70, 0, 0), FUN_004180d0(0, 0x20, 0xB0, 2, 1)).
  // 이벤트 중에 번쩍이면 페이드가 끝나지 않아 wait_fade가 풀리지 않는다
  const bool battle_fx = battle_ && (battle_->anim.active || battle_->magic.active);
  // 번개 그림(64×192, 색 키 없음)은 원본은 늘 그리지만, 엔진은 전투 조작 중에만 그린다. 이벤트의 하얀 번쩍임(팔레트를 흰색 쪽으로)
  // 때 번개 칸의 검은 바탕이 밝아져 흰 네모로 보였다 (1차 클리어 뒤 요청 1번). 공격·마법 연출 중에도 그리지 않는다
  field_.set_storm_bolts(battle_ && !battle_->event_running && !battle_fx);
  // 맵 0x45(17일째 손 바이스, 3차 플레이 테스트 24번)의 구름 띠도 같은 틱 (이 경우도 DAT_004493cc를 고치지 않음, 번쩍임 없음)
  if ((field_.storm() || field_.cloud_sea()) && map_loaded_ && !picture_ && !town_.active && !battle_fx) {
    const bool mode1 = battle_ && !battle_->event_running;
    const uint64_t tick = static_cast<uint64_t>(now) * 60 / 1000;
    for (int n = 0; storm_tick_ < tick; ++storm_tick_) {
      if (n++ >= 4) {  // 오래 멈췄다가 돌아오면 밀린 틱은 버린다
        storm_tick_ = tick;
        break;
      }
      if (field_.cloud_sea()) {
        field_.cloud_sea_tick();
        continue;
      }
      if (field_.storm_tick([this](int k) { return quake_rand(k); }) && mode1) {
        fader_.fade(&field_.storm_palette(), 0x20, 0x70, 0, now);
        fader_.fade(nullptr, 0x20, 0xB0, 2, now);
      }
    }
  }
  if (pending_load_ != -1) process_pending_load();
  town_tick(now);  // 불러오기 대화상자 뒤 (전투를 지우므로 전투 처리 밖에서)
  if (visual2_ && visual2_->active()) {  // FT2 게임 모드 8 (FUN_00420480)
    visual2_->update(now);
    picture_screen_ = visual2_->screen();
  }
  if (visual_ && visual_->active()) {  // 게임 모드 8 (FUN_0043820a)
    visual_->update(now);
    picture_screen_ = visual_->screen();
  }
  if (game_end_ == 3 && !event_ui_open()) {  // 특수 2F: 저장 대화상자 뒤 글 상자
    event_banner_ = kGameEndText;
    game_end_ = 1;
  }
  if (game_end_ == 1 && event_banner_.empty()) {  // 특수 2F·37: 글 상자 뒤 10~245를 검게 (속도 0x10)
    static const Palette kBlack{};
    fader_.fade(&kBlack, 10, 0xEC, 0x10, now);
    game_end_ = 2;
  }
  fader_.update(now);
  if (game_end_ == 2 && !fader_.fading()) {
    game_end_to_title(now);
    return;
  }
  if (sound_) sound_->update(now);
  update_scroll(now);
  // FT1 op 1D: 클릭(또는 Ctrl)으로 제목 대기가 풀리면 다음 명령 전에 회복·저장
  if (stage_title_ && (!vm_.waiting_click() || ctrl)) {
    stage_title_end(now);
    vm_.click();
  }
  event_seq_tick(now);  // FT2 특수 명령의 글 상자·대화상자 차례
  if (vm_.state() == EventVM::State::Running) vm_.step(*this, now, ctrl);
  if (const int n = vm_.take_next_event(); n >= 0) state_.event_no = n;  // FT2 특수 06
  for (auto& up : units_) {
    if (!up) continue;
    up->main_fade.tick(now);
    up->shadow_fade.tick(now);
    if (up->has_shadow) up->shadow.update(system_sheet_.tables, now);
    if (up->has_icon) up->icon.update(system_sheet_.tables, now);
  }
  for (auto& up : units_) {
    if (!up || !drawable(*up)) continue;
    Unit& u = *up;
    u.player.update(u.sheet->tables, now);
    if (u.walking && !u.player.active()) {  // 한 칸 끝: 다음 칸으로
      static const int kDx[4] = {0, 1, -1, 0}, kDy[4] = {1, 0, 0, -1};
      const int d = u.path[u.step];
      u.u.x += kDx[d];
      u.u.y += kDy[d];
      ++u.step;
      start_walk_step(u);
    }
  }
  battle_tick(now);
  palette_out_ = fader_.shown();
  // DIALOG 145: 얼굴 그림 색 0xD0~0xDF를 화면 팔레트에 (FUN_0044a4b4(0, 0xD0, 0x10))
  if (battle_ && battle_->dialog.active() && battle_->dialog.template_id() == 145 && battle_->info_face_ok)
    for (size_t i = 0xD0; i < 0xE0; ++i) palette_out_[i] = battle_->info_face.palette[i];
  // DIALOG 107 능력 쪽: 얼굴 색 0xE0~0xEF (FUN_00440ff7: FUN_0044a4b4(0, 0xE0, 0x10))
  if (const UiLayer* L = ui_layer(); L && L->dialog.active() && L->dialog.template_id() == 107 && L->list_face_ok) {
    for (const auto& c : L->dialog.controls())
      if (c.kind == w32::Dialog::Kind::Tab && c.tab == 0)
        for (size_t i = 0xE0; i < 0xF0; ++i) palette_out_[i] = L->list_face.palette[i];
  }
  w32::set_static_colors(palette_out_);  // 8비트 창 모드: 0~9, 246~255는 Windows 시스템 색
}

void EventScene::shadow_pos(const Unit& u, int& x, int& y) const {
  int sx, sy;
  cell_pos(u.u.x, u.u.y, sx, sy);
  if (u.shadow_follow) {
    // FT2 특수 1A (FUN_00410e10): x = 본 스프라이트의 그려진 x, y = 칸 y에서 바닥 기울기(x 이동량의 1/2)만큼.
    // 단계 방향(유닛 방향) 0·3이면 dx/2를 빼고 1·2면 더한다
    const int dx = u.player.disp_x() + u.off_x;
    x = sx + dx;
    y = sy - ((u.u.dir == 0 || u.u.dir == 3) ? (dx >> 1) : (-dx >> 1));
    return;
  }
  if (!u.walking || u.step >= u.path.size() || u.player_sheet != u.sheet) {
    x = sx;  // FUN_0040d087: 유닛 칸
    y = sy;
    return;
  }
  // FUN_00401305: x = 본 스프라이트의 현재 x. 경로 칸(출발, 도착) 중 화면 x가 가장 가까운 칸을 골라
  // 그 칸 y에서 바닥 기울기(x 차이의 1/2)만큼 맞춘다
  static constexpr int kDx[4] = {0, 1, -1, 0}, kDy[4] = {1, 0, 0, -1};
  const int dir = u.path[u.step];
  const int mx = sx + u.player.disp_x() + u.off_x;
  int cx = u.u.x, cy = u.u.y, best = 0, gx = sx, gy = sy, diff = 0;
  for (int i = 0; i <= 1; ++i) {
    int px, py;
    cell_pos(cx, cy, px, py);
    const int d = px - mx;
    if (i == 0) best = std::abs(d);
    else if (best <= std::abs(d)) break;
    else best = std::abs(d);
    gx = px;
    gy = py;
    diff = d;
    cx += kDx[dir];
    cy += kDy[dir];
  }
  const int adj = (dir == 0 || dir == 3) ? (-diff) >> 1 : diff >> 1;
  x = gx - diff;
  y = gy - adj;
}

std::vector<std::string> EventScene::debug_units() {
  std::vector<std::string> out;
  for (auto& up : units_) {
    if (!up) continue;
    const Unit& u = *up;
    char buf[260];
    std::snprintf(buf, sizeof buf,
                  "unit %d race %d cell %d,%d sprite %d sheet %s anim %d pose %d shadow %d walking %d disp %d,%d off %d,%d over %d icon %d",
                  u.u.id, u.u.race, u.u.x, u.u.y, drawable(u) ? 1 : 0,
                  u.sheet && !u.sheet->sheet.apd().bmp_names.empty() ? u.sheet->sheet.apd().bmp_names[0].c_str() : "-",
                  u.player.anim(), u.player.pose(), u.has_shadow ? 1 : 0, u.walking ? 1 : 0, u.player.disp_x(),
                  u.player.disp_y(), u.off_x, u.off_y, u.pos_override ? 1 : 0, (u.has_icon && u.icon_visible) ? 1 : 0);
    out.push_back(buf);
  }
  return out;
}

bool EventScene::shadow_draw_pos(int id, int& x, int& y, int& depth) {
  Unit* u = find(id);
  if (!u || !u->has_shadow || !u->shadow_visible) return false;
  shadow_pos(*u, x, y);
  depth = u->u.x + u->u.y;
  if (u->walking && u->step < u->path.size() && (u->path[u->step] == 0 || u->path[u->step] == 1)) ++depth;
  return true;
}

bool EventScene::unit_draw_pos(int id, int& x, int& y, int& pose, bool& walking) {
  Unit* u = find(id);
  if (!u || !drawable(*u) || !u->main_visible) return false;
  int sx, sy;
  cell_pos(u->u.x, u->u.y, sx, sy);
  x = sx + u->player.disp_x() + u->off_x;
  y = sy + u->player.disp_y() + u->off_y;
  pose = u->player.pose();
  walking = u->walking;
  return true;
}

void EventScene::draw(Surface8& screen_out) {
  if (town_.active && !title_) {  // FT2 마을 (게임 모드 9)
    town_draw(screen_out);
    return;
  }
  if (picture_) {  // CG 표시 중: 원본은 맵을 다시 그리지 않고 그림 위에 메시지 레이어만 덮는다
    screen_out.blit(picture_screen_, Rect{0, 0, 640, 480}, 0, 0);
    // FT2 비주얼 장면(op 34, 게임 모드 8)은 FUN_0042a380이 장면 레이어만 백버퍼에 그려 내보내고 글 면(DAT_004499d0)은
    // 합치지 않는다. 앞 대사가 남아 장면 위에 덮이지 않게 (EVENT07 알이 카린을 부르는 대사 뒤 장면 27, 3차 플레이 테스트 16번)
    if (!picture_visual2_ && !picture_box_hidden_) box_.draw(screen_out);
    if (event_ui_open()) draw_event_ui(screen_out);
    if (!event_banner_.empty()) draw_banner(screen_out, event_banner_);
    return;
  }
  // FT2 특수 17 지진 (FUN_00408580): 세기 a ≠ 0이면 그리는 동안만 스크롤을 x += rand(a+1) − a/2,
  // y += rand(2a+1) − a (맵 안으로 자름) 옮기고 끝나면 되돌린다. 유닛도 맵과 함께 흔들린다 (3차 플레이 테스트 14번)
  struct ScrollRestore {
    int& x;
    int& y;
    int ox, oy;
    ~ScrollRestore() { x = ox, y = oy; }
  } scroll_restore{scroll_x_, scroll_y_, scroll_x_, scroll_y_};
  if (game_ == Game::FT2 && global_44923c_ != 0 && map_loaded_) {
    const int a = global_44923c_;
    const Surface8& img = field_.map_image().pixels;
    const int dx = quake_rand(a + 1) - a / 2;
    const int dy = quake_rand(a * 2 + 1) - a;
    scroll_x_ = std::max(0, std::min(scroll_x_ + dx, img.width() - 0x280));
    scroll_y_ = std::max(0, std::min(scroll_y_ + dy, img.height() - 0x1E0));
  }
  // 전투 마법: 화면 흔들기(맵·유닛을 그린 화면을 옮겨 찍음, 원본 FUN_0044afac), 맵 대신 배경 그림
  int shake_x = 0, shake_y = 0;
  if (battle_) battle_magic_shake(shake_x, shake_y);
  Surface8 shaken;
  if (shake_x != 0 || shake_y != 0) shaken = Surface8(screen_out.width(), screen_out.height(), 0);
  Surface8& screen = (shake_x != 0 || shake_y != 0) ? shaken : screen_out;
  if (title_) {  // 제목 화면: title.bmp + 불러오기 대화상자
    screen_out.fill(0);
    const Surface8& t = title_img_.pixels;
    screen_out.blit(t, Rect{0, 0, t.width(), t.height()}, 0, 0);
    if (title_ui_.dialog.active()) battle_draw_dialog(screen_out);
    title_ui_.confirm.draw(screen_out, ui_);
    return;
  }
  if (map_released_) {  // 맵을 놓은 뒤 (게임 오버): 다시 그리지 않으므로 그림을 닫아도 마지막 그림이 남는다
    screen_out.blit(picture_screen_, Rect{0, 0, 640, 480}, 0, 0);
    box_.draw(screen_out);
    if (event_ui_open()) draw_event_ui(screen_out);
    if (!event_banner_.empty()) draw_banner(screen_out, event_banner_);
    return;
  }
  if (battle_ && battle_->satellite) {  // 전체 지도: 맵·유닛 대신 축소 지도만 (원본은 열 때 한 번 그리고 그대로)
    battle_draw_satellite(screen_out);
    return;
  }
  const bool magic_bg = battle_ && battle_magic_background(screen);
  if (magic_bg) {
  } else if (!map_loaded_) {
    screen.fill(0);
  } else {
    field_.draw(screen, scroll_x_, scroll_y_);
  }
  // 원본 FUN_0040eb88: 깊이(칸 x+y) 순으로 그리며 앞줄 맵 조각이 스프라이트를 가린다
  std::vector<SpriteDraw> sprites;
  for (auto& up : units_) {
    if (!up || !drawable(*up) || !up->main_visible) continue;
    Unit* u = up.get();
    SpriteDraw d;
    // 깊이 = 이동 목표 칸 (+0x46). 걷는 중이면 출발 칸과 도착 칸 중 x+y가 큰 쪽 (FUN_004027ff의 [5],[6])
    d.depth = u->u.x + u->u.y;
    if (u->walking && u->step < u->path.size()) {
      const int dir = u->path[u->step];
      if (dir == 0 || dir == 1) d.depth += 1;  // s(+y), e(+x)
    }
    if (u->u.race == object_race()) d.mode = u->u.id < 4000 ? 3 : 5;  // 오브젝트 (op 13/14)
    else d.mode = u->u.ai == 7 ? 3 : 4;                       // 유닛 (FUN_0043d9d0)
    if (u->draw_kind >= 0) d.mode = u->draw_kind;
    d.draw = [this, u](Surface8& dst) {
      int sx, sy;
      cell_pos(u->u.x, u->u.y, sx, sy);
      if (u->pos_override) {
        sx = u->over_x;
        sy = u->over_y;
      }
      return u->sheet->sheet.draw_pose(dst, u->player.pose(), u->player.draw_flip(),
                                       sx + u->player.disp_x() + u->off_x - scroll_x_,
                                       sy + u->player.disp_y() + u->off_y - scroll_y_, u->main_fade.level);
    };
    sprites.push_back(std::move(d));
  }
  // 보조 스프라이트: 그림자(종류 2)는 같은 깊이에서 본 스프라이트보다 먼저, 상태 아이콘(종류 5)은 나중
  for (auto& up : units_) {
    if (!up) continue;
    Unit* u = up.get();
    int depth = u->u.x + u->u.y;
    if (u->walking && u->step < u->path.size() && (u->path[u->step] == 0 || u->path[u->step] == 1)) ++depth;
    if (u->has_shadow && u->shadow_visible) {
      SpriteDraw d;
      d.depth = depth;
      d.mode = 2;
      d.draw = [this, u](Surface8& dst) {
        int x, y;
        shadow_pos(*u, x, y);
        x -= scroll_x_;
        y -= scroll_y_;
        if (u->shadow_pin) {  // 공격 배우가 화면 좌표로 둠
          x = u->shadow_px;
          y = u->shadow_py;
        }
        return system_sheet_.sheet.draw_pose(dst, u->shadow.pose(), u->shadow.draw_flip(), x, y,
                                             u->shadow_fade.level);
      };
      sprites.push_back(std::move(d));
    }
    if (u->has_icon && u->icon_visible) {
      SpriteDraw d;
      d.depth = u->u.x + u->u.y;
      d.mode = 5;
      d.draw = [this, u](Surface8& dst) {
        int sx, sy;
        cell_pos(u->u.x, u->u.y, sx, sy);
        return system_sheet_.sheet.draw_pose(dst, u->icon.pose(), u->icon.draw_flip(), sx + u->icon.disp_x() - scroll_x_,
                                             sy + u->icon_y_offset + u->icon.disp_y() - scroll_y_);
      };
      sprites.push_back(std::move(d));
    }
  }
  if (battle_) battle_add_sprites(sprites);
  if (map_loaded_ && !magic_bg) {
    // FT2 FUN_004037b0: (EnablePermiation이고 필드 모드(DAT_004499bc == 1)) 또는 Shift면 가리는 조각을 체크무늬로.
    // 필드 모드 = 전투 중이고 이벤트가 돌지 않음 (전투 대화·결과 이벤트는 이벤트 모드)
    const bool field_mode = battle_ && vm_.state() != EventVM::State::Running;
    const bool checker = game_ == Game::FT2 && (peek_ || (settings_.enable_permeation && field_mode));
    draw_sprites_over_map(screen, field_.map(), field_.map_image(), scroll_x_, scroll_y_, std::move(sprites), checker);
  } else {
    if (magic_bg)  // FUN_0040df84: 배경 위에 깊이·종류 순으로
      std::stable_sort(sprites.begin(), sprites.end(), [](const SpriteDraw& a, const SpriteDraw& c) {
        return a.depth != c.depth ? a.depth < c.depth : a.mode < c.mode;
      });
    for (auto& d : sprites) d.draw(screen);
  }
  if (&screen != &screen_out) {
    screen_out.fill(0);
    screen_out.blit(screen, Rect{0, 0, screen.width(), screen.height()}, shake_x, shake_y);
  }
  if (battle_) battle_draw_ui(screen_out);
  if (stage_title_) draw_stage_title(screen_out);
  box_.draw(screen_out);
  if (event_ui_open()) draw_event_ui(screen_out);  // 이벤트가 연 대화상자 (상점, 특수 2F 저장)
  if (!event_banner_.empty()) draw_banner(screen_out, event_banner_);
}

}  // namespace ft
