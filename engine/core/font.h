// 비트맵 글꼴 (.ftf, tools/make_fonts.py가 Windows GDI 글리프로 만든다).
//
// 원본은 GDI TextOutA로 CP949 문자열을 그린다. 글리프를 펜 위치에 겹쳐 찍은 결과가
// GDI가 문자열 전체를 그린 결과와 같다 (tools/compare_text.py로 확인).
#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "core/bytes.h"
#include "core/surface.h"

namespace ft {

struct Glyph {
  int16_t advance = 0;
  int16_t left = 0, top = 0;  // TextOut 원점 기준
  uint16_t w = 0, h = 0;
  uint32_t offset = 0;  // 비트맵 데이터 안의 위치
};

class BitmapFont {
 public:
  static BitmapFont parse(const Bytes& data);

  int height() const { return height_; }  // CreateFont 높이
  int line_height() const { return cy_; }  // GetTextExtentPoint32의 cy
  int ascent() const { return ascent_; }     // GetOutlineTextMetrics의 otmAscent

  // CP949 문자열의 GetTextExtentPoint32 cx
  int measure(std::string_view text) const;
  // TextOut(x, y): 글자 픽셀을 value로 칠한다. 대상 범위 밖은 잘린다.
  void draw(Surface8& dst, int x, int y, std::string_view text, uint8_t value) const;

  // 없는 글자는 nullptr
  const Glyph* find(uint16_t code) const;

  // CP949 한 글자 읽기 (CharNextA 규칙: 0x81~0xFE 다음에 NUL이 아닌 바이트가 오면 2바이트)
  static uint16_t next_char(std::string_view text, size_t& pos);

 private:
  int height_ = 0, cy_ = 0, ascent_ = 0;
  std::vector<uint16_t> codes_;  // 오름차순
  std::vector<Glyph> glyphs_;
  std::vector<uint8_t> bits_;
};

// fonts/<game>/<name>_<size>.ftf를 필요할 때 읽어 둔다.
class FontLibrary {
 public:
  explicit FontLibrary(std::filesystem::path dir) : dir_(std::move(dir)) {}
  // 없으면 FormatError
  const BitmapFont& get(const std::string& name, int size);
  const std::filesystem::path& dir() const { return dir_; }

 private:
  std::filesystem::path dir_;
  std::map<std::pair<std::string, int>, std::unique_ptr<BitmapFont>> cache_;
};

}  // namespace ft
