// 공개판 가져오기 (안드로이드 전용, main.cpp에서 SDL_PLATFORM_ANDROID일 때만 씀). docs/PUBLIC_DIST_PLAN.md 3.2
//
// 앱 저장소에 올바른 데이터(check_imported)가 없을 때 가져오기 화면(ft::ImportScreen)을 띄운다.
// 폴더·파일 고르기는 Java(org.ftport.engine.FtActivity, SAF)가 하고, 파일은 fd로 받아 네이티브가 pread로 읽는다.
// 가져오기 자체는 데스크톱 fttool import-picked와 같은 코드(ft::import_picked)다.
#pragma once

#include <SDL3/SDL.h>
#include <jni.h>

#include <cstdlib>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "android_support.h"
#include "core/import.h"
#include "core/pe.h"
#include "game/fontgen_ft.h"
#include "game/import_screen.h"

namespace android_import {

// FtActivity의 정적 메서드 부르기 (SDL 스레드). 앱 클래스는 FindClass로 찾을 수 없어 액티비티 객체의 클래스를 쓴다
class Jni {
 public:
  Jni() : env_(static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv())) {
    jobject act = static_cast<jobject>(SDL_GetAndroidActivity());
    if (env_ && act) {
      cls_ = env_->GetObjectClass(act);
      env_->DeleteLocalRef(act);
    }
  }
  ~Jni() {
    if (env_ && cls_) env_->DeleteLocalRef(cls_);
  }
  bool ok() const { return env_ && cls_; }

  void start_pick(bool folder) {
    if (jmethodID m = method("startPick", "(Z)V")) {
      env_->CallStaticVoidMethod(cls_, m, static_cast<jboolean>(folder));
      clear();
    }
  }
  bool pick_done() {
    jmethodID m = method("pickDone", "()Z");
    if (!m) return true;
    const jboolean r = env_->CallStaticBooleanMethod(cls_, m);
    return clear() || r;
  }
  std::optional<std::string> pick_result() {
    jmethodID m = method("pickResult", "()Ljava/lang/String;");
    if (!m) return std::nullopt;
    return take(static_cast<jstring>(env_->CallStaticObjectMethod(cls_, m)));
  }
  std::vector<std::string> list_tree(const std::string& uri) {
    std::vector<std::string> out;
    jmethodID m = method("listTree", "(Ljava/lang/String;)[Ljava/lang/String;");
    if (!m) return out;
    jstring u = env_->NewStringUTF(uri.c_str());
    auto arr = static_cast<jobjectArray>(env_->CallStaticObjectMethod(cls_, m, u));
    env_->DeleteLocalRef(u);
    if (clear() || !arr) return out;
    const jsize n = env_->GetArrayLength(arr);
    for (jsize i = 0; i < n; ++i) {
      auto s = static_cast<jstring>(env_->GetObjectArrayElement(arr, i));
      if (auto t = take(s)) out.push_back(*t);
    }
    env_->DeleteLocalRef(arr);
    return out;
  }
  std::optional<std::string> file_info(const std::string& uri) {
    jmethodID m = method("fileInfo", "(Ljava/lang/String;)Ljava/lang/String;");
    if (!m) return std::nullopt;
    jstring u = env_->NewStringUTF(uri.c_str());
    auto s = static_cast<jstring>(env_->CallStaticObjectMethod(cls_, m, u));
    env_->DeleteLocalRef(u);
    return take(s);
  }
  int open_fd(const std::string& uri) {
    jmethodID m = method("openFd", "(Ljava/lang/String;)I");
    if (!m) return -1;
    jstring u = env_->NewStringUTF(uri.c_str());
    const jint fd = env_->CallStaticIntMethod(cls_, m, u);
    env_->DeleteLocalRef(u);
    return clear() ? -1 : fd;
  }

 private:
  jmethodID method(const char* name, const char* sig) {
    if (!ok()) return nullptr;
    jmethodID m = env_->GetStaticMethodID(cls_, name, sig);
    clear();
    return m;
  }
  bool clear() {
    if (!env_->ExceptionCheck()) return false;
    env_->ExceptionClear();
    return true;
  }
  std::optional<std::string> take(jstring s) {
    if (clear() || !s) return std::nullopt;
    const char* c = env_->GetStringUTFChars(s, nullptr);
    std::string r = c ? c : "";
    if (c) env_->ReleaseStringUTFChars(s, c);
    env_->DeleteLocalRef(s);
    return r;
  }

  JNIEnv* env_ = nullptr;
  jclass cls_ = nullptr;
};

inline std::function<std::unique_ptr<ft::Source>()> opener(const std::string& uri) {
  return [uri]() -> std::unique_ptr<ft::Source> {
    Jni jni;
    const int fd = jni.open_fd(uri);
    return fd < 0 ? nullptr : ft::open_fd_source(fd);
  };
}

// "크기\tURI\t경로" 줄들 → 고른 파일
inline std::vector<ft::PickedFile> picked_files(const std::vector<std::string>& lines) {
  std::vector<ft::PickedFile> out;
  for (const std::string& l : lines) {
    const size_t a = l.find('\t'), b = a == std::string::npos ? a : l.find('\t', a + 1);
    if (b == std::string::npos) continue;
    out.push_back({l.substr(b + 1), std::strtoull(l.substr(0, a).c_str(), nullptr, 10), opener(l.substr(a + 1, b - a - 1))});
  }
  return out;
}

using Show = std::function<void(const ft::Surface8&, const ft::Palette&)>;

// 가져오기 화면. 가져왔으면 true, 끝내기·창 닫기면 false. game = 1/2, why = 시작할 때 검사에서 나온 이유 (UTF-8)
inline bool run(SDL_Window* win, const std::filesystem::path& root, int game, const std::string& version,
                const std::string& why, const Show& show) {
  const std::filesystem::path out = root / "game";
  ft::FontLibrary fonts(root / "fonts" / (game == 2 ? "ft2" : "ft1"));
  ft::ImportScreen ui(game, version);
  std::error_code ec;
  // 판본 선택은 전에 가져온 것이 있으면 그대로 (데이터가 망가져 다시 가져오는 경우)
  if (std::filesystem::exists(out / "ftoptions.txt", ec)) ui.options = ft::load_import_options(out);
  if (std::filesystem::exists(out, ec) && !why.empty()) {
    ui.message = "가져온 데이터에 문제가 있어 다시 가져와야 합니다 (" + why + "). 세이브는 그대로 있습니다.";
    ui.message_error = true;
  }
  ft::Surface8 screen(640, 480);
  const ft::Palette pal = ft::ImportScreen::palette();
  android_support::TouchMouse touch(win);
  bool cancel = false;

  auto pump = [&]() -> ft::ImportScreen::Action {
    ft::ImportScreen::Action act = ft::ImportScreen::Action::None;
    SDL_Event ev;
    touch.tick();
    while (SDL_PollEvent(&ev)) {
      if (touch.on_event(ev)) continue;
      SDL_ConvertEventToRenderCoordinates(SDL_GetRenderer(win), &ev);
      if (ev.type == SDL_EVENT_QUIT) act = ft::ImportScreen::Action::Quit;
      if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
        if (ev.button.button == SDL_BUTTON_RIGHT) {  // 뒤로 가기 (TouchMouse가 오른쪽 클릭으로)
          if (ui.page == ft::ImportScreen::Page::Working) cancel = true;
          if (ui.page == ft::ImportScreen::Page::Info) act = ft::ImportScreen::Action::Back;
        } else if (ev.button.button == SDL_BUTTON_LEFT) {
          const auto a = ui.click(static_cast<int>(ev.button.x), static_cast<int>(ev.button.y));
          if (a != ft::ImportScreen::Action::None) act = a;
        }
      }
    }
    return act;
  };
  auto redraw = [&] {
    ui.draw(screen, fonts);
    show(screen, pal);
  };

  auto run_import = [&](std::vector<ft::PickedFile> files) -> bool {
    using P = ft::ImportScreen::Page;
    cancel = false;
    const ft::PickedKind kind = ft::classify_picked(files);
    if (kind == ft::PickedKind::None) {
      ui.message = "고른 곳에서 이미지 묶음(image.img, DosBox\\CD\\Audio.cue·Audio.bin)이나 PC 도구로 꺼낸 "
                   "데이터(ftimport.txt, ZIP)를 찾지 못했습니다.";
      ui.message_error = true;
      return false;
    }
    ui.page = P::Working;
    ui.status = kind == ft::PickedKind::Bundle   ? "이미지 묶음에서 꺼내는 중…"
                : kind == ft::PickedKind::Folder ? "꺼낸 데이터를 복사하는 중…"
                                                 : "ZIP을 푸는 중…";
    ui.progress = 0;
    redraw();
    uint64_t last = 0;
    try {
      const ft::ImportResult r = ft::import_picked(files, out, game, [&](uint64_t done, uint64_t total) {
        const uint64_t now = SDL_GetTicks();
        if (now - last > 60) {
          last = now;
          if (pump() == ft::ImportScreen::Action::Quit) cancel = true;
          ui.progress = total ? static_cast<double>(done) / static_cast<double>(total) : 0;
          redraw();
        }
        return !cancel;
      });
      ft::save_import_options(out, ui.options);
      SDL_Log("가져오기 끝: %s", r.version ? r.version->name : "?");
      // 고른 곳에 Windows 글꼴(gulim.ttc·batang.ttc)이 있으면 원본 글꼴을 만든다 (fontgen_ft.h). 실패·취소해도 가져오기는 끝남
      ui.status = "원본 글꼴로 글자를 만드는 중…";
      ui.progress = 0;
      redraw();
      const auto fonts = ft::fontgen::make_fonts_picked(files, out, game == 2 ? ft::Game::FT2 : ft::Game::FT1,
                                                        [&](size_t done, size_t total) {
                                                          if (pump() == ft::ImportScreen::Action::Quit) cancel = true;
                                                          ui.progress = total ? static_cast<double>(done) / total : 0;
                                                          redraw();
                                                          return !cancel;
                                                        });
      if (fonts.found) SDL_Log("원본 글꼴: %s", fonts.made ? "만듦" : fonts.message.c_str());
      return true;
    } catch (const std::exception& e) {
      ui.page = P::Main;
      ui.progress = -1;
      ui.message = cancel ? std::string("가져오기를 멈췄습니다.") : std::string("가져오지 못했습니다: ") + e.what();
      ui.message_error = true;
      SDL_Log("가져오기 실패: %s", e.what());
      return false;
    }
  };

  for (;;) {
    redraw();
    const auto act = pump();
    using A = ft::ImportScreen::Action;
    if (act == A::Quit) return false;
    if (act == A::Info) ui.page = ft::ImportScreen::Page::Info;
    if (act == A::Back) ui.page = ft::ImportScreen::Page::Main;
    if (act == A::PickFolder || act == A::PickZip) {
      ui.message.clear();
      Jni jni;
      // 고르는 동안에도 SDL 이벤트를 처리한다 (앱이 뒤로 가 있다 돌아올 때 화면을 되살리려면)
      jni.start_pick(act == A::PickFolder);
      while (!jni.pick_done()) {
        if (pump() == A::Quit) return false;
        redraw();
        SDL_Delay(30);
      }
      const auto uri = jni.pick_result();
      if (!uri) continue;  // 취소
      std::vector<ft::PickedFile> files;
      if (act == A::PickFolder) {
        ui.page = ft::ImportScreen::Page::Working;
        ui.status = "고른 폴더를 읽는 중…";
        ui.progress = -1;
        redraw();
        files = picked_files(jni.list_tree(*uri));
        ui.page = ft::ImportScreen::Page::Main;
      } else {
        // 파일 하나: ZIP으로 본다 (이름과 상관없이)
        const auto info = jni.file_info(*uri);
        const uint64_t size = info ? std::strtoull(info->c_str(), nullptr, 10) : 0;
        files.push_back({"picked.zip", size, opener(*uri)});
      }
      if (run_import(std::move(files))) return true;
    }
    SDL_Delay(16);
  }
}

}  // namespace android_import
