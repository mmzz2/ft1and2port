#include "core/bmp.h"

#include <cstring>

namespace ft {

IndexedImage load_bmp(const Bytes& d) {
  if (d.size() < 54 || d[0] != 'B' || d[1] != 'M') throw FormatError("BMP가 아님");
  const uint32_t off_bits = rd_u32(d, 10);
  const uint32_t hdr_size = rd_u32(d, 14);
  if (hdr_size < 40) throw FormatError("지원하지 않는 BMP 헤더");
  const int32_t w = rd_i32(d, 18);
  const int32_t h_raw = rd_i32(d, 22);
  const uint16_t bpp = rd_u16(d, 28);
  const uint32_t comp = rd_u32(d, 30);
  uint32_t colors = rd_u32(d, 46);
  if (bpp != 8 || comp != 0) throw FormatError("8bpp 비압축 BMP만 지원");
  if (w <= 0 || h_raw == 0) throw FormatError("BMP 크기 오류");
  if (colors == 0 || colors > 256) colors = 256;

  const bool top_down = h_raw < 0;
  const int h = top_down ? -h_raw : h_raw;
  IndexedImage img;
  img.pixels = Surface8(w, h);

  const size_t pal_off = 14 + hdr_size;
  need(d, pal_off, colors * 4, "BMP 팔레트");
  for (uint32_t i = 0; i < colors; ++i) {
    img.palette[i] = Rgb{d[pal_off + i * 4 + 2], d[pal_off + i * 4 + 1], d[pal_off + i * 4]};
  }
  const size_t stride = (static_cast<size_t>(w) + 3) & ~size_t{3};
  need(d, off_bits, stride * h, "BMP 픽셀");
  for (int y = 0; y < h; ++y) {
    const int src_row = top_down ? y : (h - 1 - y);
    std::memcpy(img.pixels.row(y), d.data() + off_bits + stride * src_row, w);
  }
  return img;
}

void relocate_palette(IndexedImage& img, int dst, int src, int count) {
  // 원본은 memcpy(겹침 허용 구현)로 팔레트 블록을 옮긴다.
  std::memmove(&img.palette[dst], &img.palette[src], sizeof(Rgb) * count);
  for (uint8_t& p : img.pixels.data()) {
    if (p >= src && p < src + count) p = static_cast<uint8_t>(p - src + dst);
  }
}

}  // namespace ft
