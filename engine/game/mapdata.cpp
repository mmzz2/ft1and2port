#include "game/mapdata.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace ft {

namespace {
constexpr size_t kTilesetTable = 0x40;
constexpr size_t kNameSize = 16;
constexpr size_t kCellHeader = 6;
constexpr size_t kPiece = 14;
constexpr int kCellW = 32, kCellH = 16, kHeightPx = 8;
}  // namespace

bool MapData::valid_cell(int x, int y, int w, int h) {
  const int n = w + h - 1;
  if (x < 0 || y < 0 || x >= n || y >= n) return false;
  return !(x + y < w - 1 || x + y > w - 3 + 2 * h || std::abs(x - y) > w - 1);
}

int MapData::cell_index(int x, int y, int w, int h) {
  if (!valid_cell(x, y, w, h)) return -1;
  const int m = std::min(w, h) * 2 - 1;
  int idx = 0;
  for (int k = 0; k < x; ++k) idx += std::min(std::min(k, w + h - k - 2) * 2 + 1, m);
  idx += (x < w) ? (y + x - (w - 1)) : ((w - 1) - x + y);
  return idx;
}

MapData MapData::parse(const Bytes& d) {
  need(d, 0, kTilesetTable, "MAP 헤더");
  if (std::memcmp(d.data(), "FM2\0", 4) != 0) throw FormatError("FM2 매직이 아님");
  MapData m;
  m.w_ = static_cast<int>(rd_u32(d, 4));
  m.h_ = static_cast<int>(rd_u32(d, 8));
  const uint32_t nt = rd_u32(d, 12);
  if (m.w_ <= 0 || m.h_ <= 0 || m.w_ > 200 || m.h_ > 200 || nt > 16) throw FormatError("MAP 크기 오류");
  m.background_ = rd_cstr(d, 0x10, kNameSize);
  for (int i = 0; i < 4; ++i) m.params_[i] = rd_i32(d, 0x20 + 4 * i);
  for (int i = 0; i < 4; ++i) m.view_[i] = rd_i32(d, 0x30 + 4 * i);
  for (uint32_t i = 0; i < nt; ++i) m.tilesets_.push_back(rd_cstr(d, kTilesetTable + kNameSize * i, kNameSize));

  const int n = m.grid_size();
  const size_t count = static_cast<size_t>(m.w_) * m.h_ + static_cast<size_t>(m.w_ - 1) * (m.h_ - 1);
  std::vector<std::pair<int, int>> pos(count, {-1, -1});
  m.index_.assign(static_cast<size_t>(n) * n, -1);
  for (int x = 0; x < n; ++x)
    for (int y = 0; y < n; ++y) {
      const int i = cell_index(x, y, m.w_, m.h_);
      if (i < 0) continue;
      if (static_cast<size_t>(i) >= count) throw FormatError("셀 인덱스 범위 오류");
      pos[i] = {x, y};
      m.index_[static_cast<size_t>(y) * n + x] = i;
    }

  const size_t tbl = kTilesetTable + kNameSize * nt;
  need(d, tbl, 4 * count, "셀 오프셋 표");
  if (rd_u32(d, tbl) != tbl + 4 * count) throw FormatError("셀 오프셋 표 크기 불일치");
  m.cells_.resize(count);
  for (size_t i = 0; i < count; ++i) {
    const size_t start = rd_u32(d, tbl + 4 * i);
    const size_t end = (i + 1 < count) ? rd_u32(d, tbl + 4 * (i + 1)) : d.size();
    need(d, start, kCellHeader, "셀 헤더");
    MapCell& c = m.cells_[i];
    c.x = pos[i].first;
    c.y = pos[i].second;
    c.height = rd_i16(d, start);
    c.flag_a = d[start + 2];
    c.flag_b = d[start + 3];
    c.terrain = d[start + 4];
    const uint8_t k = d[start + 5];
    if (end < start || end - start != kCellHeader + kPiece * k) throw FormatError("셀 블록 길이 불일치");
    for (uint8_t j = 0; j < k; ++j) {
      const size_t p = start + kCellHeader + kPiece * j;
      MapPiece pc;
      pc.tileset = d[p];
      pc.layer = d[p + 1];
      pc.x1 = rd_i16(d, p + 2);
      pc.y1 = rd_i16(d, p + 4);
      pc.x2 = rd_i16(d, p + 6);
      pc.y2 = rd_i16(d, p + 8);
      pc.ox = rd_i16(d, p + 10);
      pc.oy = rd_i16(d, p + 12);
      c.pieces.push_back(pc);
    }
  }
  return m;
}

const MapCell* MapData::cell(int x, int y) const {
  const int n = grid_size();
  if (x < 0 || y < 0 || x >= n || y >= n) return nullptr;
  const int i = index_[static_cast<size_t>(y) * n + x];
  return i < 0 ? nullptr : &cells_[i];
}

int MapData::origin_x() const { return -(view_[0] - view_[1]) * kCellW; }
int MapData::origin_y() const { return -(view_[1] + view_[0]) * kCellH; }

int MapData::pixel_width() const {
  const int w = (view_[2] - view_[3]) * kCellW - (view_[0] - view_[1]) * kCellW;
  return std::max(w, 640);
}
int MapData::pixel_height() const {
  const int h = (view_[2] + view_[3]) * kCellH - (view_[1] + view_[0]) * kCellH;
  return std::max(h, 480);
}

void MapData::screen_pos(const MapCell& c, int& sx, int& sy) const {
  sx = (c.x - c.y) * kCellW + origin_x();
  sy = (c.x + c.y) * kCellH + origin_y() - c.height * kHeightPx;
}

std::vector<const MapCell*> MapData::draw_order() const {
  std::vector<const MapCell*> out;
  const int n = grid_size();
  for (int dsum = 0; dsum < 2 * n - 1; ++dsum)
    for (int x = 0; x < n; ++x) {
      const MapCell* c = cell(x, dsum - x);
      if (c) out.push_back(c);
    }
  return out;
}

}  // namespace ft
