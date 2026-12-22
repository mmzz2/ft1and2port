// 원본 게임 폴더에서 리소스를 찾는 파일 시스템.
//
// 원본(Windows) 규칙을 따른다:
//  - 경로 대소문자 무시
//  - 각 경로 성분 끝의 '.' 무시 (예: APD 안의 "Charm.bmp.")
//  - '\\'와 '/' 모두 구분자
//  - SZDD 압축 파일은 자동으로 푼다 (LZ32)
#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>

#include "core/bytes.h"

namespace ft {

class GameFS {
 public:
  explicit GameFS(const std::filesystem::path& root);
  // 덧씌울 폴더 (패치): 같은 경로는 이 폴더의 파일을 읽는다 (예: ft1-voice-patch의 Data·Wave). 반환: 더한 파일 수
  // prefix: 폴더 안 파일을 이 경로 아래에 있는 것으로 본다 (예: 가져온 FT1의 EvntN → "Data")
  size_t add_overlay(const std::filesystem::path& dir, std::string_view prefix = {});

  bool exists(std::string_view rel) const;
  // 압축을 푼 내용. 없으면 nullopt.
  std::optional<Bytes> read(std::string_view rel) const;
  // 없으면 FormatError.
  Bytes read_required(std::string_view rel) const;
  // 실제 파일 경로 (압축을 풀지 않고 스트리밍할 때). 없으면 nullopt
  std::optional<std::filesystem::path> locate(std::string_view rel) const;

  const std::filesystem::path& root() const { return root_; }
  size_t file_count() const { return index_.size(); }

  static std::string normalize(std::string_view rel);

 private:
  std::filesystem::path root_;
  std::unordered_map<std::string, std::filesystem::path> index_;
};

}  // namespace ft
