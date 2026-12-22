#include "game/text.h"

#include <algorithm>
#include <string>

#include "core/gamefs.h"

namespace ft {

Game detect_game(const GameFS& fs) { return fs.exists("data/staff.lst") ? Game::FT2 : Game::FT1; }

void TextRenderer::set(int size, int color, int style) {
  if (size >= 0) size_ = size;
  if (color >= 0) color_ = color;
  if (style >= 0) style_ = style;
}

const BitmapFont& TextRenderer::font() {
  // FT1: 스타일 3이면 바탕체(기울임), 아니면 굴림체. FT2: 바탕 (스타일 3이면 기울임). 모두 굵게(700)
  const bool italic = style_ == 3;
  if (game_ == Game::FT1) return fonts_.get(italic ? "batangche_bi" : "gulimche_b", size_);
  return fonts_.get(italic ? "batang_bi" : "batang_b", size_);
}

// 같은 서피스 안의 color key 블릿. 원본 영역을 먼저 복사해 둔 것과 같다.
void TextRenderer::self_blit(int sx, int sy, int sw, int sh, int dx, int dy) {
  // GDI BitBlt처럼 서피스 밖은 잘라서 복사한다 (글이 서피스보다 넓으면 통째로 빠지던 문제: 긴 스테이지 이름)
  sw = std::min(sw, scratch_.width() - sx);
  sh = std::min(sh, scratch_.height() - sy);
  if (sw <= 0 || sh <= 0) return;
  tmp_ = Surface8(sw, sh, kKey);
  tmp_.blit(scratch_, Rect{sx, sy, sw, sh}, 0, 0);
  scratch_.blit(tmp_, Rect{0, 0, sw, sh}, dx, dy, kKey);
}

Rect TextRenderer::draw(Surface8& dst, int x, int y, std::string_view text_in, int* ascent) {
  const BitmapFont& f = font();
  const int cx = f.measure(text_in) + (game_ == Game::FT2 ? 0x21 : 3);
  const int cy = f.line_height() + 3;
  if (ascent) *ascent = f.ascent();
  std::string text(text_in);
  if (game_ == Game::FT2) {
    // CP949 뒷바이트에는 0x2A, 0x5F가 없으므로 바이트 단위 치환이 글자 단위와 같다
    for (char& c : text) {
      if (c == '_') c = ' ';
      else if (c == '*') c = ',';
    }
  }

  // 1. (0, 0, cx, 2cy)를 키 색으로 채움 (나머지는 이전 내용 그대로)
  const int fw = std::min(cx, scratch_.width());
  const int fh = std::min(2 * cy, scratch_.height());
  for (int r = 0; r < fh; ++r) std::fill_n(scratch_.row(r), fw, kKey);
  // 2. (0, cy)에 흰색 글자 (GDI는 서피스 전체로 잘라서 그림)
  f.draw(scratch_, 0, cy, text, 0xFF);
  // 3. 테두리 / 그림자
  uint8_t outline = 0x10;
  if (style_ == 1 || style_ == 3) {
    static constexpr int kOff[5][2] = {{2, 2}, {1, 2}, {2, 1}, {3, 2}, {2, 3}};
    for (const auto& o : kOff) self_blit(0, cy, cx, cy, o[0], o[1]);
    self_blit(1, 1, cx - 1, cy - 1, 0, 0);
    if (outline_override_ >= 0) outline = static_cast<uint8_t>(outline_override_);
  } else if (style_ == 2) {
    self_blit(0, cy, cx, cy, 0, 0);
    outline = 0xF8;
  }
  // 4. 위 절반 = 테두리색, 아래 절반 = 글자색
  for (int r = 0; r < fh; ++r) {
    uint8_t* row = scratch_.row(r);
    const uint8_t v = r < cy ? outline : static_cast<uint8_t>(color_);
    for (int c = 0; c < fw; ++c) {
      if (row[c] != kKey) row[c] = v;
    }
  }
  // 5. 글자를 (1, 1)로
  self_blit(0, cy, cx, cy, 1, 1);
  // 6. 대상에 그림
  dst.blit(scratch_, Rect{0, 0, fw, std::min(cy, scratch_.height())}, x, y, kKey);
  return Rect{x, y, cx, cy};
}

}  // namespace ft
