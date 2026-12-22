// 8비트 팔레트 BMP와 원본의 팔레트 재배치.
#pragma once

#include <array>
#include <cstdint>

#include "core/bytes.h"
#include "core/surface.h"

namespace ft {

struct Rgb {
  uint8_t r = 0, g = 0, b = 0;
  bool operator==(const Rgb& o) const { return r == o.r && g == o.g && b == o.b; }
};

using Palette = std::array<Rgb, 256>;

struct IndexedImage {
  Surface8 pixels;  // 위→아래 순서로 저장
  Palette palette{};
};

// 8bpp 비압축 BMP만 지원 (원본 리소스는 전부 이 형식). 아니면 FormatError.
IndexedImage load_bmp(const Bytes& data);

// 원본 FUN_004081f0(bmp, dst, src, count):
// 팔레트 src..src+count-1을 dst..로 옮기고(겹침 허용), 그 범위의 픽셀 인덱스도 옮긴다.
// 맵 타일셋·배경은 (dst=32, src=10, count=112)로 호출된다.
void relocate_palette(IndexedImage& img, int dst, int src, int count);

}  // namespace ft
