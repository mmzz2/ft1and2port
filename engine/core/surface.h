// 8비트 인덱스 서피스 (원본 DirectDraw 8bpp 서피스 대응).
#pragma once

#include <cstdint>
#include <vector>

namespace ft {

struct Rect {
  int x = 0, y = 0, w = 0, h = 0;
};

class Surface8 {
 public:
  Surface8() = default;
  Surface8(int w, int h, uint8_t fill = 0) : w_(w), h_(h), px_(static_cast<size_t>(w) * h, fill) {}

  int width() const { return w_; }
  int height() const { return h_; }
  uint8_t* row(int y) { return px_.data() + static_cast<size_t>(y) * w_; }
  const uint8_t* row(int y) const { return px_.data() + static_cast<size_t>(y) * w_; }
  uint8_t at(int x, int y) const { return px_[static_cast<size_t>(y) * w_ + x]; }
  std::vector<uint8_t>& data() { return px_; }
  const std::vector<uint8_t>& data() const { return px_; }

  void fill(uint8_t v);
  // 사각형 채우기 (대상 범위로 자름)
  void fill_rect(Rect r, uint8_t v) {
    const int x0 = r.x < 0 ? 0 : r.x, y0 = r.y < 0 ? 0 : r.y;
    const int x1 = r.x + r.w > w_ ? w_ : r.x + r.w, y1 = r.y + r.h > h_ ? h_ : r.y + r.h;
    for (int y = y0; y < y1; ++y)
      for (int x = x0; x < x1; ++x) px_[static_cast<size_t>(y) * w_ + x] = v;
  }

  // src의 src_rect 영역을 (dx, dy)에 복사. key >= 0이면 그 인덱스는 건너뛴다 (color key).
  // 원본 서피스·대상 범위를 벗어나는 부분은 잘린다.
  // src_rect가 src 범위를 벗어나면 아무것도 그리지 않는다 (DirectDraw Blt 실패와 같음).
  void blit(const Surface8& src, Rect src_rect, int dx, int dy, int key = -1);

  // 반전 블릿 (DirectDraw DDBLTFX_MIRRORLEFTRIGHT / MIRRORUPDOWN).
  // flip 비트0: 좌우, 비트1: 상하. 원본 영역 전체를 대상 (dx, dy)부터 뒤집어 그린 결과에서
  // 대상 범위를 벗어난 부분만 잘라낸다.
  void blit_flip(const Surface8& src, Rect src_rect, int dx, int dy, int key, int flip);

  // 반투명 블릿 (FUN_0040e556 + FUN_0040e7f4/e896). 그려지는 영역(대상 범위로 자른 뒤)의 왼쪽 위에서
  // 줄 r, 칸 c를 세어 비트 (3 − c%4) + (12 − 4·(r%4))가 mask에서 켜져 있으면 그 픽셀은 건너뛴다
  void blit_flip_dither(const Surface8& src, Rect src_rect, int dx, int dy, int key, int flip, uint16_t mask);

  // blit을 대상 좌표의 clip 사각형 안으로만 (원본 FUN_0040791d로 자른 뒤 FUN_0044afac)
  void blit_clip(const Surface8& src, Rect src_rect, int dx, int dy, int key, Rect clip);

 private:
  int w_ = 0, h_ = 0;
  std::vector<uint8_t> px_;
};

}  // namespace ft
