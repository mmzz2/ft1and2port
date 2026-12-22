#include "core/font.h"

#include <algorithm>
#include <fstream>
#include <iterator>

namespace ft {

BitmapFont BitmapFont::parse(const Bytes& d) {
  need(d, 0, 16, "ftf header");
  if (d[0] != 'F' || d[1] != 'T' || d[2] != 'F' || d[3] != '2') {
    throw FormatError("ftf: 형식이 다름 (tools/make_fonts.py로 다시 생성)");
  }
  BitmapFont f;
  f.height_ = rd_u16(d, 4);
  f.cy_ = rd_u16(d, 6);
  f.ascent_ = rd_i16(d, 8);
  const uint32_t n = rd_u32(d, 12);
  const size_t table = 16;
  const size_t bits = table + static_cast<size_t>(n) * 16;
  need(d, table, static_cast<size_t>(n) * 16, "ftf glyphs");
  f.codes_.reserve(n);
  f.glyphs_.reserve(n);
  for (uint32_t i = 0; i < n; ++i) {
    const size_t o = table + static_cast<size_t>(i) * 16;
    Glyph g;
    f.codes_.push_back(rd_u16(d, o));
    g.advance = rd_i16(d, o + 2);
    g.left = rd_i16(d, o + 4);
    g.top = rd_i16(d, o + 6);
    g.w = rd_u16(d, o + 8);
    g.h = rd_u16(d, o + 10);
    g.offset = rd_u32(d, o + 12);
    need(d, bits + g.offset, static_cast<size_t>((g.w + 7) / 8) * g.h, "ftf bitmap");
    f.glyphs_.push_back(g);
  }
  if (!std::is_sorted(f.codes_.begin(), f.codes_.end())) throw FormatError("ftf: 코드 순서가 다름");
  f.bits_.assign(d.begin() + static_cast<std::ptrdiff_t>(bits), d.end());
  return f;
}

const Glyph* BitmapFont::find(uint16_t code) const {
  auto it = std::lower_bound(codes_.begin(), codes_.end(), code);
  if (it == codes_.end() || *it != code) return nullptr;
  return &glyphs_[static_cast<size_t>(it - codes_.begin())];
}

uint16_t BitmapFont::next_char(std::string_view text, size_t& pos) {
  const auto b = static_cast<uint8_t>(text[pos++]);
  if (b >= 0x81 && b <= 0xFE && pos < text.size() && text[pos] != '\0') {
    return static_cast<uint16_t>(b << 8 | static_cast<uint8_t>(text[pos++]));
  }
  return b;
}

int BitmapFont::measure(std::string_view text) const {
  int cx = 0;
  for (size_t p = 0; p < text.size();) {
    const Glyph* g = find(next_char(text, p));
    if (g) cx += g->advance;
  }
  return cx;
}

void BitmapFont::draw(Surface8& dst, int x, int y, std::string_view text, uint8_t value) const {
  int pen = x;
  for (size_t p = 0; p < text.size();) {
    const Glyph* g = find(next_char(text, p));
    if (!g) continue;
    const int stride = (g->w + 7) / 8;
    const uint8_t* src = bits_.data() + g->offset;
    for (int r = 0; r < g->h; ++r) {
      const int yy = y + g->top + r;
      if (yy < 0 || yy >= dst.height()) continue;
      uint8_t* row = dst.row(yy);
      for (int c = 0; c < g->w; ++c) {
        if (!(src[r * stride + (c >> 3)] & (0x80 >> (c & 7)))) continue;
        const int xx = pen + g->left + c;
        if (xx >= 0 && xx < dst.width()) row[xx] = value;
      }
    }
    pen += g->advance;
  }
}

const BitmapFont& FontLibrary::get(const std::string& name, int size) {
  auto key = std::make_pair(name, size);
  auto it = cache_.find(key);
  if (it != cache_.end()) return *it->second;
  const auto path = dir_ / (name + "_" + std::to_string(size) + ".ftf");
  std::ifstream f(path, std::ios::binary);
  if (!f) throw FormatError("글꼴 파일이 없음: " + path.string() + " (tools/make_fonts.py로 생성)");
  Bytes data((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  auto font = std::make_unique<BitmapFont>(BitmapFont::parse(data));
  const BitmapFont& ref = *font;
  cache_.emplace(key, std::move(font));
  return ref;
}

}  // namespace ft
