#include "game/apd.h"

#include <algorithm>

#include <cctype>
#include <cstring>

namespace ft {

namespace {
constexpr size_t kHeader = 16;
constexpr size_t kBmpName = 256;
constexpr size_t kFrame = 20;
constexpr size_t kAnim = 36;

bool iequals(const std::string& a, const std::string& b) {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); ++i)
    if (std::toupper(static_cast<unsigned char>(a[i])) != std::toupper(static_cast<unsigned char>(b[i])))
      return false;
  return true;
}
}  // namespace

ApdData ApdData::parse(const Bytes& d) {
  need(d, 0, kHeader, "APD 헤더");
  ApdData a;
  size_t pose_size, max_parts;
  if (std::memcmp(d.data(), "3DPA", 4) == 0) {
    a.version = 3;
    pose_size = 520;
    max_parts = 256;
  } else if (std::memcmp(d.data(), "2DPA", 4) == 0) {
    a.version = 2;
    pose_size = 72;
    max_parts = 32;
  } else {
    throw FormatError("APD 매직이 아님");
  }
  const int nb = rd_u16(d, 8), nf = rd_u16(d, 10), np = rd_u16(d, 12), na = rd_u16(d, 14);
  size_t o = kHeader;
  for (int i = 0; i < nb; ++i) a.bmp_names.push_back(rd_cstr(d, o + kBmpName * i, kBmpName));
  o += kBmpName * nb;
  for (int i = 0; i < nf; ++i) {
    const size_t p = o + kFrame * i;
    need(d, p, kFrame, "APD 프레임");
    ApdFrame f;
    f.bmp = d[p];
    f.key = d[p + 1];
    f.x = rd_i16(d, p + 2);
    f.y = rd_i16(d, p + 4);
    f.w = rd_i16(d, p + 6);
    f.h = rd_i16(d, p + 8);
    f.ox = rd_i16(d, p + 10);
    f.oy = rd_i16(d, p + 12);
    f.ox_flip = static_cast<int16_t>(-(f.ox + f.w));
    f.oy_flip = static_cast<int16_t>(-(f.oy + f.h));
    a.frames.push_back(f);
  }
  o += kFrame * nf;
  for (int i = 0; i < np; ++i) {
    const size_t p = o + pose_size * i;
    need(d, p, pose_size, "APD 포즈");
    ApdPose ps;
    ps.y_shift = rd_i16(d, p + 4);
    const size_t n = rd_u16(d, p + 6);
    if (n > max_parts) throw FormatError("APD 포즈 파트 수 초과");
    for (size_t k = 0; k < n; ++k) ps.frames.push_back(rd_u16(d, p + 8 + 2 * k));
    a.poses.push_back(std::move(ps));
  }
  o += pose_size * np;
  const size_t text = o + kAnim * na;
  for (int i = 0; i < na; ++i) {
    const size_t p = o + kAnim * i;
    ApdAnim an;
    an.name = rd_cstr(d, p, 32);
    const size_t start = rd_u16(d, p + 32), len = rd_u16(d, p + 34);
    need(d, text + start, len, "APD 애니메이션 텍스트");
    size_t n = 0;
    while (n < len && d[text + start + n] != 0) ++n;  // 원본 FUN_00445335: NUL 또는 길이까지
    an.script.assign(reinterpret_cast<const char*>(d.data() + text + start), n);
    a.anims.push_back(std::move(an));
  }
  return a;
}

int ApdData::find_anim(const std::string& name) const {
  for (size_t i = 0; i < anims.size(); ++i)
    if (iequals(anims[i].name, name)) return static_cast<int>(i);
  return -1;
}

SpriteSheet SpriteSheet::load(const GameFS& fs, const std::string& apd_name, PaletteSlot slot) {
  SpriteSheet s = load(fs, apd_name, std::vector<PaletteMove>{{slot.dst, 10, slot.count}});
  s.slot_ = slot;
  return s;
}

SpriteSheet SpriteSheet::load(const GameFS& fs, const std::string& apd_name,
                              const std::vector<PaletteMove>& moves) {
  SpriteSheet s;
  if (!moves.empty()) s.slot_ = PaletteSlot{moves.front().dst, moves.front().count};
  s.apd_ = ApdData::parse(fs.read_required("sprite/" + apd_name));
  // FUN_0040a8df: 파일 이름이 'z'로 끝나는 BMP(잔상용)는 로더 콜백 대신 FUN_0040a9f8 (10부터 16색을 0xD0으로,
  // 목표 팔레트 0xD0~0xDF)
  static const std::vector<PaletteMove> kZMoves{{0xD0, 10, 0x10}};
  std::vector<bool> zimg;
  for (const auto& name : s.apd_.bmp_names) {
    const size_t dot = name.rfind('.');
    const bool z = dot != std::string::npos && dot > 0 && (name[dot - 1] == 'z' || name[dot - 1] == 'Z');
    zimg.push_back(z);
    auto data = fs.read("sprite/" + name);
    IndexedImage img;
    if (data) {
      img = load_bmp(*data);
      for (const auto& m : z ? kZMoves : moves) relocate_palette(img, m.dst, m.src, m.count);
      if (z) {
        s.z_palette_ = img.palette;
        s.has_z_ = true;
      } else {
        s.palette_ = img.palette;
      }
    }
    s.images_.push_back(std::move(img));
  }
  for (const auto& f : s.apd_.frames) {
    int k = f.key;
    const bool z = f.bmp < zimg.size() && zimg[f.bmp];
    for (const auto& m : z ? kZMoves : moves) {  // 픽셀과 같은 규칙으로 재배치된 인덱스로
      if (k >= m.src && k < m.src + m.count) k = k - m.src + m.dst;
    }
    s.keys_.push_back(k);
  }
  return s;
}

Rect SpriteSheet::draw_pose(Surface8& dst, int pose, int flip, int x, int y, int level) const {
  static constexpr uint16_t kMask[9] = {0, 0x8020, 0xA0A0, 0xA4A4, 0xA5A5, 0xADAD, 0xAFAF, 0xEFBF, 0xFFFF};
  Rect box{};
  if (level >= 8) return box;  // FUN_0040e127: 단계 8은 그리지 않음
  const uint16_t mask = kMask[level < 0 ? 0 : level];
  if (pose < 0 || pose >= static_cast<int>(apd_.poses.size())) return box;
  const ApdPose& p = apd_.poses[pose];
  y -= p.y_shift;
  int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
  bool any = false;
  for (uint16_t fi : p.frames) {
    if (fi >= apd_.frames.size()) continue;
    const ApdFrame& f = apd_.frames[fi];
    if (f.bmp >= images_.size()) continue;
    const Surface8& src = images_[f.bmp].pixels;
    const int ox = (flip & 1) ? f.ox_flip : f.ox;
    const int oy = (flip & 2) ? f.oy_flip : f.oy;
    dst.blit_flip_dither(src, Rect{f.x, f.y, f.w, f.h}, x + ox, y + oy, keys_[fi], flip, mask);
    const int fx0 = x + ox, fy0 = y + oy, fx1 = fx0 + f.w, fy1 = fy0 + f.h;
    if (!any) {
      x0 = fx0; y0 = fy0; x1 = fx1; y1 = fy1;
      any = true;
    } else {
      x0 = std::min(x0, fx0); y0 = std::min(y0, fy0); x1 = std::max(x1, fx1); y1 = std::max(y1, fy1);
    }
  }
  if (any) box = Rect{x0, y0, x1 - x0, y1 - y0};
  return box;
}

}  // namespace ft
