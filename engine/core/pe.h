// 원본 Ft.exe(PE, 32비트) 읽기: 가상 주소의 바이트와 리소스(대화상자·메뉴).
//
// 공개 배포판은 exe에서 옮긴 글·대화상자를 엔진에 넣지 않고 사용자의 Ft.exe에서 읽는다
// (docs/PUBLIC_DIST_PLAN.md 4절). 리소스의 글은 UTF-16이라 엔진 글꼴이 쓰는 CP949로 바꾼다.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/bytes.h"

namespace ft {

class PeImage {
 public:
  // PE가 아니거나 망가졌으면 FormatError
  explicit PeImage(Bytes data);

  uint32_t image_base() const { return base_; }
  // 가상 주소 va부터 n바이트 (파일에 있는 부분만). 범위 밖이면 nullptr
  const uint8_t* at_va(uint32_t va, size_t n) const;
  // 리소스 (형식 번호, 이름 번호)의 첫 언어 데이터. 없으면 nullopt
  std::optional<std::pair<const uint8_t*, size_t>> resource(int type, int id) const;

 private:
  const uint8_t* at_rva(uint32_t rva, size_t n) const;

  struct Section {
    uint32_t va, vsize, raw, rsize;
  };
  Bytes d_;
  uint32_t base_ = 0;
  uint32_t rsrc_rva_ = 0, rsrc_size_ = 0;
  std::vector<Section> sections_;
};

// UTF-16 → CP949 (모르는 글자는 '?')
std::string utf16_to_cp949(const uint16_t* s, size_t n);
// CP949 코드(ASCII 1바이트 또는 앞 바이트 << 8 | 뒤 바이트) → UTF-16. 표에 없으면 0 (Windows 949 변환과 같음)
uint16_t cp949_to_unicode(uint16_t code);
// UTF-8 → CP949 (엔진이 그리는 글: 가져오기 화면 등)
std::string utf8_to_cp949(const std::string& s);

}  // namespace ft
