// Android 전용 보조 (main.cpp에서 SDL_PLATFORM_ANDROID일 때만 씀).
//
// 1. 자산 풀기: APK assets의 manifest.txt(첫 줄 = 빌드 도장, 이후 "크기 경로")에 적힌 파일을 앱 내부 저장소로 복사한다.
//    도장이 같으면 건너뛴다. 엔진(GameFS)은 그 폴더를 원본 게임 폴더처럼 읽는다.
//    자산 배치: game/<원본 하위 폴더>, fonts/<ft1|ft2>/…  → 내부 저장소에 같은 구조
// 2. 터치 → 마우스는 touch_input.h (iOS와 같이 씀)
#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <cstdlib>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "touch_input.h"

namespace android_support {

using touch_input::TouchMouse;  // android_import.h가 이 이름으로 씀

inline void draw_progress(SDL_Renderer* ren, float f) {
  SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
  SDL_RenderClear(ren);
  const SDL_FRect frame{160, 232, 320, 16};
  SDL_SetRenderDrawColor(ren, 128, 128, 128, 255);
  SDL_RenderRect(ren, &frame);
  const SDL_FRect bar{162, 234, 316 * f, 12};
  SDL_SetRenderDrawColor(ren, 200, 200, 200, 255);
  SDL_RenderFillRect(ren, &bar);
  SDL_RenderPresent(ren);
}

// 앱 자산 app.txt (빌드가 만듦): "game ft1|ft2", "pub 0|1", "version 1.0.0"
struct AppInfo {
  int game = 1;
  bool pub = false;  // 공개판: 게임 데이터 없음, 가져오기 화면 (android_import.h)
  std::string version;
};
inline AppInfo read_app_info() {
  AppInfo a;
  size_t n = 0;
  char* t = static_cast<char*>(SDL_LoadFile("app.txt", &n));
  if (!t) return a;
  const std::string s(t, n);
  SDL_free(t);
  a.game = s.find("game ft2") != std::string::npos ? 2 : 1;
  a.pub = s.find("pub 1") != std::string::npos;
  const size_t v = s.find("version ");
  if (v != std::string::npos) a.version = s.substr(v + 8, s.find_first_of("\r\n", v) - v - 8);
  return a;
}

// 반환: 내부 저장소 뿌리 (실패하면 빈 경로). 자산에 게임 데이터가 없으면(공개판) game/은 건드리지 않는다
inline std::filesystem::path prepare_data(SDL_Renderer* ren) {
  const char* base = SDL_GetAndroidInternalStoragePath();
  if (!base) return {};
  const std::filesystem::path root(base);
  size_t msize = 0;
  char* mtext = static_cast<char*>(SDL_LoadFile("manifest.txt", &msize));
  if (!mtext) {
    SDL_Log("manifest.txt 없음: %s", SDL_GetError());
    return {};
  }
  std::string manifest(mtext, msize);
  SDL_free(mtext);
  std::vector<std::pair<uint64_t, std::string>> files;
  std::string stamp;
  uint64_t total = 0;
  size_t p = 0;
  while (p < manifest.size()) {
    size_t e = manifest.find('\n', p);
    if (e == std::string::npos) e = manifest.size();
    std::string line = manifest.substr(p, e - p);
    if (!line.empty() && line.back() == '\r') line.pop_back();
    p = e + 1;
    if (line.empty()) continue;
    if (stamp.empty()) {
      stamp = line;
      continue;
    }
    const size_t sp = line.find(' ');
    if (sp == std::string::npos) continue;
    const uint64_t sz = std::strtoull(line.substr(0, sp).c_str(), nullptr, 10);
    files.emplace_back(sz, line.substr(sp + 1));
    total += sz;
  }
  const std::filesystem::path stamp_path = root / "assets.stamp";
  {
    std::ifstream f(stamp_path);
    std::string old;
    if (f && std::getline(f, old) && old == stamp) return root;
  }
  SDL_Log("자산 풀기: 파일 %zu개, %llu바이트", files.size(), static_cast<unsigned long long>(total));
  std::error_code ec;
  bool has_game = false;
  for (const auto& f : files) has_game |= f.second.rfind("game/", 0) == 0;
  if (has_game) std::filesystem::remove_all(root / "game", ec);
  std::filesystem::remove_all(root / "fonts", ec);
  uint64_t done = 0;
  uint64_t last_draw = 0;
  for (const auto& [sz, rel] : files) {
    size_t n = 0;
    void* data = SDL_LoadFile(rel.c_str(), &n);
    if (!data) {
      SDL_Log("자산 읽기 실패 %s: %s", rel.c_str(), SDL_GetError());
      return {};
    }
    const std::filesystem::path out = root / rel;
    std::filesystem::create_directories(out.parent_path(), ec);
    {
      std::ofstream f(out, std::ios::binary);
      f.write(static_cast<const char*>(data), static_cast<std::streamsize>(n));
    }
    SDL_free(data);
    done += sz;
    const uint64_t now = SDL_GetTicks();
    if (now - last_draw > 50) {
      last_draw = now;
      SDL_PumpEvents();
      draw_progress(ren, total ? static_cast<float>(done) / static_cast<float>(total) : 1.0f);
    }
  }
  std::ofstream(stamp_path) << stamp << "\n";
  return root;
}

// 세이브 가져오기·내보내기 (릴리스 빌드는 run-as가 안 되어 adb로 내부 저장소에 넣을 수 없다).
// 외부 앱 폴더 = /sdcard/Android/data/<패키지>/files (권한 없이 앱과 adb가 읽고 씀)
//   import/  : saveNN.dat, settings.ini가 있으면 내부 세이브 폴더로 옮긴다 (같은 이름은 덮어씀)
//   backup/  : 시작할 때 내부 세이브 폴더 전체를 복사해 둔다 (앱을 지우기 전에 꺼내 갈 수 있게)
inline void sync_saves(const std::filesystem::path& sdir) {
  namespace fs = std::filesystem;
  const char* ext = SDL_GetAndroidExternalStoragePath();
  if (!ext) return;
  const fs::path base(ext);
  std::error_code ec;
  fs::create_directories(sdir, ec);
  auto is_save = [](const std::string& n) {
    if (n == "settings.ini") return true;
    return n.size() == 10 && n.rfind("save", 0) == 0 && std::isdigit(static_cast<unsigned char>(n[4])) &&
           std::isdigit(static_cast<unsigned char>(n[5])) && n.substr(6) == ".dat";
  };
  const fs::path imp = base / "import";
  int imported = 0;
  for (const auto& e : fs::directory_iterator(imp, ec)) {
    const std::string n = e.path().filename().string();
    if (!e.is_regular_file() || !is_save(n)) continue;
    std::error_code ce;
    fs::copy_file(e.path(), sdir / n, fs::copy_options::overwrite_existing, ce);
    if (!ce) {
      fs::remove(e.path(), ce);
      ++imported;
    }
  }
  if (imported) SDL_Log("세이브 가져오기: %d개", imported);
  const fs::path bak = base / "backup";
  fs::create_directories(bak, ec);
  fs::create_directories(imp, ec);  // 넣을 자리를 미리 만들어 둔다
  for (const auto& e : fs::directory_iterator(sdir, ec)) {
    const std::string n = e.path().filename().string();
    if (!e.is_regular_file() || !is_save(n)) continue;
    std::error_code ce;
    fs::copy_file(e.path(), bak / n, fs::copy_options::overwrite_existing, ce);
    // 내부 세이브는 0600이라 복사본도 0600이 되어 adb(shell, ext_data_rw 그룹)가 못 읽는다. 그룹에도 연다
    fs::permissions(bak / n,
                    fs::perms::owner_read | fs::perms::owner_write | fs::perms::group_read | fs::perms::group_write,
                    fs::perm_options::replace, ce);
  }
}

}  // namespace android_support
