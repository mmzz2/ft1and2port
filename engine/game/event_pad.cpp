// 게임패드 입력 (docs/UI_PLAN.md "게임패드"). 원본에는 없는 엔진 추가 기능이다.
// 버튼은 원본의 마우스·키보드 동작으로 바꿔 부른다 (클릭·오른쪽 클릭·메뉴 명령·Win32 메뉴/대화상자 키 조작).
//
//   이벤트·스테이지 제목: A / B = 클릭
//   확인 창: 좌우 = 예/아니오 포커스, A = 포커스 단추, B = 아니오
//   팝업 메뉴: 위아래 = 항목, 오른쪽 = 하위 메뉴, 왼쪽 = 하위 메뉴 닫기, A = 결정, B = 닫기 (마법 확인 메뉴면 취소)
//   대화상자: 방향 = 포커스 (목록 위아래 = 항목, 탭 좌우 = 쪽, 스핀 위아래 = 값), A = 누름, B = 취소 단추, L/R = 탭
//   전체 지도: 방향 = 십자선, A = 그 자리로 (닫힘), B / X = 닫기
//   글 상자·결과 표시: A / B = 닫기
//   전투 맵: 방향 = 칸 커서 (위 = −y, 오른쪽 = +x, 아래 = +y, 왼쪽 = −x: 방향 지정 키와 같음. 방향 지정 단계면 방향),
//            A = 왼쪽 클릭, B = 오른쪽 클릭, X = 전체 지도, Y = 커서 위 유닛 정보 (아군 유니트 일람, 적 정보 창),
//            L / R = 이전·다음 아군으로 커서, START = 턴 종료
#include <algorithm>

#include "game/event_scene.h"

namespace ft {

namespace {
bool is_dir(EventScene::Pad p) {
  return p == EventScene::Pad::Up || p == EventScene::Pad::Down || p == EventScene::Pad::Left ||
         p == EventScene::Pad::Right;
}
void dir_delta(EventScene::Pad p, int& dx, int& dy) {
  dx = p == EventScene::Pad::Right ? 1 : p == EventScene::Pad::Left ? -1 : 0;
  dy = p == EventScene::Pad::Down ? 1 : p == EventScene::Pad::Up ? -1 : 0;
}
}  // namespace

void EventScene::apply_cheats() {
  // 엔진 추가 치트는 디버그 모드인 동안만 (켜짐 여부는 설정에 남는다)
  if (!battle_ || !battle_->map) return;
  battle_->map->cheat_move2 = debug_ && settings_.cheat_move2;
  battle_->map->cheat_exp4 = debug_ && settings_.cheat_exp4;
}

void EventScene::pad(Pad p) {
  if (town_.active && !title_) {  // FT2 마을
    pad_town(p);
    return;
  }
  if (p == Pad::LR) {  // L+R: 제목 화면이면 클리어 보너스 (원본 Shift). 디버그 모드는 늘 켜져 있어 전투에서는 없음
    if (title_ && !battle_) clear_bonus_open();
    return;
  }
  if (event_ui_open() || (title_ && !battle_)) {  // 제목 화면·이벤트 대화상자(상점)
    UiLayer& L = *ui_layer();
    if (L.menus.active()) {
      // FT2 상점에서 연 유니트 일람의 장비 팝업 메뉴 (전투·마을과 같이 메뉴가 먼저). 전에는 대화상자로 가서
      // 메뉴가 뜬 채 아래 방향이 장비 칸 사이를 옮겨 다녔다 (2차 플레이 테스트 13번)
      if (p == Pad::Up) L.menus.key_move(-1);
      else if (p == Pad::Down) L.menus.key_move(1);
      else if (p == Pad::Right) L.menus.key_right();
      else if (p == Pad::Left) L.menus.key_left();
      else if (p == Pad::A) {
        const int cmd = L.menus.key_enter();
        if (cmd > 0) {
          L.menus.close();
          const int kind = L.menu_kind;
          L.menu_kind = 0;
          if (kind == 4) unit_list_menu_command(cmd);
        }
      } else if (p == Pad::B) {
        if (L.menus.key_cancel()) L.menu_kind = 0;
      }
      return;
    }
    if (L.confirm.active()) {
      if (p == Pad::Left || p == Pad::Right) L.confirm.focus_toggle();
      else if (p == Pad::A) battle_dialog_button(L.confirm.focus());
      else if (p == Pad::B) battle_dialog_button(7);
    } else if (L.dialog.active()) {
      pad_dialog(p);
    }
    return;
  }
  if (!battle_ || vm_.state() == EventVM::State::Running || stage_title_) {
    // 이벤트 중 (전투 밖 포함): 클릭 대기를 푼다
    if (p == Pad::A || p == Pad::B) click();
    return;
  }
  pad_battle(p);
}

bool EventScene::battle_pad_cursor(int& x, int& y) const {
  if (!battle_ || battle_->pad_x < 0) return false;
  x = battle_->pad_x;
  y = battle_->pad_y;
  return true;
}

void EventScene::pad_battle(Pad p) {
  Battle& b = *battle_;
  if (b.confirm.active()) {
    if (p == Pad::Left || p == Pad::Right) b.confirm.focus_toggle();
    else if (p == Pad::A) battle_dialog_button(b.confirm.focus());
    else if (p == Pad::B) battle_dialog_button(7);
    return;
  }
  if (b.menus.active()) {
    if (p == Pad::Up) b.menus.key_move(-1);
    else if (p == Pad::Down) b.menus.key_move(1);
    else if (p == Pad::Right) b.menus.key_right();
    else if (p == Pad::Left) b.menus.key_left();
    else if (p == Pad::A) {
      const int cmd = b.menus.key_enter();
      if (cmd > 0) battle_menu_command(cmd);
    } else if (p == Pad::B) {
      if (b.menus.key_cancel()) {
        if (b.menu_kind == 3) battle_menu_command(0x9C59);  // 마법 확인 메뉴: 취소하다(40025)
        else b.menu_kind = 0;
      }
    }
    return;
  }
  if (b.satellite) {
    const Rect& r = b.satellite_rect;
    if (!b.sat_pad) {  // 처음: 지금 화면 가운데
      const MapImage& img = field_.map_image();
      b.sat_x = r.x + (scroll_x_ + 0x140) * r.w / std::max(1, img.pixels.width());
      b.sat_y = r.y + (scroll_y_ + 0xF0) * r.h / std::max(1, img.pixels.height());
      b.sat_pad = true;
    }
    if (is_dir(p)) {
      int dx, dy;
      dir_delta(p, dx, dy);
      b.sat_x = std::clamp(b.sat_x + dx * 8, r.x, r.x + r.w - 1);
      b.sat_y = std::clamp(b.sat_y + dy * 8, r.y, r.y + r.h - 1);
    } else if (p == Pad::A) {
      b.sat_pad = false;
      battle_mouse(b.sat_x, b.sat_y, false);
    } else if (p == Pad::B || p == Pad::X) {
      b.sat_pad = false;
      battle_command(40030);
    }
    return;
  }
  if (b.dialog.active()) {
    pad_dialog(p);
    return;
  }
  if (!b.banner.empty() || b.result.active) {  // 글 상자·결과 표시 (클릭으로 닫힘)
    if (p == Pad::A || p == Pad::B) {
      if (!b.banner.empty()) b.banner.clear();
      else battle_dismiss();
    }
    return;
  }
  if (!battle_input_ready()) return;
  if (b.pad_x < 0 && !pad_cursor_init()) return;
  b.pad_cursor_on = true;
  // 마우스로 다른 칸을 가리켰으면 거기서부터
  if (b.hover && (b.hover_x != b.pad_x || b.hover_y != b.pad_y)) {
    b.pad_x = b.hover_x;
    b.pad_y = b.hover_y;
  }
  if (is_dir(p)) {
    int dx, dy;
    dir_delta(p, dx, dy);
    if (b.stage == 2) {  // 방향 지정: 0 = s(+y), 1 = e(+x), 2 = w(−x), 3 = n(−y)
      battle_key_dir(dy > 0 ? 0 : dx > 0 ? 1 : dx < 0 ? 2 : 3);
      return;
    }
    // 위 = −y, 오른쪽 = +x, 아래 = +y, 왼쪽 = −x
    // 막힌 칸(나무·강 등, flag_a/flag_b)은 건너뛰고 같은 방향의 가장 가까운 칸으로 (엔진 추가).
    // 맵 끝까지 없으면 움직이지 않는다
    const int sx = p == Pad::Right ? 1 : p == Pad::Left ? -1 : 0;
    const int sy = p == Pad::Down ? 1 : p == Pad::Up ? -1 : 0;
    for (int k = 1; k < 128; ++k) {
      const int nx = b.pad_x + sx * k, ny = b.pad_y + sy * k;
      const MapCell* c = field_.map().cell(nx, ny);
      if (!c) return;  // 맵 밖
      if (c->flag_a != 0 || c->flag_b != 0) continue;
      pad_cursor_to(nx, ny);
      return;
    }
    return;
  }
  switch (p) {
    case Pad::A:
      pad_click(false);
      return;
    case Pad::B:
      pad_click(true);
      return;
    case Pad::X:
      battle_command(40030);
      return;
    case Pad::Start:
      battle_command(0x9C49);
      return;
    case Pad::Select:  // 엔진 추가: 디버그 모드에서 턴 회복 (메뉴 40026, 원본 Ctrl+Z)
      if (debug_ && b.stage == 0) battle_command(40026);
      return;
    case Pad::Y: {
      if (b.stage != 0) return;
      const int s = b.map->unit_at(b.pad_x, b.pad_y);
      if (s < 0) return;
      const UnitRec& u = state_.units[static_cast<size_t>(s)];
      if (u[uf::kAi] == 0) battle_open_unit_list(s);
      else if (u[uf::kAi] != 7) battle_open_unit_info(s);
      return;
    }
    case Pad::L:
    case Pad::R: {
      // 아군(0~9칸, 등장한 유닛) 차례로. 이벤트가 숨긴 아군(특수 0F/05는 그림만 끄고 상태는 그대로, 예: 3장
      // 훔쳐보기 뒤 전투의 카린·아리스는 적 18·19로 따로 나옴)과 FT2 상태 9(불가시)는 뺀다
      std::vector<int> allies;
      for (int i = 0; i < 10; ++i)
        if (pad_ally(i)) allies.push_back(i);
      if (allies.empty()) return;
      const int cur = b.map->unit_at(b.pad_x, b.pad_y);
      int k = -1;
      for (size_t i = 0; i < allies.size(); ++i)
        if (allies[i] == cur) k = static_cast<int>(i);
      const int n = static_cast<int>(allies.size());
      k = k < 0 ? (p == Pad::R ? 0 : n - 1) : (k + (p == Pad::R ? 1 : -1) + n) % n;
      const UnitRec& u = state_.units[static_cast<size_t>(allies[static_cast<size_t>(k)])];
      pad_cursor_to(unit_x(u), unit_y(u));
      return;
    }
    default:
      return;
  }
}

void EventScene::pad_dialog(Pad p) {
  UiLayer& b = *ui_layer();
  w32::Dialog& d = b.top();
  if (is_dir(p)) {
    int dx, dy;
    dir_delta(p, dx, dy);
    battle_dialog_event(d.pad_dir(dx, dy));
    return;
  }
  if (p == Pad::A) {
    battle_dialog_event(d.pad_activate());
    return;
  }
  if (p == Pad::B) {
    battle_dialog_cancel();
    return;
  }
  if (p == Pad::L || p == Pad::R) {
    for (const auto& c : d.controls())
      if (c.kind == w32::Dialog::Kind::Tab) {
        battle_dialog_tab(c.tab + (p == Pad::R ? 1 : -1));
        return;
      }
  }
}

bool EventScene::pad_ally(int i) const {
  // 게임패드 커서가 갈 아군 칸: 등장한 아군(AI 0)에서 숨김(FT1 상태 10, FT2 상태 9)과 그림이 꺼진 유닛은 뺀다.
  // 3장 훔쳐보기 뒤 전투의 카린·아리스 아군 칸은 상태 9·(0, 0)이라, 처음 커서·L/R이 맵 밖으로 갔다 (3차 3·8번)
  const UnitRec& u = state_.units[static_cast<size_t>(i)];
  if (u[uf::kId] == 0 || u[uf::kAi] != 0 || u[uf::kStatus] == 10) return false;
  if (game_ == Game::FT2 && u[uf::kStatus] == 9) return false;
  return units_[static_cast<size_t>(i)] && units_[static_cast<size_t>(i)]->main_visible;
}

bool EventScene::pad_cursor_init() {
  // 처음: 고른 유닛, 없으면 첫 아군
  Battle& b = *battle_;
  int s = b.sel;
  for (int i = 0; s < 0 && i < 10; ++i)
    if (pad_ally(i)) s = i;
  if (s < 0) return false;
  const UnitRec& u = state_.units[static_cast<size_t>(s)];
  pad_cursor_to(unit_x(u), unit_y(u));
  return true;
}

void EventScene::pad_cursor_to(int x, int y) {
  Battle& b = *battle_;
  b.pad_x = x;
  b.pad_y = y;
  int sx, sy;
  cell_screen(x, y, sx, sy);
  if (sx < 0x40 || sx > 0x240 || sy < 0x40 || sy > 0x1A0) {  // 화면 가장자리 가까우면 커서 칸을 가운데로
    int mx, my;
    cell_pos(x, y, mx, my);
    set_center(mx, my);
    cell_screen(x, y, sx, sy);
  }
  force_cell_ = true;
  force_x_ = x;
  force_y_ = y;
  battle_hover(sx, sy);
  force_cell_ = false;
  b.pad_cursor_on = true;
}

void EventScene::pad_click(bool right) {
  Battle& b = *battle_;
  int sx, sy;
  cell_screen(b.pad_x, b.pad_y, sx, sy);
  force_cell_ = true;
  force_x_ = b.pad_x;
  force_y_ = b.pad_y;
  if (b.stage == 2 && !right) {
    // 방향 지정 확정: battle_mouse는 먼저 가리키기(battle_hover)를 해 마우스 위치로 방향을 다시 고르므로
    // (커서가 유닛 칸이라 늘 같은 방향이 됨) 패드로 고른 방향을 그대로 두고 클릭만 한다
    battle_click(std::clamp(sx, 0, 639), std::clamp(sy, 0, 479));
    force_cell_ = false;
    return;
  }
  if (battle_swap_buttons()) right = !right;  // 클릭 바꾸기 설정은 마우스에만 (battle_mouse가 다시 바꾸므로 미리 반대로)
  battle_mouse(std::clamp(sx, 0, 639), std::clamp(sy, 0, 479), right);
  force_cell_ = false;
  // 끌기는 패드에서 쓰지 않는다 (왼쪽 클릭이 행동이 안 되면 끌기가 시작됨)
  if (b.dragging) b.dragging = false;
}

}  // namespace ft
