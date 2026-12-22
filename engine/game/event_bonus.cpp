// 클리어 보너스: 엔딩(특수 37)이 남긴 CompleteFlag가 있으면
//   시작 때 Shift를 누르고 있으면 소지금 +20000과 스테이지 선택(DIALOG 124) → 고른 스테이지의 시작 라벨
//     FT1 FUN_00434a5f, 50스테이지, begin / FT2 WinMain FUN_0040d1e0 + LAB_0040cc60, 17스테이지, fraud (FUN_0043cfb0)
//   전투 메뉴(FT2는 마을 팝업에도) 끝에 "BGM 선택(&B)" (명령 0x6B) → DIALOG 160
//     FT1 FUN_0041212d 26곡 / FT2 LAB_00403f60 25곡 (같은 처리, 목록만 다름)
//   FT2의 DIALOG 147 "음악선택"(MIDI·CD-DA)은 리소스에만 있고 원본 코드가 열지 않는다
#include "game/event_scene.h"
#include "game/exetext.h"

namespace ft {

namespace {

// kStageList (0x454760)
const ExeStr kStageList[50] = {
    XS(0x00454828u, 0x00000000u, 14),  // 01
    XS(0x00454838u, 0x00000000u, 18),  // 02
    XS(0x0045484Cu, 0x00000000u, 14),  // 03
    XS(0x0045485Cu, 0x00000000u, 18),  // 04
    XS(0x00454870u, 0x00000000u, 21),  // 05
    XS(0x00454888u, 0x00000000u, 17),  // 06
    XS(0x0045489Cu, 0x00000000u, 23),  // 07
    XS(0x004548B4u, 0x00000000u, 18),  // 08
    XS(0x004548C8u, 0x00000000u, 12),  // 09
    XS(0x004548D8u, 0x00000000u, 16),  // 10
    XS(0x004548ECu, 0x00000000u, 16),  // 11
    XS(0x00454900u, 0x00000000u, 20),  // 12
    XS(0x00454918u, 0x00000000u, 21),  // 13
    XS(0x00454930u, 0x00000000u, 20),  // 14
    XS(0x00454948u, 0x00000000u, 18),  // 15
    XS(0x0045495Cu, 0x00000000u, 18),  // 16
    XS(0x00454970u, 0x00000000u, 18),  // 17
    XS(0x00454984u, 0x00000000u, 23),  // 18
    XS(0x0045499Cu, 0x00000000u, 23),  // 19
    XS(0x004549B4u, 0x00000000u, 20),  // 20
    XS(0x004549CCu, 0x00000000u, 12),  // 21
    XS(0x004549DCu, 0x00000000u, 14),  // 22
    XS(0x004549ECu, 0x00000000u, 20),  // 23
    XS(0x00454A04u, 0x00000000u, 14),  // 24
    XS(0x00454A14u, 0x00000000u, 22),  // 25
    XS(0x00454A2Cu, 0x00000000u, 14),  // 26
    XS(0x00454A3Cu, 0x00000000u, 14),  // 27
    XS(0x00454A4Cu, 0x00000000u, 16),  // 28
    XS(0x00454A60u, 0x00000000u, 17),  // 29
    XS(0x00454A74u, 0x00000000u, 16),  // 30
    XS(0x00454A88u, 0x00000000u, 16),  // 31
    XS(0x00454A9Cu, 0x00000000u, 16),  // 32
    XS(0x00454AB0u, 0x00000000u, 16),  // 33
    XS(0x00454AC4u, 0x00000000u, 16),  // 34
    XS(0x00454AD8u, 0x00000000u, 16),  // 35
    XS(0x00454AECu, 0x00000000u, 16),  // 36
    XS(0x00454B00u, 0x00000000u, 16),  // 37
    XS(0x00454B14u, 0x00000000u, 16),  // 38
    XS(0x00454B28u, 0x00000000u, 17),  // 39
    XS(0x00454B3Cu, 0x00000000u, 17),  // 40
    XS(0x00454B50u, 0x00000000u, 17),  // 41
    XS(0x00454B64u, 0x00000000u, 17),  // 42
    XS(0x00454B78u, 0x00000000u, 17),  // 43
    XS(0x00454B8Cu, 0x00000000u, 17),  // 44
    XS(0x00454BA0u, 0x00000000u, 17),  // 45
    XS(0x00454BB4u, 0x00000000u, 17),  // 46
    XS(0x00454BC8u, 0x00000000u, 17),  // 47
    XS(0x00454BDCu, 0x00000000u, 17),  // 48
    XS(0x00454BF0u, 0x00000000u, 17),  // 49
    XS(0x00454C04u, 0x00000000u, 16),  // 50
};
// kBgmList (0x452AD8)
const ExeStr kBgmList[26] = {
    "00:Farland Tactics",  // 00
    XS(0x00452B54u, 0x00000000u, 16),  // 01
    XS(0x00452B68u, 0x00000000u, 16),  // 02
    XS(0x00452B7Cu, 0x00000000u, 14),  // 03
    XS(0x00452B8Cu, 0x00000000u, 16),  // 04
    XS(0x00452BA0u, 0x00000000u, 7),  // 05
    XS(0x00452BA8u, 0x00000000u, 20),  // 06
    XS(0x00452BC0u, 0x00000000u, 20),  // 07
    XS(0x00452BD8u, 0x00000000u, 12),  // 08
    XS(0x00452BE8u, 0x00000000u, 16),  // 09
    XS(0x00452BFCu, 0x00000000u, 12),  // 10
    XS(0x00452C0Cu, 0x00000000u, 12),  // 11
    XS(0x00452C1Cu, 0x00000000u, 19),  // 12
    XS(0x00452C30u, 0x00000000u, 14),  // 13
    XS(0x00452C40u, 0x00000000u, 7),  // 14
    XS(0x00452C48u, 0x00000000u, 23),  // 15
    XS(0x00452C60u, 0x00000000u, 22),  // 16
    XS(0x00452C78u, 0x00000000u, 7),  // 17
    XS(0x00452C80u, 0x00000000u, 7),  // 18
    XS(0x00452C88u, 0x00000000u, 14),  // 19
    XS(0x00452C98u, 0x00000000u, 14),  // 20
    XS(0x00452CA8u, 0x00000000u, 14),  // 21
    XS(0x00452CB8u, 0x00000000u, 14),  // 22
    XS(0x00452CC8u, 0x00000000u, 21),  // 23
    XS(0x00452CE0u, 0x00000000u, 27),  // 24
    XS(0x00452CFCu, 0x00000000u, 7),  // 25
};

// kStageList2 (0x449A08, FT2)
const ExeStr kStageList2[17] = {
    XS(0x00000000u, 0x004499A4u, 17),  // 01
    XS(0x00000000u, 0x00449990u, 16),  // 02
    XS(0x00000000u, 0x00449980u, 14),  // 03
    XS(0x00000000u, 0x00449968u, 20),  // 04
    XS(0x00000000u, 0x00449954u, 16),  // 05
    XS(0x00000000u, 0x00449940u, 17),  // 06
    XS(0x00000000u, 0x00449930u, 14),  // 07
    XS(0x00000000u, 0x0044991Cu, 17),  // 08
    XS(0x00000000u, 0x00449904u, 22),  // 09
    XS(0x00000000u, 0x004498E8u, 26),  // 10
    XS(0x00000000u, 0x004498D4u, 16),  // 11
    XS(0x00000000u, 0x004498C0u, 17),  // 12
    XS(0x00000000u, 0x004498B0u, 14),  // 13
    XS(0x00000000u, 0x004498A0u, 14),  // 14
    XS(0x00000000u, 0x00449894u, 9),  // 15
    XS(0x00000000u, 0x00449880u, 17),  // 16
    XS(0x00000000u, 0x00449868u, 21),  // 17
};
// kBgmList2 (0x449290, FT2)
const ExeStr kBgmList2[25] = {
    XS(0x00000000u, 0x004491FCu, 9),  // 00
    XS(0x00000000u, 0x004491E4u, 20),  // 01
    XS(0x00000000u, 0x004491C8u, 26),  // 02
    "03:Oh My God!",  // 03:Oh My God!
    XS(0x00000000u, 0x004491A4u, 16),  // 04
    XS(0x00000000u, 0x0044919Cu, 7),  // 05
    XS(0x00000000u, 0x00449180u, 25),  // 06
    "07:What's PAPA!?",  // 07
    XS(0x00000000u, 0x00449158u, 19),  // 08
    XS(0x00000000u, 0x00449144u, 16),  // 09
    XS(0x00000000u, 0x00449134u, 14),  // 10
    XS(0x00000000u, 0x00449120u, 19),  // 11
    XS(0x00000000u, 0x0044910Cu, 16),  // 12
    XS(0x00000000u, 0x004490F8u, 18),  // 13
    XS(0x00000000u, 0x004490E8u, 15),  // 14
    XS(0x00000000u, 0x004490D4u, 19),  // 15
    XS(0x00000000u, 0x004490C0u, 19),  // 16
    XS(0x00000000u, 0x004490ACu, 18),  // 17
    XS(0x00000000u, 0x00449098u, 16),  // 18
    XS(0x00000000u, 0x00449084u, 16),  // 19
    XS(0x00000000u, 0x00449070u, 19),  // 20
    XS(0x00000000u, 0x0044905Cu, 17),  // 21
    XS(0x00000000u, 0x00449048u, 17),  // 22
    XS(0x00000000u, 0x00449030u, 21),  // 23
    XS(0x00000000u, 0x00449020u, 14),  // 24
};

constexpr int kStageListId = 0x41B;  // DIALOG 124 목록
constexpr int kBgmListId = 0x44D;    // DIALOG 160 목록

}  // namespace

bool EventScene::clear_bonus_open() {
  // 엔진: 원본은 프로그램 시작 때(제목 화면 전) Shift를 누르고 있으면 연다. 엔진은 제목 화면에서 Shift / 게임패드 L+R
  if (!title_ || !settings_.complete_flag) return false;
  const w32::DialogTemplate* t = w32::find_dialog_template(124);
  if (!t) return false;
  title_ui_.confirm.close();
  w32::Dialog& d = title_ui_.dialog;
  d.open(*t);  // 불러오기 대화상자(143) 대신
  // WM_INITDIALOG: LB_RESETCONTENT, 50줄 LB_ADDSTRING, LB_SETCURSEL(0)? (0x186 wParam 0)
  if (game_ == Game::FT2)
    d.list_set(kStageListId, std::vector<std::string>(std::begin(kStageList2), std::end(kStageList2)));
  else
    d.list_set(kStageListId, std::vector<std::string>(std::begin(kStageList), std::end(kStageList)));
  d.list_select(kStageListId, 0);
  return true;
}

void EventScene::clear_bonus_event(w32::Dialog::Event ev) {
  w32::Dialog& d = title_ui_.dialog;
  if (ev.id == kStageListId && (ev.code == w32::Dialog::kSelChange || ev.code == w32::Dialog::kDblClk)) {
    // LB_GETTEXT의 앞 두 글자: 스테이지 = (c0 − '0') × 10 + (c1 − '0')
    const w32::Dialog::Control* c = d.item(kStageListId);
    if (c && c->sel >= 0 && c->sel < static_cast<int>(c->strings.size())) {
      const std::string& s = c->strings[static_cast<size_t>(c->sel)];
      if (s.size() >= 2) bonus_stage_ = (s[1] - '0') + ((s[0] * 5 - 0xF0) * 2);
    }
    if (ev.code == w32::Dialog::kDblClk) clear_bonus_event({1, w32::Dialog::kClicked});
    return;
  }
  if (ev.id == 1) {  // EndDialog(DAT_00454758): 소지금 +20000, 이벤트 번호 = 고른 스테이지 → 그 begin
    d.close();
    clear_bonus_start(bonus_stage_);
  } else if (ev.id == 2) {  // EndDialog(0): 평소대로 (이벤트 번호 0 → 불러오기 대화상자)
    d.close();
    battle_open_save_dialog(false);
  }
}

bool EventScene::clear_bonus_start(int stage) {
  // FUN_0043e629(20000) 뒤 DAT_0045281c = stage. 원본은 불러오기를 거치지 않아 상태가 프로세스 시작 값(0)이고
  // 소지금은 0 + 20000. 주 루프가 이벤트 번호 stage의 begin을 시작한다.
  // FT2: FUN_004199a0(20000) 뒤 DAT_00449214 = stage, 모드 1로 FUN_0043cfb0(stage, "fraud"). fraud는 그 스테이지의
  // 유닛(load_units)·마을 항목·변수를 갖추고 begin으로 간다. 변수·턴(−1)도 프로세스 시작 값
  if (stage <= 0) return false;
  battle_.reset();
  title_ = false;
  ft::new_game(state_, game_);
  state_.money = 20000;
  state_.event_no = static_cast<int16_t>(stage);
  for (auto& u : units_) u.reset();
  map_loaded_ = false;
  if (game_ == Game::FT2) {
    town_leave();
    for (auto& v : vm_.vars2()) v = 0;  // 엔진은 제목 화면으로 돌아와 다시 고를 수 있어 프로세스 시작 값으로
    return start(stage, "fraud");
  }
  return start(stage, "begin");
}

void EventScene::battle_open_bgm_select() {
  // 명령 0x6B (단계 0): DIALOG 160. 목록 26곡, 지금 곡을 고름. 고르면 바로 그 곡, 취소면 처음 곡으로
  const w32::DialogTemplate* t = w32::find_dialog_template(160);
  UiLayer* L = ui_layer();
  if (!t || !L) return;
  w32::Dialog& d = L->dialog;
  d.open(*t);
  if (game_ == Game::FT2)
    d.list_set(kBgmListId, std::vector<std::string>(std::begin(kBgmList2), std::end(kBgmList2)));
  else
    d.list_set(kBgmListId, std::vector<std::string>(std::begin(kBgmList), std::end(kBgmList)));
  const int cur = sound_ ? sound_->bgm_number() : state_.bgm;
  if (cur >= 0 && cur < (game_ == Game::FT2 ? 25 : 26)) d.list_select(kBgmListId, cur);
  bgm_before_ = cur;
}

void EventScene::bgm_select_event(w32::Dialog::Event ev) {
  w32::Dialog& d = ui_layer()->dialog;
  auto play = [&](int n) {  // FUN_004123b2
    state_.bgm = static_cast<int16_t>(n);
    if (sound_) sound_->bgm(n, bgm_loops(n));
  };
  if (ev.id == kBgmListId && ev.code == w32::Dialog::kSelChange) {
    const w32::Dialog::Control* c = d.item(kBgmListId);
    if (c && c->sel >= 0) play(c->sel);
  } else if (ev.id == 1) {
    d.close();
  } else if (ev.id == 2) {
    const int now_bgm = sound_ ? sound_->bgm_number() : state_.bgm;
    if (now_bgm != bgm_before_) play(bgm_before_);
    d.close();
  }
}

}  // namespace ft
