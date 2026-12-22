#include "core/surface.h"

#include <algorithm>
#include <cstring>

namespace ft {

void Surface8::fill(uint8_t v) { std::fill(px_.begin(), px_.end(), v); }

void Surface8::blit(const Surface8& src, Rect r, int dx, int dy, int key) {
  if (r.w <= 0 || r.h <= 0) return;
  if (r.x < 0 || r.y < 0 || r.x + r.w > src.width() || r.y + r.h > src.height()) return;
  // 대상 범위로 자르기
  if (dx < 0) {
    r.x -= dx;
    r.w += dx;
    dx = 0;
  }
  if (dy < 0) {
    r.y -= dy;
    r.h += dy;
    dy = 0;
  }
  if (dx + r.w > w_) r.w = w_ - dx;
  if (dy + r.h > h_) r.h = h_ - dy;
  if (r.w <= 0 || r.h <= 0) return;

  for (int y = 0; y < r.h; ++y) {
    const uint8_t* s = src.row(r.y + y) + r.x;
    uint8_t* d = row(dy + y) + dx;
    if (key < 0) {
      std::memcpy(d, s, r.w);
    } else {
      const auto k = static_cast<uint8_t>(key);
      for (int x = 0; x < r.w; ++x) {
        if (s[x] != k) d[x] = s[x];
      }
    }
  }
}

void Surface8::blit_flip(const Surface8& src, Rect r, int dx, int dy, int key, int flip) {
  if ((flip & 3) == 0) {
    blit(src, r, dx, dy, key);
    return;
  }
  if (r.w <= 0 || r.h <= 0) return;
  if (r.x < 0 || r.y < 0 || r.x + r.w > src.width() || r.y + r.h > src.height()) return;
  const bool fx = flip & 1, fy = flip & 2;
  const int x0 = std::max(0, -dx), x1 = std::min(r.w, w_ - dx);
  const int y0 = std::max(0, -dy), y1 = std::min(r.h, h_ - dy);
  for (int y = y0; y < y1; ++y) {
    const int sy = r.y + (fy ? (r.h - 1 - y) : y);
    const uint8_t* s = src.row(sy);
    uint8_t* d = row(dy + y);
    for (int x = x0; x < x1; ++x) {
      const uint8_t v = s[r.x + (fx ? (r.w - 1 - x) : x)];
      if (key < 0 || v != static_cast<uint8_t>(key)) d[dx + x] = v;
    }
  }
}

void Surface8::blit_flip_dither(const Surface8& src, Rect r, int dx, int dy, int key, int flip, uint16_t mask) {
  if (mask == 0) {
    blit_flip(src, r, dx, dy, key, flip);
    return;
  }
  if (mask == 0xFFFF || r.w <= 0 || r.h <= 0) return;
  if (r.x < 0 || r.y < 0 || r.x + r.w > src.width() || r.y + r.h > src.height()) return;
  const bool fx = flip & 1, fy = flip & 2;
  const int x0 = std::max(0, -dx), x1 = std::min(r.w, w_ - dx);
  const int y0 = std::max(0, -dy), y1 = std::min(r.h, h_ - dy);
  for (int y = y0; y < y1; ++y) {
    const int sy = r.y + (fy ? (r.h - 1 - y) : y);
    const uint8_t* s = src.row(sy);
    uint8_t* d = row(dy + y);
    const int shift = 12 - 4 * ((y - y0) % 4);
    for (int x = x0; x < x1; ++x) {
      const int bit = (3 - (x - x0) % 4) + shift;
      if (mask & (1u << bit)) continue;
      const uint8_t v = s[r.x + (fx ? (r.w - 1 - x) : x)];
      if (key < 0 || v != static_cast<uint8_t>(key)) d[dx + x] = v;
    }
  }
}

void Surface8::blit_clip(const Surface8& src, Rect r, int dx, int dy, int key, Rect clip) {
  // 대상 사각형을 clip과 겹치는 부분으로 줄이고 원본 사각형도 같은 만큼 옮긴다
  const int x0 = std::max(dx, clip.x), y0 = std::max(dy, clip.y);
  const int x1 = std::min(dx + r.w, clip.x + clip.w), y1 = std::min(dy + r.h, clip.y + clip.h);
  if (x1 <= x0 || y1 <= y0) return;
  blit(src, Rect{r.x + (x0 - dx), r.y + (y0 - dy), x1 - x0, y1 - y0}, x0, y0, key);
}

}  // namespace ft
