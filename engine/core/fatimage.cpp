#include "core/fatimage.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#ifndef _WIN32
#include <sys/stat.h>
#include <unistd.h>
#endif

#include "core/bytes.h"

namespace ft {

namespace {

class FileSource : public Source {
 public:
  FileSource(std::FILE* f, uint64_t size) : f_(f), size_(size) {}
  ~FileSource() override { std::fclose(f_); }
  uint64_t size() const override { return size_; }
  void read(uint64_t off, void* buf, size_t n) override {
    if (off > size_ || n > size_ - off) throw FormatError("이미지: 파일 끝을 넘어 읽음");
#ifdef _WIN32
    const int r = _fseeki64(f_, static_cast<long long>(off), SEEK_SET);
#else
    const int r = fseeko(f_, static_cast<off_t>(off), SEEK_SET);
#endif
    if (r != 0 || std::fread(buf, 1, n, f_) != n) throw FormatError("이미지: 읽기 실패");
  }

 private:
  std::FILE* f_;
  uint64_t size_;
};

uint16_t u16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }
uint32_t u32(const uint8_t* p) {
  return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) | (static_cast<uint32_t>(p[2]) << 16) |
         (static_cast<uint32_t>(p[3]) << 24);
}

void put_utf8(std::string& s, uint32_t c) {
  if (c < 0x80) {
    s += static_cast<char>(c);
  } else if (c < 0x800) {
    s += static_cast<char>(0xC0 | (c >> 6));
    s += static_cast<char>(0x80 | (c & 0x3F));
  } else if (c < 0x10000) {
    s += static_cast<char>(0xE0 | (c >> 12));
    s += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
    s += static_cast<char>(0x80 | (c & 0x3F));
  } else {
    s += static_cast<char>(0xF0 | (c >> 18));
    s += static_cast<char>(0x80 | ((c >> 12) & 0x3F));
    s += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
    s += static_cast<char>(0x80 | (c & 0x3F));
  }
}

std::string utf16_to_utf8(const std::vector<uint16_t>& w) {
  std::string s;
  for (size_t i = 0; i < w.size(); ++i) {
    uint32_t c = w[i];
    if (c >= 0xD800 && c < 0xDC00 && i + 1 < w.size() && w[i + 1] >= 0xDC00 && w[i + 1] < 0xE000) {
      c = 0x10000 + ((c - 0xD800) << 10) + (w[i + 1] - 0xDC00);
      ++i;
    }
    put_utf8(s, c);
  }
  return s;
}

bool iequal(const std::string& a, const std::string& b) {
  return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) {
           return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y));
         });
}

uint8_t lfn_checksum(const uint8_t* short_name) {
  uint8_t sum = 0;
  for (int i = 0; i < 11; ++i) sum = static_cast<uint8_t>(((sum & 1) << 7) + (sum >> 1) + short_name[i]);
  return sum;
}

}  // namespace

std::unique_ptr<Source> open_file_source(const std::filesystem::path& path) {
  std::error_code ec;
  const uint64_t size = std::filesystem::file_size(path, ec);
  if (ec) return nullptr;
#ifdef _WIN32
  std::FILE* f = _wfopen(path.c_str(), L"rb");
#else
  std::FILE* f = std::fopen(path.c_str(), "rb");
#endif
  if (!f) return nullptr;
  return std::make_unique<FileSource>(f, size);
}

#ifndef _WIN32
namespace {
class FdSource : public Source {
 public:
  FdSource(int fd, uint64_t size) : fd_(fd), size_(size) {}
  ~FdSource() override { ::close(fd_); }
  uint64_t size() const override { return size_; }
  void read(uint64_t off, void* buf, size_t n) override {
    if (off > size_ || n > size_ - off) throw FormatError("이미지: 파일 끝을 넘어 읽음");
    auto* p = static_cast<uint8_t*>(buf);
    while (n) {
      const ssize_t r = ::pread(fd_, p, n, static_cast<off_t>(off));
      if (r <= 0) throw FormatError("이미지: 읽기 실패");
      p += r;
      off += static_cast<uint64_t>(r);
      n -= static_cast<size_t>(r);
    }
  }

 private:
  int fd_;
  uint64_t size_;
};
}  // namespace

std::unique_ptr<Source> open_fd_source(int fd) {
  struct stat st {};
  if (fd < 0) return nullptr;
  if (::fstat(fd, &st) != 0) {
    ::close(fd);
    return nullptr;
  }
  return std::make_unique<FdSource>(fd, static_cast<uint64_t>(st.st_size));
}
#endif

FatImage::FatImage(Source& src) : src_(src) {
  uint8_t s0[512];
  src_.read(0, s0, sizeof s0);
  if (s0[510] != 0x55 || s0[511] != 0xAA) throw FormatError("이미지: 디스크 서명(55AA)이 없음");
  uint64_t base = 0;
  if (std::memcmp(s0 + 0x36, "FAT", 3) != 0) {
    // MBR: FAT16 파티션 (형식 04, 06, 0E) 중 첫 번째
    for (int i = 0; i < 4 && base == 0; ++i) {
      const uint8_t* e = s0 + 446 + i * 16;
      if (e[4] == 0x04 || e[4] == 0x06 || e[4] == 0x0E) base = static_cast<uint64_t>(u32(e + 8)) * 512;
    }
    if (base == 0) throw FormatError("이미지: FAT16 파티션이 없음");
  }
  uint8_t bs[512];
  src_.read(base, bs, sizeof bs);
  const uint32_t bps = u16(bs + 11), spc = bs[13], rsv = u16(bs + 14), nfat = bs[16];
  root_entries_ = u16(bs + 17);
  const uint32_t fat_sectors = u16(bs + 22);
  uint32_t total = u16(bs + 19);
  if (total == 0) total = u32(bs + 32);
  if (bps == 0 || bps % 512 != 0 || spc == 0 || nfat == 0 || fat_sectors == 0 || root_entries_ == 0)
    throw FormatError("이미지: FAT 부트 섹터가 올바르지 않음 (FAT16만 지원)");
  cluster_bytes_ = bps * spc;
  fat_off_ = base + static_cast<uint64_t>(rsv) * bps;
  root_off_ = fat_off_ + static_cast<uint64_t>(nfat) * fat_sectors * bps;
  data_off_ = root_off_ + static_cast<uint64_t>(root_entries_) * 32;
  const uint64_t meta = rsv + static_cast<uint64_t>(nfat) * fat_sectors + (root_entries_ * 32 + bps - 1) / bps;
  if (total <= meta) throw FormatError("이미지: FAT 크기가 올바르지 않음");
  clusters_ = static_cast<uint32_t>((total - meta) / spc);
  if (clusters_ < 4085 || clusters_ >= 65525) throw FormatError("이미지: FAT16이 아님 (FAT12/FAT32는 지원하지 않음)");
  fat_.resize(static_cast<size_t>(fat_sectors) * bps);
  src_.read(fat_off_, fat_.data(), fat_.size());
}

uint32_t FatImage::next(uint32_t c) const {
  if (static_cast<size_t>(c) * 2 + 2 > fat_.size()) throw FormatError("이미지: FAT 항목 범위 밖");
  return u16(fat_.data() + c * 2);
}

std::vector<uint8_t> FatImage::read_chain(uint32_t c) const {
  std::vector<uint8_t> out;
  uint32_t guard = 0;
  while (c >= 2 && c < 0xFFF8) {
    if (c >= clusters_ + 2 || ++guard > clusters_) throw FormatError("이미지: 클러스터 사슬이 망가짐");
    const size_t at = out.size();
    out.resize(at + cluster_bytes_);
    src_.read(data_off_ + static_cast<uint64_t>(c - 2) * cluster_bytes_, out.data() + at, cluster_bytes_);
    c = next(c);
  }
  return out;
}

std::vector<FatImage::Entry> FatImage::parse_dir(const std::vector<uint8_t>& raw, const std::string& prefix) const {
  std::vector<Entry> out;
  std::vector<uint16_t> lfn;
  int lfn_sum = -1;
  for (size_t i = 0; i + 32 <= raw.size(); i += 32) {
    const uint8_t* e = raw.data() + i;
    if (e[0] == 0) break;
    if (e[0] == 0xE5) {
      lfn.clear();
      continue;
    }
    if (e[11] == 0x0F) {  // 롱 파일 이름 조각: 뒤 조각부터 나온다
      std::vector<uint16_t> part;
      for (int off : {1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30}) part.push_back(u16(e + off));
      if (e[0] & 0x40) lfn.clear();
      lfn.insert(lfn.begin(), part.begin(), part.end());
      lfn_sum = e[13];
      continue;
    }
    const uint8_t attr = e[11];
    std::string name;
    if (!lfn.empty() && lfn_sum == lfn_checksum(e)) {
      std::vector<uint16_t> w;
      for (uint16_t c : lfn) {
        if (c == 0 || c == 0xFFFF) break;
        w.push_back(c);
      }
      name = utf16_to_utf8(w);
    } else {
      std::string base(reinterpret_cast<const char*>(e), 8), ext(reinterpret_cast<const char*>(e + 8), 3);
      if (static_cast<uint8_t>(base[0]) == 0x05) base[0] = static_cast<char>(0xE5);
      while (!base.empty() && base.back() == ' ') base.pop_back();
      while (!ext.empty() && ext.back() == ' ') ext.pop_back();
      name = ext.empty() ? base : base + "." + ext;
    }
    lfn.clear();
    if (attr & 0x08) continue;  // 볼륨 이름
    if (name == "." || name == "..") continue;
    Entry en;
    en.path = prefix.empty() ? name : prefix + "/" + name;
    en.dir = (attr & 0x10) != 0;
    en.cluster = u16(e + 26);
    en.size = en.dir ? 0 : u32(e + 28);
    out.push_back(std::move(en));
  }
  return out;
}

std::vector<uint8_t> FatImage::dir_raw(const std::string& dir) const {
  std::vector<uint8_t> raw(static_cast<size_t>(root_entries_) * 32);
  src_.read(root_off_, raw.data(), raw.size());
  std::string prefix;
  size_t pos = 0;
  while (pos < dir.size()) {
    size_t end = dir.find_first_of("/\\", pos);
    if (end == std::string::npos) end = dir.size();
    const std::string part = dir.substr(pos, end - pos);
    pos = end + 1;
    if (part.empty()) continue;
    bool found = false;
    for (const Entry& e : parse_dir(raw, "")) {
      if (e.dir && iequal(e.path, part)) {
        raw = read_chain(e.cluster);
        found = true;
        break;
      }
    }
    if (!found) throw FormatError("이미지: 폴더가 없음: " + dir);
  }
  return raw;
}

std::vector<FatImage::Entry> FatImage::list(const std::string& dir) const { return parse_dir(dir_raw(dir), ""); }

std::vector<FatImage::Entry> FatImage::walk(const std::string& dir) const {
  std::vector<Entry> out;
  std::function<void(const std::vector<uint8_t>&, const std::string&, int)> rec =
      [&](const std::vector<uint8_t>& raw, const std::string& prefix, int depth) {
        if (depth > 16) throw FormatError("이미지: 폴더가 너무 깊음");
        for (Entry& e : parse_dir(raw, prefix)) {
          out.push_back(e);
          if (e.dir) rec(read_chain(e.cluster), e.path, depth + 1);
        }
      };
  rec(dir_raw(dir), "", 0);
  return out;
}

void FatImage::read(const Entry& e, const std::function<void(const uint8_t*, size_t)>& sink) const {
  uint32_t left = e.size;
  uint32_t c = e.cluster;
  std::vector<uint8_t> buf;
  uint32_t guard = 0;
  while (left > 0) {
    if (c < 2 || c >= clusters_ + 2) throw FormatError("이미지: 파일 클러스터가 망가짐: " + e.path);
    // 이어진 클러스터를 모아 한 번에 읽는다 (최대 1MB)
    uint32_t run = 1;
    uint32_t last = c;
    while (static_cast<uint64_t>(run) * cluster_bytes_ < left && run * cluster_bytes_ < (1u << 20)) {
      const uint32_t n = next(last);
      if (n != last + 1) break;
      last = n;
      ++run;
    }
    const uint32_t bytes = static_cast<uint32_t>(std::min<uint64_t>(static_cast<uint64_t>(run) * cluster_bytes_, left));
    buf.resize(bytes);
    src_.read(data_off_ + static_cast<uint64_t>(c - 2) * cluster_bytes_, buf.data(), bytes);
    sink(buf.data(), bytes);
    left -= bytes;
    guard += run;
    if (guard > clusters_) throw FormatError("이미지: 클러스터 사슬이 망가짐: " + e.path);
    c = next(last);
  }
}

}  // namespace ft
