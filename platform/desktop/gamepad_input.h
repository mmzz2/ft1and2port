// SDL 게임패드 → EventScene::Pad (데스크톱·안드로이드 공용, docs/UI_PLAN.md "게임패드").
//
// - 얼굴 단추는 SDL 라벨(A/B/X/Y)로 고른다. 라벨을 모르는 패드는 자리로: 아래 = A, 오른쪽 = B, 왼쪽 = X, 위 = Y
// - L/R = 어깨 단추, START = START
// - 방향 = 십자 단추와 왼쪽 스틱. 누르고 있으면 0.35초 뒤부터 0.09초마다 반복
#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <cstdlib>
#include <vector>

#include "game/event_scene.h"

class GamepadInput {
 public:
  using Pad = ft::EventScene::Pad;

  ~GamepadInput() {
    if (pad_) SDL_CloseGamepad(pad_);
  }

  // 게임패드 이벤트면 true (out에 버튼을 넣음)
  bool on_event(const SDL_Event& ev, std::vector<Pad>& out) {
    switch (ev.type) {
      case SDL_EVENT_GAMEPAD_ADDED:
        if (!pad_) {
          pad_ = SDL_OpenGamepad(ev.gdevice.which);
          if (pad_) SDL_Log("게임패드 연결: %s", SDL_GetGamepadName(pad_));
        }
        return true;
      case SDL_EVENT_GAMEPAD_REMOVED:
        if (pad_ && SDL_GetGamepadID(pad_) == ev.gdevice.which) {
          SDL_CloseGamepad(pad_);
          pad_ = nullptr;
          held_ = -1;
        }
        return true;
      case SDL_EVENT_GAMEPAD_BUTTON_DOWN: {
        const auto b = static_cast<SDL_GamepadButton>(ev.gbutton.button);
        const int d = dir_of(b);
        if (d >= 0) {
          press_dir(d, out);
          return true;
        }
        Pad p;
        if (map_button(b, p)) out.push_back(p);
        return true;
      }
      case SDL_EVENT_GAMEPAD_BUTTON_UP: {
        const int d = dir_of(static_cast<SDL_GamepadButton>(ev.gbutton.button));
        if (d >= 0 && d == held_ && !stick_) held_ = -1;
        return true;
      }
      case SDL_EVENT_GAMEPAD_AXIS_MOTION: {
        if (ev.gaxis.axis != SDL_GAMEPAD_AXIS_LEFTX && ev.gaxis.axis != SDL_GAMEPAD_AXIS_LEFTY) return true;
        if (ev.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTX) ax_ = ev.gaxis.value;
        else ay_ = ev.gaxis.value;
        constexpr int kOn = 20000, kOff = 12000;
        int d = -1;
        if (ay_ < -kOn) d = 0;
        else if (ay_ > kOn) d = 1;
        else if (ax_ < -kOn) d = 2;
        else if (ax_ > kOn) d = 3;
        if (d >= 0 && (d != held_ || !stick_)) {
          stick_ = true;
          press_dir(d, out);
        } else if (stick_ && std::abs(ax_) < kOff && std::abs(ay_) < kOff) {
          stick_ = false;
          held_ = -1;
        }
        return true;
      }
      default:
        return false;
    }
  }

  // 매 프레임: 누르고 있는 방향 반복
  void tick(std::vector<Pad>& out) {
    if (held_ < 0) return;
    const uint64_t now = SDL_GetTicks();
    if (now < next_) return;
    next_ = now + 90;
    out.push_back(kDirs[held_]);
  }

 private:
  static constexpr Pad kDirs[4] = {Pad::Up, Pad::Down, Pad::Left, Pad::Right};

  static int dir_of(SDL_GamepadButton b) {
    switch (b) {
      case SDL_GAMEPAD_BUTTON_DPAD_UP: return 0;
      case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return 1;
      case SDL_GAMEPAD_BUTTON_DPAD_LEFT: return 2;
      case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return 3;
      default: return -1;
    }
  }

  void press_dir(int d, std::vector<Pad>& out) {
    held_ = d;
    next_ = SDL_GetTicks() + 350;
    out.push_back(kDirs[d]);
  }

  bool map_button(SDL_GamepadButton b, Pad& p) const {
    switch (b) {
      case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER:
      case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: {
        // L과 R을 함께 누르면 L+R (제목 화면 클리어 보너스). 하나만이면 L / R
        const auto other = b == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER ? SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER
                                                                 : SDL_GAMEPAD_BUTTON_LEFT_SHOULDER;
        if (pad_ && SDL_GetGamepadButton(pad_, other)) p = Pad::LR;
        else p = b == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER ? Pad::L : Pad::R;
        return true;
      }
      case SDL_GAMEPAD_BUTTON_START: p = Pad::Start; return true;
      case SDL_GAMEPAD_BUTTON_BACK: p = Pad::Select; return true;  // SELECT (디버그 모드 턴 회복)
      case SDL_GAMEPAD_BUTTON_SOUTH:
      case SDL_GAMEPAD_BUTTON_EAST:
      case SDL_GAMEPAD_BUTTON_WEST:
      case SDL_GAMEPAD_BUTTON_NORTH: break;
      default: return false;
    }
    switch (pad_ ? SDL_GetGamepadButtonLabel(pad_, b) : SDL_GAMEPAD_BUTTON_LABEL_UNKNOWN) {
      case SDL_GAMEPAD_BUTTON_LABEL_A: p = Pad::A; return true;
      case SDL_GAMEPAD_BUTTON_LABEL_B: p = Pad::B; return true;
      case SDL_GAMEPAD_BUTTON_LABEL_X: p = Pad::X; return true;
      case SDL_GAMEPAD_BUTTON_LABEL_Y: p = Pad::Y; return true;
      default: break;
    }
    switch (b) {
      case SDL_GAMEPAD_BUTTON_SOUTH: p = Pad::A; return true;
      case SDL_GAMEPAD_BUTTON_EAST: p = Pad::B; return true;
      case SDL_GAMEPAD_BUTTON_WEST: p = Pad::X; return true;
      case SDL_GAMEPAD_BUTTON_NORTH: p = Pad::Y; return true;
      default: return false;
    }
  }

  SDL_Gamepad* pad_ = nullptr;
  int held_ = -1;  // 누르고 있는 방향 (0 위 1 아래 2 왼쪽 3 오른쪽)
  bool stick_ = false;
  int ax_ = 0, ay_ = 0;
  uint64_t next_ = 0;
};
