#include "game/visual.h"
#include "game/exetext.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "core/audio.h"
#include "core/font.h"
#include "core/gamefs.h"
#include "game/event_scene.h"
#include "game/rules.h"

namespace ft {

namespace {

// DAT_004550d8: op 34 번호 → (장면, 부분 장면)
constexpr int kIndex[12][2] = {{0, 0}, {1, 0}, {1, 1}, {2, 1}, {2, 2}, {3, 0},
                               {3, 1}, {3, 2}, {4, 0}, {5, 0}, {6, 0}, {7, 0}};
// DAT_00454fd8: 장면별 시간 (FUN_004388bc)
int type_ms(int type, int n) {
  switch (type) {
    case 0: return n == 0 ? 120000 : 0;
    case 1: return n == 0 ? 9000 : n == 1 ? 19000 : 0;
    case 5: return n == 0 ? 70000 : n == 1 ? 90000 : n == 2 ? 150000 : 0;
    default: return 0;
  }
}

bool in_rect(const int r[4], int x, int y) { return x >= r[0] && x < r[2] && y >= r[1] && y < r[3]; }

bool lead_byte(uint8_t c) { return c >= 0x81 && c <= 0xFE; }  // IsDBCSLeadByte (CP949)

}  // namespace

// ---------------------------------------------------------------- 이미지·레이어

void VisualPlayer::free_image(int slot) {
  if (slot >= 0 && slot < 256) images_[static_cast<size_t>(slot)] = Image{};
}

bool VisualPlayer::load_image(int slot, const std::string& name) {
  if (slot < 0 || slot > 255 || name.empty()) return false;
  free_image(slot);
  auto data = fs_.read("bmp/" + name + ".bmp");
  if (!data) return false;
  try {
    images_[static_cast<size_t>(slot)].img = load_bmp(*data);
    images_[static_cast<size_t>(slot)].ok = true;
  } catch (const std::exception&) {
    return false;
  }
  return true;
}

void VisualPlayer::blit(int layer, int dx, int dy, int img, int sx, int sy, int w, int h) {
  // FUN_004033fb → FUN_0044a7a2: 원본 사각형을 이미지 범위로 자르고(대상 위치는 그대로) 불투명 복사
  if (layer < 0 || layer > 3 || img < 0 || img > 255 || !images_[static_cast<size_t>(img)].ok) return;
  const Surface8& src = images_[static_cast<size_t>(img)].img.pixels;
  const int x0 = std::max(sx, 0), y0 = std::max(sy, 0);
  const int x1 = std::min(sx + w, src.width()), y1 = std::min(sy + h, src.height());
  if (x1 <= x0 || y1 <= y0) return;
  layers_[static_cast<size_t>(layer)].s.blit(src, Rect{x0, y0, x1 - x0, y1 - y0}, dx, dy);
}

void VisualPlayer::clear(int layer) {
  if (layer < 0 || layer > 3) return;
  Layer& l = layers_[static_cast<size_t>(layer)];
  l.s.fill(static_cast<uint8_t>(l.key < 1 ? 0 : l.key));
}

void VisualPlayer::order(std::initializer_list<int> l) {
  order_.clear();
  for (int v : l)
    if (v >= 0 && v < 4) order_.push_back(v);
}

void VisualPlayer::move(int layer, int img, int sx, int sy, int dx, int dy, int dur, uint16_t flags) {
  Layer& l = layers_[static_cast<size_t>(layer)];
  l.sx = sx;
  l.sy = sy;
  if (img == -1 || (flags & 0x10)) {  // 레이어 위치를 옮길 때는 반대 방향
    l.dx = -dx;
    l.dy = -dy;
  } else {
    l.dx = dx;
    l.dy = dy;
  }
  l.cx = sx;
  l.cy = sy;
  l.img = img;
  l.t0 = (flags & 2) ? now_ : 0;
  l.dur = dur;
  l.flags = flags;
}

void VisualPlayer::move_start(int layer, bool on) {
  Layer& l = layers_[static_cast<size_t>(layer)];
  if (on) {
    l.flags |= 2;
    l.t0 = now_;
  } else {
    l.flags &= static_cast<uint16_t>(~2);
  }
}

void VisualPlayer::reset_moves() {
  for (Layer& l : layers_) {
    l.img = l.sx = l.sy = l.dx = l.dy = l.cx = l.cy = 0;
    l.flags = 0;
    l.t0 = 0;
    l.dur = 0;
  }
}

void VisualPlayer::clip(int l, int t, int r, int b) {
  l = std::max(l, 0);
  t = std::max(t, 0);
  r = std::min(r, 640);
  b = std::min(b, 480);
  clip_ = (r > l && b > t) ? Rect{l, t, r - l, b - t} : Rect{0, 0, 0, 0};
}

// ---------------------------------------------------------------- 셀 애니메이션

bool VisualPlayer::cell(int a, int layer, int x, int y, int sx, int sy, int w, int h, int dur, int loops,
                        std::initializer_list<int> imgs) {
  if (a < 0 || a > 7 || layer < 0 || layer > 3) return false;
  CellAnim& c = cells_[static_cast<size_t>(a)];
  c = CellAnim{};
  c.layer = layer;
  c.x = x;
  c.y = y;
  c.loops = loops;
  c.flags = static_cast<uint16_t>(loops < 0 ? 1 : 3);
  for (int img : imgs) {  // FUN_00403fa1: 없는 이미지는 건너뜀
    if (img < 0 || img > 255 || !images_[static_cast<size_t>(img)].ok) continue;
    c.frames.push_back(CellFrame{img, sx, sy, w, h, dur});
  }
  return true;
}

void VisualPlayer::cell_play(int a, bool on) {
  CellAnim& c = cells_[static_cast<size_t>(a)];
  if (on) c.flags |= 4;
  else c.flags &= static_cast<uint16_t>(~4);
  c.t = 0;
}

bool VisualPlayer::cell_playing(int a) const {
  const CellAnim& c = cells_[static_cast<size_t>(a)];
  return (c.flags & 1) && (c.flags & 4);
}

bool VisualPlayer::cell_midway(int a) const {
  const CellAnim& c = cells_[static_cast<size_t>(a)];
  return (c.flags & 2) && c.cur != 0;
}

void VisualPlayer::cell_free_all() {
  for (int a = 0; a < 8; ++a) cell_free(a);
}

// ---------------------------------------------------------------- 팔레트

void VisualPlayer::pal_all(int r, int g, int b) {
  for (int i = 10; i < 0xF6; ++i)
    fader_.target[static_cast<size_t>(i)] =
        Rgb{static_cast<uint8_t>(std::min(r, 255)), static_cast<uint8_t>(std::min(g, 255)),
            static_cast<uint8_t>(std::min(b, 255))};
  fader_.fade(nullptr, 10, 0xEC, 0, now_);
}

void VisualPlayer::pal_range(int start, int count, int r, int g, int b) {
  for (int i = start; i < start + count && i < 256; ++i)
    fader_.target[static_cast<size_t>(i)] =
        Rgb{static_cast<uint8_t>(std::min(r, 255)), static_cast<uint8_t>(std::min(g, 255)),
            static_cast<uint8_t>(std::min(b, 255))};
  fader_.fade(nullptr, 10, 0xEC, 0, now_);
}

void VisualPlayer::pal_from_image(int img, int start, int count) {
  if (img < 0 || img > 255 || !images_[static_cast<size_t>(img)].ok) return;
  const Palette& p = images_[static_cast<size_t>(img)].img.palette;
  for (int i = start; i < start + count && i < 256; ++i) fader_.target[static_cast<size_t>(i)] = p[static_cast<size_t>(i)];
}

void VisualPlayer::fade(int start, int count, int speed, int mode) {
  static const Palette kBlack{};  // DAT_0046A120
  static const Palette kWhite = [] {
    Palette p;
    for (auto& e : p) e = Rgb{255, 255, 255};
    return p;
  }();  // DAT_00469D20
  const Palette* src = mode == 1 ? nullptr : mode == 2 ? &kBlack : mode == 4 ? &kWhite : nullptr;
  if (mode != 1 && mode != 2 && mode != 4) return;
  fader_.fade(src, start, count, speed, now_);
}

bool VisualPlayer::fading() const { return fader_.fading(); }

// ---------------------------------------------------------------- 글

void VisualPlayer::text_color(int r, int g, int b) {
  auto c = [](int v) { return static_cast<uint8_t>(std::min(v, 255)); };
  fader_.target[kFill] = Rgb{c(r), c(g), c(b)};
  fader_.target[kOutline] = Rgb{5, 6, 6};
}

void VisualPlayer::text_style(int size, int wrap, int spacing, int style) {
  text_size_ = size;
  wrap_ = wrap;
  spacing_ = spacing;
  style_ = style;
}

const BitmapFont* VisualPlayer::font_for(int style, int size, bool italic) {
  // 스타일 0~2 굴림체, 3~4 바탕체 (굵게 700). 굴림체 기울임 글꼴은 만들지 않았다 (데이터에 없음)
  const char* name = style < 3 ? "gulimche_b" : italic ? "batangche_bi" : "batangche_b";
  try {
    return &fonts_.get(name, size);
  } catch (const std::exception&) {
    return nullptr;
  }
}

void VisualPlayer::draw_text(Surface8& dst, int x, int y, const std::string& text_in, bool force1, bool italic_flip) {
  // FUN_0040498e → FUN_00404af3
  if (text_in.empty()) return;
  const int style = force1 ? 1 : style_;
  int size = text_size_;
  std::string text = text_in;
  if (text.size() >= 2 && text[0] == '/') {
    if (text[1] == 'L' || text[1] == 'l') {
      size = static_cast<int>(size * 1.2);
      text = text.substr(2);
    } else if (text[1] == 'S' || text[1] == 's') {
      size = static_cast<int>(size * 0.8);
      text = text.substr(2);
    }
  }
  const bool italic = (style == 3) != italic_flip;
  const BitmapFont* f = font_for(style, size, italic);
  if (!f) return;
  const int cx = f->measure(text) + 3, cy = f->line_height() + 3;
  const int fw = std::min(cx, scratch_.width()), fh = std::min(2 * cy, scratch_.height());
  for (int r = 0; r < fh; ++r) std::fill_n(scratch_.row(r), fw, static_cast<uint8_t>(kBack));
  f->draw(scratch_, 0, cy, text, 0xFF);
  auto self_blit = [&](int sx, int sy, int sw, int sh, int dx, int dy) {
    if (sw <= 0 || sh <= 0) return;
    tmp_ = Surface8(sw, sh, kBack);
    tmp_.blit(scratch_, Rect{sx, sy, sw, sh}, 0, 0);
    scratch_.blit(tmp_, Rect{0, 0, sw, sh}, dx, dy, kBack);
  };
  if (style == 1 || style == 3 || style == 4) {  // 테두리
    static constexpr int kOff[5][2] = {{2, 2}, {1, 2}, {2, 1}, {3, 2}, {2, 3}};
    for (const auto& o : kOff) self_blit(0, cy, cx, cy, o[0], o[1]);
    self_blit(1, 1, cx - 1, cy - 1, 0, 0);
  }
  for (int r = 0; r < fh; ++r) {
    uint8_t* row = scratch_.row(r);
    const uint8_t v = static_cast<uint8_t>(r < cy ? kOutline : kFill);
    for (int c = 0; c < fw; ++c)
      if (row[c] != kBack) row[c] = v;
  }
  self_blit(0, cy, cx, cy, 1, 1);
  dst.blit(scratch_, Rect{0, 0, fw, std::min(cy, scratch_.height())}, x, y, kBack);
}

void VisualPlayer::credits_load(const std::string& file) {
  // FUN_004054c9: 글을 줄로 나누고(FUN_004057e1) 640×480 쪽들에 그린다
  credits_end();
  auto data = fs_.read("data/" + file);
  if (data) {
    std::string s(data->begin(), data->end());
    s = s.substr(0, std::strlen(s.c_str()));
    const int len = static_cast<int>(s.size());
    int l8 = 0, l18 = 0, l10 = 0;
    uint16_t flags = 0;
    auto emit = [&](int start, int n) {
      if (lines_.size() >= 0x400) return;
      lines_.push_back(TextLine{s.substr(static_cast<size_t>(start), static_cast<size_t>(n)), flags});
      flags = 0;
    };
    while (l10 + l18 + l8 < len) {
      const int pos = l10 + l18 + l8;
      if (l8 == 0 && s[static_cast<size_t>(l10 + l18)] == '/') {
        const char c = l10 + l18 + 1 < len ? s[static_cast<size_t>(l10 + l18 + 1)] : 0;
        switch (c) {
          case 'G': case 'g': flags |= 2; l10 += 2; break;
          case 'I': case 'i': flags |= 4; l10 += 2; break;
          case 'M': case 'm': flags |= 1; l10 += 2; break;
          case 'L': case 'S': case 'l': case 's': l8 = 2; break;
          default: l8 = 1; break;  // 원본은 여기서 멈추지 않는다 (데이터에는 없음)
        }
      } else if (l8 < wrap_) {
        if (s[static_cast<size_t>(pos)] == '\r') {
          emit(l10 + l18, l8);
          l18 += l10 + l8 + 2;
          l8 = l10 = 0;
        } else {
          l8 += lead_byte(static_cast<uint8_t>(s[static_cast<size_t>(pos)])) ? 2 : 1;
        }
      } else {
        emit(l10 + l18, l8);
        l18 += l10 + l8;
        l8 = l10 = 0;
      }
    }
  }
  if (lines_.empty()) return;
  const int step = text_size_ + spacing_;
  int count = 0;
  for (int y = 0; y < 480; y += std::max(step, 1)) ++count;
  const int lpp = std::max(count - 1, 1);
  const int npages = static_cast<int>(lines_.size()) / lpp + 1;
  int total = 0, first_h = 0, first = 0;
  for (int p = 0; p < npages; ++p) {
    pages_.emplace_back(640, 480, static_cast<uint8_t>(kBack));
    int h = 0;
    for (int i = first; i <= first + lpp - 1 && i < static_cast<int>(lines_.size()); ++i) {
      const TextLine& ln = lines_[static_cast<size_t>(i)];
      if (ln.flags & 1) marks_.push_back(first_h * p + text_y_ + h);
      draw_text(pages_.back(), text_x_, text_y_ + h, ln.text, (ln.flags & 2) != 0, (ln.flags & 4) != 0);
      h += step;
    }
    total += h;
    if (p == 0) first_h = total;
    first += lpp;
  }
  page_h_ = first_h;
  scroll_len_ = total + first_h;
  scroll_pos_ = 0;
}

void VisualPlayer::credits_start(int layer, int ms) {
  scroll_pos_ = 0;
  scroll_t0_ = now_;
  scroll_ms_ = ms;
  scroll_layer_ = layer;
  mark_idx_ = 0;
  scrolling_ = true;
  clear(layer);
}

void VisualPlayer::credits_end() {
  lines_.clear();
  pages_.clear();
  marks_.clear();
  mark_idx_ = 0;
  scroll_t0_ = 0;
  scroll_ms_ = 0;
  scrolling_ = false;
}

void VisualPlayer::tick_credits() {
  // FUN_00406836: 쪽들을 아래에서 위로 (시간 비례)
  if (!scrolling_ || pages_.empty() || page_h_ <= 0) return;
  const float t = static_cast<float>(now_ - scroll_t0_) / static_cast<float>(std::max(scroll_ms_, 1));
  if (!(t < 1.0f)) {
    credits_end();
    return;
  }
  const int pos = static_cast<int>(static_cast<double>(scroll_len_) * static_cast<double>(t));
  if (pos == scroll_pos_) return;
  scroll_pos_ = pos;
  clear(scroll_layer_);
  const int p = pos / page_h_, r = pos % page_h_;
  Surface8& dst = layers_[static_cast<size_t>(scroll_layer_)].s;
  const Rect whole{0, 0, 640, 480};
  if (p - 1 >= 0 && p - 1 < static_cast<int>(pages_.size()))
    dst.blit_clip(pages_[static_cast<size_t>(p - 1)], Rect{0, 0, 640, page_h_}, 0, 480 - page_h_ - r, 0xFE, whole);
  if (p < static_cast<int>(pages_.size()))
    dst.blit_clip(pages_[static_cast<size_t>(p)], Rect{0, 0, 640, page_h_}, 0, 480 - r, 0xFE, whole);
}

// ---------------------------------------------------------------- 새떼 스프라이트

bool VisualPlayer::flock_sheet(int dst) {
  try {
    sheet_ = std::make_unique<SpriteSheet>(SpriteSheet::load(fs_, "v_16_ff.apd", PaletteSlot{dst, 0x10}));
  } catch (const std::exception&) {
    sheet_.reset();
    return false;
  }
  tables_ = AnimTables{};
  std::vector<std::pair<std::string, std::string>> anims;
  for (const auto& an : sheet_->apd().anims) anims.emplace_back(an.name, an.script);
  if (!compile_apd(tables_, 0, anims)) {
    sheet_.reset();
    return false;
  }
  for (int i = dst; i < dst + 0x10 && i < 256; ++i) fader_.target[static_cast<size_t>(i)] = sheet_->palette()[static_cast<size_t>(i)];
  return true;
}

int VisualPlayer::flock_anim(int i) {
  // FUN_00438eaf: "ACTION" + {B, P, ""} + 1~종류 수 (빈 접두어는 하나 적게)
  static const char* const kPre[3] = {"B", "P", ""};
  int k = flock_kinds_;
  if (k > 4) k = 5;
  if (k < 1) k = 0;
  const int c = rng_.next(3);
  const int n = c == 2 ? k - 1 : k;
  const int d = rng_.next(n) + 1;
  if (i >= 0) {  // FUN_00404713(i, 이름, 0x43)
    Flock& f = flock_[static_cast<size_t>(i)];
    const std::string name = std::string("ACTION") + kPre[c] + std::to_string(d);
    const int ai = sheet_ ? sheet_->apd().find_anim(name) : -1;
    if (ai >= 0) f.player.start(tables_, ai, kAnimPlay | kAnimLoop | kAnimKeepMove);
  }
  return d;
}

void VisualPlayer::flock_spawn(const int rect[4], int kinds, int count) {
  flock_count_ = std::clamp(count, 0, 200);
  flock_kinds_ = kinds;
  for (int i = 0; i < flock_count_; ++i) {
    Flock& f = flock_[static_cast<size_t>(i)];
    f = Flock{};
    f.x = rect[0] + rng_.next(rect[2] - rect[0]);
    f.y = rect[1] + rng_.next(rect[3] - rect[1]);
    const int d = flock_anim(-1);  // 이름만 만들고 애니메이션은 아직 (FUN_00438da7)
    f.used = sheet_ != nullptr;
    f.var[0] = static_cast<int16_t>(d);
    f.var[1] = static_cast<int16_t>(rng_.next(200));
    f.var[2] = 0;
  }
}

void VisualPlayer::flock_move(const int rect[4], bool respawn) {
  static constexpr int kSpawn[4] = {-0x140, 0, 0x32, 0x15E};
  for (int i = 0; i < flock_count_; ++i) {
    Flock& f = flock_[static_cast<size_t>(i)];
    if (f.var[2] == 0) {
      if (f.var[1] >= 1) {
        f.var[1] = static_cast<int16_t>(f.var[1] - 0x1E);
        continue;
      }
      f.var[2] = 1;
      flock_anim(i);
    }
    int x = f.x, y = f.y;
    if (!in_rect(rect, x, y) && respawn) {
      x = kSpawn[0] + rng_.next(kSpawn[2] - kSpawn[0]);
      y = kSpawn[1] + rng_.next(kSpawn[3] - kSpawn[1]);
      f.var[0] = static_cast<int16_t>(flock_anim(i));
    } else {
      const int k = 6 - f.var[0];
      (void)rng_.next(100);  // 원본은 rand(100) / 100 (정수 나눗셈이라 항상 0)
      const int dx = static_cast<int>((0 + 0.5) * 10.0 * k * static_cast<double>(flock_speed_));
      x += dx;
      const int q = dx / 4;
      y += q - rng_.next(q);
    }
    f.x = x;
    f.y = y;
  }
}

void VisualPlayer::flock_free() {
  for (int i = 0; i < flock_count_; ++i) flock_[static_cast<size_t>(i)] = Flock{};
  sheet_.reset();
}

void VisualPlayer::tick_flock() {
  // FUN_0040675d: 인스턴스가 있으면 레이어 2를 지우고 다시 그림 (원본은 바뀐 것이 있을 때만)
  if (!sheet_) return;
  bool any = false;
  for (Flock& f : flock_) {
    if (!f.used) continue;
    any = true;
    if (f.player.active() || f.player.playing()) f.player.update(tables_, now_);
  }
  if (!any) return;
  clear(2);
  Surface8& dst = layers_[2].s;
  for (const Flock& f : flock_) {
    if (!f.used || f.var[2] == 0) continue;
    sheet_->draw_pose(dst, f.player.pose(), f.player.draw_flip(), f.x + f.player.disp_x(), f.y + f.player.disp_y());
  }
}

// ---------------------------------------------------------------- 시간·소리

bool VisualPlayer::type_within(int n) const { return scene_within(type_ms(type_, n)); }

void VisualPlayer::sub_load(int sub) {
  // FUN_00438a27 → FUN_00438a55: GRPLIST에서 (장면, 부분 장면)의 그림을 칸에 읽고 팔레트 재배치
  for (GrpRec& g : grp_) {
    if (g.name == "NO_ENTRY" || g.type != type_ || g.sub != sub) continue;
    if (load_image(g.slot, g.name)) {
      if (g.count != 0) relocate_palette(images_[static_cast<size_t>(g.slot)].img, g.dst, g.src, g.count);
      g.flag = 1;
    }
  }
  sub_ms_ = 0;
  sub_t0_ = now_;
}

void VisualPlayer::sub_done(int sub) {
  // FUN_004388e8 → FUN_00438140: 그 부분 장면의 그림을 놓는다
  for (GrpRec& g : grp_) {
    if (g.name == "NO_ENTRY" || g.type != type_ || g.sub != sub) continue;
    if (g.flag == 1) free_image(g.slot);
    g.flag = 2;
  }
  st_ = 0;
}

void VisualPlayer::bgm(int n) {
  // FUN_00406aa6: CD 트랙 n+2 (MIDI bgm%02d), 반복하지 않음. 장면 시계를 다시 잰다
  if (sound_) sound_->bgm(n, false);
  bgm_track_ = n;
  scene_timer();
}

bool VisualPlayer::bgm_playing() const { return sound_ && sound_->bgm_playing(); }

// ---------------------------------------------------------------- 한 번 그리기

bool VisualPlayer::tick_move(int layer) {
  // FUN_00406055
  Layer& l = layers_[static_cast<size_t>(layer)];
  if (!(l.flags & 2)) return false;
  if (static_cast<int64_t>(now_) < static_cast<int64_t>(l.t0) + l.dur) {
    const float f = static_cast<float>(static_cast<int>(now_ - l.t0)) / static_cast<float>(l.dur);
    const int x = static_cast<int>(l.dx * static_cast<double>(f)) + l.sx;
    const int y = static_cast<int>(l.dy * static_cast<double>(f)) + l.sy;
    if (static_cast<int16_t>(l.cx) == x && static_cast<int16_t>(l.cy) == y) return false;
    l.cx = static_cast<int16_t>(x);
    l.cy = static_cast<int16_t>(y);
    return true;
  }
  l.cx = static_cast<int16_t>(l.sx + l.dx);
  l.cy = static_cast<int16_t>(l.sy + l.dy);
  l.t0 = 0;
  l.flags &= static_cast<uint16_t>(~2);
  return true;
}

void VisualPlayer::redraw_move(int layer) {
  // FUN_004061a3 (타일 반복 0x8, 셀 애니메이션 위치 0x10은 장면에서 쓰지 않는다)
  Layer& l = layers_[static_cast<size_t>(layer)];
  if (l.img == -1) {
    l.off_x = l.cx;
    l.off_y = l.cy;
    return;
  }
  if (l.flags & 0x10) {
    if (l.img >= 0 && l.img < 8) {
      cells_[static_cast<size_t>(l.img)].x = l.cx;
      cells_[static_cast<size_t>(l.img)].y = l.cy;
    }
    return;
  }
  if (l.img < 0 || l.img > 255 || !images_[static_cast<size_t>(l.img)].ok) return;
  const Surface8& im = images_[static_cast<size_t>(l.img)].img.pixels;
  int sx = l.cx, sy = l.cy;
  if (l.flags & 0x20) {
    l.off_x = l.cx;
    sx = 0;
  }
  if (l.flags & 0x40) {
    l.off_y = l.cy;
    sy = 0;
  }
  blit(layer, 0, 0, l.img, sx, sy, im.width(), im.height());
}

bool VisualPlayer::tick_cell(int a) {
  // FUN_00406623
  CellAnim& c = cells_[static_cast<size_t>(a)];
  if (!(c.flags & 1) || !(c.flags & 4) || c.frames.empty()) return false;
  if (c.t == 0) {
    c.t = now_;
    return true;
  }
  if (static_cast<int64_t>(c.frames[static_cast<size_t>(c.cur)].dur) + c.t > now_) return false;
  ++c.cur;
  c.t = now_;
  if (c.cur >= static_cast<int>(c.frames.size())) {
    if (c.loops == 0) {
      c.cur = 0;
      return true;
    }
    if (c.loops > 0) --c.loops;
    if (c.loops < 1) {
      cell_free(a);
      return false;
    }
    c.cur = 0;
  }
  return true;
}

void VisualPlayer::tick() {
  for (int l = 0; l < 4; ++l)
    if (tick_move(l)) redraw_move(l);
  for (int a = 0; a < 8; ++a) {
    if (!tick_cell(a)) continue;
    const CellAnim& c = cells_[static_cast<size_t>(a)];
    const CellFrame& f = c.frames[static_cast<size_t>(c.cur)];
    clear(c.layer);
    blit(c.layer, c.x, c.y, f.img, f.sx, f.sy, f.w, f.h);
  }
  tick_credits();
  tick_flock();
  compose();
}

void VisualPlayer::compose() {
  back_.fill(0);
  for (int i : order_) {
    const Layer& l = layers_[static_cast<size_t>(i)];
    if (!l.visible) continue;
    back_.blit_clip(l.s, Rect{0, 0, 640, 480}, l.off_x, l.off_y, l.key, clip_);
  }
}

// ---------------------------------------------------------------- 진행

bool VisualPlayer::begin(int index, uint32_t now) {
  now_ = now;
  if (index < 0 || index > 11) return false;
  type_ = kIndex[index][0];
  sub_ = kIndex[index][1];
  st_ = 0;
  // FUN_00438303: GRPLIST 읽기, 엔진 준비, 장면 시계, 레이어 초기화
  grp_.clear();
  if (auto d = fs_.read("data/GRPLIST.DAT")) {
    for (size_t o = 0; o + 0x1E <= d->size(); o += 0x1E) {
      auto u16 = [&](size_t k) { return static_cast<int>((*d)[o + k] | ((*d)[o + k + 1] << 8)); };
      GrpRec g;
      g.type = u16(0);
      g.sub = u16(2);
      g.slot = u16(4);
      const char* nm = reinterpret_cast<const char*>(d->data() + o + 6);
      g.name.assign(nm, strnlen(nm, 16));
      g.flag = u16(0x16);
      g.dst = u16(0x18);
      g.src = u16(0x1A);
      g.count = u16(0x1C);
      grp_.push_back(std::move(g));
    }
  }
  for (auto& im : images_) im = Image{};
  for (auto& l : layers_) l = Layer{};
  cell_free_all();
  credits_end();
  flock_free();
  flock_count_ = 30;
  flock_kinds_ = 5;
  fade0_ = flock1_ = end1_ = end4_ = flock5_ = false;
  respawn5_ = true;
  t7_ = 0;
  scene_timer();
  reset_layers();
  state_ = 1;
  return true;
}

void VisualPlayer::reset_layers() {
  order({0, 1, 2, 3});
  for (int l = 0; l < 4; ++l) {
    set_offset(l, 0, 0);
    set_key(l, -1);
  }
  for (int l = 0; l < 4; ++l) clear(l);
  clip(0, 0, 640, 480);
  compose();
}

void VisualPlayer::cleanup() {
  // FUN_00438522: 그림·레이어·셀·글·스프라이트를 놓음 (마지막 화면 back_은 남긴다)
  for (auto& im : images_) im = Image{};
  grp_.clear();
  cell_free_all();
  credits_end();
  flock_free();
  type_ = 1;
  sub_ = 0;
  st_ = 0;
  state_ = 0;
}

bool VisualPlayer::update(uint32_t now) {
  now_ = now;
  if (state_ == 1) {
    if (!run()) state_ = 2;
    tick();
    return true;
  }
  if (state_ == 2) {
    cleanup();
    return false;
  }
  return false;
}

bool VisualPlayer::run() {
  sub_ms_ = static_cast<int>(now_ - sub_t0_);  // FUN_00438732
  switch (type_) {
    case 0: return type0();
    case 1: return type1();
    case 2: return type2();
    case 3: return type3();
    case 4: return type4();
    case 5: return type5();
    case 6: return type6();
    case 7: return type7();
    default: return false;
  }
}

// ---------------------------------------------------------------- 장면 0: 오프닝 (FUN_004386c2)

bool VisualPlayer::type0() {
  if (sub_ == 1) {
    credits_end();
    return false;
  }
  switch (st_) {
    case 0:  // FUN_00438909
      sub_load(0);
      order({0, 1, 3});
      set_key(3, 0xF9);
      set_key(1, 0xF9);
      set_key(0, 0xF9);
      clear(1);
      pal_all(0, 0, 0);
      pal_from_image(0, 0x10, 0x70);
      pal_from_image(1, 0x80, 0x70);
      text_color(0xFD, 0xFD, 0xFD);
      text_style(0x18, 0x2C, 8, 3);
      text_origin(0x40, 0);
      blit(0, 0, 0, 0, 0, 0, 0x280, 0x1E0);
      credits_load("OPENING.TXT");
      credits_start(3, 120000);
      fade(0xF4, 2, 0, 1);
      bgm(0);
      st_ = 1;
      break;
    case 1:
      if (!before_mark()) {
        fade(0x10, 0x70, 0x10, 1);
        ++mark_idx_;
        st_ = 2;
      }
      break;
    case 2:
      if (!fading() && !before_mark()) {
        blit(1, 0, 0x33, 1, 0, 0, 0x280, 0x1E0);
        fade(0x80, 0x70, 0x10, 1);
        ++mark_idx_;
        st_ = 3;
      }
      break;
    default: break;
  }
  if (!fade0_ && !scene_within(118000)) {
    fade_all(0x10, 2);
    fade0_ = true;
  }
  if (!bgm_playing() && !type_within(0)) {
    reset_moves();
    sub_done(0);
    fade0_ = false;
    sub_ = 1;
  }
  return true;
}

// ---------------------------------------------------------------- 장면 1: 지도 위 비행 (FUN_00438b7d)

bool VisualPlayer::type1() {
  if (sub_ == 0) {
    if (!type1_0()) sub_ = 2;
  } else if (sub_ == 1) {
    if (!type1_1()) sub_ = 2;
  } else if (sub_ == 2) {
    return false;
  }
  return true;
}

bool VisualPlayer::type1_0() {
  static constexpr int kSpawn[4] = {-0x140, 0x32, 0x32, 300};
  static constexpr int kArea[4] = {-330, -50, 500, 350};  // DAT_00455190
  switch (st_) {
    case 0:  // FUN_004391a2
      sub_load(0);
      clip(100, 0x37, 0x21C, 0x159);
      order({0, 1, 3, 2});
      set_key(3, 0xF9);
      set_key(1, 0xF9);
      set_key(2, 0xF9);
      clear(3);
      clear(1);
      clear(0);
      clear(2);
      pal_all(0, 0, 0);
      pal_from_image(0);
      flock_sheet(0xE6);
      blit(0, 100, 0x37, 0, 0, 0, 0x1B8, 0x122);
      cell(0, 3, 100, 0xAF, 0, 0, 0x1B8, 0xAA, 100, 0, {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16});
      cell(1, 1, 0x122, 0x37, 0, 0, 0xF0, 0x122, 0x50, 0,
           {0x15, 0x16, 0x17, 0x18, 0x19, 0x1A, 0x1B, 0x1C, 0x1D, 0x1E, 0x1F, 0x20, 0x21, 0x22, 0x23, 0x24});
      cell_play(0, true);
      cell_play(1, true);
      fade_all(0x10, 1);
      st_ = 1;
      break;
    case 1:
      if (!moving(2)) {
        set_offset(2, 0, 0);
        flock_spawn(kSpawn, 5, 0x1E);
        flock_speed_ = 1.2f;
        flock1_ = true;
        st_ = 2;
      }
      break;
    case 2:
      if (!sub_before(6000)) {
        fade_all(6, 2);
        st_ = 3;
      }
      break;
    default: break;
  }
  if (flock1_) flock_move(kArea, true);
  if (!type_within(0) && !fading()) {
    flock1_ = false;
    flock_free();
    reset_moves();
    cell_free_all();
    sub_done(0);
    return false;
  }
  return true;
}

bool VisualPlayer::type1_1() {
  if (st_ == 0) {  // FUN_004394d9
    sub_load(1);
    clip(100, 0x37, 0x21C, 0x159);
    order({0, 1});
    set_key(1, 0xF9);
    clear(3);
    clear(1);
    clear(0);
    pal_range(10, 6, 2, 2, 2);
    pal_range(0x20, 0xD6, 2, 2, 2);
    pal_from_image(0x28, 0x20, 0xD0);
    blit(0, 100, 0x37, 0x28, 0, 0, 0x1B8, 0x122);
    cell(0, 1, 100, 0x37, 0, 0, 0x1B8, 0x122, 100, 2, {0x29, 0x2A, 0x2B, 0x2C, 0x2D, 0x2E, 0x2F, 0x30, 0x31, 0x32, 0x33, 0x34});
    cell(1, 1, 100, 0x37, 0, 0, 0x1B8, 0x122, 100, 1,
         {0x29, 0x2A, 0x2B, 0x2C, 0x2D, 0x2E, 0x2F, 0x30, 0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3A});
    cell_play(0, true);
    fade_all(0x10, 1);
    st_ = 1;
  } else if (st_ == 1 && !cell_playing(0)) {
    cell_play(0, false);
    cell_play(1, true);
    st_ = 2;
    end1_ = true;
  }
  if (!end1_ || cell_playing(1)) return true;
  end1_ = false;
  cell_free_all();
  sub_done(1);
  return false;
}

// ---------------------------------------------------------------- 장면 2 (FUN_004396dd)

bool VisualPlayer::type2() {
  switch (sub_) {
    case 0: sub_ = 3; break;  // FUN_0043978b: 바로 끝
    case 1:
      if (!type2_1()) sub_ = 3;
      break;
    case 2:
      if (!type2_2()) sub_ = 3;
      break;
    case 3: return false;
    default: break;
  }
  return true;
}

bool VisualPlayer::type2_1() {
  if (st_ == 0) {  // FUN_0043985e
    sub_load(1);
    clip(0, 0, 0x280, 0x1E0);
    order({0, 1, 3});
    set_key(1, 0xF9);
    set_key(3, 0xF9);
    clear(0);
    clear(1);
    clear(3);
    pal_all(0, 0, 0);
    pal_from_image(10);
    blit(0, 0, 0, 10, 0, 0, 0x280, 0x1E0);
    blit(3, 0xDC, 0, 0x15, 0, 0, 200, 0x1E0);
    cell(0, 3, 0xDC, 0, 0, 0, 200, 0x1E0, 200, 1, {0x15, 0x16, 0x17, 0x18, 0x19, 0x1A, 0x1B, 0x1C});
    cell(1, 1, 0, 0xD9, 0, 0, 0x280, 0x107, 300, 0, {0xB, 0xC});
    cell_play(1, true);
    fade_all(0x10, 1);
    st_ = 1;
  } else if (st_ == 1 && !sub_before(3000)) {
    cell_play(0, true);
    st_ = 2;
  }
  if (st_ == 2 && !cell_playing(0)) {
    cell_free_all();
    sub_done(1);
    return false;
  }
  return true;
}

bool VisualPlayer::type2_2() {
  switch (st_) {
    case 0:  // FUN_00439b6e
      sub_load(2);
      clip(0, 0, 0x280, 0x1E0);
      order({0, 1, 3});
      set_key(1, 0xF9);
      set_key(3, 0xF9);
      clear(0);
      clear(1);
      clear(3);
      pal_all(0, 0, 0);
      pal_from_image(0x1E);
      blit(0, 0, 0, 0x1E, 0x1FE, 0, 0x280, 0x1E0);
      set_offset(0, 0, 0);
      set_offset(1, 0, 0);
      set_offset(3, 0, 0);
      blit(1, 0xBE, 0, 0x1F, 0, 0, 0x1C2, 0x1E0);
      cell(0, 1, 0xBE, 0, 0, 0, 0x1C2, 0x1E0, 0x96, 1, {0x1F, 0x20, 0x21, 0x22, 0x23});
      fade_all(0x10, 1);
      st_ = 1;
      break;
    case 1:
      if (!sub_before(3000)) {
        cell_play(0, true);
        clear(3);
        st_ = 2;
      }
      break;
    case 2:
      if (!cell_playing(0)) {
        move(0, 0x1E, 0x1FE, 0, -0x1FE, 0, 5000, 0);
        move(1, -1, 0, 0, -0x1FE, 0, 5000, 0);
        move(3, -1, 0, 0, -0x1FE, 0, 5000, 0);
        move_start(0, true);
        move_start(1, true);
        move_start(3, true);
        st_ = 3;
      }
      break;
    default: break;
  }
  if (st_ == 3 && !moving(0)) {
    reset_moves();
    cell_free_all();
    sub_done(2);
    return false;
  }
  return true;
}

// ---------------------------------------------------------------- 장면 3 (FUN_00439ccc)

bool VisualPlayer::type3() {
  switch (sub_) {
    case 0:
      if (!type3_0()) sub_ = 3;
      break;
    case 1:
      if (!type3_1()) sub_ = 3;
      break;
    case 2:
      if (!type3_2()) sub_ = 3;
      break;
    case 3: return false;
    default: break;
  }
  return true;
}

bool VisualPlayer::type3_0() {
  if (st_ == 0) {  // FUN_00439df4
    sub_load(0);
    clip(0, 0, 0x280, 0x1E0);
    order({1});
    clear(1);
    pal_all(0, 0, 0);
    pal_from_image(0);
    blit(1, 0, 0, 0, 0, 0, 0x280, 0x1E0);
    move(1, 0, 0, 0, 0, 0xD1, 5000, 0);
    move_start(1, true);
    fade_all(0x10, 1);
    st_ = 1;
  }
  const bool b = moving(1);
  if (!b) {
    cell_free_all();
    sub_done(0);
  }
  return b;
}

bool VisualPlayer::type3_1() {
  if (st_ == 0) {  // FUN_00439f87
    sub_load(1);
    clip(100, 0x5F, 0x21C, 0x181);
    order({0, 1, 3});
    set_key(1, 0xF9);
    set_key(3, 0xF9);
    clear(1);
    clear(3);
    pal_all(0, 0, 0);
    pal_from_image(1);
    cell(0, 0, 100, 0x5F, 0, 0, 0x1B8, 0x122, 0x96, 1, {1, 2, 3, 4, 5, 6});
    cell(1, 1, 0xE4, 0xBF, 0, 0, 0xAF, 0x3F, 100, 0, {0xB, 0xC});
    cell(2, 3, 0xF4, 0xD6, 0, 0, 0x9F, 0xAC, 200, 1,
         {0x15, 0x16, 0x17, 0x18, 0x19, 0x1A, 0x1B, 0x1C, 0x1D, 0x1E, 0x1F, 0x20});
    cell_play(0, true);
    fade_all(10, 1);
    st_ = 1;
  } else if (st_ == 1 && !cell_playing(0)) {
    blit(0, 100, 0x5F, 10, 0, 0, 0x1B8, 0x122);
    cell_play(1, true);
    cell_play(2, true);
    st_ = 2;
  }
  if (st_ == 2 && !cell_playing(2)) {
    cell_free_all();
    sub_done(1);
    return false;
  }
  return true;
}

bool VisualPlayer::type3_2() {
  if (st_ == 0) {  // FUN_0043a20d
    sub_load(2);
    clip(0, 0, 0x280, 0x1E0);
    order({0});
    clear(0);
    pal_from_image(0x29, 0x20, 0xD0);
    cell(0, 0, 0xDA, 0x68, 0, 0, 0xCC, 0x110, 100, 1,
         {0x29, 0x2A, 0x2B, 0x2C, 0x2D, 0x2E, 0x2F, 0x30, 0x31, 0x32, 0x33, 0x34});
    cell_play(0, true);
    fade_all(0, 1);
    st_ = 1;
  }
  if (st_ == 1 && !cell_playing(0)) {
    cell_free_all();
    sub_done(2);
    clip(0, 0, 0x280, 0x1E0);
    layers_[0].s.fill_rect(Rect{0, 0, 0x280, 0x1E0}, 0x4D);  // FUN_00403805(0, 0, 0, 640, 480, 0x4D)
    compose();
    back_.fill(0x4D);  // FUN_00403704(0x4D)
    return false;
  }
  return true;
}

// ---------------------------------------------------------------- 장면 4 (FUN_0043a2fc)

bool VisualPlayer::type4() {
  if (sub_ == 1) return false;
  if (st_ == 0) {  // FUN_0043a448
    sub_load(0);
    clip(100, 0x5F, 0x21C, 0x181);
    order({0, 1});
    set_key(1, 0xF9);
    set_key(0, 0xF9);
    clear(1);
    clear(0);
    pal_all(0, 0, 0);
    pal_from_image(0);
    set_offset(0, 100, 0x5F);
    blit(0, 0, 0, 0, 0, 0, 0x1B8, 0x122);
    move(0, 0, 0, 0, 200, 0, 10000, 0);
    move_start(0, true);
    blit(0, 100, 0x5F, 1, 0, 0, 0x1B8, 0x122);
    cell(0, 1, 100, 0x5F, 0, 0, 0x1B8, 0x122, 100, 5, {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12});
    cell(1, 1, 100, 0x5F, 0, 0, 0x1B8, 0x122, 100, 1, {13, 14, 15, 16, 17, 18, 19, 20});
    cell_play(0, true);
    fade_all(10, 1);
    st_ = 1;
  } else if (st_ == 1 && !cell_playing(0)) {
    cell_play(0, false);
    cell_play(1, true);
    st_ = 2;
    end4_ = true;
  }
  if (end4_ && !cell_playing(1)) {
    end4_ = false;
    reset_moves();
    cell_free_all();
    sub_done(0);
    sub_ = 1;
  }
  return true;
}

// ---------------------------------------------------------------- 장면 5: 엔딩 (FUN_0043a7ac)

bool VisualPlayer::type5() {
  switch (sub_) {
    case 0:
      if (!type5_0()) sub_ = 1;
      break;
    case 1:
      if (!type5_1()) sub_ = 2;
      break;
    case 2:
      if (!type5_2()) sub_ = 3;
      break;
    case 3: return false;
    default: break;
  }
  return true;
}

bool VisualPlayer::type5_0() {
  switch (st_) {
    case 0:  // FUN_0043aa10 (모래시계 커서는 생략)
      set_offset(2, 0, 0);
      set_offset(0, 0, 0);
      text_style(0x18, 0x32, 4, 4);
      text_origin(0x18, 0);
      credits_load("ENDING.TXT");
      sub_load(0);
      clip(0, 0, 0x280, 0x1E0);
      order({0, 1, 3, 2});
      set_key(1, 0xF9);
      set_key(3, 0xF9);
      set_key(2, 0xF9);
      clear(0);
      clear(1);
      clear(3);
      clear(2);
      compose();
      pal_all(0, 0, 0);
      pal_from_image(1);
      text_color(0xFD, 0xFD, 0xFD);
      cell(0, 3, 0x82, 0, 0, 0, 0x154, 0x1CC, 0x96, 0, {0xB, 0xC, 0xD, 0xE, 0xF, 0x10, 0x11, 0x12});
      set_offset(3, 0xA0, 0);
      set_offset(1, 0, 0xBF);
      move(3, -1, 0xA0, 0, 0, -200, 25000, 0);
      move(1, 2, 0x32, 0xBF, 0, 200, 25000, 0x40);
      move(0, 1, 0, 0x1DE, 0, -0x118, 25000, 0);
      bgm(0x16);
      st_ = 1;
      break;
    case 1:
      if (!sub_before(1000)) {
        cell_play(0, true);
        move_start(3, true);
        move_start(1, true);
        move_start(0, true);
        credits_start(2, 67000);
        fade(0xF4, 2, 0, 1);
        st_ = 0xB;
      }
      break;
    case 2:
      if (!sub_before(69000)) {
        fade_all(0x10, 2);
        st_ = 3;
      }
      break;
    case 0xB:
      if (!sub_before(3000)) {
        fade(10, 0xEA, 0x14, 1);
        st_ = 2;
      }
      break;
    default: break;
  }
  const bool r = type_within(0);
  if (!r) {
    credits_end();
    reset_moves();
    cell_free_all();
    clear(2);
    pal_all(0, 0, 0);
    fade_all(0, 2);
    sub_done(0);
  }
  return r;
}

bool VisualPlayer::type5_1() {
  static constexpr int kSpawn[4] = {-0x140, 0x2A, 0x78, 0x15E};
  static constexpr int kArea[4] = {0, 0, 500, 400};  // DAT_004551b0
  switch (st_) {
    case 0:  // FUN_0043ae3f
      sub_load(1);
      clip(100, 0x5F, 0x21C, 0x181);
      order({0, 1, 2});
      set_key(1, 0xF9);
      set_key(2, 0xF9);
      clear(0);
      clear(1);
      clear(3);
      clear(2);
      pal_all(0, 0, 0);
      compose();
      pal_all(0, 0, 0);
      pal_from_image(0x15);
      cell(0, 1, 100, 0x5F, 0, 0, 0x1B8, 0x122, 100, 0,
           {0x15, 0x16, 0x17, 0x18, 0x19, 0x1A, 0x1B, 0x1C, 0x1D, 0x1E, 0x1F, 0x20});
      cell(1, 1, 100, 0x5F, 0, 0, 0x1B8, 0x122, 100, 1, {0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28});
      cell_play(0, true);
      set_offset(0, 100, 0x5F);
      set_offset(1, 0, 0);
      set_offset(2, 0, 0);
      blit(0, 0, 0, 0x14, 0, 0, 0x1B8, 0x122);
      move(0, 0x14, 0, 0, 200, 0, 30000, 0);
      move_start(0, true);
      flock_sheet(0xE0);
      fade_all(0x10, 1);
      st_ = 0xB;
      break;
    case 1:
      if (!sub_before(15000) && !cell_midway(0)) {
        respawn5_ = false;
        cell_play(0, false);
        cell_play(1, true);
        fade_all(10, 2);
        st_ = 2;
      }
      break;
    case 0xB:
      if (!sub_before(14000)) {
        flock_spawn(kSpawn, 2, 6);
        flock_speed_ = 0.8f;
        flock5_ = true;
        st_ = 1;
      }
      break;
    case 0xC:
      if (!sub_before(0x38A4)) {
        respawn5_ = false;
        st_ = 1;
      }
      break;
    default: break;
  }
  if (flock5_) flock_move(kArea, respawn5_);
  if (!type_within(1) && st_ == 2 && !fading()) {
    flock5_ = false;
    respawn5_ = true;
    flock_free();
    reset_moves();
    cell_free_all();
    sub_done(1);
    return false;
  }
  return true;
}

bool VisualPlayer::type5_2() {
  auto next_picture = [&](bool stop_move) {  // 다음 그림 앞: 지우고 검게
    if (stop_move) reset_moves();
    clear(0);
    pal_all(0, 0, 0);
    fade_all(0, 1);
    compose();
  };
  switch (st_) {
    case 0:  // FUN_0043b53e
      sub_load(2);
      clip(0, 0, 0x280, 0x1E0);
      order({0, 1});
      set_key(0, -1);
      set_key(1, 0xF9);
      clear(0);
      clear(1);
      pal_all(0, 0, 0);
      compose();
      pal_from_image(0x33);
      set_offset(0, 0, 0);
      set_offset(1, 0, 0);
      blit(0, 0, 0, 0x33, 0, 0, 0x280, 0x1E0);
      move(0, 0x33, 0, 0, 0, 0xFA, 23000, 0);
      move_start(0, true);
      fade_all(0x10, 1);
      st_ = 0xB;
      break;
    case 1:
      if (!fading()) {
        next_picture(true);
        set_offset(0, 0, 0);
        blit(0, 0, 0, 0x34, 0, 0, 0x280, 0x1E0);
        pal_from_image(0x34);
        fade_all(0x10, 1);
        compose();
        st_ = 0x15;
      }
      break;
    case 2:
      if (!fading()) {
        next_picture(false);
        set_offset(0, 0, 0);
        blit(0, 0, 0, 0x35, 0, 0, 0x280, 0x1E0);
        move(0, 0x35, 0, 0, 0xA0, 0, 7000, 0);
        move_start(0, true);
        pal_from_image(0x35);
        fade_all(0x10, 1);
        compose();
        st_ = 0x1F;
      }
      break;
    case 3:
      if (!fading()) {
        next_picture(true);
        set_offset(0, 0, 0);
        blit(0, 0, 0, 0x37, 0, 0, 0x280, 0x1E0);
        pal_from_image(0x37);
        fade_all(0x10, 1);
        compose();
        st_ = 0x29;
      }
      break;
    case 4:
      if (!fading()) {
        next_picture(true);
        blit(0, 0xB9, 0xBE, 0x38, 0, 0, 0x61, 0x20);
        pal_from_image(0x38);
        text_color(0xFD, 0xFD, 0xFD);
        set_offset(0, 0, 0);
        text_origin(0, 0);
        text_style(0x12, 0x32, 4, 1);
        draw_text(layers_[0].s, 0x131, 200, XS(0x0045523Cu, 0x00000000u, 16).c(), false,
                  false);  // 기획·개발·판매
        text_style(0x24, 0x32, 4, 4);
        draw_text(layers_[0].s, 0x8C, 0xFA, XS(0x00455250u, 0x00000000u, 10).c(), false, false);  // (주) TGL
        fade_all(0x10, 1);
        compose();
        st_ = 5;
      }
      break;
    case 5:
      if (!bgm_playing()) {
        fade_all(0x10, 2);
        st_ = 6;
      }
      break;
    case 0xB:
      if (!sub_before(22000)) {
        fade_all(0x10, 2);
        st_ = 1;
      }
      break;
    case 0x15:
      if (!sub_before(0x86C4)) {
        fade_all(0x10, 2);
        st_ = 2;
      }
      break;
    case 0x1F:
      if (!sub_before(41000)) {
        fade_all(0x10, 2);
        st_ = 3;
      }
      break;
    case 0x29:
      if (!sub_before(47000)) {
        fade_all(0x10, 2);
        st_ = 4;
      }
      break;
    default: break;
  }
  const bool r = type_within(2);
  if (!r) {
    reset_moves();
    cell_free_all();
    sub_done(2);
  }
  return r;
}

// ---------------------------------------------------------------- 장면 6: 회상 (FUN_0043a63e)

bool VisualPlayer::type6() {
  if (sub_ == 1) return false;
  if (st_ == 0) {  // FUN_0043a723
    sub_load(0);
    clip(0, 0, 0x280, 0x1E0);
    order({0});
    clear(0);
    pal_from_image(0, 0x20, 0xD0);
    move(0, 0, 0, 0xF8, 0, -200, 8000, 0);
    move_start(0, true);
    fade_all(0x10, 1);
    st_ = 1;
  }
  if (!moving(0)) {
    reset_moves();
    sub_done(0);
    sub_ = 1;
  }
  return true;
}

// ---------------------------------------------------------------- 장면 7: 스태프 롤 (FUN_0043b631)

bool VisualPlayer::type7() {
  if (sub_ == 1) return false;
  if (st_ == 0) {  // FUN_0043b763
    sub_ms_ = 0;
    sub_t0_ = now_;
    clip(0, 0, 0x280, 0x1E0);
    order({1});
    set_key(1, 0xF9);
    set_offset(1, 0, 0);
    clear(1);
    compose();
    text_color(0xFD, 0xFD, 0xFD);
    text_style(0x18, 0x32, 4, 3);
    text_origin(0x80, 0);
    credits_load("STAFFLST.TXT");
    scroll_len_ -= 0x168;
    credits_start(1, 120000);
    fade(0xF4, 2, 10, 1);
    st_ = 1;
  } else if (st_ == 1 && !scrolling_) {
    t7_ = now_;
    st_ = 2;
  }
  if (st_ == 2 && now_ - t7_ > 1999) {
    t7_ = 0;
    credits_end();
    st_ = 0;
    sub_ = 1;
  }
  return true;
}

}  // namespace ft
