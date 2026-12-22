// 원본의 Win32 메뉴·대화상자를 게임 화면(8비트 팔레트) 안에 Windows 95/98 모양으로 그린다.
// 원본은 8비트 창 모드라 GDI가 팔레트 0~9, 246~255의 Windows 시스템 색으로 그린다 (set_static_colors).
// 글꼴: 메뉴 = 굴림 9pt (gulim_12), 대화상자 System 글꼴 = 굴림 굵게 16px (gulim_b_16). tools/make_fonts.py
// 문서: docs/UI_PLAN.md 1단계
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "core/bmp.h"
#include "core/font.h"
#include "core/surface.h"

namespace ft::w32 {

// Windows 시스템 색 (8비트 기본 팔레트)
enum : uint8_t {
  kBlack = 0,
  kNavy = 4,      // 선택 항목, 제목 막대 (COLOR_HIGHLIGHT, COLOR_ACTIVECAPTION)
  kFace = 7,      // C0C0C0 (COLOR_3DFACE, COLOR_MENU)
  kShadow = 248,  // 808080 (COLOR_3DSHADOW, COLOR_GRAYTEXT)
  kWhite = 255,   // COLOR_3DHILIGHT
};
void set_static_colors(Palette& p);

// 글꼴과 글 그리기. 글에서 '&' 다음 글자는 밑줄 (니모닉), "&&"는 '&'
class Ui {
 public:
  explicit Ui(FontLibrary& fonts) : fonts_(fonts) {}
  const BitmapFont& menu_font() { return fonts_.get("gulim", 12); }
  const BitmapFont& dialog_font() { return fonts_.get("gulim_b", 16); }
  static std::string strip(std::string_view s);  // '&' 제거
  int width(const BitmapFont& f, std::string_view s) { return f.measure(strip(s)); }
  void text(Surface8& dst, const BitmapFont& f, int x, int y, std::string_view s, uint8_t color);
  // 회색 글 (쓸 수 없음): 흰색을 (1, 1) 아래에 깔고 회색 (DrawState DSS_DISABLED)
  void gray_text(Surface8& dst, const BitmapFont& f, int x, int y, std::string_view s);

 private:
  FontLibrary& fonts_;
};

// 3D 테두리
void fill(Surface8& dst, Rect r, uint8_t c);
void edge_raised(Surface8& dst, Rect r);   // 바깥 (면색/검정), 안 (흰색/회색): 창·메뉴·버튼
void edge_sunken(Surface8& dst, Rect r);   // 눌린 버튼·입력 칸

// 팝업 메뉴 (TrackPopupMenu). 항목 글의 '\t' 뒤는 단축키 열
struct MenuItem {
  std::string text;
  int command = 0;
  bool enabled = true;
  bool separator = false;
  bool popup = false;            // 하위 메뉴 (▶)
  bool checked = false;          // 체크 표시 (CheckMenuItem MF_CHECKED)
  std::vector<MenuItem> sub{};  // {}: 하위 메뉴 없는 {글, 명령} 초기화에서 clang 경고가 나지 않게
};

class MenuStack {
 public:
  // (x, y)에 연다 (TPM_LEFTALIGN | TPM_TOPALIGN, 화면 밖이면 안으로). modal = 메뉴 밖을 눌러도 닫히지 않음
  // (FUN_004153fe: TPM_RETURNCMD 결과가 0이면 다시 띄움)
  void open(Ui& ui, std::vector<MenuItem> items, int x, int y, bool modal = false);
  void close() { levels_.clear(); }
  bool active() const { return !levels_.empty(); }
  bool modal() const { return modal_; }
  void hover(int x, int y);
  // 클릭: 고른 명령 (> 0), 0 = 아무 것도 아님 (회색·하위 메뉴 열기), −1 = 메뉴 밖 (닫힘, modal이면 그대로)
  int click(int x, int y);
  // 가장 깊은 메뉴의 n번째 항목 (구분선 포함 번호). 하위 메뉴면 연다. 고른 명령 또는 0
  int pick(int index);
  const std::vector<MenuItem>& items() const { return levels_.back().items; }  // 가장 깊은 메뉴
  // 키보드·게임패드 (Win32 메뉴의 방향키·Enter·Esc): 위아래 = 항목(구분선 건너뜀), 오른쪽 = 하위 메뉴 열기,
  // 왼쪽 = 하위 메뉴 닫기, 결정 = 고른 명령(> 0) 또는 0, 취소 = 하위 메뉴면 닫고 false, 맨 위면 모두 닫고 true
  void key_move(int d);
  void key_right();
  void key_left();
  int key_enter();
  bool key_cancel();
  size_t depth() const { return levels_.size(); }
  void draw(Surface8& dst, Ui& ui) const;

 private:
  struct Level {
    std::vector<MenuItem> items;
    int x = 0, y = 0, w = 0, h = 0;
    int accel_x = 0;           // 단축키 열 (왼쪽 기준)
    std::vector<int> row_y, row_h;
    int hover = -1;
  };
  Level layout(Ui& ui, std::vector<MenuItem> items, int x, int y, int parent_right, int parent_left) const;
  int hit(const Level& l, int x, int y) const;
  int activate(size_t level, int index);
  std::vector<Level> levels_;
  bool modal_ = false;
  Ui* ui_ = nullptr;
};

// 대화상자 126 '확인' (FUN_00408415 / FUN_00408443): 그림(bmp\what.bmp) + 글 + 예/아니오.
// 글이 '*'로 시작하면 예가 기본 단추. 결과 6 = 예, 7 = 아니오
struct DialogTemplate;
class ConfirmDialog {
 public:
  void open(std::string text, const IndexedImage* icon);
  // 원본 템플릿 배치로 (FT2 DIALOG 126 / 163: 정적 1058, 예 6, 아니오 7, 그림 단추 1059)
  void open(std::string text, const IndexedImage* icon, const DialogTemplate& t);
  bool active() const { return active_; }
  void close() { active_ = false; }
  int click(Ui& ui, int x, int y);  // 누른 단추 6 / 7, 아니면 0 (닫지 않음)
  int default_button() const { return default_; }
  // 포커스 (처음 = 기본 단추). 게임패드 왼쪽·오른쪽으로 옮기고 결정이면 focus()를 누른다
  int focus() const { return focus_; }
  void focus_toggle() { focus_ = focus_ == 6 ? 7 : 6; }
  void draw(Surface8& dst, Ui& ui) const;

 private:
  Rect frame() const;
  Rect button(int id) const;  // 화면 좌표
  bool active_ = false;
  std::string text_;
  // 배치 (대화상자 안쪽 좌표, 픽셀). 기본은 FT1 DIALOG 126
  int dw_ = 154 * 2, dh_ = 64 * 2;
  Rect text_r_{51 * 2, 9 * 2, 96 * 2, 16 * 2};
  bool text_center_ = false;
  Rect yes_r_{48 * 2, 41 * 2, 44 * 2, 16 * 2}, no_r_{103 * 2, 41 * 2, 44 * 2, 16 * 2};
  Rect pic_r_{8 * 2, 8 * 2, 32 * 2, 48 * 2};
  std::string title_ = "\xC8\xAE\xC0\xCE";  // 확인
  int default_ = 7;
  int focus_ = 7;
  const IndexedImage* icon_ = nullptr;
};

// ---------------------------------------------------------------- 대화상자 (DialogBoxParam)
// 원본 RT_DIALOG 템플릿 (실행할 때 게임 폴더의 Ft.exe에서 읽는다, exetext). 좌표는 대화상자 단위 (DLU)
struct DialogControl {
  int id;
  const char* cls;  // BUTTON, STATIC, LISTBOX, SysTabControl32
  uint32_t style;
  const char* text;  // CP949
  int x, y, w, h;
};
struct DialogTemplate {
  int id;
  const char* title;
  uint32_t style;
  int x, y, w, h;
  const DialogControl* ctrls;
  int n;
  const char* font = nullptr;  // 템플릿 글꼴 (FT1 System, FT2 굴림)
  int font_pt = 0;
};
// 지금 게임(select_dialog_templates)의 원본 대화상자 템플릿. 없으면 nullptr
const DialogTemplate* find_dialog_template(int id);
void select_dialog_templates(bool ft2);  // EventScene이 게임에 맞춰 고른다 (기본 FT1)

// 템플릿 글꼴이 "System"이라 한국어 Windows의 시스템 글꼴(평균 폭 8, 높이 16)로 DLU 1 = 가로 2px, 세로 2px.
// 창은 화면 가운데 (DS_CENTER), 화면보다 크면 위쪽을 맞춘다 (Windows가 작업 영역 위로 밀어 올림)
// 게임패드 포커스 테두리 (대화상자 포커스와 같은 모양, 엔진 추가). 마을의 패드로 고른 장소에도 쓴다
void draw_pad_frame(Surface8& d, Rect r);

class Dialog {
 public:
  enum class Kind { Push, Check, Radio, Group, OwnerButton, Static, ListBox, Tab, Edit };
  // BN_CLICKED, LBN_SELCHANGE, LBN_DBLCLK, EN_CHANGE (스핀으로 값이 바뀜)
  // kPadLeft/kPadRight: 게임패드 좌우를 받는 소유자 그리기 단추 (pad_focus, 엔진 추가)
  enum Notify : int { kClicked = 0, kSelChange = 1, kDblClk = 2, kChange = 3, kPadLeft = 4, kPadRight = 5 };
  struct Control {
    int id = -1;
    Kind kind = Kind::Static;
    uint32_t style = 0;
    std::string text;
    Rect r;  // 화면 좌표
    bool enabled = true, visible = true, checked = false, is_default = false;
    int page = -1;  // 탭 쪽 (−1 = 늘 보임)
    // 목록 상자
    int count = 0, sel = -1, top = 0, item_h = 16;
    std::vector<std::string> strings;  // 소유자 그리기가 아닌 목록의 글 (LB_ADDSTRING)
    // 탭
    std::vector<std::string> tabs;
    int tab = 0;
    // 숫자 입력 칸 + 스핀 (CreateUpDownControl, UDS_ALIGNRIGHT | UDS_SETBUDDYINT): 값은 text
    bool spin = false;
    int spin_min = 0, spin_max = 0;
    bool pad_focus = false;  // 소유자 그리기 단추를 게임패드 포커스에 넣음 (엔진 추가)
  };
  struct Event {
    int id = 0;
    int code = -1;  // −1 = 없음
  };
  // 소유자 그리기 (WM_DRAWITEM): 목록 항목(index ≥ 0) 또는 단추(index −1)
  using OwnerDraw = std::function<void(Surface8&, const Control&, int index, Rect r, bool selected)>;

  void open(const DialogTemplate& t);
  void close() { active_ = false; }
  bool active() const { return active_; }
  int template_id() const { return tmpl_ ? tmpl_->id : 0; }
  void set_title(std::string t) { title_ = std::move(t); }  // SetWindowText
  void set_text(int id, std::string t) {                     // SetDlgItemText (없는 ID는 무시)
    if (Control* c = item(id)) c->text = std::move(t);
  }
  // 탭 쪽 대화상자 (WS_CHILD 템플릿)를 탭 컨트롤 안에 붙인다 (쪽 번호 page)
  void add_page(const DialogTemplate& t, int tab_id, int page);
  Control* item(int id);  // 같은 ID가 여럿이면 보이는 것
  const Control* item(int id) const;
  const std::vector<Control>& controls() const { return ctrls_; }
  Rect frame() const { return frame_; }
  Rect client() const;
  void set_default(int id);
  int default_button() const;
  // 목록: 항목 수, 고르기 (보이게 굴림)
  bool shown_control(const Control& c) const { return shown(c); }
  void list_reset(int id, int count);
  // 글 목록으로 채움 (LB_RESETCONTENT + LB_ADDSTRING). 소유자 그리기가 아니면 이 글을 그린다
  void list_set(int id, std::vector<std::string> items);
  void list_select(int id, int index);
  // 마우스 누름. dbl = 두 번 누름. 자동 체크·라디오·목록 선택·굴림은 여기서 바꾼다
  Event click(int x, int y, bool dbl = false);
  void wheel(int x, int y, int delta);  // delta > 0 = 위로
  // 게임패드: 방향 = 포커스 이동 (목록이면 위아래로 항목, 탭이면 좌우로 쪽, 스핀이면 위아래로 값),
  // 결정 = 포커스 컨트롤 누름 (목록은 두 번 누름). 패드를 쓰면 포커스 점선을 그린다 (마우스로 누르면 숨김)
  Event pad_dir(int dx, int dy);
  Event pad_activate();
  int focus_id() const;
  bool pad_mode() const { return pad_mode_; }  // 게임패드로 움직이는 중 (마우스로 누르면 끝)
  Event press(int id);
  // 스핀 단추 (UDM: 위 +1, 아래 −1). 값이 바뀌면 EN_CHANGE
  Event spin(int id, int delta);
  void set_spin(int id, int lo, int hi, int value);  // 컨트롤 id를 누른 것과 같음 (가운데를 클릭)
  void draw(Surface8& dst, Ui& ui, const OwnerDraw& owner = {}) const;

 private:
  static Rect dlu(int x, int y, int w, int h, int ox, int oy) { return Rect{ox + x * 2, oy + y * 2, w * 2, h * 2}; }
  // y_num / y_den: 세로 DLU 배율 (탭 쪽의 글꼴이 부모와 다를 때, 기본 1)
  void add_controls(const DialogTemplate& t, int ox, int oy, int page, int y_num = 1, int y_den = 1);
  bool shown(const Control& c) const;
  // 목록 상자 안쪽 (테두리 뺌), 굴림 막대
  static Rect list_inner(const Control& c);
  static bool list_scroll(const Control& c);
  static int list_visible(const Control& c);
  void draw_list(Surface8& dst, Ui& ui, const Control& c, const OwnerDraw& owner) const;
  bool focusable(const Control& c) const;
  void init_focus();
  int focus_ = -1;  // ctrls_ 번호
  bool pad_mode_ = false;
  bool active_ = false;
  const DialogTemplate* tmpl_ = nullptr;
  std::string title_;
  Rect frame_;
  std::vector<Control> ctrls_;
};

}  // namespace ft::w32
