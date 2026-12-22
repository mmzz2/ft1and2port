// 리틀엔디언 바이트 읽기 도우미.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

namespace ft {

using Bytes = std::vector<uint8_t>;

struct FormatError : std::runtime_error {
  using std::runtime_error::runtime_error;
};

inline void need(const Bytes& b, size_t off, size_t n, const char* what) {
  if (off > b.size() || n > b.size() - off) throw FormatError(std::string(what) + ": 데이터가 잘림");
}

inline uint16_t rd_u16(const Bytes& b, size_t off) {
  need(b, off, 2, "u16");
  return static_cast<uint16_t>(b[off] | (b[off + 1] << 8));
}
inline int16_t rd_i16(const Bytes& b, size_t off) { return static_cast<int16_t>(rd_u16(b, off)); }
inline uint32_t rd_u32(const Bytes& b, size_t off) {
  need(b, off, 4, "u32");
  return static_cast<uint32_t>(b[off]) | (static_cast<uint32_t>(b[off + 1]) << 8) |
         (static_cast<uint32_t>(b[off + 2]) << 16) | (static_cast<uint32_t>(b[off + 3]) << 24);
}
inline int32_t rd_i32(const Bytes& b, size_t off) { return static_cast<int32_t>(rd_u32(b, off)); }

// NUL로 끝나는 고정 길이 문자열 (원본 인코딩 그대로, CP949)
inline std::string rd_cstr(const Bytes& b, size_t off, size_t max_len) {
  need(b, off, max_len, "cstr");
  size_t n = 0;
  while (n < max_len && b[off + n] != 0) ++n;
  return std::string(reinterpret_cast<const char*>(b.data() + off), n);
}

}  // namespace ft
