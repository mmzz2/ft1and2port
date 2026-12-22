// 읽기 전용 FAT16 이미지 리더와 바이트 원본(Source).
//
// 가져오기(engine/core/import.h)가 DOSBox 하드디스크 이미지(image.img)에서 게임 폴더를 꺼낼 때 쓴다.
// 이미지 = MBR + FAT16 파티션 1개, 또는 파티션(부트 섹터)만. 롱 파일 이름(VFAT)을 읽는다.
#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace ft {

// 임의 위치를 읽을 수 있는 바이트 원본 (파일, 안드로이드에서는 SAF가 연 fd)
class Source {
 public:
  virtual ~Source() = default;
  virtual uint64_t size() const = 0;
  // off부터 n바이트. 끝을 넘거나 읽지 못하면 FormatError
  virtual void read(uint64_t off, void* buf, size_t n) = 0;
};

// 파일을 연다. 없으면 nullptr
std::unique_ptr<Source> open_file_source(const std::filesystem::path& path);
#ifndef _WIN32
// 열린 fd를 맡는다 (안드로이드 SAF의 ParcelFileDescriptor.detachFd). pread로 읽고, 다 쓰면 닫는다. 실패하면 nullptr
std::unique_ptr<Source> open_fd_source(int fd);
#endif

class FatImage {
 public:
  struct Entry {
    std::string path;  // 루트 기준 '/' 구분 (이미지에 적힌 대소문자 그대로)
    bool dir = false;
    uint32_t cluster = 0;
    uint32_t size = 0;
  };

  // FAT16이 아니거나 망가졌으면 FormatError
  explicit FatImage(Source& src);

  // 폴더 안 항목 (하위 폴더까지). dir = "" 이면 루트. 이름은 대소문자 무시로 찾는다. 없으면 FormatError
  std::vector<Entry> walk(const std::string& dir) const;
  // 한 폴더의 항목만 (하위 폴더로 내려가지 않음)
  std::vector<Entry> list(const std::string& dir) const;

  // 파일 내용을 조각으로 넘긴다 (연속한 클러스터는 한 번에 읽음)
  void read(const Entry& e, const std::function<void(const uint8_t*, size_t)>& sink) const;

 private:
  std::vector<uint8_t> read_chain(uint32_t cluster) const;
  std::vector<Entry> parse_dir(const std::vector<uint8_t>& raw, const std::string& prefix) const;
  std::vector<uint8_t> dir_raw(const std::string& dir) const;
  uint32_t next(uint32_t c) const;

  Source& src_;
  uint64_t fat_off_ = 0, root_off_ = 0, data_off_ = 0;
  uint32_t cluster_bytes_ = 0, root_entries_ = 0, clusters_ = 0;
  std::vector<uint8_t> fat_;
};

}  // namespace ft
