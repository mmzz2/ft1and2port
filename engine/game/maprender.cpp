#include "game/maprender.h"

#include <algorithm>

#include "game/text.h"

namespace ft {

namespace {
constexpr int kRelocDst = 0x20, kRelocSrc = 10, kRelocCount = 0x70;
}

LoadedTileset load_tileset(const GameFS& fs, const std::string& name) {
  LoadedTileset t;
  t.image = load_bmp(fs.read_required("map/" + name));
  relocate_palette(t.image, kRelocDst, kRelocSrc, kRelocCount);
  // 원본: 재배치 후 DIB의 화면상 왼쪽 위 픽셀을 color key로 설정
  t.key = t.image.pixels.width() > 0 ? t.image.pixels.at(0, 0) : -1;
  // FT2 (FUN_00406f.. 맵 읽기): 그 값이 9보다 크고 0xF6보다 작은 보통 색이면 color key는 0xF9 (시스템 팔레트 빨강).
  // 맵 26(st26e)처럼 왼쪽 위가 풀이고 빨강(0xF9) 자리가 뚫려 배경이 보이는 타일셋. FT1에는 이 규칙이 없다
  if (t.key > 9 && t.key < 0xF6 && detect_game(fs) == Game::FT2) t.key = 0xF9;
  return t;
}

void background_screen_pos(const MapData& map, int scroll_x, int scroll_y, int& x, int& y) {
  const int32_t* p = map.params();
  x = p[2] * 32 + 0x140;
  y = p[3] * 16 + 0xF0;
  if (p[0] != 0) x += (-0x140 - scroll_x) / p[0];  // C 나눗셈 (0 쪽으로 버림)
  if (p[1] != 0) y += (-0xF0 - scroll_y) / p[1];
}

MapImage render_map(const GameFS& fs, const MapData& map, uint8_t background_index, bool with_background) {
  MapImage out;
  out.pixels = Surface8(map.pixel_width(), map.pixel_height(), background_index);

  std::vector<LoadedTileset> sets;
  for (const auto& name : map.tilesets()) {
    sets.push_back(load_tileset(fs, name));
    // 원본 FUN_00449f04(bmp, 0x20, 0x70): 화면 팔레트 32..143을 이 BMP에서 설정 (나중 것이 덮음)
    out.palette = sets.back().image.palette;
    out.has_palette = true;
  }

  if (!map.background().empty() && fs.exists("map/" + map.background())) {
    IndexedImage bg = load_bmp(fs.read_required("map/" + map.background()));
    relocate_palette(bg, kRelocDst, kRelocSrc, kRelocCount);
    if (sets.empty()) {  // 타일셋이 없으면 배경이 팔레트 원본
      out.palette = bg.palette;
      out.has_palette = true;
    }
    if (with_background) {
      out.pixels.blit(bg.pixels, Rect{0, 0, bg.pixels.width(), bg.pixels.height()}, map.params()[2] * 32,
                      map.params()[3] * 16);
    }
    out.background = std::move(bg);
    out.has_background = true;
  }

  for (const MapCell* c : map.draw_order()) {
    int bx, by;
    map.screen_pos(*c, bx, by);
    for (int layer = 0; layer < 2; ++layer) {
      for (const MapPiece& p : c->pieces) {
        if (p.layer != layer || p.tileset >= sets.size()) continue;
        const LoadedTileset& t = sets[p.tileset];
        out.pixels.blit(t.image.pixels, Rect{p.x1, p.y1, p.x2 - p.x1, p.y2 - p.y1}, bx + p.ox, by + p.oy,
                        t.key);
      }
    }
  }
  out.tilesets = std::move(sets);
  return out;
}

void draw_cell_layer(Surface8& dst, const MapData& map, const MapImage& img, const MapCell& cell, int layer,
                     int scroll_x, int scroll_y, Rect clip, bool checker) {
  int bx, by;
  map.screen_pos(cell, bx, by);  // 높이 × 8 포함
  for (const MapPiece& p : cell.pieces) {
    if (p.layer != layer || p.tileset >= img.tilesets.size()) continue;
    const LoadedTileset& t = img.tilesets[p.tileset];
    const Rect src{p.x1, p.y1, p.x2 - p.x1, p.y2 - p.y1};
    const int dx = bx + p.ox - scroll_x, dy = by + p.oy - scroll_y;
    if (!checker) {
      dst.blit_clip(t.image.pixels, src, dx, dy, t.key, clip);
      continue;
    }
    // FUN_00402a20 비트 4: 조각을 임시 면에 키 색으로 옮긴 뒤 줄마다 한 칸 걸러 투명(0)으로 비우고 키 색으로 찍는다.
    // 비우는 칸 = (화면 x + 화면 y + 스크롤 x + 스크롤 y)가 홀수
    const Surface8& s = t.image.pixels;
    if (src.w <= 0 || src.h <= 0 || src.x < 0 || src.y < 0 || src.x + src.w > s.width() || src.y + src.h > s.height())
      continue;
    const int x0 = std::max({dx, clip.x, 0}), y0 = std::max({dy, clip.y, 0});
    const int x1 = std::min({dx + src.w, clip.x + clip.w, dst.width()});
    const int y1 = std::min({dy + src.h, clip.y + clip.h, dst.height()});
    for (int y = y0; y < y1; ++y) {
      const uint8_t* sr = s.row(src.y + (y - dy)) + src.x - dx;
      uint8_t* dr = dst.row(y);
      for (int x = x0 + ((x0 + y + scroll_x + scroll_y) & 1); x < x1; x += 2) {
        const uint8_t v = sr[x];
        if (static_cast<int>(v) != t.key) dr[x] = v;
      }
    }
  }
}

void draw_sprites_over_map(Surface8& dst, const MapData& map, const MapImage& img, int scroll_x, int scroll_y,
                           std::vector<SpriteDraw> s, bool checker) {
  const int n = static_cast<int>(s.size());
  if (n == 0) return;
  // FUN_0040d16f: i < j 쌍마다 뒤쪽이 작으면 교환 (깊이, 같으면 종류)
  for (int i = 0; i < n - 1; ++i) {
    for (int j = i + 1; j < n; ++j) {
      if (s[j].depth < s[i].depth || (s[j].depth == s[i].depth && s[j].mode < s[i].mode)) std::swap(s[i], s[j]);
    }
  }
  const int grid = map.grid_size();
  const int diagonals = 2 * grid - 1;
  const int first = s.front().depth;
  const int last = std::max(s.back().depth + 1, diagonals);
  std::vector<Rect> dirty;  // FUN_004117ec (최대 100)
  auto redraw = [&](int c, int layer) {
    if (dirty.empty()) return;
    for (int x = 0; x < grid; ++x) {
      const MapCell* cell = map.cell(x, c - x);
      if (!cell) continue;
      for (const Rect& r : dirty) draw_cell_layer(dst, map, img, *cell, layer, scroll_x, scroll_y, r, checker);
    }
  };
  size_t k = 0;
  for (int c = first; c < last; ++c) {
    redraw(c, 0);
    while (k < s.size() && s[k].depth == c) {
      const Rect r = s[k].draw(dst);
      if (dirty.size() < 100 && r.w > 0 && r.h > 0) dirty.push_back(r);
      ++k;
    }
    redraw(c, 1);
  }
}

}  // namespace ft
