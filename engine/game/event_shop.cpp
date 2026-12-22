// 상점 (FT1 이벤트 op 31): DIALOG 150 '상점' (FUN_00431896)
//   → 사다: 종류 3(소모품)이면 DIALOG 151 '몇개 삽니까？' (FUN_004328e9), 아니면 DIALOG 152 '누구가 살까？' (FUN_00431fd1)
// 원본은 이벤트 안에서 DialogBoxParam으로 멈춘다. 엔진은 대화상자가 열려 있는 동안 VM이 명령을 실행하지 않는다 (modal_open)
#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include "game/event_scene.h"
#include "game/exetext.h"

namespace ft {

namespace {
constexpr int kHead = 1081;      // 0x439 머리 줄
constexpr int kList = 1082;      // 0x43A 상품
constexpr int kBuyFt1 = 2;       // 사다(&B) (IDCANCEL 번호지만 사다)
constexpr int kBuyFt2 = 8001;    // 0x1F41 사기(&B) (FT2 FUN_004410d0)
constexpr int kUnitList = 1079;  // 0x437 유니트 일람(&L) (FT2만): FUN_004041e0
constexpr int kExit = 1078;      // 0x436 그만두다(&R)
constexpr int kText = 1077;      // 0x435 설명
constexpr int kMoney = 1080;     // 0x438 소지금
// 151
constexpr int kCount = 1073;     // 0x431 개수 (스핀 1~99)
constexpr int kCountMsg = 1098;  // 0x44A "%s은 %d개 가지고 있습니다"
constexpr int kCountMoney = 1076, kCountSum = 1077;
// 152
constexpr int kWho = 1099;       // 0x44B 아군 목록
constexpr int kWhoItems = 1100;  // 0x44C 지금의 소지품
constexpr int kConfirmExit = 0x60000;

// FT2 DAT_0044c4f0 "명칭 (공백 34) 가격"
const ExeStr kHeaderFt2 = XS(0x00000000u, 0x0044C4F0u, 42);
// "명칭　　…　 가격"
const ExeStr kHeader =
    XS(0x004545D4u, 0x00000000u, 33);
}  // namespace

void EventScene::shop_open(const std::vector<int>& items) {
  const w32::DialogTemplate* t = w32::find_dialog_template(150);
  if (!t) return;
  load_ui_bitmaps();
  // 원본은 유닛 레코드가 하나뿐이다. 엔진은 이벤트 중 장면 유닛이 기준이라, 상점이 레코드(state_.units)를
  // 바꾸기 전에 장면을 내보내 두고, 바꾼 레코드는 장면에도 넣는다 (아니면 다음 내보내기에서 산 장비가 사라진다)
  if (!battle_) export_units();
  event_ui_ = UiLayer{};
  w32::Dialog& d = event_ui_.dialog;
  d.open(*t);
  // WM_INITDIALOG: 머리 줄, 상품 (10줄보다 적으면 0으로 채움), 첫 줄 고르기, 소지금
  shop_items_ = items;
  while (shop_items_.size() < 10) shop_items_.push_back(0);
  d.list_reset(kHead, 1);
  d.list_reset(kList, static_cast<int>(shop_items_.size()));
  d.item(kHead)->item_h = 0x14;
  d.item(kList)->item_h = 0x14;
  d.list_select(kList, 0);
  shop_event({kList, w32::Dialog::kSelChange});
}

int EventScene::shop_buy_id() const { return game_ == Game::FT2 ? kBuyFt2 : kBuyFt1; }

void EventScene::shop_refresh() {
  // 고른 줄을 그릴 때 (WM_DRAWITEM): DAT_004628bc, 설명, 사다 = 가격 ≤ 소지금. 그리고 소지금 칸
  w32::Dialog& d = event_ui_.dialog;
  const auto* c = d.item(kList);
  shop_item_ = c && c->sel >= 0 && c->sel < static_cast<int>(shop_items_.size()) ? shop_items_[static_cast<size_t>(c->sel)] : 0;
  d.set_text(kText, com_text(1, shop_item_));
  if (shop_item_ > 0 && shop_item_ < static_cast<int>(tables_.items.size()))
    d.item(shop_buy_id())->enabled =
        static_cast<uint16_t>(tables_.items[static_cast<size_t>(shop_item_)][Item::kPrice]) <= state_.money;
  else if (game_ == Game::FT2)
    d.item(kBuyFt2)->enabled = false;  // FT2: 빈 줄이면 사기를 끈다
  d.set_text(kMoney, std::to_string(state_.money));
}

void EventScene::shop_event(w32::Dialog::Event ev) {
  UiLayer& L = event_ui_;
  w32::Dialog& d = L.dialog;
  const int price = shop_item_ > 0 && shop_item_ < static_cast<int>(tables_.items.size())
                        ? static_cast<uint16_t>(tables_.items[static_cast<size_t>(shop_item_)][Item::kPrice])
                        : 0;
  if (L.sub.active()) {
    w32::Dialog& s = L.sub;
    if (s.template_id() == 151) {  // 몇개 삽니까？
      if (ev.id == kCount && ev.code == w32::Dialog::kChange) {
        // EN_CHANGE: 소지금, 금액 = 가격 × 개수 (100만 이상이면 "많이"), 사다 = 금액 ≤ 소지금
        const int n = std::atoi(s.item(kCount)->text.c_str());
        const int sum = price * n;
        s.set_text(kCountMoney, std::to_string(state_.money));
        if (game_ == Game::FT2 && (n < 1 || n > 9999 - item_count(state_, shop_item_))) {
          s.item(1)->enabled = false;  // FT2 FUN_00441e10: 1 ~ (9999 − 가진 개수)가 아니면 사기 끔, 금액은 그대로
          return;
        }
        s.set_text(kCountSum, sum < 1000000 ? std::to_string(sum) : std::string(XS(0x0045464Cu, 0x0044C51Cu, 4)));
        s.item(1)->enabled = sum <= state_.money;
      } else if (ev.id == 1) {  // 사다！: register, 소지품에 더하고 소지금 − 가격 × 개수
        const int n = std::atoi(s.item(kCount)->text.c_str());
        if (sound_) sound_->sound("register");
        give_item(state_, tables_, shop_item_, n);
        state_.money = std::clamp(state_.money - price * n, 0, 999999);
        s.close();
        shop_refresh();
      } else if (ev.id == 2) {
        s.close();
      }
      return;
    }
    if (s.template_id() == 152) {  // 누구가 살까？
      const auto* c = s.item(kWho);
      const int sel = c ? c->sel : -1;
      if (ev.id == kWho && ev.code == w32::Dialog::kSelChange) {
        // 사다 = 그 아군의 소지품 칸이 남았는지. 지금의 소지품: 무기·방구·장비1·2·소지품 이름을 줄마다
        s.item(1)->enabled = sel >= 0 && sel < static_cast<int>(shop_can_.size()) && shop_can_[static_cast<size_t>(sel)];
        std::string text;
        if (sel >= 0 && sel < static_cast<int>(shop_can_.size()) && state_.units[static_cast<size_t>(sel)][uf::kId] != 0) {
          const UnitRec& u = state_.units[static_cast<size_t>(sel)];
          for (int w : {10, 11, 12, 13, 14, 15, 16, 17}) {
            const int it = static_cast<uint16_t>(u[static_cast<size_t>(w)]);
            if (it == 0 || it >= static_cast<int>(tables_.items.size())) continue;
            text += tables_.items[static_cast<size_t>(it)].name + "\r\n";
          }
        }
        s.set_text(kWhoItems, text);
      } else if (ev.id == kWho && ev.code == w32::Dialog::kDblClk) {
        if (s.item(1)->enabled) shop_event({1, w32::Dialog::kClicked});
      } else if (ev.id == 1 && sel >= 0) {  // 사다！: register, 그 아군에게 1개, 소지금 − 가격
        if (sound_) sound_->sound("register");
        give_item_to(state_, tables_, state_.units[static_cast<size_t>(sel)], shop_item_, 1);
        if (!battle_ && units_[static_cast<size_t>(sel)])  // 장면 유닛 레코드에도 (위 shop_open 설명)
          set_record(*units_[static_cast<size_t>(sel)], state_.units[static_cast<size_t>(sel)]);
        state_.money = std::clamp(state_.money - price, 0, 999999);
        s.close();
        shop_refresh();
      } else if (ev.id == 2) {
        s.close();
      }
      return;
    }
    return;
  }
  if (ev.id == kList) {
    shop_refresh();
    if (ev.code == w32::Dialog::kDblClk && d.item(shop_buy_id())->enabled) shop_event({shop_buy_id(), w32::Dialog::kClicked});
    return;
  }
  if (game_ == Game::FT2 && ev.id == kUnitList) {  // 0x437: 유니트 일람 (상점은 그대로 두고 그 위에)
    shop_saved_ = d;
    shop_saved_open_ = true;
    battle_open_unit_list();
    return;
  }
  if (ev.id == shop_buy_id()) {
    if (shop_item_ <= 0 || state_.money < price) return;
    const int kind = tables_.items[static_cast<size_t>(shop_item_)][Item::kKind];
    if (kind == 3) {
      const w32::DialogTemplate* t = w32::find_dialog_template(151);
      if (!t) return;
      L.sub.open(*t);
      // 스핀 1~99 (FT2 FUN_00441e10: 1 ~ 9999 − 가진 개수)
      L.sub.set_spin(kCount, 1, game_ == Game::FT2 ? 9999 - item_count(state_, shop_item_) : 99, 1);
      char msg[128];
      std::snprintf(msg, sizeof msg,
                    game_ == Game::FT2
                        ? XS(0x00000000u, 0x0044C524u, 29)
                        : XS(0x00454630u, 0x00000000u, 25),
                    tables_.items[static_cast<size_t>(shop_item_)].name.c_str(), item_count(state_, shop_item_));
      L.sub.set_text(kCountMsg, msg);  // "%s은 %d개 가지고 있습니다"
      shop_event({kCount, w32::Dialog::kChange});
    } else {
      const w32::DialogTemplate* t = w32::find_dialog_template(152);
      if (!t) return;
      L.sub.open(*t);
      // 0칸부터 번호가 있는 동안 아군 (줄 값 = 칸 + 1), 9줄까지 0으로 채움. 소지품 칸(워드 14~17)이 남았는지
      shop_can_.clear();
      int n = 0;
      for (; n < 50 && state_.units[static_cast<size_t>(n)][uf::kId] != 0; ++n) {
        const UnitRec& u = state_.units[static_cast<size_t>(n)];
        int k = 0;
        while (k < 4 && u[static_cast<size_t>(14 + k)] != 0) ++k;
        // FT2 FUN_00441770: 상태 9(불가시)도 살 수 없음
        shop_can_.push_back(k < 4 && !(game_ == Game::FT2 && u[uf::kStatus] == 9) ? 1 : 0);
      }
      while (shop_can_.size() < 9) shop_can_.push_back(0);
      L.sub.list_reset(kWho, static_cast<int>(shop_can_.size()));
      L.sub.item(kWho)->item_h = 0x14;
      L.sub.list_select(kWho, 0);
      shop_event({kWho, w32::Dialog::kSelChange});
    }
    return;
  }
  if (ev.id == kExit) {  // "상점을 나갑니까?" (FT2 "가게를 나갑니까?") 예 = 닫기
    L.confirm.open(game_ == Game::FT2 ? XS(0x00000000u, 0x0044C4D8u, 16).c()
                                      : XS(0x004545FCu, 0x00000000u, 16).c(),
                   what_ok_ ? &what_icon_ : nullptr);
    L.confirm_command = kConfirmExit;
  }
}

void EventScene::shop_draw(Surface8& screen) {
  UiLayer& L = event_ui_;
  TextRenderer& tr = box_.text_renderer();
  const int size = tr.size(), color = tr.color(), style = tr.style();
  const auto bg = [&](Surface8& row, int index, bool selected) {
    if (!wall_ok_) return;
    const Rect src{0, (index & 3) * 0x14 + (selected ? 0x50 : 0), 0x140, 0x14};
    row.blit(wall_.pixels, src, 0, 0);
    row.blit(wall_.pixels, src, 0x140, 0);
  };
  const auto item_icon = [&](int item) {  // FUN_00440811
    const Item& it = tables_.items[static_cast<size_t>(item)];
    if (it[Item::kKind] == 0) {
      int k = 0;
      const int kmax = game_ == Game::FT2 ? 8 : 9;  // FT2 FUN_0041b150
      while (k < kmax && !((1 << k) & static_cast<uint16_t>(it[Item::kEquipMask]))) ++k;
      return k;
    }
    if (it[Item::kKind] == 1) return 9;
    return it[Item::kC15] + 9;
  };
  const auto owner = [&](Surface8& dst, const w32::Dialog::Control& c, int index, Rect r, bool selected) {
    if (index < 0) return;
    Surface8 row(640, 0x14, 0);
    if (c.id == kHead) {  // 머리 줄: (0x28, 2) "명칭 … 가격"
      bg(row, index, false);
      tr.set(0x10, 0x10, 0);
      tr.draw(row, 0x28, 2, (game_ == Game::FT2 ? kHeaderFt2 : kHeader).c());
    } else if (c.id == kList) {  // 상품: 그림 (0xC, 2), 이름 (0x28, 1), 가격 "%6d" (0x108, 1)
      bg(row, index, selected);
      const int item = index < static_cast<int>(shop_items_.size()) ? shop_items_[static_cast<size_t>(index)] : 0;
      if (item > 0 && item < static_cast<int>(tables_.items.size())) {
        const int icon = item_icon(item);
        if (wall_ok_) row.blit(wall_.pixels, Rect{(icon % 20) * 16, (icon / 20) * 16 + 0xE0, 16, 16}, 0xC, 2, 5);
        tr.set(0x10, 0x10, 0);
        tr.draw(row, 0x28, 1, tables_.items[static_cast<size_t>(item)].name);
        char t[16];
        std::snprintf(t, sizeof t, "%6d", static_cast<uint16_t>(tables_.items[static_cast<size_t>(item)][Item::kPrice]));
        tr.draw(row, 0x108, 1, t);
      }
    } else if (c.id == kWho) {  // 아군: 이름 (8, 1), 소지품 칸이 없으면 색 0x19
      bg(row, index, selected);
      if (index < static_cast<int>(shop_can_.size()) && state_.units[static_cast<size_t>(index)][uf::kId] != 0) {
        const UnitRec& u = state_.units[static_cast<size_t>(index)];
        StageUnit su;
        su.id = u[uf::kId];
        su.race = u[uf::kRace];
        tr.set(0x10, shop_can_[static_cast<size_t>(index)] ? 0x10 : 0x19, 0);
        tr.draw(row, 8, 1, box_.unit_display_name(su));
      }
    } else {
      return;
    }
    dst.blit(row, Rect{0, 0, std::min(r.w, 640), 0x14}, r.x, r.y);
  };
  L.dialog.draw(screen, ui_, owner);
  if (L.sub.active()) L.sub.draw(screen, ui_, owner);
  L.confirm.draw(screen, ui_);
  tr.set(size, color, style);
}

}  // namespace ft
