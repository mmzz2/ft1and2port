// 원본 글자 출력: 테두리·그림자가 있는 한 줄 텍스트.
// FT1 FUN_00407b06 (상태 설정 FUN_00407ac5), FT2 FUN_0042f830 (상태 FUN_0042f800).
// 참조 구현: tools/ftlib/textref.py
//
// FT2 차이: 폭이 글자 크기 + 0x21, 그리기 전에 '_' → ' ', '*' → ',' (폭은 바꾸기 전 문자열로 잼),
//           글꼴 ascent를 돌려줌
#pragma once

#include <string_view>

#include "core/font.h"
#include "core/surface.h"

namespace ft {

enum class Game { FT1, FT2 };

class GameFS;
// FT2에만 있는 data\staff.lst로 구분
Game detect_game(const GameFS& fs);

class TextRenderer {
 public:
  static constexpr uint8_t kKey = 0xFE;  // 임시 서피스 color key

  TextRenderer(FontLibrary& fonts, Game game) : fonts_(fonts), game_(game), scratch_(640, 480, 0) {}

  // FUN_00407ac5(size, color, style): 음수면 그대로 둔다
  void set(int size, int color, int style);
  int size() const { return size_; }
  int color() const { return color_; }
  int style() const { return style_; }
  // 테두리 색을 바꿈 (FT2 비주얼 장면 글 FUN_0040b0d0: DECOCOL). −1 = 기본 (스타일 1·3은 0x10)
  void set_outline(int c) { outline_override_ = c; }

  // 스타일: 0 = 글자만, 1 = 테두리(0x10), 2 = 왼쪽 위 그림자(0xF8), 3 = 테두리 + 바탕체 기울임
  // (x, y)에 그리고 차지한 영역 (x, y, cx, cy)를 돌려준다. cx = 글자 폭 + 3 (FT2 + 0x21), cy = 높이 + 3.
  // ascent가 있으면 글꼴 otmAscent를 넣는다 (FT2)
  Rect draw(Surface8& dst, int x, int y, std::string_view text, int* ascent = nullptr);

  // 스타일에 맞는 글꼴
  const BitmapFont& font();

 private:
  void self_blit(int sx, int sy, int sw, int sh, int dx, int dy);

  FontLibrary& fonts_;
  Game game_;
  int size_ = 16, color_ = 0xFF, style_ = 0;  // 원본 초기값 (DAT_004523ac/b0/b4)
  int outline_override_ = -1;
  Surface8 scratch_;
  Surface8 tmp_;
};

}  // namespace ft
