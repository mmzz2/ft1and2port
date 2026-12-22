// FT2 비주얼 장면의 장면 함수 (backup/Ft.exe 0x420480 ~ 0x427060). 기반은 visual2.cpp
// 원본 함수를 그대로 옮겼다. 부분마다 첫 호출에 준비(단계 0 → 1), 단계별 조건, 끝 시각이면 페이드 → 정리
#include <algorithm>

#include "core/audio.h"
#include "core/gamefs.h"
#include "game/event_scene.h"
#include "game/visual2.h"

namespace ft {

namespace {
// DAT_0044a8e8: 장면 0 부분 끝 시각 (장면 시계 기준)
constexpr int kOpEnd[17] = {9000, 24000, 32000, 45000, 53000, 57000, 62000, 66000, 71000,
                            76000, 85000, 93000, 97000, 103000, 108000, 128000, 139000};
}  // namespace

// ---------------------------------------------------------------- 목록·부분

bool VisualPlayer2::load_list() {
  // FUN_00420560: data\vsllst.dat (0x1E바이트 레코드)
  list_.clear();
  auto d = fs_.read("data/vsllst.dat");
  if (!d) return false;
  const Bytes& b = *d;
  const auto u16 = [&](size_t o) { return static_cast<int>(b[o] | (b[o + 1] << 8)); };
  for (size_t o = 0; o + 0x1E <= b.size(); o += 0x1E) {
    ListRec r;
    r.scene = u16(o);
    r.part = u16(o + 2);
    r.slot = u16(o + 4);
    for (size_t k = o + 6; k < o + 0x16 && b[k]; ++k) r.name += static_cast<char>(b[k]);
    r.flag = u16(o + 0x16);
    r.dst = u16(o + 0x18);
    r.src = u16(o + 0x1A);
    r.count = u16(o + 0x1C);
    list_.push_back(std::move(r));
  }
  return true;
}

void VisualPlayer2::load_part(int part, int max) {
  // FUN_00420d00: 지금 장면·그 부분의 그림을 칸에 (이미 읽었으면 건너뜀)
  int n = 0;
  for (ListRec& r : list_) {
    if (r.name == "NO_ENTRY" || r.flag == 1) continue;
    if (r.scene == scene_ && r.part == part && load_image(r.slot, r.name, r.dst, r.src, r.count)) {
      r.flag = 1;
      ++n;
    }
    if (max != 0 && max <= n) break;
  }
}

void VisualPlayer2::free_part(int part) {
  // FUN_0041fd90
  for (ListRec& r : list_) {
    if (r.name == "NO_ENTRY" || r.scene != scene_ || r.part != part) continue;
    if (r.flag == 1) free_image(r.slot);
    r.flag = 2;
  }
}

void VisualPlayer2::part_reset(int part) {
  // FUN_00420e00
  free_part(part);
  reset_moves();
  for (int g = 0; g < 8; ++g) group_free(g);
  for (auto& s : sprites_) s = Sprite{};
  for (auto& s : sheets_) s = SheetSlot{};
  free_effects();
  free_sounds();
  step_ = 0;
}

void VisualPlayer2::part_begin(int part) {
  // FUN_00420f20
  load_part(part, 0);
  part_ms_ = 0;
  scene_t0_ = now_;
}

bool VisualPlayer2::part_time(int part) const {
  // FUN_00420de0: 장면 시계 경과 ≤ 부분 끝 시각
  return scene_ == 0 && part >= 0 && part < 17 ? timer_within(kOpEnd[part]) : timer_within(0);
}

bool VisualPlayer2::run_seq() {
  while (!seq_.empty()) {
    if (fading()) return true;
    auto f = std::move(seq_.front());
    seq_.erase(seq_.begin());
    if (f) f();
  }
  return false;
}

void VisualPlayer2::end_part(int part, int speed, int mode) {
  seq_.push_back([this, speed, mode] { fade_all(speed, mode); });
  seq_.push_back([this, part] { part_reset(part); });
}

bool VisualPlayer2::run() {
  // FUN_004208d0
  force_ = false;
  if (scene_ == 0) return scene0();
  if (part_ == 100) return false;
  if (scene_ != 13 && part_ != 0) return false;
  if (!scene_n(scene_)) {
    if (scene_ == 13 && part_ < 5) {
      ++part_;
      return true;
    }
    part_ = 100;
  }
  return true;
}

bool VisualPlayer2::scene0() {
  // FUN_004209f0: 부분 0~17 차례로 (0을 돌려주면 다음 부분)
  part_ms_ = static_cast<int>(now_ - scene_t0_);  // FUN_00420c50
  if (part_ < 0 || part_ > 17) return false;
  if (!op_part(part_)) part_ = part_ == 17 ? 100 : part_ + 1;
  return true;
}

// ---------------------------------------------------------------- 장면 0 (오프닝)

bool VisualPlayer2::op_part(int p) {
  if (!seq_.empty()) return run_seq();
  // 첫 호출: 부분 시계·그림, 초기화, 검은 팔레트에서 시작 (부분마다 다른 것은 아래)
  const auto setup = [&](std::initializer_list<int> ord, bool draw = false) {
    part_begin(p);
    reset(draw);
    order(ord);
    clip(0, 0, 640, 480);
  };
  switch (p) {
    case 0:  // FUN_00420c70 / FUN_00420e40
      if (step_ == 0) {
        part_begin(0);
        bgm(0);
        timer_start(0);
        scene_t0_ = now_;
        reset(false);
        order({0, 3});
        clip(0, 0, 640, 480);
        pal_all(0, 0, 0);
        pal_image(0, 10, 0xB4);
        set_image(0, 0xB0, 0xC0, 0, 0, 0, 0x120, 0x60);
        fade_all(0x10, 1);
        force_ = true;
        step_ = 1;
      } else if (step_ == 1 && !fading()) {
        load_part(1, 0);
        load_part(2, 0);
        load_part(3, 0);
        step_ = 2;
      }
      if (!part_time(0)) end_part(0, 0x10, 2);
      break;
    case 1:  // FUN_00420f50 / FUN_00420fa0
      if (step_ == 0) {
        setup({0, 3, 4, 5});
        pal_all(0, 0, 0);
        pal_image(1, 10, 0x70);
        pal_image(4, 0x7A, 0x70);
        set_image(0, 0, 0, 1, 0, 0, 640, 480);
        set_image(3, 0, 0x60, 2, 0, 0, 640, 0x180);
        set_image(4, 0, 0xD0, 3, 0, 0, 640, 0x180);
        set_image(5, 0x150, 0x60, 4, 0, 0, 0x90, 0x110);
        move_n(0, 1, 0, 0, 0, -0x10, 2000, 0, 0x240);
        move_n(3, 2, 0, 0x60, 0, 0x18, 2000, 0, 0x240);
        move_n(4, 3, 0, 0xD0, 0, 0x28, 2000, 0, 0x240);
        move_n(5, -1, 0, 0, 0, 0x28, 2000, 0, 0x200);
        for (int l : {0, 3, 4, 5}) move_start(l, true);
        group_list(0, 5, 0x158, 0x60, 0, 0, 0x90, 0x110, 0x96, 0, {4, 5, 6, 7, 8, 9, 10, 11});
        group_play(0, true);
        fade_all(8, 1);
        force_ = true;
        step_ = 1;
      }
      if (!part_time(1)) end_part(1, 2, 2);
      break;
    case 2:  // FUN_00421200 / FUN_004212a0
      if (step_ == 0) {
        setup({0, 3, 4});
        pal_all(0, 0, 0);
        pal_image(0xC, 10, 0xE0);
        set_key(3, 0xFD);
        set_image(0, 0, 0, 0xC, 0, 0, 640, 480);
        set_image(3, 0, 0, 0xD, 0, 0, 0x238, 0x170);
        group_list(0, 3, 0, 0, 0, 0, 0x238, 0x170, 100, 0, {0xD, 0xE, 0xF, 0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18});
        group_play(0, true);
        group_list(1, 4, 0x168, 0, 0, 0, 0x28, 0x38, 200, 1, {0x85, 0x86, 0x88, 0x89, 0x8A});
        compose();
        fade_all(2, 1);
        step_ = 1;
      } else if (step_ == 1 && !part_before(5000)) {
        group_play(1, true);
        step_ = 2;
      }
      if (!part_time(2)) end_part(2, 0x10, 2);
      break;
    case 3:  // FUN_00421470 / FUN_00421590
      if (step_ == 0) {
        setup({0});
        pal_all(0, 0, 0);
        pal_image(0x19, 10, 0xE0);
        set_image(0, 0, 0, 0x19, 0, 0, 640, 480);
        fade_all(0x10, 1);
        force_ = true;
        step_ = 1;
      } else if (step_ == 1 && !fading()) {
        load_part(4, 0);
        step_ = 2;
      } else if (step_ == 2 && !timer_within(42000)) {
        fade_all(1, 4);
        step_ = 3;
      } else if (step_ == 3 && !fading()) {
        pal_image(0x1A, 10, 0xE0);
        set_image(0, 0, 0, 0x1A, 0, 0, 640, 480);
        force_ = true;
        fade_all(3, 1);
        step_ = 4;
      }
      if (!part_time(3)) end_part(3, 4, 2);
      break;
    case 4:  // FUN_00421640 / FUN_00421870
      switch (step_) {
        case 0:
          setup({0, 3});
          pal_all(0, 0, 0);
          pal_image(0x1B, 10, 0xE0);
          set_image(0, 0, 0, 0x1B, 0x488, 400, 640, 480);
          move(0, 0x1B, 0x488, 400, -0x488, -400, 0x1D4C, 0);
          move_start(0, true);
          group_new(0, 3, 1, 7);
          group_add(0, 0xA0, 0x182, 0x1C, 0, 0, 0x1E0, 0x60, 100);
          group_add(0, 200, 0x138, 0x1D, 0, 0, 0x1B8, 0x90, 100);
          group_add(0, 0xE8, 0xA0, 0x1E, 0, 0, 400, 0xB0, 100);
          group_add(0, 0xAC, 0x40, 0x1F, 0, 0, 0x120, 0xD0, 100);
          group_add(0, 0x68, 0x18, 0x20, 0, 0, 0xD8, 0xE8, 0x78);
          group_add(0, 0x40, 0x10, 0x21, 0, 0, 0xA8, 0xE0, 0x78);
          group_add(0, 0x28, 0x10, 0x22, 0, 0, 0x90, 0xE0, 0x96);
          group_list(1, 3, 0x10, 0, 0, 0, 0xA0, 0xF0, 0x46, 1,
                     {0x23, 0x24, 0x25, 0x26, 0x27, 0x27, 0x27, 0x27, 0x27, 0x27, 0x26, 0x25, 0x24, 0x23});
          group_list(2, 3, 0x10, 0, 0, 0, 0xA0, 0xF0, 100, 1, {0x28, 0x29, 0x2A, 0x2B, 0x2C, 0x2D});
          group_list(3, 3, 0x10, 0, 0, 0, 0xA0, 0xF0, 100, 0, {0x29, 0x2A, 0x2B, 0x2C, 0x2D});
          group_list(4, 3, 0x10, 0, 0, 0, 0xA0, 0xF0, 0x46, 2, {0x29, 0x2A, 0x2B, 0x2C, 0x2D});
          fade_all(3, 1);
          force_ = true;
          step_ = 1;
          break;
        case 1:
          if (!part_before(2000)) {
            group_play(0, true);
            step_ = 2;
          }
          break;
        case 2:
          if (!group_playing(0)) {
            move_n(3, -1, 0, 0, 0xD8, 100, 1000, 1, 0x310);
            move_start(3, true);
            group_play(1, true);
            step_ = 3;
          }
          break;
        case 3:
          if (!moving(3) && !group_playing(1)) {
            group_play(2, true);
            step_ = 4;
          }
          break;
        case 4:
          if (!group_playing(2)) {
            group_play(3, true);
            step_ = 5;
          }
          break;
        case 5:
          if (!part_before(6000)) {
            move_n(3, -1, 0xD8, 100, -500, 0x32, 0x5DC, 1, 0x110);
            move_start(3, true);
            group_play(3, false);
            group_play(4, true);
            step_ = 6;
          }
          break;
        case 6:
          if (!part_before(7000)) {
            fade_all(3, 2);
            step_ = 7;
          }
          break;
        case 7:
          if (!group_playing(4)) {
            group_play(1, true);
            step_ = 8;
          }
          break;
        default:
          break;
      }
      if (!part_time(4)) end_part(4, 3, 2);
      break;
    case 5:  // FUN_00421bb0 / FUN_00421c00
      if (step_ == 0) {
        setup({0, 9, 3});
        pal_all(0, 0, 0);
        sheet_load(0, "VOP06A", 0x90, 0x40);
        sheet_load(1, "VOP06B", 0x90, 0x40);
        pal_image(0x2E, 0x20, 0x70);
        sheet_palette(0);
        sprite_new(0, 0, 0x80, 0x78);
        sprite_new(1, 1, 0x140, 0x120);
        sprite_anim(0, "OP_EVENT1", 1);
        sprite_anim(1, "OP_EVENT1", 1);
        set_image(0, 0, 0, 0x2E, 0, 0, 640, 480);
        set_image(3, 0x40, 0, 0x2F, 0, 0, 0x140, 0xB0);
        fade_all(4, 1);
        force_ = true;
        step_ = 1;
      }
      if (!part_time(5)) end_part(5, 2, 2);
      break;
    case 6:   // FUN_00421d60 / FUN_00421e90
    case 8:   // FUN_00422110 / FUN_00422240
    case 11:  // FUN_00422860 / FUN_00422990
    case 13:  // FUN_00422c80 / FUN_00422db0
    {
      // 그림 둘이 옆으로(8은 위로) 밀려나며 바뀜: 레이어 3을 검게 채워 같이 움직이고, 끝나면 레이어 4 셀(나타남)
      const int pic = p == 6 ? 0x30 : p == 8 ? 0x32 : p == 11 ? 0x45 : 0x50;
      const int over = p == 6 ? 0x7E : p == 8 ? 0x7F : p == 11 ? 0x80 : 0x81;
      const int over_n = p == 8 ? 0xC : 0x10;
      const int ox = p == 13 ? 0x140 : 0;
      const int ow = p == 8 ? 640 : 0x140, oh = p == 8 ? 0xF0 : 0x1E0;
      const int wait = p == 11 ? 3000 : 1000;
      if (step_ == 0) {
        setup({0, 3, 4});
        if (p == 13) pal_all(0xFF, 0xFF, 0xFF);
        else pal_all(0, 0, 0);
        pal_image(pic, 10, 0xE0);
        pal_image(over, 0xEA, over_n);
        set_image(0, 0, 0, pic, 0, 0, 640, 480);
        set_image(4, ox, 0, over, 0, 0, ow, oh);
        cel_mask(4, ox, 0, ow, oh, 0xFFFF);
        cel_table(4, ox, 0, ow, oh, 500, 1);
        fade_all(p == 11 ? 8 : 4, 1);
        force_ = true;
        step_ = 1;
      } else if (step_ == 1 && !fading() && !part_before(wait)) {
        if (p == 8) {
          fill_rect(3, 0, 0, 640, 0xF0, 0);
          move(0, -1, 0, 0, 0, -0x10, 300, 0);
          move_start(0, true);
          move(3, -1, 0, -0xF0, 0, -0xF0, 300, 0);
        } else {
          fill_rect(3, 0, 0, 0x140, 0x1E0, 0);
          move(0, -1, 0, 0, p == 6 ? -0x28 : p == 11 ? -0xA0 : 200, 0, 300, 0);
          move_start(0, true);
          move(3, -1, p == 13 ? 0x280 : -0x140, 0, p == 13 ? 0x140 : -0x140, 0, 300, 0);
        }
        move_start(3, true);
        step_ = 2;
      } else if (step_ == 2 && !moving(0)) {
        cel_play(4, true);
        step_ = 3;
      }
      if (!part_time(p)) end_part(p, p == 13 ? 4 : 8, 2);
      break;
    }
    case 7:   // FUN_00421fc0 / FUN_00422010
    case 9:   // FUN_00422370 / FUN_004223c0
    case 12:  // FUN_00422ac0 / FUN_00422b10
      if (step_ == 0) {
        setup({0, 9});
        pal_all(0, 0, 0);
        const int pic = p == 7 ? 0x31 : p == 9 ? 0x33 : 0x46;
        sheet_load(0, p == 7 ? "VOP08A" : p == 9 ? "VOP10A" : "VOP13A", 0x90, 0x40);
        pal_image(pic, 0x20, 0x70);
        sheet_palette(0);
        if (p == 7) {
          sprite_new(0, 0, 0x140, 0xE0);
          sprite_anim(0, "OP_EVENT1", 1);
        } else if (p == 9) {
          sprite_new(0, 0, 0x120, 0xD0);
          sprite_new(1, 0, 0x140, 0xE0);
          sprite_anim(0, "OP_EVENT1", 1);
          sprite_anim(1, "OP_EVENT2", 3);
        } else {
          sprite_new(0, 0, 0x120, 0x110);
          sprite_new(1, 0, 0x160, 0xF0);
          sprite_new(2, 0, 0xE0, 0x130);
          sprite_new(3, 0, 0xE0, 0xF0);
          sprite_anim(0, "OP_EVENT1", 3);
          sprite_anim(1, "OP_EVENT2", 1);
          sprite_anim(2, "OP_EVENT3", 1);
          sprite_anim(3, "OP_EVENT4", 1);
        }
        set_image(0, 0, 0, pic, 0, 0, 640, 480);
        fade_all(4, 1);
        force_ = true;
        step_ = 1;
      }
      if (!part_time(p)) end_part(p, 2, p == 12 ? 4 : 2);
      break;
    case 10:  // FUN_004224e0 / FUN_004225c0
      if (step_ == 0) {
        setup({0, 3, 4, 5});
        pal_all(0, 0, 0);
        pal_image(0x34, 10, 0xE0);
        set_image(0, 0, 0, 0x34, 0, 0, 640, 0xE0);
        set_image(3, 0, 0xE0, 0x35, 0, 0, 640, 0xD0);
        set_image(4, 0, 0x1B0, 0x3B, 0, 0, 640, 0x30);
        set_image(5, 0xD0, 0xF0, 0x3C, 0, 0, 0x150, 0xF0);
        group_list(0, 3, 0, 0xE0, 0, 0, 640, 0xD0, 200, 0, {0x35, 0x36, 0x37, 0x38, 0x39, 0x3A});
        group_list(1, 5, 0xD0, 0xF0, 0, 0, 0x150, 0xF0, 200, 0, {0x3C, 0x3D, 0x3E, 0x3F, 0x3D});
        group_list(2, 5, 0xD0, 0xF0, 0, 0, 0x150, 0xF0, 200, 1, {0x3C, 0x40, 0x41, 0x42});
        group_list(3, 5, 0xD0, 0xF0, 0, 0, 0x150, 0xF0, 200, 0, {0x43, 0x44, 0x43, 0x87});
        group_play(0, true);
        group_play(1, true);
        fade_all(0x10, 1);
        force_ = true;
        step_ = 1;
      } else if (step_ == 1 && !fading() && !part_before(5000) && !group_started(1)) {
        group_play(1, false);
        group_play(2, true);
        step_ = 2;
      } else if (step_ == 2 && !group_playing(2)) {
        group_play(2, false);
        group_play(3, true);
        step_ = 3;
      }
      if (!part_time(10)) end_part(10, 4, 2);
      break;
    case 14:  // FUN_00422ef0 / FUN_00422f40
      if (step_ == 0) {
        setup({0, 3, 9});
        pal_all(0, 0, 0);
        sheet_load(0, "VOP15A", 0x90, 0x40);
        pal_image(0x51, 0x20, 0x70);
        sheet_palette(0);
        sprite_new(0, 0, 0x130, 0xF8);
        sprite_new(1, 0, 0xF0, 0xF8);
        sprite_anim(0, "OP_EVENT1", 1);
        sprite_anim(1, "OP_EVENT2", 1);
        set_image(3, 0, 0, 0x51, 0, 0, 640, 480);
        set_offset(0, 0, 0x118);
        set_image(0, 0, 0, 0x52, 0, 0, 640, 200);
        move(0, 0x52, 0, 0, 0x280, 0, 30000, 4);
        move_start(0, true);
        fade_all(4, 1);
        force_ = true;
        step_ = 1;
      }
      if (!part_time(14)) end_part(14, 2, 2);
      break;
    case 15:  // FUN_004230c0 / FUN_00423370
      switch (step_) {
        case 0:
          setup({0, 3, 1, 2, 4, 5});
          pal_all(0, 0, 0);
          pal_image(0x53, 10, 0xE0);
          pal_image(0x82, 0xEA, 0xC);
          set_image(0, 0, 0, 0x53, 0, 0, 640, 480);
          set_image(3, 0, 0, 0x54, 0, 0, 640, 480);
          cel_mask(3, 0, 0, 640, 480, 0xFFFF);
          cel_table(3, 0, 0, 640, 480, 1000, 1);
          set_image(4, 0, 0, 0x82, 0, 0, 0x140, 0x1E0);
          cel_mask(4, 0, 0, 0x140, 0x1E0, 0xFFFF);
          cel_table(4, 0, 0, 0x140, 0x1E0, 500, 1);
          set_image(5, 0x140, 0, 0x83, 0, 0, 0x140, 0x1E0);
          cel_mask(5, 0x140, 0, 0x140, 0x1E0, 0xFFFF);
          cel_table(5, 0x140, 0, 0x140, 0x1E0, 500, 1);
          fade_all(4, 1);
          force_ = true;
          step_ = 0xB;
          break;
        case 0xB:
          if (!fading()) {
            load_part(0x11, 0);
            step_ = 1;
          }
          break;
        case 1:
          if (!timer_within(0x1B198)) {
            cel_play(3, true);
            step_ = 2;
          }
          break;
        case 2:
          if (!cel_playing(3) && !timer_within(0x1D0D8)) {
            clear(0);
            fill_rect(1, 0, 0, 0x140, 0x1E0, 0);
            move(1, -1, -0x140, 0, -0x140, 0, 300, 0);
            move_start(1, true);
            step_ = 3;
          }
          break;
        case 3:
          if (!moving(1)) {
            cel_play(4, true);
            step_ = 4;
          }
          break;
        case 4:
          if (!timer_within(0x1E26C)) {
            cel_table(4, 0, 0, 0x140, 0x1E0, 500, 0);
            cel_play(4, true);
            fill_rect(1, 0, 0, 0x140, 0x1E0, 0);
            fill_rect(2, 0, 0, 0x140, 0x1E0, 0);
            move(1, -1, 0x280, 0, 0x140, 0, 300, 0);
            move_start(1, true);
            move(2, -1, 0, 0, 0x140, 0, 300, 0);
            move_start(2, true);
            step_ = 5;
          }
          break;
        case 5:
          if (!moving(2)) {
            cel_play(5, true);
            step_ = 6;
          }
          break;
        default:
          break;
      }
      if (!part_time(15)) end_part(15, 4, 2);
      break;
    case 16:  // FUN_00423570 / FUN_004235e0
      if (step_ == 0) {
        setup({0, 3, 4});
        pal_all(0, 0, 0);
        pal_image(0x5A, 10, 0xD0);
        set_image(0, 0, 0, 0x5A, 0, 0, 640, 0x110);
        set_image(3, 0, 0, 0x5B, 0, 0, 0x3C8, 480);
        set_image(4, 0, 0, 0x5C, 0, 0, 640, 480);
        move(0, 0x5A, 0x280, 0, -0x280, 0, 30000, 0);
        move(3, 0x5B, 0x3C8, 0, -0x3C8, 0, 30000, 0);
        move(4, 0x5C, 0x1D0, 0, -500, 0, 20000, 0);
        for (int l : {0, 3, 4}) move_start(l, true);
        fade_all(6, 1);
        force_ = true;
        step_ = 1;
      } else if (step_ == 1 && !moving(0)) {
        step_ = 2;
      }
      if (!part_time(16)) end_part(16, 4, 2);
      break;
    case 17:  // FUN_00423760 / FUN_00423be0
      switch (step_) {
        case 0:
          setup({0, 3, 4, 5, 1});
          pal_all(0, 0, 0);
          pal_image(0x5D, 10, 0xD0);
          pal_image(0x84, 0xEA, 0xC);
          set_image(0, 0, 0, 0x5D, 0, 0, 640, 480);
          set_image(4, 0xA0, 0, 0x66, 0, 0, 0x118, 0x150);
          group_list(0, 3, 0x58, 0, 0, 0, 0x92, 0xB7, 200, 1, {0x5E, 0x5F, 0x60, 0x61, 0x62, 0x63, 0x64});
          group_new(1, 4, 1, 7);
          group_add(1, 0xA0, 0, 0x65, 0, 0, 0x118, 0x158, 0x96);
          group_add(1, 0xA0, 0, 0x66, 0, 0, 0x1E0, 0x158, 0x96);
          group_add(1, 0xA0, 0, 0x67, 0, 0, 0x1B8, 0x158, 0x96);
          group_add(1, 0xA0, 0, 0x68, 0, 0, 0x1B8, 0x158, 0x96);
          group_add(1, 0xA0, 0, 0x69, 0, 0, 0x198, 0x158, 0x96);
          group_add(1, 0xA0, 0, 0x6A, 0, 0, 0x178, 0x168, 0x96);
          group_add(1, 0xA0, 0, 0x6B, 0, 0, 0x168, 0x180, 0x96);
          group_new(3, 3, 1, 0xC);
          group_add(3, 0xE0, 8, 0x72, 0, 0, 0x1A0, 0x1D8, 100);
          group_add(3, 0xD8, 8, 0x73, 0, 0, 0x1A8, 0x1D8, 100);
          group_add(3, 0xC0, 0x10, 0x74, 0, 0, 0x1C0, 0x1D0, 100);
          group_add(3, 0xA0, 0, 0x75, 0, 0, 0x1E0, 0x1E0, 100);
          group_add(3, 0x30, 0, 0x76, 0, 0, 0x250, 0x1E0, 100);
          group_add(3, 0x20, 0, 0x77, 0, 0, 0x260, 0x1E0, 100);
          group_add(3, 0, 0x40, 0x78, 0, 0, 0x280, 0x1A0, 100);
          group_add(3, 0, 0x50, 0x79, 0, 0, 0x280, 400, 100);
          group_add(3, 0, 0x20, 0x7A, 0, 0, 0x240, 0x1C0, 100);
          group_add(3, 0, 0x48, 0x7B, 0, 0, 0x1D0, 0x198, 100);
          group_add(3, 0, 0x60, 0x7C, 0, 0, 0x110, 0x180, 100);
          group_add(3, 0, 0xD0, 0x7D, 0, 0, 0xA8, 0x110, 100);
          fade_all(8, 1);
          force_ = true;
          step_ = 1;
          break;
        case 1:
          if (!fading()) {
            group_play(0, true);
            group_play(1, true);
            step_ = 2;
          }
          break;
        case 2:
          if (!group_playing(1)) {
            group_play(0, false);
            group_play(1, false);
            clear(0);
            clear(3);
            clear(4);
            set_image(0, 0, 0, 0x6C, 0, 0x5A0, 640, 480);
            force_ = true;
            step_ = 3;
          }
          break;
        case 3:
          if (!part_before(4000)) {
            move(0, 0x6C, 0, 0x5A0, 0, -0x5A0, 9000, 0);
            move_start(0, true);
            step_ = 4;
          }
          break;
        case 4:
          if (!moving(0) && !part_before(16000)) {
            fill_rect(5, 0, 0, 0x140, 0x1E0, 0);
            move(0, 0x6C, 0, 0, -0x9C, 0, 500, 0);
            move_start(0, true);
            move(5, -1, -0x140, 0, -0x140, 0, 500, 0);
            move_start(5, true);
            step_ = 5;
          }
          break;
        case 5:
          if (!moving(0)) {
            set_image(1, 0, 0, 0x84, 0, 0, 0x140, 0x1E0);
            cel_mask(1, 0, 0, 0x140, 0x1E0, 0xFFFF);
            cel_table(1, 0, 0, 0x140, 0x1E0, 500, 1);
            cel_play(1, true);
            force_ = true;
            step_ = 6;
          }
          break;
        case 6:
          if (!part_before(22000)) {
            cel_table(1, 0, 0, 0x140, 0x1E0, 500, 0);
            cel_play(1, true);
            set_image(0, 0, 0, 0x71, 0, 0, 640, 480);
            set_image(3, 0x9C, 0, 0x6C, 0, 0, 640, 480);
            move(5, -1, 0, 0, 0x140, 0, 1000, 0);
            move_start(5, true);
            step_ = 7;
          }
          break;
        case 7:
          if (!moving(5)) {
            clear(5);
            step_ = 8;
          }
          break;
        case 8:
          if (!part_before(24000)) {
            clear(3);
            clear(4);
            set_key(3, 0xFD);
            set_image(3, 0xE0, 8, 0x72, 0, 0, 0x1A0, 0x1D8);
            group_play(3, true);
            step_ = 9;
          }
          break;
        case 9:
          if (!group_playing(3)) {
            group_play(3, false);
            clear(3);
            clear(4);
            fade_all(4, 2);
            step_ = 10;
          }
          break;
        case 10:
          if (!fading()) {
            fade_all(0, 2);
            part_reset(17);
            return false;
          }
          break;
        default:
          break;
      }
      return true;
    default:
      return false;
  }
  return seq_.empty() || run_seq();
}

// ---------------------------------------------------------------- 장면 1~13

bool VisualPlayer2::scene_n(int n) {
  if (!seq_.empty()) return run_seq();
  part_ms_ = static_cast<int>(now_ - scene_t0_);  // FUN_00420c50
  const auto setup = [&](int part, std::initializer_list<int> ord, bool draw = false) {
    part_begin(part);
    reset(draw);
    order(ord);
    clip(0, 0, 640, 480);
  };
  const auto finish = [&](int part) {  // FUN_00420e00 뒤 0
    part_reset(part);
    return false;
  };
  switch (n) {
    case 1:  // FUN_00424030 / FUN_004240d0
      if (step_ == 0) {
        setup(0, {0, 3});
        pal_all(0, 0, 0);
        pal_image(0, 10, 0xE0);
        set_image(0, 0, 0, 0, 0, 0, 640, 480);
        group_tiles(0, 3, 0x150, 0x30, 0x90, 0xB0, 100, 1, 1);
        fade_all(8, 1);
        force_ = true;
        step_ = 1;
        return true;
      }
      if (step_ == 1 && !fading() && !part_before(3000)) {
        group_play(0, true);
        step_ = 2;
      } else if (step_ == 2 && !group_playing(0) && !timer_within(6000)) {
        return finish(0);
      }
      return true;
    case 3:  // FUN_00424740 / FUN_00424890
      switch (step_) {
        case 0:
          setup(0, {0, 3});
          sound_load(0, "rocket1");
          sound_load(1, "rocket2");
          pal_range(0x20, 0xD0, 0, 0, 0);
          pal_image(0, 0x20, 0xD0);
          set_image(0, 0, 0, 0, 0, 0, 640, 480);
          group_tiles(0, 3, 0x120, 0xA0, 0x50, 0xB0, 200, 1, 1);
          group_list(1, 0, 0, 0, 0, 0, 640, 480, 200, 1, {2, 3, 4, 5, 6});
          fade_all(8, 1);
          force_ = true;
          step_ = 1;
          break;
        case 1:
          if (!fading()) {
            sound_play(0, true);
            group_play(0, true);
            step_ = 2;
          }
          break;
        case 2:
          if (!group_playing(0)) {
            sound_play(0, false);
            sound_play(1, true);
            clear(3);
            group_play(0, false);
            group_play(1, true);
            step_ = 3;
          }
          break;
        case 3:
          if (!group_playing(1)) {
            scene_t0_ = now_;
            step_ = 4;
          }
          break;
        case 4:
          if (!part_before(0x5DC)) {
            fade_all(0x10, 2);
            step_ = 5;
          }
          break;
        case 5:
          if (!fading()) {
            free_sounds();
            return finish(0);
          }
          break;
        default:
          break;
      }
      return true;
    case 4:  // FUN_00424a30 / FUN_00424a90
      if (step_ == 0) {
        setup(0, {0, 3});
        pal_range(0x20, 0xD0, 0, 0, 0);
        pal_image(0, 0x20, 0xD0);
        set_image(0, 0, 0, 0, 0, 0, 640, 480);
        set_image(3, 0, 0, 1, 0, 0, 0x1C0, 0x1D0);
        move(3, -1, 0x1A0, 0x10, 0x280, -0x80, 15000, 0x10);
        move_start(3, true);
        fade_all(8, 1);
        force_ = true;
        step_ = 1;
        return true;
      }
      if (step_ == 1 && !part_before(10000)) {
        end_part(0, 8, 2);
        return run_seq();
      }
      return true;
    case 6:  // FUN_00424e10 / FUN_00424f20
      switch (step_) {
        case 0:
          setup(0, {0, 3, 4});
          sound_load(0, "burst");
          pal_range(0x20, 0xD0, 0, 0, 0);
          pal_image(0, 0x20, 0xD0);
          set_image(0, 0, 0, 0, 0, 0, 640, 480);
          group_tiles(0, 3, 0x150, 0x30, 0x90, 0xB0, 100, 1, 1);
          group_tiles(1, 4, 0x90, 0xE0, 0x50, 0x70, 0x96, 0, 2);
          group_tiles(2, 4, 0x90, 0xE0, 0x50, 0x70, 0x96, 1, 3);
          group_tiles(3, 4, 0x90, 0xE0, 0x50, 0x70, 0x96, 0, 4);
          group_play(1, true);
          fade_all(3, 1);
          force_ = true;
          step_ = 1;
          break;
        case 1:
          if (!fading() && !part_before(2000)) {
            sound_play(0, true);
            group_play(0, true);
            step_ = 2;
          }
          break;
        case 2:
          if (!group_playing(0)) {
            group_play(1, false);
            group_play(2, true);
            step_ = 3;
          }
          break;
        case 3:
          if (!group_playing(2)) {
            group_play(3, true);
            step_ = 4;
          }
          break;
        case 4:
          if (!timer_within(6000)) {
            free_sounds();
            return finish(0);
          }
          break;
        default:
          break;
      }
      return true;
    case 7:  // FUN_004250c0 / FUN_00425120
      if (step_ == 0) {
        setup(0, {0, 3});
        pal_range(0x20, 0xD0, 0, 0, 0);
        pal_image(1, 0x20, 0xD0);
        clear(0);
        set_image(3, 0, 0, 1, 0, 0, 640, 480);
        group_list(0, 3, 0, 0, 0, 0, 640, 480, 0x96, 1, {1, 2, 3, 4, 5, 6, 7});
        group_play(0, true);
        fade_all(0, 1);
        force_ = true;
        step_ = 1;
        return true;
      }
      if (step_ == 1 && !group_playing(0) && !timer_within(3000)) return finish(0);
      return true;
    case 8:  // FUN_00425290 / FUN_004252e0 (이벤트에서 쓰지 않음)
      if (step_ == 0) {
        setup(0, {0, 3, 4});
        pal_range(0x20, 0xD0, 0, 0, 0);
        pal_image(0, 0x20, 0xD0);
        effect(3, 1, 0xF0, 2);
        set_image(0, 0xB0, 0x68, 0, 0, 0, 0x148, 0xE8);
        set_image(4, 0, 0, 1, 0, 0, 640, 480);
        fade_all(8, 1);
        force_ = true;
        step_ = 1;
        return true;
      }
      if (step_ == 1 && !timer_within(5000)) {
        free_effects();
        return finish(0);
      }
      return true;
    case 9:  // FUN_00425410 / FUN_00425470
      if (step_ == 0) {
        setup(0, {0, 3});
        pal_range(0x20, 0xD0, 0, 0, 0);
        pal_image(0, 0x20, 0x70);
        set_image(0, 0, 0, 0, 0, 0, 640, 480);
        set_image(3, 0, 0x1B, 1, 0, 0, 640, 0xB9);
        group_list(0, 3, 0, 0x1B, 0, 0, 640, 0xB9, 200, 0, {1, 2, 3, 2});
        group_play(0, true);
        fade_all(8, 1);
        force_ = true;
        step_ = 1;
        return true;
      }
      if (step_ == 1 && !timer_within(8000)) {
        end_part(0, 8, 2);
        return run_seq();
      }
      return true;
    case 10:  // FUN_004255d0 / FUN_00425630
      if (step_ == 0) {
        setup(0, {0, 3, 4});
        pal_range(0x20, 0xD0, 0, 0, 0);
        pal_image(0, 0x20, 0xD0);
        set_offset(3, 0, 0x48);
        set_image(0, -0x40, 0, 0, 0, 0, 400, 480);
        set_image(3, -0x6C, 0, 1, 0, 0, 400, 0x198);
        set_image(4, 0x50, 0, 2, 0, 0, 0x250, 480);
        move(0, 0, -0x80, 0, -0x20, 0, 4000, 0x20);
        move(3, 1, -0xC0, 0, -0x30, 0, 4000, 0x20);
        move(4, 2, 0x50, 0, -0x90, 0, 4000, 0x20);
        for (int l : {0, 3, 4}) move_start(l, true);
        fade_all(8, 1);
        force_ = true;
        step_ = 1;
        return true;
      }
      if (step_ == 1 && !moving(4)) {
        scene_t0_ = now_;
        return finish(0);
      }
      return true;
    case 11:  // FUN_004257f0 / FUN_00425920
      switch (step_) {
        case 0:
          setup(0, {0, 3, 1, 4});
          pal_image(0, 0x20, 0xD0);
          set_offset(3, 0, 0x48);
          set_offset(1, 0, 0x58);
          set_image(0, -0x60, 0, 0, 0, 0, 400, 480);
          set_image(3, -0x90, 0, 1, 0, 0, 400, 0x198);
          set_image(1, 0x68, 0, 10, 0, 0, 0x80, 0x78);
          set_image(4, 0xE0, 0, 0x14, 0, 0, 0x1A0, 480);
          group_list(0, 4, 0xE0, 0, 0, 0, 0x1A0, 480, 100, 1,
                     {0x14, 0x15, 0x16, 0x17, 0x18, 0x19, 0x1A, 0x1B, 0x1C, 0x1D, 0x1E});
          group_list(1, 1, 0x68, 0, 0, 0, 0x80, 0x78, 0x96, 1, {10, 11, 12});
          fade_all(0, 1);
          force_ = true;
          step_ = 1;
          break;
        case 1:
          if (!part_before(2000)) {
            group_play(0, true);
            step_ = 2;
          }
          break;
        case 2:
          if (!part_before(3000)) {
            group_play(1, true);
            step_ = 3;
          }
          break;
        case 3:
          if (!group_playing(1)) {
            group_play(1, false);
            step_ = 4;
          }
          break;
        case 4:
          if (!group_playing(0)) {
            scene_t0_ = now_;
            step_ = 5;
          }
          break;
        case 5:
          if (!part_before(1000)) {
            seq_.push_back([this] { fade(0x20, 0xD0, 0x10, 2); });
            seq_.push_back([this] { part_reset(0); });
            return run_seq();
          }
          break;
        default:
          break;
      }
      return true;
    case 13:  // FUN_004261d0: 부분 0~5
      switch (part_) {
        case 0:  // FUN_004262a0 / FUN_00426320
          if (step_ == 0) {
            load_part(3, 0);
            setup(0, {0, 3, 1, 4}, true);
            pal_range(0x20, 0xD0, 0, 0, 0);
            pal_image(0, 0x20, 0xB4);
            fill_rect(0, 0, 0, 640, 480, 0xF1);
            effect(1, 0, 0xF0, 2);
            fade_all(8, 1);
            force_ = true;
            step_ = 1;
          }
          if (!timer_within(10000)) {
            fill_rect(3, 0, 0, 640, 480, 0);
            for (int c = 0; c < 4; ++c) pal_cycle_stop(c);
            free_effects();
            seq_.push_back([this] { fade_all(2, 2); });
            seq_.push_back([this] { part_reset(0); });
            return run_seq();
          }
          return true;
        case 1:  // FUN_00426410 / FUN_00426470
        case 4:  // FUN_00426c60 / FUN_00426cc0
          if (step_ == 0) {
            setup(part_, {0, 2, 3, 1, 4, 5, 6}, part_ == 4);
            pal_color(0xF2, 0, 0, 0);
            pal_image(10, 0x20, 0xD0);
            fill_rect(0, 0, 0, 640, 480, 0xF2);
            set_image(3, 200, -0x14, 0xC, 0, 0, 0xE0, 0x128);
            set_image(1, 400, 0, 0xD, 0, 0, 0xFA, 0x128);
            set_image(4, 0, 0x28, 0xB, 0, 0, 640, 480);
            set_image(5, 0, 0, 10, 0, 0, 640, 480);
            move(3, -1, 0, 0, 0, 0x28, 15000, 0);
            move(1, -1, 0, 0, 0, 0x3C, 15000, 0);
            move(4, 0xB, 0, -0x28, 0, 0x50, 15000, 0);
            move(5, 10, 0, -0x64, 0, 0x96, 15000, 0);
            for (int l : {3, 1, 4, 5}) move_start(l, true);
            effect(2, 2, 0xF0, 2);
            fade_all(2, 1);
            force_ = true;
            step_ = 1;
          }
          if (!timer_within(part_ == 1 ? 23000 : 53000)) {
            seq_.push_back([this] { fade_all(2, 2); });
            seq_.push_back([this] {
              free_effects();
              part_reset(1);
            });
            return run_seq();
          }
          return true;
        case 2:  // FUN_00426680 / FUN_004266e0
        case 5:  // FUN_00426ed0 / FUN_00426f60
          if (step_ == 0) {
            setup(part_, {0, 3, 4});
            pal_range(0x20, 0xD0, 0, 0, 0);
            pal_image(0x14, 0x20, 0xD0);
            effect(3, 1, 0xF0, 2);
            set_image(0, 0xB0, 0x68, 0x14, 0, 0, 0x148, 0xE8);
            set_image(4, 0, 0, 0x15, 0, 0, 640, 480);
            fade_all(2, 1);
            force_ = true;
            step_ = 1;
          }
          if (!timer_within(part_ == 2 ? 29000 : 60000)) {
            const int pp = part_;
            if (pp == 5) {
              if (sound_) sound_->sound("magic20");
              seq_.push_back([this] { fade_all(0x10, 4); });
            }
            seq_.push_back([this, pp] { fade_all(pp == 5 ? 0x10 : 2, 2); });
            seq_.push_back([this, pp] {
              free_effects();
              part_reset(pp);
              reset(true);
            });
            return run_seq();
          }
          return true;
        case 3:  // FUN_004267e0 / FUN_00426a30
          switch (step_) {
            case 0:
              setup(3, {0, 3, 1, 4});
              pal_range(0x20, 0xD0, 0, 0, 0);
              pal_color(0xF2, 0, 0, 0);
              pal_image(0, 0x20, 0x96);
              fill_rect(0, 0, 0, 640, 480, 0xF2);
              set_image(3, 0, 0, 0, 0, 0, 640, 480);
              effect(1, 0, 0xF0, 2);
              group_list(0, 3, 0x80, 0, 0, 0, 0x180, 480, 0x32, 1,
                         {0x1F, 0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2A});
              group_list(1, 4, 0xA0, 0x20, 0, 0, 0x140, 0x1C0, 0x32, 1,
                         {0x33, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3A, 0x3B, 0x3C, 0x3D, 0x3E});
              fade_all(2, 1);
              force_ = true;
              step_ = 1;
              break;
            case 1:
              if (!fading()) {
                pal_cycle(0, 0x20, 0xB4, 4000, 1, true);
                step_ = 2;
              }
              break;
            case 2:
              if (!pal_cycling(0)) {
                for (int c = 0; c < 4; ++c) pal_cycle_stop(c);
                pal_image(0x1E, 0x20, 0x96);
                fade_all(0, 1);
                set_image(3, 0, 0, 0x1E, 0, 0, 640, 480);
                pal_cycle(0, 0x21, 0x96, 4000, 1, true);
                step_ = 3;
              }
              break;
            case 3:
              if (!pal_cycling(0)) {
                fade_all(0, 4);
                pal_image(0x1F, 0x20, 0xD0);
                set_image(3, 0x80, 0, 0x1F, 0, 0, 0x180, 480);
                set_image(4, 0xA0, 0x20, 0x33, 0, 0, 0x140, 0x1C0);
                cel_mask(4, 0xA0, 0x20, 0x140, 0x1C0, 0xFFFF);
                compose();
                fade_all(0, 1);
                cel_table(4, 0xA0, 0x20, 0x140, 0x1C0, 1000, 1);
                cel_play(4, true);
                step_ = 4;
              }
              break;
            case 4:
              if (!cel_playing(4) && !timer_within(40000)) {
                group_play(0, true);
                group_play(1, true);
                step_ = 5;
              }
              break;
            default:
              break;
          }
          if (!timer_within(45000)) {
            seq_.push_back([this] { fade_all(2, 2); });
            seq_.push_back([this] {
              free_effects();
              part_reset(3);
            });
            return run_seq();
          }
          return true;
        default:
          return false;
      }
    case 12:  // FUN_00425b50 / FUN_004260d0: 엔딩 (크레딧 STAFF.LST 145초, 사진 7장)
      switch (step_) {
        case 0:
          credits_load(4, "STAFF.LST", 0x23668);
          part_begin(0);
          bgm(0x18);
          timer_start(0);
          scene_t0_ = now_;
          order({0, 3, 4});
          clip(0, 0, 640, 480);
          pal_range(0x20, 0xD0, 0, 0, 0);
          pal_color(0xF3, 0xFF, 0xFF, 0xFF);
          pal_color(0xF4, 0, 0, 0);
          fade_all(0, 1);
          force_ = true;
          step_ = 1;
          break;
        case 1:
        case 3:
        case 5:
          if (!fading() && !timer_within(step_ == 1 ? 2000 : step_ == 3 ? 14000 : 24000)) {
            if (step_ == 1) set_image(0, 0x18, 0xD8, 0, 0, 0, 0x250, 0x30);
            else if (step_ == 3) set_image(0, 0x60, 0xC0, 1, 0, 0, 0x1C0, 0x60);
            else set_image(0, 0x78, 200, 2, 0, 0, 400, 0x40);
            pal_image(step_ / 2, 0x20, 0xD0);
            fade_all(0x10, 1);
            ++step_;
          }
          break;
        case 2:
        case 4:
        case 6:
          if (!fading() && !timer_within(step_ == 2 ? 10000 : step_ == 4 ? 20000 : 31000)) {
            fade_all(0x10, 2);
            ++step_;
          }
          break;
        case 7:
          if (!fading() && !timer_within(33000)) {
            scene_t0_ = now_;
            clear(0);
            pal_color(0xF3, 0xFF, 0xFF, 0xFF);
            pal_color(0xF4, 0, 0, 0);
            fade_all(0, 1);
            credits_start();
            step_ = 0xB;
          }
          break;
        case 100:
          if (!credit_scroll_ && !timer_within(180000)) {
            set_image(0, 0, 0x3C, 0x14, 0, 0, 640, 0x168);
            set_offset(3, 0, 0);
            set_image(3, 0, 0x136, 0x15, 0, 0, 640, 0xAA);
            move(3, -1, 0, 0xAA, 0, 0xAA, 4000, 0);
            move_start(3, true);
            pal_image(0x15, 10, 0x10);
            fade(10, 0x10, 0, 1);
            pal_image(0x14, 0x20, 0xD0);
            fade(0x20, 0xD0, 0x10, 1);
            step_ = 0x65;
          }
          break;
        case 0x65:
          if (!fading() && !moving(3) && !timer_within(200000)) {
            part_reset(0);
            credits_free();
            photo_ = 0;
            return false;
          }
          break;
        default:
          if (step_ >= 0xB && step_ < 100) {
            if (!photo_next(step_ - 0xB)) step_ = 100;
            else photo_ = 1;
          }
          break;
      }
      return true;
    default:
      // 장면 2·5는 이벤트에서 쓰지 않는다 (5는 원본도 끝나지 않음)
      return false;
  }
}

bool VisualPlayer2::photo_next(int i) {
  // FUN_00426010: 표 DAT_0044af98 (칸, 시작 초, x, y). 시각 전이거나 (첫 사진 뒤) 레이어 3이 움직이는 중이면
  // 기다리고, 칸 −1이면 끝. 아니면 가운데 ± (x, y)에서 반대쪽으로 17초 동안 옮기며 4초 페이드
  static constexpr int kPhoto[8][4] = {{11, 5, -120, -60}, {12, 25, -45, -90}, {13, 45, 45, -90}, {14, 65, 120, -60},
                                       {15, 85, 120, 60},  {16, 105, 45, 90},  {17, 125, -45, 90}, {-1, 0, 0, 0}};
  if (i < 0 || i > 7) return false;
  const int* e = kPhoto[i];
  if (part_before(e[1] * 1000)) return true;
  if (photo_ != 0 && moving(3)) return true;
  if (e[0] == -1) return false;
  zoom(3, e[0], 0x20, 0xD0, e[2] + 0x140, e[3] + 0xF0, 0x140 - e[2], 0xF0 - e[3], 17000, 4000);
  ++step_;
  return true;
}

}  // namespace ft
