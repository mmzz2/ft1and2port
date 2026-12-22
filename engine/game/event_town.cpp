// FT2 마을 화면 (게임 모드 9). 원본 FUN_00442370 / FUN_004423e0 / FUN_004426f0 / FUN_00442c90 / FUN_00442db0.
// docs/re/FT2_FLOW.md "마을 화면"
#include "game/event_scene.h"
#include "game/exetext.h"

#include <algorithm>
#include <cstdio>

namespace ft {

namespace {

struct TownItem {
  int l, t, r, b;       // 누르는 사각형 (0x44c738)
  int nl, nt, nr, nb;   // 이름 그림 사각형 (Town?4의 같은 자리)
  const char* label;
  ExeStr name;          // 이동 메뉴 글 (CP949, exe에서 읽음)
};

// 0x44c738: 항목당 40바이트, 15개. 원본 반복문(FUN_004426f0 WM_MOUSEMOVE, 팝업 FUN_00442c90)은 다음 항목의 필드가
// 0일 때 멈춘다 (16번째 항목이 모두 0). 13 farm·14 backdoor는 EVENT04 등에서 특수 04로 켠다
const TownItem kItems[] = {
    {572, 0, 639, 70, 532, 40, 606, 74, "outfield", XS(0x00000000u, 0x0044C668u, 11)},
    {434, 186, 480, 212, 468, 168, 514, 204, "inn", XS(0x00000000u, 0x0044C65Cu, 4)},
    {284, 208, 310, 238, 296, 178, 354, 214, "guild", XS(0x00000000u, 0x0044C64Cu, 4)},
    {148, 240, 170, 260, 156, 218, 218, 254, "weapon", XS(0x00000000u, 0x0044C638u, 8)},
    {284, 434, 308, 462, 298, 410, 358, 444, "store", XS(0x00000000u, 0x0044C624u, 8)},
    {402, 90, 420, 112, 410, 66, 456, 102, "church", XS(0x00000000u, 0x0044C614u, 4)},
    {446, 0, 534, 68, 488, 0, 532, 34, "cemetery", XS(0x0045495Fu, 0x0044C600u, 4)},
    {512, 350, 578, 378, 542, 328, 582, 362, "harbor", XS(0x00000000u, 0x0044C5F0u, 4)},
    {22, 322, 122, 366, 66, 304, 212, 340, "cafe",
     XS(0x00000000u, 0x0044C5D4u, 19)},
    {120, 26, 232, 96, 168, 24, 262, 58, "macdogal", XS(0x00000000u, 0x0044C5BCu, 11)},
    {16, 252, 34, 270, 26, 226, 86, 260, "smith", XS(0x00000000u, 0x0044C5ACu, 6)},
    {398, 288, 440, 324, 420, 280, 466, 314, "depot", XS(0x00000000u, 0x0044C59Cu, 4)},
    {558, 288, 578, 310, 570, 262, 616, 296, "lighthouse", "lighthouse"},                           // (원본 이름 글이 깨져 있음)
    {364, 138, 452, 192, 406, 130, 448, 164, "farm", XS(0x00000000u, 0x0044C57Cu, 2)},
    {228, 190, 260, 222, 248, 166, 294, 202, "backdoor", XS(0x00000000u, 0x0044C568u, 4)},
};
constexpr int kItemCount = static_cast<int>(sizeof(kItems) / sizeof(kItems[0]));

constexpr int kCmdHighlight = 0x9C63;  // 40035 갈 수 있는 장소 표시
constexpr int kCmdUnitList = 0x9C4A;   // 40010
constexpr int kCmdFull = 0x9C43;       // 40003 전 화면 표시
constexpr int kCmdLoad = 0x9C5C;       // 40028
constexpr int kCmdSave = 0x9C5D;       // 40029
constexpr int kCmdSettings = 0x9C4C;   // 40012
constexpr int kCmdQuit = 0x9C44;       // 40004
constexpr int kCmdBgm = 0x6B;

bool in(const TownItem& it, int x, int y) { return x >= it.l && x < it.r && y >= it.t && y < it.b; }

}  // namespace

bool EventScene::town_active() const { return town_.active; }

void EventScene::town_enter(uint32_t now) {
  // op 0x36: 이벤트를 놓고 모드 9, 맵을 놓고(FUN_00402e10(−1)), FUN_00442370(1): 그림 준비 후 0x90~0xCF 반영, 턴 −1
  town_ = Town{};
  town_.active = true;
  town_.tick = now;
  battle_.reset();
  map_loaded_ = false;
  map_released_ = false;
  picture_ = false;
  picture_visual2_ = false;
  state_.turn = -1;
  // FUN_00442370(1): 종족 시트를 모두 풀고(FUN_0041ab80) 모드 9(필드 모드)로 모든 유닛을 다시 만든다(FUN_00419790).
  // 마을에서 연 유니트 일람의 줄 그림이 이 'a' 시트의 COMPLETE·STAND 자세를 쓴다 (이벤트용 'v' 시트에는 없다)
  refresh_all_sprites(false);
  town_load_images();
  fader_.fade(nullptr, 0x90, 0x40, 0, now);
  // 엔진 보정: 원본은 강조를 WM_MOUSEMOVE에서만 정한다 (PC는 마우스가 늘 움직여 바로 뜬다). 게임패드·터치만 쓰면
  // "갈 수 있는 장소 표시"가 켜져 있어도 방향키를 누를 때까지 이름이 안 보였다 (3차 플레이 테스트 7번).
  // 들어올 때 커서가 어느 항목에도 없는 것으로 보고 설정대로 강조
  town_hover(-1, -1);
}

void EventScene::town_leave() {
  // FUN_00442370(0): 그림을 놓는다 (강조는 항목 고를 때 지움)
  if (town_.active) {
    // 마을로(op 0x36)가 맵을 놓았으므로(FUN_00402e10(−1)) 다음 맵을 읽을 때까지 원본은 필드를 다시 그리지 않는다.
    // 화면에 남은 마을 그림이 장소 이벤트의 페이드로 어두워진다. 엔진은 마지막 마을 화면을 남겨 그것을 그린다
    // (아니면 지난 장면의 유닛이 검은 바탕에 보인다)
    town_ui_.menus.close();
    town_ui_.dialog.close();
    // 엔진이 더한 게임패드 테두리는 남기지 않는다. 시스템 색(페이드 밖)이라 장소 이벤트가 화면을 검게 해도 남았다
    // (1차 클리어 뒤 요청 2번)
    town_.pad = false;
    picture_screen_ = Surface8(640, 480, 0);
    town_draw(picture_screen_);
    map_released_ = true;
    // FUN_00442370(0)도 종족 시트를 모두 푼다 (FUN_0041ab80). 이후 장소 이벤트(모드 4)는 이벤트 모드로 다시 만든다
    refresh_all_sprites(true);
  }
  town_.active = false;
  town_ui_ = UiLayer{};
  for (auto& im : town_.img) im = IndexedImage{};
  town_.n = 0;
}

void EventScene::town_load_images() {
  // FUN_004423e0 앞부분: Town%02d (시간대 기준 밤 20 / 저녁 10 / 낮 0 + 0~4). +4는 저녁·+0xAC가 모두 있을 때만
  const TownState& t = state_.town;
  const int base = t.night != 0 ? 20 : (t.evening != 0 ? 10 : 0);
  town_.n = (t.evening == 0 || t.flag_c72c == 0) ? 4 : 5;
  for (int i = 0; i < town_.n; ++i) {
    char name[32];
    std::snprintf(name, sizeof name, "bmp/Town%02d.bmp", base + i);
    town_.ok[static_cast<size_t>(i)] = false;
    auto data = fs_.read(name);
    if (!data) continue;
    try {
      IndexedImage im = load_bmp(*data);
      relocate_palette(im, 0x20, 10, 0x70);  // FUN_0042fec0(그림, 0x20, 10, 0x70)
      if (i == 0)
        for (int c = 0x20; c < 0x90; ++c) fader_.target[static_cast<size_t>(c)] = im.palette[static_cast<size_t>(c)];
      // +1~: color key = (0, 8) 픽셀 (FUN_00418690(그림, 0, 8, &key) → FUN_00418ac0)
      town_.key[static_cast<size_t>(i)] = i > 0 && im.pixels.height() > 8 ? im.pixels.at(0, 8) : -1;
      town_.img[static_cast<size_t>(i)] = std::move(im);
      town_.ok[static_cast<size_t>(i)] = true;
    } catch (const std::exception&) {
    }
  }
}

void EventScene::town_tick(uint32_t now) {
  // FUN_00442db0: 50ms마다 카운터 (30·15 순환, 30 쪽은 2·4를 건너뜀)
  if (!town_.active || now - town_.tick <= 0x32) return;
  town_.tick = now;
  town_.c_bc = (town_.c_bc + 1) % 0x1E;
  town_.c_b8 = (town_.c_b8 + 1) % 0xF;
  if (town_.c_bc == 2 || town_.c_bc == 4) ++town_.c_bc;
  if (town_.banner_until && now >= town_.banner_until) {
    town_.banner.clear();
    town_.banner_until = 0;
  }
}

void EventScene::town_draw(Surface8& screen) {
  // FUN_004423e0 뒷부분
  screen.fill(0);
  auto blit = [&](int i, int dx, int dy, Rect src) {
    if (!town_.ok[static_cast<size_t>(i)]) return;
    const Surface8& s = town_.img[static_cast<size_t>(i)].pixels;
    const int x0 = std::max(src.x, 0), y0 = std::max(src.y, 0);
    const int x1 = std::min(src.x + src.w, s.width()), y1 = std::min(src.y + src.h, s.height());
    if (x1 <= x0 || y1 <= y0) return;
    screen.blit(s, Rect{x0, y0, x1 - x0, y1 - y0}, dx + (x0 - src.x), dy + (y0 - src.y), town_.key[static_cast<size_t>(i)]);
  };
  if (town_.ok[0]) {
    const Surface8& bg = town_.img[0].pixels;
    screen.blit(bg, Rect{0, 0, bg.width(), bg.height()}, 0, 0);
  }
  int f = town_.c_b8 / 3;
  blit(1, 0x210, 0, Rect{(f / 3) * 0x70, (f % 3) << 6, 0x70, 0x40});
  blit(2, 0x160, 0x140, Rect{(f / 3) * 0x120, (f % 3) * 0xA0, 0x120, 0xA0});
  f = 0;
  if (town_.c_bc < 0xB) f = 5 - std::abs(town_.c_bc - 5);
  if (town_.n >= 5) blit(4, 0x1F0, 0xA0, Rect{(f % 3) << 7, (f / 3) << 7, 0x80, 0x80});
  // 강조된 항목의 이름 (Town?3의 같은 사각형)
  for (int i = 0; i < kItemCount; ++i) {
    if (state_.town.hover[static_cast<size_t>(i)] == 0) continue;
    const TownItem& it = kItems[i];
    blit(3, it.nl, it.nt, Rect{it.nl, it.nt, it.nr - it.nl, it.nb - it.nt});
  }
  // 엔진 추가: 게임패드로 고른 장소는 이름에 패드 테두리. "갈 수 있는 장소 표시"(모두 강조)면 이름이 모두 떠서
  // 어느 것을 골랐는지 알 수 없다 (2차 플레이 테스트 14번). 마우스는 손 모양 커서가 있어 그리지 않는다
  if (town_.pad && town_.sel >= 0 && !town_ui_busy()) {
    const TownItem& it = kItems[town_.sel];
    w32::draw_pad_frame(screen, Rect{it.nl, it.nt, it.nr - it.nl, it.nb - it.nt});
  }
  // 창들 (팝업 메뉴, 대화상자, 확인 창, 글 상자)
  if (town_ui_.dialog.active()) battle_draw_dialog(screen);
  town_ui_.menus.draw(screen, ui_);
  town_ui_.confirm.draw(screen, ui_);
  if (!town_.banner.empty()) draw_banner(screen, town_.banner);
}

void EventScene::town_hover(int x, int y) {
  // WM_MOUSEMOVE: 사용 가능한 항목 사각형 안이면 그 항목(첫 것)만 강조, 아니면 "갈 수 있는 장소 표시" 설정대로
  TownState& t = state_.town;
  town_.mouse_x = x;
  town_.mouse_y = y;
  int sel = -1;
  for (int i = 0; i < kItemCount; ++i) {
    const int avail = t.menu[static_cast<size_t>(i)];
    if (!in(kItems[i], x, y) || avail == 0) {
      t.hover[static_cast<size_t>(i)] = avail & t.highlight;
    } else {
      t.hover[static_cast<size_t>(i)] = sel == -1 ? 1 : 0;
      if (sel == -1) sel = i;
    }
  }
  town_.sel = sel;
}

bool EventScene::town_ui_busy() const {
  return town_ui_.menus.active() || town_ui_.dialog.active() || town_ui_.confirm.active();
}

void EventScene::town_mouse(int x, int y, bool right) {
  if (!town_.active) return;
  UiLayer& L = town_ui_;
  L.mouse_x = x;
  L.mouse_y = y;
  if (L.confirm.active()) {
    const int id = L.confirm.click(ui_, x, y);
    if (id != 0) battle_dialog_button(id);
    return;
  }
  if (L.menus.active()) {  // 유니트 일람 장비 메뉴는 대화상자 위에 뜬다
    const int cmd = L.menus.click(x, y);
    if (cmd > 0 || cmd == -1) {
      if (cmd != -1) L.menus.close();
      if (cmd > 0) town_command(cmd);
      else L.menu_kind = 0;
      town_.ignore_click = false;
    }
    return;
  }
  if (L.dialog.active()) {
    battle_dialog_event(L.top().click(x, y, false));
    return;
  }
  if (!town_.banner.empty()) {
    town_.banner.clear();
    town_.banner_until = 0;
    return;
  }
  if (right) {  // WM_RBUTTONDOWN: 강조 지우고 다음 왼쪽 클릭 무시, 팝업 메뉴
    town_.sel = -1;
    town_.ignore_click = true;
    town_open_menu();
    return;
  }
  town_.pad = false;
  town_hover(x, y);
  if (town_.ignore_click) {  // WM_LBUTTONDOWN: 메뉴 뒤 첫 클릭은 무시 (DAT_0044c9c8)
    town_.ignore_click = false;
    return;
  }
  if (town_.sel < 0) {
    town_command(kCmdHighlight);  // 빈 곳: 갈 수 있는 장소 표시 켜기/끄기
    return;
  }
  town_select(town_.sel);
}

void EventScene::town_open_menu() {
  // FUN_00442c90: 메뉴 103 하위 6 [시스템] 앞에 "이동하다(&M)" (사용 가능한 항목), CompleteFlag면 BGM 선택
  std::vector<w32::MenuItem> items;
  w32::MenuItem move;
  move.text = XS(0x00000000u, 0x0044C9DCu, 12);  // 이동하다(&M)
  move.popup = true;
  for (int i = 0; i < kItemCount; ++i)
    if (state_.town.menu[static_cast<size_t>(i)] != 0) move.sub.push_back({kItems[i].name.c(), 0x7000 + i, true});
  if (move.sub.empty()) move.enabled = false;
  items.push_back(std::move(move));
  w32::MenuItem hl{exetext::menu_item(6, 40035), kCmdHighlight, true};  // 갈 수 있는 장소 표시(&D)
  hl.checked = state_.town.highlight != 0;
  items.push_back(hl);
  // 유니트 일람(&L): FUN_004041e0 (DIALOG 107, 마을이면 이동 단추 끔)
  items.push_back({exetext::menu_item(6, 40010), kCmdUnitList, state_.units[0][uf::kId] != 0});
  items.push_back({exetext::menu_item(6, 40003), kCmdFull, false});  // 전 화면 표시 (창 모드 없음)
  w32::MenuItem sys;
  sys.text = exetext::menu_popup(6, 40028);  // [시스템(&S)]
  sys.popup = true;
  sys.sub.push_back({exetext::menu_item(6, 40028), kCmdLoad, true});       // 불러오기
  sys.sub.push_back({exetext::menu_item(6, 40029), kCmdSave, true});       // 저장하기
  w32::MenuItem sep;
  sep.separator = true;
  sys.sub.push_back(sep);
  sys.sub.push_back({exetext::menu_item(6, 40012), kCmdSettings, true});  // 환경설정
  sys.sub.push_back({exetext::menu_item(6, 40004), kCmdQuit, false});  // 게임종료
  items.push_back(std::move(sys));
  if (settings_.complete_flag) items.push_back({XS(0x00452F7Cu, 0x00449678u, 12).c(), kCmdBgm, true});
  town_ui_.menus.open(ui_, std::move(items), town_ui_.mouse_x, town_ui_.mouse_y);
}

void EventScene::town_command(int cmd) {
  TownState& t = state_.town;
  if (town_ui_.menu_kind == 4) {  // 유니트 일람 장비 메뉴
    town_ui_.menu_kind = 0;
    unit_list_menu_command(cmd);
    return;
  }
  if (cmd >= 0x7000 && cmd < 0x7000 + kItemCount) {  // 이동 메뉴 = 항목 번호 (WM_COMMAND < 0x10)
    town_select(cmd - 0x7000);
    return;
  }
  switch (cmd) {
    case kCmdHighlight:  // 0x9C63: 켜기/끄기, 커서 자리로 강조 다시
      t.highlight = t.highlight == 0 ? 1 : 0;
      town_hover(town_.mouse_x, town_.mouse_y);
      return;
    case kCmdLoad:  // 0x9C5C: FUN_0041e6c0(−1) → 불러오면 Restart, 마을은 놓음
      battle_open_save_dialog_on(town_ui_, false);
      return;
    case kCmdSave:  // 0x9C5D: 블록 크기 0xB4, FUN_0041e530(−1) → 성공하면 find 소리와 4초 글 상자 "저장했습니다"
      battle_open_save_dialog_on(town_ui_, true);
      return;
    case kCmdSettings:
      battle_open_settings();
      return;
    case kCmdUnitList:
      battle_open_unit_list();
      return;
    case kCmdBgm:
      battle_open_bgm_select();
      return;
    default:
      return;
  }
}

std::vector<std::string> EventScene::town_available() const {
  std::vector<std::string> out;
  for (int i = 0; i < kItemCount; ++i)
    if (state_.town.menu[static_cast<size_t>(i)] != 0) out.emplace_back(kItems[i].label);
  return out;
}

bool EventScene::event_has_label(int event_no, const std::string& label) {
  Bytes data = load_event(event_no);
  return !data.empty() && EventScript::parse(std::move(data)).find_label(label) >= 0;
}

void EventScene::town_select(int item) {
  // WM_COMMAND < 0x10: 강조를 지우고 마을을 놓고 모드 1, 지금 이벤트(없으면 0번)의 그 라벨
  if (item < 0 || item >= kItemCount) return;
  town_leave();
  town_choose(kItems[item].label);
}

void EventScene::town_saved(uint32_t now) {
  if (sound_) sound_->sound("find");
  town_.banner = XS(0x00452DF8u, 0x004495ACu, 12);  // 저장했습니다 (DAT_004495ac)
  town_.banner_until = now + 4000;
}

void EventScene::pad_town(Pad p) {
  // 엔진 추가 (게임패드): 방향 = 사용 가능한 항목 사이를 그 방향의 가장 가까운 것으로, A = 들어가기,
  // B·Start = 시스템 메뉴. 메뉴·대화상자가 열려 있으면 그쪽
  UiLayer& L = town_ui_;
  if (L.confirm.active()) {  // 확인 창 (저장 덮어쓰기 등): 좌우 = 단추 바꾸기, A = 고른 단추, B = 취소 (전투와 같음)
    if (p == Pad::Left || p == Pad::Right) L.confirm.focus_toggle();
    else if (p == Pad::A) battle_dialog_button(L.confirm.focus());
    else if (p == Pad::B) battle_dialog_button(7);
    return;
  }
  if (L.dialog.active() && !L.menus.active()) {
    pad_dialog(p);
    return;
  }
  if (L.menus.active()) {
    if (p == Pad::Up) L.menus.key_move(-1);
    else if (p == Pad::Down) L.menus.key_move(1);
    else if (p == Pad::Right) L.menus.key_right();
    else if (p == Pad::Left) L.menus.key_left();
    else if (p == Pad::A) {
      const int cmd = L.menus.key_enter();
      if (cmd > 0) {
        L.menus.close();
        town_command(cmd);
      }
    } else if (p == Pad::B) {
      if (L.menus.key_cancel()) L.menu_kind = 0;
    }
    return;
  }
  if (!town_.banner.empty()) {
    if (p == Pad::A || p == Pad::B) {
      town_.banner.clear();
      town_.banner_until = 0;
    }
    return;
  }
  if (p == Pad::B || p == Pad::Start || p == Pad::X) {
    town_.mouse_x = 0x140;
    town_.mouse_y = 0xF0;
    town_ui_.mouse_x = 0x140;
    town_ui_.mouse_y = 0xF0;
    town_open_menu();
    return;
  }
  const auto center = [](int i, int& cx, int& cy) {
    cx = (kItems[i].l + kItems[i].r) / 2;
    cy = (kItems[i].t + kItems[i].b) / 2;
  };
  if (p == Pad::A) {
    if (town_.sel >= 0) town_select(town_.sel);
    return;
  }
  int dx = 0, dy = 0;
  if (p == Pad::Left) dx = -1;
  else if (p == Pad::Right) dx = 1;
  else if (p == Pad::Up) dy = -1;
  else if (p == Pad::Down) dy = 1;
  else return;
  int ox = 0x140, oy = 0xF0;
  if (town_.sel >= 0) center(town_.sel, ox, oy);
  int best = -1;
  long best_d = 0;
  for (int i = 0; i < kItemCount; ++i) {
    if (i == town_.sel || state_.town.menu[static_cast<size_t>(i)] == 0) continue;
    int cx, cy;
    center(i, cx, cy);
    const int ax = cx - ox, ay = cy - oy;
    const int along = ax * dx + ay * dy;  // 그 방향 성분
    if (along <= 0) continue;
    const int side = std::abs(ax * dy) + std::abs(ay * dx);
    const long d = static_cast<long>(along) + 2L * side;
    if (best < 0 || d < best_d) {
      best = i;
      best_d = d;
    }
  }
  if (best < 0) {
    if (town_.sel >= 0) return;
    for (int i = 0; i < kItemCount && best < 0; ++i)  // 아직 고른 것이 없으면 첫 항목
      if (state_.town.menu[static_cast<size_t>(i)] != 0) best = i;
    if (best < 0) return;
  }
  int cx, cy;
  center(best, cx, cy);
  town_hover(cx, cy);
  town_.pad = town_.sel >= 0;
}

}  // namespace ft
