#include "core/pe.h"

#include <algorithm>
#include <iterator>

namespace ft {

namespace {
#include "core/cp949_table.inc"
}  // namespace

PeImage::PeImage(Bytes data) : d_(std::move(data)) {
  if (d_.size() < 0x40 || d_[0] != 'M' || d_[1] != 'Z') throw FormatError("exe: MZ 머리가 없음");
  const uint32_t pe = rd_u32(d_, 0x3C);
  if (rd_u32(d_, pe) != 0x00004550) throw FormatError("exe: PE 머리가 없음");
  const uint16_t nsec = rd_u16(d_, pe + 6);
  const uint16_t opt_size = rd_u16(d_, pe + 20);
  const size_t opt = pe + 24;
  if (rd_u16(d_, opt) != 0x10B) throw FormatError("exe: 32비트 PE가 아님");
  base_ = rd_u32(d_, opt + 28);
  const uint32_t ndirs = rd_u32(d_, opt + 92);
  if (ndirs > 2) {
    rsrc_rva_ = rd_u32(d_, opt + 96 + 2 * 8);
    rsrc_size_ = rd_u32(d_, opt + 96 + 2 * 8 + 4);
  }
  const size_t sec = opt + opt_size;
  for (uint16_t i = 0; i < nsec; ++i) {
    const size_t s = sec + i * 40u;
    sections_.push_back({rd_u32(d_, s + 12), rd_u32(d_, s + 8), rd_u32(d_, s + 20), rd_u32(d_, s + 16)});
  }
}

const uint8_t* PeImage::at_rva(uint32_t rva, size_t n) const {
  for (const Section& s : sections_) {
    const uint32_t size = std::max(s.vsize, s.rsize);
    if (rva < s.va || rva - s.va >= size) continue;
    const uint64_t off = static_cast<uint64_t>(s.raw) + (rva - s.va);
    if (rva - s.va + n > s.rsize || off + n > d_.size()) return nullptr;
    return d_.data() + off;
  }
  return nullptr;
}

const uint8_t* PeImage::at_va(uint32_t va, size_t n) const {
  if (va < base_) return nullptr;
  return at_rva(va - base_, n);
}

std::optional<std::pair<const uint8_t*, size_t>> PeImage::resource(int type, int id) const {
  if (rsrc_rva_ == 0) return std::nullopt;
  const uint8_t* root = at_rva(rsrc_rva_, rsrc_size_);
  if (!root) return std::nullopt;
  auto u16 = [&](uint32_t off) -> uint32_t {
    if (off + 2 > rsrc_size_) throw FormatError("exe: 리소스가 잘림");
    return static_cast<uint32_t>(root[off] | (root[off + 1] << 8));
  };
  auto u32 = [&](uint32_t off) -> uint32_t { return u16(off) | (u16(off + 2) << 16); };
  // 디렉터리 off에서 번호 id의 항목 (id < 0이면 첫 항목). 값: 하위 디렉터리 또는 데이터 항목의 오프셋
  auto find = [&](uint32_t dir, int want) -> std::optional<uint32_t> {
    const uint32_t named = u16(dir + 12), ids = u16(dir + 14);
    for (uint32_t i = 0; i < named + ids; ++i) {
      const uint32_t e = dir + 16 + i * 8;
      const uint32_t name = u32(e), off = u32(e + 4);
      if (want < 0 || (!(name & 0x80000000u) && static_cast<int>(name) == want)) return off;
    }
    return std::nullopt;
  };
  const auto t = find(0, type);
  if (!t || !(*t & 0x80000000u)) return std::nullopt;
  const auto n = find(*t & 0x7FFFFFFFu, id);
  if (!n || !(*n & 0x80000000u)) return std::nullopt;
  const auto l = find(*n & 0x7FFFFFFFu, -1);
  if (!l || (*l & 0x80000000u)) return std::nullopt;
  const uint32_t rva = u32(*l), size = u32(*l + 4);
  const uint8_t* p = at_rva(rva, size);
  if (!p) return std::nullopt;
  return std::make_pair(p, static_cast<size_t>(size));
}

std::string utf16_to_cp949(const uint16_t* s, size_t n) {
  std::string out;
  for (size_t i = 0; i < n; ++i) {
    const uint16_t c = s[i];
    if (c < 0x80) {
      out.push_back(static_cast<char>(c));
      continue;
    }
    const uint16_t* end = std::end(kCp949Uni);
    const uint16_t* it = std::lower_bound(std::begin(kCp949Uni), end, c);
    if (it == end || *it != c) {
      out.push_back('?');
      continue;
    }
    const uint16_t code = kCp949Code[it - std::begin(kCp949Uni)];
    out.push_back(static_cast<char>(code >> 8));
    out.push_back(static_cast<char>(code & 0xFF));
  }
  return out;
}

uint16_t cp949_to_unicode(uint16_t code) {
  if (code < 0x80) return code;
  // 표는 유니코드 차례라 거꾸로 찾을 표를 한 번 만든다 (CP949 코드 하나에 글자 하나: 겹치는 것 없음)
  static const std::vector<std::pair<uint16_t, uint16_t>> rev = [] {
    std::vector<std::pair<uint16_t, uint16_t>> r;
    r.reserve(std::size(kCp949Code));
    for (size_t i = 0; i < std::size(kCp949Code); ++i) r.emplace_back(kCp949Code[i], kCp949Uni[i]);
    std::sort(r.begin(), r.end());
    return r;
  }();
  const auto it = std::lower_bound(rev.begin(), rev.end(), std::make_pair(code, uint16_t{0}));
  return it != rev.end() && it->first == code ? it->second : 0;
}

std::string utf8_to_cp949(const std::string& s) {
  std::vector<uint16_t> w;
  for (size_t i = 0; i < s.size();) {
    const auto c = static_cast<unsigned char>(s[i]);
    uint32_t cp = '?';
    size_t n = 1;
    if (c < 0x80) {
      cp = c;
    } else if ((c & 0xE0) == 0xC0 && i + 1 < s.size()) {
      cp = ((c & 0x1Fu) << 6) | (static_cast<unsigned char>(s[i + 1]) & 0x3Fu);
      n = 2;
    } else if ((c & 0xF0) == 0xE0 && i + 2 < s.size()) {
      cp = ((c & 0x0Fu) << 12) | ((static_cast<unsigned char>(s[i + 1]) & 0x3Fu) << 6) |
           (static_cast<unsigned char>(s[i + 2]) & 0x3Fu);
      n = 3;
    } else if ((c & 0xF8) == 0xF0) {
      n = 4;
    }
    w.push_back(cp < 0x10000 ? static_cast<uint16_t>(cp) : uint16_t{'?'});
    i += n;
  }
  return utf16_to_cp949(w.data(), w.size());
}

}  // namespace ft
