// FT2 특수 명령 중 게임 진행 쪽 (backup/Ft.exe FUN_0043f1c0): 글 상자(FUN_00430750), 예/아니오(08),
// 보수·경험치 배분·레벨업(09, DIALOG 162 FUN_00440730, FUN_0041a4d0), 게임 끝(13), 아이템 습득(25),
// 전원 회복(28), 전투 결과 이벤트의 대상·공격자(29·2A·2B·2E), 돈(2C), CompleteFlag(37)
#include <algorithm>
#include <cstdio>

#include "game/event_scene.h"
#include "game/exetext.h"
#include "game/rules.h"
#include "game/state.h"

namespace ft {

namespace {
// DIALOG 162 컨트롤 (DAT_0044c2f8 막대, 0044c318 값, 0044c338 이름, 0044c358 얼굴)
constexpr int kExpBar[7] = {1104, 1105, 1106, 1107, 1111, 1112, 1113};
constexpr int kExpVal[7] = {1114, 1115, 1116, 1117, 1118, 1119, 1120};
constexpr int kExpName[7] = {1122, 1123, 1124, 1125, 1126, 1127, 1128};
constexpr int kExpFace[7] = {1121, 1129, 1130, 1131, 1132, 1133, 1134};
constexpr int kExpTotal = 1110, kExpEven = 1108, kExpBalance = 1109;

int bar_index(int id) {
  for (int i = 0; i < 7; ++i)
    if (kExpBar[i] == id) return i;
  return -1;
}
}  // namespace

// ---------------------------------------------------------------- 글 상자 차례

void EventScene::ft2_message(std::string text, const char* sound, int seconds) {
  std::string snd = sound ? sound : "";
  event_seq_.push_back([this, text = std::move(text), snd, seconds](uint32_t now) {
    if (!snd.empty() && sound_) sound_->sound(snd);  // FUN_0042fd30(0xF, 이름) → FUN_00408fa0
    event_banner_ = text;
    event_banner_until_ = seconds > 0 ? now + static_cast<uint32_t>(seconds) * 1000 : 0;  // 타이머 0x65
  });
}

void EventScene::event_seq_tick(uint32_t now) {
  if (event_banner_until_ != 0 && now >= event_banner_until_) {
    event_banner_.clear();
    event_banner_until_ = 0;
  }
  if (event_banner_.empty()) event_banner_until_ = 0;
  while (!event_seq_.empty() && event_banner_.empty() && !event_ui_open()) {
    auto step = std::move(event_seq_.front());
    event_seq_.pop_front();
    step(now);
  }
}

std::string EventScene::unit_name(const UnitRec& r) const {
  StageUnit u;
  u.id = r[uf::kId];
  u.race = r[uf::kRace];
  return box_.unit_display_name(u);
}

// ---------------------------------------------------------------- op 3B: 에피소드 제목

void EventScene::ft2_episode_title() {
  // FUN_004420b0: CG·비주얼 장면 중(DAT_00462610)이면 그림 면(DAT_0044a288), 아니면 글 면(DAT_004499d0)에 쓴다.
  // 지우는 것은 그 면을 지우는 다음 명령 (op 33 그림 닫기, 대화창 등)
  Surface8& dst = picture_ ? picture_screen_ : box_.layer();
  TextRenderer& tr = box_.text_renderer();
  const int size0 = tr.size(), color0 = tr.color(), style0 = tr.style();
  // (0x40, 0x78)에 "%d일째%s " (크기 0x2D, 색 0x1E, 스타일 3). %s는 이벤트 17이면 "(Judgement Day)"
  char day[64];
  std::snprintf(day, sizeof day, XS(0x00000000u, 0x0044C54Cu, 9), state_.event_no,
                state_.event_no == 0x11 ? "(Judgement Day)" : "");
  tr.set(0x2D, 0x1E, 3);
  tr.draw(dst, 0x40, 0x78, day);
  // 「이름」: 크기 = 0x276 / 이름 길이 (최대 0x3C). 빈 면(DAT_004499cc)에 그린 뒤 그 크기로 화면 가운데에 (color key)
  const int len = static_cast<int>(state_.episode.size());
  tr.set(len > 0 ? std::min(0x276 / len, 0x3C) : 0x3C, 0x1E, 3);
  Surface8 tmp(640, 480, 0);
  const Rect r = tr.draw(tmp, 0, 0, XS(0x004538DFu, 0x0044C3F0u, 2).c() + state_.episode + XS(0x00000000u, 0x0044C548u, 3).c());
  const int w = std::min(r.w, 640), h = std::min(r.h, 480);
  dst.blit(tmp, Rect{0, 0, w, h}, (0x280 - w) / 2, (0x1E0 - h) / 2, 0);
  tr.set(size0, color0, style0);
}

// ---------------------------------------------------------------- 08: 예/아니오

void EventScene::ft2_special_08(const EventCommand& c) {
  // FUN_00430020: '_' → ' ', '+'로 시작하면 작은 DIALOG 0xA3(그림 없음), 아니면 0x7E(bmp\what.bmp).
  // 글이 '*'로 시작하면 기본 단추가 예. 같음 = (돌려준 값 ≠ IDNO)
  std::string text = c.strs.empty() ? std::string() : c.strs[0];
  std::replace(text.begin(), text.end(), '_', ' ');
  int tmpl = 126;
  if (!text.empty() && text[0] == '+') {
    text.erase(0, 1);
    tmpl = 163;
  }
  load_ui_bitmaps();
  const w32::DialogTemplate* t = w32::find_dialog_template(tmpl);
  if (t) event_ui_.confirm.open(text, what_ok_ ? &what_icon_ : nullptr, *t);
  else event_ui_.confirm.open(text, what_ok_ ? &what_icon_ : nullptr);
  event_ui_.confirm_command = kConfirmYesNo;
  yesno_pending_ = true;
  if (c.flag_out) *c.flag_out = 0;
}

// ---------------------------------------------------------------- 09: 보수, 경험치 배분, 레벨업

void EventScene::ft2_special_09(const EventCommand& c) {
  const int gold = c.ints.size() > 0 ? c.ints[0] : 0;
  const int exp = c.ints.size() > 1 ? c.ints[1] : 0;
  if (gold != 0) {
    state_.money = std::clamp(state_.money + gold, 0, 999999);  // FUN_004199a0
    char buf[96];
    std::snprintf(buf, sizeof buf, XS(0x00000000u, 0x0044C4A0u, 20), gold);  // %dGold의 보수를 받다
    ft2_message(buf, "find", 0);
  }
  event_seq_.push_back([this, exp](uint32_t) { exp_open(exp); });
  event_seq_.push_back([this](uint32_t) { ft2_level_ups(); });
}

void EventScene::ft2_level_ups() {
  // 0번 칸부터 ID ≠ 0인 동안: 레벨 × 100 ≤ 경험치면 레벨 + 1, levelup 소리, "%s(은)는 레벨%d(으)로 올랐다!"(4초),
  // FUN_0041a4d0(유닛, 1, 1): 능력치(난수) + 마법 다시 채우기, 이 레벨에 배운 마법은 "%s(은)는 %s(을)를 기억했다!"(4초)
  export_units();
  for (size_t i = 0; i < 10 && state_.units[i][uf::kId] != 0; ++i) {
    UnitRec& u = state_.units[i];
    while (static_cast<int>(static_cast<uint16_t>(u[uf::kLevel])) * 100 <= u[uf::kExp]) {
      u[uf::kLevel] = static_cast<int16_t>(u[uf::kLevel] + 1);
      char buf[128];
      std::snprintf(buf, sizeof buf, XS(0x00000000u, 0x0044C480u, 29),
                    unit_name(u).c_str(), u[uf::kLevel]);
      ft2_message(buf, "levelup", 4);
      const size_t race = static_cast<uint16_t>(u[uf::kRace]);
      if (race < tables_.races.size()) level_up(u, tables_.races[race], &state_.rng);
      learn_magic(u, tables_, game_);
      if (u[uf::kAi] == 0) {
        const uint32_t bit = 1u << ((static_cast<uint8_t>(u[uf::kId]) - 1u) & 0x1F);
        for (const Magic& m : tables_.magic)
          if ((static_cast<uint16_t>(m[Magic::kUserMask]) & bit) && m[Magic::kLearnLevel] != 0 &&
              m[Magic::kLearnLevel] == u[uf::kLevel]) {
            std::snprintf(buf, sizeof buf, XS(0x00000000u, 0x0044A558u, 27),
                          unit_name(u).c_str(), m.name.c_str());  // DAT_0044a558
            ft2_message(buf, "levelup", 4);
          }
      }
    }
    if (units_[i]) set_record(*units_[i], u);
  }
}

// ---------------------------------------------------------------- DIALOG 162 경험치 배분

void EventScene::exp_open(int total) {
  // WM_INITDIALOG: 파티 수, 눈금 = max(눈금, 경험치 + 나눌 양), 파티 수만큼 막대·값·이름·얼굴을 보이고,
  // "경험치  %d", 0x455(밸런스 배분)를 보냄
  const w32::DialogTemplate* t = w32::find_dialog_template(162);
  if (!t) return;
  export_units();
  load_ui_bitmaps();
  exp_ = ExpDialog{};
  exp_.total = total;
  while (exp_.n < 7 && state_.units[static_cast<size_t>(exp_.n)][uf::kId] != 0) ++exp_.n;
  event_ui_.dialog.open(*t);
  w32::Dialog& d = event_ui_.dialog;
  for (int i = 0; i < exp_.n; ++i) {
    exp_scale_ = std::max(exp_scale_, state_.units[static_cast<size_t>(i)][uf::kExp] + total);
    for (int id : {kExpBar[i], kExpVal[i], kExpName[i], kExpFace[i]})
      if (w32::Dialog::Control* ctl = d.item(id)) ctl->visible = true;
    if (w32::Dialog::Control* bar = d.item(kExpBar[i])) bar->pad_focus = true;  // 엔진 추가: 패드 좌우로 조절
  }
  char buf[48];
  std::snprintf(buf, sizeof buf, XS(0x00000000u, 0x0044C4CCu, 10), total);  // 경험치  %d
  d.set_text(kExpTotal, buf);
  exp_balance();
}

void EventScene::exp_even() {
  // 0x454: 몫씩, 나머지는 앞 칸부터 1씩
  if (exp_.n <= 0) return;
  const int each = exp_.total / exp_.n;
  int rem = exp_.total - exp_.n * each;
  for (int i = 0; i < exp_.n; ++i) exp_.alloc[static_cast<size_t>(i)] = each;
  for (int i = 0; i < exp_.n && rem >= 1; ++i, --rem) ++exp_.alloc[static_cast<size_t>(i)];
}

void EventScene::exp_balance() {
  // 0x455: 경험치가 적은 순서로 세워, 낮은 쪽부터 다음 사람 높이까지 채우고 남으면 똑같이 나눔
  const int n = exp_.n;
  if (n <= 0) return;
  const auto xp = [&](int i) { return static_cast<int>(state_.units[static_cast<size_t>(i)][uf::kExp]); };
  std::array<int, 7> ord{};
  for (int i = 0; i < n; ++i) {
    exp_.alloc[static_cast<size_t>(i)] = 0;
    ord[static_cast<size_t>(i)] = i;
  }
  for (int i = 0; i < n - 1; ++i)
    for (int j = i; j < n; ++j) {
      const int a = ord[static_cast<size_t>(i)];
      if (xp(ord[static_cast<size_t>(j)]) < xp(a)) {
        ord[static_cast<size_t>(i)] = ord[static_cast<size_t>(j)];
        ord[static_cast<size_t>(j)] = a;
      }
    }
  int rem = exp_.total;
  for (int k = 1; k < n; ++k) {
    if (rem < 1) return;
    int d = xp(ord[static_cast<size_t>(k)]) - xp(ord[static_cast<size_t>(k - 1)]);
    if (rem / k <= d) d = rem / k;
    rem -= k * d;
    for (int m = 0; m < k; ++m) exp_.alloc[static_cast<size_t>(ord[static_cast<size_t>(m)])] += d;
    if (rem < k)
      for (int m = 0; m <= k && rem >= 1; ++m, --rem) ++exp_.alloc[static_cast<size_t>(ord[static_cast<size_t>(m)])];
  }
  if (rem > 0) {
    const int each = rem / n;
    rem -= each * n;
    for (int m = 0; m < n; ++m) exp_.alloc[static_cast<size_t>(ord[static_cast<size_t>(m)])] += each;
    for (int m = 0; m < n && rem >= 1; ++m, --rem) ++exp_.alloc[static_cast<size_t>(ord[static_cast<size_t>(m)])];
  }
}

void EventScene::exp_set(int bar, int target) {
  // WM_MOUSEMOVE (끄는 중): 목표까지 다른 막대에서 하나씩 (돌아가며) 옮긴다
  const int n = exp_.n;
  if (bar < 0 || bar >= n || n <= 1) return;
  target = std::clamp(target, 0, exp_.total);
  int& a = exp_.alloc[static_cast<size_t>(bar)];
  int j = 0;
  for (int guard = 0; a < target && guard < 1000000; ++guard) {
    if (j != bar && exp_.alloc[static_cast<size_t>(j)] > 0) {
      --exp_.alloc[static_cast<size_t>(j)];
      ++a;
    }
    j = (j + 1) % n;
  }
  for (int guard = 0; a > target && guard < 1000000; ++guard) {
    if (j != bar) {
      ++exp_.alloc[static_cast<size_t>(j)];
      --a;
    }
    j = (j + 1) % n;
  }
}

void EventScene::exp_event(w32::Dialog::Event ev) {
  if (ev.id == 1) {  // 결정: 경험치 += 배분, EndDialog
    for (int i = 0; i < exp_.n; ++i) {
      UnitRec& u = state_.units[static_cast<size_t>(i)];
      u[uf::kExp] = static_cast<int16_t>(u[uf::kExp] + exp_.alloc[static_cast<size_t>(i)]);
      if (units_[static_cast<size_t>(i)]) set_record(*units_[static_cast<size_t>(i)], u);
    }
    exp_.drag = -1;
    event_ui_.dialog.close();
    return;
  }
  if (ev.id == kExpEven) {
    exp_even();
    return;
  }
  if (ev.id == kExpBalance) {
    exp_balance();
    return;
  }
  const int bar = bar_index(ev.id);
  if (bar < 0) return;
  if (ev.code == w32::Dialog::kPadLeft || ev.code == w32::Dialog::kPadRight) {  // 엔진 추가: 패드로 5%씩
    const int step = std::max(1, exp_.total / 20);
    exp_set(bar, exp_.alloc[static_cast<size_t>(bar)] + (ev.code == w32::Dialog::kPadRight ? step : -step));
    return;
  }
  if (ev.code == w32::Dialog::kClicked) {  // BN_SETFOCUS → SetCapture: 누른 자리부터 끌기
    exp_.drag = bar;
    ui_mouse_move(event_ui_.mouse_x, event_ui_.mouse_y, true);
  }
}

void EventScene::ui_mouse_move(int x, int y, bool left_down) {
  UiLayer* L = ui_layer();
  if (!L) return;
  L->mouse_x = x;
  L->mouse_y = y;
  if (L != &event_ui_ || !event_ui_.dialog.active() || event_ui_.dialog.template_id() != 162) return;
  if (!left_down || exp_.drag < 0) {  // 단추를 떼면 끝 (WM_LBUTTONUP: ReleaseCapture)
    exp_.drag = -1;
    return;
  }
  const w32::Dialog::Control* c = event_ui_.dialog.item(kExpBar[exp_.drag]);
  if (!c || c->r.w <= 0 || exp_scale_ <= 0) return;
  const int cx = std::clamp(x - c->r.x, 0, c->r.w);
  const int xp = state_.units[static_cast<size_t>(exp_.drag)][uf::kExp];
  int v = cx * exp_scale_ / c->r.w;
  v = std::clamp(v, xp, xp + exp_.total);
  exp_set(exp_.drag, v - xp);
}

void EventScene::exp_draw(Surface8& screen) {
  // WM_DRAWITEM: 막대 = 색 7 바탕, (경험치 + 나눌 양) 0xFF, (경험치 + 배분) 0xF9, 경험치 0xFA (폭은 눈금 비율).
  // 값 = "%5d(+%d)" (배분 > 0) / "%5d". 얼굴 = WALL.BMP (칸 × 0x28, 0x100) 40×32 (key 5)
  w32::Dialog& d = event_ui_.dialog;
  char buf[32];
  for (int i = 0; i < exp_.n; ++i) {
    const int xp = state_.units[static_cast<size_t>(i)][uf::kExp];
    const int a = exp_.alloc[static_cast<size_t>(i)];
    if (a < 1) std::snprintf(buf, sizeof buf, "%5d", xp);
    else std::snprintf(buf, sizeof buf, "%5d(+%d)", xp + a, a);
    d.set_text(kExpVal[i], buf);
  }
  const auto owner = [&](Surface8& dst, const w32::Dialog::Control& c, int index, Rect r, bool) {
    if (index >= 0) return;
    const int bar = bar_index(c.id);
    if (bar >= 0) {
      const int xp = state_.units[static_cast<size_t>(bar)][uf::kExp];
      const int scale = std::max(exp_scale_, 1);
      dst.fill_rect(r, 7);
      const auto part = [&](int v, uint8_t col) {
        const int w = std::clamp(v * r.w / scale, 0, r.w);
        if (w > 0) dst.fill_rect(Rect{r.x, r.y, w, r.h}, col);
      };
      part(xp + exp_.total, 0xFF);
      part(xp + exp_.alloc[static_cast<size_t>(bar)], 0xF9);
      part(xp, 0xFA);
      return;
    }
    for (int i = 0; i < 7; ++i)
      if (kExpFace[i] == c.id && wall_ok_)
        dst.blit(wall_.pixels, Rect{i * 0x28, 0x100, 0x28, 0x20}, r.x, r.y, 5);
  };
  d.draw(screen, ui_, owner);
}

// ---------------------------------------------------------------- 29·2A·2B·2E

void EventScene::ft2_battle_unit_special(const EventCommand& c) {
  // DAT_004627d8 = 결과 이벤트의 대상, DAT_00462908 = 공격자 (FUN_00413fe0 단계 4). 전투 밖이면 할 일 없음
  export_units();
  const auto rec = [&](int slot) -> UnitRec* {
    return slot >= 0 && slot < 50 ? &state_.units[static_cast<size_t>(slot)] : nullptr;
  };
  UnitRec* tgt = rec(bevt_target_);
  UnitRec* act = rec(bevt_actor_);
  const auto sync = [&](int slot) {
    if (slot >= 0 && slot < 50 && units_[static_cast<size_t>(slot)]) {
      set_record(*units_[static_cast<size_t>(slot)], state_.units[static_cast<size_t>(slot)]);
      rebuild_sprite(*units_[static_cast<size_t>(slot)]);
    }
  };
  switch (c.sub) {
    case 0x29:  // 공격자가 아군(AI 0)이면 대상이 공격자를 본떠 바뀜 (종족·상태·능력치·종족 마법, HP는 최대 이하)
      if (tgt && act && (*act)[uf::kAi] == 0) {
        UnitRec& t = *tgt;
        const UnitRec& s = *act;
        t[uf::kRace] = s[uf::kRace];
        t[uf::kStatus] = s[uf::kStatus];
        t[uf::kDir] = static_cast<int16_t>(direction(unit_x(t), unit_y(t), unit_x(s), unit_y(s)));
        t[uf::kMaxHp] = s[uf::kMaxHp];
        t[uf::kHp] = std::min(t[uf::kHp], s[uf::kMaxHp]);
        t[uf::kMaxMp] = s[uf::kMaxMp];
        t[uf::kMp] = static_cast<int16_t>(t[uf::kMaxMp] / 2);
        for (int w = uf::kExp; w <= uf::kAgi; ++w) t[static_cast<size_t>(w)] = s[static_cast<size_t>(w)];
        const size_t race = static_cast<uint16_t>(t[uf::kRace]);
        if (race < tables_.races.size())
          for (int k = 0; k < 4; ++k)
            t[static_cast<size_t>(uf::kMagic0 + k)] = tables_.races[race][static_cast<Race::Col>(Race::kMagic1 + k)];
        sync(bevt_target_);
      }
      return;
    case 0x2A:  // 대상 종족 0x40
      if (tgt) {
        (*tgt)[uf::kRace] = 0x40;
        sync(bevt_target_);
      }
      return;
    case 0x2B: {  // 지정 유닛 기절 (MP 0, HP 0, 상태 1)
      Unit* u = c.ints.empty() ? nullptr : find_arg(c.ints[0]);
      if (!u) return;
      UnitRec r = record(*u);
      r[uf::kMp] = 0;
      r[uf::kHp] = 0;
      r[uf::kStatus] = 1;
      set_record(*u, r);
      rebuild_sprite(*u, false);  // DAT_004499bc = 1 (필드 모드)로 다시 만듦
      return;
    }
    case 0x2E: {  // 같음 = 지정 유닛이 공격자. 아니면 대상 HP 1, 상태 0
      Unit* u = c.ints.empty() ? nullptr : find_arg(c.ints[0]);
      if (!u) return;
      const bool is_actor = bevt_actor_ >= 0 && units_[static_cast<size_t>(bevt_actor_)].get() == u;
      if (c.flag_out) *c.flag_out = is_actor ? 1 : 0;
      if (!is_actor && tgt) {
        (*tgt)[uf::kHp] = 1;
        (*tgt)[uf::kStatus] = 0;
        if (units_[static_cast<size_t>(bevt_target_)]) set_record(*units_[static_cast<size_t>(bevt_target_)], *tgt);
      }
      return;
    }
    default:
      return;
  }
}

}  // namespace ft
