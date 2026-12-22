// 마법 애니메이션 공통 계산 (FT1 event_magic.cpp, FT2 event_magic_ft2.cpp)
#pragma once
#include <cstdint>
#include <cstdlib>

namespace ft::magic {
inline int ftol(double v) { return static_cast<int>(v); }  // __ftol: 0 방향 절사
inline bool large_race(int race) { return race == 0x42 || race == 0x47 || race == 0x48; }

// DAT_00453b60: 중심에서의 상대 칸 순서 (거리 0, 1, 2, 3 고리). 각 고리는 (−1, d−1)에서 시작해 반시계로
inline int ring_index(int dx, int dy) {
  if (dx == 0 && dy == 0) return 0;
  static const int kStep[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
  int idx = 1;
  for (int d = 1; d < 64; ++d) {
    int x = 0, y = d;
    for (const auto& s : kStep)
      for (int k = 0; k < d; ++k) {
        x += s[0];
        y += s[1];
        if (x == dx && y == dy) return idx;
        ++idx;
      }
  }
  return idx;
}

// DAT_004524c0: sin(k°) × 65536 (k = 0..90, 90번은 0)
inline const uint16_t kSin[91] = {
    0, 1143, 2287, 3429, 4571, 5711, 6850, 7986, 9120, 10252, 11380, 12504,
    13625, 14742, 15854, 16961, 18064, 19160, 20251, 21336, 22414, 23486, 24550, 25606,
    26655, 27696, 28729, 29752, 30767, 31772, 32768, 33753, 34728, 35693, 36647, 37589,
    38521, 39440, 40347, 41243, 42125, 42995, 43852, 44695, 45525, 46340, 47142, 47929,
    48702, 49460, 50203, 50931, 51643, 52339, 53019, 53683, 54331, 54963, 55577, 56175,
    56755, 57319, 57864, 58393, 58903, 59395, 59870, 60326, 60763, 61183, 61583, 61965,
    62328, 62672, 62997, 63302, 63589, 63856, 64103, 64331, 64540, 64729, 64898, 65047,
    65176, 65286, 65376, 65446, 65496, 65526, 0,
};
inline int tmul(uint16_t t, int r) {
  return static_cast<int32_t>(static_cast<uint32_t>(t) * static_cast<uint32_t>(r)) >> 16;
}
// FUN_00408858: r × sin(a°)
inline int fsin(int r, int a) {
  while (a < 0) a += 360;
  while (a > 359) a -= 360;
  if (a == 90) return r;
  if (a < 181) return tmul(kSin[90 - std::abs(a - 90)], r);
  if (a == 270) return -r;
  return -tmul(kSin[90 - std::abs(a - 270)], r);
}
// FUN_0040891c: r × cos(a°)
inline int fcos(int r, int a) {
  while (a < -90) a += 360;
  while (a > 269) a -= 360;
  if (a == 0) return r;
  if (a < 91) return tmul(kSin[90 - std::abs(a)], r);
  if (a == 180) return -r;
  return -tmul(kSin[90 - std::abs(a - 180)], r);
}

}  // namespace ft::magic
