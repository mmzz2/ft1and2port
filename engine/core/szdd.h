// SZDD (LZ32) 압축 해제. 형식: docs/formats/SZDD.md
#pragma once

#include "core/bytes.h"

namespace ft::szdd {

bool is_szdd(const Bytes& data);

// SZDD면 풀어서, 아니면 그대로 돌려준다 (원본 LZOpenFile/LZRead 동작).
Bytes load(Bytes data);

// SZDD 데이터를 푼다. 크기가 헤더와 다르면 FormatError.
Bytes decompress(const Bytes& data);

}  // namespace ft::szdd
