// 맵 이미지 렌더링 (원본 FUN_00415869 + FUN_004103e3 + FUN_00410907).
#pragma once

#include <functional>
#include <vector>

#include "core/bmp.h"
#include "core/gamefs.h"
#include "core/surface.h"
#include "game/mapdata.h"

namespace ft {

struct LoadedTileset {
  IndexedImage image;  // 팔레트 재배치(10..121 → 32..143) 완료
  int key = -1;        // color key = 왼쪽 위 픽셀 인덱스
};

struct MapImage {
  Surface8 pixels;  // 맵 전체 이미지 (pixel_width x pixel_height)
  Palette palette{};  // 타일셋이 정한 팔레트. 32..143 외 영역은 마지막 타일셋 BMP의 값
  bool has_palette = false;
  IndexedImage background;  // 배경 BMP (팔레트 재배치 후). 없으면 0×0
  bool has_background = false;
  std::vector<LoadedTileset> tilesets;  // 칸 조각을 다시 그릴 때 사용
};

// FUN_00410907: 칸 하나의 지정 레이어 조각을 (화면 = 맵 이미지 좌표 − 스크롤) clip 안에 다시 그린다.
// checker면 FT2 FUN_00402a20 비트 4처럼 체크무늬로 반투명: 맵 좌표 x + y가 홀수인 픽셀은 그리지 않는다
void draw_cell_layer(Surface8& dst, const MapData& map, const MapImage& img, const MapCell& cell, int layer,
                     int scroll_x, int scroll_y, Rect clip, bool checker = false);

// 맵 위에 스프라이트를 원본 순서로 그린다 (FT1 FUN_0040eb88, 맵 이미지는 이미 그려져 있어야 함).
//   - 스프라이트를 깊이(+0x46: 칸 x+y) → 종류(+0x48) 순으로 원본의 교환 정렬로 늘어놓는다
//   - 대각선 줄 c마다: 등록된 사각형과 겹치는 그 줄 칸의 레이어 0 조각 → 깊이 c 스프라이트(그리고 사각형 등록,
//     최대 100개) → 레이어 1 조각. 사각형 안에서만 다시 그리므로 앞줄 조각이 스프라이트를 가린다
struct SpriteDraw {
  int depth = 0;  // 칸 x + y
  int mode = 4;   // FUN_0040c47c의 마지막 인자 (유닛 4, AI 7 유닛 3, 오브젝트 3/5)
  std::function<Rect(Surface8&)> draw;  // 그리고 차지한 사각형(화면 좌표)을 돌려준다
};
// checker: 다시 그리는 칸 조각을 체크무늬 반투명으로 (FT2 EnablePermiation, FUN_004037b0)
void draw_sprites_over_map(Surface8& dst, const MapData& map, const MapImage& img, int scroll_x, int scroll_y,
                           std::vector<SpriteDraw> sprites, bool checker = false);

// 타일셋을 원본 방식으로 읽는다 (FUN_00415869의 앞부분).
LoadedTileset load_tileset(const GameFS& fs, const std::string& name);

// 맵 이미지를 만든다. background_index는 빈 곳을 채울 팔레트 인덱스.
// with_background: 배경 BMP를 맵 이미지의 (params[2]*32, params[3]*16)에 깐다 (FT2 방식).
//   원본 FT2는 배경을 매 프레임 화면에 따로 그린다 (FUN_00407140, background_screen_pos 참조).
//   맵과 같은 속도로 움직이는 맵(params[0] = params[1] = 1)에서는 이 고정 배치와 같다.
// FT2 FUN_00407140: 스크롤 (scroll_x, scroll_y)일 때 배경을 그릴 화면 위치.
// x = params[2]*32 + 320 + (−320 − scroll_x) / params[0]  (params[0] = 0이면 나눗셈 항 없음), y도 같은 식 (16, 240, params[1])
void background_screen_pos(const MapData& map, int scroll_x, int scroll_y, int& x, int& y);

MapImage render_map(const GameFS& fs, const MapData& map, uint8_t background_index = 0,
                    bool with_background = false);

}  // namespace ft
