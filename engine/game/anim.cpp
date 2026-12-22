#include "game/anim.h"

#include <array>
#include <cctype>

namespace ft {

namespace {

constexpr int kMaxSteps = 0x100;
constexpr int kMaxFramesPerStep = 256;
constexpr int kFrameTableMax = 10000;
constexpr int kStepTableMax = 0x640;

int16_t i16(int v) { return static_cast<int16_t>(static_cast<uint16_t>(v)); }

std::string upper(const std::string& s) {
  std::string r = s;
  for (char& c : r) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
  return r;
}

struct Work {
  int16_t n = 0, count = 0;
  std::array<AnimFrame, kMaxFramesPerStep> frames{};
  int16_t dx = 0, dy = 0;
  float vx = 0, vy = 0;
};

struct Text {
  const std::string& s;
  uint8_t at(long long p) const {  // 범위 밖은 0 (원본 버퍼 앞뒤 바이트 대신)
    return (p >= 0 && p < static_cast<long long>(s.size())) ? static_cast<uint8_t>(s[p]) : 0;
  }
};

// FUN_00446b1f
uint8_t flip_prefix(const Text& t, long long p, uint8_t c, int k) {
  const int sh = 2 * k;
  const uint8_t b1 = t.at(p - 1);
  if (b1 == 'H') c |= 1 << sh;
  else if (b1 == 'V') c |= 2 << sh;
  else return static_cast<uint8_t>(c & ~(3 << sh));
  const uint8_t b2 = t.at(p - 2);
  if (b2 == 'H') c |= 1 << sh;
  else if (b2 == 'V') c |= 2 << sh;
  return c;
}

// FUN_00446a72: 읽은 자릿수, 숫자가 아니면 -1
int number(const Text& t, long long& p, int16_t& v) {
  if (t.at(p) < '0' || t.at(p) > '9') {
    v = 0;
    return -1;
  }
  int n = 0;
  int16_t val = 0;
  while (t.at(p) >= '0' && t.at(p) <= '9') {
    val = i16(t.at(p) - '0' + val * 10);
    ++p;
    ++n;
  }
  v = val;
  return n;
}

// FUN_0044727b
void add_pose(Work& w, int16_t pose, int flags, uint8_t flip, int16_t dur, int16_t pval, uint8_t pflag) {
  uint8_t marker = static_cast<uint8_t>(flags / 2);
  for (int c = 1; c <= 4; ++c)
    if ((flags >> c) & 1) {
      marker = static_cast<uint8_t>(c);
      break;
    }
  int i = w.count;
  if ((flags & 1) == 0) {
    w.frames[i] = AnimFrame{dur, pose, pval, pflag, flip, marker};
    ++i;
  } else if (i > 0 && w.frames[i - 1].pose != pose) {
    const int prev = w.frames[i - 1].pose;
    const int step = prev < pose ? 1 : -1;
    for (int v = prev + step; v != pose + step; v += step) {
      w.frames[i] = AnimFrame{dur, static_cast<int16_t>(v), -1, 0xFF, flip, 0};
      ++i;
    }
    AnimFrame& last = w.frames[i - 1];
    last.param = pval;
    last.pflag = pflag;
    last.marker = marker;
  }
  w.count = static_cast<int16_t>(i);
}

// FUN_004474fc
void move(Work& w, int v, int flags, uint8_t flip, bool second) {
  if (flags & 1) v = -v;
  if (!second) {
    if (flip & 1) v = -v;
    w.dx = i16(v);
  } else {
    if (flip & 2) v = -v;
    w.dy = i16(v);
  }
}

// FUN_00446c25
bool finalize(std::vector<Work>& work, int si, bool final_step) {
  Work& w = work[si];
  if (w.count == 0) {
    if (final_step || si < 1) return false;
    const Work& prev = work[si - 1];
    if (w.n == 0) {
      w.n = prev.n;
      w.count = prev.count;
    }
    for (int i = 0; i < w.n; ++i) w.frames[i] = prev.frames[i];
  }
  if (w.count < w.n) {
    int src = 0;
    for (int i = w.count; i < w.n; ++i) {
      w.frames[i] = w.frames[src];
      ++src;
      if (w.count <= src) src = 0;
    }
  }
  if (w.n == 0) w.n = w.count;
  int total = 0;
  for (int i = 0; i < w.n; ++i) total += w.frames[i].duration;
  if (total == 0) {
    w.vx = w.vy = 0;
  } else {
    w.vx = static_cast<float>(w.dx) / static_cast<float>(total);
    w.vy = static_cast<float>(w.dy) / static_cast<float>(total);
  }
  return true;
}

// FUN_00447fc0. p는 '(' 다음.
void paren(const Text& t, long long& p, int16_t& pval, uint8_t& pflag) {
  const long long start = p;
  std::string buf;
  while (t.at(p) != ')' && t.at(p) != 0) buf.push_back(static_cast<char>(t.at(p++)));
  pval = -1;
  pflag = 0xFF;
  if (t.at(p) == 0) {
    p = start;
    return;
  }
  if (buf.empty()) return;
  ++p;
  const bool sharp = buf[0] == '#';
  const std::string body = sharp ? buf.substr(1) : buf;
  const Text bt{body};
  long long q = 0;
  int16_t v;
  if (number(bt, q, v) != -1) {
    pval = v;
    pflag = sharp ? 1 : 0;
  }
}

// FUN_0044756c
bool at_copy(AnimTables& t, std::vector<Work>& work, int& si, int slot, int last, const Text& tx, long long& p,
             uint8_t c) {
  std::string name;
  while (tx.at(p) != 0 && tx.at(p) != ',' && tx.at(p) != ' ' && name.size() < 0x20)
    name.push_back(static_cast<char>(tx.at(p++)));
  if (name.empty()) return false;
  const int nid = t.name_id(name, false);
  if (nid == -1) return false;
  int k = slot;
  while (true) {
    ++k;
    if (k > last) return false;
    if (k < static_cast<int>(t.anims.size()) && t.anims[k].name_id == nid) break;
  }
  const uint8_t fm = (c >> 4) & 3;
  const AnimRec a = t.anims[k];
  for (int s = a.first; s < a.first + a.count; ++s) {
    const AnimStep st = t.steps[s];
    Work& w = work[si];
    for (int j = 0; j < st.count; ++j) {
      AnimFrame f = t.frames[st.first + j];
      f.flip ^= fm;
      w.frames[j] = f;
    }
    w.count = st.count;
    w.n = w.count;
    w.dx = (fm & 1) ? i16(-st.dx) : st.dx;
    w.dy = (fm & 2) ? i16(-st.dy) : st.dy;
    w.vx = (fm & 1) ? -st.vx : st.vx;
    w.vy = (fm & 2) ? -st.vy : st.vy;
    ++si;
  }
  return (a.first + a.count) != 0;
}

// FUN_0044655f
bool compile_script(AnimTables& t, int slot, int last, int name_id, const std::string& script) {
  if (static_cast<int>(t.anims.size()) <= slot) t.anims.resize(slot + 1);
  t.anims[slot].name_id = static_cast<int16_t>(name_id);
  const Text tx{script};
  std::vector<Work> work(kMaxSteps);
  int16_t pval = -1, speed = 200;
  uint8_t pflag = 0xFF, c = 0;
  int si = 0, mode = 0, flags = 0;
  bool toggle = false, ok = true, done = false;
  long long p = 0;
  while (!done && ok) {
    const uint8_t ch = tx.at(p);
    switch (ch) {
      case 0:
        done = true;
        ++p;
        if (finalize(work, si, true)) ++si;
        ok = true;
        break;
      case 0x0A: ++p; break;
      case 0x0D: p += 2; break;
      case 0x20:
      case 0x2C:
        c &= 0x0C;
        ++p;
        break;
      case '(':
        ++p;
        paren(tx, p, pval, pflag);
        break;
      case '-':
        flags |= 1;
        ++p;
        break;
      case '@':
        c = flip_prefix(tx, p, c, 2);
        ++p;
        ok = at_copy(t, work, si, slot, last, tx, p, c);
        break;
      case 'A': case 'B': case 'C': case 'D':
        flags = (flags & 0xE1) | (2 << (ch - 'A'));
        ++p;
        break;
      case 'H': case 'V': ++p; break;
      case 'M':
        c = flip_prefix(tx, p, c, 1);
        mode = 2;
        toggle = false;
        ++p;
        break;
      case 'N': mode = 3; ++p; break;
      case 'P':
        c = flip_prefix(tx, p, c, 1);
        mode = 1;
        ++p;
        break;
      case 'S': mode = 4; ++p; break;
      default: {
        c = flip_prefix(tx, p, c, 0);
        int16_t v;
        if (number(tx, p, v) == -1) {
          ok = false;
          break;
        }
        const uint8_t flip = static_cast<uint8_t>(((c >> 2) & 3) ^ ((c >> 4) & 3) ^ (c & 3));
        switch (mode) {
          case 1:
            add_pose(work[si], v, flags, flip, speed, pval, pflag);
            flags = 0;
            break;
          case 2:
            move(work[si], v, flags, flip, toggle);
            flags = 0;
            toggle = !toggle;
            if (!toggle) {
              ok = finalize(work, si, false);
              ++si;
            }
            break;
          case 3: work[si].n = v; break;
          case 4: speed = v; break;
          default: mode = 0; break;
        }
        pval = -1;
        pflag = 0xFF;
        break;
      }
    }
    if (si >= kMaxSteps) return false;  // 원본은 버퍼를 넘어 쓰지만 실제 데이터에서는 일어나지 않음
  }
  if (!ok) return false;
  // FUN_00447c69
  if (static_cast<int>(t.steps.size()) + si >= kStepTableMax) return false;
  AnimRec& a = t.anims[slot];
  a.first = static_cast<int16_t>(t.steps.size());
  a.count = static_cast<int16_t>(si);
  t.steps.resize(t.steps.size() + si);
  for (int k = 0; k < si; ++k) {
    const Work& w = work[k];
    AnimStep& st = t.steps[a.first + k];
    st.dx = w.dx;
    st.dy = w.dy;
    st.vx = w.vx;
    st.vy = w.vy;
    st.no_move = (w.dx == 0 && w.dy == 0) ? 1 : 0;
    if (static_cast<int>(t.frames.size()) + w.n >= kFrameTableMax) return false;
    st.first = static_cast<int16_t>(t.frames.size());
    st.count = w.n;
    for (int j = 0; j < w.n; ++j) t.frames.push_back(w.frames[j]);
  }
  return true;
}

}  // namespace

int AnimTables::name_id(const std::string& name, bool register_new) {
  const std::string up = upper(name);
  for (size_t i = 0; i < names.size(); ++i)
    if (upper(names[i]) == up) return static_cast<int>(i);
  if (register_new && names.size() < 0x400) {
    names.push_back(name);
    return static_cast<int>(names.size()) - 1;
  }
  return -1;
}

bool compile_apd(AnimTables& t, int first_slot, const std::vector<std::pair<std::string, std::string>>& anims) {
  const int last = first_slot + static_cast<int>(anims.size()) - 1;
  for (int k = static_cast<int>(anims.size()) - 1; k >= 0; --k) {
    const int nid = t.name_id(anims[k].first, true);
    if (!compile_script(t, first_slot + k, last, nid, anims[k].second)) return false;
  }
  return true;
}

// ---------------------------------------------------------------- 재생기

void AnimPlayer::start(const AnimTables& t, int anim, uint8_t flags) {
  const AnimRec& a = t.anims[anim];
  step_ = a.first;
  frame_ = t.steps[step_].first;
  anim_ = anim;
  counter_ = 0;
  acc_x_ = acc_y_ = disp_x_ = disp_y_ = 0;
  elapsed_ = 0;
  t0_ = 0;
  mode_ = 2;
  pose_ = t.frames[frame_].pose;
  flip_ = t.frames[frame_].flip;
  flags_ = (flags & kAnimStatic) ? static_cast<uint8_t>(flags & 0xFE) : flags;
  active_ = (flags & 1) ? 1 : 0;
  const AnimStep& st = t.steps[a.first];
  if (a.count == 1 && st.count == 1 && st.dx == 0 && st.dy == 0) {
    mode_ = 4;
    active_ = 0;
  }
}

bool AnimPlayer::update(const AnimTables& t, uint32_t now, bool timing) {
  if (!(flags_ & kAnimPlay)) return false;
  if (t0_ == 0) {
    t0_ = now;
    active_ = 1;
    return true;
  }
  if (now < static_cast<uint32_t>(t.frames[frame_].duration + t0_) && timing) return false;
  if (!advance(t)) return false;
  t0_ = now;
  const AnimStep& st = t.steps[step_];
  // 원본: x87 (53비트 정밀도)로 float × 정수 후 0 방향 절사 (__ftol)
  const int mx = static_cast<int>(static_cast<double>(st.vx) * static_cast<double>(elapsed_));
  const int my = static_cast<int>(static_cast<double>(st.vy) * static_cast<double>(elapsed_));
  disp_x_ = i16((flags_ & kAnimFlipX) ? acc_x_ - mx : mx + acc_x_);
  disp_y_ = i16((flags_ & kAnimFlipY) ? acc_y_ - my : my + acc_y_);
  return true;
}

bool AnimPlayer::advance(const AnimTables& t) {
  const AnimStep& st = t.steps[step_];
  ++frame_;
  if (frame_ < st.first + st.count) {
    elapsed_ += t.frames[frame_].duration;  // 원본은 새 프레임의 시간을 더한다
  } else if (!next_step(t, st)) {
    return false;
  }
  pose_ = t.frames[frame_].pose;
  flip_ = t.frames[frame_].flip;
  ++counter_;
  return true;
}

bool AnimPlayer::next_step(const AnimTables& t, const AnimStep& old) {
  const AnimRec& a = t.anims[anim_];
  ++step_;
  if (step_ >= a.first + a.count) {
    if (!(flags_ & kAnimKeepMove)) acc_x_ = acc_y_ = 0;
    if (!(flags_ & kAnimLoop)) {
      t0_ = 0;
      flags_ &= 0xFE;
      active_ = 0;
      return false;
    }
    counter_ = 0;
    elapsed_ = 0;
    disp_x_ = disp_y_ = 0;
    step_ = a.first;
  }
  if (old.no_move != 1) {
    acc_x_ = i16((flags_ & kAnimFlipX) ? acc_x_ - old.dx : acc_x_ + old.dx);
    acc_y_ = i16((flags_ & kAnimFlipY) ? acc_y_ - old.dy : acc_y_ + old.dy);
  }
  elapsed_ = 0;
  frame_ = t.steps[step_].first;
  return true;
}

int AnimPlayer::draw_flip() const {
  int f = flip_;
  if (mode_ != 1) {
    if (flags_ & kAnimFlipX) f ^= 1;
    if (flags_ & kAnimFlipY) f ^= 2;
  }
  return f;
}

std::vector<long long> AnimPlayer::state() const {
  return {step_, frame_, counter_, acc_x_, acc_y_, disp_x_, disp_y_, t0_, elapsed_,
          flags_, mode_, pose_, flip_, active_};
}

}  // namespace ft

namespace ft {

std::vector<std::pair<int, int>> anim_markers(const AnimTables& t, int anim) {
  std::vector<std::pair<int, int>> out;
  if (anim < 0 || static_cast<size_t>(anim) >= t.anims.size()) return out;
  const AnimRec& a = t.anims[static_cast<size_t>(anim)];
  int idx = 0;
  for (int s = a.first; s < a.first + a.count; ++s) {
    const AnimStep& st = t.steps[static_cast<size_t>(s)];
    for (int f = st.first; f < st.first + st.count; ++f, ++idx)
      if (t.frames[static_cast<size_t>(f)].marker != 0) out.emplace_back(idx, t.frames[static_cast<size_t>(f)].marker);
  }
  return out;
}

int anim_frame_count(const AnimTables& t, int anim) {
  if (anim < 0 || static_cast<size_t>(anim) >= t.anims.size()) return 0;
  const AnimRec& a = t.anims[static_cast<size_t>(anim)];
  int n = 0;
  for (int s = a.first; s < a.first + a.count; ++s) n += t.steps[static_cast<size_t>(s)].count;
  return n;
}

}  // namespace ft
