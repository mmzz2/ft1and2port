// FT1 비주얼 장면 (이벤트 op 34, 게임 모드 8). 원본 FUN_0043820a / FUN_00438303 ~ FUN_0043b871.
//
// 오프닝·엔딩·스태프 롤과 이벤트 중의 그림 연출(지도 위 비행, 회상 등)을 그린다.
// 원본 구조를 그대로 옮겼다 (docs/re/VISUAL.md):
//   이미지 칸 256개 (data\GRPLIST.DAT가 장면·부분 장면마다 bmp\이름.bmp를 칸에 읽음, 팔레트 재배치)
//   640×480 레이어 4장 (화면 위치, color key, 직선 이동), 그리는 순서 목록
//   셀 애니메이션 8개 (같은 사각형의 이미지 차례), 새떼 스프라이트 (sprite\v_16_ff.apd, 레이어 2)
//   크레딧 글 (data\*.TXT를 640×480 쪽들로 그려 아래에서 위로 흘림)
//   목표 팔레트·페이드는 이벤트 장면의 PaletteFader를 같이 쓴다
#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "core/bmp.h"
#include "core/surface.h"
#include "game/anim.h"
#include "game/apd.h"

namespace ft {

class GameFS;
class FontLibrary;
class BitmapFont;
class PaletteFader;
class SoundSystem;
class Rng;

class VisualPlayer {
 public:
  VisualPlayer(const GameFS& fs, FontLibrary& fonts, PaletteFader& fader, SoundSystem* sound, Rng& rng)
      : fs_(fs), fonts_(fonts), fader_(fader), sound_(sound), rng_(rng) {}

  // op 34 i (FUN_0043b871 + 모드 8 시작 FUN_00438303). i가 0~11이 아니면 false
  bool begin(int index, uint32_t now);
  // 모드 8 한 번 (FUN_0043820a). 끝나 정리했으면 false
  bool update(uint32_t now);
  bool active() const { return state_ != 0; }
  // 마지막으로 합성한 화면 (원본 백버퍼). 장면이 끝난 뒤에도 그대로 남는다
  const Surface8& screen() const { return back_; }
  // 검증용: 장면 번호·부분 장면·단계
  int type() const { return type_; }
  int sub() const { return sub_; }
  int step() const { return st_; }

 private:
  struct Image {
    bool ok = false;
    IndexedImage img;
  };
  struct Layer {  // 0x38바이트
    Surface8 s{640, 480, 0};
    int img = 0, sx = 0, sy = 0, dx = 0, dy = 0, cx = 0, cy = 0;  // +0 ~ +0xC 이동
    uint16_t flags = 0;                                          // +0xE (2 = 이동 중)
    uint32_t t0 = 0;                                             // +0x10
    int dur = 0;                                                 // +0x14
    int off_x = 0, off_y = 0;                                    // +0x2C
    int key = -1;                                                // +0x30
    bool visible = true;                                         // +0x34
  };
  struct CellFrame {
    int img, sx, sy, w, h, dur;
  };
  struct CellAnim {  // 0x20바이트
    std::vector<CellFrame> frames;
    uint32_t t = 0;                // +4
    int layer = 0, x = 0, y = 0;   // +0x10, +0x18, +0x1A
    int cur = 0, loops = 0;        // +0x12, +0x16
    uint16_t flags = 0;            // +0x1C (1 = 있음, 2 = 횟수 있음, 4 = 재생)
  };
  struct Flock {  // 스프라이트 인스턴스 (FUN_004042c4) + 변수 3개
    bool used = false;
    int x = 0, y = 0;
    AnimPlayer player;
    int16_t var[3] = {0, 0, 0};
  };
  struct TextLine {
    std::string text;
    uint16_t flags = 0;  // 1 = /M, 2 = /G, 4 = /I
  };

  // --- 엔진 (FUN_00402e46 ~ FUN_00407210) ---
  void free_image(int slot);
  bool load_image(int slot, const std::string& name);
  void blit(int layer, int dx, int dy, int img, int sx, int sy, int w, int h);  // FUN_004033fb
  void clear(int layer);                                                       // FUN_0040388d
  void order(std::initializer_list<int> l);                                    // FUN_004035d5
  void set_key(int layer, int key) { layers_[layer].key = key; }               // FUN_004034ec
  void set_offset(int layer, int x, int y) {                                   // FUN_0040365f
    layers_[layer].off_x = x;
    layers_[layer].off_y = y;
  }
  void move(int layer, int img, int sx, int sy, int dx, int dy, int dur, uint16_t flags);  // FUN_0040396f
  void move_start(int layer, bool on);                                                    // FUN_00403aca
  bool moving(int layer) const { return (layers_[layer].flags & 2) != 0; }                // FUN_004038f8
  void reset_moves();                                                                     // FUN_00403a7e
  void clip(int l, int t, int r, int b);                                                  // FUN_00406b48
  bool cell(int a, int layer, int x, int y, int sx, int sy, int w, int h, int dur, int loops,
            std::initializer_list<int> imgs);  // FUN_00403dc2
  void cell_play(int a, bool on);              // FUN_00403ba0
  bool cell_playing(int a) const;              // FUN_00403cb6
  bool cell_midway(int a) const;               // FUN_00403c45
  void cell_free(int a) { cells_[a] = CellAnim{}; }
  void cell_free_all();  // FUN_00403d2c
  // 팔레트
  void pal_all(int r, int g, int b);                           // FUN_00403083
  void pal_range(int start, int count, int r, int g, int b);   // FUN_004030df
  void pal_from_image(int img, int start, int count);          // FUN_004031e0
  void pal_from_image(int img) { pal_from_image(img, 10, 0xEC); }  // FUN_00403224
  void fade(int start, int count, int speed, int mode);        // FUN_00403267
  void fade_all(int speed, int mode) { fade(10, 0xEC, speed, mode); }  // FUN_00403328
  bool fading() const;                                         // FUN_004033e6
  // 글
  void text_color(int r, int g, int b);                                   // FUN_0040492a
  void text_style(int size, int wrap, int spacing, int style);           // FUN_00404963
  void text_origin(int x, int y) { text_x_ = x, text_y_ = y; }           // FUN_0040490f
  void draw_text(Surface8& dst, int x, int y, const std::string& text, bool force1, bool italic_flip);  // FUN_0040498e
  const BitmapFont* font_for(int style, int size, bool italic);
  void credits_load(const std::string& file);  // FUN_004054c9
  void credits_start(int layer, int ms);        // FUN_00405c63
  void credits_end();                           // FUN_00405d05
  bool before_mark() const {                    // FUN_00405dc7
    return mark_idx_ < marks_.size() && scroll_pos_ < marks_[mark_idx_];
  }
  // 스프라이트
  bool flock_sheet(int dst);  // FUN_0040410f(0, "v_16_ff", dst, 0x10) + FUN_004047c2
  void flock_spawn(const int rect[4], int kinds, int count);  // FUN_00438da7
  int flock_anim(int i);                                       // FUN_00438eaf + FUN_00404713
  void flock_move(const int rect[4], bool respawn);           // FUN_00438fb6
  void flock_free();                                           // FUN_00438f5c
  // 시간
  void scene_timer() { scene_t0_ = now_; }  // FUN_00406a22(0)
  bool scene_within(int ms) const {          // FUN_00406a7c
    const int e = scene_t0_ == 0 ? 0 : static_cast<int>(now_ - scene_t0_);
    return e <= ms;
  }
  bool type_within(int n) const;  // FUN_004388bc
  void sub_load(int sub);         // FUN_00438a27
  bool sub_before(int ms) const { return sub_ms_ < ms; }  // FUN_00438d7c
  void sub_done(int sub);         // FUN_004388e8
  void bgm(int n);                // FUN_00406aa6
  bool bgm_playing() const;       // FUN_00406b33
  // 한 번 그리기 (FUN_00405f37)
  void tick();
  bool tick_move(int layer);
  void redraw_move(int layer);
  bool tick_cell(int a);
  void tick_credits();
  void tick_flock();
  void compose();  // FUN_00405e24

  // --- 장면 (FUN_00438569) ---
  bool run();
  bool type0();
  bool type1();
  bool type1_0();
  bool type1_1();
  bool type2();
  bool type2_1();
  bool type2_2();
  bool type3();
  bool type3_0();
  bool type3_1();
  bool type3_2();
  bool type4();
  bool type5();
  bool type5_0();
  bool type5_1();
  bool type5_2();
  bool type6();
  bool type7();
  void reset_layers();  // FUN_00438452
  void cleanup();       // FUN_00438522

  const GameFS& fs_;
  FontLibrary& fonts_;
  PaletteFader& fader_;
  SoundSystem* sound_;
  Rng& rng_;

  uint32_t now_ = 0;
  int state_ = 0;  // 0 = 없음, 1 = 진행, 2 = 정리 대기 (DAT_0045515c)
  int type_ = 0, sub_ = 0, st_ = 0;  // DAT_00455158, DAT_00455160, DAT_00455164
  struct GrpRec {
    int type, sub, slot;
    std::string name;
    int flag, dst, src, count;
  };
  std::vector<GrpRec> grp_;
  std::array<Image, 256> images_;
  std::array<Layer, 4> layers_;
  std::vector<int> order_{0, 1, 2, 3};
  Rect clip_{0, 0, 640, 480};
  std::array<CellAnim, 8> cells_;
  Surface8 back_{640, 480, 0};

  // 글 상태 (DAT_004520c4, DAT_0045e810, DAT_004520d0, DAT_004520c8, DAT_0045e77c, DAT_0045e780)
  int text_size_ = 0x10, wrap_ = 0x32, spacing_ = 0, style_ = 1, text_x_ = 0, text_y_ = 0;
  static constexpr int kFill = 0xF4, kOutline = 0xF5, kBack = 0xF9;
  std::vector<TextLine> lines_;
  std::vector<Surface8> pages_;
  int page_h_ = 0, scroll_len_ = 0, scroll_pos_ = 0, scroll_layer_ = 0, scroll_ms_ = 0;
  uint32_t scroll_t0_ = 0;
  bool scrolling_ = false;
  std::vector<int> marks_;
  size_t mark_idx_ = 0;
  Surface8 scratch_{640, 480, 0}, tmp_;

  // 스프라이트
  std::unique_ptr<SpriteSheet> sheet_;
  AnimTables tables_;
  std::array<Flock, 200> flock_{};
  int flock_count_ = 30, flock_kinds_ = 5;  // DAT_00455184, DAT_00455180
  float flock_speed_ = 1.0f;                // DAT_0045517c

  // 시간
  uint32_t scene_t0_ = 0;            // DAT_004520dc
  uint32_t sub_t0_ = 0;              // DAT_00455178
  int sub_ms_ = 0;                   // DAT_00455174
  // 장면 깃발
  bool fade0_ = false;               // DAT_0045518c
  bool flock1_ = false;              // DAT_004551a0
  bool end1_ = false;                // DAT_004551a4
  bool end4_ = false;                // DAT_004551a8
  bool flock5_ = false;              // DAT_004551c0
  bool respawn5_ = true;             // DAT_004551c4
  uint32_t t7_ = 0;                  // DAT_004551c8
  int bgm_track_ = -1;
};

}  // namespace ft
