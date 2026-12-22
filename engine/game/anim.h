// APD 애니메이션 컴파일러와 재생기.
// 원본 FT1 함수를 그대로 옮긴 tools/ftlib/apdanim.py의 C++ 판 (원본 기계어 대조 완료).
//   컴파일: FUN_004463bf, FUN_0044655f 등   재생: FUN_0040c9f1, FUN_0040daab, FUN_0040dd0c, FUN_0040ddd3
#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace ft {

struct AnimFrame {
  int16_t duration = 0;  // ms
  int16_t pose = 0;
  int16_t param = 0;  // (n) 매개변수, 없으면 -1
  uint8_t pflag = 0;  // (#n)이면 1, 없으면 0xFF
  uint8_t flip = 0;   // 비트0 좌우, 비트1 상하
  uint8_t marker = 0;  // A~D = 1~4
  bool operator==(const AnimFrame& o) const {
    return duration == o.duration && pose == o.pose && param == o.param && pflag == o.pflag &&
           flip == o.flip && marker == o.marker;
  }
};

struct AnimStep {
  int16_t first = 0, count = 0;  // 프레임 표
  float vx = 0, vy = 0;          // px/ms
  int16_t dx = 0, dy = 0;
  uint8_t no_move = 0;
};

struct AnimRec {
  int16_t first = 0, count = 0;  // 단계 표
  int16_t name_id = 0;
};

// 원본 전역 표에 해당. APD 하나(또는 여러 개)의 컴파일 결과를 담는다.
struct AnimTables {
  std::vector<AnimRec> anims;  // 슬롯 인덱스
  std::vector<AnimStep> steps;
  std::vector<AnimFrame> frames;
  std::vector<std::string> names;  // 이름 표 (대소문자 무시)

  int name_id(const std::string& name, bool register_new);
};

// FUN_0040bf0c: 애니메이션의 표시 프레임(A~D)을 (프레임 순번, 표시 1~4)로. 순번은 모든 단계의 프레임을 이어 센 것
std::vector<std::pair<int, int>> anim_markers(const AnimTables& t, int anim);
// FUN_0040bdfe: 애니메이션 전체 프레임 수
int anim_frame_count(const AnimTables& t, int anim);

// FUN_004463bf: APD의 애니메이션들을 역순으로 컴파일해 first_slot부터 넣는다.
// anims: (이름, 스크립트). 실패하면 false (원본도 그 APD의 애니메이션을 쓰지 못함).
bool compile_apd(AnimTables& t, int first_slot, const std::vector<std::pair<std::string, std::string>>& anims);

enum AnimFlags : uint8_t {
  kAnimPlay = 0x01,
  kAnimLoop = 0x02,
  kAnimFlipX = 0x10,
  kAnimFlipY = 0x20,
  kAnimKeepMove = 0x40,
  kAnimStatic = 0x80,  // 재생하지 않고 첫 프레임만
};

class AnimPlayer {
 public:
  void start(const AnimTables& t, int anim, uint8_t flags);
  // 화면 갱신마다 호출 (now: ms). 바뀌었으면 true.
  bool update(const AnimTables& t, uint32_t now, bool timing = true);

  int pose() const { return pose_; }
  int draw_flip() const;  // 프레임 뒤집기 XOR 스프라이트 반전 (FUN_0040e00b)
  // 남은 이동량을 지운다 (엔진: 돌격이 끝난 공격자를 끝 칸에 세울 때)
  void clear_move() { acc_x_ = acc_y_ = disp_x_ = disp_y_ = 0; }
  int disp_x() const { return disp_x_; }
  int disp_y() const { return disp_y_; }
  bool playing() const { return flags_ & kAnimPlay; }
  bool active() const { return active_ != 0; }
  int anim() const { return anim_; }
  // 인스턴스 +0x54: 재생한 프레임 수 (FUN_0040bdb7). 전투 애니메이션의 연결 시각 기준
  int counter() const { return counter_; }
  // FUN_0040ce12(slot, x, y): 표시 오프셋(인스턴스 +0x36, +0x38)을 직접 정함
  void set_offset(int16_t x, int16_t y) {
    disp_x_ = x;
    disp_y_ = y;
  }
  uint8_t flags() const { return flags_; }
  // FUN_0040cf2d(slot, 0x80): 재생 중(mode & 2)이면 재생·고정 플래그를 지우고 현재 프레임에 멈춘다
  void pause() {
    if (mode_ & 2) {
      flags_ &= 0x7E;
      active_ = 0;
    }
  }
  // FUN_0040cf2d(slot, 1) (FT2 FUN_0042e0f0): 재생 플래그를 다시 켠다
  void resume() { set_play(1); }
  // FUN_0040c7f1(slot, pose, flip): 시트의 포즈 하나를 멈춘 채로 (모드 1: 재생 플래그의 반전은 쓰지 않음)
  void show_pose(int pose, int flip) {
    pose_ = static_cast<int16_t>(pose);
    flip_ = static_cast<uint8_t>(flip);
    mode_ = 1;
    flags_ = 0;
    active_ = 0;
    acc_x_ = acc_y_ = disp_x_ = disp_y_ = 0;
    elapsed_ = 0;
    t0_ = 0;
  }
  // FUN_0040cf2d(slot, p): 0x80이면 재생·고정을 지우고, 아니면 플래그에 더한다. 재생 비트로 활성
  void set_play(uint8_t p) {
    if (!(mode_ & 2)) return;
    if (p & 0x80) flags_ &= 0x7E;
    else flags_ |= p;
    active_ = (flags_ & 1) ? 1 : 0;
  }

  // 검증용 상태 덤프 순서: step frame counter acc_x acc_y disp_x disp_y t0 elapsed flags mode pose flip active
  std::vector<long long> state() const;

 private:
  bool advance(const AnimTables& t);
  bool next_step(const AnimTables& t, const AnimStep& old);

  int anim_ = 0, step_ = 0, frame_ = 0, counter_ = 0;
  int16_t acc_x_ = 0, acc_y_ = 0, disp_x_ = 0, disp_y_ = 0;
  uint32_t t0_ = 0;
  int32_t elapsed_ = 0;
  uint8_t flags_ = 0, mode_ = 2;
  int16_t pose_ = 0;
  uint8_t flip_ = 0;
  uint8_t active_ = 0;
};

}  // namespace ft
