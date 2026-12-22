// 데스크톱 실행 파일 (SDL3). 현재 단계: 맵 + 유닛 + 대화창 뷰어.
//
//   ftdesktop --data <게임 폴더> [--map STAGE01] [--bg | --no-bg] [--no-units] [--dialog <대화 스크립트>] [--fonts <폴더>]
//   배경 BMP는 기본으로 깐다 (원본 두 게임 모두). --no-bg로 끌 수 있다.
//   유닛은 data\stage%03d.dat (맵 번호와 같은 번호)의 배치를 STAND 애니메이션으로 표시
//   대화 스크립트는 tools/dialog_extract.py로 만든다. 글꼴 기본 위치: <게임 폴더>/../fonts/ft1|ft2, 없으면 ../../work/fonts
//   ftdesktop --data <게임 폴더> --event <번호> [--label begin]
//         이벤트 스크립트 실행 (클릭·Enter·Space = 진행, Ctrl = 빨리 넘기기)
//   ftdesktop --data <게임 폴더> --new | --load <슬롯> [--event <번호> --label <라벨>] [--save-dir <폴더>]
//         새 게임 / 세이브 불러오기 (원본처럼 Restart 라벨부터. --event를 주면 그 이벤트부터)
//         세이브 폴더 기본값: <게임 폴더>/../saves/ft1|ft2. 불러올 슬롯이 없으면 <게임 폴더>/Save에서 읽는다.
//         이벤트가 요청한 저장(전투 시작 = 슬롯 30 등)은 세이브 폴더에 쓴다. F5 = 슬롯 0에 저장 (개발용)
//         다음 스테이지는 자동으로 이어 간다. FT2 마을 화면(UI 미구현)에서는 1~9, 0, -, = 키로 메뉴 항목
//         (outfield, inn, guild, weapon, store, church, cemetery, harbor, cafe, macdogal, smith, depot)을 고른다
//   --fullscreen = 전체 화면으로 시작. F4(원본 "전 화면 표시")·맥 ⌃⌘F = 전체 화면 켜고 끄기
//   조작: 마우스 드래그·방향키 = 스크롤, PageUp/PageDown = 이전/다음 맵,
//         Enter·Space·오른쪽 클릭 = 대화 진행, Esc = 종료
//
// 화면은 원본처럼 640x480 8비트 인덱스 프레임버퍼 + 256색 팔레트로 만들고,
// 매 프레임 RGBA 텍스처로 변환해 창 크기에 맞춰(레터박스) 확대한다.
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <algorithm>
#include <atomic>
#include <ctime>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

#include "core/audio.h"
#include "core/font.h"
#include "core/gamefs.h"
#include "core/import.h"
#include "game/exetext.h"
#include "game/mapdata.h"
#include "game/maprender.h"
#include "game/event_scene.h"
#include "game/message.h"
#include "game/scene.h"
#include "game/state.h"
#include "game/text.h"

#include "gamepad_input.h"

#ifdef SDL_PLATFORM_ANDROID
#include "android_support.h"
#include "android_import.h"
#endif
#ifdef SDL_PLATFORM_APPLE
#include "apple_app.h"
#endif
#if defined(SDL_PLATFORM_ANDROID) || defined(SDL_PLATFORM_IOS)
#define FT_TOUCH 1  // 터치 기기: 터치를 마우스로 (touch_input.h), 창 키(F4) 없음
#include "touch_input.h"
#endif

namespace {

constexpr int kScreenW = 640, kScreenH = 480;

struct Options {
  std::string data_dir;
  std::string map = "STAGE01";
  int background = 1;  // 배경 BMP (--no-bg로 끔)
  bool units = true;
  std::string dialog;
  std::string fonts;
  int event = -1;
  std::string label = "begin";
  bool new_game = false;
  bool title = false;  // 제목 화면 (title.bmp + 불러오기 대화상자: 처음부터·슬롯·취소 = 끝)
  int load = -1;
  std::string save_dir;
  bool app = false;  // 앱으로 실행 (안드로이드, 맥 .app): Esc로 끝내지 않음, 개발용 F5 저장 없음, 창 제목 = 앱 이름
  std::string app_title;
  bool fullscreen = false;  // --fullscreen: 전체 화면으로 시작 (F4·맥 ⌃⌘F로 켜고 끔)
  std::string patch;  // 덧씌울 패치 폴더 (기본: <게임 폴더>/../ft1-voice-patch 또는 ft2-voice-patch가 있으면)
};

// 글꼴 기본 위치: <게임 폴더>/../fonts/<게임>, 없으면 <게임 폴더>/../../work/fonts/<게임>
// (저장소 배치: 게임 데이터 private/ft1, 글꼴 work/fonts/ft1)
std::filesystem::path default_fonts(const std::string& data_dir, ft::Game game) {
  const auto parent = std::filesystem::absolute(data_dir).lexically_normal().parent_path();
  const char* g = game == ft::Game::FT2 ? "ft2" : "ft1";
  const auto side = parent / "fonts" / g;
  const auto work = parent.parent_path() / "work" / "fonts" / g;
  std::error_code ec;
  return !std::filesystem::is_directory(side, ec) && std::filesystem::is_directory(work, ec) ? work : side;
}

Options parse_args(int argc, char** argv) {
  Options o;
  for (int i = 1; i < argc; ++i) {
    if (!std::strcmp(argv[i], "--data") && i + 1 < argc) o.data_dir = argv[++i];
    else if (!std::strcmp(argv[i], "--map") && i + 1 < argc) o.map = argv[++i];
    else if (!std::strcmp(argv[i], "--bg")) o.background = 1;
    else if (!std::strcmp(argv[i], "--no-bg")) o.background = 0;
    else if (!std::strcmp(argv[i], "--no-units")) o.units = false;
    else if (!std::strcmp(argv[i], "--dialog") && i + 1 < argc) o.dialog = argv[++i];
    else if (!std::strcmp(argv[i], "--fonts") && i + 1 < argc) o.fonts = argv[++i];
    else if (!std::strcmp(argv[i], "--event") && i + 1 < argc) o.event = std::atoi(argv[++i]);
    else if (!std::strcmp(argv[i], "--label") && i + 1 < argc) o.label = argv[++i];
    else if (!std::strcmp(argv[i], "--new")) o.new_game = true;
    else if (!std::strcmp(argv[i], "--title")) o.title = true;
    else if (!std::strcmp(argv[i], "--load") && i + 1 < argc) o.load = std::atoi(argv[++i]);
    else if (!std::strcmp(argv[i], "--save-dir") && i + 1 < argc) o.save_dir = argv[++i];
    else if (!std::strcmp(argv[i], "--patch") && i + 1 < argc) o.patch = argv[++i];
    else if (!std::strcmp(argv[i], "--fullscreen")) o.fullscreen = true;
  }
  return o;
}

std::vector<std::string> list_maps(const ft::GameFS& fs) {
  std::vector<std::string> out;
  for (int i = 0; i < 100; ++i) {
    char name[32];
    std::snprintf(name, sizeof(name), "STAGE%02d", i);
    if (fs.exists(std::string("map/") + name + ".map")) out.push_back(name);
  }
  return out;
}

class MapViewer {
 public:
  MapViewer(const ft::GameFS& fs, bool bg, bool units) : scene_(fs), bg_(bg), units_(units) {}

  bool load(const std::string& name) {
    try {
      int stage = -1;
      if (units_ && name.size() > 5) stage = std::atoi(name.c_str() + 5);  // STAGEnn → nn
      scene_.load(name, stage, bg_);
      name_ = name;
      // 원본 맵 시작 시 스크롤 위치는 미확정이라 가운데에서 시작
      scroll_x_ = (scene_.map_image().pixels.width() - kScreenW) / 2;
      scroll_y_ = (scene_.map_image().pixels.height() - kScreenH) / 2;
      clamp();
      return true;
    } catch (const std::exception& e) {
      SDL_Log("맵 읽기 실패 %s: %s", name.c_str(), e.what());
      return false;
    }
  }

  void scroll(int dx, int dy) {
    scroll_x_ += dx;
    scroll_y_ += dy;
    clamp();
  }

  void update(uint32_t now) { scene_.update(now); }
  void draw(ft::Surface8& screen) const { scene_.draw(screen, scroll_x_, scroll_y_); }
  const ft::Palette& palette() const { return scene_.palette(); }
  const std::string& name() const { return name_; }
  const ft::FieldScene& scene() const { return scene_; }

 private:
  void clamp() {
    const auto& img = scene_.map_image().pixels;
    scroll_x_ = std::clamp(scroll_x_, 0, std::max(0, img.width() - kScreenW));
    scroll_y_ = std::clamp(scroll_y_, 0, std::max(0, img.height() - kScreenH));
  }

  ft::FieldScene scene_;
  bool bg_, units_;
  std::string name_;
  int scroll_x_ = 0, scroll_y_ = 0;
};

// SDL 오디오 장치가 믹서에서 PCM을 끌어간다
void SDLCALL audio_callback(void* userdata, SDL_AudioStream* stream, int additional, int /*total*/) {
  auto* mixer = static_cast<ft::Mixer*>(userdata);
  int frames = additional / 4;
  static std::vector<int16_t> buf;
  while (frames > 0) {
    const int n = std::min(frames, 1024);
    buf.resize(static_cast<size_t>(n) * 2);
    mixer->render(buf.data(), n);
    SDL_PutAudioStreamData(stream, buf.data(), n * 4);
    frames -= n;
  }
}

SDL_AudioStream* open_audio(ft::Mixer& mixer) {
  SDL_AudioSpec spec{SDL_AUDIO_S16, 2, ft::Mixer::kRate};
  SDL_AudioStream* st = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, audio_callback, &mixer);
  if (st) {
    SDL_ResumeAudioStreamDevice(st);
    SDL_AudioSpec dev{};
    SDL_GetAudioDeviceFormat(SDL_GetAudioStreamDevice(st), &dev, nullptr);
    SDL_Log("오디오: %s, 장치 %dHz %dch", SDL_GetCurrentAudioDriver(), dev.freq, dev.channels);
  } else {
    SDL_Log("오디오 장치를 열지 못함: %s", SDL_GetError());
  }
  return st;
}

// 개발용: FT_SHOT=<파일.bmp>면 시작 FT_SHOT_MS(기본 3000)ms 뒤 실제로 창에 낸 화면을 한 번 저장
// (실제 픽셀로 확대한 게임 영역. 레터박스 여백은 빠짐)
void save_shot(SDL_Renderer* ren) {
  static const char* path = std::getenv("FT_SHOT");
  static bool done = false;
  if (!path || done) return;
  const char* ms = std::getenv("FT_SHOT_MS");
  if (SDL_GetTicks() < static_cast<uint64_t>(ms ? std::atoi(ms) : 3000)) return;
  done = true;
  if (SDL_Surface* s = SDL_RenderReadPixels(ren, nullptr)) {
    SDL_Log("화면 저장 %s: %dx%d %s", path, s->w, s->h, SDL_SaveBMP(s, path) ? "완료" : SDL_GetError());
    SDL_DestroySurface(s);
  }
}

// 창 크기·픽셀 크기·배율을 알린다 (레티나·DPI 확인용)
void log_window(SDL_Window* win) {
  int w = 0, h = 0, pw = 0, ph = 0;
  SDL_GetWindowSize(win, &w, &h);
  SDL_GetWindowSizeInPixels(win, &pw, &ph);
  SDL_Log("창 %dx%d, 픽셀 %dx%d, 픽셀 밀도 %.2f%s", w, h, pw, ph, SDL_GetWindowPixelDensity(win),
          (SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN) ? ", 전체 화면" : "");
}

#ifndef FT_TOUCH
// 데스크톱 창 키: F4(원본 "전 화면 표시" 가속키) · 맥 ⌃⌘F = 전체 화면 켜고 끄기. 썼으면 true
bool window_key(SDL_Window* win, const SDL_Event& ev) {
  if (ev.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED) log_window(win);
  if (ev.type != SDL_EVENT_KEY_DOWN || ev.key.repeat) return false;
  const bool ctrl_cmd = (ev.key.mod & SDL_KMOD_CTRL) && (ev.key.mod & SDL_KMOD_GUI);
  if (ev.key.key != SDLK_F4 && !(ctrl_cmd && ev.key.key == SDLK_F)) return false;
  SDL_SetWindowFullscreen(win, !(SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN));
  return true;
}
#endif

// 앱 수명 (iOS·안드로이드): 앱이 비활성·백그라운드가 되면 소리를 바로 멈추고, 그동안 게임 갱신·그리기를 쉬고,
// 멈춘 시간만큼 게임 시계를 빼서 돌아왔을 때 멈춘 자리부터 이어 간다 (엔진은 절대 시각 now로 연출·대기를 재므로
// 빼지 않으면 그동안의 시간이 한꺼번에 지나간다). docs/APPLE_PLAN.md I2
// 이 알림들은 이벤트 감시(SDL_AddEventWatch)로 받는다: iOS는 멈춘 동안 큐를 처리하지 않아 큐로 받으면 멈춤·재개가
// 돌아온 뒤 한꺼번에 오고, 안드로이드는 다른 스레드에서 올 수 있다 (그래서 atomic)
class AppLife {
 public:
  explicit AppLife(SDL_AudioStream* audio) : audio_(audio) { SDL_AddEventWatch(&AppLife::watch, this); }
  ~AppLife() { SDL_RemoveEventWatch(&AppLife::watch, this); }
  AppLife(const AppLife&) = delete;
  AppLife& operator=(const AppLife&) = delete;

  bool background() const { return background_; }
  // 게임 시계: 실제 시각 - 멈춰 있던 시간
  uint32_t game_ticks() const { return static_cast<uint32_t>(SDL_GetTicks() - paused_); }

 private:
  static bool SDLCALL watch(void* userdata, SDL_Event* ev) {
    auto* self = static_cast<AppLife*>(userdata);
    if (ev->type == SDL_EVENT_WILL_ENTER_BACKGROUND && !self->background_) {
      if (self->audio_) SDL_PauseAudioStreamDevice(self->audio_);
      self->since_ = SDL_GetTicks();
      self->background_ = true;
      SDL_Log("앱 멈춤 (비활성·백그라운드)");
    } else if (ev->type == SDL_EVENT_DID_ENTER_FOREGROUND && self->background_) {
      const uint64_t gone = SDL_GetTicks() - self->since_;
      self->paused_ += gone;
      self->background_ = false;
      if (self->audio_) SDL_ResumeAudioStreamDevice(self->audio_);
      SDL_Log("앱 다시 시작 (멈춘 시간 %.1f초)", static_cast<double>(gone) / 1000.0);
    }
    return true;
  }

  SDL_AudioStream* audio_;
  std::atomic<bool> background_{false};
  std::atomic<uint64_t> since_{0}, paused_{0};
};

// 처음 창 크기: 맥은 화면(메뉴 막대·Dock 제외)에 들어가는 가장 큰 정수 배율(실제 픽셀 기준).
// 예: 화면 1710×1107포인트(레티나 3420×2214픽셀) → 4배 2560×1920픽셀 = 1280×960포인트. 그 밖의 OS는 2배 (지금까지와 같음)
void initial_window_size(int& w, int& h) {
  w = kScreenW * 2;
  h = kScreenH * 2;
#ifdef SDL_PLATFORM_MACOS
  // 맥의 화면 배율은 SDL_GetDisplayContentScale(늘 1)이 아니라 디스플레이 모드의 pixel_density (레티나 2)
  const SDL_DisplayID d = SDL_GetPrimaryDisplay();
  const SDL_DisplayMode* mode = d ? SDL_GetCurrentDisplayMode(d) : nullptr;
  SDL_Rect r{};
  if (!mode || mode->pixel_density <= 0 || !SDL_GetDisplayUsableBounds(d, &r)) return;
  const float cs = mode->pixel_density;
  const int title = 32;  // 창 제목 막대 (포인트)
  const int k = std::max(1, std::min(static_cast<int>(r.w * cs) / kScreenW, static_cast<int>((r.h - title) * cs) / kScreenH));
  w = static_cast<int>(kScreenW * k / cs + 0.5f);
  h = static_cast<int>(kScreenH * k / cs + 0.5f);
#endif
}

void present(SDL_Renderer* ren, SDL_Texture* tex, const ft::Surface8& screen, const ft::Palette& pal) {
  void* pixels = nullptr;
  int pitch = 0;
  if (!SDL_LockTexture(tex, nullptr, &pixels, &pitch)) return;
  uint32_t lut[256];
  for (int i = 0; i < 256; ++i) lut[i] = 0xFF000000u | (pal[i].r << 16) | (pal[i].g << 8) | pal[i].b;
  for (int y = 0; y < kScreenH; ++y) {
    auto* dst = reinterpret_cast<uint32_t*>(static_cast<uint8_t*>(pixels) + y * pitch);
    const uint8_t* src = screen.row(y);
    for (int x = 0; x < kScreenW; ++x) dst[x] = lut[src[x]];
  }
  SDL_UnlockTexture(tex);
  SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
  SDL_RenderClear(ren);
  SDL_RenderTexture(ren, tex, nullptr, nullptr);
  save_shot(ren);
  SDL_RenderPresent(ren);
}

std::filesystem::path slot_path(const std::filesystem::path& dir, int slot) {
  char name[32];
  std::snprintf(name, sizeof name, "save%02d.dat", slot);
  return dir / name;
}

ft::SaveTime now_time() {
  const std::time_t t = std::time(nullptr);
  std::tm tm{};
#ifdef _WIN32
  localtime_s(&tm, &t);
#else
  localtime_r(&t, &tm);
#endif
  return {static_cast<uint16_t>(tm.tm_year + 1900), static_cast<uint16_t>(tm.tm_mon + 1),
          static_cast<uint16_t>(tm.tm_wday),        static_cast<uint16_t>(tm.tm_mday),
          static_cast<uint16_t>(tm.tm_hour),        static_cast<uint16_t>(tm.tm_min),
          static_cast<uint16_t>(tm.tm_sec),         0};
}

bool write_slot(const std::filesystem::path& dir, int slot, const ft::GameState& s) {
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  const ft::Bytes b = ft::write_save(s, now_time());
  std::ofstream f(slot_path(dir, slot), std::ios::binary);
  f.write(reinterpret_cast<const char*>(b.data()), static_cast<std::streamsize>(b.size()));
  return bool(f);
}

}  // namespace

int main(int argc, char** argv) {
  Options opt = parse_args(argc, argv);
#ifdef FT_TOUCH
  SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");  // 터치는 touch_input::TouchMouse가 마우스로 바꾼다
#endif
#ifdef SDL_PLATFORM_IOS
  SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");  // 가로만 (Info.plist와 같이)
  // 홈 표시줄: 숨기고, 화면 아래 가장자리를 한 번 쓸어서는 나가지 않게 (두 번 쓸어야 홈으로). 아래쪽 칸·단추를 누를 때
  SDL_SetHint(SDL_HINT_IOS_HIDE_HOME_INDICATOR, "2");
  // 오디오 세션: 게임 기본 (무음 스위치를 따르고, 다른 앱 음악은 멈추고, 백그라운드에서는 소리 없음).
  // 힌트가 없으면 SDL3(3.4.22)은 문서와 달리 Playback(무음 스위치 무시)을 쓴다 (SDL_coreaudio.m UpdateAudioSession)
  SDL_SetHint(SDL_HINT_AUDIO_CATEGORY, "AVAudioSessionCategorySoloAmbient");
#endif
#ifdef SDL_PLATFORM_ANDROID
  opt.app = true;
#else
#ifdef SDL_PLATFORM_APPLE
  // 맥·iOS 앱: --data 없이 번들로 실행되면 번들 데이터로 (안드로이드와 같음). 시작 인자가 없으면 제목 화면부터
  if (opt.data_dir.empty()) {
    if (const auto app = apple_app::find()) {
      opt.app = true;
      opt.app_title = app->title;
      opt.data_dir = app->data_dir.string();
      if (opt.save_dir.empty()) opt.save_dir = app->save_dir.string();
      if (opt.load < 0 && !opt.new_game && opt.event < 0) opt.title = true;
      SDL_Log("앱: 데이터 %s, 세이브 %s", opt.data_dir.c_str(), opt.save_dir.c_str());
    }
  }
#endif
  if (opt.data_dir.empty() || !std::filesystem::is_directory(opt.data_dir)) {
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "ftdesktop", "--data <게임 폴더>를 지정하세요.", nullptr);
    return 1;
  }
#endif
  if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD)) {
    std::fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
    return 1;
  }
  SDL_Window* win = nullptr;
  SDL_Renderer* ren = nullptr;
#ifdef SDL_PLATFORM_ANDROID
  const SDL_WindowFlags win_flags = SDL_WINDOW_FULLSCREEN;
#elif defined(SDL_PLATFORM_IOS)
  const SDL_WindowFlags win_flags = SDL_WINDOW_FULLSCREEN | SDL_WINDOW_HIGH_PIXEL_DENSITY;  // 화면 전체, 실제 픽셀
#elif defined(SDL_PLATFORM_MACOS)
  const SDL_WindowFlags win_flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;  // 레티나: 실제 픽셀로 그림
#else
  const SDL_WindowFlags win_flags = SDL_WINDOW_RESIZABLE;
#endif
  int win_w = 0, win_h = 0;
  initial_window_size(win_w, win_h);
  if (!SDL_CreateWindowAndRenderer("Farland Tactics (engine)", win_w, win_h, win_flags, &win, &ren)) {
    std::fprintf(stderr, "window: %s\n", SDL_GetError());
    return 1;
  }
#ifndef FT_TOUCH
  if (opt.fullscreen) {
    SDL_SetWindowFullscreen(win, true);
    SDL_SyncWindow(win);
  }
#endif
  log_window(win);
  SDL_SetRenderLogicalPresentation(ren, kScreenW, kScreenH, SDL_LOGICAL_PRESENTATION_LETTERBOX);
  SDL_SetRenderVSync(ren, 1);
  SDL_Texture* tex =
      SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, kScreenW, kScreenH);
  SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_NEAREST);
#ifdef SDL_PLATFORM_ANDROID
  {
    // APK 자산을 내부 저장소로 풀고, 세이브가 있으면 가장 최근 슬롯을 불러오고 없으면 새 게임
    const android_support::AppInfo app = android_support::read_app_info();
    const std::filesystem::path root = android_support::prepare_data(ren);
    if (root.empty()) {
      SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Farland Tactics", "게임 데이터를 준비하지 못했습니다.", win);
      return 1;
    }
    if (app.pub) {
      // 공개판: 가져온 데이터가 없거나 망가졌으면 가져오기 화면 (PUBLIC_DIST_PLAN 3.2). 검사는 도장·파일 크기만
      std::string why;
      if (!ft::check_imported(root / "game", &why)) {
        SDL_Log("가져온 데이터 없음: %s", why.c_str());
        const bool ok = android_import::run(win, root, app.game, app.version, why,
                                            [&](const ft::Surface8& s, const ft::Palette& p) { present(ren, tex, s, p); });
        if (!ok) {
          SDL_DestroyTexture(tex);
          SDL_DestroyRenderer(ren);
          SDL_DestroyWindow(win);
          SDL_Quit();
          return 0;
        }
      }
    }
    opt.data_dir = (root / "game").string();
    const ft::GameFS probe(opt.data_dir);
    const std::filesystem::path sdir = root / "saves" / (ft::detect_game(probe) == ft::Game::FT2 ? "ft2" : "ft1");
    android_support::sync_saves(sdir);  // 외부 앱 폴더의 import/ → 세이브, 세이브 → backup/
    std::filesystem::file_time_type best{};
    for (int slot = 0; slot < 32; ++slot) {
      std::error_code ec;
      const auto t = std::filesystem::last_write_time(slot_path(sdir, slot), ec);
      if (!ec && (opt.load < 0 || t > best)) {
        best = t;
        opt.load = slot;
      }
    }
    // 두 게임 모두 원본처럼 제목 화면의 불러오기 대화상자에서 고른다 (FT2도 TITLE.BMP + DIALOG 143)
    opt.load = -1;
    opt.title = true;
  }
  android_support::TouchMouse touch(win);
#endif
#ifdef SDL_PLATFORM_IOS
  touch_input::TouchMouse touch(win);
#endif

  ft::GameFS fs(opt.data_dir);
  if (ft::apply_import_overlays(fs)) {
    SDL_Log("가져온 데이터: 판본 구성 적용");  // 공개판: 묶음에서 꺼낸 폴더 (FT1 EvntN/EvntV·DatH, FT2 VDAT)
  } else {
    // 음성 패치 (ft1-voice-patch / ft2-voice-patch: 대사마다 sound '<폴더>\\<번호>'를 넣은 EVENT*.DAT와 Wave\\…\\*.wav)
    std::filesystem::path patch = opt.patch;
    if (patch.empty())
      patch = std::filesystem::absolute(opt.data_dir).lexically_normal().parent_path() /
              (ft::detect_game(fs) == ft::Game::FT1 ? "ft1-voice-patch" : "ft2-voice-patch");
    if (!patch.empty() && std::filesystem::is_directory(patch))
      SDL_Log("패치 %s: 파일 %zu개", patch.string().c_str(), fs.add_overlay(patch));
  }
  ft::exetext::load(fs, ft::detect_game(fs) == ft::Game::FT2);  // 원본 글·대화상자·메뉴 (Ft.exe)
  if (opt.event >= 0 || opt.new_game || opt.load >= 0 || opt.title) {
    const ft::Game game = ft::detect_game(fs);
    std::filesystem::path fdir = opt.fonts;
    if (fdir.empty()) fdir = ft::imported_fonts(opt.data_dir);  // PC 도구가 원본 글꼴로 만든 것 (공개판)
    if (fdir.empty()) fdir = default_fonts(opt.data_dir, game);
    SDL_Log("글꼴: %s", fdir.string().c_str());
    ft::FontLibrary efonts(fdir);
    ft::EventScene scene(fs, efonts);
    ft::Mixer mixer;
    ft::SoundSystem sound(fs, &mixer);
    SDL_AudioStream* audio = open_audio(mixer);
    scene.set_sound(&sound);
    const std::filesystem::path save_dir =
        !opt.save_dir.empty() ? std::filesystem::path(opt.save_dir)
                              : std::filesystem::absolute(opt.data_dir).lexically_normal().parent_path() / "saves" /
                                    (game == ft::Game::FT2 ? "ft2" : "ft1");
    scene.on_save = [&](int slot, const ft::GameState& st) {
      const bool ok = write_slot(save_dir, slot, st);
      SDL_Log("저장 슬롯 %d: %s", slot, ok ? "완료" : "실패");
      return ok;
    };
    // 환경 설정 (원본 레지스트리 Field\*): 세이브 폴더의 settings.ini
    const std::filesystem::path settings_path = save_dir / "settings.ini";
    {
      std::ifstream f(settings_path);
      if (f) scene.settings() = ft::Settings::parse(std::string((std::istreambuf_iterator<char>(f)), {}));
    }
    scene.on_settings = [&](const ft::Settings& s) {
      std::error_code ec;
      std::filesystem::create_directories(save_dir, ec);
      std::ofstream f(settings_path);
      f << s.to_text();
    };
    scene.read_slot = [&](int slot) {
      std::ifstream f(slot_path(save_dir, slot), std::ios::binary);
      if (!f) return ft::Bytes{};
      return ft::Bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    };
    bool ok = true;
    std::string loaded_from;
    if (opt.load >= 0) {
      std::filesystem::path p = slot_path(save_dir, opt.load);
      if (!std::filesystem::exists(p)) p = slot_path(std::filesystem::path(opt.data_dir) / "Save", opt.load);
      std::ifstream f(p, std::ios::binary);
      const ft::Bytes data((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
      try {
        loaded_from = p.string();
        ok = scene.load_game(ft::read_save(data, game));
        SDL_Log("불러옴: %s (이벤트 %d)", p.string().c_str(), scene.state().event_no);
      } catch (const std::exception& e) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "ftdesktop", e.what(), win);
        return 1;
      }
    } else if (opt.new_game) {
      ok = scene.new_game();
    } else if (opt.title) {
      ok = scene.title_begin(static_cast<uint32_t>(SDL_GetTicks()));
    }
    if (opt.event >= 0) {
      if (opt.load < 0 && !opt.new_game) {
        // 이벤트를 바로 시작: 새 게임 상태(소지금 200 등)에 이벤트 번호를 맞춘다. 그래야 자동 저장(슬롯 30)이
        // 이 이벤트로 기록된다 (전에는 0으로 남아 불러올 수 없는 세이브가 생겼음)
        ft::new_game(scene.state(), game);
        scene.state().event_no = opt.event;
      }
      ok = scene.start(opt.event, opt.label);
    }
    if (!ok) {
      char msg[512];
      std::snprintf(msg, sizeof msg, "이벤트를 시작하지 못했습니다 (이벤트 %d%s%s).", scene.state().event_no,
                    loaded_from.empty() ? "" : ", 세이브 ", loaded_from.c_str());
      SDL_Log("%s", msg);
      SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "ftdesktop", msg, win);
      return 1;
    }
    auto set_title = [&] {
      if (opt.app) {
        if (!opt.app_title.empty()) SDL_SetWindowTitle(win, opt.app_title.c_str());
        return;
      }
      SDL_SetWindowTitle(win, ("Farland Tactics (engine) - event " + std::to_string(scene.state().event_no)).c_str());
    };
    set_title();
    ft::EventScene::Next announced = ft::EventScene::Next::None;
    ft::Surface8 escreen(kScreenW, kScreenH);
    bool erun = true;
    size_t logged = 0;
    GamepadInput gamepad;
    std::vector<ft::EventScene::Pad> pads;
    AppLife life(audio);
    while (erun) {
      SDL_Event ev;
#ifdef FT_TOUCH
      touch.tick();
#endif
      pads.clear();
      gamepad.tick(pads);
      while (SDL_PollEvent(&ev)) {
#ifdef SDL_PLATFORM_ANDROID
        // 키보드처럼 오는 방향·결정 키 (게임패드로 인식되지 않는 기기, 리모컨): 패드 입력으로
        if (ev.type == SDL_EVENT_KEY_DOWN) {
          using P = ft::EventScene::Pad;
          const SDL_Keycode k = ev.key.key;
          bool used = true;
          if (k == SDLK_UP) pads.push_back(P::Up);
          else if (k == SDLK_DOWN) pads.push_back(P::Down);
          else if (k == SDLK_LEFT) pads.push_back(P::Left);
          else if (k == SDLK_RIGHT) pads.push_back(P::Right);
          else if (k == SDLK_RETURN || k == SDLK_KP_ENTER || k == SDLK_SELECT) pads.push_back(P::A);
          else if (k == SDLK_ESCAPE) pads.push_back(P::B);
          else used = false;
          if (used) continue;
        }
#endif
        if (gamepad.on_event(ev, pads)) continue;  // 게임패드 단추는 아래에서 scene.pad로
#ifdef FT_TOUCH
        if (touch.on_event(ev)) continue;
#else
        if (window_key(win, ev)) continue;
#endif
        SDL_ConvertEventToRenderCoordinates(ren, &ev);  // 마우스 좌표를 640×480으로
        if (ev.type == SDL_EVENT_QUIT) erun = false;
        if (scene.ui_modal_active()) {  // 제목 화면·이벤트 대화상자(상점): 대화상자만
          if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev.button.button == SDL_BUTTON_LEFT)
            scene.title_mouse(int(ev.button.x), int(ev.button.y), ev.button.clicks >= 2);
          if (ev.type == SDL_EVENT_MOUSE_MOTION)  // 대화상자 위 끌기 (FT2 경험치 배분 막대)
            scene.ui_mouse_move(int(ev.motion.x), int(ev.motion.y), (ev.motion.state & SDL_BUTTON_LMASK) != 0);
          if (ev.type == SDL_EVENT_MOUSE_BUTTON_UP && ev.button.button == SDL_BUTTON_LEFT)
            scene.ui_mouse_move(int(ev.button.x), int(ev.button.y), false);
          if (ev.type == SDL_EVENT_MOUSE_WHEEL) {
            float mx = 0, my = 0, lx = 0, ly = 0;
            SDL_GetMouseState(&mx, &my);
            SDL_RenderCoordinatesFromWindow(ren, mx, my, &lx, &ly);
            scene.battle_wheel(int(lx), int(ly), ev.wheel.y > 0 ? 1 : -1);
          }
          if (ev.type == SDL_EVENT_KEY_DOWN) {
            if (ev.key.key == SDLK_RETURN || ev.key.key == SDLK_KP_ENTER)
              scene.battle_dialog_button(scene.battle_dialog_default());
            else if (ev.key.key == SDLK_ESCAPE)
              scene.battle_dialog_cancel();
            else if (ev.key.key == SDLK_LSHIFT || ev.key.key == SDLK_RSHIFT)
              scene.clear_bonus_open();  // 클리어 보너스 (원본: 시작 때 Shift, CompleteFlag가 있을 때)
          }
          continue;
        }
        if (scene.town_active() && !scene.title_active() && scene.vm().state() != ft::EventVM::State::Running) {
          // FT2 마을 (게임 모드 9, FUN_004426f0): 마우스 = 항목 강조·고르기, 오른쪽 = 메뉴. 키는 게임패드처럼
          if (ev.type == SDL_EVENT_MOUSE_MOTION) scene.town_mouse_move(int(ev.motion.x), int(ev.motion.y));
          if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN)
            scene.town_mouse(int(ev.button.x), int(ev.button.y), ev.button.button == SDL_BUTTON_RIGHT);
          if (ev.type == SDL_EVENT_KEY_DOWN) {
            using P = ft::EventScene::Pad;
            const SDL_Keycode k = ev.key.key;
            if (k == SDLK_UP) scene.pad(P::Up);
            else if (k == SDLK_DOWN) scene.pad(P::Down);
            else if (k == SDLK_LEFT) scene.pad(P::Left);
            else if (k == SDLK_RIGHT) scene.pad(P::Right);
            else if (k == SDLK_RETURN || k == SDLK_KP_ENTER) scene.pad(P::A);
            else if (k == SDLK_ESCAPE && !opt.app) erun = false;
            else if (k == SDLK_BACKSPACE) scene.pad(P::B);
          }
          continue;
        }
        const bool battle_input = scene.battle_active() && scene.vm().state() != ft::EventVM::State::Running;
        if (battle_input) {
          // 전투: 마우스 = 커서·클릭·메뉴, F10 = 턴 종료, 방향키 = 방향 (단계 2)
          if (ev.type == SDL_EVENT_MOUSE_MOTION) scene.battle_hover(int(ev.motion.x), int(ev.motion.y));
          if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN)
            scene.battle_mouse(int(ev.button.x), int(ev.button.y), ev.button.button == SDL_BUTTON_RIGHT,
                               ev.button.clicks >= 2);
          if (ev.type == SDL_EVENT_MOUSE_WHEEL) {
            float mx = 0, my = 0;
            SDL_GetMouseState(&mx, &my);
            float lx = 0, ly = 0;
            SDL_RenderCoordinatesFromWindow(ren, mx, my, &lx, &ly);
            scene.battle_wheel(int(lx), int(ly), ev.wheel.y > 0 ? 1 : -1);
          }
          if (ev.type == SDL_EVENT_MOUSE_BUTTON_UP)
            scene.battle_mouse_up(int(ev.button.x), int(ev.button.y), ev.button.button == SDL_BUTTON_RIGHT);
          if (ev.type == SDL_EVENT_KEY_DOWN) {
            const SDL_Keycode k = ev.key.key;
            if (scene.battle_dialog_active()) {  // 대화상자: Enter = 기본 단추
              if (k == SDLK_RETURN || k == SDLK_KP_ENTER) scene.battle_dialog_button(scene.battle_dialog_default());
              if (k == SDLK_ESCAPE) scene.battle_dialog_cancel();  // 취소 단추 / 아니오
              continue;
            }
            // 앱(안드로이드·맥·iOS)은 Esc로 끝내지 않음 (안드로이드 뒤로 가기는 TouchMouse가 오른쪽 클릭으로)
            if (k == SDLK_ESCAPE && opt.app) continue;
            if (k == SDLK_ESCAPE) erun = false;
            else if (k == SDLK_F10) scene.battle_command(0x9C49);
            else if ((SDL_GetModState() & SDL_KMOD_CTRL) && k == SDLK_Z) scene.battle_command(40026);  // 턴 회복 (디버그)
            else if ((SDL_GetModState() & SDL_KMOD_CTRL) && k == SDLK_I) scene.battle_command(40021);  // 맵 정보 (디버그)
            else if (k == SDLK_F2) scene.battle_command(40010);  // 유니트 일람
            else if (k == SDLK_F3) scene.battle_command(40030);  // 전체 지도
            else if (k == SDLK_F1) scene.battle_command(40028);  // 불러오기 (가속키 표 103)
            else if (k == SDLK_F5) scene.battle_command(40029);  // 저장하기
            else if (k == SDLK_F11) scene.battle_command(40012);  // 환경 설정
            else if (k == SDLK_DOWN) scene.battle_key_dir(0);
            else if (k == SDLK_RIGHT) scene.battle_key_dir(1);
            else if (k == SDLK_LEFT) scene.battle_key_dir(2);
            else if (k == SDLK_UP) scene.battle_key_dir(3);
            else scene.battle_dismiss();
          }
          continue;
        }
        if (ev.type == SDL_EVENT_KEY_DOWN) {
          if (ev.key.key == SDLK_ESCAPE) {
            if (!opt.app) erun = false;
          } else if (ev.key.key == SDLK_F5 && !opt.app) {  // 개발용 (앱은 원본처럼 메뉴의 저장하기로)
            SDL_Log("저장 슬롯 0: %s", write_slot(save_dir, 0, scene.capture_state()) ? "완료" : "실패");
          } else {
            scene.click();  // 원본: WM_KEYDOWN이면 클릭 대기를 푼다
          }
        }
        if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN) scene.click();
      }
      if (life.background()) {  // 백그라운드: 갱신·그리기 쉼 (iOS는 백그라운드에서 GPU를 쓰면 앱을 끝낸다)
        SDL_Delay(50);
        continue;
      }
      for (const auto p : pads) scene.pad(p);
      const bool ctrl = (SDL_GetModState() & SDL_KMOD_CTRL) != 0;
      scene.set_peek((SDL_GetModState() & SDL_KMOD_SHIFT) != 0);  // FT2: Shift = 가린 유닛 보기
      try {
        scene.update(life.game_ticks(), ctrl);
      } catch (const std::exception& e) {
        SDL_Log("이벤트 오류: %s", e.what());
        erun = false;
      }
      for (; logged < scene.log().size(); ++logged) {
        const std::string& l = scene.log()[logged];
        // "애니메이션 없음"은 원본도 디버그 로그만 남기는 경우 (스크립트가 바꾼 시트에 자세가 없음)
        SDL_Log("%s: %s", l.rfind("애니메이션 없음", 0) == 0 ? "원본 로그" : "미구현 명령", l.c_str());
      }
      if (scene.vm().state() != ft::EventVM::State::Running && announced != scene.next()) {
        announced = scene.next();
        switch (announced) {
          case ft::EventScene::Next::NextStage:
            if (scene.start_next_stage()) {
              announced = ft::EventScene::Next::None;
              set_title();
            }
            break;
          case ft::EventScene::Next::Town:
            SDL_Log("마을: 항목을 클릭, 오른쪽 클릭 = 메뉴");
            break;
          default:
            break;
        }
      }
      // 원본: 이벤트가 끝났고 다음 스테이지·마을이 아니면 필드(전투) 입력 (FUN_00417dd7, DAT_00452860 == 0)
      if (scene.quit_requested()) erun = false;  // 제목 화면에서 취소 = 게임 끝
      if (!scene.title_active() && !scene.battle_active() && scene.vm().state() != ft::EventVM::State::Running &&
          scene.next() != ft::EventScene::Next::NextStage && scene.next() != ft::EventScene::Next::Town) {
        if (scene.battle_begin()) SDL_Log("전투: 유닛을 클릭해 이동·공격, 오른쪽 클릭 = 메뉴·취소, F10 = 턴 종료");
      }
      scene.draw(escreen);
      present(ren, tex, escreen, scene.palette());
    }
    if (audio) SDL_DestroyAudioStream(audio);
    SDL_DestroyTexture(tex);
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
  }
  const std::vector<std::string> maps = list_maps(fs);
  const bool background = opt.background != 0;  // 원본은 두 게임 모두 배경을 깐다 (FT1 FUN_00415e0f, FT2 FUN_00407140)
  MapViewer viewer(fs, background, opt.units);
  size_t map_idx = 0;
  for (size_t i = 0; i < maps.size(); ++i)
    if (SDL_strcasecmp(maps[i].c_str(), opt.map.c_str()) == 0) map_idx = i;
  if (maps.empty() || !viewer.load(maps[map_idx])) {
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "ftdesktop", "맵을 읽지 못했습니다.", win);
    return 1;
  }
  SDL_SetWindowTitle(win, ("Farland Tactics (engine) - " + viewer.name()).c_str());

  // 대화창
  const ft::Game game = ft::detect_game(fs);
  std::filesystem::path font_dir = opt.fonts;
  if (font_dir.empty()) font_dir = ft::imported_fonts(opt.data_dir);
  if (font_dir.empty()) font_dir = default_fonts(opt.data_dir, game);
  ft::FontLibrary fonts(font_dir);
  std::unique_ptr<ft::MessageBox> box;
  std::unique_ptr<ft::DialogPlayer> dialog;
  bool dialog_waiting = false;  // click 대기 중
  if (!opt.dialog.empty()) {
    try {
      std::ifstream f(opt.dialog, std::ios::binary);
      const std::string src((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
      box = std::make_unique<ft::MessageBox>(fs, fonts);
      box->find_unit = [&viewer](int id) { return viewer.scene().find_unit(id); };
      dialog = std::make_unique<ft::DialogPlayer>(ft::parse_dialog_script(src));
    } catch (const std::exception& e) {
      SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "ftdesktop", e.what(), win);
      return 1;
    }
  }

  ft::Surface8 screen(kScreenW, kScreenH);
  ft::Palette pal{};
  bool running = true;
  bool dragging = false;
  while (running) {
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
#ifndef FT_TOUCH
      if (window_key(win, ev)) continue;
#endif
      switch (ev.type) {
        case SDL_EVENT_QUIT:
          running = false;
          break;
        case SDL_EVENT_KEY_DOWN: {
          const SDL_Keycode k = ev.key.key;
          if (k == SDLK_ESCAPE) running = false;
          if (k == SDLK_RETURN || k == SDLK_SPACE) dialog_waiting = false;
          if (k == SDLK_LEFT) viewer.scroll(-32, 0);
          if (k == SDLK_RIGHT) viewer.scroll(32, 0);
          if (k == SDLK_UP) viewer.scroll(0, -16);
          if (k == SDLK_DOWN) viewer.scroll(0, 16);
          if ((k == SDLK_PAGEDOWN || k == SDLK_PAGEUP) && !maps.empty()) {
            map_idx = (map_idx + (k == SDLK_PAGEDOWN ? 1 : maps.size() - 1)) % maps.size();
            viewer.load(maps[map_idx]);
            SDL_SetWindowTitle(win, ("Farland Tactics (engine) - " + viewer.name()).c_str());
          }
          break;
        }
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
          if (ev.button.button == SDL_BUTTON_RIGHT) dialog_waiting = false;
          else dragging = true;
          break;
        case SDL_EVENT_MOUSE_BUTTON_UP:
          dragging = false;
          break;
        case SDL_EVENT_MOUSE_MOTION:
          if (dragging) {
            // 창 좌표 이동량을 640x480 논리 좌표로 환산
            float sx = ev.motion.xrel, sy = ev.motion.yrel;
            int ww, wh;
            SDL_GetWindowSize(win, &ww, &wh);
            const float scale = std::min(ww / float(kScreenW), wh / float(kScreenH));
            viewer.scroll(int(-sx / scale), int(-sy / scale));
          }
          break;
        default:
          break;
      }
    }
    viewer.update(static_cast<uint32_t>(SDL_GetTicks()));
    if (dialog && !dialog_waiting && !dialog->finished()) {
      try {
        dialog_waiting = dialog->step_frame(*box);
      } catch (const std::exception& e) {
        SDL_Log("대화 실패: %s", e.what());
        dialog.reset();
      }
    }
    viewer.draw(screen);
    pal = viewer.palette();
    if (box) {
      box->apply_palette(pal, viewer.scene().unit_count() == 0);
      box->draw(screen);
    }
    present(ren, tex, screen, pal);
  }
  SDL_DestroyTexture(tex);
  SDL_DestroyRenderer(ren);
  SDL_DestroyWindow(win);
  SDL_Quit();
  return 0;
}
