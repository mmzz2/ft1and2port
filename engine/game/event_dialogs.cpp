// 전투 중 Win32 대화상자 (docs/UI_PLAN.md 3단계)
//
// DIALOG 143 데이타 선택 (저장·불러오기): 프로시저 FUN_00443e24, 저장 FUN_004446e7, 불러오기 FUN_00444885.
// 메뉴 40028 불러오기 / 40029 저장하기 (단계 0에서만)
// DIALOG 109 환경 설정: 프로시저 FUN_00411c75, 메뉴 40012
// DIALOG 144/145 유닛 상태 (적 왼쪽 클릭): FUN_00444a8a → 프로시저 FUN_00444af1, 능력치 FUN_0044097e
#include <cstdio>
#include <cstdlib>
#include <tuple>

#include "core/bmp.h"
#include "game/exetext.h"
#include "core/gamefs.h"
#include "game/event_scene.h"

namespace ft {

namespace {
constexpr int kSaveList = 1060;    // 0x424 목록 상자 (소유자 그리기, 항목 높이 0x14)
constexpr int kSaveStatic = 1062;  // 0x426 안내 글
// 확인 창 뒤에 할 일 (confirm_command)
constexpr int kConfirmOverwrite = 0x30000;  // + 슬롯: 덮어쓰기 → 저장
constexpr int kConfirmSaveRetry = 0x40000;  // + 슬롯: 저장 실패 → 다시
constexpr int kConfirmLoadRetry = 0x50000;  // + 슬롯: 읽기 실패 → 다시

// SYSTEMTIME → 비교 열쇠 (SystemTimeToFileTime 순서: 연, 월, 일, 시, 분, 초, ms)
auto time_key(const SaveTime& t) { return std::make_tuple(t[0], t[1], t[3], t[4], t[5], t[6], t[7]); }
}  // namespace

namespace {
// DIALOG 109 체크 상자 ID → 설정
struct SettingBox {
  int id;
  bool Settings::*flag;
};
const SettingBox kSettingBoxes[] = {
    {1009, &Settings::exchange_button},        // 0x3F1 왼쪽/오른쪽 클릭 변경
    {1010, &Settings::disable_zoom},           // 0x3F2 확대/축소 처리 않음
    {1011, &Settings::disable_palette_anime},  // 0x3F3 팔레트 애니메이션 않음
    {1012, &Settings::disable_effect_anime},   // 0x3F4 효과 애니메이션 않음
    {1013, &Settings::disable_battle_enemy},   // 0x3F5 전투 애니메이션 않음: 적군
    {1014, &Settings::disable_battle_friend},  // 0x3F6 전투 애니메이션 않음: 아군
    {1015, &Settings::enable_permeation},      // 0x3F7 장해물에 숨어도 보임 (FT2만. FT1 대화상자에는 없음)
};
}  // namespace

std::string EventScene::com_text(int which, int idx) {
  // *com.dat: 앞의 dword 표가 파일 처음부터의 오프셋 (0 = 없음), NUL로 끝나는 글
  static const char* const kFiles[3] = {"data/racecom.dat", "data/itemcom.dat", "data/magiccom.dat"};
  if (which < 0 || which > 2 || idx < 0) return {};
  Bytes& d = com_[static_cast<size_t>(which)];
  if (!com_ok_[static_cast<size_t>(which)]) {
    com_ok_[static_cast<size_t>(which)] = true;
    if (auto r = fs_.read(kFiles[which])) d = *r;
  }
  const size_t i = static_cast<size_t>(idx);
  if ((i + 1) * 4 > d.size()) return {};
  const uint32_t off = static_cast<uint32_t>(d[i * 4]) | (static_cast<uint32_t>(d[i * 4 + 1]) << 8) |
                       (static_cast<uint32_t>(d[i * 4 + 2]) << 16) | (static_cast<uint32_t>(d[i * 4 + 3]) << 24);
  if (off == 0 || off >= d.size()) return {};
  std::string out;
  for (size_t k = off; k < d.size() && d[k] != 0 && out.size() < 399; ++k) out += static_cast<char>(d[k]);
  return out;
}

bool EventScene::load_face_image(int id, char letter, int top_dst, IndexedImage& out) const {
  // FUN_00440686(번호, 글자, 위): bmp\face%02d%c.bmp, 10~73 → 0x90, 74~89 → 0xD0(위)/0xE0, 아래 16줄 뺌, key 0xFF
  char path[64];
  std::snprintf(path, sizeof path, "bmp/face%02d%c.bmp", id, letter);
  auto data = fs_.read(path);
  if (!data) return false;
  try {
    IndexedImage img = load_bmp(*data);
    relocate_palette(img, 0x90, 10, 0x40);
    relocate_palette(img, top_dst, 0x4A, 0x10);
    const int w = img.pixels.width(), h = std::max(0, img.pixels.height() - 16);
    out.palette = img.palette;
    out.pixels = Surface8(w, h, 0);
    out.pixels.blit(img.pixels, Rect{0, 0, w, h}, 0, 0);
    return true;
  } catch (const std::exception&) {
    return false;
  }
}

void EventScene::fill_unit_stats(w32::Dialog& d, const UnitRec& u) {
  // FUN_0044097e: 이름 0x3F0, 종족 0x3F2, HP 0x3F6, MP 0x3F7, 레벨 0x409, 경험치 0x408, 상태 0x40A,
  // 능력치 0x3F8~0x3FC "%3d(%c%2d)" (기본 + 장비·보정 합, 부호, 절댓값), 속성 3칸 (그림 1044/1046/1048, 값 1029~1031)
  static const ExeStr kStatus[9] = {
      XS(0x00453A1Cu, 0x00449E98u, 4), XS(0x00453A24u, 0x00449E90u, 4), XS(0x00453A2Cu, 0x00449E8Cu, 2), XS(0x00453A30u, 0x00449E88u, 2), XS(0x00453A34u, 0x00449E80u, 4),
      XS(0x00453A3Cu, 0x00449E78u, 4), XS(0x00453A44u, 0x00449E70u, 4), XS(0x00453A4Cu, 0x00449E68u, 4), XS(0x00453A54u, 0x00449E60u, 4)};  // 정상 기절 독 잠 석화 냉동 침묵 매료 마비
  const auto item = [&](int slot, Item::Col col) -> int {
    const int id = static_cast<uint16_t>(u[static_cast<size_t>(slot)]);
    return id < static_cast<int>(tables_.items.size()) ? tables_.items[static_cast<size_t>(id)][col] : 0;
  };
  const int race = static_cast<uint16_t>(u[uf::kRace]);
  StageUnit su;
  su.id = u[uf::kId];
  su.race = static_cast<int16_t>(race);
  d.set_text(1008, box_.unit_display_name(su));
  d.set_text(1010, race < static_cast<int>(tables_.races.size()) ? tables_.races[static_cast<size_t>(race)].name : "");
  char t[32];
  std::snprintf(t, sizeof t, "%3d/%3d", u[uf::kHp], u[uf::kMaxHp]);
  d.set_text(1014, t);
  std::snprintf(t, sizeof t, "%3d/%3d", u[uf::kMp], u[uf::kMaxMp]);
  d.set_text(1015, t);
  std::snprintf(t, sizeof t, "L%d", static_cast<uint16_t>(u[uf::kLevel]));
  d.set_text(1033, t);
  std::snprintf(t, sizeof t, "%5d", u[uf::kExp]);
  d.set_text(1032, t);
  const int st = u[uf::kStatus];
  // FT2 DAT_00449ea0: 9 불가시, 10 준민, 11 부유
  static const ExeStr kStatusFt2[3] = {XS(0x00000000u, 0x00449E58u, 6), XS(0x00000000u, 0x00449E50u, 4), XS(0x00000000u, 0x00449E48u, 4)};
  d.set_text(1034, st >= 0 && st < 9 ? kStatus[st].c() : (game_ == Game::FT2 && st >= 9 && st < 12 ? kStatusFt2[st - 9].c() : ""));
  // 능력치: 공격 = 무기·장신구 둘 (갑옷 제외), 방어 = 갑옷·장신구 둘 (무기 제외), 나머지 = 네 칸 모두
  struct Stat {
    int id, base, buff;
    Item::Col col;
    bool weapon, armor;
  };
  const Stat stats[5] = {{1016, uf::kAtk, uf::kBuffAtk, Item::kAtk, true, false},
                         {1017, uf::kDef, uf::kBuffDef, Item::kDef, false, true},
                         {1018, uf::kInt, uf::kBuffInt, Item::kInt, true, true},
                         {1019, uf::kRes, uf::kBuffRes, Item::kRes, true, true},
                         {1020, uf::kAgi, uf::kBuffAgi, Item::kAgi, true, true}};
  for (const Stat& k : stats) {
    int mod = item(uf::kEquip2, k.col) + item(uf::kEquip1, k.col) + u[static_cast<size_t>(k.buff)];
    if (k.weapon) mod += item(uf::kWeapon, k.col);
    if (k.armor) mod += item(uf::kArmor, k.col);
    std::snprintf(t, sizeof t, "%3d(%c%2d)", u[static_cast<size_t>(k.base)] + mod, mod < 0 ? '-' : '+', std::abs(mod));
    d.set_text(k.id, t);
  }
  static const int kIcon[3] = {1044, 1046, 1048}, kValue[3] = {1029, 1030, 1031};
  int n = 0;
  for (int c = 0; c < 3; ++c) {
    const Item::Col col = static_cast<Item::Col>(Item::kElemFire + c);
    int v = item(uf::kEquip2, col) + item(uf::kArmor, col) + item(uf::kEquip1, col) + item(uf::kWeapon, col) +
            u[static_cast<size_t>(uf::kBuffElem0 + c)];
    if (race < static_cast<int>(tables_.races.size()))
      v += tables_.races[static_cast<size_t>(race)][static_cast<Race::Col>(Race::kElemFire + c)];
    if (v == 0) continue;
    d.set_text(kIcon[n], std::to_string((v < 1 ? 1 : 0) + c * 2 + 1));  // 그림 번호 (SetDlgItemInt)
    d.set_text(kValue[n], std::to_string(std::abs(v)));
    ++n;
  }
  for (; n < 3; ++n) {
    d.set_text(kIcon[n], "0");
    d.set_text(kValue[n], "");
  }
}

void EventScene::draw_element_icon(Surface8& dst, const w32::Dialog::Control& c) const {
  // FUN_00441257: 16×16을 면색으로 지우고, 번호가 있으면 WALL.BMP ((n − 1)·16, 0xD0)을 color key로
  w32::fill(dst, Rect{c.r.x, c.r.y, 16, 16}, w32::kFace);
  const int n = std::atoi(c.text.c_str());
  if (n > 0 && wall_ok_) dst.blit(wall_.pixels, Rect{(n - 1) * 16, 0xD0, 16, 16}, c.r.x, c.r.y, 5);
}

void EventScene::battle_open_unit_info(int slot) {
  Battle& b = *battle_;
  const UnitRec& u = state_.units[static_cast<size_t>(slot)];
  // 일반 유닛(번호 10)이나 특수(29 초과)는 144 (작은 스프라이트), 이름 있는 유닛은 145 (얼굴 그림)
  const int id = u[uf::kId];
  const bool generic = id == 10 || id > 0x1D;
  const w32::DialogTemplate* t = w32::find_dialog_template(generic ? 144 : 145);
  if (!t) return;
  b.dialog.open(*t);
  b.info_slot = slot;
  fill_unit_stats(b.dialog, u);
  StageUnit su;
  su.id = u[uf::kId];
  su.race = u[uf::kRace];
  b.dialog.set_title(box_.unit_display_name(su) + XS(0x0045575Au, 0x0044A816u, 7, 11).c());  // "%s의 상태" (FT2 0x41e990 "%s의 등록정보")
  b.dialog.set_text(1068, com_text(0, static_cast<uint16_t>(u[uf::kRace]) + 1));     // FUN_004407b4(0x42C, racecom, 종족 + 1)
  b.info_unit.reset();
  b.info_face_ok = false;
  if (generic) {
    // 0x427 그리기: 레코드 사본의 방향을 0으로 하고 필드 모드 스프라이트를 만든다
    UnitRec copy = u;
    copy[uf::kDir] = 0;
    b.info_unit = std::make_unique<Unit>();
    set_record(*b.info_unit, copy);
    rebuild_sprite(*b.info_unit, false);
  } else {
    // 0x3F3 그리기: FUN_00440686(번호, 종족 == 0x43, 1): face%02d%c ('a' + 종족이 0x43인지), 10~73 → 0x90, 74~89 → 0xD0
    b.info_face_ok = load_face_image(id, u[uf::kRace] == 0x43 ? 'b' : 'a', 0xD0, b.info_face);
  }
}

void EventScene::load_ui_bitmaps() {
  if (!what_ok_) {  // 확인 창 그림 bmp\what.bmp (FUN_00408443: 팔레트 그대로, 왼쪽 위 화소가 투명)
    if (auto data = fs_.read("bmp/what.bmp")) {
      try {
        what_icon_ = load_bmp(*data);
        // FT2 확인 창(LAB_00430080 WM_INITDIALOG)은 그림 색 10~0x49를 0x90~0xCF(공통 64색)로 옮겨 그린다
        // (FUN_0042fec0(그림, 0x90, 10, 0x40)). 옮기지 않으면 화면 팔레트의 다른 색으로 나와 루루가 깨져 보였다
        if (game_ == Game::FT2) relocate_palette(what_icon_, 0x90, 10, 0x40);
        what_ok_ = true;
      } catch (const std::exception&) {
      }
    }
  }
  if (!wall_ok_) {  // FUN_00440124: bmp\WALL.BMP (FUN_00440306 재배치, color key 5)
    if (auto data = fs_.read("bmp/WALL.BMP")) {
      try {
        wall_ = load_bmp(*data);
        relocate_palette(wall_, 0xD0, 0x5A, 0x10);
        relocate_palette(wall_, 0x90, 10, 0x40);
        relocate_palette(wall_, 0x10, 0x4A, 0x10);
        wall_ok_ = true;
      } catch (const std::exception&) {
      }
    }
  }
}

bool EventScene::title_begin(uint32_t now) {
  // FUN_0043512e: bmp\title.bmp (0x7A~0x99 → 0xD0, 10~0x79 → 0x20, 목표 팔레트에 넣고 바로 화면 팔레트로)를 뒷면에 그리고
  // 주 루프 모드 1에서 이벤트 번호가 0이면 FUN_00444885(−1): 불러오기 대화상자 (처음부터·슬롯·취소)
  battle_.reset();
  town_leave();
  picture_ = false;
  picture_visual2_ = false;
  title_ui_ = UiLayer{};
  load_ui_bitmaps();
  auto data = fs_.read("bmp/title.bmp");
  if (!data) return false;
  try {
    title_img_ = load_bmp(*data);
  } catch (const std::exception&) {
    return false;
  }
  relocate_palette(title_img_, 0xD0, 0x7A, 0x20);
  relocate_palette(title_img_, 0x20, 10, 0x70);
  for (int i = 0xD0; i < 0xF0; ++i) fader_.target[static_cast<size_t>(i)] = title_img_.palette[static_cast<size_t>(i)];
  for (int i = 0x20; i < 0x90; ++i) fader_.target[static_cast<size_t>(i)] = title_img_.palette[static_cast<size_t>(i)];
  fader_.fade(nullptr, 0xD0, 0x20, 0, now);
  fader_.fade(nullptr, 0x20, 0x70, 0, now);
  // 앞서 FUN_00440124(1)이 읽은 system.apd 색(0x10~0x1F 글자, 0x90~0xCF 공통)도 화면에 (목록 줄의 WALL.BMP·글자).
  // 엔진 보정: 원본은 시작할 때 한 번만 읽는다. 엔진은 게임 끝(특수 2F·37) 뒤에도 제목 화면으로 돌아오므로,
  // 엔딩 비주얼·검은 페이드가 바꾼 목표 팔레트에 system.apd 색을 다시 넣는다 (안 하면 목록 줄이 검은 점투성이)
  {
    const Palette& sp = box_.system_palette();
    for (int i = 0x90; i < 0xD0; ++i) fader_.target[static_cast<size_t>(i)] = sp[static_cast<size_t>(i)];
    for (int i = 0x10; i < 0x20; ++i) fader_.target[static_cast<size_t>(i)] = sp[static_cast<size_t>(i)];
  }
  fader_.fade(nullptr, 0x10, 0x10, 0, now);
  fader_.fade(nullptr, 0x90, 0x40, 0, now);
  state_.event_no = 0;
  title_ = true;
  quit_ = false;
  battle_open_save_dialog(false);
  return true;
}

void EventScene::title_mouse(int x, int y, bool double_click) {
  if (!ui_modal_active()) return;
  UiLayer& L = *ui_layer();
  L.mouse_x = x;
  L.mouse_y = y;
  if (L.confirm.active()) {
    const int id = L.confirm.click(ui_, x, y);
    if (id != 0) battle_dialog_button(id);
    return;
  }
  if (L.menus.active()) {  // FT2 상점의 유니트 일람 장비 메뉴
    const int cmd = L.menus.click(x, y);
    if (cmd > 0) {
      L.menus.close();
      const int kind = L.menu_kind;
      L.menu_kind = 0;
      if (kind == 4) unit_list_menu_command(cmd);
    } else if (cmd < 0) {
      L.menu_kind = 0;
    }
    return;
  }
  if (L.dialog.active()) battle_dialog_event(L.top().click(x, y, double_click));
}

void EventScene::battle_open_save_dialog(bool save) {
  if (UiLayer* L = ui_layer()) battle_open_save_dialog_on(*L, save);
}

void EventScene::battle_open_save_dialog_on(UiLayer& b, bool save) {
  const w32::DialogTemplate* t = w32::find_dialog_template(143);
  if (!t) return;
  // 목록 줄 바탕 WALL.BMP. 제목 화면을 거치지 않고(--new·--load) 마을에서 처음 열면 아직 읽지 않아
  // 바탕이 검고 글자가 어둡게 나왔다 (전에는 제목 화면·전투·상점·유니트 일람에서만 읽었다)
  load_ui_bitmaps();
  b.dialog.open(*t);
  b.save_mode = save;
  // WM_INITDIALOG (FUN_00443e24 0x110): 저장이면 '처음부터'(3)를 숨긴다
  if (save) b.dialog.item(new_game_button())->visible = false;
  // 슬롯: 저장 30개 (0~29, 30·31은 자동 저장), 불러오기 32개
  const int n = save ? 30 : 32;
  b.save_used.assign(static_cast<size_t>(n), 0);
  b.save_info.assign(static_cast<size_t>(n), SaveSummary{});
  // 처음 고를 슬롯: 불러오기 = 가장 새 파일, 저장 = 가장 오래된 파일 (빈 슬롯을 만나면 그 첫 빈 슬롯)
  bool have = false, empty_pick = false;
  SaveTime best{};
  int pick = 0;
  for (int i = 0; i < n; ++i) {
    const Bytes data = read_slot ? read_slot(i) : Bytes{};
    bool used = false;
    if (!data.empty()) {
      try {
        b.save_info[static_cast<size_t>(i)] = summarize_save(data, game_);
        used = true;
      } catch (const std::exception&) {
      }
    }
    b.save_used[static_cast<size_t>(i)] = used ? 1 : 0;
    if (used) {
      const SaveTime& tm = b.save_info[static_cast<size_t>(i)].time;
      const bool newer = !have || (save ? time_key(tm) < time_key(best) : time_key(tm) > time_key(best));
      if (newer && !empty_pick) {
        best = tm;
        have = true;
        pick = i;
      }
    } else if (save && !empty_pick) {
      // 원본: 저장 모드에서 지금 최솟값이 0이 아니고 파일이 없으면 최솟값을 0으로 하고 이 슬롯
      empty_pick = true;
      pick = i;
    }
  }
  b.dialog.list_reset(kSaveList, n);
  b.dialog.item(kSaveList)->item_h = 0x14;  // WM_MEASUREITEM
  b.dialog.list_select(kSaveList, pick);
  b.dialog.item(kSaveStatic)->text = save ? XS(0x0045563Cu, 0x0044A784u, 26, 31)   // 저장할 장소를 지정하십시오
                                          : XS(0x00455658u, 0x0044A764u, 28, 31);  // 불러올 데이터를 지정하십시오
  // 불러오기에서 고른 슬롯이 비었으면 기본 단추를 취소(2)에서 처음부터(3)로 (BM_SETSTYLE)
  if (!save && !b.save_used[static_cast<size_t>(pick)]) b.dialog.set_default(3);
  // 확인(1)은 고른 항목을 그릴 때 저장이거나 데이터가 있으면 켠다 (WM_DRAWITEM)
  b.dialog.item(1)->enabled = save || b.save_used[static_cast<size_t>(pick)];
}

void EventScene::battle_dialog_event(w32::Dialog::Event ev) {
  UiLayer* L = ui_layer();
  if (!L || ev.code < 0) return;
  if (L == &event_ui_ && L->dialog.template_id() == 162) {  // FT2 특수 09 경험치 배분
    exp_event(ev);
    return;
  }
  if (L == &event_ui_ && L->dialog.template_id() != 143 && L->dialog.template_id() != 107) {
    // 이벤트가 연 상점 (143은 특수 2F의 저장, 107은 FT2 상점에서 연 유니트 일람)
    shop_event(ev);
    return;
  }
  UiLayer& b = *L;
  if (b.sub.active()) {
    sell_dialog_event(ev);
    return;
  }
  if (b.dialog.template_id() == 107) {
    unit_list_event(ev);
    return;
  }
  if (b.dialog.template_id() == 124) {
    clear_bonus_event(ev);
    return;
  }
  if (b.dialog.template_id() == 160) {
    bgm_select_event(ev);
    return;
  }
  if (b.dialog.template_id() == 109) {
    if (ev.id == 1) {  // 확인: 값을 저장하고 닫음 (원본은 레지스트리 Field\*, 음원이 바뀌면 BGM 다시 시작)
      const bool zoom = settings_.disable_zoom;  // 창 모드의 회색 체크는 저장값을 바꾸지 않게
      for (const SettingBox& k : kSettingBoxes)
        if (const auto* c = b.dialog.item(k.id)) settings_.*k.flag = c->checked;
      settings_.disable_zoom = zoom;
      settings_.music_device = b.dialog.item(1091)->checked ? 2 : 0;
      if (on_settings) on_settings(settings_);
      b.dialog.close();
    } else if (ev.id == 2) {
      b.dialog.close();
    }
    return;
  }
  if (b.dialog.template_id() == 144 || b.dialog.template_id() == 145) {
    if (ev.id == 1064) {  // 닫다(&C) (원본은 열 때 마우스를 이 단추로 옮기고 닫으면 되돌린다)
      b.dialog.close();
      if (battle_) battle_->info_unit.reset();
    }
    return;
  }
  if (b.dialog.template_id() != 143) return;
  const w32::Dialog::Control* list = b.dialog.item(kSaveList);
  const int sel = list ? list->sel : -1;
  const bool used = sel >= 0 && sel < static_cast<int>(b.save_used.size()) && b.save_used[static_cast<size_t>(sel)];
  if (ev.id == kSaveList) {
    if (sel >= 0) b.dialog.item(1)->enabled = b.save_mode || used;
    // LBN_DBLCLK: 확인이 켜져 있으면 확인
    if (ev.code == w32::Dialog::kDblClk && b.dialog.item(1)->enabled) battle_dialog_event({1, w32::Dialog::kClicked});
    return;
  }
  if (ev.id == 1) {  // 선택(&D)
    if (sel < 0 || !b.dialog.item(1)->enabled) return;
    if (b.save_mode && used) {  // "그곳에는 이미 데이터가 있습니다\n덮어써도 됩니까？" (아니오가 기본)
      b.confirm.open(
          XS(0x004556B8u, 0x0044A6D0u, 49, 44).c(),
          what_ok_ ? &what_icon_ : nullptr);
      b.confirm_command = kConfirmOverwrite + sel;
      return;
    }
    b.dialog.close();
    if (b.save_mode) battle_save_end(sel);
    else pending_load_ = sel;
    return;
  }
  if (ev.id == 2) {  // 취소(&C): EndDialog(−1). 제목 화면이면 게임 끝 (FUN_00417dd7: DestroyWindow)
    b.dialog.close();
    if (title_) quit_ = true;
    return;
  }
  if (ev.id == new_game_button()) {  // 처음부터(&I): EndDialog(−2) → 새 게임
    b.dialog.close();
    pending_load_ = -2;
  }
}

void EventScene::battle_save_end(int slot) {
  // FUN_004446e7(slot): 상태를 모아 save\save%02d.dat에 쓴다. 실패하면 "다시 할까요"
  UiLayer& b = battle_ ? static_cast<UiLayer&>(*battle_) : town_.active ? town_ui_ : event_ui_;  // 마을·이벤트(특수 2F)의 저장
  if (battle_) battle_sync();
  const bool ok = on_save ? on_save(slot, capture_state()) : false;
  if (!ok) {  // "데이터의 보존에 실패했습니다\n재 시행 합니까？"
    b.confirm.open(
        XS(0x004556ECu, 0x0044A7A4u, 45, 44).c(),
        what_ok_ ? &what_icon_ : nullptr);
    b.confirm_command = kConfirmSaveRetry + slot;
    return;
  }
  if (!battle_) {
    if (town_.active) town_saved(now_);  // 마을 0x9C5D: find 소리 + 4초 "저장했습니다"
    return;  // 특수 2F의 FUN_004446e7(−1)은 소리·글 상자 없이 끝
  }
  // 메뉴 40029: 성공하면 find 소리와 4초 글 상자 "저장했습니다" (FUN_00408c41(4, DAT_00452df8))
  if (sound_) sound_->sound("find");
  battle_banner(XS(0x00452DF8u, 0x004495ACu, 12).c(), 4);
}

void EventScene::process_pending_load() {
  // FUN_00444885: −2 = 새 게임, 아니면 슬롯을 읽어 Restart (읽기 실패면 "다시 할까요")
  const int slot = pending_load_;
  pending_load_ = -1;
  if (slot == -2) {
    new_game();
    return;
  }
  const Bytes data = read_slot ? read_slot(slot) : Bytes{};
  bool ok = false;
  GameState s;
  if (!data.empty()) {
    try {
      s = read_save(data, game_);
      ok = true;
    } catch (const std::exception&) {
    }
  }
  if (ok) {
    load_game(s);
    return;
  }
  if (UiLayer* L = ui_layer()) {  // "데이터 읽기에 실패했습니다\n재 시행 합니까？"
    L->confirm.open(
        XS(0x00455724u, 0x0044A7DCu, 43, 44).c(),
        what_ok_ ? &what_icon_ : nullptr);
    L->confirm_command = kConfirmLoadRetry + slot;
  }
}


void EventScene::battle_open_settings() {
  const w32::DialogTemplate* t = w32::find_dialog_template(109);
  UiLayer* L = ui_layer();
  if (!t || !L) return;
  w32::Dialog& d = L->dialog;
  d.open(*t);
  // WM_INITDIALOG: 지금 값으로 체크. 확대/축소는 창 모드(DAT_00473d90 = 0)라 늘 체크하고 회색
  for (const SettingBox& k : kSettingBoxes)
    if (auto* c = d.item(k.id)) c->checked = settings_.*k.flag;
  d.item(1010)->checked = true;
  d.item(1010)->enabled = false;
  // CheckRadioButton(0x442, 0x443, 0x443 − (장치 == 0)): MIDI / CD-DA
  d.item(1090)->checked = settings_.music_device == 0;
  d.item(1091)->checked = settings_.music_device != 0;
}

bool EventScene::battle_swap_buttons() const {
  // 창 프로시저: ExchangeButton이고 단계 0이면 WM_LBUTTON* ↔ WM_RBUTTON* (메뉴·대화상자는 자기 메시지 루프)
  return battle_ && settings_.exchange_button && battle_->stage == 0 && !battle_->menus.active() &&
         !battle_->modal();
}

bool EventScene::battle_dialog_active() const {
  if (battle_) return battle_->modal();
  return title_ && (title_ui_.confirm.active() || title_ui_.dialog.active());
}

int EventScene::battle_dialog_focus() const {
  const UiLayer* L = ui_layer();
  return L && L->dialog.active() ? L->top().focus_id() : 0;
}

int EventScene::battle_dialog_id() const {
  const UiLayer* L = ui_layer();
  return L && L->dialog.active() ? L->top().template_id() : 0;
}

bool EventScene::battle_dialog_button(int id) {
  UiLayer* L = ui_layer();
  if (!L) return false;
  UiLayer& b = *L;
  if (b.confirm.active()) {
    b.confirm.close();
    const int cmd = b.confirm_command;
    b.confirm_command = 0;
    if (cmd == kConfirmYesNo) {  // FT2 특수 08: 같음 = (IDNO가 아님)
      if (yesno_pending_) vm_.set_eq(id != 7);
      yesno_pending_ = false;
      return true;
    }
    if (id != 6) return true;
    if (cmd == 0x60000) {  // 상점을 나갑니까? 예 → EndDialog (이벤트가 이어진다)
      b.dialog.close();
      return true;
    }
    if (cmd >= kConfirmLoadRetry) {
      pending_load_ = cmd - kConfirmLoadRetry;
    } else if (cmd >= kConfirmSaveRetry) {
      battle_save_end(cmd - kConfirmSaveRetry);
    } else if (cmd >= kConfirmOverwrite) {
      b.dialog.close();
      battle_save_end(cmd - kConfirmOverwrite);
    } else if (cmd != 0 && battle_) {
      battle_command(cmd);
    }
    return true;
  }
  if (b.dialog.active()) {
    const w32::Dialog::Event ev = b.top().press(id);
    if (ev.code < 0) return false;
    battle_dialog_event(ev);
    return true;
  }
  return false;
}

void EventScene::battle_dialog_cancel() {
  // Esc / 게임패드 B: 확인 창이면 아니오, 대화상자면 취소 단추 (IDCANCEL 2 / 정보 창 1064 / 유니트 일람 1005,
  // 상점 150은 2가 사다라 그만두다 1078)
  UiLayer* L = ui_layer();
  if (!L) return;
  if (L->confirm.active()) {
    battle_dialog_button(7);
    return;
  }
  if (!L->dialog.active()) return;
  const w32::Dialog& d = L->top();
  const int ids[] = {d.template_id() == 150 ? 1078 : 2, 1064, 1005};
  for (int id : ids) {
    const w32::Dialog::Control* c = d.item(id);
    if (c && c->visible && c->enabled && c->kind == w32::Dialog::Kind::Push) {
      battle_dialog_button(id);
      return;
    }
  }
}

int EventScene::battle_dialog_default() const {
  const UiLayer* L = ui_layer();
  if (!L) return 0;
  if (L->confirm.active()) return L->confirm.default_button();
  if (L->dialog.active()) return L->top().default_button();
  return 0;
}

bool EventScene::battle_dialog_list(int index, bool dbl, int list_id) {
  UiLayer* L = ui_layer();
  if (!L || !L->dialog.active() || L->confirm.active()) return false;
  w32::Dialog& d = L->top();
  for (const auto& c : d.controls()) {
    if (c.kind != w32::Dialog::Kind::ListBox || !d.shown_control(c)) continue;
    if (list_id != 0 && c.id != list_id) continue;
    if (index < 0 || index >= c.count) return false;
    const int id = c.id;
    d.list_select(id, index);
    battle_dialog_event({id, w32::Dialog::kSelChange});
    if (dbl) battle_dialog_event({id, w32::Dialog::kDblClk});
    return true;
  }
  return false;
}

bool EventScene::battle_dialog_tab(int index) {
  UiLayer* L = ui_layer();
  if (!L || !L->dialog.active() || L->confirm.active()) return false;
  w32::Dialog& d = L->top();
  for (const auto& c : d.controls()) {
    if (c.kind != w32::Dialog::Kind::Tab) continue;
    if (index < 0 || index >= static_cast<int>(c.tabs.size())) return false;
    const_cast<w32::Dialog::Control&>(c).tab = index;
    battle_dialog_event({c.id, w32::Dialog::kSelChange});
    return true;
  }
  return false;
}

void EventScene::battle_wheel(int x, int y, int delta) {
  UiLayer* L = ui_layer();
  if (L && L->dialog.active() && !L->confirm.active()) L->top().wheel(x, y, delta);
}

bool EventScene::battle_dialog_spin(int delta) {
  UiLayer* L = ui_layer();
  if (!L || !L->dialog.active() || L->confirm.active()) return false;
  w32::Dialog& d = L->top();
  for (const auto& c : d.controls()) {
    if (!c.spin || !d.shown_control(c)) continue;
    battle_dialog_event(d.spin(c.id, delta));
    return true;
  }
  return false;
}

void EventScene::battle_draw_dialog(Surface8& screen) {
  UiLayer& b = *ui_layer();
  if (!b.dialog.active()) return;
  draw_main_dialog(screen);
  if (b.sub.active()) b.sub.draw(screen, ui_);  // 위 대화상자 (153)
}

std::pair<std::string, std::string> EventScene::save_row_text(int index) const {
  // DIALOG 143 목록 한 줄: (8, 0xF1)의 글과 (400, 0xF1)의 날짜 (비었으면 날짜 없음)
  const UiLayer& b = *ui_layer();
  char text[160];
  const size_t i = static_cast<size_t>(index);
  const bool ft2 = game_ == Game::FT2;
  if (i >= b.save_used.size() || !b.save_used[i]) {
    // 미등록 (FT2 DAT_0044a74c는 빈칸이 더 길다)
    std::snprintf(text, sizeof text, ft2 ? XS(0x00000000u, 0x0044A74Cu, 21) : XS(0x00455678u, 0x00000000u, 18),
                  index + 1);
    return {text, ""};
  }
  const SaveSummary& si = b.save_info[i];
  if (!ft2) {
    std::snprintf(text, sizeof text, "%2d: Stage%2d:Turn%-3d  %s", index + 1, si.event_no, si.turn,
                  ft1_stage_name(si.event_no));
  } else if (si.turn >= 1) {  // FT2 0x41df2b: "%2d: %2d일째  Turn%-3d %s" (턴 + 1, 최대 999), 에피소드.
    // si.turn은 summarize_save가 이미 턴 + 1 (전에는 여기서 또 더해 1턴 저장이 Turn2, 3차 플레이 테스트 11번)
    std::snprintf(text, sizeof text, XS(0x00000000u, 0x0044A730u, 25), index + 1, si.event_no, si.turn,
                  si.episode.c_str());
  } else {  // 마을(턴 < 0): "%2d: %2d일째  어트랙터  %s"
    std::snprintf(text, sizeof text, XS(0x00000000u, 0x0044A714u, 26), index + 1,
                  si.event_no, si.episode.c_str());
  }
  std::string left = text;
  std::snprintf(text, sizeof text, ft2 ? "%2d/%2d %2d:%02d" : "%2d/%2d %2d:%2d", si.time[1], si.time[3], si.time[4],
                si.time[5]);
  return {left, text};
}

void EventScene::draw_main_dialog(Surface8& screen) {
  UiLayer& b = *ui_layer();
  if (b.dialog.template_id() == 143) {
    // WM_DRAWITEM: WALL.BMP의 (0, (n % 4)·0x14 [+0x50 고른 항목]) 320×20을 뒷면 (0, 0xF0)·(0x140, 0xF0)에 깔고
    // 글자 크기 16, 색 0x10, 스타일 0으로 (8, 0xF1)에 "%2d: Stage%2d:Turn%-3d  %s", (400, 0xF1)에 "%2d/%2d %2d:%2d"
    // (비었으면 "%2d:        미등록") → 항목 칸으로 복사
    TextRenderer& tr = box_.text_renderer();
    Surface8 row(640, 0x14, 0);
    const auto owner = [&](Surface8& dst, const w32::Dialog::Control& c, int index, Rect r, bool selected) {
      if (c.id != kSaveList || index < 0) return;
      row.fill(0);
      if (wall_ok_) {
        const Rect src{0, (index & 3) * 0x14 + (selected ? 0x50 : 0), 0x140, 0x14};
        row.blit(wall_.pixels, src, 0, 0);
        row.blit(wall_.pixels, src, 0x140, 0);
      }
      const int size = tr.size(), color = tr.color(), style = tr.style();
      tr.set(0x10, 0x10, 0);
      const auto [left, right] = save_row_text(index);
      tr.draw(row, 8, 1, left.c_str());
      if (!right.empty()) tr.draw(row, 400, 1, right.c_str());
      tr.set(size, color, style);
      dst.blit(row, Rect{0, 0, std::min(r.w, 640), 0x14}, r.x, r.y);
    };
    b.dialog.draw(screen, ui_, owner);
    return;
  }
  if (b.dialog.template_id() == 107) {
    unit_list_draw(screen);
    return;
  }
  if (battle_ && (b.dialog.template_id() == 144 || b.dialog.template_id() == 145)) {
    Battle& bb = *battle_;
    const auto owner = [&](Surface8& dst, const w32::Dialog::Control& c, int index, Rect r, bool) {
      if (index >= 0) return;
      if (c.id == 1044 || c.id == 1046 || c.id == 1048) {
        draw_element_icon(dst, c);
        return;
      }
      Surface8 box(r.w, r.h, w32::kFace);
      if (c.id == 1063 && bb.info_unit && drawable(*bb.info_unit)) {
        // FUN_0040edee(가운데, 아래 − 0x10): 지금 포즈
        const Unit& u = *bb.info_unit;
        u.sheet->sheet.draw_pose(box, u.player.pose(), u.player.draw_flip(), r.w / 2 + u.player.disp_x(),
                                 r.h - 0x10 + u.player.disp_y());
      }
      if (c.id == 1011) {  // WALL.BMP (0, 0, 폭, 0x50)을 0, 0x50, 0xA0에 깔고 얼굴 (key 0xFF)
        if (wall_ok_)
          for (int y = 0; y < 0xF0; y += 0x50) box.blit(wall_.pixels, Rect{0, 0, std::min(r.w, 320), 0x50}, 0, y);
        if (bb.info_face_ok)
          box.blit(bb.info_face.pixels, Rect{0, 0, bb.info_face.pixels.width(), bb.info_face.pixels.height()}, 0, 0, 0xFF);
      }
      dst.blit(box, Rect{0, 0, r.w, r.h}, r.x, r.y);
    };
    b.dialog.draw(screen, ui_, owner);
    return;
  }
  b.dialog.draw(screen, ui_);
}

}  // namespace ft

namespace ft {

void EventScene::battle_open_satellite() {
  // FUN_0040962c: (0, 0, 640, 480)을 FUN_004092f5로 맵 비율에 맞춘다: 폭 = min(480 × 맵폭 / 맵높이, 640), 100 이상,
  // 높이 = 폭 × 맵높이 / 맵폭. 화면 가운데. 게임 모드 6
  Battle& b = *battle_;
  const MapImage& img = field_.map_image();
  const int mw = img.pixels.width(), mh = img.pixels.height();
  if (mw <= 0 || mh <= 0) return;
  int cx = std::min(480 * mw / mh, 640);
  cx = std::max(cx, 100);
  cx = std::min(cx, 640);
  const int cy = cx * mh / mw;
  b.satellite_rect = Rect{(640 - cx) / 2, (480 - cy) / 2, cx, cy};
  b.satellite = true;
}

void EventScene::battle_draw_satellite(Surface8& screen) {
  // FUN_0040f420: 뒷면을 0으로 지우고, 배경이 있는 맵은 배경의 (0, 0, 폭, 높이)를 가운데에, 맵 이미지를 축소해
  // color key로 (DDBLT_KEYSRC), 유닛마다 검정 십자 테두리 + 4×4 점 (아군 0x18, 적 0x14, AI 7은 0x1A, 상태 10 제외)
  Battle& b = *battle_;
  const Rect r = b.satellite_rect;
  const MapImage& img = field_.map_image();
  const int mw = img.pixels.width(), mh = img.pixels.height();
  screen.fill(0);
  // FT2 FUN_00401070: 맵을 640×480 조각마다 축소해 그리는데, 배경이 있으면 (맵 0x1A·0x34·0x36·0x45는 따로 그림)
  // 조각마다 배경 BMP의 같은 맵 좌표 영역(0, 0 기준)을 먼저 축소해 깔고 (키 없음) 그 위에 맵 조각을 color key로.
  // FT1처럼 배경을 축소 없이 왼쪽 위에만 두면 창고(스테이지 2)처럼 배경이 바닥·벽인 맵이 깨져 보였다 (2차 16번)
  const bool ft2 = game_ == Game::FT2;
  const bool ft2_special = map_no_ == 0x1A || map_no_ == 0x34 || map_no_ == 0x36 || map_no_ == 0x45;
  const bool scaled_bg = ft2 && !ft2_special && img.has_background;
  const Surface8& bg = img.background.pixels;
  if (ft2 && map_no_ == 0x1A && field_.draws_background() && bg.width() > 0) {
    // FT2 맵 0x1A (FUN_00401070): 배경(호수에 비친 하늘)을 축소 없이 화면 왼쪽(x 0), 지도 아래 끝에 맞춰 (돌린 상태 그대로)
    const int s = field_.background_shift() % bg.width(), by = r.y + r.h - bg.height();
    screen.blit(bg, Rect{s, 0, bg.width() - s, bg.height()}, 0, by);
    if (s > 0) screen.blit(bg, Rect{0, 0, s, bg.height()}, bg.width() - s, by);
  } else if (field_.draws_background() && !scaled_bg) {
    screen.blit(bg, Rect{0, 0, std::min(r.w, bg.width()), std::min(r.h, bg.height())}, r.x, r.y);
  }
  for (int y = 0; y < r.h; ++y) {
    const int sy = y * mh / r.h;
    const uint8_t* src = img.pixels.row(sy);
    const uint8_t* bsrc = scaled_bg && sy < bg.height() ? bg.row(sy) : nullptr;
    uint8_t* dst = screen.row(r.y + y);
    for (int x = 0; x < r.w; ++x) {
      const int sx = x * mw / r.w;
      if (bsrc && sx < bg.width()) dst[r.x + x] = bsrc[sx];
      const uint8_t c = src[sx];
      if (c != 0) dst[r.x + x] = c;
    }
  }
  for (size_t i = 0; i < state_.units.size(); ++i) {
    const UnitRec& u = state_.units[i];
    if (u[uf::kId] == 0) continue;
    if (ft2) {  // FT2: AI 7은 id 8만, 상태 9(불가시)는 점을 그리지 않는다
      if (u[uf::kAi] == 7 && u[uf::kId] != 8) continue;
      if (u[uf::kStatus] == 9) continue;
    } else if (u[uf::kStatus] == 10) {
      continue;
    }
    int px, py;
    cell_pos(unit_x(u), unit_y(u), px, py);
    px = r.w * px / mw + r.x;
    py = r.h * py / mh + r.y;
    screen.fill_rect(Rect{px - 1, py, 6, 4}, 0);
    screen.fill_rect(Rect{px, py - 1, 4, 6}, 0);
    const uint8_t c = u[uf::kAi] == 7 ? 0x1A : (i < 10 ? 0x18 : 0x14);
    screen.fill_rect(Rect{px, py, 4, 4}, c);
  }
  if (b.sat_pad) {  // 게임패드 십자선 (엔진 추가)
    screen.fill_rect(Rect{b.sat_x - 6, b.sat_y, 13, 1}, w32::kWhite);
    screen.fill_rect(Rect{b.sat_x, b.sat_y - 6, 1, 13}, w32::kWhite);
  }
}

}  // namespace ft
