// 이벤트 스크립트 VM (data\event%02d.dat).
// 원본: FT1 FUN_0042f3a4 (인터프리터), FUN_0042f0a0 (시작), FT2 FUN_0043d1f0.
// 형식: docs/formats/EVENT.md, 분석: docs/re/EVENT_VM.md
//
// VM은 흐름(명령 읽기, 라벨, 호출, 변수, 비교, 대기, 종료)을 원본대로 실행하고,
// 화면·유닛·소리에 대한 효과는 EventHost에 맡긴다.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "core/bytes.h"
#include "game/text.h"

namespace ft {

// 정적 디코딩 (검증·디스어셈블용). tools/ftlib/event.py와 같은 규칙.
struct EventInstr {
  int offset = 0;
  int op = 0;      // -2 = STOP (명령 시작이 0xFF가 아님)
  int sub = -1;    // op 00의 하위 명령
  bool raw = false;  // 시그니처를 모름
  std::vector<std::string> args;  // 정수는 10진수, 문자열은 's:' + CP949 16진수, 목록은 'L:' + 쉼표
};

struct EventLabel {
  std::string name;
  uint32_t offset = 0;
};

class EventScript {
 public:
  static EventScript parse(Bytes data);
  const Bytes& data() const { return data_; }
  const std::vector<EventLabel>& labels() const { return labels_; }
  size_t code_start() const { return code_start_; }
  // 원본 goto 규칙: 라벨 표에서 이름을 대소문자 무시로 찾는다. 없으면 -1
  int find_label(std::string_view name) const;

  std::vector<EventInstr> decode(Game game) const;

 private:
  Bytes data_;
  std::vector<EventLabel> labels_;
  size_t code_start_ = 0;
};

// VM이 효과를 맡기는 명령 (흐름과 무관한 것). ints/strs는 읽은 순서대로
struct EventCommand {
  int op = 0;
  int sub = -1;
  std::vector<int> ints;
  std::vector<std::string> strs;
  int* flag_out = nullptr;   // 특수 명령이 같음 플래그를 정할 때 0/1을 쓴다 (FT2)
  int* value_out = nullptr;  // FT2 특수 34: 변수에 넣을 값 (시간대 코드)
};

class EventHost {
 public:
  virtual ~EventHost() = default;
  // 유닛 ID 검색 (FT1 FUN_0043f1b3 mode 2). FT2는 24 = 선택된 유닛을 호스트가 바꿔서 처리
  virtual bool unit_exists(int id) = 0;
  // op 04/05: false면 원본처럼 명령을 되돌리고 프레임을 넘긴다
  virtual bool face(bool top, int face, char expr) = 0;
  virtual void text(std::string_view line) = 0;
  // 대기 조건
  virtual bool fading() = 0;            // op 09
  virtual bool unit_busy(int id) = 0;   // op 11 (애니메이션·걷기 중)
  virtual bool scrolling() = 0;         // op 22
  virtual bool bgm_fading() = 0;        // op 1B
  // 모달 대화상자가 열려 있음 (op 31 상점: 원본은 DialogBoxParam 안에서 멈춘다). 열려 있는 동안 명령을 실행하지 않는다
  virtual bool modal_open() { return false; }
  // 나머지 효과
  virtual void command(const EventCommand& c, uint32_t now) = 0;
  // FT2 op 3C: 다른 이벤트 파일 (data\event%02d.dat). 없으면 빈 데이터
  virtual Bytes load_event(int /*n*/) { return {}; }
  // FT2 op 3C로 다른 이벤트 파일을 읽은 뒤 (FUN_0043cfb0 끝부분의 상태 초기화)
  virtual void event_chained() {}
};

class EventVM {
 public:
  enum class State { Idle, Running, Ended };

  explicit EventVM(Game game) : game_(game) {}

  // FUN_0042f0a0: 스크립트와 라벨로 시작. 라벨이 없으면 false
  bool start(EventScript script, std::string_view label);
  // 매 프레임 한 번. 원본처럼 대기 명령에 걸릴 때까지 명령을 실행한다.
  // ctrl = Ctrl 키 (대기 건너뛰기), 반환: 상태
  State step(EventHost& host, uint32_t now, bool ctrl);
  // 클릭·키 입력 (FUN_0042f249): 클릭 대기를 푼다
  void click();
  // 실행을 그만둔다 (게임 종료 뒤 제목 화면으로)
  void stop() {
    state_ = State::Idle;
    click_wait_ = false;
  }

  State state() const { return state_; }
  bool waiting_click() const { return click_wait_; }
  void set_eq(bool v) { eq_ = v; }  // 명령이 끝난 뒤 정해지는 같음 플래그 (FT2 특수 08 예/아니오)
  size_t pc() const { return pc_; }
  const std::array<int16_t, 26>& vars() const { return vars_; }
  std::array<int16_t, 26>& vars_mut() { return vars_; }
  // FT2 변수 (DAT_00462840, 원본 100개)
  std::vector<int16_t>& vars2() { return vars2_; }
  // 실행한 명령 시작 위치 기록 (검증용). 음수 −(n+1)은 FT2 op 3C로 event n 파일로 바뀐 지점
  std::vector<int>& trace() { return trace_; }
  void set_trace(bool on) { tracing_ = on; }
  // 원본이 이벤트를 끝낸 이유 (op 번호, -1 = 0xFF 아님, -3 = 라벨 없음)
  int end_op() const { return end_op_; }
  // FT2 특수 06: 다음 이벤트 번호 (DAT_00449214 = 변수[i])
  int next_event() const { return next_event_; }
  // 한 번 읽고 지운다 (−1 = 없음)
  int take_next_event() {
    const int n = next_event_;
    next_event_ = -1;
    return n;
  }

 private:
  int read_int();
  std::string read_str();
  int read_unit(EventHost& host);  // 못 찾으면 0
  bool jump(std::string_view label);  // 라벨로. 없으면 false (이벤트 종료)
  bool exec(EventHost& host, uint32_t now, bool& yield);  // 명령 하나. false = 종료
  bool special(EventHost& host, int sub, uint32_t now);  // op 00, true = 프레임 넘김

  Game game_;
  EventScript script_;
  State state_ = State::Idle;
  size_t pc_ = 0;
  size_t ret_ = 0;          // DAT_004624a4 (0 = 없음)
  bool has_ret_ = false;
  std::array<int16_t, 26> vars_{};  // DAT_00473eb0 (FT2는 번호로 지정: 아래 vars2_)
  std::vector<int16_t> vars2_ = std::vector<int16_t>(256, 0);
  bool eq_ = false, lt_ = false;    // DAT_00462904, DAT_00462410
  uint32_t wait_until_ = 0;          // DAT_0046248c
  bool click_wait_ = false;          // DAT_00462484
  bool tracing_ = false;
  std::vector<int> trace_;
  int end_op_ = 0;
  uint32_t timer_ = 0;  // FT1 특수 2C/2D, FT2 1B/1C
  int next_event_ = -1;
};

}  // namespace ft
