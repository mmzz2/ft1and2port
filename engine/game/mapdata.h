// MAP (FM2) 데이터. 형식: docs/formats/MAP.md
// 원본 함수: 셀 인덱스 FUN_004110c1, 셀→화면 FUN_00411569, 맵 크기 FUN_00415869 (FT1)
#pragma once

#include <string>
#include <vector>

#include "core/bytes.h"

namespace ft {

struct MapPiece {
  uint8_t tileset = 0;
  uint8_t layer = 0;  // 0: 먼저, 1: 같은 셀의 0번 조각 뒤
  int16_t x1 = 0, y1 = 0, x2 = 0, y2 = 0;
  int16_t ox = 0, oy = 0;
};

struct MapCell {
  int x = 0, y = 0;  // 논리 좌표
  int16_t height = 0;
  uint8_t flag_a = 0, flag_b = 0;
  uint8_t terrain = 0;
  std::vector<MapPiece> pieces;
};

class MapData {
 public:
  static MapData parse(const Bytes& data);

  int width() const { return w_; }
  int height() const { return h_; }
  int grid_size() const { return w_ + h_ - 1; }
  const std::vector<std::string>& tilesets() const { return tilesets_; }
  const std::string& background() const { return background_; }
  const int32_t* params() const { return params_; }
  const int32_t* view_rect() const { return view_; }  // left, top, right, bottom

  const std::vector<MapCell>& cells() const { return cells_; }  // 파일 저장 순서
  const MapCell* cell(int x, int y) const;                       // 없으면 nullptr

  // 논리 (0,0)의 맵 이미지 좌표
  int origin_x() const;
  int origin_y() const;
  // 맵 이미지 크기 (최소 640x480)
  int pixel_width() const;
  int pixel_height() const;
  // 셀 기준점의 맵 이미지 좌표 (높이 반영)
  void screen_pos(const MapCell& c, int& sx, int& sy) const;
  // FUN_004103e3의 그리기 순서 (대각선 x+y, 그 안에서 x 오름차순)
  std::vector<const MapCell*> draw_order() const;

  static bool valid_cell(int x, int y, int w, int h);
  static int cell_index(int x, int y, int w, int h);  // 없으면 -1

 private:
  int w_ = 0, h_ = 0;
  std::vector<std::string> tilesets_;
  std::string background_;
  int32_t params_[4] = {};
  int32_t view_[4] = {};
  std::vector<MapCell> cells_;
  std::vector<int> index_;  // grid_size^2, cells_ 인덱스 또는 -1
};

}  // namespace ft
