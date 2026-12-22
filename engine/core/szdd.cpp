#include "core/szdd.h"

#include <array>

namespace ft::szdd {

namespace {
constexpr uint8_t kMagic[8] = {'S', 'Z', 'D', 'D', 0x88, 0xF0, 0x27, 0x33};
constexpr size_t kHeader = 14;
constexpr size_t kWindow = 4096;
}  // namespace

bool is_szdd(const Bytes& data) {
  return data.size() >= 8 && std::memcmp(data.data(), kMagic, 8) == 0;
}

Bytes decompress(const Bytes& data) {
  if (data.size() < kHeader || !is_szdd(data)) throw FormatError("SZDD 헤더가 아님");
  if (data[8] != 'A') throw FormatError("지원하지 않는 SZDD 압축 모드");
  const uint32_t expected = rd_u32(data, 10);

  std::array<uint8_t, kWindow> window;
  window.fill(' ');
  size_t wpos = kWindow - 16;
  Bytes out;
  out.reserve(expected);

  size_t i = kHeader;
  const size_t n = data.size();
  while (i < n) {
    const uint8_t control = data[i++];
    for (int bit = 0; bit < 8 && i < n; ++bit) {
      if (control & (1u << bit)) {
        const uint8_t b = data[i++];
        out.push_back(b);
        window[wpos] = b;
        wpos = (wpos + 1) & (kWindow - 1);
      } else {
        if (i + 1 >= n) {  // 끝에 남은 반쪽 참조는 무시 (LZ32와 같음)
          i = n;
          break;
        }
        const uint8_t b0 = data[i], b1 = data[i + 1];
        i += 2;
        size_t mpos = b0 | ((b1 & 0xF0u) << 4);
        const int mlen = (b1 & 0x0F) + 3;
        for (int k = 0; k < mlen; ++k) {
          const uint8_t b = window[mpos];
          mpos = (mpos + 1) & (kWindow - 1);
          out.push_back(b);
          window[wpos] = b;
          wpos = (wpos + 1) & (kWindow - 1);
        }
      }
    }
  }
  if (out.size() > expected) out.resize(expected);
  if (out.size() != expected) throw FormatError("SZDD 크기 불일치");
  return out;
}

Bytes load(Bytes data) { return is_szdd(data) ? decompress(data) : data; }

}  // namespace ft::szdd
