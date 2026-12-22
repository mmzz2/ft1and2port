// DIALOG 107 유니트 일람 (메뉴 40010, F2). 프로시저 FUN_00442f89, 탭 쪽:
//   0 능력 = DIALOG 117 (FUN_004408c0, 능력치 FUN_0044097e, 얼굴 FUN_00440ff7)
//   1 장비 = DIALOG 119 (FUN_0044138f, 채우기 FUN_00441fc9)
//   2 특기 = DIALOG 121 (FUN_0044220e, 채우기 FUN_00442590)
//   3 도구 = DIALOG 118 (FUN_00442692)
// 원본은 창 모드에서 모델리스 창, 전체 화면 모드에서 모달 대화상자다. 엔진은 게임 화면 안에 그리므로 모달로 연다.
// 장비 쪽 두 번 누름 = 팝업 메뉴 (장비하다·벗다·팔다·건네주다), 도구 쪽 팔다 = DIALOG 153
#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include "game/event_scene.h"
#include "game/exetext.h"

namespace ft {

namespace {
constexpr int kUnits = 1002;  // 0x3EA 유닛 목록 (소유자 그리기, 줄 높이 0x50)
constexpr int kTab = 1022;    // 0x3FE
constexpr int kMove = 1004;   // 0x3EC 이동
constexpr int kClose = 1005;  // 0x3ED 닫다
// 장비 쪽 (119)
constexpr int kSpare = 1032;   // 0x408 소지품 (워드 14~17)
constexpr int kWeapon = 1035;  // 0x40B 무기 (워드 10)
constexpr int kArmor = 1036;   // 0x40C 방구 (워드 11)
constexpr int kEquip1 = 1037;  // 0x40D 장비1 (워드 12)
constexpr int kEquip2 = 1034;  // 0x40A 장비2 (워드 13)
constexpr int kEquipText = 1026;  // 0x402 설명
// 특기 쪽 (121)
constexpr int kMagicHead = 1043;  // 0x413
constexpr int kMagicList = 1040;  // 0x410
constexpr int kMagicText = 1039;  // 0x40F
// 도구 쪽 (118)
constexpr int kItemHead = 1048;  // 0x418
constexpr int kItemList = 1023;  // 0x3FF
constexpr int kItemText = 1036;  // 0x40C
constexpr int kMoney = 1085;     // 0x43D
constexpr int kSell = 1089;      // 0x441 팔다

// "명칭　　…　 마력" / "명칭　　　　    　　 개수" (원본 CP949 그대로)
const ExeStr kMagicHeader =
    XS(0x0045558Cu, 0x0044A670u, 25);
const ExeStr kItemHeader = XS(0x004555B0u, 0x0044A690u, 25, 23);
// FT2 DAT_00449ea0은 12개: 9 불가시, 10 준민, 11 부유
const ExeStr kStatusFt2Extra[3] = {XS(0x00000000u, 0x00449E58u, 6), XS(0x00000000u, 0x00449E50u, 4), XS(0x00000000u, 0x00449E48u, 4)};
const ExeStr kStatus[9] = {XS(0x00453A1Cu, 0x00449E98u, 4), XS(0x00453A24u, 0x00449E90u, 4), XS(0x00453A2Cu, 0x00449E8Cu, 2),
                                XS(0x00453A30u, 0x00449E88u, 2),         XS(0x00453A34u, 0x00449E80u, 4), XS(0x00453A3Cu, 0x00449E78u, 4),
                                XS(0x00453A44u, 0x00449E70u, 4), XS(0x00453A4Cu, 0x00449E68u, 4), XS(0x00453A54u, 0x00449E60u, 4)};

int tab_of(const w32::Dialog& d) {
  for (const auto& c : d.controls())
    if (c.kind == w32::Dialog::Kind::Tab) return c.tab;
  return 0;
}
}  // namespace

void EventScene::battle_open_unit_list(int slot) {
  // FUN_004124cd: 0번 유닛이 있어야 연다
  if (!ui_layer() || state_.units[0][uf::kId] == 0) return;
  UiLayer& b = *ui_layer();
  load_ui_bitmaps();  // WALL.BMP (마을에서 열 때도 목록 바탕·막대)
  if (!battle_) export_units();  // 전투 밖: 장면 유닛을 레코드로 (닫을 때 되돌려 넣는다)
  const w32::DialogTemplate* t = w32::find_dialog_template(107);
  if (!t) return;
  w32::Dialog& d = b.dialog;
  d.open(*t);
  // WM_INITDIALOG: 탭 능력·장비·특기·도구, 쪽 대화상자, 아군(AI 0) 0~9칸을 목록에 (5줄보다 적으면 −1로 채움)
  w32::Dialog::Control* tab = d.item(kTab);
  tab->tabs = {XS(0x004555DCu, 0x0044A6C0u, 4).c(), XS(0x004555E4u, 0x0044A6B8u, 4).c(), XS(0x004555ECu, 0x004496CAu, 4).c(), XS(0x004555F4u, 0x0044A6A8u, 4).c()};
  tab->tab = 0;
  static const int kPages[4] = {117, 119, 121, 118};
  for (int p = 0; p < 4; ++p)
    if (const w32::DialogTemplate* pt = w32::find_dialog_template(kPages[p])) d.add_page(*pt, kTab, p);
  // 능력 쪽(117)의 "소지금" 라벨 아래 값(1032)은 FUN_0044097e가 넣는 경험치(워드 0x16)다. 원본 한국어판 템플릿의
  // 번역 실수로 보여 라벨만 "경험치"로 바꾼다 (사용자 요청, 원본과 다른 점)
  for (const auto& c : d.controls())
    if (c.page == 0 && c.id == -1 && c.text == "\xBC\xD2\xC1\xF6\xB1\xDD")
      const_cast<w32::Dialog::Control&>(c).text = XS(0x00453FBAu, 0x0044A0C4u, 6);
  // FT2 도구 쪽(118)의 소지금 값(1085)은 쪽 x 112~137 DLU인데 탭(폭 129 DLU) 밖으로 나가 원본도 자식 창 경계에서
  // 잘린다 (FT1은 탭 폭 149라 들어감). 엔진 보정: 라벨과 값을 왼쪽으로 14 DLU 옮기고 값을 오른쪽 정렬해 여섯
  // 자리까지 탭 안에 다 보이게 (2차 플레이 테스트 15번)
  if (game_ == Game::FT2)
    for (const auto& c : d.controls()) {
      if (c.page != 3) continue;
      auto& m = const_cast<w32::Dialog::Control&>(c);
      if (c.id == kMoney) {
        m.r.x -= 28;
        m.style = (m.style & ~0x1Fu) | 2u;  // SS_RIGHT
      } else if (c.id == -1 && c.text == "\xBC\xD2\xC1\xF6\xB1\xDD") {
        m.r.x -= 28;
      }
    }
  std::vector<int>& rows = b.list_data[kUnits];
  rows.clear();
  for (int i = 0; i < 10; ++i) {
    const UnitRec& u = state_.units[static_cast<size_t>(i)];
    b.list_sprites[static_cast<size_t>(i)].reset();
    if (u[uf::kId] == 0 || u[uf::kAi] != 0) continue;
    if (game_ == Game::FT2 && u[uf::kStatus] == 9) continue;  // FT2 FUN_0041d190: 상태 9(불가시)는 빼고
    rows.push_back(i);
    // 줄 그림: 레코드 사본의 방향을 0으로 해 스프라이트를 만든다 (FUN_0043e288 / FT2 FUN_004196f0).
    // FT2는 모드를 전역 게임 모드(DAT_004499bc == 4)로 판단한다. 이벤트 중(상점 op 31)이면 이벤트 모드라
    // 이름 있는 유닛은 'v' 시트의 SET 자세가 된다. 필드 모드로 만들면 COMPLETE를 찾는데 'v' 시트에는 없어 그림이 비었다
    UnitRec copy = u;
    copy[uf::kDir] = 0;
    auto un = std::make_unique<Unit>();
    set_record(*un, copy);
    rebuild_sprite(*un, game_ == Game::FT2 && !battle_ && !town_.active);
    b.list_sprites[static_cast<size_t>(i)] = std::move(un);
  }
  while (rows.size() < 5) rows.push_back(-1);
  // FT2: 마을(필드 모드가 아님)에서는 이동 단추를 끈다 (WM_INITDIALOG)
  if (!battle_)
    if (auto* mv = d.item(kMove)) mv->enabled = false;
  d.list_reset(kUnits, static_cast<int>(rows.size()));
  d.item(kUnits)->item_h = 0x50;  // WM_MEASUREITEM
  for (int id : {kSpare, kWeapon, kArmor, kEquip1, kEquip2, kMagicHead, kMagicList, kItemHead, kItemList})
    for (const auto& c : d.controls())
      if (c.id == id && c.kind == w32::Dialog::Kind::ListBox) const_cast<w32::Dialog::Control&>(c).item_h = 0x14;
  b.list_unit = 0;  // DAT_004552d8 = 유닛 배열 처음
  unit_list_set_unit(0);
  // 게임패드 Y: 커서 위 아군을 골라 연다 (엔진 추가)
  for (size_t i = 0; slot >= 0 && i < rows.size(); ++i)
    if (rows[i] == slot) {
      d.list_select(kUnits, static_cast<int>(i));
      unit_list_set_unit(slot);
    }
}

void EventScene::unit_list_set_unit(int slot) {
  UiLayer& b = *ui_layer();
  b.list_unit = slot;
  const UnitRec& u = state_.units[static_cast<size_t>(slot)];
  // 능력 쪽 얼굴: FUN_00440686(번호, 종족이 0xF면 9 → 'j', 0) → 0xE0~0xEF
  b.list_face_ok = load_face_image(u[uf::kId], u[uf::kRace] == 0xF ? 'j' : 'a', 0xE0, b.list_face);
  unit_list_fill_page();
}

void EventScene::unit_list_fill_page() {
  UiLayer& b = *ui_layer();
  w32::Dialog& d = b.dialog;
  UnitRec& u = state_.units[static_cast<size_t>(b.list_unit)];
  const auto set_list = [&](int id, std::vector<int> values) {
    for (const auto& c : d.controls()) {
      if (c.id != id || c.kind != w32::Dialog::Kind::ListBox || !d.shown_control(c)) continue;
      b.list_data[id] = values;
      d.list_reset(id, static_cast<int>(values.size()));
      return;
    }
  };
  switch (tab_of(d)) {
    case 0:  // FUN_004408c0 WM_INITDIALOG: FUN_0044097e
      fill_unit_stats(d, u);
      break;
    case 1: {  // FUN_00441fc9: 소지품 칸의 빈 곳을 앞으로 당긴다 (레코드를 바꿈)
      for (int i = 0; i < 3; ++i)
        for (int j = i + 1; j < 4; ++j)
          if (u[static_cast<size_t>(14 + i)] == 0 && u[static_cast<size_t>(14 + j)] != 0) {
            u[static_cast<size_t>(14 + i)] = u[static_cast<size_t>(14 + j)];
            u[static_cast<size_t>(14 + j)] = 0;
          }
      set_list(kWeapon, {static_cast<uint16_t>(u[uf::kWeapon])});
      set_list(kArmor, {static_cast<uint16_t>(u[uf::kArmor])});
      set_list(kEquip1, {static_cast<uint16_t>(u[uf::kEquip1])});
      set_list(kEquip2, {static_cast<uint16_t>(u[uf::kEquip2])});
      set_list(kSpare, {0, 1, 2, 3});  // 소지품 칸 번호
      d.set_text(kEquipText, "");
      break;
    }
    case 2: {  // FUN_0044220e / FUN_00442590: 머리 줄, 마법 1~10 중 있는 것 (10줄까지 0으로 채움)
      set_list(kMagicHead, {0});
      std::vector<int> v;
      for (int i = 0; i < 10; ++i)
        if (u[static_cast<size_t>(uf::kMagic0 + i)] != 0) v.push_back(static_cast<uint16_t>(u[static_cast<size_t>(uf::kMagic0 + i)]));
      while (v.size() < 10) v.push_back(0);
      set_list(kMagicList, v);
      d.set_text(kMagicText, "");
      break;
    }
    case 3: {  // FUN_00442692: 머리 줄, 소지품 80칸 중 있는 것 (9줄까지 0x50으로 채움), 소지금
      set_list(kItemHead, {0});
      std::vector<int> v;
      for (int i = 0; i < 80; ++i)
        if (state_.inventory[static_cast<size_t>(i * 2)] != 0) v.push_back(i);
      while (v.size() < 9) v.push_back(0x50);
      set_list(kItemList, v);
      d.set_text(kItemText, "");
      d.set_text(kMoney, std::to_string(std::min(state_.money, 999999)));
      if (auto* c = d.item(kSell)) c->enabled = false;  // 고른 줄에 소지품이 있으면 켠다
      break;
    }
    default:
      break;
  }
}

void EventScene::unit_list_event(w32::Dialog::Event ev) {
  UiLayer& b = *ui_layer();
  w32::Dialog& d = b.dialog;
  if (ev.id == kTab && ev.code == w32::Dialog::kSelChange) {  // TCN_SELCHANGE: 쪽 대화상자를 새로 만든다
    unit_list_fill_page();
    return;
  }
  if (ev.id == kUnits) {
    const auto* c = d.item(kUnits);
    const auto& rows = b.list_data[kUnits];
    if (c && c->sel >= 0 && c->sel < static_cast<int>(rows.size()) && rows[static_cast<size_t>(c->sel)] >= 0)
      unit_list_set_unit(rows[static_cast<size_t>(c->sel)]);  // WM_DRAWITEM (고른 줄): DAT_004552d8을 바꾸고 쪽을 채움
    if (ev.code == w32::Dialog::kDblClk) unit_list_event({kMove, w32::Dialog::kClicked});  // LBN_DBLCLK → 이동
    return;
  }
  if (ev.id == kMove) {  // 0x3EC: 유닛 칸으로 화면 가운데를 옮기고 (전체 화면이면) 닫는다
    const UnitRec& u = state_.units[static_cast<size_t>(b.list_unit)];
    int sx, sy;
    cell_pos(unit_x(u), unit_y(u), sx, sy);
    set_center(sx, sy);
    d.close();
    return;
  }
  if (ev.id == kClose) {
    d.close();
    // 전투 밖(마을·이벤트 상점)은 장면 유닛이 기준이라, 일람에서 바꾼 레코드(장비·소지품)를 장면에도 넣는다
    // (아니면 다음 export_units가 되돌린다. event_shop.cpp shop_open 설명과 같은 이유)
    if (!battle_)
      for (size_t i = 0; i < 10; ++i)
        if (units_[i] && units_[i]->u.id == state_.units[i][uf::kId]) set_record(*units_[i], state_.units[i]);
    if (shop_saved_open_ && &b == &event_ui_) {  // FT2 상점에서 열었으면 상점으로 (소지금 다시)
      shop_saved_open_ = false;
      event_ui_.dialog = shop_saved_;
      shop_refresh();
    }
    return;
  }
  // 쪽 목록: 고른 줄의 설명 (FUN_004407b4)
  const auto sel_value = [&](int id) -> int {
    const auto* c = d.item(id);
    const auto& v = b.list_data[id];
    return c && c->sel >= 0 && c->sel < static_cast<int>(v.size()) ? v[static_cast<size_t>(c->sel)] : -1;
  };
  const UnitRec& u = state_.units[static_cast<size_t>(b.list_unit)];
  if (ev.id == kSpare || ev.id == kWeapon || ev.id == kArmor || ev.id == kEquip1 || ev.id == kEquip2) {
    // 소지품이면 칸 번호 → 아이템, 장비 칸은 아이템 번호. 다른 장비 목록의 선택은 지운다
    int item = sel_value(ev.id);
    if (ev.id == kSpare && item >= 0) item = static_cast<uint16_t>(u[static_cast<size_t>(14 + item)]);
    for (int id : {kSpare, kWeapon, kArmor, kEquip1, kEquip2})
      if (id != ev.id)
        if (auto* c = d.item(id)) c->sel = -1;
    if (item >= 0 && ev.code != w32::Dialog::kDblClk) d.set_text(kEquipText, com_text(1, item));  // 고른 줄을 그릴 때 설명
    if (ev.id != kSpare)  // 장비 칸은 LBN_SELCHANGE에서 LB_SETCURSEL(−1): 선택이 남지 않는다
      if (auto* c = d.item(ev.id)) c->sel = -1;
    if (ev.code == w32::Dialog::kDblClk) unit_list_menu(ev.id);  // LBN_DBLCLK: 팝업 메뉴
    return;
  }
  if (ev.id == kMagicList) {
    const int m = sel_value(kMagicList);
    if (m >= 0) d.set_text(kMagicText, com_text(2, m));
    return;
  }
  if (ev.id == kItemList) {
    // 고른 줄을 그릴 때: 설명, 소지품이 있으면 팔다 단추를 켠다. 두 번 누르면 팔다 (켜져 있을 때)
    const int i = sel_value(kItemList);
    const int item = i >= 0 && i < 80 ? state_.inventory[static_cast<size_t>(i * 2)] : 0;
    d.set_text(kItemText, com_text(1, item));
    if (auto* c = d.item(kSell)) c->enabled = item > 0;
    if (ev.code == w32::Dialog::kDblClk && item > 0) unit_list_open_sell();
    return;
  }
  if (ev.id == kSell) {
    unit_list_open_sell();
    return;
  }
}

void EventScene::unit_list_menu(int list_id) {
  // FUN_0044138f WM_COMMAND (LBN_DBLCLK): 대상 칸 DAT_00468364. 비었으면 아무것도 하지 않는다
  UiLayer& b = *ui_layer();
  UnitRec& u = state_.units[static_cast<size_t>(b.list_unit)];
  int word = 0;
  if (list_id == kWeapon) word = uf::kWeapon;
  else if (list_id == kArmor) word = uf::kArmor;
  else if (list_id == kEquip1) word = uf::kEquip1;
  else if (list_id == kEquip2) word = uf::kEquip2;
  else {
    const auto* c = b.dialog.item(kSpare);
    if (!c || c->sel < 0 || c->sel > 3) return;
    word = 14 + c->sel;  // DAT_004552fc
  }
  const int item = static_cast<uint16_t>(u[static_cast<size_t>(word)]);
  if (item == 0 || item >= static_cast<int>(tables_.items.size())) return;
  b.menu_slot = word;
  const Item& it = tables_.items[static_cast<size_t>(item)];
  std::vector<w32::MenuItem> items;
  if (list_id == kSpare) {
    // 장비 가능 비트가 0이거나 (1 << (유닛 번호 − 1))이 켜져 있으면 장비하다, 아니면 회색 "이것은 장비할 수 없습니다"
    const unsigned mask = static_cast<uint16_t>(it[Item::kEquipMask]);
    bool ok = mask == 0 || (mask & (1u << ((u[uf::kId] - 1) & 31))) != 0;
    // FT2 FUN_0041c5b0: 23번은 비트 0x80, 11번은 비트 0x100도 된다
    if (game_ == Game::FT2 && ((u[uf::kId] == 0x17 && (mask & 0x80)) || (u[uf::kId] == 0xB && (mask & 0x100)))) ok = true;
    if (ok) items.push_back({XS(0x00455518u, 0x0044A61Cu, 12).c(), 0x9C50, true});
    else items.push_back({XS(0x00455528u, 0x0044A600u, 25).c(), 0x9C50, false});
  } else {
    // 소지품 칸이 남으면 벗다, 아니면 회색 "소지품이 많아서 벗을 수 없다"
    int k = 0;
    while (k < 4 && u[static_cast<size_t>(14 + k)] != 0) ++k;
    if (game_ == Game::FT2) {  // DAT_0044a648 / DAT_0044a62c
      if (k < 4) items.push_back({XS(0x00000000u, 0x0044A648u, 10).c(), 0x9C4F, true});
      else items.push_back({XS(0x00000000u, 0x0044A62Cu, 27).c(), 0x9C4F, false});
    } else if (k < 4) {
      items.push_back({XS(0x004554ECu, 0x00000000u, 8).c(), 0x9C4F, true});
    } else {
      items.push_back({XS(0x004554F8u, 0x00000000u, 28).c(), 0x9C4F, false});
    }
  }
  char t[96];
  std::snprintf(t, sizeof t, game_ == Game::FT2 ? XS(0x00000000u, 0x0044A5F0u, 13) : XS(0x00455544u, 0x00000000u, 15),
                static_cast<uint16_t>(it[Item::kPrice]) >> 1);  // FT1 "%d으로 팔다(&S)", FT2 "%d에 판다(&S)"
  items.push_back({t, 0x9C51, true});
  // 거리(|dx| + |dy|) 5 미만의 다른 아군(0~9칸): 소지품이 가득이면 회색 "%s은  소유품이 가득찼다", 아니면 "%s로 건네주다". 명령 = 유닛 번호
  for (int i = 0; i < 10; ++i) {
    const UnitRec& o = state_.units[static_cast<size_t>(i)];
    if (i == b.list_unit || o[uf::kId] == 0) continue;
    // FT2 FUN_0041bb00: 필드(전투)에서만 거리 5 미만, 마을에서는 모두
    if ((game_ == Game::FT1 || battle_) && std::abs(unit_x(u) - unit_x(o)) + std::abs(unit_y(u) - unit_y(o)) >= 5) continue;
    int k = 0;
    while (k < 4 && o[static_cast<size_t>(14 + k)] != 0) ++k;
    StageUnit su;
    su.id = o[uf::kId];
    su.race = o[uf::kRace];
    const std::string name = box_.unit_display_name(su);
    if (game_ == Game::FT2) {  // DAT_0044a5d4 / DAT_0044a5c4
      std::snprintf(t, sizeof t, k == 4 ? XS(0x00000000u, 0x0044A5D4u, 24)
                                        : XS(0x00000000u, 0x0044A5C4u, 13),
                    name.c_str());
      items.push_back({t, static_cast<uint16_t>(o[uf::kId]), k < 4});
    } else if (k == 4) {
      std::snprintf(t, sizeof t, XS(0x00455554u, 0x00000000u, 23), name.c_str());
      items.push_back({t, static_cast<uint16_t>(o[uf::kId]), false});
    } else {
      std::snprintf(t, sizeof t, XS(0x0045556Cu, 0x00000000u, 13), name.c_str());
      items.push_back({t, static_cast<uint16_t>(o[uf::kId]), true});
    }
  }
  // TrackPopupMenu(GetCursorPos). 엔진: 게임패드로 열면 마우스 자리 대신 그 칸 바로 아래 (마우스 자리는 화면 구석일 수 있다)
  int mx = b.mouse_x, my = b.mouse_y;
  if (b.dialog.pad_mode())
    for (const auto& c : b.dialog.controls())
      if (c.id == list_id) {
        mx = c.r.x + 16;
        my = c.r.y + std::min(c.r.h, 24);
      }
  b.menus.open(ui_, std::move(items), mx, my);
  b.menu_kind = 4;
}

void EventScene::unit_list_menu_command(int cmd) {
  UiLayer& b = *ui_layer();
  if (b.menu_slot < 0) return;
  UnitRec& u = state_.units[static_cast<size_t>(b.list_unit)];
  int16_t& target = u[static_cast<size_t>(b.menu_slot)];
  const int item = static_cast<uint16_t>(target);
  const auto refresh = [&] { unit_list_fill_page(); };  // FUN_00441fc9(쪽, 0)
  if (cmd == 0x9C4F) {  // 벗다: 첫 빈 소지품 칸으로
    int k = 0;
    while (k < 4 && u[static_cast<size_t>(14 + k)] != 0) ++k;
    if (k < 4) {
      u[static_cast<size_t>(14 + k)] = target;
      target = 0;
    }
    refresh();
    return;
  }
  if (cmd == 0x9C50) {  // 장비하다: 종류 0 무기, 1 방구, 그 밖은 장비1이 비었으면 장비1 아니면 장비2. 서로 바꿈
    if (item >= static_cast<int>(tables_.items.size())) return;
    const int kind = tables_.items[static_cast<size_t>(item)][Item::kKind];
    int slot = uf::kEquip2;
    if (kind == 0) slot = uf::kWeapon;
    else if (kind == 1) slot = uf::kArmor;
    else if (u[uf::kEquip1] == 0) slot = uf::kEquip1;
    const int16_t old = u[static_cast<size_t>(slot)];
    u[static_cast<size_t>(slot)] = target;
    target = old;
    refresh();
    return;
  }
  if (cmd == 0x9C51) {  // 메뉴 103의 하위 2 '팔다': 상점에 팔다(40018) / 취소하다(40019)
    std::vector<w32::MenuItem> items;
    items.push_back({exetext::menu_item(2, 40018), 40018, true});  // [팔다] 상점에 팔다(&S)
    items.push_back({exetext::menu_item(2, 40019), 40019, true});  // 취소하다(&S)
    b.menus.open(ui_, std::move(items), b.mouse_x, b.mouse_y);
    b.menu_kind = 4;
    return;
  }
  if (cmd == 40018) {  // 0x9C52: 가격 / 2를 소지금에 (FUN_0043e629, 0~999999), register 소리, 칸을 비움
    if (item < static_cast<int>(tables_.items.size()))
      state_.money = std::clamp(state_.money + (static_cast<uint16_t>(tables_.items[static_cast<size_t>(item)][Item::kPrice]) >> 1), 0, 999999);
    if (sound_) sound_->sound("register");
    target = 0;
    refresh();
    return;
  }
  if (cmd == 40019) return;
  // 건네주기: FT1은 번호 1~9, FT2 FUN_0041bb00은 1~7·11·23만 받는다
  const bool give = game_ == Game::FT2 ? (cmd > 0 && (cmd <= 7 || cmd == 0xB || cmd == 0x17)) : (cmd > 0 && cmd < 10);
  if (give) {  // 건네주기: 그 번호의 유닛(FUN_0043f1b3)의 첫 빈 소지품 칸으로
    for (int i = 0; i < 50; ++i) {
      UnitRec& o = state_.units[static_cast<size_t>(i)];
      if (o[uf::kId] != cmd) continue;
      int k = 0;
      while (k < 4 && o[static_cast<size_t>(14 + k)] != 0) ++k;
      if (k < 4) {
        o[static_cast<size_t>(14 + k)] = target;
        target = 0;
        refresh();
      }
      return;
    }
  }
}

void EventScene::unit_list_open_sell() {
  // 도구 쪽 팔다 (0x441): DIALOG 153 (FUN_00442cea), 고른 줄의 소지품 칸. 확인으로 끝나면 쪽을 다시 채운다
  UiLayer& b = *ui_layer();
  const auto* c = b.dialog.item(kItemList);
  const auto& v = b.list_data[kItemList];
  if (!c || c->sel < 0 || c->sel >= static_cast<int>(v.size())) return;
  const int idx = v[static_cast<size_t>(c->sel)];
  if (idx < 0 || idx >= 80 || state_.inventory[static_cast<size_t>(idx * 2)] <= 0) return;
  const w32::DialogTemplate* t = w32::find_dialog_template(153);
  if (!t) return;
  b.sub.open(*t);
  b.sell_index = idx;
  // CreateUpDownControl(…, 범위 개수~1, 값 1): 버디 1086. 값을 넣으면 EN_CHANGE로 1087·1088을 채운다
  b.sub.set_spin(1086, 1, std::max(1, static_cast<int>(state_.inventory[static_cast<size_t>(idx * 2 + 1)])), 1);
  sell_dialog_event({1086, w32::Dialog::kChange});
}

void EventScene::sell_dialog_event(w32::Dialog::Event ev) {
  UiLayer& b = *ui_layer();
  w32::Dialog& d = b.sub;
  const int item = state_.inventory[static_cast<size_t>(b.sell_index * 2)];
  const int price = item > 0 && item < static_cast<int>(tables_.items.size())
                        ? static_cast<uint16_t>(tables_.items[static_cast<size_t>(item)][Item::kPrice])
                        : 0;
  const int n = d.item(1086) ? std::atoi(d.item(1086)->text.c_str()) : 0;
  if (ev.id == 1086 && ev.code == w32::Dialog::kChange) {  // 소지금 = min(지금 + 가격 × 개수, 999999), 금액 = 가격 × 개수
    d.set_text(1087, std::to_string(std::min(state_.money + price * n, 999999)));
    d.set_text(1088, std::to_string(price * n));
    return;
  }
  if (ev.id == 1) {  // 팔다: register 소리, 소지품에서 빼고 소지금에 가격 × 개수
    if (sound_) sound_->sound("register");
    take_item(state_, tables_, item, n);
    state_.money = std::clamp(state_.money + price * n, 0, 999999);
    d.close();
    unit_list_fill_page();  // 부모 쪽에 WM_INITDIALOG
    return;
  }
  if (ev.id == 2) d.close();
}

void EventScene::unit_list_draw(Surface8& screen) {
  UiLayer& b = *ui_layer();
  TextRenderer& tr = box_.text_renderer();
  const int size = tr.size(), color = tr.color(), style = tr.style();
  tr.set(0x10, 0x10, 0);
  // 아이템 그림 번호 (FUN_00440811): 무기(종류 0)는 장비 가능 비트 중 첫 번째 (0~8), 방구(1)는 9, 나머지는 +0x32 + 9
  const auto item_icon = [&](int item) {
    if (item <= 0 || item >= static_cast<int>(tables_.items.size())) return -1;
    const Item& it = tables_.items[static_cast<size_t>(item)];
    if (it[Item::kKind] == 0) {
      int k = 0;
      const int kmax = game_ == Game::FT2 ? 8 : 9;  // FT2 FUN_0041b150은 8비트까지
    while (k < kmax && !((1 << k) & static_cast<uint16_t>(it[Item::kEquipMask]))) ++k;
      return k;
    }
    if (it[Item::kKind] == 1) return 9;
    return it[Item::kC15] + 9;
  };
  const auto blit_icon = [&](Surface8& row, int icon) {  // WALL.BMP ((n % 20)·16, (n / 20)·16 + 0xE0)
    if (icon >= 0 && wall_ok_) row.blit(wall_.pixels, Rect{(icon % 20) * 16, (icon / 20) * 16 + 0xE0, 16, 16}, 2, 2, 5);
  };
  const auto owner = [&](Surface8& dst, const w32::Dialog::Control& c, int index, Rect r, bool selected) {
    if (index < 0) {  // 소유자 그리기 단추: 얼굴(1011), 속성 그림
      if (c.id == 1044 || c.id == 1046 || c.id == 1048) {
        draw_element_icon(dst, c);
        return;
      }
      if (c.id == 1011) {  // FUN_00440ff7: WALL.BMP 바탕 세 번, 얼굴 (key 0xFF)
        Surface8 box(r.w, r.h, w32::kFace);
        if (wall_ok_)
          for (int y = 0; y < 0xF0; y += 0x50) box.blit(wall_.pixels, Rect{0, 0, std::min(r.w, 320), 0x50}, 0, y);
        if (b.list_face_ok)
          box.blit(b.list_face.pixels, Rect{0, 0, b.list_face.pixels.width(), b.list_face.pixels.height()}, 0, 0, 0xFF);
        dst.blit(box, Rect{0, 0, r.w, r.h}, r.x, r.y);
      }
      return;
    }
    const auto& vals = b.list_data[c.id];
    const int v = index < static_cast<int>(vals.size()) ? vals[static_cast<size_t>(index)] : -1;
    if (c.id == kUnits) {
      // 줄 0x50: WALL.BMP (0, 0 / 고르면 0x50), 스프라이트 (0x20, 0x44), 이름 (0x40, 10), 상태 (0xD0, 10), HP·MP 막대
      Surface8 row(r.w, 0x50, 0);
      if (wall_ok_) row.blit(wall_.pixels, Rect{0, selected ? 0x50 : 0, std::min(r.w, 320), 0x50}, 0, 0);
      if (v >= 0) {
        const UnitRec& u = state_.units[static_cast<size_t>(v)];
        const Unit* un = b.list_sprites[static_cast<size_t>(v)].get();
        if (un && drawable(*un))
          un->sheet->sheet.draw_pose(row, un->player.pose(), un->player.draw_flip(), 0x20 + un->player.disp_x(),
                                     0x44 + un->player.disp_y());
        StageUnit su;
        su.id = u[uf::kId];
        su.race = u[uf::kRace];
        char t[64];
        std::snprintf(t, sizeof t, "%-14s", box_.unit_display_name(su).c_str());
        tr.draw(row, 0x40, 10, t);
        const int st = u[uf::kStatus];
        const char* stn = st >= 0 && st < 9 ? kStatus[st].c() : "";
        if (game_ == Game::FT2 && st >= 9 && st < 12) stn = kStatusFt2Extra[st - 9];
        tr.draw(row, 0xD0, 10, stn);
        // 막대는 글자 사각형의 오른쪽 끝에서 시작한다. 원본은 "HP"를 0x40, "MP"를 0x3B에 써서 두 막대의 시작을 맞춘다
        // (LAB_0041d190: FUN_0042fce0(…, 0x40, 0x1E, …) / (…, 0x3B, 0x32, …))
        const auto bar = [&](int x, int y, const char* label, int max_src_x, int max_src_y, int cur_src_x, int cur_src_y,
                             int maxv, int cur) {
          const Rect lr = tr.draw(row, x, y, label);
          const int rx = lr.x + lr.w, ry = lr.y + 2;
          if (!wall_ok_) return;
          row.blit(wall_.pixels, selected ? Rect{0xA0, 0xC0, 0x9A, 0x10} : Rect{0, 0xA0, 0x9A, 0x10}, rx, ry, 5);
          const int wm = std::min(maxv, 0x96), wc = std::min(cur, 0x96);
          if (wm > 0) row.blit(wall_.pixels, Rect{max_src_x, max_src_y, wm, 0x10}, rx + 2, ry, 5);
          if (wc > 0) row.blit(wall_.pixels, Rect{cur_src_x, cur_src_y, wc, 0x10}, rx + 2, ry, 5);
        };
        bar(0x40, 0x1E, "HP", 0, 0xC0, 0, 0xB0, u[uf::kMaxHp], u[uf::kHp]);
        bar(game_ == Game::FT2 ? 0x3B : 0x40, 0x32, "MP", 0xA0, 0xB0, 0xA0, 0xA0, u[uf::kMaxMp], u[uf::kMp]);
      }
      dst.blit(row, Rect{0, 0, r.w, 0x50}, r.x, r.y);
      return;
    }
    // 쪽 목록 줄 0x14: WALL.BMP (0, (줄 % 4)·0x14 [+0x50 고른 줄])
    Surface8 row(r.w, 0x14, 0);
    if (wall_ok_)
      row.blit(wall_.pixels, Rect{0, (index & 3) * 0x14 + (selected ? 0x50 : 0), std::min(r.w, 320), 0x14}, 0, 0);
    const UnitRec& u = state_.units[static_cast<size_t>(b.list_unit)];
    if (c.id == kSpare || c.id == kWeapon || c.id == kArmor || c.id == kEquip1 || c.id == kEquip2) {
      // 장비 칸은 항목 값이 아이템, 소지품은 칸 번호. 아이템 0(없음)은 소지품에서만 이름을 쓰지 않는다
      const int item = c.id == kSpare ? static_cast<uint16_t>(u[static_cast<size_t>(14 + v)]) : v;
      blit_icon(row, item_icon(item));
      if ((item != 0 || c.id != kSpare) && item >= 0 && item < static_cast<int>(tables_.items.size()))
        tr.draw(row, 0x18, 1, tables_.items[static_cast<size_t>(item)].name);
    } else if (c.id == kMagicHead || c.id == kItemHead) {
      tr.draw(row, 0x14, 2, (c.id == kMagicHead ? kMagicHeader : kItemHeader).c());
    } else if (c.id == kMagicList && v > 0 && v < static_cast<int>(tables_.magic.size())) {
      // 마법 그림 (FUN_00442561 → FUN_0043e955): 처음으로 0이 아닌 속성 k → k·2 + (값 < 1)
      const Magic& m = tables_.magic[static_cast<size_t>(v)];
      int icon = -1;
      for (int k = 0; k < 3; ++k) {
        const int e = m[static_cast<Magic::Col>(Magic::kElemFire + k)];
        if (e != 0) {
          icon = k * 2 + (e < 1 ? 1 : 0);
          break;
        }
      }
      if (icon >= 0 && wall_ok_) row.blit(wall_.pixels, Rect{icon * 16, 0xD0, 16, 16}, 2, 2, 5);
      tr.draw(row, 0x14, 1, m.name);
      char t[16];
      std::snprintf(t, sizeof t, "%4d", std::abs(static_cast<int>(m[Magic::kMpCost])));
      tr.draw(row, 0xC4, 1, t);
    } else if (c.id == kItemList && v >= 0 && v < 80) {
      const int item = state_.inventory[static_cast<size_t>(v * 2)];
      if (item > 0 && item < static_cast<int>(tables_.items.size())) {
        blit_icon(row, item_icon(item));
        tr.draw(row, 0x14, 1, tables_.items[static_cast<size_t>(item)].name);
        char t[16];
        std::snprintf(t, sizeof t, "%2d", state_.inventory[static_cast<size_t>(v * 2 + 1)]);
        tr.draw(row, 0xC4, 1, t);
      }
    }
    dst.blit(row, Rect{0, 0, r.w, 0x14}, r.x, r.y);
  };
  b.dialog.draw(screen, ui_, owner);
  tr.set(size, color, style);
}

}  // namespace ft
