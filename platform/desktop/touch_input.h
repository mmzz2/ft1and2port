// 터치 → 마우스 (안드로이드·iOS 공통, main.cpp에서 SDL_HINT_TOUCH_MOUSE_EVENTS = 0과 같이 씀).
// 본격 입력은 docs/UI_PLAN.md "안드로이드 입력", iOS는 docs/APPLE_PLAN.md I1:
//   짧게 누름 = 왼쪽 클릭, 0.5초 누르고 있음 = 오른쪽 클릭, 움직이면 왼쪽 끌기,
//   두 손가락 탭 = 오른쪽 클릭 (첫 손가락 자리. iOS에는 뒤로 가기 단추가 없어서, 2026-12-22),
//   안드로이드 뒤로 가기(SDLK_AC_BACK) = 오른쪽 클릭
#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <cstdlib>

namespace touch_input {

// 터치를 마우스 이벤트로 바꿔 이벤트 큐에 넣는다 (SDL_HINT_TOUCH_MOUSE_EVENTS = 0과 같이 씀)
class TouchMouse {
 public:
  explicit TouchMouse(SDL_Window* win) : win_(win) {}

  // 원래 이벤트를 받으면 true (main 루프가 무시해도 됨)
  bool on_event(const SDL_Event& ev) {
    if (ev.type == SDL_EVENT_FINGER_DOWN) {
      if (down_) {
        // 두 번째 손가락: 끌기·길게 누르기 전이면 두 손가락 탭 (손가락을 떼면 오른쪽 클릭). 세 번째부터는 무시
        if (!dragging_ && !long_done_) two_ = true;
        return true;
      }
      down_ = true;
      two_ = false;
      finger_ = ev.tfinger.fingerID;
      to_window(ev.tfinger.x, ev.tfinger.y, x0_, y0_);
      x_ = x0_;
      y_ = y0_;
      t0_ = SDL_GetTicks();
      dragging_ = long_done_ = false;
      push_motion(x_, y_);
      return true;
    }
    if (ev.type == SDL_EVENT_FINGER_MOTION) {
      if (!down_ || ev.tfinger.fingerID != finger_) return true;
      to_window(ev.tfinger.x, ev.tfinger.y, x_, y_);
      if (!dragging_ && !long_done_ && !two_ && (std::abs(x_ - x0_) > slop() || std::abs(y_ - y0_) > slop())) {
        dragging_ = true;  // 끌기 시작: 누른 자리에서 왼쪽 단추 누름
        push_button(x0_, y0_, SDL_BUTTON_LEFT, true, 1);
      }
      push_motion(x_, y_);
      return true;
    }
    if (ev.type == SDL_EVENT_FINGER_UP) {
      if (down_ && two_ && !long_done_) {
        // 두 손가락 탭: 어느 손가락이든 먼저 떼면 첫 손가락 자리에 오른쪽 클릭. 나머지 손가락은 아무것도 하지 않음
        long_done_ = true;
        push_button(x0_, y0_, SDL_BUTTON_RIGHT, true, 1);
        push_button(x0_, y0_, SDL_BUTTON_RIGHT, false, 1);
        if (ev.tfinger.fingerID == finger_) down_ = false;
        return true;
      }
      if (!down_ || ev.tfinger.fingerID != finger_) return true;
      down_ = false;
      to_window(ev.tfinger.x, ev.tfinger.y, x_, y_);
      if (dragging_) {
        push_button(x_, y_, SDL_BUTTON_LEFT, false, 1);
      } else if (!long_done_) {  // 짧게 누름 = 왼쪽 클릭 (두 번 누름 판정은 0.4초 안)
        const uint64_t now = SDL_GetTicks();
        const int clicks = (now - last_tap_ < 400 && std::abs(x_ - tap_x_) < slop() && std::abs(y_ - tap_y_) < slop()) ? 2 : 1;
        last_tap_ = now;
        tap_x_ = x_;
        tap_y_ = y_;
        push_button(x0_, y0_, SDL_BUTTON_LEFT, true, clicks);
        push_button(x0_, y0_, SDL_BUTTON_LEFT, false, clicks);
      }
      return true;
    }
    if (ev.type == SDL_EVENT_KEY_DOWN && ev.key.key == SDLK_AC_BACK) {  // 뒤로 가기 = 오른쪽 클릭 (취소·메뉴)
      push_button(x_, y_, SDL_BUTTON_RIGHT, true, 1);
      push_button(x_, y_, SDL_BUTTON_RIGHT, false, 1);
      return true;
    }
    return false;
  }

  // 매 프레임: 오래 누르고 있으면 오른쪽 클릭
  void tick() {
    if (!down_ || dragging_ || long_done_ || two_) return;
    if (SDL_GetTicks() - t0_ < 500) return;
    long_done_ = true;
    push_button(x0_, y0_, SDL_BUTTON_RIGHT, true, 1);
    push_button(x0_, y0_, SDL_BUTTON_RIGHT, false, 1);
  }

 private:
  float slop() const { return 24.0f; }
  void to_window(float nx, float ny, float& x, float& y) const {
    int w = 0, h = 0;
    SDL_GetWindowSize(win_, &w, &h);
    x = nx * static_cast<float>(w);
    y = ny * static_cast<float>(h);
  }
  void push_motion(float x, float y) {
    SDL_Event e{};
    e.type = SDL_EVENT_MOUSE_MOTION;
    e.motion.windowID = SDL_GetWindowID(win_);
    e.motion.x = x;
    e.motion.y = y;
    SDL_PushEvent(&e);
  }
  void push_button(float x, float y, uint8_t button, bool down, int clicks) {
    SDL_Event e{};
    e.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
    e.button.windowID = SDL_GetWindowID(win_);
    e.button.button = button;
    e.button.down = down;
    e.button.clicks = static_cast<uint8_t>(clicks);
    e.button.x = x;
    e.button.y = y;
    SDL_PushEvent(&e);
  }

  SDL_Window* win_;
  bool down_ = false, dragging_ = false, long_done_ = false, two_ = false;
  SDL_FingerID finger_ = 0;
  float x0_ = 0, y0_ = 0, x_ = 0, y_ = 0, tap_x_ = -1000, tap_y_ = -1000;
  uint64_t t0_ = 0, last_tap_ = 0;
};

}  // namespace touch_input
