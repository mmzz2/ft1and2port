#include "game/win32ui.h"
#include "core/pe.h"
#include "game/exetext.h"

#include <algorithm>
#include <deque>
#include <map>
#include <cstdlib>
#include <cstring>

namespace ft::w32 {

void set_static_colors(Palette& p) {
  // 8비트 화면의 Windows 정적 색 20개 (팔레트 0~9, 246~255)
  static const Rgb kLow[10] = {{0, 0, 0},     {128, 0, 0},   {0, 128, 0},     {128, 128, 0},   {0, 0, 128},
                               {128, 0, 128}, {0, 128, 128}, {192, 192, 192}, {192, 220, 192}, {166, 202, 240}};
  static const Rgb kHigh[10] = {{255, 251, 240}, {160, 160, 164}, {128, 128, 128}, {255, 0, 0},   {0, 255, 0},
                                {255, 255, 0},   {0, 0, 255},     {255, 0, 255},   {0, 255, 255}, {255, 255, 255}};
  for (int i = 0; i < 10; ++i) {
    p[static_cast<size_t>(i)] = kLow[i];
    p[static_cast<size_t>(246 + i)] = kHigh[i];
  }
}

// ---------------------------------------------------------------- 글

std::string Ui::strip(std::string_view s) {
  std::string out;
  for (size_t i = 0; i < s.size(); ++i) {
    if (s[i] == '&' && i + 1 < s.size()) ++i;
    out += s[i];
  }
  return out;
}

void Ui::text(Surface8& dst, const BitmapFont& f, int x, int y, std::string_view s, uint8_t color) {
  const std::string plain = strip(s);
  f.draw(dst, x, y, plain, color);
  // 니모닉 밑줄: '&' 다음 글자 아래 (글자 높이 바로 아래 한 줄)
  std::string before;
  for (size_t i = 0; i < s.size(); ++i) {
    if (s[i] == '&' && i + 1 < s.size() && s[i + 1] != '&') {
      const int x0 = x + f.measure(before);
      size_t j = i + 1;
      const size_t start = j;
      BitmapFont::next_char(s, j);
      const int w = f.measure(s.substr(start, j - start));
      dst.fill_rect(Rect{x0, y + f.ascent() + 1, w, 1}, color);
      break;
    }
    if (s[i] == '&') ++i;
    before += s[i];
  }
}

void Ui::gray_text(Surface8& dst, const BitmapFont& f, int x, int y, std::string_view s) {
  text(dst, f, x + 1, y + 1, s, kWhite);
  text(dst, f, x, y, s, kShadow);
}

// ---------------------------------------------------------------- 테두리

void fill(Surface8& dst, Rect r, uint8_t c) { dst.fill_rect(r, c); }

namespace {
void hline(Surface8& d, int x, int y, int w, uint8_t c) { d.fill_rect(Rect{x, y, w, 1}, c); }
void vline(Surface8& d, int x, int y, int h, uint8_t c) { d.fill_rect(Rect{x, y, 1, h}, c); }
void box(Surface8& d, Rect r, uint8_t tl, uint8_t br) {
  hline(d, r.x, r.y, r.w - 1, tl);
  vline(d, r.x, r.y, r.h - 1, tl);
  hline(d, r.x, r.y + r.h - 1, r.w, br);
  vline(d, r.x + r.w - 1, r.y, r.h, br);
}
}  // namespace

void edge_raised(Surface8& dst, Rect r) {
  box(dst, r, kFace, kBlack);
  box(dst, Rect{r.x + 1, r.y + 1, r.w - 2, r.h - 2}, kWhite, kShadow);
}

void edge_sunken(Surface8& dst, Rect r) {
  box(dst, r, kShadow, kWhite);
  box(dst, Rect{r.x + 1, r.y + 1, r.w - 2, r.h - 2}, kBlack, kFace);
}

// ---------------------------------------------------------------- 팝업 메뉴

namespace {
constexpr int kBorder = 3;    // 테두리 2 + 면 1
constexpr int kLeft = 18;     // 체크 표시 자리
constexpr int kRight = 16;    // ▶ 자리
constexpr int kAccelGap = 16;
constexpr int kSepH = 8;
std::pair<std::string_view, std::string_view> split_tab(std::string_view s) {
  const size_t t = s.find('\t');
  if (t == std::string_view::npos) return {s, {}};
  return {s.substr(0, t), s.substr(t + 1)};
}
}  // namespace

MenuStack::Level MenuStack::layout(Ui& ui, std::vector<MenuItem> items, int x, int y, int parent_right,
                                   int parent_left) const {
  const BitmapFont& f = ui.menu_font();
  Level l;
  l.items = std::move(items);
  const int row = std::max(f.line_height() + 5, 17);
  int label_w = 0, accel_w = 0;
  int yy = kBorder;
  for (const MenuItem& it : l.items) {
    const int h = it.separator ? kSepH : row;
    l.row_y.push_back(yy);
    l.row_h.push_back(h);
    yy += h;
    if (it.separator) continue;
    const auto [lab, acc] = split_tab(it.text);
    label_w = std::max(label_w, ui.width(f, lab));
    accel_w = std::max(accel_w, ui.width(f, acc));
  }
  l.accel_x = kBorder + kLeft + label_w + kAccelGap;
  l.w = kBorder * 2 + kLeft + label_w + (accel_w > 0 ? kAccelGap + accel_w : 0) + kRight;
  l.h = yy + kBorder;
  // 화면(640×480) 안으로. 하위 메뉴는 부모 오른쪽, 넘치면 왼쪽
  if (parent_right >= 0) {
    x = parent_right - kBorder;
    if (x + l.w > 640) x = parent_left - l.w + kBorder;
  } else if (x + l.w > 640) {
    x = 640 - l.w;
  }
  if (y + l.h > 480) y = 480 - l.h;
  l.x = std::max(0, x);
  l.y = std::max(0, y);
  return l;
}

void MenuStack::open(Ui& ui, std::vector<MenuItem> items, int x, int y, bool modal) {
  ui_ = &ui;
  modal_ = modal;
  levels_.clear();
  levels_.push_back(layout(ui, std::move(items), x, y, -1, -1));
}

int MenuStack::hit(const Level& l, int x, int y) const {
  if (x < l.x || x >= l.x + l.w || y < l.y || y >= l.y + l.h) return -2;
  for (size_t i = 0; i < l.items.size(); ++i) {
    const int ry = l.y + l.row_y[i];
    if (y >= ry && y < ry + l.row_h[i]) return l.items[i].separator ? -1 : static_cast<int>(i);
  }
  return -1;
}

int MenuStack::activate(size_t level, int index) {
  levels_.resize(level + 1);
  Level& l = levels_[level];
  l.hover = index;
  const MenuItem& it = l.items[static_cast<size_t>(index)];
  if (it.separator || !it.enabled) return 0;
  if (it.popup) {  // 하위 메뉴: 그 항목 높이에서 오른쪽에
    if (ui_) {
      Level sub = layout(*ui_, it.sub, 0, l.y + l.row_y[static_cast<size_t>(index)] - kBorder, l.x + l.w, l.x);
      levels_.push_back(std::move(sub));
    }
    return 0;
  }
  const int cmd = it.command;
  levels_.clear();
  return cmd;
}

void MenuStack::key_move(int d) {
  if (levels_.empty()) return;
  Level& l = levels_.back();
  const int n = static_cast<int>(l.items.size());
  if (n == 0) return;
  int i = l.hover;
  for (int k = 0; k < n; ++k) {
    i = i < 0 ? (d > 0 ? 0 : n - 1) : (i + d + n) % n;
    if (!l.items[static_cast<size_t>(i)].separator) break;
  }
  l.hover = i;
}

void MenuStack::key_right() {
  if (levels_.empty()) return;
  const size_t k = levels_.size() - 1;
  const int i = levels_[k].hover;
  if (i < 0) return;
  const MenuItem& it = levels_[k].items[static_cast<size_t>(i)];
  if (!it.popup || !it.enabled) return;
  activate(k, i);
  if (levels_.size() > k + 1) {
    levels_.back().hover = -1;
    key_move(1);  // 하위 메뉴의 첫 항목
  }
}

void MenuStack::key_left() {
  if (levels_.size() > 1) levels_.pop_back();
}

int MenuStack::key_enter() {
  if (levels_.empty()) return 0;
  const Level& l = levels_.back();
  if (l.hover < 0) return 0;
  const MenuItem& it = l.items[static_cast<size_t>(l.hover)];
  if (it.popup) {
    key_right();
    return 0;
  }
  return activate(levels_.size() - 1, l.hover);
}

bool MenuStack::key_cancel() {
  if (levels_.size() > 1) {
    levels_.pop_back();
    return false;
  }
  levels_.clear();
  return true;
}

void MenuStack::hover(int x, int y) {
  for (size_t k = levels_.size(); k-- > 0;) {
    const int i = hit(levels_[k], x, y);
    if (i == -2) continue;
    if (i >= 0 && levels_[k].hover != i) {
      // 하위 메뉴는 가리키면 연다 (Windows는 잠시 뒤)
      levels_.resize(k + 1);
      levels_[k].hover = i;
      const MenuItem& it = levels_[k].items[static_cast<size_t>(i)];
      if (it.popup && it.enabled) activate(k, i);
    } else if (i < 0) {
      levels_[k].hover = -1;
    }
    return;
  }
  if (!levels_.empty() && levels_.size() == 1) levels_.back().hover = -1;
}

int MenuStack::click(int x, int y) {
  for (size_t k = levels_.size(); k-- > 0;) {
    const int i = hit(levels_[k], x, y);
    if (i == -2) continue;
    if (i < 0) return 0;
    return activate(k, i);
  }
  if (!modal_) levels_.clear();
  return -1;
}

int MenuStack::pick(int index) {
  if (levels_.empty()) return 0;
  const size_t k = levels_.size() - 1;
  if (index < 0 || static_cast<size_t>(index) >= levels_[k].items.size()) return 0;
  return activate(k, index);
}

void MenuStack::draw(Surface8& dst, Ui& ui) const {
  const BitmapFont& f = ui.menu_font();
  for (const Level& l : levels_) {
    const Rect r{l.x, l.y, l.w, l.h};
    fill(dst, r, kFace);
    edge_raised(dst, r);
    for (size_t i = 0; i < l.items.size(); ++i) {
      const MenuItem& it = l.items[i];
      const int ry = l.y + l.row_y[i], rh = l.row_h[i];
      if (it.separator) {
        hline(dst, l.x + kBorder, ry + rh / 2 - 1, l.w - kBorder * 2, kShadow);
        hline(dst, l.x + kBorder, ry + rh / 2, l.w - kBorder * 2, kWhite);
        continue;
      }
      const bool sel = static_cast<int>(i) == l.hover;
      if (sel) fill(dst, Rect{l.x + kBorder, ry, l.w - kBorder * 2, rh}, kNavy);
      const auto [lab, acc] = split_tab(it.text);
      const int ty = ry + (rh - f.line_height()) / 2;
      const int lx = l.x + kBorder + kLeft, ax = l.x + l.accel_x;
      if (!it.enabled && !sel) {
        ui.gray_text(dst, f, lx, ty, lab);
        if (!acc.empty()) ui.gray_text(dst, f, ax, ty, acc);
      } else {
        const uint8_t c = !it.enabled ? kShadow : (sel ? kWhite : kBlack);
        ui.text(dst, f, lx, ty, lab, c);
        if (!acc.empty()) ui.text(dst, f, ax, ty, acc, c);
      }
      if (it.checked) {  // 체크 표시 (왼쪽 자리, 7×7)
        const uint8_t c = sel ? kWhite : (it.enabled ? kBlack : kShadow);
        static const char* const kMark[7] = {"......X", ".....XX", "X...XXX", "XX.XXX.", "XXXXX..", ".XXX...", "..X...."};
        const int cx0 = l.x + kBorder + 5, cy0 = ry + rh / 2 - 3;
        for (int yy = 0; yy < 7; ++yy)
          for (int xx = 0; xx < 7; ++xx)
            if (kMark[yy][xx] == 'X') dst.fill_rect(Rect{cx0 + xx, cy0 + yy, 1, 1}, c);
      }
      if (it.popup) {  // ▶ (폭 4, 높이 7)
        const uint8_t c = sel ? kWhite : (it.enabled ? kBlack : kShadow);
        const int axr = l.x + l.w - kBorder - 10, ay = ry + rh / 2 - 3;
        for (int k = 0; k < 4; ++k) vline(dst, axr + k, ay + k, 7 - k * 2, c);
      }
    }
  }
}

// ---------------------------------------------------------------- 확인 창 (DIALOG 126)

namespace {
// 대화상자 단위 → 픽셀: 한국어 System 글꼴(평균 폭 8, 높이 16)이라 가로·세로 모두 2배
constexpr int kCaption = 18;
}  // namespace

void ConfirmDialog::open(std::string text, const IndexedImage* icon, const DialogTemplate& t) {
  dw_ = t.w * 2;
  dh_ = t.h * 2;
  title_ = t.title ? t.title : "";
  pic_r_ = Rect{};
  for (int i = 0; i < t.n; ++i) {
    const DialogControl& c = t.ctrls[i];
    const Rect r{c.x * 2, c.y * 2, c.w * 2, c.h * 2};
    if (c.id == 1058) {
      text_r_ = r;
      text_center_ = (c.style & 0xF) == 1;  // SS_CENTER
    } else if (c.id == 6) {
      yes_r_ = r;
    } else if (c.id == 7) {
      no_r_ = r;
    } else if (c.id == 1059) {
      pic_r_ = r;
    }
  }
  open(std::move(text), pic_r_.w > 0 ? icon : nullptr);
}

void ConfirmDialog::open(std::string text, const IndexedImage* icon) {
  default_ = (!text.empty() && text[0] == '*') ? 6 : 7;
  if (!text.empty() && text[0] == '*') text.erase(0, 1);
  text_ = std::move(text);
  icon_ = icon;
  focus_ = default_;
  active_ = true;
}

Rect ConfirmDialog::frame() const {
  const int w = dw_ + kBorder * 2, h = dh_ + kBorder * 2 + kCaption;
  return Rect{(640 - w) / 2, (480 - h) / 2, w, h};
}

Rect ConfirmDialog::button(int id) const {
  const Rect f = frame();
  const int cx = f.x + kBorder, cy = f.y + kBorder + kCaption;
  const Rect& r = id == 6 ? yes_r_ : no_r_;  // FT1: 예(&Y) 48,41,44,16 / 아니오(&N) 103,41,44,16
  return Rect{cx + r.x, cy + r.y, r.w, r.h};
}

int ConfirmDialog::click(Ui& /*ui*/, int x, int y) {
  if (!active_) return 0;
  for (int id : {6, 7}) {
    const Rect b = button(id);
    if (x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h) return id;
  }
  return 0;
}

void ConfirmDialog::draw(Surface8& dst, Ui& ui) const {
  if (!active_) return;
  const Rect f = frame();
  fill(dst, f, kFace);
  edge_raised(dst, f);
  // 제목 막대 '확인'
  fill(dst, Rect{f.x + kBorder, f.y + kBorder, f.w - kBorder * 2, kCaption}, kNavy);
  const BitmapFont& mf = ui.menu_font();
  ui.text(dst, mf, f.x + kBorder + 4, f.y + kBorder + (kCaption - mf.line_height()) / 2, title_, kWhite);
  const int cx = f.x + kBorder, cy = f.y + kBorder + kCaption;
  // 그림 (단추 1059: 8,8,32,48, 소유자 그리기): 왼쪽 위 화소 색은 투명 (면색)
  if (icon_ && icon_->pixels.width() > 0) {
    const int key = icon_->pixels.at(0, 0);
    dst.blit(icon_->pixels, Rect{0, 0, icon_->pixels.width(), icon_->pixels.height()}, cx + pic_r_.x, cy + pic_r_.y, key);
  }
  // 글 (정적 1058: 51,9,96,16)
  const BitmapFont& df = ui.dialog_font();
  {
    int ty = cy + text_r_.y;  // 여러 줄 ('\n')
    size_t p = 0;
    while (p <= text_.size()) {
      const size_t e = std::min(text_.find('\n', p), text_.size());
      const std::string_view ln = std::string_view(text_).substr(p, e - p);
      const int tx = text_center_ ? cx + text_r_.x + (text_r_.w - ui.width(df, ln)) / 2 : cx + text_r_.x;
      ui.text(dst, df, tx, ty, ln, kBlack);
      ty += df.line_height();
      p = e + 1;
    }
  }
  // 단추
  for (int id : {6, 7}) {
    const Rect b = button(id);
    Rect r = b;
    if (id == default_) {  // 기본 단추: 검정 테두리
      box(dst, r, kBlack, kBlack);
      r = Rect{r.x + 1, r.y + 1, r.w - 2, r.h - 2};
    }
    fill(dst, r, kFace);
    edge_raised(dst, r);
    const char* label = id == 6 ? "\xBF\xB9(&Y)" : "\xBE\xC6\xB4\xCF\xBF\xC0(&N)";  // 예(&Y) / 아니오(&N)
    const int tw = ui.width(df, label);
    ui.text(dst, df, b.x + (b.w - tw) / 2, b.y + (b.h - df.line_height()) / 2, label, kBlack);
    if (id == focus_) {  // 포커스 점선 (처음은 기본 단추)
      const Rect fr{b.x + 4, b.y + 4, b.w - 8, b.h - 8};
      for (int k = 0; k < fr.w; k += 2) {
        dst.fill_rect(Rect{fr.x + k, fr.y, 1, 1}, kBlack);
        dst.fill_rect(Rect{fr.x + k, fr.y + fr.h - 1, 1, 1}, kBlack);
      }
      for (int k = 0; k < fr.h; k += 2) {
        dst.fill_rect(Rect{fr.x, fr.y + k, 1, 1}, kBlack);
        dst.fill_rect(Rect{fr.x + fr.w - 1, fr.y + k, 1, 1}, kBlack);
      }
    }
  }
}

// ---------------------------------------------------------------- 대화상자

namespace {

constexpr uint32_t kWsVisible = 0x10000000u, kWsDisabled = 0x08000000u, kWsGroup = 0x00020000u;
constexpr uint32_t kWsCaption = 0x00C00000u;
constexpr int kScrollW = 16;  // SM_CXVSCROLL
constexpr int kTabH = 20;     // 탭 머리 높이

// 라디오 단추 12×12 (S 회색, K 검정, W 흰색, F 면색, H 흰색 바깥)
const char* const kRadio[12] = {
    "....SSSS....", "..SSKKKKSS..", ".SKKWWWWKKH.", ".SKWWWWWWFH.", "SKWWWWWWWWFH", "SKWWWWWWWWFH",
    "SKWWWWWWWWFH", "SKWWWWWWWWFH", ".SKWWWWWWFH.", ".SFFWWWWFFH.", "..HHFFFFHH..", "....HHHH....",
};
const char* const kCheckMark[7] = {
    "......X", ".....XX", "X...XXX", "XX.XXX.", "XXXXX..", ".XXX...", "..X....",
};

void pattern(Surface8& d, int x, int y, const char* const* rows, int n, int w) {
  for (int j = 0; j < n; ++j)
    for (int i = 0; i < w; ++i) {
      const char c = rows[j][i];
      int v = -1;
      if (c == 'S') v = kShadow;
      if (c == 'K' || c == 'X') v = kBlack;
      if (c == 'W' || c == 'H') v = kWhite;
      if (c == 'F') v = kFace;
      if (v >= 0) d.fill_rect(Rect{x + i, y + j, 1, 1}, static_cast<uint8_t>(v));
    }
}

void dotted(Surface8& d, Rect fr) {
  for (int k = 0; k < fr.w; k += 2) {
    d.fill_rect(Rect{fr.x + k, fr.y, 1, 1}, kBlack);
    d.fill_rect(Rect{fr.x + k, fr.y + fr.h - 1, 1, 1}, kBlack);
  }
  for (int k = 0; k < fr.h; k += 2) {
    d.fill_rect(Rect{fr.x, fr.y + k, 1, 1}, kBlack);
    d.fill_rect(Rect{fr.x + fr.w - 1, fr.y + k, 1, 1}, kBlack);
  }
}

// 게임패드 포커스 (엔진 추가): 원본 점선은 잘 안 보이므로 컨트롤 바깥에 굵은 파란 테두리
// (Windows 기본색 252 = 0000FF, 바깥 1px는 남색 4로 어두운 배경에서도 보이게)
void pad_frame(Surface8& d, Rect fr) {
  const auto ring = [&](int o, int t, uint8_t c) {
    d.fill_rect(Rect{fr.x - o - t, fr.y - o - t, fr.w + 2 * (o + t), t}, c);
    d.fill_rect(Rect{fr.x - o - t, fr.y + fr.h + o, fr.w + 2 * (o + t), t}, c);
    d.fill_rect(Rect{fr.x - o - t, fr.y - o, t, fr.h + 2 * o}, c);
    d.fill_rect(Rect{fr.x + fr.w + o, fr.y - o, t, fr.h + 2 * o}, c);
  };
  ring(0, 3, 252);
  ring(3, 1, kNavy);
}

void arrow(Surface8& d, Rect b, bool up, uint8_t c) {
  // 굴림 단추 삼각형 (밑변 7)
  const int cx = b.x + b.w / 2, cy = b.y + b.h / 2;
  for (int k = 0; k < 4; ++k) {
    const int row = up ? cy - 2 + k : cy + 1 - k;
    d.fill_rect(Rect{cx - k, row, 2 * k + 1, 1}, c);
  }
}

bool inside(Rect r, int x, int y) { return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h; }

// 글을 폭에 맞춰 줄로 나눈다 (SS_LEFT 정적의 DrawText DT_WORDBREAK). '\n'은 줄바꿈
std::vector<std::string> wrap(const BitmapFont& f, const std::string& s, int width, bool exact = false) {
  std::vector<std::string> out;
  std::string line;
  size_t i = 0;
  while (i < s.size()) {
    if (s[i] == '\r') {
      ++i;
      continue;
    }
    if (s[i] == '\n') {
      out.push_back(line);
      line.clear();
      ++i;
      continue;
    }
    size_t j = i;
    BitmapFont::next_char(s, j);
    const std::string next = line + s.substr(i, j - i);
    // 줄바꿈 폭은 원본 System 글꼴 기준 (2바이트 글자 16px, 1바이트 8px): 원본과 같은 자리에서 줄이 바뀌게
    const auto nominal = [](const std::string& t) {
      int w = 0;
      for (size_t k = 0; k < t.size(); ++k) {
        if (static_cast<unsigned char>(t[k]) >= 0x80 && k + 1 < t.size()) {
          w += 16;
          ++k;
        } else {
          w += 8;
        }
      }
      return w;
    };
    if (!line.empty() && (exact ? f.measure(next) : nominal(next)) > width) {
      // 영문 단어는 공백에서 끊는다
      const size_t sp = line.rfind(' ');
      if (s[i] != ' ' && static_cast<unsigned char>(s[i]) < 0x80 && sp != std::string::npos && sp > 0) {
        out.push_back(line.substr(0, sp));
        line = line.substr(sp + 1);
      } else {
        out.push_back(line);
        line.clear();
        if (s[i] == ' ') {
          i = j;
          continue;
        }
      }
    }
    line += s.substr(i, j - i);
    i = j;
  }
  if (!line.empty()) out.push_back(line);
  return out;
}
}  // namespace

namespace {
bool g_ft2_templates = false;

// 원본 대화상자 템플릿은 실행할 때 게임 폴더의 Ft.exe(RT_DIALOG)에서 읽는다 (공개 배포판: 엔진에 넣지 않음).
// 글은 UTF-16 → CP949, 좌표는 대화상자 단위(DLU)
struct TemplateStore {
  const PeImage* exe = nullptr;
  bool ft2 = false;
  std::map<int, DialogTemplate> templates;
  std::map<int, std::vector<DialogControl>> ctrls;
  std::deque<std::string> strings;  // c_str()이 변하지 않게
  std::vector<int> missing;
};
TemplateStore g_store;

const char* keep(std::string s) {
  g_store.strings.push_back(std::move(s));
  return g_store.strings.back().c_str();
}

// 원본 한국어판 글 고침 (엔진 보정, 원본과 다른 점): (FT2?, 대화상자, 원래 글) → (새 글, 새 폭 DLU 또는 0)
struct TextFix {
  bool ft2;
  int dialog;
  const char* from;
  const char* to;
  int w;
};
const TextFix kTextFixes[] = {
    // 유니트 일람 - 장비: 방구 → 방어구 (목록이 x 35부터라 폭 28까지 넓힘)
    {false, 119, "\xB9\xE6\xB1\xB8", "\xB9\xE6\xBE\xEE\xB1\xB8", 28},
    // FT2 한국어판 장비 쪽: 이름표가 한 칸씩 어긋나 있다 (1036 방어구 칸에 '소지물', 1037 장비1에 '방패',
    // 1034 장비2에 '장비1', 1032 소지품에 '장비2'). 칸 내용에 맞춘다
    {true, 119, "\xBC\xD2\xC1\xF6\xB9\xB0", "\xB9\xE6\xBE\xEE\xB1\xB8", 25},  // 소지물 → 방어구
    {true, 119, "\xB9\xE6\xC6\xD0", "\xC0\xE5\xBA\xF1""1", 0},                     // 방패 → 장비1
    {true, 119, "\xC0\xE5\xBA\xF1""1", "\xC0\xE5\xBA\xF1""2", 0},                  // 장비1 → 장비2
    {true, 119, "\xC0\xE5\xBA\xF1""2", "\xBC\xD2\xC1\xF6\xC7\xB0", 0},          // 장비2 → 소지품
};

struct Reader {
  const uint8_t* d;
  size_t n;
  size_t p = 0;
  uint16_t u16() {
    if (p + 2 > n) throw FormatError("exe: 대화상자가 잘림");
    const uint16_t v = static_cast<uint16_t>(d[p] | (d[p + 1] << 8));
    p += 2;
    return v;
  }
  uint32_t u32() {
    const uint32_t lo = u16();
    return lo | (static_cast<uint32_t>(u16()) << 16);
  }
  // sz_Or_Ord: 0 = 빈 글, 0xFFFF = 번호(ord), 그 밖 = UTF-16 글
  std::string sz_or_ord(int* ord = nullptr) {
    const uint16_t c = u16();
    if (c == 0xFFFF) {
      const uint16_t v = u16();
      if (ord) *ord = v;
      return {};
    }
    std::vector<uint16_t> w;
    for (uint16_t x = c; x != 0; x = u16()) w.push_back(x);
    return utf16_to_cp949(w.data(), w.size());
  }
  void align4() { p = (p + 3) & ~size_t{3}; }
};

// 엔진이 쓰는 대화상자 (예전 tools/gen_dialogs.py의 목록과 같다). FT2는 리소스 전부
const int kFt1Dialogs[] = {107, 109, 117, 118, 119, 121, 124, 143, 144, 145, 150, 151, 152, 153, 160};
const int kFt2Dialogs[] = {107, 109, 117, 118, 119, 121, 124, 126, 143, 144, 145, 147,
                           150, 151, 152, 153, 154, 156, 160, 162, 163};

const DialogTemplate* load_template(int id) {
  bool wanted = false;
  if (g_store.ft2) {
    for (int w : kFt2Dialogs) wanted |= w == id;
  } else {
    for (int w : kFt1Dialogs) wanted |= w == id;
  }
  if (!wanted) return nullptr;
  const auto res = g_store.exe->resource(5, id);  // RT_DIALOG
  if (!res) return nullptr;
  Reader r{res->first, res->second};
  const bool ex = r.u16() == 1 && r.u16() == 0xFFFF;
  r.p = 0;
  uint32_t style = 0;
  int count = 0, x = 0, y = 0, w = 0, h = 0;
  if (ex) {
    r.p = 8;  // dlgVer, signature, helpID
    r.u32();  // exStyle
    style = r.u32();
  } else {
    style = r.u32();
    r.u32();  // exStyle
  }
  count = r.u16();
  x = static_cast<int16_t>(r.u16());
  y = static_cast<int16_t>(r.u16());
  w = static_cast<int16_t>(r.u16());
  h = static_cast<int16_t>(r.u16());
  r.sz_or_ord();  // 메뉴
  r.sz_or_ord();  // 창 클래스
  const std::string title = r.sz_or_ord();
  std::string font;
  int font_pt = 0;
  if (style & 0x40) {  // DS_SETFONT
    font_pt = r.u16();
    if (ex) r.p += 4;  // weight, italic, charset
    font = r.sz_or_ord();
  }
  std::vector<DialogControl>& cs = g_store.ctrls[id];
  for (int i = 0; i < count; ++i) {
    r.align4();
    DialogControl c{};
    uint32_t cid = 0;
    if (ex) {
      r.u32();  // helpID
      r.u32();  // exStyle
      c.style = r.u32();
    } else {
      c.style = r.u32();
      r.u32();  // exStyle
    }
    c.x = static_cast<int16_t>(r.u16());
    c.y = static_cast<int16_t>(r.u16());
    c.w = static_cast<int16_t>(r.u16());
    c.h = static_cast<int16_t>(r.u16());
    cid = ex ? r.u32() : r.u16();
    c.id = (cid >= 0xFFFF) ? -1 : static_cast<int>(cid);
    int cls_ord = -1;
    std::string cls = r.sz_or_ord(&cls_ord);
    if (cls_ord >= 0) {
      static const char* const kClasses[] = {"BUTTON", "EDIT", "STATIC", "LISTBOX", "SCROLLBAR", "COMBOBOX"};
      cls = cls_ord >= 0x80 && cls_ord <= 0x85 ? kClasses[cls_ord - 0x80] : "?";
    }
    std::string text = r.sz_or_ord();
    const uint16_t extra = r.u16();
    r.p += extra;
    for (const TextFix& f : kTextFixes)
      if (f.ft2 == g_store.ft2 && f.dialog == id && text == f.from) {
        text = f.to;
        if (f.w) c.w = f.w;
        break;
      }
    c.cls = keep(cls);
    c.text = keep(text);
    cs.push_back(c);
  }
  DialogTemplate t{};
  t.id = id;
  t.title = keep(title);
  t.style = style;
  t.x = x;
  t.y = y;
  t.w = w;
  t.h = h;
  t.ctrls = cs.data();
  t.n = static_cast<int>(cs.size());
  t.font = keep(font);
  t.font_pt = font_pt;
  return &g_store.templates.emplace(id, t).first->second;
}
}  // namespace

void select_dialog_templates(bool ft2) { g_ft2_templates = ft2; }

const DialogTemplate* find_dialog_template(int id) {
  const PeImage* exe = exetext::exe();
  if (!exe) return nullptr;
  if (g_store.exe != exe || g_store.ft2 != g_ft2_templates) {
    g_store = TemplateStore{};
    g_store.exe = exe;
    g_store.ft2 = g_ft2_templates;
  }
  auto it = g_store.templates.find(id);
  if (it != g_store.templates.end()) return &it->second;
  try {
    return load_template(id);
  } catch (const std::exception&) {
    return nullptr;
  }
}

void Dialog::open(const DialogTemplate& t) {
  tmpl_ = &t;
  title_ = t.title;
  ctrls_.clear();
  const bool caption = (t.style & kWsCaption) == kWsCaption;
  const int w = t.w * 2 + kBorder * 2, h = t.h * 2 + kBorder * 2 + (caption ? kCaption : 0);
  frame_ = Rect{(640 - w) / 2, std::max(0, (480 - h) / 2), w, h};
  const Rect c = client();
  add_controls(t, c.x, c.y, -1);
  focus_ = -1;
  pad_mode_ = false;
  active_ = true;
}

bool Dialog::focusable(const Control& c) const {
  if (!shown(c) || !c.enabled) return false;
  switch (c.kind) {
    case Kind::Push: case Kind::Check: case Kind::Radio: case Kind::ListBox: case Kind::Tab:
      return true;
    case Kind::Edit:
      return c.spin;
    case Kind::OwnerButton:
      return c.pad_focus;
    default:
      return false;
  }
}

void Dialog::init_focus() {
  // 처음 포커스: 첫 목록 상자, 없으면 기본 단추, 없으면 첫 포커스 가능 컨트롤
  focus_ = -1;
  for (size_t i = 0; i < ctrls_.size() && focus_ < 0; ++i)
    if (ctrls_[i].kind == Kind::ListBox && focusable(ctrls_[i])) focus_ = static_cast<int>(i);
  for (size_t i = 0; i < ctrls_.size() && focus_ < 0; ++i)
    if (ctrls_[i].kind == Kind::Push && ctrls_[i].is_default && focusable(ctrls_[i])) focus_ = static_cast<int>(i);
  for (size_t i = 0; i < ctrls_.size() && focus_ < 0; ++i)
    if (focusable(ctrls_[i])) focus_ = static_cast<int>(i);
}

int Dialog::focus_id() const {
  return focus_ >= 0 && static_cast<size_t>(focus_) < ctrls_.size() ? ctrls_[static_cast<size_t>(focus_)].id : 0;
}

Dialog::Event Dialog::pad_dir(int dx, int dy) {
  pad_mode_ = true;
  if (focus_ < 0 || !focusable(ctrls_[static_cast<size_t>(focus_)])) init_focus();
  if (focus_ < 0) return {};
  Control& c = ctrls_[static_cast<size_t>(focus_)];
  // 목록 안에서 위아래 (끝이면 포커스를 옮긴다). 한 줄 목록(유니트 일람 장비 칸 등)은 바로 포커스를 옮긴다:
  // 장비 칸은 고르면 선택을 지우므로(원본 LB_SETCURSEL −1) 안에서 움직이면 빠져나오지 못한다
  if (c.kind == Kind::ListBox && dy != 0 && c.count > 1) {
    const int n = c.sel < 0 ? (dy > 0 ? 0 : c.count - 1) : c.sel + dy;
    if (n >= 0 && n < c.count) {
      list_select(c.id, n);
      return Event{c.id, (c.style & 1) ? kSelChange : -1};
    }
  }
  if (c.kind == Kind::Edit && c.spin && dy != 0) return spin(c.id, -dy);  // 위 = +1
  if (c.kind == Kind::OwnerButton && c.pad_focus && dx != 0) return Event{c.id, dx > 0 ? kPadRight : kPadLeft};
  if (c.kind == Kind::Tab && dx != 0) {
    const int t = c.tab + dx;
    if (t >= 0 && t < static_cast<int>(c.tabs.size())) {
      c.tab = t;
      return Event{c.id, kSelChange};
    }
  }
  // 그 방향에서 가장 가까운 컨트롤 (진행 방향 거리 + 옆 거리 × 2)
  // 탭 컨트롤은 머리(탭 줄) 자리로 잰다: 전체 영역의 가운데로 재면 쪽 안의 위쪽 컨트롤로 내려갈 수 없다
  const auto nav = [](const Control& k) { return k.kind == Kind::Tab ? Rect{k.r.x, k.r.y, k.r.w, kTabH} : k.r; };
  const Rect cr = nav(c);
  const int cx = cr.x + cr.w / 2, cy = cr.y + cr.h / 2;
  int best = -1, best_score = 0;
  for (size_t i = 0; i < ctrls_.size(); ++i) {
    if (static_cast<int>(i) == focus_ || !focusable(ctrls_[i])) continue;
    const Rect r = nav(ctrls_[i]);
    const int vx = r.x + r.w / 2 - cx, vy = r.y + r.h / 2 - cy;
    // 가운데가 지금 컨트롤의 그 방향 가장자리를 넘어야 한다 (장비 칸에서 왼쪽 = 유니트 목록, 위에 걸친 탭 머리가 아니라)
    const int edge = dx != 0 ? cr.w / 2 : cr.h / 2;
    const int along = dx != 0 ? vx * dx : vy * dy;
    if (along <= edge) continue;
    const int score = along + 2 * std::abs(dx != 0 ? vy : vx);
    if (best < 0 || score < best_score) {
      best = static_cast<int>(i);
      best_score = score;
    }
  }
  if (best >= 0) focus_ = best;
  return {};
}

Dialog::Event Dialog::pad_activate() {
  pad_mode_ = true;
  if (focus_ < 0 || !focusable(ctrls_[static_cast<size_t>(focus_)])) init_focus();
  if (focus_ < 0) return {};
  Control& c = ctrls_[static_cast<size_t>(focus_)];
  switch (c.kind) {
    case Kind::Push:
      return Event{c.id, kClicked};
    case Kind::Check:
    case Kind::Radio: {
      const int keep = focus_;
      const Event e = click(c.r.x + c.r.w / 2, c.r.y + c.r.h / 2);
      focus_ = keep;
      pad_mode_ = true;
      return e;
    }
    case Kind::ListBox:
      if (c.sel < 0 && c.count == 1 && (c.style & 1)) list_select(c.id, 0);  // 한 줄 목록: 그 줄을 두 번 누름
      if (c.sel >= 0 && (c.style & 1)) return Event{c.id, kDblClk};
      return {};
    default:
      return {};
  }
}

void draw_pad_frame(Surface8& d, Rect r) { pad_frame(d, r); }

Rect Dialog::client() const {
  const bool caption = tmpl_ && (tmpl_->style & kWsCaption) == kWsCaption;
  const int top = kBorder + (caption ? kCaption : 0);
  return Rect{frame_.x + kBorder, frame_.y + top, frame_.w - kBorder * 2, frame_.h - top - kBorder};
}

void Dialog::add_controls(const DialogTemplate& t, int ox, int oy, int page, int y_num, int y_den) {
  for (int i = 0; i < t.n; ++i) {
    const DialogControl& d = t.ctrls[i];
    Control c;
    c.id = d.id;
    c.style = d.style;
    c.text = d.text;
    c.r = dlu(d.x, d.y, d.w, d.h, ox, oy);
    if (y_num != y_den) {  // 세로만 (엔진 글꼴은 크기가 하나라 가로를 줄이면 글이 겹친다. 넘치는 가로는 탭에서 잘림)
      c.r.y = oy + d.y * 2 * y_num / y_den;
      c.r.h = d.h * 2 * y_num / y_den;
    }
    c.visible = (d.style & kWsVisible) != 0;
    c.enabled = (d.style & kWsDisabled) == 0;
    c.page = page;
    if (std::strcmp(d.cls, "BUTTON") == 0) {
      switch (d.style & 0xF) {
        case 1: c.kind = Kind::Push; c.is_default = true; break;
        case 2: case 3: case 5: case 6: c.kind = Kind::Check; break;
        case 4: case 9: c.kind = Kind::Radio; break;
        case 7: c.kind = Kind::Group; break;
        case 0xB: c.kind = Kind::OwnerButton; break;
        default: c.kind = Kind::Push; break;
      }
    } else if (std::strcmp(d.cls, "LISTBOX") == 0) {
      c.kind = Kind::ListBox;
    } else if (std::strcmp(d.cls, "EDIT") == 0) {
      c.kind = Kind::Edit;
    } else if (std::strcmp(d.cls, "SysTabControl32") == 0) {
      c.kind = Kind::Tab;
    } else {
      c.kind = Kind::Static;
    }
    ctrls_.push_back(std::move(c));
  }
}

void Dialog::add_page(const DialogTemplate& t, int tab_id, int page) {
  const Control* tab = item(tab_id);
  if (!tab) return;
  // 탭 쪽 대화상자는 탭 컨트롤의 자식 (CreateDialogParam(부모 = 탭)): 템플릿 x, y는 탭 안쪽 기준
  const Rect r = tab->r;
  // 세로 DLU = 글꼴 높이 / 8. 굴림(FT2)은 포인트마다 높이가 달라 (96 DPI: 12pt 16px, 11pt 15px) 쪽의 글꼴이
  // 부모와 다르면 세로를 그 비율로. System(FT1)은 크기와 상관없이 16px
  const auto px = [](const DialogTemplate* x) {
    if (!x || !x->font || std::strcmp(x->font, "System") == 0 || x->font_pt <= 0) return 16;
    return (x->font_pt * 96 + 36) / 72;
  };
  const int num = px(&t), den = px(tmpl_);
  add_controls(t, r.x + t.x * 2, r.y + t.y * 2 * num / den, page, num, den);
}

Dialog::Control* Dialog::item(int id) {
  // 탭 쪽끼리 ID가 겹치므로 지금 보이는 쪽을 먼저
  if (id == -1) return nullptr;
  Control* first = nullptr;
  for (Control& c : ctrls_) {
    if (c.id != id) continue;
    if (shown(c)) return &c;
    if (!first) first = &c;
  }
  return first;
}

const Dialog::Control* Dialog::item(int id) const { return const_cast<Dialog*>(this)->item(id); }

bool Dialog::shown(const Control& c) const {
  if (!c.visible) return false;
  if (c.page < 0) return true;
  for (const Control& t : ctrls_)
    if (t.kind == Kind::Tab) return t.tab == c.page;
  return true;
}

void Dialog::set_default(int id) {
  for (Control& c : ctrls_)
    if (c.kind == Kind::Push) c.is_default = c.id == id;
}

int Dialog::default_button() const {
  for (const Control& c : ctrls_)
    if (c.kind == Kind::Push && c.is_default && shown(c) && c.enabled) return c.id;
  return 0;
}

Rect Dialog::list_inner(const Control& c) { return Rect{c.r.x + 2, c.r.y + 2, c.r.w - 4, c.r.h - 4}; }

int Dialog::list_visible(const Control& c) { return std::max(1, list_inner(c).h / std::max(1, c.item_h)); }

bool Dialog::list_scroll(const Control& c) {
  return (c.style & 0x00200000u) != 0 && c.count * c.item_h > list_inner(c).h;  // WS_VSCROLL, 넘칠 때만
}

void Dialog::list_reset(int id, int count) {
  if (Control* c = item(id)) {
    c->count = count;
    c->sel = -1;
    c->top = 0;
  }
}

void Dialog::list_set(int id, std::vector<std::string> items) {
  if (Control* c = item(id)) {
    c->count = static_cast<int>(items.size());
    c->strings = std::move(items);
    c->sel = -1;
    c->top = 0;
  }
}

void Dialog::list_select(int id, int index) {
  Control* c = item(id);
  if (!c) return;
  c->sel = (index >= 0 && index < c->count) ? index : -1;
  if (c->sel < 0) return;
  const int vis = list_visible(*c);
  if (c->sel < c->top) c->top = c->sel;
  if (c->sel >= c->top + vis) c->top = c->sel - vis + 1;
  c->top = std::clamp(c->top, 0, std::max(0, c->count - vis));
}

Dialog::Event Dialog::click(int x, int y, bool dbl) {
  Event ev;
  if (!active_ || !inside(frame_, x, y)) return ev;
  pad_mode_ = false;  // 마우스로 누르면 포커스 점선을 숨긴다
  // 맞추기 순서: 탭 쪽(위) 먼저, 그다음 템플릿 순서
  std::vector<size_t> order;
  for (int pass = 0; pass < 2; ++pass)
    for (size_t i = 0; i < ctrls_.size(); ++i)
      if ((ctrls_[i].page >= 0) == (pass == 0)) order.push_back(i);
  for (size_t i : order) {
    Control& c = ctrls_[i];
    if (!shown(c) || !c.enabled || c.kind == Kind::Static || c.kind == Kind::Group) continue;
    if (c.kind == Kind::Tab) {  // 머리만
      int tx = c.r.x + 2;
      for (size_t k = 0; k < c.tabs.size(); ++k) {
        const int tw = static_cast<int>(c.tabs[k].size()) * 8 + 12;
        if (inside(Rect{tx, c.r.y, tw, kTabH}, x, y)) {
          if (c.tab != static_cast<int>(k)) {
            c.tab = static_cast<int>(k);
            return Event{c.id, kSelChange};
          }
          return ev;
        }
        tx += tw;
      }
      continue;
    }
    if (!inside(c.r, x, y)) continue;
    if (focusable(c)) focus_ = static_cast<int>(i);
    switch (c.kind) {
      case Kind::Push:
      case Kind::OwnerButton:
        return Event{c.id, kClicked};
      case Kind::Check:
        if ((c.style & 0xF) == 3) c.checked = !c.checked;  // BS_AUTOCHECKBOX
        return Event{c.id, kClicked};
      case Kind::Radio:
        if ((c.style & 0xF) == 9) {  // BS_AUTORADIOBUTTON: 같은 무리(WS_GROUP부터)의 다른 라디오를 끔
          size_t a = i;
          while (a > 0 && !(ctrls_[a].style & kWsGroup)) --a;
          for (size_t k = a; k < ctrls_.size(); ++k) {
            if (k > a && (ctrls_[k].style & kWsGroup)) break;
            if (ctrls_[k].kind == Kind::Radio) ctrls_[k].checked = false;
          }
          c.checked = true;
        }
        return Event{c.id, kClicked};
      case Kind::Edit:
        if (c.spin && x >= c.r.x + c.r.w - 16)  // 스핀: 위 반 +1, 아래 반 −1
          return spin(c.id, y < c.r.y + c.r.h / 2 ? 1 : -1);
        return ev;
      case Kind::ListBox: {
        const Rect in = list_inner(c);
        const int vis = list_visible(c);
        const int max_top = std::max(0, c.count - vis);
        if (list_scroll(c) && x >= in.x + in.w - kScrollW) {
          const int sy = y - in.y;
          if (sy < kScrollW) c.top = std::max(0, c.top - 1);
          else if (sy >= in.h - kScrollW) c.top = std::min(max_top, c.top + 1);
          else {
            const int track = in.h - kScrollW * 2;
            const int thumb = std::max(8, track * vis / std::max(1, c.count));
            const int ty = kScrollW + (max_top > 0 ? (track - thumb) * c.top / max_top : 0);
            if (sy < ty) c.top = std::max(0, c.top - vis);
            else if (sy >= ty + thumb) c.top = std::min(max_top, c.top + vis);
          }
          return ev;
        }
        const int idx = c.top + (y - in.y) / std::max(1, c.item_h);
        if (y < in.y || idx >= c.count) return ev;
        c.sel = idx;
        list_select(c.id, idx);
        if ((c.style & 1) == 0) return ev;  // LBS_NOTIFY 없음
        return Event{c.id, dbl ? kDblClk : kSelChange};
      }
      default:
        break;
    }
  }
  return ev;
}

void Dialog::set_spin(int id, int lo, int hi, int value) {
  if (Control* c = item(id)) {
    c->spin = true;
    c->spin_min = lo;
    c->spin_max = hi;
    c->text = std::to_string(std::clamp(value, lo, hi));
  }
}

Dialog::Event Dialog::spin(int id, int delta) {
  Control* c = item(id);
  if (!c || !c->spin) return {};
  const int v = std::atoi(c->text.c_str());
  const int nv = std::clamp(v + delta, c->spin_min, c->spin_max);
  if (nv == v) return {};
  c->text = std::to_string(nv);
  return Event{id, kChange};
}

Dialog::Event Dialog::press(int id) {
  const Control* c = item(id);
  if (!c || !shown(*c) || !c->enabled) return {};
  return click(c->r.x + c->r.w / 2, c->r.y + c->r.h / 2);
}

void Dialog::wheel(int x, int y, int delta) {
  for (Control& c : ctrls_) {
    if (c.kind != Kind::ListBox || !shown(c) || !inside(c.r, x, y)) continue;
    const int max_top = std::max(0, c.count - list_visible(c));
    c.top = std::clamp(c.top - (delta > 0 ? 3 : -3), 0, max_top);
  }
}

void Dialog::draw_list(Surface8& dst, Ui& ui, const Control& c, const OwnerDraw& owner) const {
  edge_sunken(dst, c.r);
  const Rect in = list_inner(c);
  const bool sb = list_scroll(c);
  const int iw = in.w - (sb ? kScrollW : 0);
  // 항목 (창 안으로 잘라 그린다)
  Surface8 tmp(iw, in.h, kWhite);
  const BitmapFont& f = ui.dialog_font();
  for (int i = c.top; i < c.count; ++i) {
    const int y = (i - c.top) * c.item_h;
    if (y >= in.h) break;
    const Rect r{0, y, iw, c.item_h};
    const bool sel = i == c.sel;
    if (owner && (c.style & 0x30)) {  // LBS_OWNERDRAWFIXED / VARIABLE
      owner(tmp, c, i, r, sel);
    } else {
      if (sel) tmp.fill_rect(r, kNavy);
      if (static_cast<size_t>(i) < c.strings.size())  // 표준 목록: 왼쪽 2px, 고른 항목은 흰 글자
        ui.text(tmp, f, 2, y, c.strings[static_cast<size_t>(i)], sel ? kWhite : kBlack);
    }
  }
  dst.blit(tmp, Rect{0, 0, iw, in.h}, in.x, in.y);
  if (!sb) return;
  // 굴림 막대
  const int bx = in.x + iw;
  const Rect up{bx, in.y, kScrollW, kScrollW}, dn{bx, in.y + in.h - kScrollW, kScrollW, kScrollW};
  const int track = in.h - kScrollW * 2;
  for (int yy = 0; yy < track; ++yy)
    for (int xx = 0; xx < kScrollW; ++xx)
      dst.fill_rect(Rect{bx + xx, up.y + kScrollW + yy, 1, 1}, ((xx + yy) & 1) ? kFace : kWhite);
  for (const Rect& b : {up, dn}) {
    fill(dst, b, kFace);
    edge_raised(dst, b);
  }
  arrow(dst, up, true, kBlack);
  arrow(dst, dn, false, kBlack);
  const int vis = list_visible(c);
  const int max_top = std::max(0, c.count - vis);
  const int thumb = std::max(8, track * vis / std::max(1, c.count));
  const int ty = up.y + kScrollW + (max_top > 0 ? (track - thumb) * c.top / max_top : 0);
  const Rect th{bx, ty, kScrollW, thumb};
  fill(dst, th, kFace);
  edge_raised(dst, th);
}

void Dialog::draw(Surface8& dst, Ui& ui, const OwnerDraw& owner) const {
  if (!active_) return;
  const Rect f = frame_;
  fill(dst, f, kFace);
  edge_raised(dst, f);
  const Rect cl = client();
  if (tmpl_ && (tmpl_->style & kWsCaption) == kWsCaption) {
    fill(dst, Rect{f.x + kBorder, f.y + kBorder, f.w - kBorder * 2, kCaption}, kNavy);
    const BitmapFont& mf = ui.menu_font();
    ui.text(dst, mf, f.x + kBorder + 4, f.y + kBorder + (kCaption - mf.line_height()) / 2, title_, kWhite);
  }
  const BitmapFont& df = ui.dialog_font();
  const int lh = df.line_height();
  // Z 순서: 템플릿의 앞 컨트롤이 위 (뒤에서부터 그림). 탭 쪽은 탭 컨트롤의 자식이라 그 위에
  std::vector<const Control*> order;
  for (int pass = 0; pass < 2; ++pass)
    for (auto it = ctrls_.rbegin(); it != ctrls_.rend(); ++it)
      if ((it->page >= 0) == (pass == 1)) order.push_back(&*it);
  // 탭 쪽은 탭 컨트롤의 자식 창이라 탭 컨트롤 밖은 잘린다 (FT2 107의 쪽 117은 탭보다 길다).
  // 쪽을 그리기 전 화면을 두고, 끝난 뒤 탭 밖으로 나간 부분을 되돌린다
  Surface8 before_pages;
  Rect tab_rect{0, 0, 0, 0};
  bool pages_started = false;
  for (const Control* cp : order) {
    const Control& c = *cp;
    if (!shown(c)) continue;
    if (c.page >= 0 && !pages_started) {
      pages_started = true;
      for (const auto& t : ctrls_)
        if (t.kind == Kind::Tab && t.page < 0) tab_rect = t.r;
      if (tab_rect.w > 0) before_pages = dst;
    }
    const Rect r = c.r;
    switch (c.kind) {
      case Kind::Group: {
        const int gy = r.y + lh / 2, gh = r.h - lh / 2;
        // 새긴 선 (EDGE_ETCHED): 흰색을 한 칸 안쪽에, 회색을 그 위에
        box(dst, Rect{r.x + 1, gy + 1, r.w - 1, gh - 1}, kWhite, kWhite);
        box(dst, Rect{r.x, gy, r.w - 1, gh - 1}, kShadow, kShadow);
        if (!c.text.empty()) {
          const int tw = ui.width(df, c.text);
          fill(dst, Rect{r.x + 8, r.y, tw + 4, lh}, kFace);
          ui.text(dst, df, r.x + 10, r.y, c.text, kBlack);
        }
        break;
      }
      case Kind::Push: {
        Rect b = r;
        if (c.is_default) {
          box(dst, b, kBlack, kBlack);
          b = Rect{b.x + 1, b.y + 1, b.w - 2, b.h - 2};
        }
        fill(dst, b, kFace);
        edge_raised(dst, b);
        const int tw = ui.width(df, c.text);
        const int tx = r.x + (r.w - tw) / 2, ty = r.y + (r.h - lh) / 2;
        if (c.enabled) ui.text(dst, df, tx, ty, c.text, kBlack);
        else ui.gray_text(dst, df, tx, ty, c.text);
        // 포커스 점선: 패드를 쓰는 중이면 포커스 단추, 아니면 기본 단추 (처음 포커스)
        const bool focused = pad_mode_ ? focus_id() == c.id : c.is_default;
        if (focused && c.enabled) dotted(dst, Rect{r.x + 4, r.y + 4, r.w - 8, r.h - 8});
        break;
      }
      case Kind::Check:
      case Kind::Radio: {
        const int by = r.y + (r.h - 13) / 2;
        if (c.kind == Kind::Check) {
          edge_sunken(dst, Rect{r.x, by, 13, 13});
          fill(dst, Rect{r.x + 2, by + 2, 9, 9}, c.enabled ? kWhite : kFace);
          if (c.checked) pattern(dst, r.x + 3, by + 3, kCheckMark, 7, 7);
        } else {
          pattern(dst, r.x, by, kRadio, 12, 12);
          if (c.checked) {
            fill(dst, Rect{r.x + 5, by + 4, 2, 4}, kBlack);
            fill(dst, Rect{r.x + 4, by + 5, 4, 2}, kBlack);
          }
        }
        const int tx = r.x + 17, ty = r.y + (r.h - lh) / 2;
        if (c.enabled) ui.text(dst, df, tx, ty, c.text, kBlack);
        else ui.gray_text(dst, df, tx, ty, c.text);
        break;
      }
      case Kind::OwnerButton:
        if (owner) owner(dst, c, -1, r, false);
        break;
      case Kind::Edit: {
        // 읽기 전용(ES_READONLY)이라 면색 바탕. 스핀이 있으면 오른쪽 16px를 스핀이 차지 (UDS_ALIGNRIGHT)
        const int ew = c.spin ? r.w - 16 : r.w;
        edge_sunken(dst, Rect{r.x, r.y, ew, r.h});
        fill(dst, Rect{r.x + 2, r.y + 2, ew - 4, r.h - 4}, (c.style & 0x800) ? kFace : kWhite);
        const int tw = df.measure(c.text);
        int tx = r.x + 4;
        if (c.style & 2) tx = r.x + ew - 4 - tw;  // ES_RIGHT
        df.draw(dst, tx, r.y + (r.h - lh) / 2, c.text, kBlack);
        if (c.spin) {
          const Rect up{r.x + ew, r.y, 16, r.h / 2}, dn{r.x + ew, r.y + r.h / 2, 16, r.h - r.h / 2};
          for (const Rect& b : {up, dn}) {
            fill(dst, b, kFace);
            edge_raised(dst, b);
          }
          arrow(dst, up, true, kBlack);
          arrow(dst, dn, false, kBlack);
        }
        break;
      }
      case Kind::Static: {
        if (c.style & 0x1000) edge_sunken(dst, Rect{r.x, r.y, r.w, r.h});  // SS_SUNKEN (1px면 충분하나 2px로)
        const int type = static_cast<int>(c.style & 0x1F);
        // 한 줄 높이의 정적은 줄바꿈하지 않는다 (엔진 글꼴이 System 글꼴보다 조금 넓어 잘리지 않게)
        const bool multi = type == 0 && r.h >= lh * 2;
        // 테두리 있는 여러 줄 정적 (상점 설명 등): 글자가 테두리에 붙지 않게 안쪽 여백을 둔다
        const bool sunken = (c.style & 0x1000) != 0 && multi;
        // 테두리 2px 안쪽으로 왼쪽 3px·위 2px 띄움. 줄바꿈 폭(r.w - 6)은 원본과 같은 자리에서 바뀌게 그대로
        int pad_l = sunken ? 5 : 0, pad_t = sunken ? 4 : 0;
        const int pad_r = sunken ? 1 : 0, pad_b = sunken ? 2 : 0;
        const BitmapFont* tf = &df;
        int tlh = lh;
        std::vector<std::string> lines;
        if (multi) {
          const std::string t = Ui::strip(c.text);
          const int iw = r.w - pad_l - pad_r;
          lines = wrap(df, t, iw);
          while (!lines.empty() && lines.back().empty()) lines.pop_back();  // 끝의 빈 줄 ("\n\n")
          if (sunken && static_cast<int>(lines.size()) * lh > r.h - pad_t - pad_b) {
            // 원래 글꼴로 넘치면 (긴 아이템 설명은 원본도 잘림) 작은 굴림 12px로 다시 줄바꿈해 다 보이게
            const BitmapFont& sf = ui.menu_font();
            std::vector<std::string> small = wrap(sf, t, iw, true);
            while (!small.empty() && small.back().empty()) small.pop_back();
            lines = std::move(small);
            tf = &sf;
            const int avail = r.h - pad_t - pad_b, n = std::max<int>(1, static_cast<int>(lines.size()));
            tlh = std::max(sf.line_height(), std::min(lh, avail / n));  // 남는 높이는 줄 간격으로 (읽기 쉽게)
            if (n * tlh > avail) pad_t = 1;
          }
        } else {  // 줄바꿈 없는 정적 (SS_LEFTNOWORDWRAP 등): "\r\n"으로만 나눈다 (SS_NOPREFIX면 '&'를 그대로)
          const std::string t = (c.style & 0x80) ? c.text : Ui::strip(c.text);
          size_t p0 = 0;
          while (p0 <= t.size()) {
            size_t e = t.find('\n', p0);
            if (e == std::string::npos) e = t.size();
            std::string ln = t.substr(p0, e - p0);
            if (!ln.empty() && ln.back() == '\r') ln.pop_back();
            if (!ln.empty() || e < t.size()) lines.push_back(ln);
            p0 = e + 1;
          }
        }
        int ty = r.y + pad_t;
        for (const std::string& ln : lines) {
          if (ty >= r.y + r.h) break;
          const int tw = tf->measure(ln);
          int tx = r.x + pad_l;
          if (type == 1) tx = r.x + (r.w - tw) / 2;  // 0xC(SS_LEFTNOWORDWRAP)는 왼쪽
          if (type == 2) tx = r.x + r.w - tw;
          tf->draw(dst, tx, ty, ln, c.enabled ? kBlack : kShadow);
          ty += tlh;
        }
        break;
      }
      case Kind::ListBox:
        draw_list(dst, ui, c, owner);
        break;
      case Kind::Tab: {
        const Rect body{r.x, r.y + kTabH, r.w, r.h - kTabH};
        fill(dst, body, kFace);
        edge_raised(dst, body);
        int tx = r.x + 2;
        for (size_t k = 0; k < c.tabs.size(); ++k) {
          const int tw = static_cast<int>(c.tabs[k].size()) * 8 + 12;
          const bool selk = static_cast<int>(k) == c.tab;
          const Rect h{selk ? tx - 2 : tx, selk ? r.y : r.y + 2, selk ? tw + 4 : tw, kTabH - (selk ? 0 : 2) + 1};
          fill(dst, h, kFace);
          hline(dst, h.x + 2, h.y, h.w - 4, kWhite);
          vline(dst, h.x, h.y + 2, h.h - 2, kWhite);
          dst.fill_rect(Rect{h.x + 1, h.y + 1, 1, 1}, kWhite);
          vline(dst, h.x + h.w - 1, h.y + 2, h.h - 2, kBlack);
          vline(dst, h.x + h.w - 2, h.y + 1, h.h - 1, kShadow);
          dst.fill_rect(Rect{h.x + h.w - 2, h.y + 1, 1, 1}, kBlack);
          if (selk) fill(dst, Rect{h.x + 1, h.y + h.h - 1, h.w - 3, 2}, kFace);
          ui.text(dst, df, tx + 6, h.y + (kTabH - lh) / 2, c.tabs[k], kBlack);
          tx += tw;
        }
        break;
      }
    }
  }
  (void)cl;
  if (before_pages.width() == dst.width() && before_pages.height() == dst.height()) {
    const int x0 = tab_rect.x, x1 = tab_rect.x + tab_rect.w, y0 = tab_rect.y, y1 = tab_rect.y + tab_rect.h;
    for (int y = 0; y < dst.height(); ++y) {
      uint8_t* d = dst.row(y);
      const uint8_t* s = before_pages.row(y);
      for (int x = 0; x < dst.width(); ++x)
        if (x < x0 || x >= x1 || y < y0 || y >= y1) d[x] = s[x];
    }
  }
  // 게임패드 포커스 점선 (단추는 위에서 안쪽에 그림)
  if (pad_mode_ && focus_ >= 0 && static_cast<size_t>(focus_) < ctrls_.size()) {
    const Control& c = ctrls_[static_cast<size_t>(focus_)];
    if (shown(c)) {
      Rect fr{c.r.x - 1, c.r.y - 1, c.r.w + 2, c.r.h + 2};
      if (c.kind == Kind::Tab) {  // 고른 탭 머리
        int tx = c.r.x + 2;
        for (int k = 0; k < c.tab && k < static_cast<int>(c.tabs.size()); ++k)
          tx += static_cast<int>(c.tabs[static_cast<size_t>(k)].size()) * 8 + 12;
        const int tw = c.tab < static_cast<int>(c.tabs.size())
                           ? static_cast<int>(c.tabs[static_cast<size_t>(c.tab)].size()) * 8 + 12
                           : 0;
        fr = Rect{tx + 1, c.r.y + 2, tw - 2, kTabH - 4};
      } else if (c.kind == Kind::Check || c.kind == Kind::Radio) {
        fr = Rect{c.r.x + 15, c.r.y + (c.r.h - lh) / 2 - 1, c.r.w - 15, lh + 2};
      }
      // 테두리(바깥 4px 포함)를 창 안쪽에 맞춘다. FT2 유니트 일람의 장비 칸처럼 컨트롤이 창보다 넓으면 테두리가 창 밖으로 나갔다
      const Rect in = client();
      const int x0 = std::max(fr.x - 4, in.x), y0 = std::max(fr.y - 4, in.y);
      const int x1 = std::min(fr.x + fr.w + 4, in.x + in.w), y1 = std::min(fr.y + fr.h + 4, in.y + in.h);
      fr = Rect{x0 + 4, y0 + 4, x1 - x0 - 8, y1 - y0 - 8};
      if (fr.w > 0 && fr.h > 0) pad_frame(dst, fr);
    }
  }
}

}  // namespace ft::w32
