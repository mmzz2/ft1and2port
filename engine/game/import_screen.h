// 공개판 가져오기 화면 (docs/PUBLIC_DIST_PLAN.md 3.2): 앱에 올바른 데이터가 없을 때만 뜬다.
//
// 그리기와 누른 곳 판정만 한다. 폴더 고르기(SAF)·가져오기 실행은 플랫폼 쪽(platform/desktop/android_import.h)이
// 하고, 결과 문장·진행을 여기에 넣는다. 글은 UTF-8로 받아 그릴 때 CP949로 바꾼다 (엔진 글꼴).
// 화면 640×480, 글꼴은 앱 글꼴 폴더의 gulim_b 16 (공개판: Noto Sans KR).
#pragma once

#include <string>
#include <vector>

#include "core/bmp.h"
#include "core/font.h"
#include "core/import.h"
#include "core/surface.h"

namespace ft {

class ImportScreen {
 public:
  enum class Page { Main, Info, Working };
  enum class Action { None, PickFolder, PickZip, Info, Back, Quit };

  // game = 1/2, version = 앱 판 ("1.0.0")
  ImportScreen(int game, std::string version);

  ImportOptions options;
  Page page = Page::Main;
  std::string message;  // 아래 알림 (UTF-8). 빈 글이면 없음
  bool message_error = false;
  std::string status;     // 작업 중 글 (UTF-8)
  double progress = -1;   // 0~1, 음수면 막대 없음

  // 왼쪽 클릭. 선택 상자는 여기서 바꾼다
  Action click(int x, int y);
  void draw(Surface8& dst, FontLibrary& fonts) const;
  static Palette palette();

 private:
  struct Button {
    Rect r;
    const char* label;  // UTF-8
    Action action;
  };
  std::vector<Button> buttons() const;
  Rect voice_box() const { return {32, 278, 260, 24}; }
  Rect hard_box() const { return {320, 278, 290, 24}; }

  int game_;
  std::string version_;
};

}  // namespace ft
