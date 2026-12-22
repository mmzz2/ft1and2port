// FT2 비주얼 장면 기반 (backup/Ft.exe 0x4270b0 ~ 0x42bbe0). 장면은 visual2_scenes.cpp
#include "game/visual2.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "core/audio.h"
#include "core/font.h"
#include "core/gamefs.h"
#include "game/event_scene.h"
#include "game/rules.h"

namespace ft {

namespace {
// DAT_0044ae28: op 34 번호 → (장면, 부분)
void index_of(int i, int& scene, int& part) {
  scene = part = 0;
  if (i >= 0 && i <= 17) part = i;
  else if (i >= 21 && i <= 33) scene = i - 20;
}
// DAT_0044b1e0 / DAT_0044b198: 디더 투명 마스크 (켜진 비트 = 그리지 않음)
constexpr uint16_t kMask[9] = {0, 0x0104, 0x0505, 0x8525, 0xA5A5, 0xB5E5, 0xF5F5, 0xFDF7, 0xFFFF};
// FUN_00430480(r, 도): r × cos (표 DAT_0044b9bc, 16비트 고정소수점)
int cos_r(int r, int deg) {
  if (deg < -0x5A) deg += ((0x10D - deg) / 0x168) * 0x168;
  if (deg > 0x10D) deg -= ((deg + 0x5A) / 0x168) * 0x168;
  const double v = std::cos(deg * 3.14159265358979323846 / 180.0);
  return static_cast<int>(std::floor(v * 65536.0)) * r >> 16;
}
}  // namespace

// ---------------------------------------------------------------- 시작·끝

bool VisualPlayer2::begin(int index, uint32_t now) {
  if (index < 0 || index > 0x2F) return false;
  now_ = now;
  index_of(index, scene_, part_);
  // 모드 8 준비 (FUN_00420520): 장면 시계, 초기화, 목록
  timer_start(0);
  reset(false);
  if (!load_list()) return false;
  step_ = 0;
  ending_ = -1;
  skip_ = false;
  back_.fill(0);
  state_ = 1;
  return true;
}

void VisualPlayer2::skip() {
  if (state_ == 1 && scene_ == 0) skip_ = true;
}

bool VisualPlayer2::update(uint32_t now) {
  now_ = now;
  if (state_ == 1) {
    if (skip_ || !run()) state_ = 2;
    tick();
  }
  if (state_ == 2) {  // FUN_00420890: 목록 이미지 해제, 모두 정리 (화면은 남김)
    for (int i = 0; i < 256; ++i) free_image(i);
    list_.clear();
    reset_moves();
    for (int g = 0; g < 8; ++g) group_free(g);
    for (auto& s : sprites_) s = Sprite{};
    for (auto& s : sheets_) s = SheetSlot{};
    free_effects();
    free_sounds();
    credits_free();
    zooms_.fill(Zoom{});
    state_ = 0;
    return false;
  }
  return state_ != 0;
}

void VisualPlayer2::reset(bool draw) {
  // FUN_00420610
  order({0, 1, 2, 3, 4, 5, 6, 7, 8});
  for (int l = 0; l < 9; ++l) {
    set_offset(l, 0, 0);
    set_visible(l, true);
    set_key(l, l == 0 ? -1 : 0xF9);
    clear(l);
  }
  reset_moves();
  for (int g = 0; g < 8; ++g) group_free(g);
  for (auto& s : sprites_) s = Sprite{};
  for (auto& s : sheets_) s = SheetSlot{};
  free_effects();
  free_sounds();
  clip(0, 0, 640, 480);
  credit_layer_ = -1;  // FUN_00428d20(−1)
  if (draw) compose();
}

// ---------------------------------------------------------------- 이미지·팔레트

void VisualPlayer2::free_image(int slot) {
  if (slot >= 0 && slot < 256) images_[static_cast<size_t>(slot)] = Image{};
}

bool VisualPlayer2::load_image(int slot, const std::string& name, int dst, int src, int count) {
  if (slot < 0 || slot > 255 || name.empty()) return false;
  free_image(slot);
  auto data = fs_.read("bmp/" + name + ".bmp");
  if (!data) return false;
  try {
    Image& im = images_[static_cast<size_t>(slot)];
    im.img = load_bmp(*data);
    if (count != 0) relocate_palette(im.img, dst, src, count);  // FUN_0042fec0
    im.ok = true;
  } catch (const std::exception&) {
    return false;
  }
  return true;
}

void VisualPlayer2::pal_color(int i, int r, int g, int b) {
  if (i < 0 || i > 255) return;
  fader_.target[static_cast<size_t>(i)] =
      Rgb{static_cast<uint8_t>(std::min(r, 255)), static_cast<uint8_t>(std::min(g, 255)), static_cast<uint8_t>(std::min(b, 255))};
}

void VisualPlayer2::pal_all(int r, int g, int b) {
  for (int i = 10; i < 0xF6; ++i) pal_color(i, r, g, b);
  fader_.fade(nullptr, 10, 0xEC, 0, now_);
}

void VisualPlayer2::pal_range(int start, int count, int r, int g, int b) {
  for (int i = start; i < start + count; ++i) pal_color(i, r, g, b);
  fader_.fade(nullptr, 10, 0xEC, 0, now_);
}

void VisualPlayer2::pal_image(int slot, int start, int count) {
  if (!has_image(slot)) return;
  const Palette& p = images_[static_cast<size_t>(slot)].img.palette;
  for (int i = start; i < start + count && i < 256; ++i) fader_.target[static_cast<size_t>(i)] = p[static_cast<size_t>(i)];
}

void VisualPlayer2::fade(int start, int count, int speed, int mode) {
  static const Palette kBlack{};  // DAT_00464570
  static const Palette kWhite = [] {
    Palette p;
    for (auto& e : p) e = Rgb{255, 255, 255};
    return p;
  }();  // DAT_00464170
  if (mode != 1 && mode != 2 && mode != 4) return;
  fader_.fade(mode == 1 ? nullptr : mode == 2 ? &kBlack : &kWhite, start, count, speed, now_);
}

bool VisualPlayer2::fading() const { return fader_.fading(); }

void VisualPlayer2::pal_cycle(int n, int start, int count, int period, int loops, bool step) {
  // FUN_004276e0: 구간 start부터 |count|색을 period마다 돌림. count > 0이면 거꾸로 (깃발 4)
  if (n < 0 || n > 3 || start < 0 || start > 0x100 || count == 0) return;
  Cycle& c = cycles_[static_cast<size_t>(n)];
  c = Cycle{};
  c.used = true;
  c.start = start;
  c.count = std::abs(count);
  c.loops = loops;
  c.step = step;
  c.period = period;
  c.reverse = count > 0;
  c.t = step ? now_ : 0;
}

bool VisualPlayer2::pal_cycling(int n) const {
  if (n < 0 || n > 3) return false;
  const Cycle& c = cycles_[static_cast<size_t>(n)];
  return c.used && c.step;
}

bool VisualPlayer2::tick_cycle(int n) {
  // FUN_0042ab10 (깃발 2 없음 = 시간 비례): period마다 한 바퀴. 지나간 칸만큼 FUN_0042ac30으로 돌림
  Cycle& c = cycles_[static_cast<size_t>(n)];
  if (!c.used || c.period <= 0 || c.count <= 0) return false;
  if (c.t == 0) c.t = now_;
  if (static_cast<int>(now_ - c.t) > c.period) {
    ++c.done;
    c.t = now_;
  }
  const int np = static_cast<int>(static_cast<int64_t>(now_ - c.t) * c.count / c.period);
  const int d = np - c.pos;
  c.pos = np;
  if (d == 0) return false;
  if (c.loops != 0 && c.loops <= c.done) {
    c = Cycle{};
    return false;
  }
  const int k = c.reverse ? -d : d;
  // 구간을 k칸 돌림 (FUN_0042ac30): 새[(i + k) mod n] = 옛[i], 목표 팔레트에 즉시
  Palette& p = fader_.target;
  std::vector<Rgb> old(p.begin() + c.start, p.begin() + c.start + c.count);
  const int m = ((k % c.count) + c.count) % c.count;
  for (int i = 0; i < c.count; ++i) p[static_cast<size_t>(c.start + (i + m) % c.count)] = old[static_cast<size_t>(i)];
  fader_.fade(nullptr, c.start, c.count, 0, now_);
  return true;
}

// ---------------------------------------------------------------- 레이어

void VisualPlayer2::order(std::initializer_list<int> l) {
  order_.clear();
  for (int v : l)
    if (v >= 0 && v < 10) order_.push_back(v);
}

void VisualPlayer2::set_image(int l, int dx, int dy, int slot, int sx, int sy, int w, int h) {
  // FUN_004277d0: 대상 (dx, dy, w, h), 원본 (sx, sy)를 이미지 범위로 잘라 대상도 같이 옮김. 창(+0xA0)은 그대로
  if (l < 0 || l > 9 || !has_image(slot)) return;
  Layer& L = layers_[static_cast<size_t>(l)];
  const Surface8& im = images_[static_cast<size_t>(slot)].img.pixels;
  int x0 = sx, y0 = sy, x1 = sx + w, y1 = sy + h;
  int ox = 0, oy = 0;
  if (x0 < 0) {
    ox = -x0;
    x0 = 0;
  }
  if (y0 < 0) {
    oy = -y0;
    y0 = 0;
  }
  x1 = std::min(x1, im.width());
  y1 = std::min(y1, im.height());
  L.src = Rect{x0, y0, std::max(0, x1 - x0), std::max(0, y1 - y0)};
  L.dst = Rect{dx + ox, dy + oy, L.src.w, L.src.h};
  L.slot = slot;
}

void VisualPlayer2::fill_rect(int l, int x, int y, int w, int h, int color) {
  if (l < 0 || l > 9) return;
  Layer& L = layers_[static_cast<size_t>(l)];
  L.dst = Rect{x, y, w, h};
  L.slot = -1;
  L.fill = color;
}

void VisualPlayer2::clear(int l) {
  // FUN_00427b40: 빈 사각형, 채움 색 = color key (0 이상)
  if (l < 0 || l > 9) return;
  Layer& L = layers_[static_cast<size_t>(l)];
  L.dst = Rect{0, 0, 0, 0};
  L.slot = -1;
  L.fill = std::max(L.key, 0);
  L.mask = 0;
}

void VisualPlayer2::cel_set(int l, int x, int y, int w, int h, int ms, std::initializer_list<uint16_t> masks) {
  Layer& L = layers_[static_cast<size_t>(l)];
  L.cel_x = x;
  L.cel_y = y;
  L.cel_w = w;
  L.cel_h = h;
  L.cel_t0 = 0;
  L.cel_ms = ms;
  L.cel_play = false;
  L.cel_n = std::min(static_cast<int>(masks.size()), 16);
  int i = 0;
  for (uint16_t m : masks)
    if (i < 16) L.cel[static_cast<size_t>(i++)] = m;
  L.cel_cur = 0;
}

void VisualPlayer2::cel_table(int l, int x, int y, int w, int h, int ms, int table) {
  if (table == 0)
    cel_set(l, x, y, w, h, ms, {kMask[0], kMask[1], kMask[2], kMask[3], kMask[4], kMask[5], kMask[6], kMask[7], kMask[8]});
  else if (table == 1)
    cel_set(l, x, y, w, h, ms, {kMask[8], kMask[7], kMask[6], kMask[5], kMask[4], kMask[3], kMask[2], kMask[1], kMask[0]});
}

void VisualPlayer2::cel_play(int l, bool on) {
  Layer& L = layers_[static_cast<size_t>(l)];
  if (on) {
    L.cel_play = true;
    L.cel_t0 = now_;
    L.mask = L.cel[static_cast<size_t>(std::clamp(L.cel_cur, 0, 15))];
  } else {
    L.cel_play = false;
  }
}

void VisualPlayer2::cel_mask(int l, int x, int y, int w, int h, uint16_t mask) {
  Layer& L = layers_[static_cast<size_t>(l)];
  L.cel_x = x;
  L.cel_y = y;
  L.cel_w = w;
  L.cel_h = h;
  L.mask = mask;
}

bool VisualPlayer2::tick_cel(int l) {
  // FUN_0042adc0
  Layer& L = layers_[static_cast<size_t>(l)];
  if (!L.cel_play || L.cel_n <= 0) return false;
  if (L.cel_t0 + static_cast<uint32_t>(L.cel_ms) <= now_) {
    L.cel_cur = L.cel_n - 1;
    L.cel_t0 = 0;
    L.cel_play = false;
    L.mask = L.cel[static_cast<size_t>(L.cel_cur)];
    return true;
  }
  const int c = L.cel_ms > 0 ? static_cast<int>(static_cast<int64_t>(now_ - L.cel_t0) * L.cel_n / L.cel_ms) : 0;
  if (c == L.cel_cur) return false;
  L.cel_cur = std::clamp(c, 0, L.cel_n - 1);
  L.mask = L.cel[static_cast<size_t>(L.cel_cur)];
  return true;
}

void VisualPlayer2::move(int l, int slot, int x, int y, int dx, int dy, int dur, uint16_t flags) {
  // FUN_00427e10
  if (l < 0 || l > 9) return;
  if (slot == -1 || (flags & 0x10)) {
    dx = -dx;
    dy = -dy;
  }
  if (flags & 0x20) dx = -dx;
  if (flags & 0x40) dy = -dy;
  Layer& L = layers_[static_cast<size_t>(l)];
  L.sx = L.cx = x;
  L.sy = L.cy = y;
  L.dx = dx;
  L.dy = dy;
  L.img = slot;
  L.t0 = (flags & 2) ? now_ : 0;
  L.dur = std::max(dur, 1);
  L.mflags = flags;
  L.step_ms = 0;
  L.count = 0;
  L.repeat = 0;
}

void VisualPlayer2::move_n(int l, int slot, int x, int y, int dx, int dy, int dur, int repeat, uint16_t flags) {
  move(l, slot, x, y, dx, dy, dur, flags);  // FUN_00427ee0: + 반복 횟수 (+0x2C)
  layers_[static_cast<size_t>(l)].repeat = repeat;
}

void VisualPlayer2::move_start(int l, bool on) {
  // FUN_00428000
  Layer& L = layers_[static_cast<size_t>(l)];
  if (on) {
    L.mflags |= 0x82;
    L.t0 = L.t_step = now_;
    move_apply(l);
  } else {
    L.mflags &= static_cast<uint16_t>(~2u);
  }
}

void VisualPlayer2::reset_moves() {
  // FUN_00427fc0: 10장 모두 이동 필드(+0~+0x2F) 0, 오프셋 0
  for (int l = 0; l < 10; ++l) {
    Layer& L = layers_[static_cast<size_t>(l)];
    L.img = 0;
    L.sx = L.sy = L.dx = L.dy = L.cx = L.cy = L.step_x = L.step_y = 0;
    L.mflags = 0;
    L.step_ms = 0;
    L.t_step = L.t0 = 0;
    L.dur = L.count = L.repeat = 0;
    set_offset(l, 0, 0);
  }
}

void VisualPlayer2::move_apply(int l) {
  // FUN_00428090: 이미지 −1이면 오프셋, 깃발 0x10이면 스프라이트 묶음 위치, 아니면 창 안의 원본 위치
  Layer& L = layers_[static_cast<size_t>(l)];
  if (L.img == -1) {
    L.off_x = L.cx;
    L.off_y = L.cy;
    return;
  }
  if (L.mflags & 0x10) {
    if (L.img >= 0 && L.img < 8) {
      groups_[static_cast<size_t>(L.img)].x = L.cx;
      groups_[static_cast<size_t>(L.img)].y = L.cy;
    }
    return;
  }
  if (!has_image(L.img)) return;
  const Surface8& im = images_[static_cast<size_t>(L.img)].img.pixels;
  const int iw = im.width(), ih = im.height();
  // 창 = 레이어 +0xA0. 레이어를 만들 때 (0, 0, 640, 480)으로 정하고 FUN_004277d0은 읽기만 한다(클립). 그래서 다시 놓는
  // 이미지는 늘 화면 왼쪽 위 기준이다 (마지막 set_image의 대상이 아님: 오프닝 부분 1의 뱃머리는 창 y 0x60 + 오프셋 0x60이 되어
  // 갑판이 화면 아래로 밀려 카린이 떠 보였다)
  static constexpr Rect win{0, 0, 640, 480};
  int sx = L.cx, sy = L.cy;
  if (L.mflags & 0x20) {
    L.off_x = L.cx;
    sx = 0;
  }
  if (L.mflags & 0x40) {
    L.off_y = L.cy;
    sy = 0;
  }
  if (!(L.mflags & 8)) {
    set_image(l, win.x, win.y, L.img, sx, sy, iw, ih);
    return;
  }
  // 둘러 감기: 원본 시작을 이미지 안으로 (원본은 조각 넷을 차례로 놓아 마지막 것만 남는다)
  if (iw < L.cx) L.cx -= iw;
  if (ih < L.cy) L.cy -= ih;
  if (L.cx < 0) L.cx += iw;
  if (L.cy < 0) L.cy += ih;
  const int w1 = std::min(iw - L.cx, iw), h1 = std::min(ih - L.cy, ih);
  const int img = L.img;
  set_image(l, win.x, win.y, img, L.cx, L.cy, w1, h1);
  if (w1 < win.w) set_image(l, win.x + w1, win.y, img, 0, L.cy, win.w - w1, h1);
  if (h1 < win.h) set_image(l, win.x, win.y + h1, img, L.cx, 0, w1, win.h - h1);
  if (w1 < win.w && h1 < win.h) set_image(l, win.x + w1, win.y + h1, img, 0, 0, win.w - w1, win.h - h1);
}

bool VisualPlayer2::tick_move(int l) {
  // FUN_0042aee0
  Layer& L = layers_[static_cast<size_t>(l)];
  if (!(L.mflags & 2)) return false;
  if (L.step_ms != 0 && L.repeat <= L.count) {
    if (!(L.mflags & 4)) {
      L.cx = L.sx + L.dx;
      L.cy = L.sy + L.dy;
      L.t0 = L.t_step = 0;
      L.mflags &= static_cast<uint16_t>(~2u);
      return true;
    }
    L.cx = L.sx;
    L.cy = L.sy;
    L.t0 = L.t_step = now_;
    L.count = 0;
    return true;
  }
  const int el = static_cast<int>(now_ - L.t0);
  if ((L.mflags & 0x300) == 0) {
    if (L.t0 + static_cast<uint32_t>(L.dur) <= now_) {
      if (!(L.mflags & 4)) {
        L.cx = L.sx + L.dx;
        L.cy = L.sy + L.dy;
        L.t0 = 0;
        L.mflags &= static_cast<uint16_t>(~2u);
        return true;
      }
      L.cx = L.sx;
      L.cy = L.sy;
      L.t0 = now_;
      return true;
    }
  } else {
    L.count = el / L.dur;
    if (L.repeat > 0 && L.repeat <= L.count) {
      L.cx = (L.mflags & 0x100) ? L.sx - L.dx * (L.repeat % 2) : L.sx + L.dx;
      L.cy = (L.mflags & 0x200) ? L.sy - L.dy * (L.repeat % 2) : L.sy + L.dy;
      L.t0 = 0;
      L.count = 0;
      L.mflags &= static_cast<uint16_t>(~2u);
      return true;
    }
  }
  int nx, ny;
  if (L.step_ms == 0) {
    // FUN_00428050: 왕복은 (cos(경과 × 180 / 길이) × 변화/2 − 변화/2) + 시작
    const auto wave = [&](int s, int d) { return (cos_r(d / 2, el * 0xB4 / L.dur) - d / 2) + s; };
    nx = (L.mflags & 0x100) ? wave(L.sx, L.dx) : L.sx + static_cast<int>(static_cast<double>(L.dx) * el / L.dur);
    ny = (L.mflags & 0x200) ? wave(L.sy, L.dy) : L.sy + static_cast<int>(static_cast<double>(L.dy) * el / L.dur);
  } else {
    if (now_ < L.t_step + static_cast<uint32_t>(L.step_ms)) return false;
    L.t_step = now_;
    nx = L.cx + L.step_x;
    ny = L.cy + L.step_y;
  }
  if (L.mflags & 0x80) {
    L.mflags &= static_cast<uint16_t>(~0x80u);
  } else if (L.cx == nx && L.cy == ny) {
    return false;
  }
  L.cx = nx;
  L.cy = ny;
  return true;
}

// ---------------------------------------------------------------- 스프라이트 묶음

bool VisualPlayer2::group_new(int g, int layer, int loops, int cap) {
  if (g < 0 || g > 7 || layer < 0 || layer > 9) return false;
  group_free(g);
  Group& G = groups_[static_cast<size_t>(g)];
  G.used = true;
  G.layer = layer;
  G.loops = loops;
  G.counted = loops >= 0;
  G.cap = static_cast<size_t>(std::max(cap, 0));
  return true;
}

void VisualPlayer2::group_free(int g) {
  if (g >= 0 && g < 8) groups_[static_cast<size_t>(g)] = Group{};
}

void VisualPlayer2::group_add(int g, int x, int y, int img, int sx, int sy, int w, int h, int ms) {
  if (g < 0 || g > 7 || !has_image(img)) return;
  Group& G = groups_[static_cast<size_t>(g)];
  if (!G.used || G.e.size() >= G.cap) return;
  G.e.push_back(Group::Entry{img, x, y, sx, sy, w, h, ms});
}

void VisualPlayer2::group_list(int g, int layer, int x, int y, int sx, int sy, int w, int h, int ms, int loops,
                               std::initializer_list<int> imgs) {
  if (!group_new(g, layer, loops, static_cast<int>(imgs.size()))) return;
  for (int img : imgs) group_add(g, x, y, img, sx, sy, w, h, ms);
}

void VisualPlayer2::group_tiles(int g, int layer, int x, int y, int tw, int th, int ms, int loops, int img) {
  // FUN_00428620: 이미지를 tw × th 조각으로 (왼쪽 위부터 가로로)
  if (!has_image(img) || tw <= 0 || th <= 0) return;
  const Surface8& im = images_[static_cast<size_t>(img)].img.pixels;
  int n = 0;
  for (int yy = 0; yy < im.height(); yy += th)
    for (int xx = 0; xx < im.width(); xx += tw) ++n;
  if (!group_new(g, layer, loops, n)) return;
  for (int yy = 0; yy < im.height(); yy += th)
    for (int xx = 0; xx < im.width(); xx += tw) group_add(g, x, y, img, xx, yy, tw, th, ms);
}

void VisualPlayer2::group_play(int g, bool on) {
  if (g < 0 || g > 7) return;
  groups_[static_cast<size_t>(g)].play = on;
  groups_[static_cast<size_t>(g)].t = 0;
}

bool VisualPlayer2::group_started(int g) const {
  if (g < 0 || g > 7) return false;
  const Group& G = groups_[static_cast<size_t>(g)];
  return G.counted && G.cur != 0;
}

bool VisualPlayer2::group_playing(int g) const {
  if (g < 0 || g > 7) return false;
  return groups_[static_cast<size_t>(g)].used && groups_[static_cast<size_t>(g)].play;
}

bool VisualPlayer2::tick_group(int g) {
  // FUN_0042b240: 항목 시간마다 다음, 끝이면 횟수 0 = 처음부터, 양수면 줄이고 다 쓰면 해제
  Group& G = groups_[static_cast<size_t>(g)];
  if (!G.used || !G.play || G.e.empty()) return false;
  if (G.t == 0) {
    G.t = now_;
    return true;
  }
  if (now_ < G.t + static_cast<uint32_t>(G.e[static_cast<size_t>(G.cur)].ms)) return false;
  ++G.cur;
  G.t = now_;
  if (G.cur < static_cast<int>(G.e.size())) return true;
  if (G.loops == 0) {
    G.cur = 0;
    return true;
  }
  if (G.loops > 0) --G.loops;
  if (G.loops < 1) {
    group_free(g);
    return false;
  }
  G.cur = 0;
  return true;
}

// ---------------------------------------------------------------- APD 스프라이트 (레이어 9)

bool VisualPlayer2::sheet_load(int n, const std::string& name, int pal_start, int pal_count) {
  if (n < 0 || n > 7) return false;
  SheetSlot& S = sheets_[static_cast<size_t>(n)];
  S = SheetSlot{};
  try {
    S.sheet = std::make_unique<SpriteSheet>(SpriteSheet::load(fs_, name + ".apd", PaletteSlot{pal_start, pal_count}));
  } catch (const std::exception&) {
    S.sheet.reset();
    return false;
  }
  std::vector<std::pair<std::string, std::string>> anims;
  for (const auto& an : S.sheet->apd().anims) anims.emplace_back(an.name, an.script);
  if (!compile_apd(S.tables, 0, anims)) {
    S.sheet.reset();
    return false;
  }
  S.pal_start = pal_start;
  S.pal_count = pal_count;
  return true;
}

void VisualPlayer2::sheet_palette(int n) {
  // FUN_00429ec0: 저장한 팔레트 구간을 목표 팔레트로
  const SheetSlot& S = sheets_[static_cast<size_t>(n)];
  if (!S.sheet) return;
  for (int i = S.pal_start; i < S.pal_start + S.pal_count && i < 256; ++i)
    fader_.target[static_cast<size_t>(i)] = S.sheet->palette()[static_cast<size_t>(i)];
}

bool VisualPlayer2::sprite_new(int n, int sheet, int x, int y) {
  if (n < 0 || n > 127 || sheet < 0 || sheet > 7 || !sheets_[static_cast<size_t>(sheet)].sheet) return false;
  Sprite& s = sprites_[static_cast<size_t>(n)];
  s = Sprite{};
  s.used = true;
  s.sheet = sheet;
  s.x = x;
  s.y = y;
  return true;
}

void VisualPlayer2::sprite_anim(int n, const std::string& anim, uint8_t flags) {
  if (n < 0 || n > 127) return;
  Sprite& s = sprites_[static_cast<size_t>(n)];
  if (!s.used) return;
  SheetSlot& S = sheets_[static_cast<size_t>(s.sheet)];
  const int ai = S.sheet ? S.sheet->apd().find_anim(anim) : -1;
  if (ai >= 0) s.player.start(S.tables, ai, static_cast<uint8_t>(flags | kAnimPlay));
}

// ---------------------------------------------------------------- 별 효과 (FUN_004246b0, 표 DAT_0044af20)

void VisualPlayer2::effect(int l, int kind, int pal_start, int pal_count) {
  // bmp\star를 pal_start부터 재배치해 목표 팔레트에, 레이어 자기 서피스, key 0xFC. 별 80개 초기화
  if (l < 0 || l > 9 || kind < 0 || kind > 3) return;
  const int slot = 255 - kind;  // 별 그림은 이미지 칸이 아니라 레이어에 붙지만 칸 하나를 빌려 둔다
  if (!load_image(slot, "star", pal_start, 10, pal_count)) return;
  for (int i = pal_start; i < pal_start + pal_count && i < 256; ++i)
    fader_.target[static_cast<size_t>(i)] = images_[static_cast<size_t>(slot)].img.palette[static_cast<size_t>(i)];
  Layer& L = layers_[static_cast<size_t>(l)];
  L.effect = kind;
  L.dst = Rect{0, 0, 640, 480};
  L.src = Rect{0, 0, 640, 480};
  L.slot = -1;
  L.mask = 0;
  set_key(l, 0xFC);
  auto& st = stars_[static_cast<size_t>(kind)];
  st.assign(80, Star{});
  star_t_[static_cast<size_t>(kind)] = 0;
  for (Star& s : st) {
    if (kind == 3) {  // FUN_00420430
      s.x = rng_.next(0x280);
      s.y = rng_.next(0x1E0);
      s.z = rng_.next(3) + 4;
    } else {  // FUN_0041ff80 / FUN_00420140 / FUN_004202f0
      s.x = rng_.next(0x500) - 0x280;
      s.y = rng_.next(0x3C0) - (kind == 2 ? 0x500 : 0x1E0);
      s.z = rng_.next(300);
    }
  }
}

void VisualPlayer2::free_effects() {
  for (auto& L : layers_) L.effect = -1;
}

bool VisualPlayer2::tick_effect(int l) {
  const int kind = layers_[static_cast<size_t>(l)].effect;
  if (kind < 0) return false;
  uint32_t& t = star_t_[static_cast<size_t>(kind)];
  if (now_ < t + 0x14) return false;  // 20ms마다
  t = now_;
  for (Star& s : stars_[static_cast<size_t>(kind)]) {
    if (kind == 0 || kind == 1) {  // FUN_0041fe10 (+0x32) / FUN_0041ffd0 (+0x14): 다가옴
      s.z += kind == 0 ? 0x32 : 0x14;
      if (s.z > 400) {
        s.x = rng_.next(0x780) - 0x3C0;
        s.y = rng_.next(0x5A0) - 0x2D0;
        s.z -= 300;
      }
    } else if (kind == 2) {  // FUN_00420190: 멀어짐
      s.z -= 0x32;
      if (s.z < 100) {
        s.x = rng_.next(0x780) - 0x3C0;
        s.y = rng_.next(0x5A0) - 0x5F0;
        s.z += 300;
      }
    } else {  // FUN_00420340: 종류 × 8 − 0x6A씩 위로 (0 아래면 + 0x1E0)
      const int v = s.z * 8 + s.y;
      s.y = v - 0x6A;
      if (s.y < 0) s.y = v + 0x176;
    }
  }
  return true;
}

void VisualPlayer2::draw_effect(int l) {
  // 그리기 콜백: 서피스를 0xFC로 채우고 별 16×16 (그림 칸 x = 단계 × 16)을 key 0xFC로 → 레이어를 key 0xFC로
  const Layer& L = layers_[static_cast<size_t>(l)];
  const int kind = L.effect;
  const int slot = 255 - kind;
  if (!L.visible || !has_image(slot)) return;
  const Surface8& star = images_[static_cast<size_t>(slot)].img.pixels;
  for (Star& s : stars_[static_cast<size_t>(kind)]) {
    int sx, sy, cell;
    if (kind == 3) {
      sx = s.x;
      sy = s.y;
      cell = s.z;
    } else {
      int i = (s.z - 100) / 0x19;
      if (i > 6) i = 7;
      cell = 7 - i;
      static constexpr int kCx[3] = {300, 10, 0x140}, kCy[3] = {300, 400, 800};
      sx = s.x * 100 / (s.z + 0x32) + kCx[kind];
      sy = s.y * 100 / (s.z + 0x32) + kCy[kind];
      if (sx < 0 || sy < 0 || sx > 0x280 || (kind != 2 && sy > 0x1E0)) s.z = kind == 2 ? 400 : 400;
    }
    const Rect src{cell * 16, 0, 16, 16};
    if (src.x < 0 || src.x + 16 > star.width()) continue;
    blit_masked(star, src, sx + L.off_x, sy + L.off_y, 0xFC, L.mask);
  }
}

// ---------------------------------------------------------------- 소리·시간·잘라내기

void VisualPlayer2::sound_load(int n, const std::string& name) {
  if (n >= 0 && n < 16) sounds_[static_cast<size_t>(n)] = name;
}

void VisualPlayer2::sound_play(int n, bool on) {
  if (n < 0 || n > 15 || sounds_[static_cast<size_t>(n)].empty() || !sound_) return;
  if (on) sound_->sound(sounds_[static_cast<size_t>(n)]);
}

void VisualPlayer2::bgm(int n) {
  // FUN_0042b840: midi\bgm%02d, 장면 시계 다시
  if (sound_) sound_->bgm(n, false);
  timer_start(0);
}

int VisualPlayer2::timer_elapsed() const {
  if (timer_ == 0) return 0;
  return static_cast<int>(now_ - timer_);
}

void VisualPlayer2::clip(int l, int t, int r, int b) {
  const int x0 = std::max(l, 0), y0 = std::max(t, 0), x1 = std::min(r, 640), y1 = std::min(b, 480);
  clip_ = Rect{x0, y0, std::max(0, x1 - x0), std::max(0, y1 - y0)};
}

// ---------------------------------------------------------------- 한 번 그리기

void VisualPlayer2::tick() {
  // FUN_0042aa20: 팔레트 회전, 레이어 이동, 스프라이트 묶음, 셀, 스프라이트, 효과 → 합성
  for (int l = 0; l < 10; ++l) {  // FUN_0042b600: 사진 팔레트를 목표로 즉시 → 검게 페이드
    Zoom& z = zooms_[static_cast<size_t>(l)];
    if (z.active && z.t + static_cast<uint32_t>(z.out_at) < now_) {
      fade(z.start, z.count, 0, 1);
      fade(z.start, z.count, z.speed, 2);
      z = Zoom{};
    }
  }
  for (int n = 0; n < 4; ++n) tick_cycle(n);
  for (int l = 0; l < 10; ++l)
    if (tick_move(l)) move_apply(l);
  for (int g = 0; g < 8; ++g) {
    if (!tick_group(g)) continue;
    const Group& G = groups_[static_cast<size_t>(g)];
    if (!G.used || G.e.empty()) continue;
    const Group::Entry& e = G.e[static_cast<size_t>(G.cur)];
    clear(G.layer);
    set_image(G.layer, e.x + G.x, e.y + G.y, e.img, e.sx, e.sy, e.w, e.h);
  }
  for (int l = 0; l < 10; ++l) tick_cel(l);
  for (Sprite& s : sprites_)
    if (s.used && sheets_[static_cast<size_t>(s.sheet)].sheet)
      s.player.update(sheets_[static_cast<size_t>(s.sheet)].tables, now_);
  for (int l = 0; l < 10; ++l) tick_effect(l);
  if (credit_scroll_ && credit_ms_ > 0) {  // FUN_0042b4f0
    const int el = static_cast<int>(now_ - credit_t0_);
    if (el >= credit_ms_) {
      credit_y_ = credit_y0_ + credit_dy_;
      credit_scroll_ = false;
    } else {
      credit_y_ = credit_y0_ + static_cast<int>(static_cast<double>(credit_dy_) * el / credit_ms_);
    }
    credits_place();
  }
  compose();
}

void VisualPlayer2::blit_masked(const Surface8& src, Rect s, int dx, int dy, int key, uint16_t mask) {
  // FUN_004096f0 / FUN_004098e0: 잘라내기 사각형 안에 color key(−1 = 없음)로, 디더 마스크 비트(4×4)가 켜진 화소는 건너뜀
  if (mask == 0xFFFF) return;
  for (int y = 0; y < s.h; ++y) {
    const int ty = dy + y;
    if (ty < clip_.y || ty >= clip_.y + clip_.h || s.y + y < 0 || s.y + y >= src.height()) continue;
    const uint8_t* row = src.row(s.y + y);
    uint8_t* out = back_.row(ty);
    for (int x = 0; x < s.w; ++x) {
      const int tx = dx + x;
      if (tx < clip_.x || tx >= clip_.x + clip_.w || s.x + x < 0 || s.x + x >= src.width()) continue;
      if (mask && (mask >> ((ty & 3) * 4 + (tx & 3)) & 1)) continue;
      const uint8_t v = row[s.x + x];
      if (key >= 0 && v == key) continue;
      out[tx] = v;
    }
  }
}

void VisualPlayer2::draw_layer(int l) {
  // FUN_0042a780: 이미지가 없으면 채움 사각형 (color key와 다를 때), 있으면 원본 사각형을 대상 + 오프셋에.
  // 셀 마스크가 0이 아니면 대상 = 셀 사각형, 디더로
  const Layer& L = layers_[static_cast<size_t>(l)];
  if (!L.visible) return;
  if (L.slot == -1) {
    if (L.dst.w <= 0 || L.dst.h <= 0 || L.key == L.fill) return;
    const int x0 = std::max(L.dst.x + L.off_x, clip_.x), y0 = std::max(L.dst.y + L.off_y, clip_.y);
    const int x1 = std::min(L.dst.x + L.off_x + L.dst.w, clip_.x + clip_.w);
    const int y1 = std::min(L.dst.y + L.off_y + L.dst.h, clip_.y + clip_.h);
    for (int y = y0; y < y1; ++y)
      for (int x = x0; x < x1; ++x)
        if (!L.mask || !(L.mask >> ((y & 3) * 4 + (x & 3)) & 1)) back_.row(y)[x] = static_cast<uint8_t>(L.fill);
    return;
  }
  if (!has_image(L.slot)) return;
  const Surface8& im = images_[static_cast<size_t>(L.slot)].img.pixels;
  if (L.mask == 0) {
    blit_masked(im, L.src, L.dst.x + L.off_x, L.dst.y + L.off_y, L.key, 0);
  } else if (L.mask != 0xFFFF) {
    blit_masked(im, L.src, L.cel_x + L.off_x, L.cel_y + L.off_y, L.key, L.mask);
  }
}

void VisualPlayer2::compose() {
  // FUN_0042a380: 뒷면을 지우고 순서대로 (9 = 스프라이트, 효과 레이어, 보통 레이어)
  back_.fill(0);
  for (int l : order_) {
    if (l == 9) {
      for (const Sprite& s : sprites_) {
        if (!s.used) continue;
        const SheetSlot& S = sheets_[static_cast<size_t>(s.sheet)];
        if (!S.sheet) continue;
        S.sheet->draw_pose(back_, s.player.pose(), s.player.draw_flip(), s.x + s.player.disp_x(), s.y + s.player.disp_y());
      }
    } else if (l == credit_layer_) {
      draw_credits();
    } else if (layers_[static_cast<size_t>(l)].effect >= 0) {
      draw_effect(l);
    } else {
      draw_layer(l);
    }
  }
}

}  // namespace ft

namespace ft {

// ---------------------------------------------------------------- 크레딧 (data\STAFF.LST)

bool VisualPlayer2::credits_load(int layer, const std::string& file, int ms) {
  // FUN_00429b60 → FUN_004293a0: 줄마다 /키:값/ 지시어(FUN_00429580)를 읽어 글 항목을 만들고 묶음 하나로.
  // 글 = 지시어 뒤의 나머지, /SPACE/ = " " 항목(높이 SPACESIZE). 묶음은 화면 아래(0x1E0)에서 위로 ms 동안
  credit_layer_ = layer;
  credits_.clear();
  auto d = fs_.read("data/" + file);
  if (!d) return false;
  if (!text_) text_ = std::make_unique<TextRenderer>(fonts_, Game::FT2);
  int size = 0x18, style = 0x24, color = 0xFF, deco = 0, linesp = 8, spacesz = 8, posx = 0, posy = 0;
  static const char* const kKeys[27] = {"SPACESIZE", "AUTO", "MANUAL", "SPACE", "[SPACE]", "POSX", "POSY",
                                        "CENTER", "NOCENTER", "FONTCOL", "DECOCOL", "LINESPACE", "SIZE",
                                        "SMALL", "NORMAL", "BIG", "GOTIC", "MINCHO", "ITALIC", "NOITALIC",
                                        "DECO", "NODECO", "BOLD", "NOBOLD", "PITCH", "NOPITCH", "CTRL"};
  const auto value = [](const std::string& s) {
    const size_t c = s.find(':');
    if (c == std::string::npos || c + 1 >= s.size() || s[c + 1] < '0' || s[c + 1] > '9') return -1;
    return std::atoi(s.c_str() + c + 1);
  };
  const std::string all(d->begin(), d->end());
  size_t p = 0;
  bool done = false;
  while (p < all.size() && !done) {
    size_t e = all.find('\n', p);
    if (e == std::string::npos) e = all.size();
    std::string line = all.substr(p, e - p);
    p = e + 1;
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line.empty()) continue;
    std::string text;
    bool has = false;
    if (line[0] != '/') {
      text = line;
      has = true;
    } else if (line.size() > 1 && line[1] == '/') {
      continue;  // 주석
    } else {
      size_t i = 0;
      while (i < line.size() && line[i] == '/') {
        ++i;
        const size_t close = line.find('/', i);
        const std::string tok = line.substr(i, close == std::string::npos ? std::string::npos : close - i);
        int k = -1;
        for (int n = 0; n < 27; ++n) {
          const std::string key = kKeys[n];
          if (tok.compare(0, key.size(), key) == 0 && (tok.size() == key.size() || tok[key.size()] == ':')) {
            k = n;
            break;
          }
        }
        const int v = value(tok);
        switch (k) {
          case 0: if (v >= 0) spacesz = v; break;
          case 3: case 4: text = " "; has = true; break;
          case 5: if (v >= 0) posx = v; break;
          case 6: if (v >= 0) posy = v; break;
          case 9: if (v >= 0) color = v; break;
          case 10: if (v >= 0) deco = v; break;
          case 11: if (v >= 0) linesp = v; break;
          case 12: if (v >= 0) size = v; break;
          case 13: size = 0x10; break;
          case 14: size = 0x18; break;
          case 15: size = 0x20; break;
          case 16: style |= 2; break;
          case 17: style &= ~2; break;
          case 18: style |= 8; break;
          case 19: style &= ~8; break;
          case 20: style |= 0x20; break;
          case 21: style &= ~0x20; break;
          case 22: style |= 4; break;
          case 23: style &= ~4; break;
          case 24: style |= 0x10; break;
          case 25: style &= ~0x10; break;
          case 26: done = true; break;  // 쪽 끝: 첫 묶음만 흐른다
          default: break;
        }
        if (has || close == std::string::npos) break;
        i = close + 1;
        if (i < line.size() && line[i] != '/') {
          text = line.substr(i);
          has = true;
          break;
        }
      }
    }
    if (!has || text.empty()) continue;
    CreditItem it;
    it.text = text;
    it.size = size;
    it.color = color;
    it.deco = deco;
    it.style = static_cast<uint16_t>(style);
    text_->set(size, color, (style & 8) ? 3 : 1);
    it.h = text_->font().line_height() + 3;  // FUN_004288b0 (cy + 3)
    credits_.push_back(std::move(it));
  }
  // FUN_00428ed0: 높이 = Σ(글 높이 또는 SPACESIZE + LINESPACE) − LINESPACE
  int h = 0;
  for (const CreditItem& it : credits_) h += (it.text == " " ? spacesz : it.h) + linesp;
  credit_h_ = h - linesp;
  credit_x_ = posx;
  credit_y_ = posy;
  // 놓는 간격은 묶음에 저장된 값 (FUN_00429070: 글이면 높이 + LINESPACE, 빈 줄이면 LINESPACE + SPACESIZE)
  for (CreditItem& it : credits_)
    if (it.text == " ") it.h = -spacesz;  // 표시: 빈 줄
  credit_y0_ = 0x1E0;
  credit_dy_ = -0x1E0 - credit_h_;
  credit_ms_ = ms;
  credit_y_ = credit_y0_;
  credit_scroll_ = false;
  credit_linesp_ = linesp;
  credits_place();
  return true;
}

void VisualPlayer2::credits_place() {
  int y = credit_y_;
  for (CreditItem& it : credits_) {
    it.x = credit_x_;
    it.y = y;
    y += it.h < 0 ? credit_linesp_ - it.h : it.h + credit_linesp_;
  }
}

void VisualPlayer2::credits_start() {
  credit_scroll_ = true;  // FUN_00429aa0(묶음, 1): 흐름 시작
  credit_t0_ = now_;
}

void VisualPlayer2::credits_free() {
  credits_.clear();
  credit_scroll_ = false;
}

void VisualPlayer2::draw_credits() {
  // FUN_0042a430: 잘라내기 사각형에 걸치는 항목만 (글 = FONTCOL, 테두리 = DECOCOL, key 0xF9)
  if (!text_) return;
  const Layer& L = layers_[static_cast<size_t>(credit_layer_)];
  for (const CreditItem& it : credits_) {
    if (it.text == " " || it.h <= 0) continue;
    const int x = L.off_x + it.x, y = L.off_y + it.y;
    if (y + it.h <= clip_.y || y >= clip_.y + clip_.h) continue;
    text_->set(it.size, it.color, (it.style & 0x20) ? ((it.style & 8) ? 3 : 1) : 0);
    text_->set_outline(it.deco);
    text_->draw(back_, x, y, it.text);
  }
  text_->set_outline(-1);
}

// ---------------------------------------------------------------- 사진 확대 이동 (FUN_0042a220)

void VisualPlayer2::zoom(int l, int slot, int start, int count, int cx, int cy, int ex, int ey, int dur, int fade_ms) {
  // 이미지를 (cx, cy) 가운데에서 (ex, ey)쪽으로 dur 동안 옮기고 (오프셋 이동 0x60), 팔레트는 검게 → 목표로
  // fade_ms / 128 속도. dur − fade_ms 뒤에 검게 페이드 (FUN_0042b600)
  if (l < 0 || l > 9 || !has_image(slot) || dur == 0) return;
  Zoom& z = zooms_[static_cast<size_t>(l)];
  z = Zoom{};
  z.active = true;
  z.t = now_;
  z.speed = fade_ms / 128;
  z.out_at = dur - fade_ms;
  z.start = start;
  z.count = count;
  const Surface8& im = images_[static_cast<size_t>(slot)].img.pixels;
  move(l, slot, cx - im.width() / 2, cy - im.height() / 2, cx - ex, cy - ey, dur, 0x60);
  move_start(l, true);
  fade(start, count, 0, 2);
  pal_image(slot, start, count);
  fade(start, count, z.speed, 1);
}

}  // namespace ft
