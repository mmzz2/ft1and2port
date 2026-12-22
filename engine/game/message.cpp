#include "game/message.h"
#include "game/exetext.h"

#include <algorithm>
#include <cstdio>

namespace ft {

namespace {

// FT1 화자 이름 표 (Ft.exe 0x453518, 얼굴 번호 0~29, CP949)
const ExeStr kFt1Names[30] = {
    nullptr,
    XS(0x00453A5Cu, 0x00000000u, 4),  // 1
    XS(0x00453A64u, 0x00000000u, 4),  // 2
    XS(0x00453A6Cu, 0x00449E40u, 4),  // 3
    XS(0x00453A74u, 0x00000000u, 8),  // 4
    XS(0x00453A80u, 0x00000000u, 6),  // 5
    XS(0x00453A88u, 0x00000000u, 2),  // 6
    XS(0x00453A8Cu, 0x00000000u, 4),  // 7
    XS(0x00453A94u, 0x00000000u, 8),  // 8
    "\x54\x2E\x54\x2E",  // 9
    nullptr,
    XS(0x00453AA8u, 0x00000000u, 6),  // 11
    XS(0x00453AB0u, 0x00000000u, 4),  // 12
    XS(0x00453AB8u, 0x00000000u, 6),  // 13
    XS(0x00453AC0u, 0x00000000u, 4),  // 14
    XS(0x00453AC8u, 0x00000000u, 4),  // 15
    XS(0x00453AD0u, 0x00000000u, 6),  // 16
    XS(0x00453AD8u, 0x00000000u, 4),  // 17
    XS(0x00453AE0u, 0x00000000u, 8),  // 18
    XS(0x00453AECu, 0x00000000u, 4),  // 19
    XS(0x00453AF4u, 0x00000000u, 4),  // 20
    XS(0x00453AFCu, 0x00000000u, 7),  // 21
    XS(0x00453B04u, 0x00000000u, 9),  // 22
    XS(0x00453B10u, 0x00000000u, 6),  // 23
    XS(0x00453B18u, 0x00000000u, 4),  // 24
    XS(0x00453B20u, 0x00000000u, 8),  // 25
    XS(0x00453B2Cu, 0x00000000u, 8),  // 26
    XS(0x00453B2Cu, 0x00000000u, 8),  // 27
    XS(0x00453B44u, 0x00000000u, 6),  // 28
    XS(0x00453B4Cu, 0x00000000u, 4),  // 29
};

// FT2 화자 이름 표 (backup/Ft.exe 0x449ED0). 14는 주인공 이름(op 3D로 저장한 문자열)
const ExeStr kFt2Names[30] = {
    nullptr,  // 0
    XS(0x00453A6Cu, 0x00449E40u, 4),  // 1
    XS(0x0045489Fu, 0x00449E3Cu, 2),  // 2
    XS(0x00000000u, 0x00449E34u, 6),  // 3
    XS(0x00000000u, 0x00449E2Cu, 4),  // 4
    XS(0x00000000u, 0x00449E24u, 6),  // 5
    XS(0x00000000u, 0x00449E1Cu, 6),  // 6
    XS(0x00000000u, 0x00449E14u, 4),  // 7
    nullptr,  // 8
    "\x3F\x3F\x3F",  // 9
    "\x54\x2E\x54\x2E",  // 10
    XS(0x00452F9Du, 0x00449E04u, 2),  // 11
    XS(0x00000000u, 0x00449DF8u, 8),  // 12
    XS(0x00000000u, 0x00449DF0u, 6),  // 13
    nullptr,  // 14
    XS(0x00000000u, 0x00449DE8u, 6),  // 15
    XS(0x00000000u, 0x00449DDCu, 11),  // 16
    XS(0x00000000u, 0x00449DD4u, 6),  // 17
    XS(0x00000000u, 0x00449DC8u, 9),  // 18
    XS(0x00000000u, 0x00449DB8u, 13),  // 19
    XS(0x00000000u, 0x00449DACu, 8),  // 20
    XS(0x00000000u, 0x00449DA0u, 8),  // 21
    XS(0x00000000u, 0x00449D98u, 4),  // 22
    XS(0x004556F7u, 0x00449D94u, 2),  // 23
    XS(0x00000000u, 0x00449D88u, 8),  // 24
    XS(0x00000000u, 0x00449D80u, 6),  // 25
    XS(0x00000000u, 0x00449D74u, 9),  // 26
    XS(0x00000000u, 0x00449D6Cu, 6),  // 27
    XS(0x00000000u, 0x00449D60u, 10),  // 28
    XS(0x00000000u, 0x00449D54u, 11),  // 29
};

// 원본은 wvsprintfA를 거쳐 그린다. 데이터에 '%'가 없으므로 "%%"만 처리한다.
std::string unformat(std::string_view s) {
  std::string out;
  for (size_t i = 0; i < s.size(); ++i) {
    out += s[i];
    if (s[i] == '%' && i + 1 < s.size() && s[i + 1] == '%') ++i;
  }
  return out;
}

}  // namespace

MessageBox::MessageBox(const GameFS& fs, FontLibrary& fonts)
    : fs_(fs), game_(detect_game(fs)), text_(fonts, game_), layer_(640, 480, kLayerKey) {
  // sprite\system.apd, 팔레트 콜백 FUN_00440306: 0x5A~0x69 → 0xD0, 10~73 → 0x90, 0x4A~0x59 → 0x10
  system_ = SpriteSheet::load(fs, "system.apd", {{0xD0, 0x5A, 0x10}, {0x90, 10, 0x40}, {0x10, 0x4A, 0x10}});
  system_pal_ = system_.palette();
  common_pal_ = system_pal_;
  if (auto race = fs.read("data/race.dat")) {
    for (size_t off = 0; off + 86 <= race->size(); off += 86) race_names_.push_back(rd_cstr(*race, off, 20));
  }
}

std::string MessageBox::speaker_name(int face) const {
  if (face < 0 || face >= 30) return {};
  const char* n = (game_ == Game::FT1 ? kFt1Names : kFt2Names)[face];
  return n ? n : std::string();
}

std::string MessageBox::unit_display_name(const StageUnit& u) const {
  // 일반 유닛 번호: FT1 10, FT2 8 (FT2 FUN_00419bf0)
  if (u.id == (game_ == Game::FT1 ? 10 : 8) || u.id > 0x1D) {
    return u.race >= 0 && static_cast<size_t>(u.race) < race_names_.size() ? race_names_[u.race] : std::string();
  }
  return speaker_name(u.id);
}

bool MessageBox::blank() const {
  for (int y = 0; y < layer_.height(); ++y) {
    const uint8_t* r = layer_.row(y);
    for (int x = 0; x < layer_.width(); ++x)
      if (r[x] != kLayerKey) return false;
  }
  return true;
}

void MessageBox::clear() {
  layer_.fill(kLayerKey);
  shown_[0] = shown_[1] = 0;
  face_pal_set_[0] = face_pal_set_[1] = false;
}

// FUN_00411a61(layer, x, y, w, h): system.apd 포즈 2·5·6 / 3·0x12·7 / 4·9·8, 16픽셀 칸
void MessageBox::draw_frame(int x, int y, int w, int h) {
  const int x0 = x + 2;
  int yy = y + 2;
  auto row = [&](int left, int mid, int right) {
    system_.draw_pose(layer_, left, 0, x0, yy);
    for (int i = 1; i <= w; ++i) system_.draw_pose(layer_, mid, 0, x0 + 16 * i, yy);
    system_.draw_pose(layer_, right, 0, x0 + 16 * (w + 1), yy);
  };
  row(2, 5, 6);
  for (int r = 0; r < h; ++r) {
    yy += 16;
    row(3, 0x12, 7);
  }
  yy += 16;
  row(4, 9, 8);
}

// FUN_00440686(face, expr, top): bmp\face%02d%c.bmp, 팔레트 10~73 → 0x90, 74~89 → 0xD0(위)/0xE0(아래),
// 아래 16줄을 뺀 영역, color key 0xFF
bool MessageBox::load_face(int face, char expr, bool top, IndexedImage& out) const {
  char path[64];
  std::snprintf(path, sizeof path, "bmp/face%02d%c.bmp", face, expr);
  auto data = fs_.read(path);
  if (!data) return false;
  IndexedImage img = load_bmp(*data);
  relocate_palette(img, 0x90, 10, 0x40);
  relocate_palette(img, top ? 0xD0 : 0xE0, 0x4A, 0x10);
  const int w = img.pixels.width(), h = std::max(0, img.pixels.height() - 16);
  out.palette = img.palette;
  out.pixels = Surface8(w, h, 0);
  out.pixels.blit(img.pixels, Rect{0, 0, w, h}, 0, 0);
  return true;
}

MessageBox::Result MessageBox::face(bool top, int face, char expr) {
  const int slot = top ? 1 : 0;
  const bool ft2 = game_ == Game::FT2;
  speaker_ = face;
  box_ = top ? 1 : 0;
  // 해당 절반을 지움
  const int y0 = top ? 0 : 240;
  for (int y = y0; y < y0 + 240; ++y) std::fill_n(layer_.row(y), 640, kLayerKey);
  if (ft2) {
    y_ = 0;
    text_col_ = top ? 0x23 : 0x22;
  }
  if (face == 0) {
    if (ft2) y_ = top ? 0x50 : 0x158;
    shown_[slot] = 0;
    return Result::Done;
  }
  if (shown_[slot] != 0 && shown_[slot] != face) {
    shown_[slot] = 0;
    return Result::Retry;
  }
  shown_[slot] = 0;
  draw_frame(8, top ? 0x14 : 0x144, 0x25, 7);
  if (!ft2) text_col_ = 0x22;
  if (expr >= 'a' && (top || face < 30)) {
    IndexedImage img;
    if (!load_face(face, expr, top, img)) return Result::Done;  // 원본: 줄 번호를 초기화하지 않고 끝남
    const Rect all{0, 0, img.pixels.width(), img.pixels.height()};
    if (top && ft2) layer_.blit_flip(img.pixels, all, 0x10, 0, 0xFF, 1);  // FT2: 위 얼굴은 좌우 반전 (DDBLTFX_MIRRORLEFTRIGHT)
    else if (top) layer_.blit(img.pixels, all, 0x10, 0, 0xFF);
    else layer_.blit(img.pixels, Rect{0, 0, img.pixels.width(), img.pixels.height()}, 0x180, 0x130, 0xFF);
    face_pal_[slot] = img.palette;
    for (int i = 0x90; i < 0xD0; ++i) common_pal_[i] = img.palette[i];  // FUN_00449f04(face, 0x90, 0x40)
    face_pal_set_[slot] = true;
    text_col_ = 0x14;
    shown_[slot] = face;
  }
  if (!ft2) line_ = 0;
  return Result::Done;
}

void MessageBox::text(std::string_view line) {
  if (game_ == Game::FT2) {
    text_ft2(line);
    return;
  }
  int x = (box_ == 0 ? 3 : 0x24 - text_col_) * 16;
  // 엔진 보정 (사용자 요청): 위 창에 얼굴이 없으면(글자 칸 0x22) 원본 식으로는 x = 32라 이름이 창 테두리에 붙는다.
  // 아래 창과 같은 시작 위치(3칸)로 맞춘다
  if (box_ == 1 && text_col_ == 0x22) x = 3 * 16;
  int y = (box_ == 0 ? 0x130 : 0) + line_ * 20 + 0x28;
  Rect last{};
  if (speaker_ != 0 && line_ == 0) {
    text_.set(0x10, 0x1A, 1);
    std::string name;
    if (speaker_ < 30) {
      name = speaker_name(speaker_);
    } else if (const StageUnit* u = find_unit ? find_unit(speaker_) : nullptr) {
      name = unit_display_name(*u);
    }
    text_.draw(layer_, x - 18, y, unformat(name));
    ++line_;
    y += 20;
    text_.set(0x10, 0x1E, 1);
    text_.draw(layer_, x - 18, y, "[");
  }
  size_t p = 0;
  while (p < line.size() && line[p] != '\0') {
    if (line[p] == '[') {
      const char code = p + 1 < line.size() ? line[p + 1] : 0;
      int v = 0;
      size_t q = p + 2;
      while (q < line.size() && line[q] != ']') v = line[q++] - '0' + v * 10;
      if (code == 'C') {
        text_.set(-1, v == 0 ? 0x1E : v, -1);
      } else if (code == 'S') {
        if (v == 0) v = 0x10;
        text_.set(v, -1, -1);
        if (last.y + last.h != 0) y = last.y + last.h - v - 2;
      }
      p = q + 1;
    } else {
      size_t q = p;
      while (q < line.size() && line[q] != '\0' && line[q] != '[') BitmapFont::next_char(line, q);
      last = text_.draw(layer_, x, y, unformat(line.substr(p, std::min<size_t>(q - p, 0x103))));
      x = last.x + last.w - 4;
      p = q;
    }
  }
  ++line_;
}

// FT2 op 06 (FUN_0043d1f0): y를 직접 이어 가며, 줄 높이 = 그 줄 조각들의 ascent 최댓값 + 5
void MessageBox::text_ft2(std::string_view line) {
  int x = (speaker_ == 0 ? 4 : (box_ != 0 ? 0x26 - text_col_ : 3)) * 16;
  int max_ascent = 0, last_ascent = 0;
  Rect last{};
  if (speaker_ != 0 && y_ == 0) {
    y_ = (box_ == 0 ? 0x130 : 0) + 0x28;
    text_.set(0x10, 0x1A, 1);
    std::string name;
    if (speaker_ == 0x0E) {
      name = hero_name;
    } else if (speaker_ < 30) {
      name = speaker_name(speaker_);
    } else if (const StageUnit* u = find_unit ? find_unit(speaker_) : nullptr) {
      name = unit_display_name(*u);
    }
    text_.draw(layer_, x - 18, y_, unformat(name));
    y_ += 0x15;
    text_.set(0x10, 0x1E, 1);
    text_.draw(layer_, x - 18, y_, XS(0x004538DFu, 0x0044C3F0u, 2).c());  // 「
  }
  size_t p = 0;
  while (p < line.size() && line[p] != '\0') {
    if (line[p] == '[') {
      const char code = p + 1 < line.size() ? line[p + 1] : 0;
      int v = 0;
      size_t q = p + 2;
      while (q < line.size() && line[q] != ']') v = line[q++] - '0' + v * 10;
      if (code == 'C') {
        text_.set(-1, v == 0 ? 0x1E : v, -1);
      } else if (code == 'S') {
        if (v == 0) v = 0x10;
        text_.set(v, -1, -1);
        if (last.y + last.h != 0) y_ = last_ascent - v + last.y + 3;
      }
      p = q + 1;
    } else {
      size_t q = p;
      while (q < line.size() && line[q] != '\0' && line[q] != '[') BitmapFont::next_char(line, q);
      last = text_.draw(layer_, x, y_, unformat(line.substr(p, q - p)), &last_ascent);
      x = last.x + last.w - 4;
      max_ascent = std::max(max_ascent, last_ascent);
      p = q;
    }
  }
  y_ += max_ascent + 5;
}

void MessageBox::draw(Surface8& screen) const {
  screen.blit(layer_, Rect{0, 0, 640, 480}, 0, 0, kLayerKey);
}

void MessageBox::apply_palette(Palette& pal, bool with_common) const {
  if (with_common) for (int i = 0x90; i < 0xD0; ++i) pal[i] = common_pal_[i];
  for (int i = 0x10; i < 0x20; ++i) pal[i] = system_pal_[i];
  if (face_pal_set_[1]) for (int i = 0xD0; i < 0xE0; ++i) pal[i] = face_pal_[1][i];
  if (face_pal_set_[0]) for (int i = 0xE0; i < 0xF0; ++i) pal[i] = face_pal_[0][i];
}

std::vector<DialogStep> parse_dialog_script(std::string_view src) {
  std::vector<DialogStep> out;
  size_t p = 0;
  while (p < src.size()) {
    size_t e = src.find('\n', p);
    if (e == std::string_view::npos) e = src.size();
    std::string line(src.substr(p, e - p));
    p = e + 1;
    while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
    if (line.empty() || line[0] == '#') continue;
    DialogStep st;
    char kind[32] = {}, expr[8] = {};
    int face = 0;
    if (std::sscanf(line.c_str(), "%31s", kind) != 1) continue;
    const std::string k = kind;
    if (k == "face_top" || k == "face_bottom") {
      const int n = std::sscanf(line.c_str(), "%*s %d %7s", &face, expr);
      if (n < 1) throw FormatError("대화 스크립트: " + line);
      st.kind = k == "face_top" ? DialogStep::Kind::FaceTop : DialogStep::Kind::FaceBottom;
      st.face = face;
      st.expr = n >= 2 ? expr[0] : 0;
    } else if (k == "text" || k == "name") {
      st.kind = k == "text" ? DialogStep::Kind::Text : DialogStep::Kind::SetName;
      const std::string hex = line.size() > 5 ? line.substr(5) : std::string();
      for (size_t i = 0; i + 1 < hex.size(); i += 2) {
        st.text += static_cast<char>(std::stoi(hex.substr(i, 2), nullptr, 16));
      }
    } else if (k == "click") {
      st.kind = DialogStep::Kind::Click;
    } else {
      throw FormatError("대화 스크립트: 알 수 없는 명령 " + k);
    }
    out.push_back(std::move(st));
  }
  return out;
}

bool DialogPlayer::step_frame(MessageBox& box) {
  while (pos_ < steps_.size()) {
    const DialogStep& st = steps_[pos_];
    switch (st.kind) {
      case DialogStep::Kind::FaceTop:
      case DialogStep::Kind::FaceBottom:
        if (box.face(st.kind == DialogStep::Kind::FaceTop, st.face, st.expr) == MessageBox::Result::Retry) {
          return false;  // 다음 프레임에 같은 명령
        }
        break;
      case DialogStep::Kind::Text:
        box.text(st.text);
        break;
      case DialogStep::Kind::SetName:
        box.hero_name = st.text;
        break;
      case DialogStep::Kind::Click:
        ++pos_;
        return true;
    }
    ++pos_;
  }
  return false;
}

}  // namespace ft
