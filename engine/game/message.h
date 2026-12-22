// 대화창: 이벤트 명령 04 face_top, 05 face_bottom, 06 text
// (FT1 FUN_0042f3a4, FT2 FUN_0043d1f0 안의 case 4~6). 분석: docs/re/TEXT.md
//
// 원본은 640×480 메시지 레이어(color key 0)에 창·얼굴·글자를 그려 두고 매 프레임 화면 위에
// 덮는다. 위 창은 (8, 20), 아래 창은 (8, 324)에 sprite\system.apd 포즈로 그린 37×7칸 틀이다.
#pragma once

#include <array>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "core/bmp.h"
#include "core/gamefs.h"
#include "core/surface.h"
#include "game/apd.h"
#include "game/scene.h"
#include "game/text.h"

namespace ft {

class MessageBox {
 public:
  MessageBox(const GameFS& fs, FontLibrary& fonts);

  // 얼굴 번호 30 이상 화자를 찾는 함수 (유닛 ID → 유닛). 없으면 이름 없이 그린다
  std::function<const StageUnit*(int unit_id)> find_unit;

  // FT2 화자 14 (주인공)의 이름: 이벤트 op 3D set_string으로 저장된 문자열 (DAT_00462168)
  std::string hero_name;

  enum class Result { Done, Retry };  // Retry: 원본은 명령을 다시 실행하도록 되돌리고 프레임을 넘긴다

  // op 04/05. face = 얼굴 번호 (0 = 지움), expr = 표정 글자 ('a'부터, 없으면 0)
  Result face(bool top, int face, char expr);
  // op 06. CP949 대사 한 줄 ([Cnn] 색, [Snn] 크기)
  void text(std::string_view line);
  // FT1 특수 0A: 화자 없음, 줄 번호 −1 (DAT_00462490 = 0, DAT_004628c0 −= 1)
  void clear_speaker_back_line() {
    speaker_ = 0;
    --line_;
  }
  // 레이어 전체 지움
  void clear();
  // 창이 하나도 없음 (레이어가 모두 color key)
  bool blank() const;

  const Surface8& layer() const { return layer_; }
  Surface8& layer() { return layer_; }  // 글을 직접 쓰는 곳 (FT2 에피소드 제목 FUN_004420b0)
  static constexpr uint8_t kLayerKey = 0;
  // 화면에 덮어 그림 (color key 0)
  void draw(Surface8& screen) const;

  // 화면 팔레트에 반영되는 항목: 시스템 색 0x10~0x1F, 위 얼굴 0xD0~0xDF, 아래 얼굴 0xE0~0xEF.
  // with_common이면 목표 팔레트의 공통 64색(0x90~0xCF, 마지막에 읽은 얼굴 또는 system.apd)도 넣는다.
  // 원본은 얼굴을 읽을 때 이 색을 목표 팔레트에 넣는다 (EventScene::face). 반영은 다음 페이드 때 (FT2 CG 중이면 곧바로).
  void apply_palette(Palette& pal, bool with_common = false) const;
  // system.apd 팔레트 전체 (재배치 후). 원본은 0x90~0xCF, 0x10~0x1F를 목표 팔레트에 넣는다
  const Palette& system_palette() const { return system_pal_; }
  // 그 창에 지금 띄운 얼굴 번호 (얼굴 그림을 읽었을 때만 0이 아님)
  int shown_face(bool top) const { return shown_[top ? 1 : 0]; }

  TextRenderer& text_renderer() { return text_; }
  Game game() const { return game_; }

  // 화자 이름 (얼굴 번호 1~29). 없으면 빈 문자열
  std::string speaker_name(int face) const;
  // 유닛 이름 (FUN_0043e8f3): 유닛 번호가 10이거나 29보다 크면 종족 이름, 아니면 화자 이름 표
  std::string unit_display_name(const StageUnit& u) const;

 private:
  void draw_frame(int x, int y, int w, int h);
  void text_ft2(std::string_view line);
  bool load_face(int face, char expr, bool top, IndexedImage& out) const;

  const GameFS& fs_;
  Game game_;
  TextRenderer text_;
  SpriteSheet system_;
  Surface8 layer_;
  Palette system_pal_{};
  Palette common_pal_{};  // 목표 팔레트 0x90~0xCF
  Palette face_pal_[2]{};  // [0] 아래, [1] 위
  bool face_pal_set_[2] = {false, false};
  std::vector<std::string> race_names_;

  // 원본 전역 상태 (FT1 / FT2 주소)
  int box_ = 0;          // DAT_004628b4 / DAT_004621c8: 1 = 위 창, 0 = 아래 창
  int speaker_ = 0;      // DAT_00462490 / DAT_004621ac: 마지막 얼굴 명령의 번호
  int line_ = 0;         // FT1 DAT_004628c0: 줄 번호
  int y_ = 0;            // FT2 DAT_004620c8: 다음 줄 y (0이면 이름부터)
  int text_col_ = 0x22;  // DAT_004624a8 / DAT_00462154: 얼굴이 있으면 0x14
  int shown_[2] = {0, 0};  // [0] 아래, [1] 위: 표시 중인 얼굴
};

// 이벤트 VM이 생기기 전까지 쓰는 대화 미리보기 스크립트 (tools/dialog_extract.py가 만든다).
// 한 줄에 명령 하나: "face_top <n> <expr>", "face_bottom <n> <expr>", "text <CP949 16진수>",
// "name <CP949 16진수>" (FT2 op 3D, 주인공 이름), "click"
struct DialogStep {
  enum class Kind { FaceTop, FaceBottom, Text, SetName, Click } kind = Kind::Click;
  int face = 0;
  char expr = 0;
  std::string text;
};
std::vector<DialogStep> parse_dialog_script(std::string_view src);

// 다음 click까지 실행한다. Retry가 나오면 그 프레임은 멈추고 다음 호출에 같은 명령을 다시 실행한다.
class DialogPlayer {
 public:
  explicit DialogPlayer(std::vector<DialogStep> steps) : steps_(std::move(steps)) {}
  // 한 프레임 실행. click에 도달하면 true (pos는 click 다음으로)
  bool step_frame(MessageBox& box);
  bool finished() const { return pos_ >= steps_.size(); }
  size_t position() const { return pos_; }

 private:
  std::vector<DialogStep> steps_;
  size_t pos_ = 0;
};

}  // namespace ft
