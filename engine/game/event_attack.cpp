// 전투 공격 애니메이션 (게임 모드 2): 배우 표 DAT_0045440c. 만들기 FUN_0042a1b9, 매 프레임 FUN_00428345.
// 문서: docs/re/BATTLE_ANIM.md "공격 애니메이션"
//
// 구현한 것: 공격자 배우(자기 시트 char_%02db.apd)의 걷기 단계(RUN1/RUN2)와 ATTACK%d, 대상 반응 배우(유닛 본
// 인스턴스), 타격 효과 배우(Hitmark.apd HITMARK), 배우 연결 시각, 소리(프레임 매개변수 → battle%02d),
// 그림자 따라가기, 카메라 모드 1·2, 끝(STAND 첫 그림),
// 점프·돌격 합성(FUN_00448b1f), 잔상, 화살(FUN_0042cd8a)과 카메라 모드 3, 나는 종족(FUN_0042d7bd).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "game/event_scene.h"
#include "game/rules.h"

namespace ft {

namespace {
constexpr int kDirDx[4] = {0, 1, -1, 0}, kDirDy[4] = {1, 0, 0, -1};  // DAT_004541a8
bool large_race(int race) { return race == 0x42 || race == 0x47 || race == 0x48; }
int32_t rec32(const UnitRec& u, int w) {
  return static_cast<int32_t>(static_cast<uint16_t>(u[static_cast<size_t>(w)]) |
                              (static_cast<uint32_t>(static_cast<uint16_t>(u[static_cast<size_t>(w + 1)])) << 16));
}
// DAT_004541e0[같은 방향][표시]
const char* const kReact[2][5] = {{"DEFENSE", "UP_DAMAGE", "MIDDLE_DAMAGE", "DOWN_DAMAGE", "UP_DAMAGE"},
                                  {"DEFENSE", "MIDDLE_DAMAGE", "UP_DAMAGE", "DOWN_DAMAGE", "UP_DAMAGE"}};

// FUN_00429905: 두 칸 사이를 50등분해 반올림(0.5는 0에서 먼 쪽)한 칸 목록. 마지막은 끝 칸
std::vector<std::pair<int, int>> line_cells(int x0, int y0, int x1, int y1) {
  std::vector<std::pair<int, int>> out;
  float fx = static_cast<float>(x0), fy = static_cast<float>(y0);
  const auto rnd = [](float v) {
    const int t = static_cast<int>(v);
    if (std::fabs(v - static_cast<float>(t)) < 0.5f) return t;
    return t + (v <= 0.0f ? -1 : 1);
  };
  for (int k = 0; k < 50; ++k) {
    const int cx = rnd(fx), cy = rnd(fy);
    fx = static_cast<float>(static_cast<double>(fx) + static_cast<double>(static_cast<float>(x1 - x0)) / 50.0);
    fy = static_cast<float>(static_cast<double>(fy) + static_cast<double>(static_cast<float>(y1 - y0)) / 50.0);
    if (out.empty() || out.back().first != cx || out.back().second != cy) out.emplace_back(cx, cy);
  }
  if (!out.empty() && out.back().first == x1 && out.back().second == y1) out.pop_back();
  out.emplace_back(x1, y1);
  return out;
}
// FUN_004487fe: 꼭대기 apex의 포물선을 n점으로 (x87: 나눗셈 몫은 float로 저장, 곱은 확장 정밀도 후 절사)
void arc_points(int dx, int dy, int apex, int n, std::vector<int>& xs, std::vector<int>& ys) {
  xs.assign(static_cast<size_t>(n) + 1, 0);
  ys.assign(static_cast<size_t>(n) + 1, 0);
  const float sx = static_cast<float>(static_cast<double>(dx) / n);
  const float sy = static_cast<float>(static_cast<double>(dy) / n);
  const float k = static_cast<float>(static_cast<double>(apex * 4) / (n * n));
  for (int i = 0; i < n; ++i) {
    const float t = static_cast<float>(static_cast<double>(n) / 2.0 - i);
    const int x = static_cast<int>(static_cast<double>(i) * sx);
    const int y = static_cast<int>(static_cast<double>(i) * sy);
    const int z = static_cast<int>(static_cast<double>(t) * t * k - apex);
    xs[static_cast<size_t>(i)] = static_cast<int16_t>(x);
    ys[static_cast<size_t>(i)] = static_cast<int16_t>(y) + static_cast<int16_t>(z);
  }
  xs[static_cast<size_t>(n)] = dx;
  ys[static_cast<size_t>(n)] = dy;
}

struct StepRec {  // 합성용 단계 기록 (0x910바이트)
  std::vector<AnimFrame> frames;
  int16_t dx = 0, dy = 0;
  float vx = 0, vy = 0;
};

// FUN_004491b2: 단계 하나를 기록으로 (dur ≠ 0이면 모든 프레임 시간을 그것으로). 속도 = 이동 / 전체 시간
StepRec copy_step(const AnimTables& t, int step, int dur) {
  StepRec r;
  const AnimStep& st = t.steps[static_cast<size_t>(step)];
  int total = 0;
  for (int f = st.first; f < st.first + st.count; ++f) {
    AnimFrame fr = t.frames[static_cast<size_t>(f)];
    if (dur != 0) fr.duration = static_cast<int16_t>(dur);
    total += fr.duration;
    r.frames.push_back(fr);
  }
  r.dx = st.dx;
  r.dy = st.dy;
  r.vx = static_cast<float>(r.dx) / static_cast<float>(total);
  r.vy = static_cast<float>(r.dy) / static_cast<float>(total);
  return r;
}

// FUN_00448b1f(앞, 가운데, 뒤, dx, dy, 꼭대기, 프레임 시간, 점 수, 모드): 앞·뒤 애니메이션의 첫 단계는 그대로
// (모드 3이 아니면 두 번), 가운데 애니메이션의 프레임을 포물선 점마다 한 단계씩 (FUN_00447c69로 새 애니메이션)
int compose_anim(AnimTables& t, int a1, int a2, int a3, int dx, int dy, int apex, int dur, int n, int mode) {
  const auto valid = [&](int a) { return a >= 0 && static_cast<size_t>(a) < t.anims.size(); };
  if (n == 0 && valid(a2)) {
    const AnimRec& r = t.anims[static_cast<size_t>(a2)];
    for (int s = r.first; s < r.first + r.count; ++s) n += t.steps[static_cast<size_t>(s)].count;
  }
  std::vector<StepRec> recs;
  if (valid(a1)) {
    recs.push_back(copy_step(t, t.anims[static_cast<size_t>(a1)].first, dur));
    if (mode != 3) recs.push_back(copy_step(t, t.anims[static_cast<size_t>(a1)].first, dur));
  }
  if (valid(a2) && n > 0) {
    std::vector<int> xs, ys;
    arc_points(dx, dy, apex, n, xs, ys);
    const AnimRec& r = t.anims[static_cast<size_t>(a2)];
    int seg = 0;
    while (seg < n) {
      for (int s = r.first; s < r.first + r.count && seg < n; ++s) {  // 원본은 둘째 단계부터 점 밖을 읽을 수 있다
        const AnimStep& st = t.steps[static_cast<size_t>(s)];
        for (int f = st.first; f < st.first + st.count; ++f) {
          StepRec rec;
          AnimFrame fr = t.frames[static_cast<size_t>(f)];
          if (dur != 0) fr.duration = static_cast<int16_t>(dur);
          rec.frames.push_back(fr);
          rec.dx = static_cast<int16_t>(xs[static_cast<size_t>(seg) + 1] - xs[static_cast<size_t>(seg)]);
          rec.dy = static_cast<int16_t>(ys[static_cast<size_t>(seg) + 1] - ys[static_cast<size_t>(seg)]);
          rec.vx = static_cast<float>(rec.dx) / static_cast<float>(fr.duration);
          rec.vy = static_cast<float>(rec.dy) / static_cast<float>(fr.duration);
          recs.push_back(std::move(rec));
          ++seg;
          if (n <= seg) break;
        }
      }
      if (r.count == 0) break;
    }
  }
  if (valid(a3)) {
    recs.push_back(copy_step(t, t.anims[static_cast<size_t>(a3)].first, dur));
    if (mode != 3) recs.push_back(copy_step(t, t.anims[static_cast<size_t>(a3)].first, dur));
  }
  if (recs.empty()) return -1;
  AnimRec ar;
  ar.first = static_cast<int16_t>(t.steps.size());
  ar.count = static_cast<int16_t>(recs.size());
  ar.name_id = -1;
  for (const auto& rec : recs) {
    AnimStep st;
    st.first = static_cast<int16_t>(t.frames.size());
    st.count = static_cast<int16_t>(rec.frames.size());
    st.dx = rec.dx;
    st.dy = rec.dy;
    st.vx = rec.vx;
    st.vy = rec.vy;
    st.no_move = (rec.dx == 0 && rec.dy == 0) ? 1 : 0;
    for (const auto& fr : rec.frames) t.frames.push_back(fr);
    t.steps.push_back(st);
  }
  t.anims.push_back(ar);
  return static_cast<int>(t.anims.size()) - 1;
}
// FUN_00449ae2: 프레임 total개를 n칸에 나눔
void spread_down(std::vector<int>& out, int total, int first, int off, int n) {  // FUN_004493b2 (total < n)
  if (total <= 0 || n <= 0) return;
  const int q = n / total;
  if (n % total == 0) {
    int k = off;
    for (int f = first; f < first + total; ++f)
      for (int c = 0; c < q; ++c) out[static_cast<size_t>(k++)] = f;
    return;
  }
  for (int c = 0; c < q; ++c) out[static_cast<size_t>(c + off)] = first;
  for (int c = 0; c < q; ++c) out[static_cast<size_t>(n + off - q + c)] = first + total - 1;
  spread_down(out, total - 2, first + 1, off + q, n - q * 2);  // 원본은 total − 2가 0이면 0으로 나눔
}
std::vector<int> spread_frames(int total, int n) {
  std::vector<int> out(static_cast<size_t>(std::max(n, 0)) + 1, std::max(total - 1, 0));
  if (n <= 0) return out;
  if (n == total) {
    for (int k = 0; k < n; ++k) out[static_cast<size_t>(k)] = k;
  } else if (total < n) {
    spread_down(out, total, 0, 0, n);
  } else {  // FUN_004494cc
    int base = 0, v = 0, k = 0;
    for (; k < n; ++k) {
      if (n <= v) {
        ++base;
        v = base;
      }
      out[static_cast<size_t>(k)] = v;
      v += total / n + 1;
    }
    out[static_cast<size_t>(k - 1)] = total - 1;
    for (int a = 0; a < n - 1; ++a)
      for (int b = a; b < n; ++b)
        if (out[static_cast<size_t>(b)] < out[static_cast<size_t>(a)]) std::swap(out[static_cast<size_t>(a)], out[static_cast<size_t>(b)]);
  }
  out[static_cast<size_t>(n)] = std::max(total - 1, 0);  // 원본은 채우지 않은 칸을 읽는다. 엔진은 마지막 프레임
  return out;
}
const AnimFrame* nth_frame(const AnimTables& t, int anim, int idx) {  // FUN_004499fd
  if (anim < 0 || static_cast<size_t>(anim) >= t.anims.size()) return nullptr;
  const AnimRec& r = t.anims[static_cast<size_t>(anim)];
  int c = 0;
  for (int s = r.first; s < r.first + r.count; ++s) {
    const AnimStep& st = t.steps[static_cast<size_t>(s)];
    for (int f = st.first; f < st.first + st.count; ++f, ++c)
      if (c == idx) return &t.frames[static_cast<size_t>(f)];
  }
  return nullptr;
}
int push_anim(AnimTables& t, const std::vector<StepRec>& recs) {  // FUN_00447c69
  AnimRec ar;
  ar.first = static_cast<int16_t>(t.steps.size());
  ar.count = static_cast<int16_t>(recs.size());
  ar.name_id = -1;
  for (const auto& rec : recs) {
    AnimStep st;
    st.first = static_cast<int16_t>(t.frames.size());
    st.count = static_cast<int16_t>(rec.frames.size());
    st.dx = rec.dx;
    st.dy = rec.dy;
    st.vx = rec.vx;
    st.vy = rec.vy;
    st.no_move = (rec.dx == 0 && rec.dy == 0) ? 1 : 0;
    for (const auto& fr : rec.frames) t.frames.push_back(fr);
    t.steps.push_back(st);
  }
  t.anims.push_back(ar);
  return static_cast<int>(t.anims.size()) - 1;
}
// FUN_00448734(애니메이션, dx, dy, 프레임 시간, 반복, 간격): 첫 단계의 프레임으로 (dx, dy)만큼 움직이는 단계 하나
int compose_move(AnimTables& t, int anim, int dx, int dy, int dur, int count, int every) {
  if (anim < 0 || static_cast<size_t>(anim) >= t.anims.size()) return -1;
  const AnimStep& src = t.steps[static_cast<size_t>(t.anims[static_cast<size_t>(anim)].first)];
  if (count < 1) count = 1;
  StepRec r;
  int total = 0;
  for (int c = 0; c < count; ++c)
    for (int f = src.first; f < src.first + src.count; f += every) {
      AnimFrame fr = t.frames[static_cast<size_t>(f)];
      if (dur != 0) fr.duration = static_cast<int16_t>(dur);
      total += fr.duration;
      r.frames.push_back(fr);
    }
  r.dx = static_cast<int16_t>(dx);
  r.dy = static_cast<int16_t>(dy);
  r.vx = static_cast<float>(r.dx) / static_cast<float>(total);
  r.vy = static_cast<float>(r.dy) / static_cast<float>(total);
  return push_anim(t, {r});
}
// FUN_004495ca(애니메이션, x들, y들, 점 수, 프레임 시간, 맞음): 화살 날기. 점마다 한 프레임, 끝은 멈춘 프레임(맞으면 표시 1)
int compose_arrow(AnimTables& t, int anim, const std::vector<int>& xs, const std::vector<int>& ys, int n, int dur,
                  bool hit) {
  if (anim < 0 || static_cast<size_t>(anim) >= t.anims.size()) return -1;
  const std::vector<int> idx = spread_frames(anim_frame_count(t, anim), n);
  std::vector<StepRec> recs;
  for (int k = 0; k < n; ++k) {
    const AnimFrame* src = nth_frame(t, anim, idx[static_cast<size_t>(k)]);
    if (!src) continue;
    StepRec r;
    AnimFrame fr = *src;
    if (dur != 0) fr.duration = static_cast<int16_t>(dur);
    r.frames.push_back(fr);
    r.dx = static_cast<int16_t>(xs[static_cast<size_t>(k) + 1] - xs[static_cast<size_t>(k)]);
    r.dy = static_cast<int16_t>(ys[static_cast<size_t>(k) + 1] - ys[static_cast<size_t>(k)]);
    r.vx = static_cast<float>(r.dx) / static_cast<float>(fr.duration);
    r.vy = static_cast<float>(r.dy) / static_cast<float>(fr.duration);
    recs.push_back(std::move(r));
  }
  if (const AnimFrame* src = nth_frame(t, anim, idx[static_cast<size_t>(n)])) {
    StepRec r;
    AnimFrame fr = *src;
    if (dur != 0) fr.duration = static_cast<int16_t>(dur);
    if (hit) fr.marker = 1;
    r.frames.push_back(fr);
    recs.push_back(std::move(r));
  }
  return push_anim(t, recs);
}
}  // namespace

std::string EventScene::act_name(int dir, const char* base, uint8_t& flags, const Unit* u) const {
  // FUN_00429014: 방향 2·3이면 "B.", 아니면 "F.". 재생 1, 대형 종족이 아닌 유닛이고 방향 1·2면 좌우 반전
  flags = kAnimPlay;
  if (u && !large_race(u->u.race) && (dir == 2 || dir == 1)) flags |= kAnimFlipX;
  return std::string((dir == 2 || dir == 3) ? "B." : "F.") + base;
}

AnimPlayer* EventScene::act_player(Battle::Actor& a) {
  if (a.kind == 1) {
    if (a.unit < 0 || !units_[static_cast<size_t>(a.unit)]) return nullptr;
    return &units_[static_cast<size_t>(a.unit)]->player;
  }
  return &a.player;
}

EventScene::Sheet* EventScene::act_sheet(Battle::Actor& a) {
  if (a.kind == 1) {
    if (a.unit < 0 || !units_[static_cast<size_t>(a.unit)]) return nullptr;
    return units_[static_cast<size_t>(a.unit)]->sheet;
  }
  return a.sheet;
}

bool EventScene::act_play(Battle::Actor& a, const Battle::ActStep& st) {
  Sheet* sh = act_sheet(a);
  if (!sh || !sh->ok || st.anim < 0 || static_cast<size_t>(st.anim) >= sh->tables.anims.size()) return false;
  if (a.kind == 1) {
    Unit& u = *units_[static_cast<size_t>(a.unit)];
    u.player.start(sh->tables, st.anim, st.flags);
    u.player_sheet = u.sheet;
    u.has_sprite = true;
    return true;
  }
  a.player.start(sh->tables, st.anim, st.flags);
  return true;
}

int EventScene::act_new(int unit, int kind, int x, int y) {
  // FUN_0042afa7: 빈 칸을 잡고 유닛·종류·칸, FUN_0042b0f5: 인스턴스
  Battle::AttackAnim& A = battle_->anim;
  if (A.actors.size() >= 0x20) return -1;
  Battle::Actor a;
  a.unit = unit;
  a.state = 1;
  a.kind = kind;
  a.x12 = x;
  a.y14 = y;
  switch (kind) {
    case 0: {
      char name[32];
      std::snprintf(name, sizeof name, "char_%02db.apd",
                    unit >= 0 ? static_cast<uint16_t>(state_.units[static_cast<size_t>(unit)][uf::kRace]) : 0);
      if (!fs_.exists(std::string("sprite/") + name)) return -1;
      load_sheet(name, kSlotCharacter, true);  // FUN_0042af74: 0x90·0x40 재배치 + 목표 팔레트
      A.sheets.push_back(std::move(object_sheets_.back()));
      object_sheets_.pop_back();
      if (!A.sheets.back()->ok) return -1;
      a.sheet = A.sheets.back().get();
      a.own_sheet = true;
      a.draw_kind = 4;
      a.inst = true;
      break;
    }
    case 1:
      a.inst = unit >= 0 && units_[static_cast<size_t>(unit)] != nullptr;
      break;
    case 2:
      if (!A.hit_sheet) return -1;
      a.sheet = A.hit_sheet;
      a.draw_kind = 5;
      a.unit = -1;
      a.f36 |= 1;
      a.inst = true;
      break;
    case 4:  // 화살: Missile 시트, 그리기 종류 2
      if (!A.missile_sheet) return -1;
      a.sheet = A.missile_sheet;
      a.draw_kind = 2;
      a.unit = -1;
      a.inst = true;
      break;
    case 3: {  // 잔상: 공격자 시트(FUN_00409ff3), 그리기 종류 2 (FUN_0040d411)
      if (A.actors.empty() || !A.actors[0].sheet) return -1;
      a.sheet = A.actors[0].sheet;
      a.draw_kind = 2;
      a.unit = -1;
      a.f36 |= 1;
      a.inst = true;
      break;
    }
    default:
      return -1;
  }
  A.actors.push_back(std::move(a));
  return static_cast<int>(A.actors.size()) - 1;
}

int EventScene::act_time(int i, int step, int frame) {
  // FUN_0042a713: (단계, 그 단계 안 프레임 번호) → 앞 단계들의 프레임 수 합 + 번호
  Battle::Actor& a = battle_->anim.actors[static_cast<size_t>(i)];
  Sheet* sh = act_sheet(a);
  const auto count = [&](int s) { return sh ? anim_frame_count(sh->tables, a.steps[static_cast<size_t>(s)].anim) : 0; };
  const int n = static_cast<int>(a.steps.size());
  int s = step - 1, f = frame, c = 0;
  do {
    ++s;
    f -= c;
    if (n <= s) {
      f = frame;
      break;
    }
    c = count(s);
  } while (0 < f - c + 1);
  int total = 0;
  for (int k = 0; k < s && k < n; ++k) total += count(k);
  return total + f;
}

void EventScene::act_add_sounds(int i) {
  // FUN_0042a389: 단계 애니메이션의 프레임 매개변수 (n) → battle%02d. (#n)은 DAT_00462210 (원본에서 채우지 않아 0)
  Battle::Actor& a = battle_->anim.actors[static_cast<size_t>(i)];
  Sheet* sh = act_sheet(a);
  if (!sh || !sh->ok) return;
  const AnimTables& t = sh->tables;
  for (size_t s = 0; s < a.steps.size(); ++s) {
    const int an = a.steps[s].anim;
    if (an < 0 || static_cast<size_t>(an) >= t.anims.size()) continue;
    const AnimRec& r = t.anims[static_cast<size_t>(an)];
    int idx = 0;
    for (int st = r.first; st < r.first + r.count; ++st) {
      const AnimStep& stp = t.steps[static_cast<size_t>(st)];
      for (int f = stp.first; f < stp.first + stp.count; ++f, ++idx) {
        const AnimFrame& fr = t.frames[static_cast<size_t>(f)];
        if (fr.param == -1 || (fr.pflag != 0 && fr.pflag != 1)) continue;
        const int snd = fr.pflag == 1 ? 0 : fr.param;
        char name[16];
        std::snprintf(name, sizeof name, "battle%02d", snd);
        if (!fs_.exists(std::string("wave/") + name + ".wav")) continue;  // FUN_0042a618 실패
        if (a.sounds.size() < 0x20) a.sounds.emplace_back(act_time(i, static_cast<int>(s), idx), snd);
      }
    }
  }
}

void EventScene::act_start(int i) {
  // FUN_004286b3
  Battle::AttackAnim& A = battle_->anim;
  if (i < 0 || static_cast<size_t>(i) >= A.actors.size()) return;
  Battle::Actor& a = A.actors[static_cast<size_t>(i)];
  if (a.state == 3 || a.steps.empty()) return;
  const Battle::ActStep& st = a.steps[0];
  Unit* u = a.unit >= 0 ? units_[static_cast<size_t>(a.unit)].get() : nullptr;
  if (u && (u->u.status == 5 || u->u.status == 4)) {  // FUN_00428081: 석화·냉동은 자세를 다시 만들어 재생
    rebuild_sprite(*u, false);
    u->player.resume();
    a.f36 |= 2;
  } else {
    a.cx = st.sx;
    a.cy = st.sy;
    a.qx = st.dx;
    a.qy = st.dy;
    act_play(a, st);
    a.ox = st.ox;
    a.oy = st.oy;
    if (u) u->main_visible = false;
    a.visible = true;
    if (a.kind == 1 && u) u->main_visible = true;
  }
  if (st.f37 & 2) {
    A.cam_actor = i;
    A.cam_mode = 2;
  }
  if (a.kind == 4) {
    A.cam_actor = i;
    A.cam_mode = 3;
  }
  a.state = 3;
  act_links(i);
}

void EventScene::act_links(int i) {
  // FUN_00428433 (연결 배우), FUN_004284db (소리): 재생 프레임 수 + 보정이 그 시각에 닿으면
  Battle::AttackAnim& A = battle_->anim;
  for (;;) {
    Battle::Actor& a = A.actors[static_cast<size_t>(i)];
    if (a.link_next >= a.links.size()) break;
    AnimPlayer* p = act_player(a);
    const int now_f = (p ? p->counter() : 0) + a.offset;
    if (a.links[a.link_next].first > now_f) break;
    const int target = a.links[a.link_next].second;
    ++a.link_next;
    act_start(target);
  }
  for (;;) {
    Battle::Actor& a = A.actors[static_cast<size_t>(i)];
    if (a.sound_next >= a.sounds.size()) break;
    AnimPlayer* p = act_player(a);
    const int now_f = (p ? p->counter() : 0) + a.offset;
    if (a.sounds[a.sound_next].first > now_f) break;
    char name[16];
    std::snprintf(name, sizeof name, "battle%02d", a.sounds[a.sound_next].second);
    if (sound_) sound_->voice(name);
    ++a.sound_next;
  }
}

void EventScene::act_nearest(int i, int& x, int& y, int& ddx, int& ddy) {
  // FUN_00429681: 지금 단계의 시작·끝이 같으면 그 칸. 아니면 경로 칸 중 그려진 위치와 화면 거리가 가장 가까운 칸
  Battle::Actor& a = battle_->anim.actors[static_cast<size_t>(i)];
  const Battle::ActStep& st = a.steps[static_cast<size_t>(std::min<size_t>(static_cast<size_t>(a.cur), a.steps.size() - 1))];
  if (st.sx == st.ex && st.sy == st.ey) {
    x = st.sx;
    y = st.sy;
    ddx = ddy = 0;
    return;
  }
  AnimPlayer* p = act_player(a);
  int ix, iy;  // FUN_0040b725: 기준 + 추가 오프셋 + 이동
  cell_screen(a.cx, a.cy, ix, iy);
  ix += a.ox + (p ? p->disp_x() : 0);
  iy += a.oy + (p ? p->disp_y() : 0);
  const auto cells = line_cells(st.sx, st.sy, st.ex, st.ey);
  float best = 0;
  size_t bi = 0;
  for (size_t k = 0; k < cells.size(); ++k) {
    int sx, sy;
    cell_screen(cells[k].first, cells[k].second, sx, sy);
    const int dx = sx - ix, dy = sy - iy;
    const float d = static_cast<float>(std::sqrt(static_cast<double>(dx * dx + dy * dy)));
    if (k == 0 || d < best) {
      best = d;
      bi = k;
      ddx = dx;
      ddy = dy;
    }
  }
  x = cells[bi].first;
  y = cells[bi].second;
}

void EventScene::act_shadow(int i) {
  // FUN_00428586: 유닛 그림자를 그려진 위치의 x, 가장 가까운 칸의 y(바닥 기울기 x/2)로
  Battle::Actor& a = battle_->anim.actors[static_cast<size_t>(i)];
  int x, y, ddx, ddy;
  act_nearest(i, x, y, ddx, ddy);
  if (!a.shadow || a.unit < 0 || !units_[static_cast<size_t>(a.unit)]) return;
  Unit& u = *units_[static_cast<size_t>(a.unit)];
  int sx, sy;
  cell_screen(x, y, sx, sy);
  const int dir = a.steps[static_cast<size_t>(std::min<size_t>(static_cast<size_t>(a.cur), a.steps.size() - 1))].dir;
  const int adj = (dir == 0 || dir == 3) ? (-ddx >> 1) : (ddx >> 1);
  u.shadow_pin = true;
  u.shadow_px = sx - ddx;
  u.shadow_py = sy - adj;
}

void EventScene::act_done(int i) {
  // FUN_00429d4a: 앞 단계의 끝 칸에 두고 끝
  Battle::Actor& a = battle_->anim.actors[static_cast<size_t>(i)];
  const size_t s = static_cast<size_t>(std::max(a.cur - 1, 0));
  if (s < a.steps.size()) {
    a.x12 = a.x16 = a.steps[s].ex;
    a.y14 = a.y18 = a.steps[s].ey;
  }
  a.state = 4;
  // 엔진 보정: 원본 코드대로면 카메라가 배우들을 끝 칸에 다시 놓을 때(FUN_004292ab) 애니메이션 이동량(돌격 두 칸)이
  // 남아 공격자가 잠시 두 칸 앞에 그려졌다가 STAND로 돌아온다 (순간이동처럼 보임, 사용자 확인). 자기 시트 배우는
  // 끝 칸으로 옮기고 이동량을 지워 그 자리에 서 있게 한다
  if (a.own_sheet && s < a.steps.size() && (a.steps[s].sx != a.steps[s].ex || a.steps[s].sy != a.steps[s].ey)) {
    if (AnimPlayer* p = act_player(a)) p->clear_move();
    a.cx = a.qx = a.x12;
    a.cy = a.qy = a.y14;
  }
  if (a.f36 & 1) act_finish(i);
}

void EventScene::act_step(int i) {
  // FUN_00429ef6: 다음 단계 시작
  Battle::AttackAnim& A = battle_->anim;
  Battle::Actor& a = A.actors[static_cast<size_t>(i)];
  const Battle::ActStep& st = a.steps[static_cast<size_t>(a.cur)];
  a.x12 = st.sx;
  a.y14 = st.sy;
  a.h1e = st.height;
  a.x16 = a.h1e == 0 ? st.dx : st.sx;
  a.y18 = a.h1e == 0 ? st.dy : st.sy;
  a.cx = a.x12;
  a.cy = a.y14;
  a.qx = a.x16;
  a.qy = a.y18;
  act_play(a, st);
  a.ox = st.ox;
  a.oy = st.oy;
  a.fade = SpriteFade{};
  if (st.f37 & 1) a.fade.start(8, 200, true, battle_->now);  // FUN_0040d6de(8, 200)
  if (st.f37 & 2) {
    A.cam_actor = i;
    A.cam_mode = 2;
  }
}

bool EventScene::act_advance(int i) {
  // FUN_00429c87: 재생 중이면 true
  Battle::Actor& a = battle_->anim.actors[static_cast<size_t>(i)];
  Unit* u = a.unit >= 0 ? units_[static_cast<size_t>(a.unit)].get() : nullptr;
  if ((a.f36 & 2) && (!u || !u->player.active())) {
    act_done(i);
    return false;
  }
  AnimPlayer* p = act_player(a);
  // 엔진 보정: 시트에 없는 동작(번호 −1)은 바로 끝난 단계로 본다. 원본(FT2 FUN_00438900 → FUN_0042de50)은 −1을 검사하지
  // 않고 동작 표 앞의 메모리를 읽는다. 유닛 인스턴스 배우(종류 1)는 유닛의 서 있는 반복 동작이 남아 끝나지 않았다
  // (EVENT10: DEFENSE가 없는 존(종족 37)을 적이 빗맞히면 적 턴이 멈춤)
  const bool missing = a.cur < static_cast<int>(a.steps.size()) && a.steps[static_cast<size_t>(a.cur)].anim < 0;
  if (!p || !p->active() || missing) {  // FUN_00429def: 다음 단계
    Sheet* sh = act_sheet(a);
    a.offset += sh ? anim_frame_count(sh->tables, a.steps[static_cast<size_t>(a.cur)].anim) : 0;
    ++a.cur;
    if (a.cur < static_cast<int>(a.steps.size())) {
      act_step(i);
      return true;
    }
    act_done(i);
    return false;
  }
  // FUN_0042a0b9: 높이가 바뀌는 단계나 화살이면 가장 가까운 칸으로
  if (a.h1e == 0 && !a.arrow) {
    a.qx = a.x16;
    a.qy = a.y18;
  } else {
    int x, y, ddx, ddy;
    act_nearest(i, x, y, ddx, ddy);
    a.x16 = x;
    a.y18 = y;
    if (a.arrow) {
      a.qx = x;
      a.qy = y;
    } else {
      a.cx = a.qx = x;
      a.cy = a.qy = y;
    }
  }
  return true;
}

void EventScene::act_finish(int i) {
  // FUN_00428e3e: 남은 연결·소리, 인스턴스 숨김. 자기 시트면 유닛을 끝 칸에 STAND 첫 그림으로
  Battle::AttackAnim& A = battle_->anim;
  {
    Battle::Actor& a = A.actors[static_cast<size_t>(i)];
    std::vector<int> rest;
    for (size_t k = a.link_next; k < a.links.size(); ++k) rest.push_back(a.links[k].second);
    for (size_t k = a.sound_next; k < a.sounds.size(); ++k) {
      char name[16];
      std::snprintf(name, sizeof name, "battle%02d", a.sounds[k].second);
      if (sound_) sound_->voice(name);
    }
    a.link_next = a.links.size();
    a.sound_next = a.sounds.size();
    for (int r : rest) act_start(r);
  }
  Battle::Actor& a = A.actors[static_cast<size_t>(i)];
  Unit* u = a.unit >= 0 ? units_[static_cast<size_t>(a.unit)].get() : nullptr;
  a.visible = false;
  if (a.kind == 1 && u) u->main_visible = false;
  if (a.own_sheet && u) {
    uint8_t fl;
    const std::string nm = act_name(u->u.dir, "STAND", fl, u);
    play(*u, nm, fl);
    u->player.set_play(0x80);  // 첫 그림에 멈춤
    u->shadow_pin = false;
  }
  if (u) u->main_visible = true;
  a.inst = false;
}

void EventScene::act_camera() {
  // FUN_00429155: 모드 1 = 배우 칸 + 추가 오프셋 + 이동, 모드 2 = x만 따라가고 y는 바닥 기울기(x/2)
  Battle::AttackAnim& A = battle_->anim;
  if (A.cam_actor < 0 || A.cam_mode == 0) return;
  Battle::Actor& a = A.actors[static_cast<size_t>(A.cam_actor)];
  if (a.state != 3) return;
  AnimPlayer* p = act_player(a);
  int x, y;
  cell_pos(a.x12, a.y14, x, y);
  const int mx = a.ox + (p ? p->disp_x() : 0), my = a.oy + (p ? p->disp_y() : 0);
  if (A.cam_mode == 1) {
    x += mx;
    y += my;
  } else if (A.cam_mode == 2) {
    const int dir = a.steps[static_cast<size_t>(std::min<size_t>(static_cast<size_t>(a.cur), a.steps.size() - 1))].dir;
    x += mx;
    y += (dir == 0 || dir == 3) ? (-mx >> 1) : (mx >> 1);
  } else {  // 모드 3: 화살 x를 따라가고 y는 쏜 칸과 멈춘 칸을 잇는 직선에서 (FUN_00429520)
    x += mx;
    y += my;
    int x0, y0, x1, y1;
    cell_pos(A.line_x0, A.line_y0, x0, y0);
    cell_pos(A.line_x1, A.line_y1, x1, y1);
    if (x1 != x0) {
      const float f = static_cast<float>(x - x0) / static_cast<float>(x1 - x0);
      x = x0 + static_cast<int>(f * static_cast<float>(x1 - x0));
      y = y0 + static_cast<int>(f * static_cast<float>(y1 - y0));
    }
  }
  set_center(x, y);  // FUN_004292ab
  clear_pos_overrides();
  for (auto& o : A.actors)
    if (o.state == 3 || o.state == 4) {
      o.cx = o.x12;
      o.cy = o.y14;
      o.qx = o.x16;
      o.qy = o.y18;
    }
}

bool EventScene::battle_start_attack_anim(int slot, const UnitRec& before, const std::vector<int>& path, bool enemy,
                                          bool charge) {
  // FUN_0042a1b9
  Battle& b = *battle_;
  BattleMap& m = *b.map;
  Battle::AttackAnim& A = b.anim;
  A = Battle::AttackAnim{};
  if (slot < 0 || !units_[static_cast<size_t>(slot)]) return false;
  A.slot = slot;
  A.enemy = enemy;
  std::vector<TargetEntry> targets(m.targets().begin(), m.targets().end());
  const int ntargets = static_cast<int>(targets.size());
  // FUN_0042ea33: 공격 번호 = 무기 +0x30 (0이면 1), 돌격 준비(+0x64)면 6
  const size_t wid = static_cast<uint16_t>(before[uf::kWeapon]);
  int attack_no = wid < tables_.items.size() ? tables_.items[wid][Item::kC14] : 1;
  if (attack_no == 0) attack_no = 1;
  if (rec32(state_.units[static_cast<size_t>(slot)], 0x32) == 1) attack_no = 6;  // 계산 뒤 레코드 (FUN_004233ba 안)
  // 화살 모드: 대상이 있고 돌격이 아니며 무기 공격 방식(+0x32)이 3. 번호 = 이동 끝 칸에서 겨눈 대상까지 막힘(FUN_0042eba3) + 1
  const bool arrow_mode = ntargets != 0 && !charge && wid < tables_.items.size() && tables_.items[wid][Item::kC15] == 3;
  const int aimed = m.bow_aimed >= 0 ? m.bow_aimed : (ntargets ? targets[0].slot : -1);
  m.anim_attacker = slot;  // DAT_004543e0 (다음 활 계산에도 남는다)
  int end_x = unit_x(before), end_y = unit_y(before);
  for (int d : path) {
    end_x += kDirDx[d & 3];
    end_y += kDirDy[d & 3];
  }
  if (arrow_mode && aimed >= 0) {
    const UnitRec& t = state_.units[static_cast<size_t>(aimed)];
    attack_no = (m.bow_blocked(end_x, end_y, unit_x(t), unit_y(t)) ? 1 : 0) + 1;
  }
  if (arrow_mode && fs_.exists("sprite/Missile.apd")) {  // FUN_004080ff(9, 'Missile')
    load_sheet("Missile.apd", kSlotCharacter, true);
    A.sheets.push_back(std::move(object_sheets_.back()));
    object_sheets_.pop_back();
    if (A.sheets.back()->ok) A.missile_sheet = A.sheets.back().get();
  }
  if (ntargets != 0 && fs_.exists("sprite/Hitmark.apd")) {  // FUN_004080ff(9, 'Hitmark'), 콜백 FUN_0042af74
    load_sheet("Hitmark.apd", kSlotCharacter, true);
    A.sheets.push_back(std::move(object_sheets_.back()));
    object_sheets_.pop_back();
    if (A.sheets.back()->ok) A.hit_sheet = A.sheets.back().get();
  }
  const int a0 = act_new(slot, 0, unit_x(before), unit_y(before));
  if (a0 < 0) {
    A = Battle::AttackAnim{};
    return false;
  }
  Unit& au = *units_[static_cast<size_t>(slot)];
  A.actors[static_cast<size_t>(a0)].shadow = au.has_shadow && au.shadow_visible;  // FUN_0042b48d
  Sheet* sh = A.actors[static_cast<size_t>(a0)].sheet;
  const auto find = [&](Sheet* s, const std::string& name) {
    return s ? s->sheet.apd().find_anim(name) : -1;
  };
  const auto height = [&](int x, int y) {
    const MapCell* c = m.cell(x, y);
    return c ? static_cast<int>(c->height) : 0;
  };
  const int adir = state_.units[static_cast<size_t>(slot)][uf::kDir];
  if (ntargets != 0 && targets[0].slot >= 0) {
    const UnitRec& t0 = state_.units[static_cast<size_t>(targets[0].slot)];
    if (b.attack_log.size() >= 64) b.attack_log.erase(b.attack_log.begin());
    b.attack_log.push_back("slot " + std::to_string(slot) + " dir " + std::to_string(adir) + " at " +
                           std::to_string(end_x) + "," + std::to_string(end_y) + " target " +
                           std::to_string(targets[0].slot) + " " + std::to_string(unit_x(t0)) + "," +
                           std::to_string(unit_y(t0)));
  }
  const auto screen_delta = [&](int x0, int y0, int x1, int y1, int& dx, int& dy) {  // FUN_004115d0 두 칸의 차
    int ax, ay, bx, by;
    cell_screen(x0, y0, ax, ay);
    cell_screen(x1, y1, bx, by);
    dx = bx - ax;
    dy = by - ay;
  };
  // 나는 종족: 종족 지형 0 비용(+0x3E)이 99가 아님 (DAT_004543f0) → FUN_0042d7bd
  const int arace = static_cast<uint16_t>(before[uf::kRace]);
  // FT2 FUN_00439b40 (DAT_0044c0b8): 필드에서 나는 종족, 상태 0xB(부유), LEVITATE 장비도
  const bool flyer = game_ == Game::FT2 ? battle_->map->ignores_height(before)
                                        : static_cast<size_t>(arace) < tables_.races.size() &&
                                              tables_.races[static_cast<size_t>(arace)][Race::kMoveCost0] != 99;
  const auto push_step = [&](const Battle::ActStep& st) { A.actors[static_cast<size_t>(a0)].steps.push_back(st); };
  // FUN_0042c4bf: 제자리 단계
  const auto step_here = [&](const char* name, int dir, int x, int y) {
    Battle::ActStep st;
    uint8_t fl;
    st.anim = find(sh, act_name(dir, name, fl, &au));
    st.flags = fl;
    st.sx = st.ex = st.dx = x;
    st.sy = st.ey = st.dy = y;
    st.dir = dir;
    push_step(st);
  };
  // FUN_0042e1b9: 한 칸 날기 (이동 (dx, dy)를 FUN_00448734로, 추가 오프셋 y = oy)
  const auto step_fly = [&](const char* name, int dir, int dx, int dy, int& x, int& y, int oy, int dur) {
    Battle::ActStep st;
    st.sx = st.dx = x;
    st.sy = st.dy = y;
    st.dir = dir;
    x += kDirDx[dir & 3];
    y += kDirDy[dir & 3];
    if (dir == 0) ++st.dy;
    if (dir == 1) ++st.dx;
    st.ex = x;
    st.ey = y;
    st.oy = oy;
    st.height = (height(st.ex, st.ey) - height(st.sx, st.sy)) * 8;
    uint8_t fl;
    const int an = find(sh, act_name(dir, name, fl, &au));
    if (fl & kAnimFlipX) dx = -dx;
    st.anim = compose_move(sh->tables, an, dx, dy, dur, 1, 1);
    st.flags = fl;
    push_step(st);
  };
  // FT1 FUN_0042e365: 날아오름(mode 0: JUMP1 + JUMP2로 0x30 오름) / 내려앉음(mode 1: DOWN2로 rise만큼 내림 + DOWN1).
  // FT2 FUN_0043c560은 같은 계산에 TAKE_OFF1 + TAKE_OFF2 / TOUCH_DOWN2 + TOUCH_DOWN2. FT2 라딧슈(char_04b) 등은 JUMP·DOWN·
  // RUN이 없어, FT1 이름으로 찾으면 단계가 비어 순간이동처럼 보였다 (3차 플레이 테스트 13번)
  const bool ft2 = game_ == Game::FT2;
  const auto takeoff_land = [&](int mode, int dir, int x, int y, int rise) {
    if (mode == 0) {
      rise = -rise;
      step_here(ft2 ? "TAKE_OFF1" : "JUMP1", dir, x, y);
    }
    Battle::ActStep st;
    uint8_t fl;
    const int an =
        find(sh, act_name(dir, mode == 0 ? (ft2 ? "TAKE_OFF2" : "JUMP2") : (ft2 ? "TOUCH_DOWN2" : "DOWN2"), fl, &au));
    st.flags = fl;
    st.sx = st.ex = st.dx = x;
    st.sy = st.ey = st.dy = y;
    st.oy = mode == 1 ? -rise : 0;
    st.dir = dir;
    st.anim = compose_move(sh->tables, an, 0, rise, 0, 2, 1);
    push_step(st);
    if (mode == 1) step_here(ft2 ? "TOUCH_DOWN2" : "DOWN1", dir, x, y);
  };
  if (flyer && !charge && !path.empty()) {
    // FUN_0042d85f: 날아오름, 경로 칸마다 날기 (FUN_0042d988), 내려앉음
    const int n = static_cast<int>(path.size());
    int cx = unit_x(before), cy = unit_y(before);
    takeoff_land(0, path[0], cx, cy, 0x30);
    // FUN_0042dad0: 경로 칸마다 높이(땅 × 8 + 그 칸 유닛 키 × 0.8, 출발 칸은 유닛 키 없음)
    struct Node {
      int x = 0, y = 0, dir = 4, alt = 0, ground = 0, sdx = 0, sdy = 0, z = 0;
    };
    std::vector<Node> nodes(static_cast<size_t>(n) + 1);
    {
      int x = cx, y = cy;
      for (int k = 0; k <= n; ++k) {
        Node& nd = nodes[static_cast<size_t>(k)];
        nd.x = x;
        nd.y = y;
        nd.dir = k < n ? path[static_cast<size_t>(k)] : 4;
        int uh = 0;
        if (k != 0) {
          const int o = m.unit_at(x, y);
          if (o >= 0 && units_[static_cast<size_t>(o)])
            uh = static_cast<int>(static_cast<double>(pose_height(*units_[static_cast<size_t>(o)])) * 0.8);  // FUN_0042801f
        }
        nd.ground = height(x, y) * 8;
        nd.alt = nd.ground + uh;
        if (k < n) {
          x += kDirDx[nd.dir & 3];
          y += kDirDy[nd.dir & 3];
        }
      }
    }
    // FUN_0042ddc2: 같은 방향 구간마다 높이 선 (오르막은 가장 가파른 점까지, 끝 구간은 끝 높이로)
    struct Seg {
      int from = 0, to = 0, diff = 0, start = 0, end = 0;
    };
    std::vector<Seg> segs;
    for (int a = 0; a < n;) {
      int bnd = a;
      do ++bnd;
      while (bnd < n && nodes[static_cast<size_t>(bnd)].dir == nodes[static_cast<size_t>(a)].dir);
      const bool last = nodes[static_cast<size_t>(bnd)].dir == 4;
      int p = a;
      int best;
      do {
        float slope = 0, f4 = 0;
        if (last) {
          const int base = segs.empty() ? nodes[static_cast<size_t>(p)].alt : segs.back().end;
          slope = static_cast<float>(nodes[static_cast<size_t>(bnd)].alt - base) / static_cast<float>(bnd - p);
          f4 = slope;
        }
        best = bnd;
        for (int c = p + 1; c <= bnd; ++c) {
          const float sl = static_cast<float>(nodes[static_cast<size_t>(c)].alt - nodes[static_cast<size_t>(p)].alt) /
                           static_cast<float>(c - p);
          if (slope <= sl) {
            best = c;
            slope = sl;
          }
        }
        if (f4 == slope) best = bnd;
        Seg sg;
        sg.from = p;
        sg.to = best;
        sg.start = segs.empty() ? nodes[static_cast<size_t>(p)].alt : segs.back().end;
        sg.end = last ? nodes[static_cast<size_t>(best)].alt
                      : std::max(nodes[static_cast<size_t>(best)].alt, nodes[static_cast<size_t>(p)].alt);
        sg.diff = sg.end - sg.start;
        segs.push_back(sg);
        p = best;
      } while (best != bnd);
      a = bnd;
    }
    // FUN_0042e009: 구간 안 칸마다 화면 이동과 높이 z
    for (const Seg& sg : segs) {
      const int len = sg.to - sg.from;
      if (len <= 0) continue;
      const Node& na = nodes[static_cast<size_t>(sg.from)];
      const Node& nb = nodes[static_cast<size_t>(sg.to)];
      int x0, y0, x1, y1;
      cell_pos(na.x, na.y, x0, y0);
      cell_pos(nb.x, nb.y, x1, y1);
      y0 = y0 + na.ground - sg.start;
      y1 = y1 + nb.ground - sg.end;
      const int sdx = (x1 - x0) / len, sdy = (y1 - y0) / len;
      int acc = 0;
      for (int c = sg.from; c < sg.to; ++c) {
        Node& nd = nodes[static_cast<size_t>(c)];
        nd.sdx = sdx;
        nd.sdy = sdy;
        nd.z = -((sg.start + acc) - nd.ground);
        acc += sg.diff / len;
      }
    }
    int x = cx, y = cy;
    for (int k = 0; k < n; ++k) {
      const Node& nd = nodes[static_cast<size_t>(k)];
      // FT1 FUN_0042d988: RUN1·RUN2, FT2 FUN_0043bec0: FLY1·FLY2 (DAT_0044c29c·0044c2a4)
      const char* nm = ft2 ? ((k % 2 == 0) ? "FLY1" : "FLY2") : ((k % 2 == 0) ? "RUN1" : "RUN2");
      step_fly(nm, nd.dir, nd.sdx, nd.sdy, x, y, nd.z - 0x30, 0);
    }
    takeoff_land(1, path[static_cast<size_t>(n - 1)], x, y, 0x30);
  }
  // 걷기 단계 (FUN_0042d341): 돌격이면 마지막 두 칸은 빼고
  if (!flyer) {
    int n = static_cast<int>(path.size());
    if (charge) n = std::max(n - 2, 0);
    int cx = unit_x(before), cy = unit_y(before);
    for (int k = 0; k < n; ++k) {
      const int dir = path[static_cast<size_t>(k)];
      Battle::ActStep st;  // FUN_0042d4ae
      st.sx = st.dx = cx;
      st.sy = st.dy = cy;
      st.dir = dir;
      cx += kDirDx[dir & 3];
      cy += kDirDy[dir & 3];
      if (dir == 1) ++st.dx;
      if (dir == 0) ++st.dy;
      st.ex = cx;
      st.ey = cy;
      st.height = (height(st.ex, st.ey) - height(st.sx, st.sy)) * 8;
      uint8_t fl;
      if (std::abs(st.height) <= 16) {
        st.anim = find(sh, act_name(dir, (k % 2 == 0) ? "RUN1" : "RUN2", fl, &au));
      } else {  // FUN_0042d616: JUMP1 + (오르면 JUMP2, 내리면 DOWN2) + DOWN1, 꼭대기 8, 70ms, 4점
        const int j1 = find(sh, act_name(dir, "JUMP1", fl, &au));
        const int j2 = find(sh, act_name(dir, st.height > 0 ? "JUMP2" : "DOWN2", fl, &au));
        const int j3 = find(sh, act_name(dir, "DOWN1", fl, &au));
        int dx, dy;
        screen_delta(st.sx, st.sy, st.ex, st.ey, dx, dy);
        if (fl & kAnimFlipX) dx = -dx;
        st.anim = compose_anim(sh->tables, j1, j2, j3, dx, dy, 8, 0x46, 4, st.height < 1 ? 2 : 1);
      }
      st.flags = fl;
      A.actors[static_cast<size_t>(a0)].steps.push_back(st);
    }
  }
  // 대상 반응 (FUN_0042be39): 공격 단계 si의 애니메이션 표시 프레임마다
  // owner: 연결할 배우, msh: 그 애니메이션의 시트, only_first: DAT_00454404(화살이 맞은 유닛)이 있으면 첫 항목만
  const auto reactions = [&](int owner, int si, Sheet* msh, int attack_anim, bool only_first) {
    const std::vector<std::pair<int, int>> marks =
        (msh && attack_anim >= 0) ? anim_markers(msh->tables, attack_anim) : std::vector<std::pair<int, int>>{};
    const int nm = static_cast<int>(marks.size());
    int groups = nm / ntargets;
    if (groups == 0) groups = 1;
    // 반응 배우 (FUN_0042c209 / FUN_0042c331) + 타격 효과 배우 (FUN_0042c573 / FUN_0042c6a6)
    const auto react = [&](int target, int hit, int marker) {
      Unit* tu = units_[static_cast<size_t>(target)].get();
      if (!tu) return -1;
      const int r = act_new(target, 1, tu->u.x, tu->u.y);
      if (r < 0) return -1;
      Battle::Actor& ra = A.actors[static_cast<size_t>(r)];
      ra.shadow = tu->has_shadow && tu->shadow_visible;
      const int tdir = tu->u.dir;
      const char* nm2 = hit == 0 ? "DEFENSE" : kReact[tdir == adir ? 1 : 0][std::clamp(marker, 0, 4)];
      Battle::ActStep rs;
      rs.sx = rs.ex = rs.dx = tu->u.x;
      rs.sy = rs.ey = rs.dy = tu->u.y;
      rs.dir = tdir;
      uint8_t f2;
      rs.anim = find(tu->sheet, act_name(tdir, nm2, f2, tu));
      // 엔진 보정: FT2 존(종족 37, char_37a)에는 DEFENSE가 없다. 원본은 번호 −1을 검사하지 않고 동작 표 앞 메모리를
      // 읽는데, 원본 게임 화면에서는 빗맞을 때 엎드린 모습(F.DEAD P18 / B.DEAD P19)이었다 (3차 플레이 테스트 18번)
      if (rs.anim < 0 && hit == 0 && game_ == Game::FT2) rs.anim = find(tu->sheet, act_name(tdir, "DEAD", f2, tu));
      rs.flags = f2;
      ra.steps.push_back(rs);
      if (hit != 0) {
        const int h = act_new(target, 2, tu->u.x, tu->u.y);
        if (h >= 0) {
          Battle::Actor& ha = A.actors[static_cast<size_t>(h)];
          Battle::ActStep hs;
          hs.sx = hs.ex = hs.dx = ha.x12;
          hs.sy = hs.ey = hs.dy = ha.y14;
          hs.dir = adir;
          uint8_t f3;
          hs.anim = find(ha.sheet, act_name(adir, "HITMARK", f3, nullptr));
          hs.flags = f3;
          hs.ox = -16;  // 원본 버그: +0x30에 0xFFF0 (y 대신 x 오프셋)
          ha.steps.push_back(hs);
          ha.x16 = hs.dx;
          ha.y18 = hs.dy;
          ha.state = 2;
          Battle::Actor& ra2 = A.actors[static_cast<size_t>(r)];
          if (ra2.links.size() < 0x20) ra2.links.emplace_back(act_time(r, 0, 0), h);
        }
      }
      Battle::Actor& ra3 = A.actors[static_cast<size_t>(r)];
      ra3.x12 = rs.sx;
      ra3.y14 = rs.sy;
      ra3.x16 = rs.dx;
      ra3.y18 = rs.dy;
      ra3.state = 2;
      return r;
    };
    const auto link = [&](int time, int r) {
      Battle::Actor& aa = A.actors[static_cast<size_t>(owner)];
      if (aa.links.size() < 0x20) aa.links.emplace_back(time, r);
    };
    int k = 0;
    if (!only_first) {
      for (int c = 0; c < groups && k < nm; ++c)
        for (int t = 0; t < ntargets && k < nm; ++t, ++k) {
          const TargetEntry& e = targets[static_cast<size_t>(t)];
          if (e.slot < 0) continue;
          const int r = react(e.slot, e.hit, marks[static_cast<size_t>(k)].second);
          if (r < 0) continue;
          link(e.hit == 0 ? act_time(owner, std::max(si - 1, 0), 0) : act_time(owner, si, marks[static_cast<size_t>(k)].first), r);
        }
    } else {  // 첫 항목만: 빗나감이면 한 번, 맞으면 표시 프레임마다 (묶음 수만큼)
      const TargetEntry& e = targets[0];
      if (e.hit == 0) {
        if (e.slot >= 0) {
          const int r = react(e.slot, 0, nm ? marks[0].second : 0);
          if (r >= 0) link(act_time(owner, std::max(si - 1, 0), 0), r);
        }
      } else {
        for (int c = 0; c < groups && k < nm; ++c, ++k) {
          if (e.slot < 0) continue;
          const int r = react(e.slot, e.hit, marks[static_cast<size_t>(k)].second);
          if (r >= 0) link(act_time(owner, si, marks[static_cast<size_t>(k)].first), r);
        }
      }
    }
  };
  // 잔상 (FUN_0042ba6d): 단계 s0..s1을 복사한 배우 3개 (투명도 2·4·6), 공격자 프레임 1·3·5에 시작
  const auto afterimages = [&](int s0, int s1) {
    if (s0 >= s1) return;
    static const int kLevel[3] = {2, 4, 6};  // DAT_004541d0
    for (int k = 0; k < 3; ++k) {
      const int g = act_new(slot, 3, unit_x(before), unit_y(before));
      if (g < 0) continue;
      Battle::Actor& ga = A.actors[static_cast<size_t>(g)];
      ga.fade.level = kLevel[k];
      for (int q = s0; q < s1; ++q) ga.steps.push_back(A.actors[static_cast<size_t>(a0)].steps[static_cast<size_t>(q)]);
      ga.x12 = ga.steps[0].sx;
      ga.y14 = ga.steps[0].sy;
      ga.x16 = ga.steps[0].dx;
      ga.y18 = ga.steps[0].dy;
      ga.state = 2;
      const int time = act_time(a0, s0, k * 2 + 1);
      Battle::Actor& aa = A.actors[static_cast<size_t>(a0)];
      if (aa.links.size() < 0x20) aa.links.emplace_back(time, g);
    }
  };
  if (ntargets != 0 && flyer && charge && !path.empty()) {
    // FUN_0042e5a6: 나는 종족의 돌격. 날아올라 대상 쪽으로 DASH_ATTACK1A로 내리꽂고 DASH_ATTACK1B, 내려앉음
    int x = unit_x(before), y = unit_y(before);
    const int dir0 = path[0];
    takeoff_land(0, dir0, x, y, 0x30);
    const int ux = unit_x(before), uy = unit_y(before);
    const int a58 = height(ux, uy) * 8 + 0x30;
    const int tx = targets[0].slot >= 0 ? unit_x(state_.units[static_cast<size_t>(targets[0].slot)]) : ux;
    const int ty = targets[0].slot >= 0 ? unit_y(state_.units[static_cast<size_t>(targets[0].slot)]) : uy;
    const int a24 = height(tx, ty) * 8 + 0x18;
    int len = std::max(std::abs(ty - uy), std::abs(tx - ux));
    if (len == 0) len = 1;
    int sx0, sy0, sx1, sy1;
    cell_screen(ux, uy, sx0, sy0);
    sy0 += height(ux, uy) * 8 - a58;
    cell_screen(tx, ty, sx1, sy1);
    sy1 += height(tx, ty) * 8 - a24;
    const int sdx = (sx1 - sx0) / len, sdy = (sy1 - sy0) / len, salt = (a24 - a58) / len;
    const int dstep = -0x32 / len;
    int acc = 0, dur = 0x46;
    for (int k = 0; k < len - 2; ++k) {
      const int oy = height(x, y) * 8 - a58 + acc;
      step_fly("DASH_ATTACK1A", dir0, sdx, sdy, x, y, oy, 0x14);
      acc -= salt;
      dur += dstep;
    }
    {
      const int oy = height(x, y) * 8 - a58 + acc;
      step_fly("DASH_ATTACK1B", dir0, sdx, sdy, x, y, oy, dur);
      acc -= salt;
    }
    Battle::Actor& fa = A.actors[static_cast<size_t>(a0)];
    const int si = static_cast<int>(fa.steps.size()) - 1;
    fa.steps.back().f37 |= 0;  // (원본은 이 단계에 카메라 표시를 두지 않음)
    reactions(a0, si, sh, A.actors[static_cast<size_t>(a0)].steps[static_cast<size_t>(si)].anim, false);
    afterimages(si, si + 1);
    takeoff_land(1, dir0, x, y, (a58 - acc) - height(x, y) * 8);
  } else if (ntargets != 0) {
    Battle::Actor& a = A.actors[static_cast<size_t>(a0)];
    const int si = static_cast<int>(a.steps.size());
    Battle::ActStep st;
    st.sx = st.ex = st.dx = si == 0 ? a.x12 : a.steps.back().ex;
    st.sy = st.ey = st.dy = si == 0 ? a.y14 : a.steps.back().ey;
    st.dir = adir;
    uint8_t fl;
    if (charge) {  // FUN_0042b595: 두 칸 돌격 DASH_ATTACK1 + DASH_ATTACK1C (꼭대기 0x20, 프레임 시간 그대로, 모드 3)
      st.ex = st.sx + kDirDx[adir & 3] * 2;
      st.ey = st.sy + kDirDy[adir & 3] * 2;
      if (adir == 1) st.dx += 2;
      if (adir == 0) st.dy += 2;
      st.height = (height(st.ex, st.ey) - height(st.sx, st.sy)) * 8;
      int dx, dy;
      screen_delta(st.sx, st.sy, st.ex, st.ey, dx, dy);
      const int d1 = find(sh, act_name(adir, "DASH_ATTACK1", fl, &au));
      const int d2 = find(sh, act_name(adir, "DASH_ATTACK1C", fl, &au));
      if (fl & kAnimFlipX) dx = -dx;
      st.anim = compose_anim(sh->tables, -1, d1, d2, dx, dy, 0x20, 0, 0, 3);
    } else {  // FUN_0042c7a1: ATTACK%d
      char base[16];
      std::snprintf(base, sizeof base, "ATTACK%d", attack_no);
      st.anim = find(sh, act_name(adir, base, fl, &au));
    }
    st.flags = fl;
    st.f37 |= 2;
    a.steps.push_back(st);
    const int attack_anim = st.anim;
    if (charge) {
      reactions(a0, si, sh, attack_anim, false);
      afterimages(si, si + 1);
    } else {
      // 첫 대상의 크리티컬 표시(+0x10)나 공격자 돌격 준비(+0x64)면 잔상
      if (targets[0].flash != 0 || rec32(state_.units[static_cast<size_t>(slot)], 0x32) != 0) afterimages(si, si + 1);
      if (!arrow_mode) {
        reactions(a0, si, sh, attack_anim, false);
      } else if (aimed >= 0 && A.missile_sheet) {
        // 화살 배우 (FUN_0042c9dd → FUN_0042cd8a): 공격 단계 끝 칸에서 겨눈 대상 쪽으로
        const int ax = st.ex, ay = st.ey;
        const UnitRec& tr = state_.units[static_cast<size_t>(aimed)];
        const int dir = direction(ax, ay, unit_x(tr), unit_y(tr));
        const bool flip = dir == 2 || dir == 1;
        BattleMap::BowPath bp;
        bool stone = false;
        m.bow_target(ax, ay, aimed, &stone, &bp);
        const int g = act_new(slot, 4, ax, ay);
        if (g >= 0 && bp.n > 0) {
          Sheet* ms = A.missile_sheet;
          char base[16];
          std::snprintf(base, sizeof base, "ARROW%d", attack_no);
          uint8_t f1;
          const int an = find(ms, act_name(dir, base, f1, nullptr));
          if (flip) f1 |= kAnimFlipX;
          Battle::ActStep s0;
          s0.anim = compose_arrow(ms->tables, an, bp.px, bp.py, bp.stop, 0, bp.hit >= 0);
          s0.flags = f1;
          s0.sx = s0.dx = ax;
          s0.sy = s0.dy = ay;
          s0.ex = bp.cx[static_cast<size_t>(bp.stop)];
          s0.ey = bp.cy[static_cast<size_t>(bp.stop)];
          s0.oy = -0x18;
          s0.height = (height(s0.ex, s0.ey) - height(ax, ay)) * 8;
          s0.dir = dir;
          Battle::Actor& ga = A.actors[static_cast<size_t>(g)];
          ga.arrow = true;
          ga.steps.push_back(s0);
          if (bp.hit < 0 || targets[0].hit == 0) {  // 빗나간 화살: 멈춘 자리에서 0x30 아래로 떨어지며 사라짐 (ARROW2)
            Battle::ActStep s1;
            uint8_t f2;
            s1.anim = compose_move(ms->tables, find(ms, act_name(dir, "ARROW2", f2, nullptr)), 0, 0x30, 0, 1, 1);
            s1.flags = f2;
            s1.sx = s1.dx = s1.ex = s0.ex - kDirDx[dir & 3];
            s1.sy = s1.dy = s1.ey = s0.ey - kDirDy[dir & 3];
            if (!stone) {
              int px, py, qx, qy;
              cell_screen(ax, ay, px, py);
              cell_screen(s1.sx, s1.sy, qx, qy);
              px += flip ? -bp.px[static_cast<size_t>(bp.stop)] : bp.px[static_cast<size_t>(bp.stop)];
              s1.ox = px - qx;
              s1.oy = (py + bp.py[static_cast<size_t>(bp.stop)] - 0x18) - qy;
            } else {
              s1.ox = 0;
              s1.oy = -0x18;
            }
            s1.f37 = 1;
            s1.dir = dir;
            ga.steps.push_back(s1);
          }
          A.line_x0 = ax;
          A.line_y0 = ay;
          A.line_x1 = s0.ex;
          A.line_y1 = s0.ey;
          // 공격 애니메이션의 첫 표시 프레임(없으면 전체 − 3)에 화살 시작
          const auto amarks = (sh && attack_anim >= 0) ? anim_markers(sh->tables, attack_anim) : std::vector<std::pair<int, int>>{};
          const int at = amarks.empty() ? anim_frame_count(sh->tables, attack_anim) - 3 : amarks[0].first;
          {
            Battle::Actor& aa = A.actors[static_cast<size_t>(a0)];
            if (aa.links.size() < 0x20) aa.links.emplace_back(act_time(a0, si, at), g);
          }
          reactions(g, 0, ms, A.actors[static_cast<size_t>(g)].steps[0].anim, bp.hit >= 0);
          Battle::Actor& gb = A.actors[static_cast<size_t>(g)];
          gb.h1e = gb.steps[0].height;
          gb.x12 = gb.steps[0].sx;
          gb.y14 = gb.steps[0].sy;
          gb.x16 = gb.h1e == 0 ? gb.steps[0].dx : gb.steps[0].sx;
          gb.y18 = gb.h1e == 0 ? gb.steps[0].dy : gb.steps[0].sy;
          gb.state = 2;
        }
      }
    }
  }
  {
    Battle::Actor& a = A.actors[static_cast<size_t>(a0)];
    if (a.steps.empty()) {
      A = Battle::AttackAnim{};
      return false;
    }
    a.state = 2;
    a.h1e = a.steps[0].height;
    a.x12 = a.steps[0].sx;
    a.y14 = a.steps[0].sy;
    a.x16 = a.h1e == 0 ? a.steps[0].dx : a.steps[0].sx;
    a.y18 = a.h1e == 0 ? a.steps[0].dy : a.steps[0].sy;
  }
  // 소리 (FUN_0042a2cf), 연결 정렬 (FUN_0042a8d1: 앞쪽과 바꾸는 선택 정렬)
  for (size_t i = 0; i < A.actors.size(); ++i)
    if (A.actors[i].state != 0 && A.actors[i].kind <= 2) act_add_sounds(static_cast<int>(i));
  for (auto& a : A.actors) {
    auto& l = a.links;
    for (size_t p = 0; p + 1 < l.size(); ++p)
      for (size_t q = p; q < l.size(); ++q)
        if (l[q].first < l[p].first) std::swap(l[p], l[q]);
  }
  A.active = true;
  act_start(a0);
  fader_.fade(nullptr, 10, 0xEC, 0, b.now);  // FUN_0044a4b4(0, 10, 0xEC, 0, 0)
  A.cam_actor = a0;
  A.cam_mode = 1;
  return true;
}

void EventScene::battle_anim_tick() {
  // FUN_00428345
  Battle& b = *battle_;
  Battle::AttackAnim& A = b.anim;
  if (!A.active) return;
  act_camera();
  for (size_t i = 0; i < A.actors.size(); ++i)
    if (A.actors[i].state == 3) {
      act_links(static_cast<int>(i));
      act_shadow(static_cast<int>(i));
    }
  for (auto& a : A.actors) {  // FUN_0040d9e5: 자기 인스턴스 애니메이션 (종류 1은 유닛과 함께 갱신)
    if (a.kind == 1 || !a.inst || !a.sheet) continue;
    a.player.update(a.sheet->tables, b.now);
    a.fade.tick(b.now);
  }
  // FUN_00429aef
  int running = 0;
  for (size_t i = 0; i < A.actors.size(); ++i)
    if (A.actors[i].state == 3 && act_advance(static_cast<int>(i))) ++running;
  if (running == 0)
    for (size_t i = 0; i < A.actors.size(); ++i)
      if (A.actors[i].state == 2) {
        act_start(static_cast<int>(i));
        ++running;
      }
  if (running != 0) return;
  // FUN_004288d1: 남은 배우 정리 → 결과 표시 (FUN_00415484 → FUN_00421e12)
  for (size_t i = 0; i < A.actors.size(); ++i)
    if (A.actors[i].state != 0 && A.actors[i].inst) act_finish(static_cast<int>(i));
  for (auto& up : units_)
    if (up) up->shadow_pin = false;
  const bool enemy = A.enemy;
  const int slot = A.slot;
  A = Battle::AttackAnim{};
  battle_show_results(enemy ? 1 : 0, slot);
}

int EventScene::act_slope_lift(const Battle::Actor& a, int drawn_x) {
  // 엔진 추가 (원본과 다름): 높이 차 16 이하(달리기 그대로)인 걸음은 원본이 높이를 칸이 바뀔 때 한 번에 붙여
  // 반 칸을 평지처럼 가다가 위아래로 튄다. 그려진 x가 두 칸 사이 어디쯤인지에 맞춰 높이를 나눠 준다
  if (a.steps.empty()) return 0;
  const Battle::ActStep& st = a.steps[std::min<size_t>(static_cast<size_t>(std::max(a.cur, 0)), a.steps.size() - 1)];
  if (st.height == 0 || std::abs(st.height) > 16 || (st.sx == st.ex && st.sy == st.ey)) return 0;
  int s0x, s0y, e0x, e0y;
  cell_screen(st.sx, st.sy, s0x, s0y);
  cell_screen(st.ex, st.ey, e0x, e0y);
  if (e0x == s0x) return 0;
  const int num = std::clamp((drawn_x - s0x) * st.height / (e0x - s0x), std::min(0, st.height), std::max(0, st.height));
  // 그리는 기준은 늘 출발 칸 (act_draw_base)
  return -num;
}

void EventScene::act_draw_base(const Battle::Actor& a, int& sx, int& sy) {
  // 엔진 보정 (원본과 다름): 높이가 바뀌는 단계는 FUN_0042a0b9가 기준점을 가장 가까운 칸으로 옮기는데 애니메이션
  // 이동 누적은 그대로라, 그 칸에서 그리면 점프 중간부터 한 칸 앞으로 튀었다가 단계가 끝나면 제자리로 돌아온다
  // (2단 높이 오르내림). 그리기는 단계 시작 칸(+0x12, 카메라가 매 프레임 놓는 칸) 기준으로 하고, 옮긴 칸은
  // 그리기 순서·그림자에만 쓴다
  if (a.h1e != 0 && !a.arrow) cell_screen(a.x12, a.y14, sx, sy);
  else cell_screen(a.cx, a.cy, sx, sy);
}

const std::vector<std::string>& EventScene::battle_attack_log() const {
  static const std::vector<std::string> kEmpty;
  return battle_ ? battle_->attack_log : kEmpty;
}

std::string EventScene::battle_react_anims() {
  std::string out;
  if (!battle_ || !battle_->anim.active) return out;
  for (auto& a : battle_->anim.actors) {
    if (a.kind != 1 || a.unit < 0) continue;
    Sheet* sh = act_sheet(a);
    AnimPlayer* p = act_player(a);
    if (!sh || !sh->ok || !p) continue;
    const int idx = p->anim();
    const auto& anims = sh->sheet.apd().anims;
    out += " " + std::to_string(a.unit) + ":" +
           (idx >= 0 && static_cast<size_t>(idx) < anims.size() ? anims[static_cast<size_t>(idx)].name : std::string("-"));
  }
  return out;
}

bool EventScene::battle_actor_pos(int unit, int& x, int& y) {
  if (!battle_ || !battle_->anim.active) return false;
  for (auto& a : battle_->anim.actors) {
    if (a.unit != unit || a.kind == 1 || !a.inst || !a.visible) continue;
    int sx, sy;
    act_draw_base(a, sx, sy);
    x = sx + a.ox + a.player.disp_x();
    y = sy + a.oy + a.player.disp_y() + act_slope_lift(a, x);
    x += scroll_x_;
    y += scroll_y_;
    return true;
  }
  return false;
}

void EventScene::act_sprites(std::vector<SpriteDraw>& sprites) {
  Battle::AttackAnim& A = battle_->anim;
  if (!A.active) return;
  for (auto& a : A.actors) {
    if (a.kind == 1 || !a.inst || !a.visible || !a.sheet || !a.sheet->ok) continue;
    Battle::Actor* ap = &a;
    SpriteDraw d;
    d.depth = a.qx + a.qy;
    d.mode = a.draw_kind;
    d.draw = [this, ap](Surface8& dst) {
      int sx, sy;
      act_draw_base(*ap, sx, sy);
      sy += act_slope_lift(*ap, sx + ap->ox + ap->player.disp_x());
      return ap->sheet->sheet.draw_pose(dst, ap->player.pose(), ap->player.draw_flip(),
                                        sx + ap->ox + ap->player.disp_x(), sy + ap->oy + ap->player.disp_y(),
                                        ap->fade.level);
    };
    sprites.push_back(std::move(d));
  }
}

}  // namespace ft
