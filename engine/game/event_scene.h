// 이벤트 장면: 이벤트 VM의 호스트. 맵, 유닛 50칸, 오브젝트, 카메라, 팔레트 페이드, 대화창.
//
// 원본 대응 (FT1):
//   유닛 배열 DAT_00472530 (124바이트 × 50; 0~9 아군, 10~49 그 밖), 오브젝트 = 종족 0x44 유닛 + APD 시트
//   카메라 FUN_00411569 / FUN_004114b8 / op 12 스크롤 (인터프리터 앞부분)
//   팔레트 FUN_0044a4b4 / FUN_0044a2ac (목표·시작·도착 팔레트, 128단계 보간)
//   유닛 스프라이트 FUN_0043e288 → FUN_0043d9d0 (시트 글자 'v'/'a', STAND)
//   걷기 FUN_00402085 / FUN_00402643: 칸마다 "<방향>.<이름>1", "…2"를 번갈아 재생, 애니메이션 M 이동
//
// 아직 원본과 다른 점 (docs/re/EVENT_VM.md "엔진 구현 상태"):
//   아이템·전투·상점·그림·지도 명령은 기록만 한다. 소리는 set_sound로 SoundSystem을 주면 처리. 걷기 중 칸 높이 보정 없음.
//   유닛 그리기 순서는 y 정렬 (원본 그리기 목록 미확인).
#pragma once

#include <array>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "core/audio.h"
#include "core/font.h"
#include "core/gamefs.h"
#include "game/exetext.h"
#include "game/anim.h"
#include "game/apd.h"
#include "game/battle.h"
#include "game/event.h"
#include "game/mapdata.h"
#include "game/maprender.h"
#include "game/message.h"
#include "game/scene.h"
#include "game/settings.h"
#include "game/state.h"
#include "game/tables.h"
#include "game/visual.h"
#include "game/visual2.h"
#include "game/win32ui.h"

namespace ft {

// DAT_0045333c: FT1 스테이지 이름 (CP949, 범위 밖은 빈 글)
const char* ft1_stage_name(int stage);

// FUN_0044a4b4 / FUN_0044a2ac: 팔레트 10~245 페이드
class PaletteFader {
 public:
  Palette target{};  // DAT_004693c0: 리소스를 읽을 때 채워지는 목표 팔레트
  // src = nullptr이면 목표 팔레트로. speed = 0이면 즉시
  void fade(const Palette* src, int start, int count, int speed, uint32_t now);
  void update(uint32_t now);
  bool fading() const { return step_ != 128; }
  const Palette& dest() const { return dest_; }  // DAT_004697C8
  const Palette& shown() const { return shown_; }

 private:
  Palette from_{}, dest_{}, shown_{};  // DAT_00468fc0, DAT_004697c8, 하드웨어 팔레트
  int speed_ = 0;
  uint32_t t0_ = 0;
  int step_ = 128;  // DAT_00455800 (128 = 끝)
};

class EventScene : public EventHost {
 public:
  EventScene(const GameFS& fs, FontLibrary& fonts);

  // data\event%02d.dat의 라벨에서 시작
  bool start(int event_no, const std::string& label);

  // 진행 상태 (유닛 50칸, 변수, 소지금, 이벤트 번호…). 세이브에 쓰기 전에 capture_state()로 장면 값을 모은다
  GameState& state() { return state_; }
  const GameState& capture_state();
  // 새 게임: 상태를 원본처럼 초기화하고 첫 이벤트 begin (FT1 1번, FT2 0번)
  bool new_game();
  // 불러오기: 상태를 바꾸고 유닛을 다시 만든 뒤 Restart 라벨 (FUN_00444885 / FUN_0041e6c0)
  bool load_game(const GameState& s);
  // 이벤트가 세이브를 요청할 때 (op 1D/35 슬롯 30, FT2 특수 33). 상태는 capture_state() 뒤의 값
  // 반환: 저장 성공
  std::function<bool(int slot, const GameState&)> on_save;
  // 환경 설정 (DIALOG 109). 플랫폼이 시작할 때 넣고, 확인을 누르면 on_settings로 알린다
  Settings& settings() { return settings_; }
  std::function<void(const Settings&)> on_settings;
  // 세이브 슬롯 읽기 (불러오기 대화상자 목록·불러오기). 없으면 빈 바이트
  std::function<Bytes(int slot)> read_slot;
  // 이벤트가 끝난 뒤 원본이 할 일
  enum class Next { None, Battle, NextStage, Town };
  Next next() const { return next_; }
  // 다음 스테이지 (op 1E 뒤 이벤트가 끝나면): 이벤트 번호 + 1의 begin
  bool start_next_stage();
  // FT2 마을 메뉴에서 항목을 고름 (FUN_00442c60 메뉴 처리): 라벨(outfield, inn, guild…)을
  // 지금 이벤트 번호 파일에서 찾고, 없으면 0번 파일에서. 마을 UI는 아직 없다
  bool town_choose(const std::string& label);
  // 검증 도구용: 지금 고를 수 있는 마을 항목의 라벨 (마을 블록 +0x58, 표 순서)과 이벤트 파일에 라벨이 있는지
  std::vector<std::string> town_available() const;
  bool event_has_label(int event_no, const std::string& label);

  // --- 전투 (docs/re/BATTLE_FLOW.md, 엔진 event_battle.cpp) ---
  // 이벤트가 끝나고 next() == Next::Battle이면 battle_begin(). 유닛을 필드 모드로 다시 만들고 플레이어 턴(단계 0)
  struct BattleMenuItem {
    std::string text;
    int command = 0;  // 0 = 제목 줄 (고를 수 없음)
    bool enabled = true;
    int indent = 0;
  };
  bool battle_active() const { return battle_ != nullptr; }
  bool battle_begin();
  // 검증: FT2 결과 이벤트의 대상·행동자 칸 (FUN_00413fe0 단계 4가 정하는 값)
  void debug_set_battle_event(int target, int actor) {
    bevt_target_ = target;
    bevt_actor_ = actor;
  }
  // 이벤트·턴 표시·메뉴가 없어 맵을 누를 수 있는지
  bool battle_input_ready() const;
  std::string battle_wait_reason() const;  // 검증 도구용: battle_input_ready가 거짓인 이유
  void battle_hover(int x, int y);        // 화면 좌표 (640×480)
  void battle_click(int x, int y);        // 왼쪽 클릭 (WM_LBUTTONDOWN)
  void battle_right_click(int x, int y);  // 오른쪽 클릭 (WM_RBUTTONDOWN)
  void battle_key_dir(int dir);           // 방향키 (0=s 1=e 2=w 3=n)
  void battle_command(int command);       // 메뉴 명령 (0x66, 5000 + 마법, 6000 + 아이템, 0x9C49 턴 종료 …)
  void battle_open_menu();                // 단계 0의 메뉴 (선택한 유닛이 없으면 기본 항목만)
  int battle_stage() const;
  int battle_move_cells() const;
  int map_no() const { return map_no_; }
  std::string battle_react_anims();  // 반응 배우(종류 1)의 "칸:동작 이름" 목록 (검증용)
  // 공격 애니메이션 기록 "slot S dir D at X,Y target T X,Y" (검증용, 최근 64개)
  const std::vector<std::string>& battle_attack_log() const;
  bool battle_actor_pos(int unit, int& x, int& y);  // 공격 애니메이션 배우의 맵 좌표 (검증용)  // 이동 범위 칸 수 (표가 있을 때, 검증용)
  bool stage_title_active() const { return stage_title_; }
  // FT1 제목 화면 (FUN_0043512e → 주 루프 FUN_00417dd7, 이벤트 번호 0): bmp\title.bmp 위에 불러오기 대화상자
  // (DIALOG 143, 처음부터 = 새 게임, 취소 = 게임 끝). 입력은 battle_mouse / battle_dialog_* / pad와 같은 함수로
  bool title_begin(uint32_t now);
  bool title_active() const { return title_; }
  // 제목 화면이나 이벤트 중 대화상자(상점)가 입력을 받는 중 (title_mouse·battle_dialog_*·pad로 보낸다)
  bool ui_modal_active() const { return title_ || event_ui_open(); }
  // 검증용: op 31 상점을 바로 연다 (아이템 번호 목록)
  void shop_open(const std::vector<int>& items);
  bool quit_requested() const { return quit_; }
  // FT2 마을 화면 (게임 모드 9): op 0x36으로 들어가고 항목을 고르면 나온다
  bool town_active() const;
  void town_enter(uint32_t now);
  void town_mouse(int x, int y, bool right);  // 왼쪽·오른쪽 단추 누름
  void town_mouse_move(int x, int y) {
    town_.pad = false;
    if (town_.active && !town_ui_busy()) town_hover(x, y);
    else town_ui_.menus.hover(x, y);
  }
  bool town_ui_busy() const;
  // 클리어 보너스 (FT1, CompleteFlag): 제목 화면에서 스테이지 선택(DIALOG 124)을 연다. 원본은 시작 때 Shift.
  // 플래그가 없거나 제목 화면이 아니면 false
  bool clear_bonus_open();
  bool clear_bonus_start(int stage);  // 소지금 20000으로 stage의 begin
  // FT1 op 34 비주얼 장면 (지도 위 비행·회상·엔딩·스태프 롤)이 진행 중
  bool visual_active() const { return (visual_ && visual_->active()) || (visual2_ && visual2_->active()); }
  const VisualPlayer2* visual2() const { return visual2_.get(); }
  // 글 상자(특수 33·2F·37)가 클릭을 기다림
  bool banner_waiting() const { return !event_banner_.empty(); }
  const std::string& banner_text() const { return event_banner_; }
  // 검증용: op 34 i를 바로 시작
  bool visual_begin(int index, uint32_t now);
  const VisualPlayer* visual() const { return visual_.get(); }
  // 검증용: 전투 중 이벤트를 넣는다 (−1 = 지금 이벤트 번호). 예: (99, "GAMEOVER")
  // 검증용: 전투 중 유닛 칸을 옮긴다 (레코드 x, y)
  void battle_debug_place(int slot, int x, int y);
  // 검증용: 아군(0~9칸)을 모두 기절시키고 결과 판정(단계 8, "#final")을 넣는다 = 실제 전멸과 같은 게임 오버 경로
  void battle_debug_defeat();
  void battle_queue_event(int ev, const std::string& label) {
    if (battle_) battle_->events.emplace_back(ev, label);
  }
  void title_mouse(int x, int y, bool double_click);  // 왼쪽 단추 (제목 화면·이벤트 대화상자. 오른쪽은 쓰지 않음)
  void ui_mouse_move(int x, int y, bool left_down);    // 대화상자 위 끌기 (DIALOG 162 경험치 막대)
  // 게임패드 (docs/UI_PLAN.md "게임패드"): 플랫폼이 버튼을 누를 때마다 부른다 (방향은 반복 포함)
  enum class Pad { Up, Down, Left, Right, A, B, X, Y, L, R, Start, LR, Select };  // LR = L과 R을 함께 (제목 화면 클리어 보너스)
  // 치트(디버그) 모드 (원본 DAT_00452868, 메뉴 [디버그 모드]: 무적·돈·강제 클리어·턴 회복·맵 정보).
  // 원본은 키보드로 "welcome to farlandtactics"(FT2 "welcome_to_farlandsaga")를 치면 켜고 끈다 (FUN_0041244a).
  // 엔진은 처음부터 늘 켜 둔다 (사용자 요청, 원본과 다른 점). 켜고 끄는 키·게임패드 L+R은 없다
  void apply_cheats();  // 디버그 모드·설정의 치트(이동 2배·경험치 4배)를 전투 범위 표에 반영
  bool debug_mode() const { return debug_; }
  // FT2 FUN_004037b0: Shift(GetAsyncKeyState(VK_SHIFT))를 누르는 동안 가리는 칸 조각을 체크무늬 반투명으로.
  // 플랫폼이 프레임마다 알려 준다 (설정 EnablePermiation은 필드 모드에서만)
  void set_peek(bool held) { peek_ = held; }
  // BGM 반복 여부. FT2 FUN_00404100: CD 트랙은 0·3·0x15·0x18번만 반복 표시 0으로 보내 한 번만 재생 (곡이 끝나면
  // MM_MCINOTIFY에서 반복 표시가 있어야 다시 틂). FT1은 모두 반복
  bool bgm_loops(int n) const { return game_ != Game::FT2 || (n != 0 && n != 3 && n != 0x15 && n != 0x18); }
  Game game() const { return game_; }
  void pad(Pad p);
  // 검증용: 전투 패드 커서 칸 (없으면 false)
  bool battle_pad_cursor(int& x, int& y) const;
  // 검증용: 맵을 먼저 읽어 둔다 (전투 뒤 라벨을 바로 실행할 때 그 전투 맵이 깔려 있게)
  void debug_load_map(int n) { load_map(n); }
  std::pair<std::string, std::string> save_row_text(int index) const;  // 저장 목록 한 줄 (글, 날짜)
  void debug_set_scroll(int x, int y) { scroll_x_ = x; scroll_y_ = y; }  // 검증: 앞 장면이 남긴 스크롤
  int debug_scroll_x() const { return scroll_x_; }
  int debug_scroll_y() const { return scroll_y_; }
  bool battle_satellite_active() const { return battle_ && battle_->satellite; }  // FT1 전투 시작 제목 (op 1D, 클릭 대기)
  // 진행 중인 애니메이션 (검증용): 0 없음, 2 공격(모드 2), 3 마법(모드 3). 마법이면 효과 칸 수·시작한 칸 수
  int battle_anim_mode(int* fx = nullptr, int* started = nullptr) const;
  // 가장 깊은 팝업 메뉴의 항목 (검증용, 구분선 명령 −1, 하위 메뉴 0·indent 1)
  std::vector<BattleMenuItem> battle_menu() const;
  bool battle_menu_pick_index(int index);   // 가장 깊은 메뉴의 n번째 (하위 메뉴면 연다)
  bool battle_dialog_active() const;
  // 확인 창 단추 (6 예, 7 아니오) 또는 대화상자 컨트롤 누름 (1 확인, 2 취소 …)
  bool battle_dialog_button(int id);
  int battle_dialog_default() const;  // Enter
  void battle_dialog_cancel();        // Esc / 게임패드 B
  int battle_dialog_id() const;
  int battle_dialog_focus() const;  // 게임패드 포커스 컨트롤 id (검증용)
  bool battle_dialog_spin(int delta);  // 보이는 첫 스핀 (검증용)
  // 대화상자 목록 상자의 n번째 항목 고르기 (dbl = 두 번 누름)
  bool battle_dialog_list(int index, bool dbl, int list_id = 0);  // list_id 0 = 보이는 첫 목록
  bool battle_dialog_tab(int index);                               // 탭 고르기 (TCN_SELCHANGE)
  void battle_wheel(int x, int y, int delta);
  void battle_menu_close();
  void battle_dismiss();  // 턴 표시를 클릭으로 닫기
  // 마우스 버튼 한 번: 메뉴가 있으면 메뉴, 턴 표시면 닫기, 아니면 맵 (왼쪽 battle_click / 오른쪽 battle_right_click)
  void battle_mouse(int x, int y, bool right, bool double_click = false);
  void battle_mouse_up(int x, int y, bool right = false);  // 왼쪽 단추 뗌 (WM_LBUTTONUP: 끌기 끝)
  // 칸 기준점의 화면 좌표 (스크롤 반영)
  void cell_screen(int x, int y, int& sx, int& sy) const {
    cell_pos(x, y, sx, sy);
    sx -= scroll_x_;
    sy -= scroll_y_;
  }
  const std::string& battle_help() const;
  // 한 프레임: VM 실행, 스크롤, 애니메이션, 걷기, 페이드
  void update(uint32_t now, bool ctrl);
  // 클릭·키 (FUN_0042f249). 글 상자(특수 33 등, FUN_00408c41)가 떠 있으면 그것을 닫는다
  void click();
  void draw(Surface8& screen);
  const Palette& palette() const { return palette_out_; }
  const Palette& target_palette() const { return fader_.target; }  // 검증용: 목표 팔레트

  EventVM& vm() { return vm_; }
  // 검증용: 유닛이 그려지는 맵 이미지 좌표(스크롤 전)와 포즈. 그려지지 않으면 false
  bool unit_draw_pos(int id, int& x, int& y, int& pose, bool& walking);
  // 검증용: 그림자 기준점과 깊이. 그림자가 없으면 false
  bool shadow_draw_pos(int id, int& x, int& y, int& depth);
  // 검증용: 그려지는 유닛 목록 (번호, 종족, 칸, 시트 APD 이름, 애니메이션 번호, 포즈, 그림자)
  std::vector<std::string> debug_units();
  // 검증용: 레코드 하나로 서 있는 스프라이트를 만들고 "main <동작> <플래그> icon <동작> <높이> shadow <동작>"
  std::string debug_sprite(const UnitRec& rec, int map_no, bool event_mode);
  std::vector<int> unit_ids() const {
    std::vector<int> out;
    for (const auto& u : units_)
      if (u) out.push_back(u->u.id);
    return out;
  }
  // 소리 (없으면 소리 명령은 기록만)
  void set_sound(SoundSystem* s) { sound_ = s; }
  MessageBox& message() { return box_; }
  // 기록만 한 명령 (호스트에서 아직 구현하지 않은 것)
  const std::vector<std::string>& log() const { return log_; }

  // EventHost
  bool unit_exists(int id) override;
  bool face(bool top, int face, char expr) override;
  void text(std::string_view line) override;
  bool fading() override { return fader_.fading(); }
  bool unit_busy(int id) override;
  bool scrolling() override { return scroll_interval_ != 0; }
  bool bgm_fading() override { return sound_ && sound_->bgm_fading(); }
  void command(const EventCommand& c, uint32_t now) override;
  Bytes load_event(int n) override;
  void event_chained() override;

 private:
  struct Sheet {
    SpriteSheet sheet;
    AnimTables tables;
    bool ok = false;
  };
  // 스프라이트 인스턴스 투명도 (+0x24 단계, +0x26 목표, +0x1C 시각, +0x20 간격, +0x28 방향)
  struct SpriteFade {
    int level = 0, target = 0, mode = 0;  // mode 1 = 단계 올림(사라짐), 2 = 내림(나타남), 0 = 멈춤
    uint32_t t0 = 0, interval = 0;
    void start(int target_level, uint32_t interval_ms, bool up, uint32_t now) {  // FUN_0040d6de
      target = target_level;
      t0 = now;
      interval = interval_ms;
      mode = up ? 1 : 2;
    }
    void tick(uint32_t now);  // FUN_0040d571
  };
  struct Unit {
    StageUnit u;  // 앞 28바이트 (id, race, level, dir, x, y, status, ai, ...)
    UnitRec rec{};  // 124바이트 레코드 전체. 앞 14워드와 +0x5C/+0x60은 u, f5c, f60이 기준 (record()로 합침)
    // 레코드 +0x5C, +0x60 (i32): 배치·op 23에서 1, 전투 시작(op 1D/35)에서 0. 서 있는 자세 선택에 쓰임
    int32_t f5c = 0, f60 = 0;
    Sheet* sheet = nullptr;
    AnimPlayer player;
    Sheet* player_sheet = nullptr;  // player를 시작한 시트 (다른 시트의 표로 갱신하지 않도록)
    bool has_sprite = false;
    int off_x = 0, off_y = 0;  // op 26 스프라이트 보정
    // 걷기
    std::vector<int> path;
    size_t step = 0;
    std::string walk_name;
    bool walking = false;
    // 보조 스프라이트 (FUN_0043d9d0): +0x74 그림자 (system.apd "<크기>.M", 종류 2),
    //                              +0x78 상태 아이콘 (system.apd, 종류 5, 칸 위 −0x38)
    AnimPlayer shadow, icon;
    bool has_shadow = false, has_icon = false;
    // 표시 상태 (FUN_0040ce7d). 인스턴스는 남아 있어도 숨겨질 수 있다 (특수 05, op 07/21)
    bool main_visible = true, shadow_visible = true, icon_visible = true;
    int icon_y_offset = -0x38;  // 상태 아이콘은 칸 위 −0x38, 특수 21 땀은 칸 위치 그대로
    SpriteFade main_fade, shadow_fade;
    // 특수 10/11: 본 스프라이트 기준점을 다른 유닛(9) 칸으로 (FUN_0040cc83). 위치 갱신(FUN_0044038d) 때 풀린다
    bool pos_override = false;
    bool shadow_pin = false;  // 공격 배우가 그림자를 화면 좌표에 둠 (FUN_0040cc83)
    int shadow_px = 0, shadow_py = 0;
    // FT2 특수 1A: 그림자가 본 스프라이트의 이동량을 따라감 (FUN_00410e10). 스프라이트를 다시 만들 때 풀린다
    bool shadow_follow = false;
    int draw_kind = -1;  // FT2 특수 21 (FUN_0042e320): 그리기 종류(+0x48)를 바꿈. −1 = 기본
    int over_x = 0, over_y = 0;
  };

  // set_target: 로더 콜백이 목표 팔레트도 정하는지 (FUN_00449f04). 유닛 시트·ID 4000 이상 오브젝트만 정한다
  Sheet* load_sheet(const std::string& apd, PaletteSlot slot, bool set_target = true);
  Sheet* race_sheet(int race, char letter);
  Unit* find(int id);
  Unit* find_arg(int id);  // FT2 이벤트 명령의 유닛 인자 (번호 24 = 전투 결과 이벤트의 대상)
  Unit* add_unit(const UnitRec& rec);  // FUN_0043f9c5 (place_unit)
  static UnitRec record(const Unit& u);  // 유닛 → 124바이트 레코드
  static void set_record(Unit& u, const UnitRec& r);
  void export_units();  // units_ → state_.units
  void import_units(bool event_mode = true);  // state_.units → units_ (스프라이트 다시 만듦)
  // FUN_0043ffd5 + FUN_0043e38b: 종족 시트를 모두 풀고 모든 유닛 스프라이트를 다시 만든다 (이벤트 끝, op 30)
  void refresh_all_sprites(bool event_mode);
  void request_save(int slot);
  void battle_start(bool restore);  // op 1D/35
  // FT1 op 1D 앞부분 (FUN_0042f3a4 case 0x1D): 스테이지 제목(FUN_00432b9a), 맵 60%, myturn, 클릭 대기
  void stage_title_begin(uint32_t now);
  void stage_title_end(uint32_t now);  // 클릭 뒤: 맵 100%, 회복·저장 (case 0x35로 이어짐)
  bool stage_title_ = false;
  bool ft2_flashback_fix_ = false;  // 회상 음성 보정을 쓰는 EVENT07 (load_event)
  std::string stage_title1_, stage_title2_;
  void stage_title_text(int stage);                         // FUN_00432b9a의 두 줄 (stage_title1_, stage_title2_)
  void draw_stage_title(Surface8& screen);
  void draw_banner(Surface8& screen, const std::string& text);  // FUN_00408c41 글 상자
  std::string event_banner_;  // 이벤트 중 글 상자 (클릭까지 VM 멈춤)
  int game_end_ = 0;          // 특수 2F·37: 3 = 저장 대화상자(2F), 1 = 글 상자, 2 = 검게 페이드 → 제목 화면
  void game_end_to_title(uint32_t now);
  static const ExeStr kGameEndText;
  void draw_event_ui(Surface8& screen);
  void set_all_sprites_visible(bool v);  // FUN_004400d8
  // FUN_0043e288. event_mode = false면 원본이 모드를 1(필드)로 잠시 바꾼 경우 (특수 14, 20)
  void rebuild_sprite(Unit& u, bool event_mode = true);
  // FT2 FUN_00419060 (유닛, 시트 글자). rebuild_sprite가 FT2면 이것을 부른다
  void build_sprite_ft2(Unit& u, char letter, bool event_mode);
  static char ft2_sheet_letter(const Unit& u, bool event_mode);  // FUN_004196f0
  bool ft2_levitating(const Unit& u) const;                       // FUN_00419b40(유닛, 0xB)
  int race_shadow(int race) const;                                // 종족 표 +0x38 (그림자 크기)
  void set_icon(Unit& u, const char* icon, int y_offset);         // +0x78
  void set_shadow(Unit& u, int size);                             // +0x74
  void special_ft1(const EventCommand& c, Unit* u, uint32_t now);
  void special_ft2(const EventCommand& c, uint32_t now);
  Palette target_tinted(int lo, int hi, int pct_r, int pct_g, int pct_b) const;
  void flash(int start, int count, int pct, int speed, uint32_t now);  // FUN_00408349
  void attach_last_sheet(Unit& u);       // op 07/21
  void clear_pos_overrides();            // FUN_0044038d: 모든 스프라이트 기준점을 유닛 칸으로
  void shadow_pos(const Unit& u, int& x, int& y) const;  // 그림자 기준점 (맵 이미지 좌표)
  void play(Unit& u, const std::string& anim, uint8_t flags);
  // 오브젝트(op 13/14)의 종족 번호: FT1 0x44, FT2 7. 스프라이트를 종족 표로 만들지 않는다
  int object_race() const { return game_ == Game::FT1 ? 0x44 : 7; }
  static bool drawable(const Unit& u) {
    return u.has_sprite && u.sheet && u.sheet->ok && u.player_sheet == u.sheet;
  }
  void cell_pos(int x, int y, int& sx, int& sy) const;  // FUN_00411569
  void set_center(int cx, int cy);                       // FUN_004114b8
  void load_map(int n);
  void load_units(int n);
  void reset_scene();
  void update_scroll(uint32_t now);
  void start_walk_step(Unit& u);
  void note(const EventCommand& c);

  // 전투 상태 (원본 전역: 단계 DAT_00452878, 선택 유닛 DAT_00460688, 원래 칸 DAT_004606c8/cc, param DAT_004601b0)
  // Win32 모양 UI 상태 (메뉴·확인 창·대화상자). 전투와 제목 화면이 같이 쓴다
  struct UiLayer {
    w32::MenuStack menus;         // Win32 팝업 메뉴 (TrackPopupMenu)
    w32::ConfirmDialog confirm;   // 확인 창 (DIALOG 126)
    int confirm_command = 0;      // 예를 누르면 실행할 명령
    int menu_kind = 0;            // 1 = 기본·유닛 메뉴, 3 = 마법 확인 (FUN_004153fe), 4 = 유니트 일람 장비
    int mouse_x = 0x40, mouse_y = 0x40;  // 마지막 마우스 위치 (메뉴를 띄우는 곳, GetCursorPos)
    w32::Dialog dialog;           // 대화상자 (DialogBoxParam: 143 저장·불러오기 …)
    w32::Dialog sub;              // 대화상자 위의 대화상자 (107 도구 쪽의 DIALOG 153 팔기)
    bool save_mode = false;       // DIALOG 143: DAT_00464f84 (1 저장, 0 불러오기)
    std::vector<int> save_used;   // 슬롯마다 세이브가 있는지 (DAT_00464fb8 + n·0x194의 크기 ≠ 0)
    std::vector<SaveSummary> save_info;
    // DIALOG 107 유니트 일람 (FUN_00442f89, 탭 쪽 117 능력 / 119 장비 / 121 특기 / 118 도구). 전투·FT2 마을에서 연다
    std::map<int, std::vector<int>> list_data;  // 목록 상자 ID → 항목 값 (LB_ADDSTRING의 lParam)
    int list_unit = 0;                          // DAT_004552d8: 보고 있는 유닛 칸
    std::array<std::unique_ptr<Unit>, 10> list_sprites;  // 목록 줄 스프라이트 (남쪽, 필드 모드)
    IndexedImage list_face;                     // 능력 쪽 얼굴 (FUN_00440686(번호, 종족 0xF면 'j', 0): 0xE0~0xEF)
    bool list_face_ok = false;
    int sell_index = 0;           // DIALOG 153: 소지품 칸 (DAT_00464f90)
    int menu_slot = -1;           // 유니트 일람 장비 메뉴의 대상 워드 (DAT_00468364: 유닛 레코드 i16 인덱스)
    w32::Dialog& top() { return sub.active() ? sub : dialog; }
    const w32::Dialog& top() const { return sub.active() ? sub : dialog; }
  };
  struct Battle : UiLayer {
    std::unique_ptr<BattleMap> map;
    std::unique_ptr<BattleTurn> turn;
    int stage = 0;
    int sel = -1;                 // 선택한 유닛 칸
    int orig_x = 0, orig_y = 0;   // 이동 전 칸
    int param = 0;                // 0 = 무기, 마법 번호, 1000 + 아이템
    int dir_choice = 4;           // 단계 2에서 고른 방향 (4 = 아직)
    int dir_saved = 0;            // DAT_0045f7e0
    int targets = 0;              // DAT_0046035c
    std::vector<int> path;        // DAT_00462128
    std::vector<std::string> attack_log;  // 검증용: 공격 애니메이션 시작 "칸 방향 → 첫 대상 칸" (최근 64개)
    int hover_x = -1, hover_y = -1;
    bool hover = false;
    std::string help;             // 왼쪽 위 안내 글
    int info_slot = -1;                 // DIALOG 144/145 유닛 (DAT_00464f80)
    std::unique_ptr<Unit> info_unit;    // 144: 남쪽을 보는 필드 모드 스프라이트 (FUN_0043e288 사본)
    IndexedImage info_face;             // 145: bmp\face%02d%c.bmp (FUN_00440686)
    bool info_face_ok = false;
    int pad_x = -1, pad_y = -1;   // 게임패드 칸 커서
    bool pad_cursor_on = false;   // 마지막 칸 입력이 게임패드 (커서를 범위 밖에서도 그림, 마우스·터치로 가리키면 끔)
    int sat_x = 0, sat_y = 0;     // 전체 지도의 패드 십자선 (화면 좌표)
    bool sat_pad = false;
    bool satellite = false;       // 전체 지도 (게임 모드 6, FUN_0040962c 전체 화면 경로)
    Rect satellite_rect;          // DAT_0045eda0: 화면의 지도 사각형
    bool modal() const { return confirm.active() || dialog.active() || satellite; }
    std::vector<std::pair<int, std::string>> events;  // 실행할 이벤트 (번호 −1 = 지금 파일)
    // FT2 결과 이벤트의 대상 칸 ("#bevt")과, 이벤트 뒤 단계 5에서 사라지는 중인 칸 (끝나면 단계 9에서 지움)
    std::vector<int> bevt_targets, late_fading;
    bool event_running = false;
    // 이벤트 대기열의 표시: "#exp" = 경험치 창 시작, "#final" = GAMEOVER·COMPLETE 판정 (FUN_004223ca 단계 5~8)
    int last_end_op = 0;        // 마지막으로 끝난 이벤트의 끝 명령 (0x24 = end_battle → 미룬 행동 실행)
    bool exec_pending = false;  // 플레이어 행동이 전투 대화 뒤로 미뤄짐 (명령 0x69 → FUN_0042327a)
    int exec_x = 0, exec_y = 0; // 그때 행동자의 칸 (임시 이동 전 원래 칸: 경로는 여기서 시작)
    struct PendingExp {
      int slot = -1, exp = 0, exp_before = 0, level_before = 0;
    } pending_exp;
    std::string banner;           // FUN_00408c41 글 상자 (턴 n, 클리어 조건 …), 빈 글 = 없음
    int banner_seconds = 0;       // 0 = 클릭까지
    std::vector<std::pair<std::string, const char*>> banner_queue;  // 차례로 띄울 글 상자 (글, 소리)
    bool dragging = false;        // 맵 끌어 옮기기 (DAT_004528c0)
    int drag_cx = 0, drag_cy = 0, drag_mx = 0, drag_my = 0;  // 시작 때 화면 가운데, 마우스
    uint32_t banner_until = 0;
    uint32_t now = 0;             // 마지막 update 시각 (명령에서 팔레트 페이드에 씀)
    int arrow_x = 0, arrow_y = 0;  // DAT_0045f808/0c: 방향 화살표 위치 (유닛 화면 좌표, 위로 0x30)
    uint32_t pal_tick = 0;        // FUN_00410ad8 범위 색 돌리기
    std::array<Rgb, 16> range_pal{};  // DAT_00473f00: system.apd 팔레트 0xD0~0xDF (FUN_00440306이 복사)
    AnimPlayer tile_enemy, tile_friend, cursor;
    std::vector<std::string> labels;  // 지금 이벤트 파일의 라벨 (전투 대화·BEAT 확인)
    // 공격 애니메이션 (FUN_0042a1b9, 게임 모드 2): 배우 표 DAT_0045440c. docs/re/BATTLE_ANIM.md "공격 애니메이션"
    struct ActStep {  // 단계 (0x38바이트)
      int anim = -1;        // +0x20 (시트 애니메이션 번호)
      uint8_t flags = 1;    // +0x22
      int sx = 0, sy = 0;   // +0x24 시작 칸
      int ex = 0, ey = 0;   // +0x28 끝 칸
      int dx = 0, dy = 0;   // +0x2C 그리기 칸
      int ox = 0, oy = 0;   // +0x30 추가 오프셋
      int height = 0;       // +0x34 (끝 − 시작 높이) × 8
      int dir = 0;          // +0x36
      uint8_t f37 = 0;      // +0x37 (1 사라짐, 2 카메라 모드 2)
    };
    struct Actor {  // 배우 (0x3C바이트)
      int state = 0;        // +0x39: 0 빈 칸, 1 만드는 중, 2 대기, 3 재생, 4 끝
      int kind = 0;         // +0x38: 0 자기 시트, 1 유닛 인스턴스, 2 타격 효과, 3 잔상, 4 화살
      int unit = -1;        // +0 유닛 칸
      std::vector<ActStep> steps;
      int cur = 0;          // +0xA
      int offset = 0;       // +0xC 끝난 단계들의 프레임 수 합
      bool inst = false;    // +0xE 인스턴스가 있음 (종류 1은 유닛의 것)
      Sheet* sheet = nullptr;  // 자기 인스턴스의 시트
      bool own_sheet = false;  // +0x10
      AnimPlayer player;    // 자기 인스턴스 (종류 1이 아니면)
      bool visible = false;
      int draw_kind = 4;
      int cx = 0, cy = 0;   // 인스턴스 칸 (FUN_0040d087)
      int qx = 0, qy = 0;   // 인스턴스 그리기 순서 칸 (FUN_0040d359)
      int ox = 0, oy = 0;   // 추가 오프셋 (FUN_0040cda7)
      int x12 = 0, y14 = 0, x16 = 0, y18 = 0;  // +0x12 칸, +0x16 그리기 칸
      int h1e = 0;          // +0x1E
      bool shadow = false;  // +0x20 유닛 그림자를 따라 옮김
      std::vector<std::pair<int, int>> links;   // +0x24 (시각, 배우)
      size_t link_next = 0;
      std::vector<std::pair<int, int>> sounds;  // +0x2C (시각, 소리 번호)
      size_t sound_next = 0;
      int f36 = 0;          // +0x36: 1 별도 인스턴스, 2 유닛 인스턴스 끝을 기다림
      bool arrow = false;   // +0x3A
      SpriteFade fade;
    };
    struct AttackAnim {
      bool active = false;
      int slot = -1;
      bool enemy = false;            // 적 턴 행동 (끝나면 BattleTurn::finish_action)
      std::vector<Actor> actors;     // 최대 32
      int cam_actor = -1, cam_mode = 0;  // DAT_00454414, DAT_00454418
      std::vector<std::unique_ptr<Sheet>> sheets;  // char_%02db.apd, Hitmark.apd
      Sheet* hit_sheet = nullptr;    // DAT_00454420
      Sheet* missile_sheet = nullptr;  // DAT_00454424 (화살)
      int line_x0 = 0, line_y0 = 0, line_x1 = 0, line_y1 = 0;  // DAT_00462200/1fc, DAT_00462204/08 (카메라 모드 3)
    } anim;
    // 마법·아이템 애니메이션 (FUN_00419eae 시작, FUN_0041bed2 매 프레임, 게임 모드 3). docs/re/BATTLE_ANIM.md
    struct MagicFx {  // DAT_00460fd0 항목 (6워드: F 인스턴스, B 인스턴스, x, y, 지연, 기타)
      int x = 0, y = 0;    // 항목 [2], [3]: 보통 칸, 개별 연출 마법은 반지름·각도 등
      uint32_t delay = 0;  // [4] 시작 시각 기준 ms. 0 = 시작함
      int extra = 0;       // [5]
      AnimPlayer f, b;     // [0] 보통 F.EFFECT (종류 5), [1] B.EFFECT (종류 3)
      bool has_f = false, has_b = false;
      int f_kind = 5, b_kind = 3;  // 그리기 종류
      bool f_shown = false, b_shown = false;  // FUN_0040ce7d
      int cx = 0, cy = 0;          // 인스턴스 칸 (FUN_0040d087)
      bool pinned = false;         // FUN_0040cc83: 화면 좌표에 고정 (F 인스턴스)
      int px = 0, py = 0;
      bool b_pinned = false;
      int bpx = 0, bpy = 0;
      SpriteFade f_fade;   // F 인스턴스 투명도 (0x1E 스톤 엣지)
      Sheet* sheet = nullptr;  // nullptr = 이펙트 시트 (hitmark는 따로)
    };
    struct MagicAnim {
      bool active = false;
      bool enemy = false;
      int slot = -1;
      int id = 0;  // 마법 번호 (아이템은 아이템 표 +0x30)
      int caster_x = 0, caster_y = 0;
      std::unique_ptr<Sheet> caster_sheet;  // char_%02de.apd (시전 동작, 사용자 비트가 있을 때만)
      std::unique_ptr<Sheet> fx_sheet;      // sprite\<이펙트>.apd (콜백 FUN_0041be4d: 0xD0부터 0x20색)
      std::vector<MagicFx> fx;
      std::vector<int> targets;  // 대상 목록의 유닛 칸 (DAT_00460fbc)
      uint32_t t0 = 0;           // DAT_00460fb4 (0 = 시전 a 동작 중)
      int last_counter = -1;     // DAT_00461938
      int stage = 0;             // DAT_00460f28
      uint32_t t1 = 0;           // DAT_00460fc0
      int t10 = 0;               // local_10 (그 프레임의 (지금 − 시작) / 10)
      bool overlay = false;      // 화면을 고정한 마법(9, 0xC, 0x13, 0x2F, 0x40): 효과를 맵 조각 위에 그린다
      bool bg = false;           // 맵 대신 bg_img를 그리고 스프라이트를 그 위에 (0x1D shine, 0x23 고리, 0x3A moon)
      Surface8 bg_img;
      int shake_x = 0, shake_y = 0;  // 0x23: 화면 흔들기 (맵·유닛만, 화면 고정 효과는 그대로)
      Palette buf{};             // DAT_00460b28 (색 번호 0x20부터)
      Palette buf2{};            // DAT_00460b48 (0x3E: 0xD0~0xD7)
      // 직선 마법 0x3C·0x4D: 가짜 유닛 레코드 DAT_00460f38이 경로를 걷는다 (FUN_00402085, 이름 "run")
      std::unique_ptr<Unit> walker;
      bool walker_on = false;
      int walk_dir = 0, walk_x = 0, walk_y = 0;  // DAT_00460f3e, 지난 칸 DAT_00460f2c/fc8
      std::unique_ptr<Sheet> hit_sheet;  // sprite\hitmark.apd (콜백 0x90·0x40)
      // 0x3D 데스폴토: 찍어 둔 화면을 시전자를 지나는 기울기 2의 선으로 나눈 두 장 (색 0은 투명)
      bool split = false;
      Surface8 split_a, split_b;

      std::vector<int> summoned;  // FT2 0x52: 옮겨 놓은 숨은 유닛 칸 (DAT_00460fa0)
      std::string sound;         // magic%02d (DAT_00453b58)
      uint32_t sound_end = 0;    // 재생 끝 시각 (FUN_004365bd 대신)
    } magic;
    bool turn_running = false;       // 턴 종료 뒤 적 턴 진행 중 (BattleTurn::step)
    // 결과 표시 (FUN_00421e12 숫자, FUN_004223ca 단계 0~8의 화면): 끝나면 finish (행동 뒤 처리)
    struct Pop {
      int slot = -1;
      int dx = 0;  // 자리 (0 일의 자리, 1 십, 2 백)
      int digit = 0;
      AnimPlayer player;
      bool shown = false;
    };
    struct Result {
      bool active = false;
      int kind = 0;    // 0 플레이어 행동, 1 적 행동, 2 상태이상
      int slot = -1;   // 행동자
      int stage = 0;   // DAT_004621c4
      uint32_t t0 = 0;
      std::vector<Pop> pops;
      std::vector<int> fading;  // 사라지는 유닛 (ID 10이나 30 초과, HP 0인 적)
      // 경험치 창 (단계 6·7)
      bool exp_window = false;
      int exp_total = 0, exp_remain = 0, exp_value = 0, level = 0, lv_count = 0;
      uint32_t exp_tick = 0, close_at = 0;
    } result;
  };
  std::unique_ptr<Battle> battle_;
  std::unique_ptr<Sheet> number_sheet_;  // sprite\Number.apd (결과 숫자, 콜백 0x90·0x40)
  w32::Ui ui_;                            // Win32 모양 UI 글꼴
  IndexedImage what_icon_;                // bmp\what.bmp (확인 창 그림)
  bool what_ok_ = false;
  IndexedImage wall_;                     // bmp\WALL.BMP (경험치 막대, FUN_00440306 재배치, color key 5)
  bool wall_ok_ = false;
  void battle_sync();                                        // state_.units → units_, 스프라이트는 필드 모드
  void battle_sync_records();
  void battle_defeated_step9(int slot);  // FT2 FUN_00413fe0 단계 9 (결과 이벤트 뒤)                                // 레코드만 (행동 계산 뒤, 애니메이션 전)
  bool screen_cell(int sx, int sy, int& x, int& y) const;    // FUN_00411636
  void battle_exec();                                        // 명령 0x69: 전투 대화가 있으면 대화 먼저
  void battle_exec_action();                                 // FUN_004233ba: 행동 실행 (대화 뒤면 op 24로)
  void battle_event_marker(const std::string& marker);       // 대기열 표시 "#exp" / "#final" 처리
  void battle_open_save_dialog(bool save);                   // DIALOG 143 (FUN_004446e7 / FUN_00444885)
  void battle_open_save_dialog_on(UiLayer& L, bool save);
  int new_game_button() const { return game_ == Game::FT2 ? 8000 : 3; }  // DIALOG 143 처음부터(&I)    // 그 층에 (특수 2F는 이벤트 대화상자 층)
  void battle_dialog_event(w32::Dialog::Event ev);           // 대화상자 알림 (WM_COMMAND)
  void battle_draw_dialog(Surface8& screen);
  void draw_main_dialog(Surface8& screen);
  void battle_save_end(int slot);                            // 저장 대화상자를 slot으로 닫음 (FUN_004446e7 뒤)
  void process_pending_load();
  void battle_open_satellite();                             // 메뉴 40030 (F3): 전체 지도
  void battle_draw_satellite(Surface8& screen);              // FUN_0040f420
  void battle_open_settings();
  void battle_open_unit_info(int slot);                      // DIALOG 144/145 (FUN_00444a8a): 적 왼쪽 클릭
  void fill_unit_stats(w32::Dialog& d, const UnitRec& u);    // FUN_0044097e (유니트 일람과 같이 씀)
  void draw_element_icon(Surface8& dst, const w32::Dialog::Control& c) const;  // FUN_00441257
  // data\racecom.dat (0) / itemcom.dat (1) / magiccom.dat (2)의 idx번 설명 (FUN_004407b4)
  std::string com_text(int which, int idx);
  std::array<Bytes, 3> com_{};
  std::array<bool, 3> com_ok_{};
  // 이벤트 중 대화상자(상점)가 열려 있으면 그것, 아니면 전투, 아니면 제목 화면
  UiLayer* ui_layer() {
    if (event_ui_open()) return &event_ui_;
    if (battle_) return battle_.get();
    if (town_.active) return &town_ui_;
    return title_ ? &title_ui_ : nullptr;
  }
  const UiLayer* ui_layer() const {
    if (event_ui_open()) return &event_ui_;
    if (battle_) return battle_.get();
    if (town_.active) return &town_ui_;
    return title_ ? &title_ui_ : nullptr;
  }
  // --- FT2 마을 (게임 모드 9, event_town.cpp) ---
  struct Town {
    bool active = false;
    std::array<IndexedImage, 5> img{};
    std::array<bool, 5> ok{};
    std::array<int, 5> key{-1, -1, -1, -1, -1};  // color key (+1~: (0, 8) 픽셀)
    int n = 0;                                   // 읽은 그림 수 (4 또는 5)
    int c_bc = 0, c_b8 = 0;                      // 애니메이션 카운터 DAT_0044c9bc, DAT_0044c9b8
    uint32_t tick = 0;                           // DAT_0044c9cc
    int sel = -1;                                // 강조된 항목 DAT_0044c9c4
    bool pad = false;                            // 게임패드로 고름 (고른 장소 이름에 테두리, 엔진 추가)
    int mouse_x = 0, mouse_y = 0;
    bool ignore_click = false;                   // DAT_0044c9c8: 팝업 메뉴 뒤 첫 왼쪽 클릭 무시
    std::string banner;                          // 글 상자 (저장했습니다, 4초)
    uint32_t banner_until = 0;
  } town_;
  UiLayer town_ui_;  // 마을 팝업 메뉴·대화상자
  void town_load_images();
  void town_leave();
  void town_tick(uint32_t now);
  void town_draw(Surface8& screen);
  void town_hover(int x, int y);
  void town_open_menu();
  void town_command(int cmd);
  void town_select(int item);
  void town_saved(uint32_t now);
  void pad_town(Pad p);
  uint32_t now_ = 0;  // 마지막 update 시각
  bool event_ui_open() const { return event_ui_.dialog.active() || event_ui_.confirm.active(); }
  // 상점 대화상자나 비주얼 장면(op 34, 게임 모드 8) 동안 VM은 명령을 실행하지 않는다
  bool modal_open() override {
    return event_ui_open() || visual_active() || !event_banner_.empty() || game_end_ != 0 || !event_seq_.empty();
  }
  // ---- FT2 특수 명령의 글 상자·대화상자 (event_ft2.cpp)
  // FUN_00430750(초, 서식, …): 소리(있으면) → 가운데 글 상자, 초가 0이면 클릭까지, 아니면 그 초 또는 클릭.
  // 원본은 그 자리에서 멈추므로 차례로 실행할 일(event_seq_)에 넣는다. 일이 남아 있으면 VM은 기다린다
  std::deque<std::function<void(uint32_t)>> event_seq_;
  uint32_t event_banner_until_ = 0;
  void ft2_message(std::string text, const char* sound, int seconds);
  void event_seq_tick(uint32_t now);
  std::string unit_name(const UnitRec& r) const;  // FUN_00419bf0
  void ft2_special_08(const EventCommand& c);     // 예/아니오 (DIALOG 0x7E / '+'면 0xA3)
  void ft2_episode_title();                       // op 3B 정수 ≠ 0: "N일째" + 「에피소드」 (FUN_004420b0)
  void ft2_special_09(const EventCommand& c);     // 보수 + 경험치 배분(DIALOG 162) + 레벨업
  void ft2_level_ups();                           // 특수 09 끝: 레벨업 글 (FUN_0041a4d0)
  void ft2_battle_unit_special(const EventCommand& c);  // 29·2A·2B·2E (전투 결과 이벤트의 대상·공격자)
  bool yesno_pending_ = false;    // 특수 08: 예/아니오 결과를 VM 같음 플래그로 (창을 닫을 때)
  static constexpr int kConfirmYesNo = 0x70000;  // 확인 창 명령: 특수 08
  // 전투 결과 이벤트(BEAT/AFTER/ASSIST/WIN)의 대상 DAT_004627d8, 공격자 DAT_00462908 (칸, −1 = 없음)
  int bevt_target_ = -1, bevt_actor_ = -1;
  // DIALOG 162 경험치 배분 (FUN_00440730)
  struct ExpDialog {
    int total = 0;                 // DAT_004625e4: 나눌 경험치
    int n = 0;                     // DAT_004625d8: 파티 수 (0번 칸부터 ID ≠ 0, 최대 7)
    std::array<int, 7> alloc{};    // DAT_004620d8
    int drag = -1;                 // DAT_004621a8: 끌고 있는 막대
  } exp_;
  int exp_scale_ = 0;              // DAT_004620d0: 막대 눈금 (원본은 지우지 않고 커지기만 함)
  void exp_open(int total);
  void exp_event(w32::Dialog::Event ev);
  void exp_balance();              // 0x455 밸런스 배분
  void exp_even();                 // 0x454 균등 배분
  void exp_set(int bar, int target);  // 끌기: 막대 bar를 target으로, 나머지에서 하나씩 옮김
  void exp_draw(Surface8& screen);
  UiLayer event_ui_;              // 이벤트가 연 대화상자 (op 31 상점 DIALOG 150 → 151 / 152)
  std::vector<int> shop_items_;   // 상점 목록 (0 = 빈 줄)
  int shop_item_ = 0;             // DAT_004628bc: 고른 아이템
  std::vector<int> shop_can_;     // DAT_004628c8: 152 목록 줄마다 소지품 칸이 남았는지
  w32::Dialog shop_saved_;        // FT2: 상점에서 유니트 일람을 연 동안 둔 상점 대화상자 (닫으면 되돌림)
  bool shop_saved_open_ = false;
  int shop_buy_id() const;        // 사기 단추 (FT1 2, FT2 8001)
  void shop_event(w32::Dialog::Event ev);
  void clear_bonus_event(w32::Dialog::Event ev);  // DIALOG 124
  int bonus_stage_ = 1;                           // DAT_00454758 (처음 1)
  void battle_open_bgm_select();                  // 명령 0x6B: DIALOG 160
  void bgm_select_event(w32::Dialog::Event ev);
  int bgm_before_ = -1;                           // DAT_00460220
  void shop_refresh();
  void shop_draw(Surface8& screen);
  void load_ui_bitmaps();                                    // WALL.BMP, what.bmp (대화상자 그림)
  bool title_ = false, quit_ = false;
  bool debug_ = true;      // DAT_00452868 (엔진: 늘 켜짐)
  bool peek_ = false;      // Shift를 누르고 있음 (FT2 반투명)
  bool map_info_ = false;  // DAT_0045286c: 맵 정보 표시 (가리킨 칸의 X·Y·높이·지형)
  UiLayer title_ui_;
  IndexedImage title_img_;
  void battle_open_unit_list(int slot = -1);  // slot: 처음 볼 유닛 (게임패드 Y)
  void pad_battle(Pad p);
  void pad_dialog(Pad p);
  bool pad_cursor_init();
  bool pad_ally(int slot) const;  // 게임패드 커서가 갈 아군 칸인지
  void pad_cursor_to(int x, int y);                          // 커서를 칸으로 (가리킴 + 화면 밖이면 스크롤)
  void pad_click(bool right);                                // 커서 칸에서 마우스 클릭
  bool force_cell_ = false;                                  // screen_cell이 이 칸을 돌려줌 (패드 클릭)
  int force_x_ = 0, force_y_ = 0;
                            // 메뉴 40010 (전체 화면 모드처럼 모달)
  void unit_list_set_unit(int slot);                         // DAT_004552d8을 바꾸고 지금 쪽을 다시 채움
  void unit_list_fill_page();                                // 탭 쪽 WM_INITDIALOG
  void unit_list_event(w32::Dialog::Event ev);
  void unit_list_draw(Surface8& screen);
  void unit_list_menu(int list_id);                         // 장비 칸 두 번 누름: 팝업 메뉴 (FUN_0044138f)
  void unit_list_menu_command(int cmd);                     // 그 메뉴의 명령 (0x9C4F 벗다, 0x9C50 장비, 0x9C51/52 팔기, 유닛 ID = 건네주기)
  void unit_list_open_sell();                               // 도구 쪽 팔다 → DIALOG 153 (FUN_00442cea)
  void sell_dialog_event(w32::Dialog::Event ev);
  bool load_face_image(int id, char letter, int top_dst, IndexedImage& out) const;  // FUN_00440686                              // DIALOG 109 (FUN_00411c75)
  bool battle_swap_buttons() const;                          // ExchangeButton: 단계 0에서 단추 바꿈
  Settings settings_;
  int pending_load_ = -1;                                    // 불러올 슬롯 (−2 새 게임, −1 없음)
  void battle_menu_command(int cmd);                         // 팝업 메뉴에서 고른 명령
  void battle_banner(const std::string& text, int seconds);  // FUN_00408c41 글 상자
  void battle_draw_info(Surface8& screen);                   // FUN_0043e9d7 커서 유닛 정보 창
  void battle_magic_confirm(int cx, int cy);                 // 마법 대상 고르기와 확인 메뉴 (LAB_004132dc)
  void battle_after_action(int slot);
  void battle_anim_tick();  // 공격 애니메이션 진행 (끝나면 행동 뒤 처리)
  // 공격 애니메이션 시작 (FUN_0042a1b9). 시트가 없으면 false (애니메이션 없이 끝)
  bool battle_start_attack_anim(int slot, const UnitRec& before, const std::vector<int>& path, bool enemy,
                                bool charge = false);
  // 배우 (game/event_attack.cpp)
  int act_new(int unit, int kind, int x, int y);        // FUN_0042afa7 + FUN_0042b0f5
  AnimPlayer* act_player(Battle::Actor& a);             // 종류 1은 유닛 본 인스턴스
  Sheet* act_sheet(Battle::Actor& a);
  bool act_play(Battle::Actor& a, const Battle::ActStep& st);  // FUN_0040c9f1
  int act_time(int i, int step, int frame);             // FUN_0042a713
  void act_add_sounds(int i);                           // FUN_0042a389
  void act_start(int i);                                // FUN_004286b3
  void act_links(int i);                                // FUN_00428433 + FUN_004284db
  void act_nearest(int i, int& x, int& y, int& ddx, int& ddy);  // FUN_00429681
  void act_shadow(int i);                               // FUN_00428586
  bool act_advance(int i);                              // FUN_00429c87
  void act_done(int i);                                 // FUN_00429d4a
  void act_step(int i);                                 // FUN_00429ef6
  void act_finish(int i);                               // FUN_00428e3e
  void act_camera();                                    // FUN_00429155
  int act_slope_lift(const Battle::Actor& a, int drawn_x);
  void act_draw_base(const Battle::Actor& a, int& sx, int& sy);  // 비탈 걸음 높이 나눔 (엔진 추가)
  void act_sprites(std::vector<SpriteDraw>& sprites);
  std::string act_name(int dir, const char* base, uint8_t& flags, const Unit* u) const;  // FUN_00429014
  // 마법·아이템 애니메이션 시작 (FUN_00419eae). magic = 마법 번호 (아이템이면 아이템 표 +0x30)
  void battle_start_magic_anim(int slot, const UnitRec& before, int magic, bool enemy);
  void battle_magic_tick(uint32_t now);  // FUN_0041bed2 (끝나면 결과 표시)
  int magic_of_param(int param) const;   // 마법 번호, 1000 + 아이템이면 아이템 표 +0x30 (FUN_004233ba)
  void battle_damage_pose(int slot);     // FUN_00420031: 맞은 자세 (MIDDLE_DAMAGE 첫 그림)
  void battle_magic_sound(uint32_t now, int volume = 0);  // FUN_00436610(DAT_00453b58) (볼륨 FUN_0043692b)
  void battle_magic_sprites(std::vector<SpriteDraw>& sprites, bool overlay);  // 마법 효과 인스턴스
  void battle_magic_overlay(Surface8& screen);  // 화면을 고정한 마법의 효과 (맵 조각 위)
  // 마법 배경 (bg): 맵 대신 그리면 true. 흔들기는 scroll에 더한다
  bool battle_magic_background(Surface8& screen);
  void battle_magic_shake(int& sx, int& sy) const;
  int wav_ms(const std::string& name);    // wave\<이름>.wav 길이 (ms, 없으면 0)
  std::vector<std::pair<std::string, int>> wav_ms_cache_;
  void battle_turn_tick();  // 적 턴을 한 걸음씩
  void battle_show_results(int kind, int slot);  // 결과 표시를 시작 (대상이 없으면 바로 finish)
  void battle_result_tick(uint32_t now);
  void battle_result_finish();
  void draw_window(Surface8& screen, int x, int y, int w, int h);  // FUN_00411a61: system.apd 16px 타일 틀
  void battle_tick(uint32_t now);
  void battle_add_sprites(std::vector<SpriteDraw>& sprites);
  void battle_draw_ui(Surface8& screen);
  void battle_set_unit_pos(int slot, int x, int y);
  int pose_height(const Unit& u) const;

  const GameFS& fs_;
  Game game_;
  FieldScene field_;
  bool map_loaded_ = false;
  bool map_released_ = false;  // op 0A −1 (FUN_00410c22(−1)): 맵을 놓음 → 맵·유닛을 그리지 않음 (게임 오버)
  int map_no_ = -1;  // 마지막으로 읽은 맵 번호 (op 0A)
  MessageBox box_;
  Sheet system_sheet_;  // sprite\system.apd (DAT_00452818): 그림자·상태 아이콘
  GameTables tables_;   // 종족 표 +0x38(c18) = 그림자 크기
  bool tables_ok_ = false;
  EventVM vm_;
  PaletteFader fader_;
  Palette palette_out_{};
  std::map<int, std::unique_ptr<Sheet>> race_sheets_;   // DAT_00468240 (종족별)
  std::vector<std::unique_ptr<Sheet>> object_sheets_;   // DAT_00462430 (20칸)
  Sheet* last_object_sheet_ = nullptr;                   // DAT_00454588 (마지막으로 읽은 APD)
  std::vector<std::unique_ptr<Sheet>> retired_sheets_;   // op 07로 바뀐 이전 종족 시트 (참조가 남을 수 있음)
  std::array<std::unique_ptr<Unit>, 50> units_;
  int scroll_x_ = 0, scroll_y_ = 0;  // DAT_00460690/94
  // op 12 스크롤
  int scroll_dx_ = 0, scroll_dy_ = 0, scroll_tx_ = -1, scroll_ty_ = -1;
  uint32_t scroll_interval_ = 0, scroll_last_ = 0, scroll_dist_ = 0;
  std::vector<std::string> log_;
  SoundSystem* sound_ = nullptr;
  // CG 표시 (op 32/33): 그림을 화면 가운데에 그리고 맵은 그리지 않는다 (DAT_004628f0)
  bool picture_ = false;
  bool picture_visual2_ = false;  // 그림 화면이 FT2 비주얼 장면(op 34)이면 글 면을 덮지 않음
  // FT2 op 32는 백버퍼를 지우고 그림만 내보낸다. 글 면은 다음 얼굴·대사 명령이 다시 합칠 때까지 화면에 없다
  bool picture_box_hidden_ = false;
  Surface8 picture_screen_;
  Palette saved_target_{};  // op 32·34에서 저장한 목표 팔레트 (0x4624B0)
  FontLibrary* fonts_lib_ = nullptr;
  std::unique_ptr<VisualPlayer> visual_;  // op 34 비주얼 장면 (FT1)
  std::unique_ptr<VisualPlayer2> visual2_;  // op 34 비주얼 장면 (FT2)
  int global_473ee4_ = 0;    // 특수 28
  int global_44923c_ = 0;  // FT2 특수 17: 지진 세기 (0이면 없음, FUN_00408580)
  int quake_rng_[3] = {1, 2, 3};  // 지진 흔들기 난수 (원본 FUN_0042f410 식, 게임 난수와 따로)
  int quake_rand(int n);
  uint64_t storm_tick_ = 0;  // 맵 0x23·0x24·0x25·0x4E 하늘: 마지막으로 돈 게임 틱 (60틱/초, ddraw.ini maxgameticks=60)
  uint32_t mine_tick_ms_ = 0;  // 맵 0x36 광차 애니메이션의 마지막 움직임 시각 (DAT_004493cc)
  GameState state_;
  Next next_ = Next::None;
};

}  // namespace ft
