#include "game/scene.h"

#include <algorithm>
#include <cstdio>

namespace ft {

namespace {
constexpr int kStageRecord = 28;
constexpr int kStatusHidden = 10;  // 아직 등장하지 않은 유닛
}  // namespace

std::vector<StageUnit> parse_stage_units(const Bytes& d) {
  std::vector<StageUnit> out;
  for (size_t o = 0; o + kStageRecord <= d.size(); o += kStageRecord) {
    StageUnit u;
    u.id = rd_i16(d, o);
    u.race = rd_i16(d, o + 2);
    u.level = rd_i16(d, o + 4);
    u.dir = rd_i16(d, o + 6);
    u.x = rd_i32(d, o + 8);
    u.y = rd_i32(d, o + 12);
    u.status = rd_i16(d, o + 16);
    u.ai = rd_i16(d, o + 18);
    u.weapon = rd_i16(d, o + 20);
    u.armor = rd_i16(d, o + 22);
    u.drop_item = rd_i16(d, o + 24);
    u.gold = rd_i16(d, o + 26);
    out.push_back(u);
  }
  return out;
}

std::string direction_anim_name(int dir, const std::string& base, uint8_t& flags) {
  flags = (dir == 1 || dir == 2) ? kAnimFlipX : 0;
  return std::string((dir == 0 || dir == 1) ? "F." : "B.") + base;
}

FieldScene::SheetEntry* FieldScene::sheet_for_race(int race) {
  auto it = sheets_.find(race);
  if (it != sheets_.end()) return it->second.get();
  auto e = std::make_unique<SheetEntry>();
  char name[32];
  std::snprintf(name, sizeof(name), "char_%02da.apd", race);
  if (fs_.exists(std::string("sprite/") + name)) {
    // 대형 종족(66, 71, 72)은 맵 팔레트 구간을 쓴다 (FUN_0043d9d0의 콜백 선택)
    const PaletteSlot slot = (race == 0x42 || race == 0x47 || race == 0x48) ? kSlotLarge : kSlotCharacter;
    try {
      e->sheet = SpriteSheet::load(fs_, name, slot);
      std::vector<std::pair<std::string, std::string>> anims;
      for (const auto& an : e->sheet.apd().anims) anims.emplace_back(an.name, an.script);
      e->ok = compile_apd(e->tables, 0, anims);
    } catch (const std::exception&) {
      e->ok = false;
    }
  }
  SheetEntry* p = e.get();
  sheets_.emplace(race, std::move(e));
  return p;
}

void FieldScene::load(const std::string& map_name, int stage_no, bool with_background) {
  map_ = MapData::parse(fs_.read_required("map/" + map_name + ".map"));
  image_ = render_map(fs_, map_, 0, false);
  draw_background_ = with_background && image_.has_background;
  sea_frames_.clear();
  sea_frame_ = 0;
  mine_ = MineCart{};
  storm_ = Storm{};
  clouds_ = CloudSea{};
  palette_ = image_.palette;
  units_.clear();
  if (stage_no < 0) return;
  char path[32];
  std::snprintf(path, sizeof(path), "data/stage%03d.dat", stage_no);
  const auto data = fs_.read(path);
  if (!data) return;
  for (const StageUnit& u : parse_stage_units(*data)) {
    if (u.id == 0 || u.status == kStatusHidden) continue;
    const MapCell* c = map_.cell(u.x, u.y);
    SheetEntry* sh = sheet_for_race(u.race);
    if (!c || !sh || !sh->ok) continue;
    UnitSprite s;
    s.unit = u;
    s.sheet = sh;
    map_.screen_pos(*c, s.base_x, s.base_y);
    uint8_t flags = 0;
    const std::string anim = direction_anim_name(u.dir, "STAND", flags);
    int ai = sh->sheet.apd().find_anim(anim);
    if (ai < 0) ai = 0;
    s.player.start(sh->tables, ai, static_cast<uint8_t>(flags | kAnimPlay | kAnimLoop));
    units_.push_back(std::move(s));
    // 원본처럼 나중에 읽은 시트가 그 구간의 화면 팔레트를 정한다
    const PaletteSlot slot = sh->sheet.slot();
    for (int i = slot.dst; i < slot.dst + slot.count; ++i) palette_[i] = sh->sheet.palette()[i];
  }
}

void FieldScene::load_sea_frames(int map_no) {
  sea_frames_.clear();
  // 원본 "St%2d%c.bmp": 0x21·0x2A·0x30은 99 + i, 0x39는 0x66 + i
  const char first = map_no == 0x39 ? 'f' : 'c';
  sea_scrolls_ = map_no == 0x30 || map_no == 0x39;
  for (int i = 0; i < 6; ++i) {
    char name[32];
    std::snprintf(name, sizeof(name), "map/St%2d%c.bmp", map_no, first + i);
    if (!fs_.exists(name)) break;
    IndexedImage img = load_bmp(fs_.read_required(name));
    relocate_palette(img, 0x20, 10, 0x70);  // FUN_00408500 → FUN_0042fec0(bmp, 0x20, 10, 0x70)
    sea_frames_.push_back(std::move(img.pixels));
  }
  if (sea_frames_.size() != 6) sea_frames_.clear();
}

void FieldScene::load_mine_cart() {
  // FUN_004072f0 case 0x36: 바닥 FUN_0042fd30(1, "St54d.bmp") (색 키 없음), 철교·광차 FUN_00408500("St54c"·"St54b")
  // + 왼쪽 위 픽셀을 색 키로 (FUN_00418690 → FUN_00418ac0). 모두 팔레트 재배치 (0x20, 10, 0x70)
  const auto load = [&](const char* name, int* key) {
    IndexedImage img = load_bmp(fs_.read_required(std::string("map/") + name));
    relocate_palette(img, 0x20, 10, 0x70);
    if (key) *key = img.pixels.width() > 0 ? img.pixels.at(0, 0) : -1;
    return std::move(img.pixels);
  };
  mine_ = MineCart{};
  try {
    mine_.ground = load("St54d.bmp", nullptr);
    mine_.rail = load("St54c.bmp", &mine_.rail_key);
    mine_.cart = load("St54b.bmp", &mine_.cart_key);
    mine_.on = true;
  } catch (const std::exception&) {
    mine_ = MineCart{};
  }
}

void FieldScene::load_storm() {
  // FUN_004072f0 case 0x23·0x24·0x25·0x4E: 구름 띠 FUN_00408500("st35b.bmp") + 색 키 = (0x27F, 0x1AF) 픽셀 (FUN_00418690의 x·y,
  // 왼쪽 위는 구름이라 다른 맵처럼 (0, 0)이 아님), 번개 FUN_0042fd30(1, "St35c.bmp")
  // DIB (색 키 없음). 모두 팔레트 재배치 (0x20, 10, 0x70). 띠 x·번개 칸은 0으로 (DAT_0044ea78부터 12개)
  storm_ = Storm{};
  try {
    IndexedImage c = load_bmp(fs_.read_required("map/st35b.bmp"));
    relocate_palette(c, 0x20, 10, 0x70);
    storm_.cloud_key = c.pixels.width() > 0x27F && c.pixels.height() > 0x1AF ? c.pixels.at(0x27F, 0x1AF) : -1;
    storm_.clouds = std::move(c.pixels);
    IndexedImage b = load_bmp(fs_.read_required("map/St35c.bmp"));
    relocate_palette(b, 0x20, 10, 0x70);
    storm_.bolt_pal = b.palette;
    storm_.bolt = std::move(b.pixels);
    storm_.on = true;
  } catch (const std::exception&) {
    storm_ = Storm{};
  }
}

bool FieldScene::storm_tick(const std::function<int(int)>& rnd) {
  // 원본은 이 경우 DAT_004493cc를 고치지 않아 50ms가 한 번 지나면 게임 틱마다 움직인다
  Storm& s = storm_;
  for (int j = 0; j < 11; ++j) {  // 띠 j는 11 − j px씩 오른쪽으로, 0보다 크면 너비만큼 되돌림
    s.off[j] += 11 - j;
    while (s.off[j] > 0) s.off[j] -= 0x280 - 0x20 * j;
  }
  if (s.bolt_n > 0) --s.bolt_n;
  if (rnd(s.bolt_n + 1) == 0) {  // 번개가 끝났으면 늘, 치는 중이면 1/(n+1)로 새 번개
    s.bolt_x = rnd(0x280);
    s.bolt_n = 10;
    return true;
  }
  return false;
}

void FieldScene::load_cloud_sea() {
  // FUN_004072f0 case 0x45: FUN_00408500("St69c~h") (팔레트 재배치 0x20, 10, 0x70) + (0, 0) 픽셀 색 키, 띠 x는 0으로
  clouds_ = CloudSea{};
  try {
    for (int i = 0; i < 6; ++i) {
      char name[32];
      std::snprintf(name, sizeof(name), "map/St69%c.bmp", 'c' + i);
      IndexedImage img = load_bmp(fs_.read_required(name));
      relocate_palette(img, 0x20, 10, 0x70);
      clouds_.key[i] = img.pixels.width() > 0 ? img.pixels.at(0, 0) : -1;
      clouds_.img[i] = std::move(img.pixels);
    }
    clouds_.on = true;
  } catch (const std::exception&) {
    clouds_ = CloudSea{};
  }
}

void FieldScene::cloud_sea_tick() {
  // 줄 i는 3 − i px씩 오른쪽으로, −0x1E0보다 크면 0x3C0(두 장)씩 되돌림
  for (int i = 0; i < 3; ++i) {
    clouds_.off[i] += 3 - i;
    while (clouds_.off[i] > -0x1E0) clouds_.off[i] -= 0x3C0;
  }
}

void FieldScene::mine_cart_tick() {
  MineCart& m = mine_;
  const int gx = m.gx, gy = m.gy, rx = m.rx, ry = m.ry;
  m.gy += 1;  // 바닥: 왼쪽 아래로 흐름, 다 가면 같은 무늬 자리로
  m.gx -= 2;
  if (m.gx < -0x280) {
    m.gx = gx + 0x3FE;
    m.gy = gy - 0x1FF;
  }
  m.rx += 0x18;  // 철교: 오른쪽 위로, 0을 넘으면 되돌림
  m.ry -= 0xC;
  if (m.rx > 0) {
    m.rx = rx - 0xA8;
    m.ry = ry + 0x54;
  }
  m.frame = (m.frame + 1) & 3;
}

void FieldScene::update(uint32_t now_ms) {
  for (auto& u : units_) u.player.update(u.sheet->tables, now_ms);
}

void FieldScene::draw(Surface8& screen, int scroll_x, int scroll_y) const {
  // FT2 FUN_00407140: 백버퍼를 0으로 지우고, 배경 BMP, 그 위에 맵 타일(color key 0)
  screen.fill(0);
  if (draw_background_) {
    int bx, by;
    background_screen_pos(map_, scroll_x, scroll_y, bx, by);
    const Surface8& bg = image_.background.pixels;
    const int s = bg.width() > 0 ? bg_shift_ % bg.width() : 0;
    screen.blit(bg, Rect{s, 0, bg.width() - s, bg.height()}, bx, by);
    if (s > 0) screen.blit(bg, Rect{0, 0, s, bg.height()}, bx + bg.width() - s, by);
  }
  if (storm_.on) {  // FUN_004072f0 case 0x23·0x24·0x25·0x4E: 백버퍼를 지우고(배경 BMP도 지워짐) 번개, 구름 띠
    screen.fill(0);
    const Storm& s = storm_;
    if (s.bolt_n > 0 && s.bolts_shown) {
      const int k = s.bolt_n % 10;
      const Rect r{(k % 5) * 0x40, (k / 5) * 0xC0, 0x40, 0xC0};
      for (int y = 0xA0; y < 0x1E0; y += 0xC0) screen.blit(s.bolt, r, s.bolt_x, y);
    }
    // 아래 줄(y 0xA0, 너비 0x140)부터 위로: 띠 j = 10 − t, 그림 줄 (min(j,5) + 2j) × 0x10, 높이 j < 5면 0x30, 아니면 0x20
    int y = 0xA0;
    for (int j = 10; j >= 0; --j, y -= 0x10) {
      const int w = 0x280 - 0x20 * j;
      const Rect r{0, (std::min(j, 5) + 2 * j) * 0x10, w, j < 5 ? 0x30 : 0x20};
      for (int x = s.off[j]; x < 0x280; x += w) screen.blit(s.clouds, r, x, y, s.cloud_key);
    }
  }
  if (clouds_.on) {  // FUN_004072f0 case 0x45: 배경 위에 위 줄(y 0x110, 그림 4·5)부터 0x40씩 아래로, x는 배경 자리를 따름
    int bx = 0, by = 0;
    if (image_.has_background) background_screen_pos(map_, scroll_x, scroll_y, bx, by);
    for (int i = 2; i >= 0; --i) {
      const int y = 0x190 - 0x40 * i;
      int n = 0;
      for (int x = clouds_.off[i] + bx; x < 0x280; x += 0x1E0, ++n) {
        if (x + 0x1E0 < 0) continue;
        const int k = 2 * i + (n & 1);
        screen.blit(clouds_.img[k], Rect{0, 0, 0x1E0, 0x70}, x, y, clouds_.key[k]);
      }
    }
  }
  if (mine_.on) {  // FUN_004072f0 case 0x36 그리기 (맵 타일 아래)
    const MineCart& m = mine_;
    const Rect all{0, 0, m.ground.width(), m.ground.height()};
    screen.blit(m.ground, all, -m.gx, -m.gy);  // 원본: 바닥 그림의 (gx, gy)부터 화면 크기 (잘린 만큼 화면도 옮김)
    if (m.gx < 0) screen.blit(m.ground, all, -(m.gx + 0x400), -(m.gy - 0x200));
    for (int x = m.rx, y = m.ry; x < 0x280; x += 0xC0, y -= 0x60)
      screen.blit(m.rail, Rect{0, 0, m.rail.width(), m.rail.height()}, x, y, m.rail_key);
    screen.blit(m.cart, Rect{(m.frame & 1) * 0xB0, (m.frame / 2) * 0x70, 0xB0, 0x70}, 0xE0, 0xB8, m.cart_key);
  }
  if (!sea_frames_.empty()) {  // FUN_004072f0 case 0x21/0x2A/0x30/0x39: 지금 프레임을 화면에 타일로 (색 키 없는 표면)
    const Surface8& f = sea_frames_[static_cast<size_t>(sea_frame_) % sea_frames_.size()];
    int x0 = 0, y0 = 0;
    if (sea_scrolls_) {
      // case 0x30·0x39: FUN_00407140이 넘긴 배경 자리(배경이 없으면 0)에서 (x % 0x154 − 0x154, y % 0xAA − 0xAA)부터
      int bx = 0, by = 0;
      if (image_.has_background) background_screen_pos(map_, scroll_x, scroll_y, bx, by);
      x0 = bx % 0x154 - 0x154;
      y0 = by % 0xAA - 0xAA;
    }
    for (int x = x0; x < 0x280; x += 0x154)
      for (int y = y0; y < 0x1E0; y += 0xAA) screen.blit(f, Rect{0, 0, f.width(), f.height()}, x, y);
  }
  screen.blit(image_.pixels, Rect{scroll_x, scroll_y, screen.width(), screen.height()}, 0, 0, 0);
  // 원본 FUN_0040eb88: 깊이(칸 x+y) 순, 앞줄 맵 조각이 유닛을 가린다
  std::vector<SpriteDraw> sprites;
  for (const auto& u : units_) {
    SpriteDraw d;
    d.depth = u.unit.x + u.unit.y;
    d.mode = u.unit.ai == 7 ? 3 : 4;
    const UnitSprite* p = &u;
    d.draw = [p, scroll_x, scroll_y](Surface8& dst) {
      return p->sheet->sheet.draw_pose(dst, p->player.pose(), p->player.draw_flip(),
                                       p->base_x + p->player.disp_x() - scroll_x, p->base_y + p->player.disp_y() - scroll_y);
    };
    sprites.push_back(std::move(d));
  }
  draw_sprites_over_map(screen, map_, image_, scroll_x, scroll_y, std::move(sprites));
}

}  // namespace ft
