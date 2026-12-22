#include "game/event.h"

#include <climits>
#include <cstring>
#include <map>

namespace ft {

namespace {

// 명령 인자 시그니처 (tools/ftlib/event.py와 같음)
//   i 정수, U 유닛 참조, s 문자열, I 얼굴(정수 + 0이 아니면 문자열), V FT1 변수 대입,
//   L 0 이하까지 정수 목록, C 특수(하위 명령 + SPECIAL), M FT2 특수 0x63 모드
const std::map<int, const char*>& op_sigs(Game g) {
  static const std::map<int, const char*> ft1 = {
      {0x00, "C"},     {0x01, "i"},   {0x02, "i"},   {0x03, "i"},   {0x04, "I"},  {0x05, "I"},  {0x06, "s"},
      {0x07, "Us"},    {0x08, "Usi"}, {0x09, ""},    {0x0A, "i"},   {0x0B, "i"},  {0x0C, "ii"}, {0x0D, "U"},
      {0x0E, "i"},     {0x0F, "ii"},  {0x10, "s"},   {0x11, "U"},   {0x12, "iiiii"}, {0x13, "siii"},
      {0x14, "iii"},   {0x15, "U"},   {0x16, "ii"},  {0x17, "ii"},  {0x18, "i"},  {0x19, "Uss"}, {0x1A, "U"},
      {0x1B, ""},      {0x1C, "Uii"}, {0x1D, ""},    {0x1E, ""},    {0x1F, "Ui"}, {0x20, "s"},  {0x21, "U"},
      {0x22, ""},      {0x23, ""},    {0x24, ""},    {0x25, "UU"},  {0x26, "Uii"}, {0x27, "is"}, {0x28, "is"},
      {0x29, "V"},     {0x2A, "si"},  {0x2B, "si"},  {0x2C, "si"},  {0x2D, ""},   {0x2E, "s"},  {0x2F, ""},
      {0x30, ""},      {0x31, "L"},   {0x32, "si"},  {0x33, ""},    {0x34, "i"},  {0x35, ""},   {0xFF, ""},
  };
  static const std::map<int, const char*> ft2 = [] {
    auto m = ft1;
    for (int op : {0x29, 0x2A, 0x2B, 0x2C}) m[op] = "ii";  // FT2는 변수를 번호로 지정
    m[0x36] = "";
    for (int op : {0x37, 0x38, 0x39, 0x3A}) m[op] = "ii";
    m[0x3B] = "si";
    m[0x3C] = "is";
    m[0x3D] = "s";
    m[0x3E] = "s";
    m[0x3F] = "U";
    return m;
  }();
  return g == Game::FT1 ? ft1 : ft2;
}

// 특수(op 00) 하위 명령 시그니처. FT1은 FUN_00432cce에서 확인, 표에 없으면 인자 없음.
// FT2는 데이터 통계로 추정 (exe 미확인), 표에 없으면 알 수 없음.
const std::map<int, const char*>& special_sigs(Game g) {
  static const std::map<int, const char*> ft1 = {
      {0x02, "U"}, {0x03, "Ui"}, {0x05, "Ui"}, {0x09, "i"}, {0x0D, "U"}, {0x0F, "U"}, {0x10, "U"},
      {0x11, "U"}, {0x12, "U"},  {0x13, "U"},  {0x18, "U"}, {0x1A, "ii"}, {0x1C, "i"}, {0x1F, "U"},
      {0x20, "U"}, {0x21, "U"},  {0x22, "i"},  {0x27, "i"}, {0x28, "i"}, {0x29, "i"}, {0x2A, "i"},
      {0x2D, "i"}, {0x2E, "i"},  {0x30, "i"},  {0x31, "i"}, {0x33, "s"}, {0x34, "i"}, {0x36, "i"},
  };
  // FT2: FUN_0043f1c0에서 확인. 표에 없는 하위 명령은 인자 없음
  static const std::map<int, const char*> ft2 = {
      {0x02, "Ui"}, {0x03, "Ui"}, {0x04, "ii"}, {0x05, "U"},  {0x06, "i"},  {0x07, "i"},  {0x08, "s"},
      {0x09, "ii"}, {0x0A, "i"},  {0x0B, "U"},  {0x0D, "Ui"}, {0x0E, "Ui"}, {0x0F, "Ui"}, {0x10, "U"},
      {0x11, "U"},  {0x12, "i"},  {0x16, "i"},  {0x17, "i"},  {0x18, "i"},  {0x19, "i"},  {0x1A, "Us"},
      {0x1C, "i"},  {0x1D, "ii"}, {0x1E, "i"},  {0x1F, "U"},  {0x21, "Ui"}, {0x22, "i"},  {0x24, "U"},
      {0x25, "Ui"}, {0x26, "i"},  {0x2B, "U"},  {0x2C, "i"},  {0x2D, "i"},  {0x2E, "U"},  {0x2F, "U"},
      {0x30, "U"},  {0x31, "i"},  {0x33, "i"},  {0x34, "i"},
  };
  return g == Game::FT1 ? ft1 : ft2;
}

std::string hex(const std::string& s) {
  static const char* d = "0123456789abcdef";
  std::string o = "s:";
  for (unsigned char c : s) {
    o += d[c >> 4];
    o += d[c & 15];
  }
  return o;
}

struct DecodeError {};
struct SkipRest {};

class Reader {
 public:
  Reader(const Bytes& d, size_t p) : d_(&d), p_(p) {}
  size_t pos() const { return p_; }
  int i() {
    if (p_ >= d_->size()) throw DecodeError{};
    const uint8_t b = (*d_)[p_];
    if (b == 0x80) {
      if (p_ + 5 > d_->size()) throw DecodeError{};
      const int v = rd_i32(*d_, p_ + 1);
      p_ += 5;
      return v;
    }
    ++p_;
    return static_cast<int8_t>(b);
  }
  std::string s() {
    size_t j = p_;
    while (j < d_->size() && (*d_)[j] != 0) ++j;
    if (j >= d_->size()) throw DecodeError{};
    std::string r(reinterpret_cast<const char*>(d_->data() + p_), j - p_);
    p_ = j + 1;
    return r;
  }
  void sig(const char* sg, std::vector<std::string>& out) {
    try {
      run(sg, out);
    } catch (const SkipRest&) {
    }
  }

 private:
  void run(const char* sg, std::vector<std::string>& out) {
    for (const char* t = sg; *t; ++t) {
      switch (*t) {
        case 'i': out.push_back(std::to_string(i())); break;
        case 's': out.push_back(hex(s())); break;
        case 'I': {
          const int v = i();
          out.push_back(std::to_string(v));
          if (v != 0) out.push_back(hex(s()));
          break;
        }
        case 'U': {
          const int v = i();
          out.push_back(std::to_string(v));
          if (v == 0) throw SkipRest{};
          break;
        }
        case 'V':
          out.push_back(hex(s()));
          if (p_ < d_->size() && (*d_)[p_] >= 0x61 && (*d_)[p_] <= 0x7A) out.push_back(hex(s()));
          else out.push_back(std::to_string(i()));
          break;
        case 'L': {
          std::string l = "L:";
          bool first = true;
          for (;;) {
            const int v = i();
            if (v == 0) break;
            if (!first) l += ',';
            l += std::to_string(v);
            first = false;
          }
          out.push_back(l);
          break;
        }
        default: throw DecodeError{};
      }
    }
  }
  const Bytes* d_;
  size_t p_;
};

int ci_compare(std::string_view a, const char* b) {  // lstrcmpiA (ASCII 범위)
  size_t i = 0;
  for (;; ++i) {
    unsigned char x = i < a.size() ? static_cast<unsigned char>(a[i]) : 0;
    unsigned char y = static_cast<unsigned char>(b[i]);
    if (x >= 'A' && x <= 'Z') x = static_cast<unsigned char>(x + 32);
    if (y >= 'A' && y <= 'Z') y = static_cast<unsigned char>(y + 32);
    if (x != y) return x < y ? -1 : 1;
    if (x == 0) return 0;
  }
}

}  // namespace

EventScript EventScript::parse(Bytes data) {
  EventScript s;
  s.data_ = std::move(data);
  const Bytes& d = s.data_;
  size_t i = 0, end = d.size();
  while (i < end) {
    size_t j = i;
    while (j < d.size() && d[j] != 0) ++j;
    if (j + 5 > d.size()) throw FormatError("event: 라벨 표가 잘림");
    EventLabel l;
    l.name.assign(reinterpret_cast<const char*>(d.data() + i), j - i);
    l.offset = rd_u32(d, j + 1);
    s.labels_.push_back(l);
    i = j + 5;
    end = std::min<size_t>(end, l.offset);
  }
  if (i != end) throw FormatError("event: 라벨 표 끝과 코드 시작이 다름");
  s.code_start_ = i;
  return s;
}

int EventScript::find_label(std::string_view name) const {
  // 원본: 버퍼 처음부터 "이름\0 + u32"를 넘기며 찾고, 항목 첫 바이트가 0xFF면 실패
  size_t p = 0;
  const Bytes& d = data_;
  while (p < d.size()) {
    const char* entry = reinterpret_cast<const char*>(d.data() + p);
    if (ci_compare(name, entry) == 0) {
      const size_t len = std::strlen(entry);
      return static_cast<int>(rd_u32(d, p + len + 1));
    }
    if (d[p] == 0xFF) return -1;
    p += std::strlen(entry) + 5;
  }
  return -1;
}

std::vector<EventInstr> EventScript::decode(Game game) const {
  const auto& ops = op_sigs(game);
  const auto& specials = special_sigs(game);
  const bool default_empty = true;  // 두 게임 모두 표에 없는 하위 명령은 인자 없음
  std::vector<EventInstr> out;
  const Bytes& d = data_;
  const size_t n = d.size();
  auto resync = [&](size_t at) {
    while (at < n && d[at] != 0xFF) ++at;
    return at;
  };
  size_t p = code_start_;
  while (p < n) {
    if (d[p] != 0xFF) {
      EventInstr st;
      st.offset = static_cast<int>(p);
      st.op = -2;
      st.raw = true;
      out.push_back(st);
      p = resync(p);
      continue;
    }
    if (p + 1 >= n) {
      EventInstr st;
      st.offset = static_cast<int>(p);
      st.op = -2;
      st.raw = true;
      out.push_back(st);
      break;
    }
    EventInstr ins;
    ins.offset = static_cast<int>(p);
    ins.op = d[p + 1];
    Reader r(d, p + 2);
    bool ok = false;
    auto it = ops.find(ins.op);
    if (it != ops.end()) {
      try {
        if (std::strcmp(it->second, "C") == 0) {
          if (p + 2 < n) {
            const int sub = d[p + 2];
            auto sit = specials.find(sub);
            const char* csig = sit != specials.end() ? sit->second : (default_empty ? "" : nullptr);
            if (csig) {
              r = Reader(d, p + 3);
              ins.sub = sub;
              r.sig(csig, ins.args);
              ok = true;
            }
          }
        } else {
          r.sig(it->second, ins.args);
          ok = true;
        }
      } catch (const DecodeError&) {
        ok = false;
      }
    }
    if (ok) {
      out.push_back(ins);
      p = r.pos();
    } else {
      ins.args.clear();
      ins.sub = -1;
      ins.raw = true;
      out.push_back(ins);
      p = resync(p + 2);
    }
  }
  return out;
}

// ---------------------------------------------------------------- VM

int EventVM::read_int() {
  const Bytes& d = script_.data();
  if (pc_ >= d.size()) return 0;
  if (d[pc_] == 0x80 && pc_ + 5 <= d.size()) {
    const int v = rd_i32(d, pc_ + 1);
    pc_ += 5;
    return v;
  }
  return static_cast<int8_t>(d[pc_++]);
}

std::string EventVM::read_str() {
  const Bytes& d = script_.data();
  size_t j = pc_;
  while (j < d.size() && d[j] != 0) ++j;
  std::string s(reinterpret_cast<const char*>(d.data() + pc_), j - pc_);
  pc_ = std::min(j + 1, d.size());
  return s;
}

int EventVM::read_unit(EventHost& host) {
  const int id = read_int();
  return host.unit_exists(id) ? id : 0;
}

bool EventVM::jump(std::string_view label) {
  const int off = script_.find_label(label);
  if (off < 0) return false;
  pc_ = static_cast<size_t>(off);
  return true;
}

bool EventVM::start(EventScript script, std::string_view label) {
  script_ = std::move(script);
  // FUN_0042f0a0의 초기화
  has_ret_ = false;
  wait_until_ = 0;
  click_wait_ = false;
  end_op_ = 0;
  if (!jump(label)) {
    state_ = State::Ended;
    end_op_ = -3;
    return false;
  }
  state_ = State::Running;
  return true;
}

void EventVM::click() {
  // FUN_0042f249 (WM_KEYDOWN, 클릭): 클릭 대기 중이면 풀고 대기 시간도 지운다
  if (click_wait_) {
    click_wait_ = false;
    wait_until_ = 0;
  }
}

EventVM::State EventVM::step(EventHost& host, uint32_t now, bool ctrl) {
  if (state_ != State::Running) return state_;
  // Ctrl을 누르고 있으면 클릭 대기 중에 클릭을 보낸다 (SendMessage WM_LBUTTONDOWN)
  if (click_wait_ && ctrl) click();
  if (wait_until_ != 0) {
    if (now < wait_until_ && !ctrl) return state_;
    wait_until_ = 0;
  }
  if (click_wait_) return state_;
  if (host.modal_open()) return state_;
  for (;;) {
    bool yield = false;
    if (!exec(host, now, yield)) {
      state_ = State::Ended;
      return state_;
    }
    // 명령이 대화상자·글 상자·비주얼 장면을 열었으면 원본처럼 그 자리에서 멈춘다 (원본은 그 안에서 모달 루프)
    if (yield || host.modal_open()) return state_;
  }
}

bool EventVM::exec(EventHost& host, uint32_t now, bool& yield) {
  const Bytes& d = script_.data();
  const size_t start = pc_;
  if (pc_ >= d.size() || d[pc_] != 0xFF) {
    end_op_ = -1;
    return false;
  }
  if (pc_ + 1 >= d.size()) {
    end_op_ = -1;
    return false;
  }
  const int op = d[pc_ + 1];
  pc_ += 2;
  if (tracing_) trace_.push_back(static_cast<int>(start));
  const bool ft2 = game_ == Game::FT2;
  EventCommand c;
  c.op = op;
  auto emit = [&] { host.command(c, now); };

  switch (op) {
    case 0x00: {
      const int sub = read_int();
      if (special(host, sub, now)) yield = true;
      return state_ != State::Ended;
    }
    case 0x01:
      wait_until_ = now + static_cast<uint32_t>(read_int());
      yield = true;
      return true;
    default:
      break;
  }

  switch (op) {
    case 0x02:
    case 0x03:
    case 0x0A:
    case 0x0B:
    case 0x0E:  // 02 = 목표 팔레트로 페이드 (밝아짐), 03 = 검정으로, 0A 맵, 0B 유닛 배치, 0E BGM
      c.ints.push_back(read_int());
      emit();
      return true;
    case 0x04:
    case 0x05: {
      const size_t at = start;
      const int face = read_int();
      char expr = 0;
      if (face != 0) {
        expr = static_cast<char>(d[pc_]);
        // 원본은 글자 1바이트 + NUL을 건너뛴다 (pc += 2)
      }
      if (!host.face(op == 0x04, face, expr)) {
        pc_ = at;  // 다른 얼굴이 떠 있었음: 지우고 다음 프레임에 다시
        yield = true;
        return true;
      }
      if (face != 0) pc_ += 2;
      return true;
    }
    case 0x06: {
      const std::string s = read_str();
      host.text(s);
      return true;
    }
    case 0x07: {
      const int u = read_unit(host);
      if (!u) return true;
      c.ints.push_back(u);
      c.strs.push_back(read_str());
      emit();
      return true;
    }
    case 0x08: {
      const int u = read_unit(host);
      if (!u) return true;
      c.ints.push_back(u);
      c.strs.push_back(read_str());
      c.ints.push_back(read_int());
      emit();
      return true;
    }
    case 0x09:
      if (host.fading()) {
        pc_ = start;
        yield = true;
      }
      return true;
    case 0x0C:
    case 0x0F:
    case 0x16:
    case 0x17:
      c.ints.push_back(read_int());
      c.ints.push_back(read_int());
      emit();
      return true;
    case 0x0D:
    case 0x15:
    case 0x21: {
      if (ft2 && op == 0x21) {  // FT2: 유닛이 없으면 그 번호로 새로 만든다 (FUN_0043d1f0 case 0x21)
        c.ints.push_back(read_int());
        emit();
        return true;
      }
      const int u = read_unit(host);
      if (!u) return true;
      c.ints.push_back(u);
      emit();
      return true;
    }
    case 0x10:
      c.strs.push_back(read_str());
      emit();
      return true;
    case 0x11: {
      const int u = read_unit(host);
      if (!u) return true;
      if (host.unit_busy(u)) {
        pc_ = start;
        yield = true;
        return true;
      }
      c.ints.push_back(u);
      emit();  // 원본: 대기가 끝나면 서 있는 모습으로 다시 만듦 (FUN_0043e288)
      return true;
    }
    case 0x12:
      for (int k = 0; k < 5; ++k) c.ints.push_back(read_int());
      emit();
      return true;
    case 0x13:
      c.strs.push_back(read_str());
      [[fallthrough]];
    case 0x14:
      for (int k = 0; k < 3; ++k) c.ints.push_back(read_int());
      emit();
      return true;
    case 0x18: {
      const int t = read_int();
      if (t > 0) wait_until_ = now + static_cast<uint32_t>(t);
      click_wait_ = true;
      yield = true;
      return true;
    }
    case 0x19: {
      const int u = read_unit(host);
      if (!u) return true;
      c.ints.push_back(u);
      c.strs.push_back(read_str());
      c.strs.push_back(read_str());
      emit();
      return true;
    }
    case 0x1A:
      read_unit(host);
      return true;
    case 0x1B:
      if (host.bgm_fading()) {
        pc_ = start;
        yield = true;
        return true;
      }
      emit();
      return true;
    case 0x1C:
    case 0x26: {
      const int u = read_unit(host);
      if (!u) return true;
      c.ints.push_back(u);
      c.ints.push_back(read_int());
      c.ints.push_back(read_int());
      emit();
      return true;
    }
    case 0x1E:  // 적 정리: 변수 a~y 초기화 (memset 0x32), 나머지는 호스트
      std::fill(vars_.begin(), vars_.begin() + 25, int16_t{0});
      emit();
      return true;
    case 0x1D:
      emit();
      if (game_ == Game::FT1) {  // FT1: 스테이지 제목을 보이고 클릭을 기다린 뒤(FUN_00408c41) 회복·저장 (호스트)
        click_wait_ = true;
        yield = true;
      }
      return true;
    case 0x23:
    case 0x35:
      emit();
      return true;
    case 0x1F: {
      const int u = read_unit(host);
      if (!u) return true;
      c.ints.push_back(u);
      c.ints.push_back(read_int());
      emit();
      return true;
    }
    case 0x20: {
      const std::string label = read_str();
      if (!jump(label)) {
        end_op_ = -3;
        return false;
      }
      return true;
    }
    case 0x22:
      if (host.scrolling()) pc_ = start;
      yield = true;  // 원본은 스크롤이 끝나도 한 프레임 넘긴다
      return true;
    case 0x25: {
      const int a = read_unit(host);
      if (!a) return true;
      const int b = read_unit(host);
      if (!b) return true;
      c.ints = {a, b};
      emit();
      return true;
    }
    case 0x27:
    case 0x28: {
      const bool want = read_int() != 0;
      const bool flag = op == 0x27 ? eq_ : lt_;
      if (want == flag) {
        const std::string label = read_str();
        if (!jump(label)) {
          end_op_ = -3;
          return false;
        }
      } else {
        read_str();
      }
      return true;
    }
    case 0x29:
    case 0x2A:
    case 0x2B:
    case 0x2C: {
      if (ft2) {  // FT2: 변수 번호, 값 (ii)
        const int idx = read_int();
        const int v = read_int();
        if (idx < 0 || idx >= static_cast<int>(vars2_.size())) return true;
        int16_t& var = vars2_[static_cast<size_t>(idx)];
        if (op == 0x29) var = static_cast<int16_t>(v);
        else if (op == 0x2A) var = static_cast<int16_t>(var + v);
        else if (op == 0x2B) var = static_cast<int16_t>(var - v);
        else {
          eq_ = var == v;
          lt_ = var < v;
        }
        return true;
      }
      const int idx = d[pc_] - 'a';
      if (idx < 0 || idx >= 26) return true;  // 원본: 이름이 a~z가 아니면 아무것도 읽지 않음
      read_str();
      if (op == 0x29) {
        const uint8_t b = pc_ < d.size() ? d[pc_] : 0;
        if (b < 'a' || b > 'z') {
          vars_[static_cast<size_t>(idx)] = static_cast<int16_t>(read_int());
        } else {
          // 원본은 DAT_00473dee + b*2 = vars[b - 'a'] (b = 다른 변수 이름 첫 글자)
          vars_[static_cast<size_t>(idx)] = vars_[static_cast<size_t>(b - 'a')];
          read_str();
        }
      } else {
        const int v = read_int();
        int16_t& var = vars_[static_cast<size_t>(idx)];
        if (op == 0x2A) var = static_cast<int16_t>(var + static_cast<int16_t>(v));
        else if (op == 0x2B) var = static_cast<int16_t>(var - static_cast<int16_t>(v));
        else {
          eq_ = var == v;
          lt_ = var < v;
        }
      }
      return true;
    }
    case 0x2D:
      // FT1 memset(DAT_00473eb0, 0, 0x32): a~y 25개 (z는 남음). FT2 DAT_00462840을 dword 0x32개 = 100개
      std::fill(vars_.begin(), vars_.begin() + 25, int16_t{0});
      std::fill(vars2_.begin(), vars2_.begin() + 100, int16_t{0});
      return true;
    case 0x2E: {
      const std::string label = read_str();
      ret_ = pc_;
      has_ret_ = true;
      if (!jump(label)) {
        end_op_ = -3;
        return false;
      }
      return true;
    }
    case 0x2F:
      // 원본: 저장된 복귀 주소로 (없으면 NULL 포인터 → 원본은 비정상. 여기서는 종료)
      if (!has_ret_) {
        end_op_ = 0x2F;
        return false;
      }
      pc_ = ret_;
      has_ret_ = false;
      return true;
    case 0x30:
    case 0x33:
      emit();
      return true;
    case 0x31: {  // 상점: 0 이하가 나올 때까지 아이템 번호. 다이얼로그 후 프레임 넘김
      for (;;) {
        const int v = read_int();
        if (v <= 0) break;
        c.ints.push_back(v);
      }
      emit();
      yield = true;
      return true;
    }
    case 0x32:
      c.strs.push_back(read_str());
      c.ints.push_back(read_int());
      emit();
      return true;
    case 0x34:
      c.ints.push_back(read_int());
      emit();
      yield = true;  // 원본: 지도 화면 모드로 바꾸고 인터프리터를 빠져나감 (return 1). 이후는 호스트가 처리
      return true;
    default:
      break;
  }

  if (ft2) {
    switch (op) {
      case 0x36:  // 이벤트를 끝내고 마을 화면으로 (return 0)
        emit();
        end_op_ = 0x36;
        return false;
      case 0x37: case 0x38: case 0x39: case 0x3A: {  // 변수 비트 켜기·끄기·뒤집기·검사
        const int idx = read_int();
        const int bit = read_int();
        if (idx < 0 || idx >= static_cast<int>(vars2_.size())) return true;
        int16_t& v = vars2_[static_cast<size_t>(idx)];
        const int m = 1 << (bit & 0x1F);
        if (op == 0x37) v = static_cast<int16_t>(v | m);
        else if (op == 0x38) v = static_cast<int16_t>(v & ~m);
        else if (op == 0x39) v = static_cast<int16_t>(v ^ m);
        else eq_ = (v & m) != 0;
        return true;
      }
      case 0x3B:
        c.strs.push_back(read_str());
        c.ints.push_back(read_int());
        emit();
        return true;
      case 0x3C: {  // FUN_0043cfb0(n, label): 다른 이벤트 파일을 읽어 라벨부터 이어서 실행
        const int n = read_int();
        const std::string label = read_str();
        Bytes data = host.load_event(n);
        if (data.empty()) {
          end_op_ = 0x3C;
          return false;
        }
        script_ = EventScript::parse(std::move(data));
        host.event_chained();
        if (tracing_) trace_.push_back(-(n + 1));  // 기록: 이후 위치는 event n 파일 기준
        if (!jump(label)) {
          end_op_ = -3;
          return false;
        }
        return true;
      }
      case 0x3D:
      case 0x3E:
        c.strs.push_back(read_str());
        emit();
        return true;
      case 0x3F: {  // 유닛 대기 (애니메이션·투명도 효과·걷기). 끝나면 서 있는 자세로
        const int u = read_unit(host);
        if (!u) return true;
        if (host.unit_busy(u)) {
          pc_ = start;
          yield = true;
          return true;
        }
        c.ints.push_back(u);
        emit();
        return true;
      }
      default:
        break;
    }
  }
  // 0x24, 0xFF, 알 수 없는 명령: 원본 default = 이벤트 종료
  c.op = op;
  emit();
  end_op_ = op;
  return false;
}

bool EventVM::special(EventHost& host, int sub, uint32_t now) {
  const bool ft1 = game_ == Game::FT1;
  if ((ft1 && sub == 0x2C) || (!ft1 && sub == 0x1B)) {  // 타이머 시작 (FT1 DAT_00462494, FT2 DAT_004621b0)
    timer_ = now;
    return false;
  }
  if ((ft1 && sub == 0x2D) || (!ft1 && sub == 0x1C)) {  // 타이머 시작 후 i초가 지날 때까지 대기
    const size_t at = pc_ - 3;
    const int sec = read_int();
    if (now - timer_ < static_cast<uint32_t>(sec * 1000)) {
      pc_ = at;
      return true;
    }
    return false;
  }
  EventCommand c;
  c.op = 0;
  c.sub = sub;
  const auto& sigs = special_sigs(game_);
  auto it = sigs.find(sub);
  const char* sg = it != sigs.end() ? it->second : "";
  // 인자를 시그니처대로 읽는다. U에서 유닛을 못 찾으면 나머지를 읽지 않는다.
  for (const char* t = sg; *t; ++t) {
    if (*t == 'i') {
      c.ints.push_back(read_int());
    } else if (*t == 's') {
      c.strs.push_back(read_str());
    } else if (*t == 'U') {
      const int u = read_unit(host);
      if (!u) return false;
      c.ints.push_back(u);
    }
  }
  if (!ft1 && sub == 0x06) {  // DAT_00449214 = 변수[i] (다음 이벤트 번호). 인자는 위에서 이미 읽었다
    const int idx = c.ints.empty() ? -1 : c.ints[0];
    if (idx >= 0 && idx < static_cast<int>(vars2_.size())) next_event_ = vars2_[static_cast<size_t>(idx)];
    return false;
  }
  int flag = -1, value = INT32_MIN;
  c.flag_out = &flag;
  c.value_out = &value;  // FT2 특수 08·20·23·25·2E·2F는 같음 플래그(DAT_00462624)를 정한다
  host.command(c, now);
  if (flag >= 0) eq_ = flag != 0;
  if (!ft1 && sub == 0x34 && value != INT32_MIN && !c.ints.empty()) {  // 변수[i] = 시간대 코드
    const int idx = c.ints[0];
    if (idx >= 0 && idx < static_cast<int>(vars2_.size())) vars2_[static_cast<size_t>(idx)] = static_cast<int16_t>(value);
  }
  // 프레임을 넘기는 하위 명령은 타이머 대기(FT1 2D, FT2 1C)뿐이다
  return false;
}

}  // namespace ft
