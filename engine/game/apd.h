// APD 스프라이트 정의와 스프라이트 시트. 형식: docs/formats/APD.md
// 원본 로더: FUN_0040a099 (프레임 FUN_0040aa2b, 포즈 FUN_0040abf9), 그리기 FUN_0040e92f (FT1)
#pragma once

#include <string>
#include <vector>

#include "core/bmp.h"
#include "core/gamefs.h"
#include "core/surface.h"

namespace ft {

struct ApdFrame {
  uint8_t bmp = 0;
  uint8_t key = 0;  // 투명 팔레트 인덱스 (재배치 전 값)
  int16_t x = 0, y = 0, w = 0, h = 0;
  int16_t ox = 0, oy = 0;
  int16_t ox_flip = 0, oy_flip = 0;  // 원본 로더가 계산: -(ox + w), -(oy + h)
};

struct ApdPose {
  int16_t y_shift = 0;  // 그릴 때 y에서 뺌 (포즈 블록 +4)
  std::vector<uint16_t> frames;
};

struct ApdAnim {
  std::string name;
  std::string script;  // NUL 이전까지
};

struct ApdData {
  int version = 3;  // 3DPA = 3, 2DPA = 2
  std::vector<std::string> bmp_names;
  std::vector<ApdFrame> frames;
  std::vector<ApdPose> poses;
  std::vector<ApdAnim> anims;

  static ApdData parse(const Bytes& data);
  int find_anim(const std::string& name) const;  // 대소문자 무시, 없으면 -1
};

// 팔레트 슬롯: BMP 팔레트 10..10+count-1을 dst..로 재배치 (원본 로더 콜백)
struct PaletteSlot {
  int dst = 0x90;
  int count = 0x40;
};
constexpr PaletteSlot kSlotCharacter{0x90, 0x40};  // 일반 캐릭터 (FUN_0043e228, FUN_0043499e)
constexpr PaletteSlot kSlotLarge{0x20, 0x70};      // 대형 캐릭터·ID 1000~3999 오브젝트
constexpr PaletteSlot kSlotEffect{0xD0, 0x20};     // ID 4000 이상 오브젝트

// 팔레트 재배치 한 번: BMP 팔레트 src..src+count-1을 dst..로 (FUN_004081f0)
struct PaletteMove {
  int dst = 0, src = 10, count = 0;
};

class SpriteSheet {
 public:
  // APD와 BMP를 읽는다. 없는 BMP는 빈 이미지로 둔다 (원본에서도 그려지지 않음).
  static SpriteSheet load(const GameFS& fs, const std::string& apd_name, PaletteSlot slot);
  // 재배치를 순서대로 여러 번 하는 로더 콜백 (예: system.apd의 FUN_00440306)
  static SpriteSheet load(const GameFS& fs, const std::string& apd_name, const std::vector<PaletteMove>& moves);

  const ApdData& apd() const { return apd_; }
  // 이 시트가 정하는 화면 팔레트 구간 (재배치된 마지막 BMP 기준)
  const Palette& palette() const { return palette_; }
  PaletteSlot slot() const { return slot_; }
  // 'z' BMP의 팔레트 (0xD0~0xDF, FUN_0040a9f8). 없으면 has_z() = false
  bool has_z() const { return has_z_; }
  const Palette& z_palette() const { return z_palette_; }

  // 포즈를 그린다. (x, y)는 스프라이트 기준점, flip 비트0 좌우·비트1 상하 (FUN_0040e127/FUN_0040e92f)
  // 반환: 그린 프레임들을 합친 사각형 (잘리기 전, 대상 좌표). 원본 인스턴스 +0 RECT
  // level: 투명도 단계 0~8 (FUN_0040e127). 0 = 그대로, 8 = 그리지 않음, 1~7 = 디더링 (DAT_004527F0 마스크)
  Rect draw_pose(Surface8& dst, int pose, int flip, int x, int y, int level = 0) const;

 private:
  ApdData apd_;
  std::vector<IndexedImage> images_;
  std::vector<int> keys_;  // 프레임별 재배치된 color key
  Palette palette_{};
  Palette z_palette_{};
  bool has_z_ = false;
  PaletteSlot slot_{};
};

}  // namespace ft
