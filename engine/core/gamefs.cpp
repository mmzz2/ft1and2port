#include "core/gamefs.h"

#include <cctype>
#include <fstream>
#include <iterator>

#include "core/szdd.h"

namespace ft {

namespace fs = std::filesystem;

std::string GameFS::normalize(std::string_view rel) {
  std::string out;
  std::string part;
  auto flush = [&]() {
    while (!part.empty() && part.back() == '.') part.pop_back();
    if (!part.empty()) {
      if (!out.empty()) out.push_back('/');
      out += part;
    }
    part.clear();
  };
  for (char c : rel) {
    if (c == '\\' || c == '/') {
      flush();
    } else {
      const auto uc = static_cast<unsigned char>(c);
      part.push_back(uc < 0x80 ? static_cast<char>(std::tolower(uc)) : c);
    }
  }
  flush();
  return out;
}

GameFS::GameFS(const fs::path& root) : root_(root) { add_overlay(root_); }

size_t GameFS::add_overlay(const fs::path& dir, std::string_view prefix) {
  std::error_code ec;
  size_t n = 0;
  for (auto it = fs::recursive_directory_iterator(dir, ec); it != fs::recursive_directory_iterator();
       it.increment(ec)) {
    if (ec) break;
    if (!it->is_regular_file(ec)) continue;
    const fs::path relp = fs::relative(it->path(), dir, ec);
    if (ec) continue;
    // 원본 리소스 이름은 ASCII. 비 ASCII 파일명(스크린샷 등)은 u8string으로 그대로 둔다.
    const auto u8 = relp.generic_u8string();
    std::string rel(prefix);
    if (!rel.empty()) rel += '/';
    rel.append(u8.begin(), u8.end());
    index_[normalize(rel)] = it->path();  // 나중 폴더가 이긴다
    ++n;
  }
  return n;
}

bool GameFS::exists(std::string_view rel) const { return index_.count(normalize(rel)) != 0; }

std::optional<Bytes> GameFS::read(std::string_view rel) const {
  const auto it = index_.find(normalize(rel));
  if (it == index_.end()) return std::nullopt;
  std::ifstream f(it->second, std::ios::binary);
  if (!f) return std::nullopt;
  Bytes data((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  return szdd::load(std::move(data));
}

std::optional<fs::path> GameFS::locate(std::string_view rel) const {
  const auto it = index_.find(normalize(rel));
  if (it == index_.end()) return std::nullopt;
  return it->second;
}

Bytes GameFS::read_required(std::string_view rel) const {
  auto r = read(rel);
  if (!r) throw FormatError("파일 없음: " + std::string(rel));
  return std::move(*r);
}

}  // namespace ft
