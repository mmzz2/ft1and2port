// FT2 비주얼 장면 (이벤트 op 34, 게임 모드 8). 원본 backup/Ft.exe 0x420480 ~ 0x42C000.
//
// FT1(visual.h)과 같은 계열의 연출 라이브러리를 고친 판이라 따로 옮겼다 (docs/re/FT2_VISUAL.md):
//   이미지 칸 256개 (data\vsllst.dat가 장면·부분마다 bmp\이름.bmp를 칸에 읽음, 팔레트 재배치)
//   레이어 10장 (이미지 칸의 원본 사각형을 화면 위치에, 이동·둘러 감기, 디더 투명, 채움 색), 그리는 순서 목록
//   스프라이트 묶음 8개 (레이어 하나에 이미지 칸을 차례로), APD 스프라이트 (레이어 9), 별 효과 레이어
//   목표 팔레트·페이드는 이벤트 장면의 PaletteFader를 같이 쓴다
#pragma once

#include <array>
#include <functional>
#include <cstdint>
#include <initializer_list>
#include <memory>
#include <string>
#include <vector>

#include "core/bmp.h"
#include "core/surface.h"
#include "game/anim.h"
#include "game/apd.h"
#include "game/text.h"

namespace ft {

class GameFS;
class FontLibrary;
class PaletteFader;
class SoundSystem;
class Rng;

class VisualPlayer2 {
 public:
  VisualPlayer2(const GameFS& fs, FontLibrary& fonts, PaletteFader& fader, SoundSystem* sound, Rng& rng)
      : fs_(fs), fonts_(fonts), fader_(fader), sound_(sound), rng_(rng) {}

  // op 34 i (FUN_00427060): i 0~0x2F → (장면, 부분). 모드 8 시작
  bool begin(int index, uint32_t now);
  // 모드 8 한 번 (FUN_00420480). 끝나 정리했으면 false
  bool update(uint32_t now);
  bool active() const { return state_ != 0; }
  void skip();  // FUN_004270b0: 키·클릭이면 장면 0(오프닝)만 끝
  const Surface8& screen() const { return back_; }
  int scene() const { return scene_; }
  int part() const { return part_; }
  int step() const { return step_; }

 private:
  struct Image {
    bool ok = false;
    IndexedImage img;
  };
  struct Layer {  // 200바이트 (DAT_0044b164)
    int img = -1;                       // +0 이동 이미지 칸 (−1 = 오프셋 이동)
    int sx = 0, sy = 0, dx = 0, dy = 0;  // +2 ~ +8 시작·변화량
    int cx = 0, cy = 0;                 // +0xA·+0xC 현재
    int step_x = 0, step_y = 0;         // +0xE·+0x10
    uint16_t mflags = 0;                // +0x12 (2 이동, 4 반복, 8 둘러 감기, 0x10 묶음, 0x20·0x40 축, 0x80 첫 그림, 0x100·0x200 왕복)
    int step_ms = 0;                    // +0x14 / +0x18 간격
    uint32_t t_step = 0, t0 = 0;        // +0x1C, +0x20
    int dur = 0;                        // +0x24
    int count = 0, repeat = 0;          // +0x28, +0x2C
    // 셀 (디더 마스크 차례, +0x30)
    int cel_x = 0, cel_y = 0, cel_w = 0, cel_h = 0;
    int cel_cur = 0, cel_n = 0;
    std::array<uint16_t, 16> cel{};
    bool cel_play = false;
    uint32_t cel_t0 = 0;
    int cel_ms = 0;
    uint16_t mask = 0;                  // +0x88 (0 = 그대로, 0xFFFF = 안 그림)
    // 그리기
    Rect dst{0, 0, 640, 480};  // +0x90 (창 +0xA0은 늘 화면 전체: move_apply)
    int off_x = 0, off_y = 0;           // +0xB0
    int key = -1;                       // +0xB4
    int slot = -1;                      // +0xB8
    Rect src{0, 0, 0, 0};               // +0xBA
    int fill = 0;                       // +0xC2
    bool visible = true;                // +0xC6 & 1
    int effect = -1;                    // +0xC6 & 4: 별 효과 (FUN_004246b0 번호)
  };
  struct Group {  // 0x20바이트 (DAT_0044b16c)
    struct Entry {
      int img, x, y, sx, sy, w, h, ms;
    };
    bool used = false, play = false, counted = false;
    int layer = 0, loops = 0, cur = 0, x = 0, y = 0;
    uint32_t t = 0;
    std::vector<Entry> e;
    size_t cap = 0;
  };
  struct Sprite {  // 0x14바이트 (DAT_0044b194)
    bool used = false;
    int sheet = 0, x = 0, y = 0;
    AnimPlayer player;
  };
  struct SheetSlot {  // 0x408바이트 (DAT_0044b190)
    std::unique_ptr<SpriteSheet> sheet;
    AnimTables tables;
    int pal_start = 0, pal_count = 0;
  };
  struct Star {
    int x = 0, y = 0, z = 0;
  };
  struct CreditItem {  // 글 항목 0x2C바이트 (DAT_0044b178)
    std::string text;      // 빈 글 = /SPACE/ 빈 줄
    int size = 0x18, color = 0xFF, deco = 0;
    uint16_t style = 0x24;  // 2 GOTIC, 4 BOLD, 8 ITALIC, 0x10 PITCH, 0x20 DECO
    int x = 0, y = 0, h = 0;
  };
  // 크레딧 (FUN_004293a0 / FUN_00428ed0 / FUN_00429070 / FUN_00429a00): 묶음 하나를 아래에서 위로
  std::vector<CreditItem> credits_;
  int credit_layer_ = -1;       // DAT_0044b188 (글 레이어)
  int credit_x_ = 0, credit_y_ = 0, credit_h_ = 0;
  int credit_y0_ = 0, credit_dy_ = 0, credit_ms_ = 0, credit_linesp_ = 8;
  uint32_t credit_t0_ = 0;
  bool credit_scroll_ = false;
  std::unique_ptr<TextRenderer> text_;
  bool credits_load(int layer, const std::string& file, int ms);  // FUN_00429b60
  void credits_start();                                            // FUN_00429b00
  void credits_free();                                             // FUN_00429b40
  void credits_place();                                            // FUN_00429070
  void draw_credits();                                             // FUN_0042a430
  // 사진 확대 이동 (FUN_0042a220, DAT_0045fe08): 레이어마다 팔레트 페이드 예약
  struct Zoom {
    bool active = false;
    uint32_t t = 0;
    int out_at = 0, speed = 0, start = 0, count = 0;
  };
  std::array<Zoom, 10> zooms_{};
  void zoom(int l, int slot, int start, int count, int cx, int cy, int ex, int ey, int dur, int fade_ms);
  int photo_ = 0;               // DAT_0044b098 (첫 사진 뒤 1)
  bool photo_next(int i);       // FUN_00426010

  // --- 기반 (0x4270b0 ~ 0x42bbe0) ---
  void reset(bool draw);                                                // FUN_00420610
  bool load_image(int slot, const std::string& name, int dst, int src, int count);  // FUN_004271f0
  void free_image(int slot);                                            // FUN_00427140
  bool has_image(int slot) const { return slot >= 0 && slot < 256 && images_[static_cast<size_t>(slot)].ok; }
  void pal_color(int i, int r, int g, int b);                           // FUN_004273c0
  void pal_all(int r, int g, int b);                                    // FUN_00427420
  void pal_range(int start, int count, int r, int g, int b);            // FUN_00427470
  void pal_image(int slot, int start, int count);                       // FUN_004274d0
  void fade(int start, int count, int speed, int mode);                 // FUN_00427510
  void fade_all(int speed, int mode) { fade(10, 0xEC, speed, mode); }   // FUN_00427580
  bool fading() const;                                                  // FUN_00417f40
  void order(std::initializer_list<int> l);                             // FUN_004279a0
  void set_image(int l, int dx, int dy, int slot, int sx, int sy, int w, int h);  // FUN_004277d0
  void set_key(int l, int key) { layers_[static_cast<size_t>(l)].key = key; }    // FUN_00427900
  void set_visible(int l, bool v) { layers_[static_cast<size_t>(l)].visible = v; }  // FUN_00427940
  void set_offset(int l, int x, int y) {                                // FUN_00427a20
    layers_[static_cast<size_t>(l)].off_x = x;
    layers_[static_cast<size_t>(l)].off_y = y;
  }
  void fill_rect(int l, int x, int y, int w, int h, int color);         // FUN_00427a70
  void clear(int l);                                                    // FUN_00427b40
  void cel_set(int l, int x, int y, int w, int h, int ms, std::initializer_list<uint16_t> masks);  // FUN_00427c60
  void cel_table(int l, int x, int y, int w, int h, int ms, int table);  // FUN_00427c10
  void cel_play(int l, bool on);                                        // FUN_00427d00
  bool cel_playing(int l) const { return layers_[static_cast<size_t>(l)].cel_play; }  // FUN_00427bd0
  void cel_mask(int l, int x, int y, int w, int h, uint16_t mask);      // FUN_00427d60
  void move(int l, int slot, int x, int y, int dx, int dy, int dur, uint16_t flags);  // FUN_00427e10
  void move_n(int l, int slot, int x, int y, int dx, int dy, int dur, int repeat, uint16_t flags);  // FUN_00427ee0
  void move_start(int l, bool on);                                      // FUN_00428000
  bool moving(int l) const { return (layers_[static_cast<size_t>(l)].mflags & 2) != 0; }  // FUN_00427dd0
  void reset_moves();                                                   // FUN_00427fc0
  void move_apply(int l);                                               // FUN_00428090
  bool group_new(int g, int layer, int loops, int cap);                 // FUN_004282d0
  void group_free(int g);                                               // FUN_004283b0
  void group_add(int g, int x, int y, int img, int sx, int sy, int w, int h, int ms);  // FUN_004284d0
  void group_list(int g, int layer, int x, int y, int sx, int sy, int w, int h, int ms, int loops,
                  std::initializer_list<int> imgs);                     // FUN_00428580
  void group_tiles(int g, int layer, int x, int y, int tw, int th, int ms, int loops, int img);  // FUN_00428620
  void group_play(int g, bool on);                                      // FUN_004283f0
  bool group_started(int g) const;                                      // FUN_00428430
  bool group_playing(int g) const;                                      // FUN_00428470
  bool sheet_load(int n, const std::string& name, int pal_start, int pal_count);  // FUN_00429c40
  void sheet_palette(int n);                                            // FUN_00429ec0
  bool sprite_new(int n, int sheet, int x, int y);                      // FUN_00429da0
  void sprite_anim(int n, const std::string& anim, uint8_t flags);      // FUN_00429e60
  void effect(int l, int kind, int pal_start, int pal_count);           // FUN_004246b0 (별)
  void free_effects();                                                  // FUN_0042a000
  void sound_load(int n, const std::string& name);                      // FUN_0042b7b0
  void sound_play(int n, bool on);                                      // FUN_0042b800
  void free_sounds() { sounds_.fill(std::string()); }                   // FUN_0042b790
  void bgm(int n);                                                      // FUN_0042b840
  void timer_start(int ms) { timer_ = now_ + static_cast<uint32_t>(ms); }  // FUN_0042b6f0
  int timer_elapsed() const;                                            // FUN_0042b700
  bool timer_within(int ms) const { return timer_elapsed() <= ms; }    // FUN_0042b720
  void clip(int l, int t, int r, int b);                                // FUN_0042b8a0
  void pal_cycle(int n, int start, int count, int period, int loops, bool step);  // FUN_004276e0
  bool pal_cycling(int n) const;                                        // FUN_00427630
  void pal_cycle_stop(int n) { cycles_[static_cast<size_t>(n)] = Cycle{}; }  // FUN_00427690
  // 한 번 그리기 (FUN_0042aa20)
  void tick();
  bool tick_move(int l);
  bool tick_cel(int l);
  bool tick_group(int g);
  bool tick_effect(int l);
  bool tick_cycle(int n);
  void compose();  // FUN_0042a380
  void draw_layer(int l);
  void draw_effect(int l);
  void blit_masked(const Surface8& src, Rect s, int dx, int dy, int key, uint16_t mask);

  // --- 장면 (0x420480 ~ 0x427060) ---
  bool load_list();             // FUN_00420560
  void load_part(int part, int max);  // FUN_00420d00
  void free_part(int part);     // FUN_0041fd90
  void part_reset(int part);    // FUN_00420e00
  void part_begin(int part);    // FUN_00420f20
  bool part_before(int ms) const { return part_ms_ < ms; }  // FUN_00421280
  bool part_time(int part) const;                           // FUN_00420de0
  bool run();                   // FUN_004208d0
  bool scene0();                // FUN_004209f0
  // 부분이 끝날 때: 페이드 → 끝날 때까지 기다림(FUN_00427600) → 정리. 원본은 그 자리에서 기다린다
  // 차례 일: 페이드가 끝날 때마다 하나씩 (원본은 FUN_00427600에서 페이드가 끝날 때까지 그 자리에서 기다린다).
  // 빈 일 = 기다리기만. 남아 있으면 true
  std::vector<std::function<void()>> seq_;
  bool run_seq();
  void end_part(int part, int speed, int mode);  // 페이드 → 기다림 → 정리 (FUN_00427580 + 00427600 + 00420e00)
  bool op_part(int part);       // 오프닝 부분 0~17
  bool scene_n(int n);          // 장면 1~13 (부분 0, 장면 13은 0~5)

  const GameFS& fs_;
  FontLibrary& fonts_;
  PaletteFader& fader_;
  SoundSystem* sound_;
  Rng& rng_;

  uint32_t now_ = 0;
  int state_ = 0;               // DAT_0044aeec
  int scene_ = 0, part_ = 0;    // DAT_0044aee8, DAT_0044aef0
  int step_ = 0;                // DAT_0044aef4
  bool force_ = false;          // DAT_0044aef8
  int ending_ = -1;             // 끝내는 부분 (페이드 기다림)
  bool skip_ = false;
  uint32_t scene_t0_ = 0;       // DAT_0044af04
  int part_ms_ = 0;             // DAT_0044af18
  uint32_t timer_ = 0;          // DAT_0044b174
  struct ListRec {
    int scene, part, slot;
    std::string name;
    int flag, dst, src, count;
  };
  std::vector<ListRec> list_;   // vsllst.dat
  std::array<Image, 256> images_{};
  std::array<Layer, 10> layers_{};
  std::vector<int> order_;
  std::array<Group, 8> groups_{};
  std::array<SheetSlot, 8> sheets_{};
  std::array<Sprite, 128> sprites_{};
  std::array<std::string, 16> sounds_{};
  struct Cycle {  // 0x1C바이트 (DAT_0044b18c)
    bool used = false, step = false, reverse = false;
    int start = 0, count = 0, pos = 0, done = 0, loops = 0, period = 0;
    uint32_t t = 0;
  };
  std::array<Cycle, 4> cycles_{};
  std::array<std::vector<Star>, 4> stars_;
  std::array<uint32_t, 4> star_t_{};
  Rect clip_{0, 0, 640, 480};   // DAT_0045ff50
  Surface8 back_{640, 480, 0};
};

}  // namespace ft
