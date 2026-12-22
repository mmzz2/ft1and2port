// 맥·iOS 개인판 앱 (main.cpp에서 SDL_PLATFORM_APPLE일 때만 씀). docs/APPLE_PLAN.md M2, I0
//
// 번들의 자료 폴더(맥 Contents/Resources/, iOS 번들 맨 위 = SDL_GetBasePath)에 tools/ftlib/appdata.py가 넣는 것:
//   app.txt             "game ft1|ft2", "pub 0", "version …" (안드로이드 app.txt와 같은 형식)
//   game/…              원본 하위 폴더 + Ft.exe + 음성 패치를 덮어쓴 것 (안드로이드 자산 game/과 같음)
//   fonts/<ft1|ft2>/…   글꼴 (main.cpp default_fonts가 <game>/../fonts/<게임>에서 찾음)
// 인자 없이 번들로 실행되면 이것을 쓴다. 세이브·설정:
//   맥   ~/Library/Application Support/FTPort/<게임>/
//   iOS  앱의 Documents/ ("파일" 앱과 Finder에 보임: Info.plist UIFileSharingEnabled)
#pragma once

#include <SDL3/SDL.h>

#include <filesystem>
#include <optional>
#include <string>

namespace apple_app {

struct App {
  std::filesystem::path data_dir;  // Resources/game
  std::filesystem::path save_dir;  // 맥 Application Support/FTPort/<게임>, iOS Documents
  std::string title;               // 창 제목 (안드로이드 앱 이름과 같음)
};

inline std::optional<App> find() {
  const char* base = SDL_GetBasePath();  // 맥 번들이면 Contents/Resources/, iOS는 번들 맨 위
  if (!base) return std::nullopt;
  const std::filesystem::path res(base);
  size_t n = 0;
  char* t = static_cast<char*>(SDL_LoadFile((res / "app.txt").string().c_str(), &n));
  if (!t) return std::nullopt;
  const std::string info(t, n);
  SDL_free(t);
  std::error_code ec;
  if (!std::filesystem::is_directory(res / "game", ec)) return std::nullopt;
  const bool ft2 = info.find("game ft2") != std::string::npos;
  App a;
  a.data_dir = res / "game";
  a.title = ft2 ? "Farland Tactics 2" : "Farland Tactics";
#ifdef SDL_PLATFORM_IOS
  const char* docs = SDL_GetUserFolder(SDL_FOLDER_DOCUMENTS);
  if (!docs) return std::nullopt;
  a.save_dir = docs;
#else
  char* pref = SDL_GetPrefPath("FTPort", ft2 ? "ft2" : "ft1");
  if (!pref) return std::nullopt;
  a.save_dir = pref;
  SDL_free(pref);
#endif
  return a;
}

}  // namespace apple_app
