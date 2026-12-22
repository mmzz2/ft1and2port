// 필드 장면: 맵 이미지 + 유닛 스프라이트 (현재 단계의 표시용).
//
// 원본 대응:
//  - 유닛 스프라이트: FUN_0043d9d0 (sprite\char_%02d%c.apd, 필드용 'a'),
//    방향 → 애니메이션 이름·반전 FUN_0043f12f (s·e = "F.", w·n = "B.", e·w 좌우 반전)
//  - 스프라이트 위치: 셀 화면 좌표 FUN_00411569 + 애니메이션 오프셋, 포즈 y 보정
//  - 그리기 순서: FUN_0040d7cd (레이어, 그다음 y 오름차순)
#pragma once

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "core/gamefs.h"
#include "core/surface.h"
#include "game/anim.h"
#include "game/apd.h"
#include "game/mapdata.h"
#include "game/maprender.h"

namespace ft {

struct StageUnit {
  int16_t id = 0, race = 0, level = 0, dir = 0;
  int32_t x = 0, y = 0;
  int16_t status = 0, ai = 0, weapon = 0, armor = 0, drop_item = 0, gold = 0;
};

std::vector<StageUnit> parse_stage_units(const Bytes& data);

// 방향(0=s,1=e,2=w,3=n) → "F."/"B." 접두어와 좌우 반전 플래그 (FUN_0043f12f)
std::string direction_anim_name(int dir, const std::string& base, uint8_t& flags);

class FieldScene {
 public:
  explicit FieldScene(const GameFS& fs) : fs_(fs) {}

  // 맵과 유닛 배치를 읽는다. stage_no < 0이면 유닛 없음.
  void load(const std::string& map_name, int stage_no, bool with_background);
  void update(uint32_t now_ms);
  // 화면(640x480)에 (scroll_x, scroll_y)부터 그린다.
  void draw(Surface8& screen, int scroll_x, int scroll_y) const;

  const MapImage& map_image() const { return image_; }
  bool draws_background() const { return draw_background_; }
  // FT2 맵 0x17·0x1A·0x34 (FUN_004072f0): 배경 BMP의 줄마다 100ms에 1px씩 왼쪽으로 돌린다 (흐르는 구름·물). 지금 몇 px 돌았는지
  void set_background_shift(int px) { bg_shift_ = px; }
  int background_shift() const { return bg_shift_; }
  // FT2 맵 0x21·0x2A (FUN_004072f0): 바다 그림 St%2dc~h.bmp 6장을 읽어 두고, 맵 아래 화면 전체에 0x154×0xAA 간격으로 깐다.
  // 맵 0x30·0x39 (14일째 해상 결전): 0x30은 c~h, 0x39는 f~k이고, 배경 BMP 자리(스크롤을 따름)에 맞춰 깐다
  void load_sea_frames(int map_no);
  void set_sea_frame(int i) { sea_frame_ = i; }
  size_t sea_frame_count() const { return sea_frames_.size(); }
  // FT2 맵 0x36 (FUN_004072f0, 광차 전투): 맵 아래에 흐르는 바닥 St54d, 철교 St54c, 광차 St54b(4프레임)를 그린다
  void load_mine_cart();
  bool mine_cart() const { return mine_.on; }
  void mine_cart_tick();  // 50ms마다 한 번
  // FT2 맵 0x23·0x24·0x25·0x4E (FUN_004072f0, 16일째 앨비스 등): 배경 BMP 대신 검은 바탕에 번개 St35c(64×192 10프레임)와
  // 흐르는 구름 띠 st35b(11줄)를 그린다
  void load_storm();
  bool storm() const { return storm_.on; }
  // 번개를 그릴지 (엔진 선택: 전투 조작 중에만. 원본은 늘 그린다)
  void set_storm_bolts(bool on) { storm_.bolts_shown = on; }
  // 원본 틱 한 번 (게임 틱마다). rnd(n) = FUN_0042f410. 새 번개가 치면 true (번쩍임 팔레트는 storm_palette)
  bool storm_tick(const std::function<int(int)>& rnd);
  const Palette& storm_palette() const { return storm_.bolt_pal; }
  // FT2 맵 0x45 (FUN_004072f0, 17일째 손 바이스 전투): St69c~h 6장(0x1E0×0x70, 왼쪽 위 색 키)을 띠 3줄로 두 장씩 번갈아 이어
  // 배경 위·맵 아래에 그리고, 틱마다 아래 줄부터 3·2·1px씩 오른쪽으로 흘린다
  void load_cloud_sea();
  bool cloud_sea() const { return clouds_.on; }
  void cloud_sea_tick();
  const MapData& map() const { return map_; }
  const Palette& palette() const { return palette_; }
  size_t unit_count() const { return units_.size(); }
  // 유닛 ID로 찾기 (원본 FUN_0043f1b3 mode 2). 없으면 nullptr
  const StageUnit* find_unit(int id) const {
    for (const auto& u : units_) {
      if (u.unit.id == id) return &u.unit;
    }
    return nullptr;
  }

 private:
  struct SheetEntry {
    SpriteSheet sheet;
    AnimTables tables;
    bool ok = false;
  };
  struct UnitSprite {
    StageUnit unit;
    SheetEntry* sheet = nullptr;
    AnimPlayer player;
    int base_x = 0, base_y = 0;  // 맵 이미지 좌표
  };

  SheetEntry* sheet_for_race(int race);

  const GameFS& fs_;
  MapData map_;
  MapImage image_;
  bool draw_background_ = false;
  int bg_shift_ = 0;
  std::vector<Surface8> sea_frames_;
  int sea_frame_ = 0;
  bool sea_scrolls_ = false;  // 맵 0x30·0x39: 배경 자리를 따라 깐다
  struct MineCart {
    bool on = false;
    Surface8 ground, rail, cart;
    int rail_key = -1, cart_key = -1;
    int gx = 0x180, gy = 0x140;  // DAT_0044e678·67c: 바닥 그림에서 화면 왼쪽 위 자리
    int rx = 0, ry = 0x120;      // DAT_0044e688·68c: 첫 철교 위치
    int frame = 0;               // DAT_0044ea78: 광차 프레임 0~3
  } mine_;
  struct Storm {
    bool on = false;
    Surface8 clouds, bolt;
    int cloud_key = -1;
    Palette bolt_pal{};
    int off[11] = {};  // DAT_0044ea78~0044eaa0: 구름 띠 j(너비 0x280 − 0x20j)의 x
    int bolt_n = 0;    // DAT_0044eaa4: 번개 남은 틱 (10 → 1, 그림 칸 n % 10)
    int bolt_x = 0;    // DAT_0044e678
    bool bolts_shown = false;
  } storm_;
  struct CloudSea {
    bool on = false;
    Surface8 img[6];
    int key[6] = {-1, -1, -1, -1, -1, -1};
    int off[3] = {};  // DAT_0044ea78~80: 줄 i(y 0x190 − 0x40i, 그림 2i·2i+1)의 x
  } clouds_;
  Palette palette_{};
  std::map<int, std::unique_ptr<SheetEntry>> sheets_;
  std::vector<UnitSprite> units_;
};

}  // namespace ft
