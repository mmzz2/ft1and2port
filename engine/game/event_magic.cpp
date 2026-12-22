// 전투 마법·아이템 애니메이션 (게임 모드 3): 시작 FUN_00419eae, 매 프레임 FUN_0041bed2.
// 문서: docs/re/BATTLE_ANIM.md "마법 애니메이션"
//
// 구현한 것: 시전 동작(cast?a → cast?b), 범위 칸마다 F.EFFECT / B.EFFECT (고리 순서 지연), 숨결(0x47~0x4C)의
// 직선 칸, 마법 소리(magic%02d)와 그 시각, 마법별 팔레트 효과, 대상의 맞은 자세(FUN_00420031),
// 끝(효과와 소리가 모두 끝남)에 시전자 자세를 되돌리고 결과 표시.
// 개별 연출: 모든 FT1 개별 연출 마법 (9, 0xC, 0x13, 0x1C, 0x1D, 0x1F, 0x23, 0x25, 0x26, 0x2F, 0x37·0x51, 0x3A, 0x3C·0x4D,
// 0x3D, 0x3E, 0x3F, 0x40)과 이름 있는 추가 소리.
// 시작 때 난수를 쓰는 마법(0xC, 0x13, 0x23, 0x2F, 0x3A, 0x40)은 그림이 없어도 난수 호출 수·순서를 원본대로 한다
// (전투 계산과 같은 난수 FUN_004074ed라 뒤의 결과가 달라지므로).
// 원본과 다른 점 (docs/KNOWN_ISSUES.md "마법 애니메이션"):
//   - 거리 3을 넘는 칸의 지연: 원본은 25항목 표(DAT_00453b60) 뒤의 메모리를 찾아 읽는다. 고리 순서를 이어서 쓴다.
//   - 마법 소리도 효과음 채널 하나를 함께 쓴다 (원본은 따로 된 DirectSound 버퍼).
//   - 직선 마법 투사체의 카메라 따라가기(FUN_00401070)는 없다. 0x26 horse 반복 소리는 끝에 멈춘다.
//   - 화면을 고정하는 마법(9, 0xC, 0x13, 0x23, 0x2F, 0x40)은 원본이 맵과 유닛을 한 장으로 찍어 두고 유닛을 숨긴 채 효과만
//     그 위에 그린다. 엔진은 맵을 계속 그리고 효과를 맵 조각 위에 그린다.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "game/event_scene.h"
#include "core/bmp.h"
#include "game/rules.h"
#include "game/magic_math.h"

namespace ft {

using namespace magic;

namespace {
// 시전 동작 이름 (FUN_00419eae / FUN_0041bed2)
const char* cast_base(int id) {
  switch (id) {
    case 0x16: case 0x17: case 0x18: case 0x19: case 0x33:
      return "cast3";
    case 0x1f: case 0x25: case 0x26: case 0x3c: case 0x3f: case 0x40:
      return "cast2";
    default:
      return "cast1";
  }
}

// FT2 시전 동작 이름 (FUN_00432950 / FUN_00434880)
const char* cast_base_ft2(int id) {
  switch (id) {
    case 0xe: case 0x25: case 0x26: case 0x36: case 0x3c: case 0x3f: case 0x40:
      return "cast2";
    case 0x1f:
      return "cast3";
    default:
      return "cast1";
  }
}

// 연출 번호: FT1은 마법 번호 그대로. FT2(FUN_00432950·FUN_00434880)는 FT1과 같은 연출이면 그 번호,
// FT2에만 있는 연출은 0x1000 + 번호, FT1 개별 연출이 FT2에서는 없는 번호도 0x1000 + 번호 (기본 처리)
int magic_case(Game g, int id) {
  if (g == Game::FT1) return id;
  switch (id) {
    case 9: case 0x13: case 0x14: case 0x1a: case 0x1d: case 0x27: case 0x29: case 0x35: case 0x45: case 0x4d:
    case 0x4e: case 0x52: case 0x53:
      return 0x1000 + id;
    case 0x1e: case 0x25: case 0x26: case 0x3e:
      return 0x1000 + id;
    case 0xe: case 0x36:  // +0x64 = 1 (0x3F와 같음)
      return 0x3f;
    case 0x23:  // 표시 때 소리만 (0x22와 같은 묶음)
      return 0x22;
    default:
      return id;
  }
}

bool special_start(int id) {
  switch (id) {
    case 9: case 0xc: case 0x13: case 0x1d: case 0x23: case 0x25: case 0x26: case 0x2f: case 0x37: case 0x51:
    case 0x3a: case 0x3c: case 0x4d: case 0x3d: case 0x3e: case 0x3f: case 0x40:
    case 0x1009: case 0x1013: case 0x101a: case 0x101d: case 0x1027: case 0x1035: case 0x104d: case 0x104e:
    case 0x1052: case 0x1053:
      return true;
    default:
      return false;
  }
}

// FUN_0043f12f: 방향 0·1이면 "F.", 아니면 "B." 접두어, 방향 1·2면 좌우 반전 0x10
std::string dir_name(int dir, const char* base, uint8_t& flags) {
  flags = (dir == 1 || dir == 2) ? kAnimFlipX : 0;
  return std::string((dir == 0 || dir == 1) ? "F." : "B.") + base;
}

const Palette& white_palette() {
  static const Palette kWhite = [] {
    Palette p;
    for (auto& e : p) e = Rgb{255, 255, 255};
    return p;
  }();  // DAT_00469D20
  return kWhite;
}
}  // namespace

int EventScene::battle_anim_mode(int* fx, int* started) const {
  if (fx) *fx = 0;
  if (started) *started = 0;
  if (!battle_) return 0;
  if (battle_->anim.active) return 2;
  if (!battle_->magic.active) return 0;
  if (fx) *fx = static_cast<int>(battle_->magic.fx.size());
  if (started)
    for (const auto& e : battle_->magic.fx) *started += e.delay == 0 ? 1 : 0;
  return 3;
}

int EventScene::magic_of_param(int param) const {
  if (param < 1000) return param;
  const size_t item = static_cast<size_t>(param - 1000);
  return item < tables_.items.size() ? static_cast<uint16_t>(tables_.items[item][Item::kC14]) : 0;
}

int EventScene::wav_ms(const std::string& name) {
  for (const auto& e : wav_ms_cache_)
    if (e.first == name) return e.second;
  int ms = 0;
  if (auto d = fs_.read("wave/" + name + ".wav")) {
    try {
      const PcmSound p = load_wav(*d);
      if (p.rate > 0 && p.channels > 0)
        ms = static_cast<int>(static_cast<long long>(p.samples.size() / static_cast<size_t>(p.channels)) * 1000 / p.rate);
    } catch (const std::exception&) {
      ms = 0;
    }
  }
  wav_ms_cache_.emplace_back(name, ms);
  return ms;
}

void EventScene::battle_magic_sound(uint32_t now, int volume) {
  Battle::MagicAnim& g = battle_->magic;
  if (g.sound.empty()) return;
  if (sound_) sound_->sound(g.sound, volume);
  g.sound_end = now + static_cast<uint32_t>(wav_ms(g.sound));
}

void EventScene::battle_damage_pose(int slot) {
  // FUN_00420031: 석화·냉동(상태 4·5)이면 자세를 다시 만들어 재생, 아니면 MIDDLE_DAMAGE 첫 그림 (재생 비트 없음)
  if (slot < 0 || slot >= static_cast<int>(units_.size()) || !units_[static_cast<size_t>(slot)]) return;
  Unit& u = *units_[static_cast<size_t>(slot)];
  if (u.u.status == 5 || u.u.status == 4) {
    rebuild_sprite(u, false);
    u.player.resume();
    return;
  }
  const int dir = u.u.dir;
  uint8_t flags = (dir == 1 || dir == 2) ? kAnimFlipX : 0;  // FUN_0043f12f: 낮은 바이트만
  if (large_race(u.u.race)) flags = 0;
  play(u, std::string((dir == 0 || dir == 1) ? "F." : "B.") + "MIDDLE_DAMAGE", flags);
}

void EventScene::battle_start_magic_anim(int slot, const UnitRec& before, int id, bool enemy) {
  Battle& b = *battle_;
  BattleMap& m = *b.map;
  Battle::MagicAnim& g = b.magic;
  g = Battle::MagicAnim{};
  if (id <= 0 || static_cast<size_t>(id) >= tables_.magic.size() || slot < 0 ||
      slot >= static_cast<int>(units_.size())) {
    battle_show_results(enemy ? 1 : 0, slot);
    return;
  }
  const uint32_t now = b.now;
  const Magic& mg = tables_.magic[static_cast<size_t>(id)];
  const int cid = magic_case(game_, id);  // 연출 번호
  const bool ft2 = game_ == Game::FT2;
  Rng& rng = state_.rng;
  g.active = true;
  g.enemy = enemy;
  g.slot = slot;
  g.id = id;
  g.caster_x = unit_x(before);  // 행동 칸 이동(FUN_004233ba)은 이 함수 다음
  g.caster_y = unit_y(before);
  for (const TargetEntry& e : m.targets()) g.targets.push_back(e.slot);
  const int fx = m.effect_x(), fy = m.effect_y();

  // 시전 동작: 본 스프라이트를 char_%02de.apd 인스턴스로 (콜백 0x90·0x40, 대형 종족 0x20·0x70)
  Unit* cu = units_[static_cast<size_t>(slot)].get();
  if (mg[Magic::kUserMask] != 0 && cu) {
    const int race = static_cast<uint16_t>(before[uf::kRace]);
    char name[32];
    std::snprintf(name, sizeof name, "char_%02de.apd", race);  // FUN_004080ff(0xB, 종족, 'e')
    if (fs_.exists(std::string("sprite/") + name)) {
      load_sheet(name, large_race(race) ? kSlotLarge : kSlotCharacter, false);
      g.caster_sheet = std::move(object_sheets_.back());
      object_sheets_.pop_back();
    }
    if (g.caster_sheet) {
      Unit& u = *cu;
      u.sheet = g.caster_sheet.get();
      u.player_sheet = nullptr;
      u.has_sprite = false;
      u.walking = false;
      u.main_visible = true;
      u.u.x = g.caster_x;
      u.u.y = g.caster_y;
      const int dir = u.u.dir;
      uint8_t flags = (dir == 1 || dir == 2) ? kAnimFlipX : 0;
      if (ft2 ? (race == 0x17 || race == 0x49) : large_race(race)) flags = 0;  // FT2: 종족 0x17·0x49는 반전 없음
      play(u, std::string((dir == 0 || dir == 1) ? "F." : "B.") + (ft2 ? cast_base_ft2(id) : cast_base(id)) + "a",
           flags | kAnimPlay);
    }
  }
  // 마법 소리 (마법 표 +0x2E). 읽기만 하고 재생은 마법별 시각에
  {
    char name[16];
    std::snprintf(name, sizeof name, "magic%02d", static_cast<uint16_t>(mg[Magic::kSfx]));
    if (fs_.exists(std::string("wave/") + name + ".wav")) g.sound = name;
  }
  {  // 카메라를 이펙트 칸으로
    int sx, sy;
    cell_pos(fx, fy, sx, sy);
    set_center(sx, sy);
  }
  // 이펙트 시트 (마법 표 +0x22, '0'이면 없음). 콜백: 0xD0부터 0x20색, 목표 팔레트에도 넣고 곧바로 적용
  if (!mg.effect.empty() && mg.effect[0] != '0' && fs_.exists("sprite/" + mg.effect + ".apd")) {
    load_sheet(mg.effect + ".apd", kSlotEffect, true);
    g.fx_sheet = std::move(object_sheets_.back());
    object_sheets_.pop_back();
    if (!g.fx_sheet->ok) g.fx_sheet.reset();
    else fader_.fade(nullptr, 0xD0, 0x20, 0, now);
  }
  const bool sheet = g.fx_sheet != nullptr;  // 인스턴스 만들기(FUN_0040c47c) 성공 조건
  // FUN_0040cbda(인스턴스, 이름, 플래그): 이펙트 시트의 애니메이션 (없으면 그림 없음)
  const auto anim = [&](AnimPlayer& p, const char* name, uint8_t flags) {
    if (!g.fx_sheet) return false;
    const int ai = g.fx_sheet->sheet.apd().find_anim(name);
    if (ai < 0) return false;
    p.start(g.fx_sheet->tables, ai, flags);
    return true;
  };
  const auto make_inst = [&](Battle::MagicFx& e, bool front) {
    if (front) e.has_f = anim(e.f, "F.EFFECT", kAnimStatic);
    else e.has_b = anim(e.b, "B.EFFECT", kAnimStatic);
  };
  const int area = static_cast<uint16_t>(mg[Magic::kArea]);
  const bool to_friend = mg[Magic::kTarget] == 1;
  int fsx, fsy;  // FUN_004115d0: 이펙트 칸의 화면 좌표
  // FT2: 시전자에서 거리 r 안의 무작위 칸 (막힌 칸·flag_b 아님, 화면 y < 0x1E0). 난수 순서는 원본 그대로
  const auto rand_cell = [&](int r, int& x, int& y) {
    while (true) {
      x = rng.next(r * 2 + 1) - r + g.caster_x;
      y = rng.next(r * 2 + 1) - r + g.caster_y;
      int sx, sy;
      cell_screen(x, y, sx, sy);
      const MapCell* c = m.cell(x, y);
      if (!c || c->flag_a != 0 || c->flag_b != 0) continue;
      if (std::abs(x - g.caster_x) + std::abs(y - g.caster_y) > r || sy > 0x1df) continue;
      return;
    }
  };
  cell_screen(fx, fy, fsx, fsy);
  switch (cid) {
    case 0: case 0x1c: case 0x1f:
      break;
    case 9: {  // 피닉스: phoenix(종류 3)가 화면 오른쪽에서 왼쪽으로, 불꽃 10×5개
      Battle::MagicFx e;
      if (sheet) {
        e.f_kind = 3;
        e.has_f = anim(e.f, "phoenix", kAnimStatic);
        e.delay = 1;
        e.cx = g.caster_x;
        e.cy = g.caster_y;
        e.pinned = true;
        e.px = 0x3ac;
        e.py = 0xf0;
      }
      g.fx.push_back(std::move(e));
      for (int i = 0; i < 10; ++i)
        for (int j = 0; j < 5; ++j) {
          if (!sheet) continue;
          Battle::MagicFx p;
          p.has_f = anim(p.f, "F.EFFECT", kAnimStatic);
          p.delay = static_cast<uint32_t>(i * 100 + std::abs(j - 2) * 0x28 + 500);
          p.cx = g.caster_x;
          p.cy = g.caster_y;
          p.pinned = true;
          p.px = static_cast<int16_t>(std::abs(j - 2) * 0x28 - i * 0x50 + 0x280);
          p.py = static_cast<int16_t>((j * 4 - 8) * 0xf + fsy);
          g.fx.push_back(std::move(p));
        }
      break;
    }
    case 0xc:  // 블리자드: 눈 100개 (종류 3), 반지름 [2] = 난수(400) + 50, 각도 [3] = 난수(360), 지연 10
      for (int i = 0; i < 100 && sheet; ++i) {
        Battle::MagicFx p;
        p.f_kind = 3;
        p.has_f = anim(p.f, "snow1", kAnimStatic);
        p.x = rng.next(400) + 0x32;
        p.y = rng.next(0x168);
        p.delay = 10;
        p.cx = g.caster_x;
        p.cy = g.caster_y;
        g.fx.push_back(std::move(p));
      }
      break;
    case 0x1d:  // 메이시아: TOUCH_DOWN을 화면 가운데에 (처음부터 진행 중, 단계 0에서 보임)
      if (sheet) {
        Battle::MagicFx e;
        e.has_f = anim(e.f, "TOUCH_DOWN", kAnimStatic);
        e.delay = 0;
        e.cx = g.caster_x;
        e.cy = g.caster_y;
        e.pinned = true;
        e.px = 0x140;
        e.py = 0xf0;
        g.fx.push_back(std::move(e));
      }
      break;
    case 0x13: {  // 마메이드: ACTION을 화면 가운데에, 별 99개 (반지름 200~699, 각도)
      if (sheet) {
        Battle::MagicFx e;
        e.has_f = anim(e.f, "ACTION", kAnimStatic);
        e.delay = 500;
        e.cx = g.caster_x;
        e.cy = g.caster_y;
        e.pinned = true;
        e.px = 0x140;
        e.py = 0xf0;
        g.fx.push_back(std::move(e));
        for (int i = 1; i < 100; ++i) {
          Battle::MagicFx p;
          p.has_f = anim(p.f, "STAR", kAnimStatic);
          p.x = rng.next(500) + 200;
          p.y = rng.next(0x168);
          p.delay = 0;  // 처음부터 진행 중 (ACTION 프레임 0x23 뒤에 보임)
          g.fx.push_back(std::move(p));
        }
      }
      break;
    }
    case 0x23:  // 크에이크: 바위 30개 rock1~8, 화면 x [2], y [3], 속도 나눗수 [5] = 1·2 (처음부터 진행 중, 숨김)
      for (int i = 0; i < 0x1e && sheet; ++i) {
        Battle::MagicFx p;
        char name[16];
        std::snprintf(name, sizeof name, "rock%d", rng.next(8) + 1);
        p.has_f = anim(p.f, name, kAnimStatic);
        p.x = rng.next(0x280);
        p.y = rng.next(0x1e0);
        p.extra = rng.next(2) + 1;
        p.delay = 0;
        p.cx = g.caster_x;
        p.cy = g.caster_y;
        g.fx.push_back(std::move(p));
      }
      break;
    case 0x2f: {  // 엘리시아: ACTION1이 화면 위에서 내려오고, 별 99개 (지연 10~3009)
      if (sheet) {
        Battle::MagicFx e;
        e.has_f = anim(e.f, "ACTION1", kAnimStatic);
        e.delay = 1;
        e.cx = g.caster_x;
        e.cy = g.caster_y;
        e.pinned = true;
        e.px = 0x140;
        e.py = 0;
        g.fx.push_back(std::move(e));
        for (int i = 1; i < 100; ++i) {
          Battle::MagicFx p;
          p.has_f = anim(p.f, "STAR", kAnimStatic);
          p.delay = static_cast<uint32_t>(rng.next(3000) + 10);
          p.cx = g.caster_x;
          p.cy = g.caster_y;
          g.fx.push_back(std::move(p));
        }
      }
      break;
    }
    case 0x25: {  // 발처: 독수리(종류 4)가 오른쪽 위에서 칸마다 날아옴. [2], [3] = 이펙트 칸 화면 (y −0x60), [5] = 6
      if (sheet) {
        Battle::MagicFx e;
        e.f_kind = 4;
        e.has_f = anim(e.f, "f.run", kAnimStatic);
        e.cx = fx;
        e.cy = fy;
        e.x = fsx;
        e.y = fsy - 0x60;
        e.delay = 1;
        e.extra = 6;
        e.pinned = true;
        e.px = static_cast<int16_t>(e.extra * 0x40 + e.x);
        e.py = static_cast<int16_t>(e.y - std::abs(e.extra) * 0x20);
        g.fx.push_back(std::move(e));
      }
      break;
    }
    case 0x26: {  // 스탄피드: 타조와 흙먼지(종류 4)가 위에서 대각선으로 달려 지나감. [2], [3] = 이펙트 칸 화면, [5] = 6
      if (sheet) {
        Battle::MagicFx e;
        e.f_kind = e.b_kind = 4;
        const int cdir = cu ? cu->u.dir : 0;
        const uint8_t fl = (cdir == 2 || cdir == 1) ? kAnimFlipX : 0;
        e.has_f = anim(e.f, "f.run", fl | kAnimStatic);
        e.cx = fx;
        e.cy = fy;
        e.x = fsx;
        e.y = fsy;
        e.delay = 1;
        e.extra = 6;
        e.pinned = e.b_pinned = true;
        e.px = e.bpx = static_cast<int16_t>((fl == 0 ? 0x80 : -0x80) * e.extra + e.x);
        e.py = e.bpy = static_cast<int16_t>(e.y - std::abs(e.extra) * 0x40);
        e.has_b = anim(e.b, "effecta", kAnimStatic);
        e.f_shown = false;
        g.fx.push_back(std::move(e));
      }
      break;
    }
    case 0x3c: case 0x4d: case 0x104d: {  // 슬래셔·볼링 (FT2 0x4D 균열: CRACK 뒤 투사체): 시전자 옆 칸에서 걷는 투사체(종류 3)와 그림자 MIDDLE.M (경로는 나중에)
      if (sheet) {
        g.walk_dir = direction(g.caster_x, g.caster_y, fx, fy);
        int x = g.caster_x, y = g.caster_y;
        m.step(x, y, g.walk_dir);
        auto w = std::make_unique<Unit>();
        w->u.id = 10;
        w->u.x = x;
        w->u.y = y;
        w->u.dir = static_cast<int16_t>(g.walk_dir);
        w->sheet = g.fx_sheet.get();
        if (system_sheet_.ok) {
          const int ai = system_sheet_.sheet.apd().find_anim("middle.m");
          if (ai >= 0) {
            w->shadow.start(system_sheet_.tables, ai, kAnimStatic);
            w->has_shadow = true;
          }
        }
        g.walker = std::move(w);
        g.walk_x = x;
        g.walk_y = y;
        if (cid == 0x104d) {  // CRACK (종류 3, 방향 이름) 시전자 칸. 끝나면 투사체가 나간다
          Battle::MagicFx e;
          uint8_t fl;
          const std::string nm = dir_name(g.walk_dir, "CRACK", fl);
          e.has_f = anim(e.f, nm.c_str(), fl | kAnimStatic);
          e.f_kind = 3;
          e.x = e.cx = g.caster_x;
          e.y = e.cy = g.caster_y;
          g.fx.push_back(std::move(e));
        }
      }
      if (fs_.exists("sprite/hitmark.apd")) {  // FUN_004080ff(9, 'l')
        load_sheet("hitmark.apd", kSlotCharacter, false);
        g.hit_sheet = std::move(object_sheets_.back());
        object_sheets_.pop_back();
        if (!g.hit_sheet->ok) g.hit_sheet.reset();
      }
      break;
    }
    // ---- FT2 (FUN_00432950)에만 있는 연출 ----
    case 0x1009: {  // 화염 EFLITA: F.SET(화면 가운데, 투명 8에서 나타남), 불꽃 9개를 사거리 안 무작위 칸에 (숨김)
      Battle::MagicFx e;
      if (sheet) {
        e.has_f = anim(e.f, "F.SET", kAnimStatic);
        e.delay = 1;
        e.cx = g.caster_x;
        e.cy = g.caster_y;
        e.pinned = true;
        e.px = 0x140;
        e.py = 0xf0;
        e.f_fade.level = 8;  // FUN_0042e380(8)
      }
      g.fx.push_back(std::move(e));
      for (int i = 0; i < 9; ++i) {
        Battle::MagicFx p;
        if (sheet) {
          p.has_f = anim(p.f, "F.EFFECT", kAnimStatic);
          rand_cell(static_cast<uint16_t>(mg[Magic::kRangeMax]), p.x, p.y);
          p.cx = p.x;
          p.cy = p.y;
        }
        g.fx.push_back(std::move(p));
      }
      break;
    }
    case 0x1013:    // 큰눈보라 MDRAGON: F.COMEHERE(화면 가운데, 500ms), 눈송이 99개 SNOW1~3 (화면 좌표, [5] = 크기)
    case 0x101a: {  // 번개폭풍 T_DRAGON: F.COMEHERE(화면 가운데, 500ms), 번개 19개를 사거리 안 무작위 칸에
      Battle::MagicFx e;
      if (sheet) {
        e.has_f = anim(e.f, "F.COMEHERE", kAnimStatic);
        e.delay = 500;
        e.cx = g.caster_x;
        e.cy = g.caster_y;
        e.pinned = true;
        e.px = 0x140;
        e.py = 0xf0;
      }
      g.fx.push_back(std::move(e));
      for (int i = 0; i < (cid == 0x1013 ? 99 : 19); ++i) {
        Battle::MagicFx p;
        if (sheet) {
          if (cid == 0x1013) {
            const int k = rng.next(3) + 1;
            char nm[16];
            std::snprintf(nm, sizeof nm, "SNOW%d", k);
            p.has_f = anim(p.f, nm, kAnimStatic);
            p.x = rng.next(0x280);
            p.y = rng.next(0x1e0);
            p.extra = k;
            p.pinned = true;
            p.px = static_cast<int16_t>(p.x);
            p.py = static_cast<int16_t>(p.y);
          } else {
            p.has_f = anim(p.f, "THUNDER", kAnimStatic);
            rand_cell(static_cast<uint16_t>(mg[Magic::kRangeMax]), p.x, p.y);
            p.cx = p.x;
            p.cy = p.y;
          }
        }
        g.fx.push_back(std::move(p));
      }
      break;
    }
    case 0x101d:    // 붕괴 BANISH: F.EFFECT 20개를 사거리 안 무작위 칸에, 지연 0, 50, 100, …
    case 0x1027:    // 운석낙하 METEO: 운석 20개 (난수 30 중 10 미만이면 S_METEO), 지연 10~3009
      for (int i = 0; i < 20; ++i) {
        Battle::MagicFx p;
        if (sheet) {
          if (cid == 0x101d) p.has_f = anim(p.f, "F.EFFECT", kAnimStatic);
          rand_cell(static_cast<uint16_t>(mg[Magic::kRangeMax]), p.x, p.y);
          p.cx = p.x;
          p.cy = p.y;
          if (cid == 0x101d) {
            p.delay = static_cast<uint32_t>(i * 0x32);
          } else {
            p.has_f = anim(p.f, rng.next(0x1e) < 10 ? "S_METEO" : "L_METEO", kAnimStatic);
            p.delay = static_cast<uint32_t>(rng.next(3000) + 10);
          }
        }
        g.fx.push_back(std::move(p));
      }
      break;
    case 0x1035: {  // 저주 MARE: 이펙트 칸에 MARE (시전 b에서 보임), 대상마다 F.EFFECT
      Battle::MagicFx e;
      if (sheet) {
        e.has_f = anim(e.f, "MARE", kAnimStatic);
        e.cx = fx;
        e.cy = fy;
        g.fx.push_back(std::move(e));
      }
      for (int s : g.targets) {
        if (s < 0 || !sheet) continue;
        Battle::MagicFx p;
        p.has_f = anim(p.f, "F.EFFECT", kAnimStatic);
        p.x = p.cx = unit_x(state_.units[static_cast<size_t>(s)]);
        p.y = p.cy = unit_y(state_.units[static_cast<size_t>(s)]);
        g.fx.push_back(std::move(p));
      }
      break;
    }
    case 0x104e: {  // 미사일: 시전자 위 UP_MISSILE2 6개 (방향별 화면 오프셋), 대상마다 DOWN_MISSILE2
      // 방향 3의 4·5번은 원본 표(22쌍) 밖의 스택 값을 읽는다. 엔진은 방향 2를 좌우로 뒤집은 값
      static const int kOff[24][2] = {
          {-0x12, -0x34}, {0xc, -0x2a}, {-0x10, -0x38}, {0xe, -0x2e}, {-0xe, -0x3c}, {0x10, -0x32},
          {0x12, -0x34}, {-0xc, -0x2a}, {0x10, -0x38}, {-0xe, -0x2e}, {0xe, -0x3c}, {-0x10, -0x32},
          {-0x18, -0x34}, {6, -0x3e}, {-0x16, -0x38}, {8, -0x42}, {-0x14, -0x3c}, {0xa, -0x46},
          {0x18, -0x34}, {-6, -0x3e}, {0x16, -0x38}, {-8, -0x42}, {0x14, -0x3c}, {-0xa, -0x46}};
      int csx, csy;
      cell_screen(g.caster_x, g.caster_y, csx, csy);
      const int dir = static_cast<uint16_t>(before[uf::kDir]) & 3;
      for (int i = 0; i < 6 && sheet; ++i) {
        Battle::MagicFx p;
        p.has_f = anim(p.f, "UP_MISSILE2", kAnimStatic);
        p.x = p.cx = g.caster_x;
        p.y = p.cy = g.caster_y;
        p.pinned = true;
        p.px = static_cast<int16_t>(csx + kOff[dir * 6 + i][0]);
        p.py = static_cast<int16_t>(csy + kOff[dir * 6 + i][1]);
        g.fx.push_back(std::move(p));
      }
      for (int s : g.targets) {
        if (s < 0 || !sheet) continue;
        Battle::MagicFx p;
        p.has_f = anim(p.f, "DOWN_MISSILE2", kAnimStatic);
        p.cx = unit_x(state_.units[static_cast<size_t>(s)]);
        p.cy = unit_y(state_.units[static_cast<size_t>(s)]);
        p.x = g.caster_x;
        p.y = g.caster_y;
        g.fx.push_back(std::move(p));
      }
      break;
    }
    case 0x1052:  // 천사 소환: 상태 9(숨은) 적·NPC를 시전자 둘레 빈 칸으로 (상태 0, 시전자 방향, 숨김). 시전 b에서 나타남
      for (int i = 0; i < 50; ++i) {
        UnitRec& su = state_.units[static_cast<size_t>(i)];
        if (su[uf::kStatus] != 9 || su[uf::kAi] == 0 || su[uf::kAi] == 7) continue;
        int x = 0, y = 0, tries = 0;
        while (true) {  // 처음 20번은 버리고, 그 뒤 빈 칸이 나올 때까지
          do {
            ++tries;
            x = g.caster_x + rng.next(0x11) - 8;
            y = g.caster_y + rng.next(0x11) - 8;
          } while (tries < 0x14);
          const MapCell* c = m.cell(x, y);
          if (!c || c->flag_a != 0 || c->flag_b != 0 || m.unit_at(x, y) >= 0) continue;
          break;
        }
        su[uf::kX] = static_cast<int16_t>(x);
        su[uf::kX + 1] = static_cast<int16_t>(x >> 16);
        su[uf::kY] = static_cast<int16_t>(y);
        su[uf::kY + 1] = static_cast<int16_t>(y >> 16);
        su[uf::kDir] = before[uf::kDir];
        su[uf::kStatus] = 0;
        if (Unit* un = units_[static_cast<size_t>(i)].get()) {
          set_record(*un, su);
          rebuild_sprite(*un, false);
          un->main_visible = un->shadow_visible = un->icon_visible = false;  // FUN_0041abd0(0)
        }
        g.summoned.push_back(i);
      }
      break;
    case 0x1053:  // 별낙하 STARDUST: 별 80개 (화면 중심 기준 x −640~639, y −480~479, 거리 [5] = 0~299). 그림은 매 프레임
      for (int i = 0; i < 0x50 && sheet; ++i) {
        Battle::MagicFx p;
        p.x = rng.next(0x500) - 0x280;
        p.y = rng.next(0x3c0) - 0x1e0;
        p.cx = g.caster_x;
        p.cy = g.caster_y;
        p.pinned = true;
        p.px = static_cast<int16_t>(p.x);
        p.py = static_cast<int16_t>(p.y);
        p.extra = rng.next(300);
        g.fx.push_back(std::move(p));
      }
      break;
    case 0x3d: {  // 데스폴토: 카메라를 시전자로 (화면 가르기는 시전 b)
      int sx, sy;
      cell_pos(g.caster_x, g.caster_y, sx, sy);
      set_center(sx, sy);
      break;
    }
    case 0x3e: {  // 패왕후: 시전자 칸에 effect4(바로 재생), 대상 항목마다 직선 칸에 effect2(빈 칸)·f/b.effect3(유닛)
      if (!sheet) break;
      int x = g.caster_x, y = g.caster_y;
      const int dir = direction(x, y, fx, fy);
      Battle::MagicFx e;
      e.f_kind = (dir == 3 || dir == 2) ? 3 : 5;
      uint8_t fl;
      std::string nm = dir_name(dir, "effect4", fl);
      e.has_f = anim(e.f, nm.c_str(), fl | kAnimPlay);
      e.f_shown = true;
      e.cx = x;
      e.cy = y;
      e.delay = 1;
      g.fx.push_back(std::move(e));
      m.step(x, y, dir);
      const MapCell* c0 = m.cell(g.caster_x, g.caster_y);
      for (size_t i = 1; i < g.targets.size(); ++i) {
        m.step(x, y, dir);
        Battle::MagicFx p;
        p.x = p.cx = x;
        p.y = p.cy = y;
        int sx, sy;
        cell_screen(x, y, sx, sy);
        const MapCell* c = m.cell(x, y);
        sy += ((c ? c->height : 0) - (c0 ? c0->height : 0)) * 8;
        if (dir == 3 || dir == 2) sy += 0x18;
        p.pinned = p.b_pinned = true;
        p.px = p.bpx = static_cast<int16_t>(sx);
        p.py = p.bpy = static_cast<int16_t>(sy);
        p.delay = 1;
        if (g.targets[i] < 0) {
          nm = dir_name(dir, "effect2", fl);
          p.has_f = anim(p.f, nm.c_str(), fl | kAnimStatic);
        } else {
          nm = dir_name(dir, "f.effect3", fl);
          p.has_f = anim(p.f, nm.c_str(), fl | kAnimStatic);
          nm = dir_name(dir, "b.effect3", fl);
          p.has_b = anim(p.b, nm.c_str(), fl | kAnimStatic);
        }
        g.fx.push_back(std::move(p));
      }
      flash(0x20, 0xb0, 0x50, 8, now);
      break;
    }
    case 0x3f:
      break;
    case 0x37: case 0x51: {  // 라이프 스틸·화환: EFFECTA를 대상 칸에, 1.6초 뒤 EFFECTB를 시전자 칸에
      if (sheet) {
        Battle::MagicFx a;
        a.has_f = anim(a.f, "EFFECTA", kAnimStatic);
        a.x = a.cx = fx;
        a.y = a.cy = fy;
        a.delay = 1;
        g.fx.push_back(std::move(a));
        Battle::MagicFx c;
        c.has_f = anim(c.f, "EFFECTB", kAnimStatic);
        c.x = c.cx = g.caster_x;
        c.y = c.cy = g.caster_y;
        c.delay = 0x640;
        g.fx.push_back(std::move(c));
      }
      break;
    }
    case 0x3a:  // 문라이트: 대상마다 F.EFFECT ([2], [3] = 시전자 칸), 박쥐 40개 (화면 좌표, 방향 [5])
      if (sheet) {
        for (int s : g.targets) {
          Battle::MagicFx e;
          e.has_f = anim(e.f, "F.EFFECT", kAnimStatic);
          if (s >= 0) {
            e.cx = unit_x(state_.units[static_cast<size_t>(s)]);
            e.cy = unit_y(state_.units[static_cast<size_t>(s)]);
          }
          e.x = g.caster_x;
          e.y = g.caster_y;
          e.delay = 1;
          g.fx.push_back(std::move(e));
        }
        for (int i = 0; i < 0x28; ++i) {
          Battle::MagicFx p;
          p.x = rng.next(0x280);
          p.y = rng.next(0x1e0);
          p.delay = 1;
          p.extra = rng.next(4);
          p.cx = g.caster_x;
          p.cy = g.caster_y;
          p.pinned = true;
          p.px = static_cast<int16_t>(p.x);
          p.py = static_cast<int16_t>(p.y);
          uint8_t fl = (p.extra == 1 || p.extra == 2) ? kAnimFlipX : 0;  // FUN_0043f12f
          p.has_f = anim(p.f, (p.extra == 0 || p.extra == 1) ? "F.run1" : "B.run1", fl | kAnimStatic);
          g.fx.push_back(std::move(p));
        }
      }
      break;
    case 0x40:  // 서크리파이스: 별 100개 (반지름 200~699, 각도)
      for (int i = 0; i < 100 && sheet; ++i) {
        Battle::MagicFx p;
        p.has_f = anim(p.f, "STAR", kAnimStatic);
        p.x = rng.next(500) + 200;
        p.y = rng.next(0x168);
        p.delay = 1;
        g.fx.push_back(std::move(p));
      }
      break;
    case 0x47: case 0x48: case 0x49: case 0x4a: case 0x4b: case 0x4c: {
      // 숨결: 시전자에서 이펙트 칸 쪽으로 직선, 최소 사거리부터 F.EFFECT만, 지연 (i − 최소) × 100 + 1
      int x = g.caster_x, y = g.caster_y;
      const int dir = direction(x, y, fx, fy);
      const int lo = static_cast<uint16_t>(mg[Magic::kRangeMin]);
      for (int i = 1; i <= static_cast<uint16_t>(mg[Magic::kRangeMax]); ++i) {
        m.step(x, y, dir);
        const MapCell* c = m.cell(x, y);
        if (i < lo || !c || c->flag_a != 0 || c->flag_b != 0 || !sheet) continue;
        Battle::MagicFx e;
        e.x = e.cx = x;
        e.y = e.cy = y;
        make_inst(e, true);
        e.delay = static_cast<uint32_t>((i - lo) * 100 + 1);
        g.fx.push_back(std::move(e));
      }
      flash(0x20, 0xb0, 0x50, 8, now);
      break;
    }
    default: {
      if (special_start(cid) || !(area < 2 || area == 3)) break;  // 아직 없는 개별 연출 / 범위 종류 2·4·5
      int r = 0;
      if (area == 1) {  // FUN_00419e30: 레벨 − 습득 레벨 10 미만 0, 20 미만 1, 그 이상 2
        const int d = static_cast<uint16_t>(before[uf::kLevel]) - static_cast<uint16_t>(mg[Magic::kLearnLevel]);
        r = d < 10 ? 0 : (d < 20 ? 1 : 2);
      } else if (area == 3) {
        r = static_cast<uint16_t>(mg[Magic::kRangeMax]);
      }
      for (int y = fy - r; y <= fy + r; ++y)
        for (int x = fx - r; x <= fx + r; ++x) {
          const int dist = std::abs(x - fx) + std::abs(y - fy);
          const MapCell* c = m.cell(x, y);
          if (dist > r || !c || c->flag_a != 0 || c->flag_b != 0) continue;
          const int us = m.unit_at(x, y);
          if (us < 0 && to_friend) continue;
          if (us >= 0 && std::find(g.targets.begin(), g.targets.end(), us) == g.targets.end()) continue;
          Battle::MagicFx e;
          e.x = e.cx = x;
          e.y = e.cy = y;
          make_inst(e, true);
          make_inst(e, false);
          if (cid == 0x1e) e.delay = static_cast<uint32_t>(ring_index(x - fx, y - fy) * 300 + 200);
          else if (cid == 0x41 && !ft2) e.delay = static_cast<uint32_t>(dist * 200 + 100);
          else e.delay = static_cast<uint32_t>(ring_index(x - fx, y - fy) * 150 + 200);
          g.fx.push_back(std::move(e));
        }
      break;
    }
  }
  switch (cid) {
    case 5: case 0x33:
      for (auto& e : g.fx) e.delay = 1;
      break;
    case 10: case 0x20: case 0x28: case 0x2d:
      for (auto& e : g.fx) e.delay = 1000;
      break;
    case 0x3e:
      if (sound_) sound_->sound("gather");
      break;
    case 0x3f:
      if (sound_) sound_->sound("magic03");
      break;
    case 0x40:
      if (sound_) sound_->sound("magic03");
      flash(0x20, 0xb0, 0x3c, 4, now);
      break;
    case 0x43: case 0x44: case 0x45:
      for (auto& e : g.fx) e.delay = 100;
      flash(0x20, 0xb0, 0x50, 4, now);
      break;
    case 0x53: case 0x54: case 0x55: case 0x56: case 0x57: case 0x58: {
      // 캐논: 카메라를 시전자로, 마법 칸 4개(+0x38~+0x3E)를 한 칸씩 돌린다 (다음 행동의 마법이 바뀜)
      int sx, sy;
      cell_pos(g.caster_x, g.caster_y, sx, sy);
      set_center(sx, sy);
      UnitRec& r = state_.units[static_cast<size_t>(slot)];
      const int16_t first = r[uf::kMagic0];
      for (size_t w = uf::kMagic0; w < uf::kMagic0 + 3; ++w) r[w] = r[w + 1];
      r[uf::kMagic0 + 3] = first;
      if (cu) cu->rec = r;
      break;
    }
    default:
      break;
  }
  if (ft2) {  // FT2 FUN_00432950 끝 (LAB_0043440d)의 FT1과 다른 소리·팔레트
    const int race = static_cast<uint16_t>(before[uf::kRace]);
    switch (cid) {
      case 0x1014:
        if (sound_) sound_->sound("angry");
        break;
      case 0x18:
      case 0x28:
        if (race == 0xf && sound_) sound_->sound("cat");
        break;
      case 0x33:
        if (race == 0x10 && sound_) sound_->sound("threat");
        break;
      case 0x3a:
        flash(0x20, 0x70, 0, 4, now);
        break;
      default:
        break;
    }
  }
  // 화면을 찍어 두고 효과만 그 위에 그리는 마법 (FT2: 0xC, 0x13, 0x1A, 0x2F, 0x40, 0x53)
  g.overlay = ft2 ? (cid == 0xc || cid == 0x1013 || cid == 0x101a || cid == 0x2f || cid == 0x40 || cid == 0x1053)
                  : (id == 9 || id == 0xc || id == 0x13 || id == 0x23 || id == 0x2f || id == 0x40);
  g.t0 = (mg[Magic::kUserMask] == 0 || !g.caster_sheet) ? (now ? now : 1) : 0;
  g.stage = 0;
}

void EventScene::battle_magic_tick(uint32_t now) {
  Battle& b = *battle_;
  Battle::MagicAnim& g = b.magic;
  if (!g.active) return;
  const Magic& mg = tables_.magic[static_cast<size_t>(g.id)];
  const int id = magic_case(game_, g.id);  // 연출 번호 (FT2는 magic_case)
  const bool ft2 = game_ == Game::FT2;
  Rng& rng = state_.rng;
  for (auto& e : g.fx) {
    Sheet* sh = e.sheet ? e.sheet : g.fx_sheet.get();
    if (!sh) continue;
    if (e.has_f) e.f.update(sh->tables, now);
    if (e.has_b) e.b.update(sh->tables, now);
    e.f_fade.tick(now);
  }
  const auto named = [&](const char* name) {  // FUN_00436674 (효과음 채널, '*' = 반복)
    if (sound_) sound_->sound(name);
  };
  BattleMap& m = *b.map;
  // 직선 마법의 경로 (시전자 옆 칸부터 최대 사거리 − 1칸): 막힌 칸, +3 표시, 높이가 다르면(볼링은 오르막이면) 멈춤
  const auto start_walker = [&] {
    if (!g.walker) return;
    std::vector<int> path;
    int x = g.walk_x, y = g.walk_y;
    for (int k = 0; k < static_cast<uint16_t>(mg[Magic::kRangeMax]) - 1; ++k) {
      const int ox = x, oy = y;
      if (!m.step(x, y, g.walk_dir)) break;
      const MapCell* c = m.cell(x, y);
      const MapCell* o = m.cell(ox, oy);
      if (!c || c->flag_b != 0) break;
      const int h0 = o ? o->height : 0;
      if ((id == 0x4d || id == 0x104d) ? h0 < c->height : h0 != c->height) break;
      path.push_back(g.walk_dir);
    }
    if (path.empty()) {  // FUN_00402085 실패: 투사체는 나오지 않음
      g.walker.reset();
      return;
    }
    Unit& w = *g.walker;
    w.path = path;
    w.step = 0;
    w.walk_name = "run";
    w.walking = true;
    start_walk_step(w);
    g.walker_on = true;
  };
  const auto anim = [&](AnimPlayer& p, const char* name, uint8_t flags) {
    if (!g.fx_sheet) return false;
    const int ai = g.fx_sheet->sheet.apd().find_anim(name);
    if (ai < 0) return false;
    p.start(g.fx_sheet->tables, ai, flags);
    return true;
  };
  const auto damage_all = [&] {
    for (int s : g.targets) battle_damage_pose(s);
  };
  // 팔레트 버퍼 (FUN_0044a117 = 목표, FUN_0044a194 = 도착). 원본 버퍼는 B,G,R 순서 (+2가 R)
  const auto halve = [&](const Palette& src, bool r, bool gg, bool bb) {
    Palette p = src;
    for (int k = 0x20; k < 0xD0; ++k) {
      Rgb& c = p[static_cast<size_t>(k)];
      if (r) c.r = static_cast<uint8_t>(c.r >> 1);
      if (gg) c.g = static_cast<uint8_t>(c.g >> 1);
      if (bb) c.b = static_cast<uint8_t>(c.b >> 1);
    }
    return p;
  };
  // FT2 0x1D 모든 색 절반, 0x27 B·G 절반 (FUN_00417e70 → 0x4610F0)
  const auto cid_dark = [&](bool all) { return halve(fader_.target, all, true, true); };
  // 시전 a가 끝나면 시전 b (반복, 캐논은 한 번), 시작 시각
  if (g.t0 == 0) {
    Unit* u = units_[static_cast<size_t>(g.slot)].get();
    if (u && drawable(*u) && u->player.active()) {  // 41CB12: 시전 a 동안은 효과를 진행하지 않음
      const int c = u->player.counter();
      if (id == 0x3c && (c == 0x1d || c == 0x24)) {  // 슬래셔: 휘두르는 프레임에서 투사체 출발
        named("battle08");
        start_walker();
        g.t0 = now ? now : 1;
        g.last_counter = -1;
      } else if (id == 0x3d && (c == 9 || c == 0x16) && c != g.last_counter) {
        battle_magic_sound(now);
      }
      if (id == 0x3d) g.last_counter = c;
      return;
    }
    if (u && g.caster_sheet && u->sheet == g.caster_sheet.get()) {
      const int dir = u->u.dir;
      uint8_t flags = (dir == 1 || dir == 2) ? kAnimFlipX : 0;
      if (ft2 ? (u->u.race == 0x17 || u->u.race == 0x49) : large_race(u->u.race)) flags = 0;
      if (ft2) flags |= id == 0x104e ? kAnimPlay : (kAnimPlay | kAnimLoop);  // FT2 미사일만 한 번
      else flags |= (id < 0x53 || id > 0x58) ? (kAnimPlay | kAnimLoop) : kAnimPlay;
      play(*u, std::string((dir == 0 || dir == 1) ? "F." : "B.") + (ft2 ? cast_base_ft2(g.id) : cast_base(id)) + "b",
           flags);
    }
    g.t0 = now ? now : 1;
    g.last_counter = -1;
    g.t1 = 0;
    if (id >= 0x16 && id <= 0x19) named("magic07");  // cast3b 앞
    switch (id) {
      case 3: case 10: case 0xd: case 0x19: case 0x20: case 0x28: case 0x29: case 0x2c: case 0x2d: case 0x34:
      case 0x43: case 0x44:
        flash(0x20, 0xb0, 0x50, 4, now);
        break;
      case 9:  // 붉게 (B, G 절반)
        fader_.fade(&static_cast<const Palette&>(halve(fader_.target, false, true, true)), 0x20, 0xb0, 4, now);
        damage_all();
        break;
      case 0x13:  // 푸르게 (R, G 절반)
        fader_.fade(&static_cast<const Palette&>(halve(fader_.target, true, true, false)), 0x20, 0xb0, 4, now);
        damage_all();
        break;
      case 0xc:
        damage_all();
        flash(0x20, 0xb0, 0x3c, 4, now);
        battle_magic_sound(now);
        g.t1 = now;
        break;
      case 0x3a:
        damage_all();
        flash(0x20, 0x70, 0, 4, now);
        g.t1 = now;
        break;
      case 0x2f:
        flash(0x20, 0xb0, 0x3c, 4, now);
        break;
      case 0x1d:
        flash(0x20, 0x70, 0, 4, now);
        break;
      case 0x23:
        flash(0x20, 0x70, 0, 8, now);
        break;
      // ---- FT2 FUN_00434880 (시전 b) ----
      case 0x1009:  // 붉게 (B·G 절반), 속도 4. 맞은 자세는 불꽃이 나올 때
        fader_.fade(&static_cast<const Palette&>(halve(fader_.target, false, true, true)), 0x20, 0xb0, 4, now);
        break;
      case 0x1013:
        flash(0x20, 0xb0, 0x3c, 4, now);
        g.t1 = now;
        break;
      case 0x1014:
        named("angry");
        flash(0x20, 0xb0, 0x3c, 2, now);
        break;
      case 0x101a:
        flash(0x20, 0x70, 0x3c, 4, now);
        named("angry");
        break;
      case 0x101d:    // 모든 색 절반 (어둡게)
      case 0x1027: {  // 붉게 (B·G 절반). 목표 색에서 속도 2로, 맞은 자세
        const Palette p = cid_dark(id == 0x101d);
        fader_.fade(nullptr, 0x20, 0xb0, 0, now);
        fader_.fade(&p, 0x20, 0xb0, 2, now);
        if (id == 0x101d) battle_magic_sound(now);
        damage_all();
        break;
      }
      case 0x1035:
      case 0x104d:  // 저주 MARE / 균열 CRACK을 보이고 재생
        if (id == 0x1035) flash(0x20, 0x70, 0x46, 8, now);
        if (!g.fx.empty()) {
          g.fx[0].f_shown = true;
          g.fx[0].f.resume();
        }
        break;
      case 0x1052:  // 옮겨 놓은 유닛이 투명 8에서 50ms마다 나타남
        battle_magic_sound(now);
        for (int s : g.summoned)
          if (Unit* un = units_[static_cast<size_t>(s)].get()) {
            un->main_visible = un->shadow_visible = un->icon_visible = true;
            un->main_fade.level = 8;
            un->main_fade.start(0, 0x32, false, now);
          }
        break;
      case 0x1053:
        flash(0x20, 0x70, 0, 4, now);
        break;
      case 0x41:
        named("swing");
        break;
      case 0x53: case 0x54: case 0x55: case 0x56: case 0x57: case 0x58:
        fader_.fade(&white_palette(), 0x20, 0xb0, 0, now);
        fader_.fade(nullptr, 0x20, 0xb0, 4, now);
        named("battle15");
        break;
      case 0x1c:  // 사일렌스: 소리, 대상 자세 다시, BGM을 곧바로 0으로
        battle_magic_sound(now);
        for (int s : g.targets)
          if (s >= 0 && s != g.slot && units_[static_cast<size_t>(s)]) rebuild_sprite(*units_[static_cast<size_t>(s)], false);
        if (sound_) sound_->bgm_fade(0, 0, now);  // FUN_00419a1b(0, 0)
        break;
      case 0x1f:
        battle_magic_sound(now);
        break;
      case 0x25:
        named("whistle");
        break;
      case 0x26:
        damage_all();
        named("*horse");
        break;
      case 0x3d: {  // 데스폴토: 시전자 없이 화면을 찍어 기울기 2의 선으로 나눔 (왼쪽 A, 오른쪽 B)
        Unit* cu = units_[static_cast<size_t>(g.slot)].get();
        if (cu) cu->main_visible = cu->shadow_visible = false;
        Surface8 snap(0x280, 0x1e0, 0);
        draw(snap);
        g.split_a = snap;
        g.split_b = snap;
        for (auto& up : units_)  // FUN_004400d8(0), 시전자만 다시 보임
          if (up) up->main_visible = up->shadow_visible = up->icon_visible = false;
        if (cu) cu->main_visible = cu->shadow_visible = true;
        int sx, sy;
        cell_screen(g.caster_x, g.caster_y, sx, sy);
        const int dir = cu ? cu->u.dir : 0;
        for (int y = 0; y < 0x1e0; ++y) {
          const int lx = (dir == 3 || dir == 0) ? (sy - y) * 2 + sx : sx - (sy - y) * 2;
          const int a0 = std::max(lx, 0);
          for (int x = a0; x < 0x280; ++x) g.split_a.row(y)[x] = 0;
          const int b1 = std::min(lx, 0x280);
          for (int x = 0; x < b1; ++x) g.split_b.row(y)[x] = 0;
        }
        g.split = true;
        g.stage = dir;
        named("fault");
        break;
      }
      case 0x3e:
        g.buf2 = fader_.target;
        battle_magic_sound(now);
        break;
      case 0x4d:
        named("*bowl");
        start_walker();
        break;
      default:
        break;
    }
  }
  // 직선 마법의 투사체 (DAT_00460f38): 걷기, 칸이 바뀌면 그 칸의 대상에게 맞은 자세와 hitmark
  if (g.walker && g.walker_on) {
    Unit& w = *g.walker;
    if (w.sheet && w.sheet->ok) {
      w.player.update(w.sheet->tables, now);
      if (w.walking && !w.player.active()) {
        static const int kDx[4] = {0, 1, -1, 0}, kDy[4] = {1, 0, 0, -1};
        const int d = w.path[w.step];
        w.u.x += kDx[d];
        w.u.y += kDy[d];
        ++w.step;
        start_walk_step(w);
      }
    }
    if (!w.walking) {
      g.walker.reset();  // 투사체·그림자 지움
      g.walker_on = false;
    } else {
      if (w.u.x != g.walk_x || w.u.y != g.walk_y) {
        g.walk_x = w.u.x;
        g.walk_y = w.u.y;
        if (mg[Magic::kTarget] != 1) {
          int hit = -1;
          for (int s : g.targets)
            if (s >= 0 && unit_x(state_.units[static_cast<size_t>(s)]) == w.u.x &&
                unit_y(state_.units[static_cast<size_t>(s)]) == w.u.y)
              hit = hit < 0 ? s : hit;
          if (hit >= 0) {
            battle_damage_pose(hit);
            if (g.hit_sheet) {
              Battle::MagicFx h;
              h.sheet = g.hit_sheet.get();
              uint8_t fl;
              const std::string nm = dir_name(g.walk_dir, "hitmark", fl);
              const int ai = g.hit_sheet->sheet.apd().find_anim(nm);
              if (ai >= 0) {
                h.f.start(g.hit_sheet->tables, ai, fl | kAnimPlay);
                h.has_f = true;
                h.f_shown = true;
              }
              h.cx = h.x = w.u.x;
              h.cy = h.y = w.u.y;
              g.fx.push_back(std::move(h));
            }
            if (id == 0x3c || id == 0x4d || id == 0x104d) battle_magic_sound(now);
          }
        }
      }
    }
  }
  const int n = static_cast<int>(g.fx.size());
  const int fx = b.map->effect_x(), fy = b.map->effect_y();
  // 번개·폭염: 목표 팔레트 0x20~0xCF를 물들여 번쩍임. 효과 칸이 중심이면 흰색에서, 아니면 물든 색에서 돌아옴
  // 폭염(1·4): R = (R+510)/3, G·B × 80%. 번개: R·G = (x+510)/3, B × 80%
  const auto tint = [&](int i, const Battle::MagicFx& e, bool thunder) {
    Palette t = fader_.target;
    for (int k = 0x20; k < 0xD0; ++k) {
      Rgb& c = t[static_cast<size_t>(k)];
      c.r = static_cast<uint8_t>((c.r + 0x1fe) / 3);
      c.b = static_cast<uint8_t>(c.b * 0x50 / 100);
      c.g = static_cast<uint8_t>(thunder ? (c.g + 0x1fe) / 3 : c.g * 0x50 / 100);
    }
    if (e.x == fx && e.y == fy) {
      fader_.fade(&white_palette(), 0x20, 0xb0, 0, now);
      fader_.fade(n == 1 ? nullptr : &t, 0x20, 0xb0, 4, now);
    } else {
      fader_.fade(&t, 0x20, 0xb0, 0, now);
      fader_.fade(nullptr, 0x20, 0xb0, i < n - 1 ? 2 : 0x10, now);
    }
  };
  const auto target_at = [&](int x, int y) {
    for (int s : g.targets)
      if (s >= 0 && unit_x(state_.units[static_cast<size_t>(s)]) == x && unit_y(state_.units[static_cast<size_t>(s)]) == y)
        return s;
    return -1;
  };
  const auto sound_playing = [&] { return !g.sound.empty() && now < g.sound_end; };
  const auto elapsed10 = [&] { return static_cast<int>((now - g.t0) / 10); };  // 부호 없는 나눗셈
  // 버퍼(색 번호 0x20부터)를 팔레트에 곧바로 (FUN_0044a4b4(버퍼, 0x20, n, 0, 0))
  const auto apply_buf = [&](int count, int speed) {
    Palette p = fader_.dest();
    for (int k = 0x20; k < 0x20 + count; ++k) p[static_cast<size_t>(k)] = g.buf[static_cast<size_t>(k)];
    fader_.fade(&p, 0x20, count, speed, now);
  };
  // bmp\<이름>.bmp를 검정 화면 (0, 0)에 (FUN_004081f0(0x20, 10, 0x70)), 팔레트 0x20~0x8F를 버퍼로
  const auto load_bg = [&](const char* name) {
    g.bg_img = Surface8(0x280, 0x1e0, 0);
    g.bg = true;
    if (auto data = fs_.read(std::string("bmp/") + name + ".bmp")) {
      try {
        IndexedImage img = load_bmp(*data);
        relocate_palette(img, 0x20, 10, 0x70);
        g.bg_img.blit(img.pixels, Rect{0, 0, img.pixels.width(), img.pixels.height()}, 0, 0);
        for (int k = 0x20; k < 0x90; ++k) g.buf[static_cast<size_t>(k)] = img.palette[static_cast<size_t>(k)];
      } catch (const std::exception&) {
      }
    }
  };
  const auto white_all = [&] { fader_.fade(&white_palette(), 0x20, 0xd0, 0, now); };
  const int ntargets = static_cast<int>(g.targets.size());
  bool busy = g.walker_on;  // 투사체가 걷는 동안
  g.t10 = 0;
  for (int i = 0; i < n; ++i) {
    Battle::MagicFx& e = g.fx[static_cast<size_t>(i)];
    if (e.delay == 0) {  // 진행 중
      if (e.has_f && e.f.active()) busy = true;
      if (e.has_b && e.b.active()) busy = true;
      const int c = e.has_f ? e.f.counter() : 0;  // FUN_0040bbb0
      switch (id) {
        // ---- FT2 FUN_00434880 (진행 중) ----
        case 0x1009:
          if (i != 0) break;
          if (g.stage == 0) {  // F.SET이 다 나타나면 F.COMEHERE 한 번
            if (e.f_fade.mode == 0) {
              anim(e.f, "F.COMEHERE", kAnimPlay);
              ++g.stage;
            }
            busy = true;
          } else if (g.stage == 1 && !e.f.active()) {  // 불꽃 지연 30~1029ms, F.SET은 사라짐, 맞은 자세
            for (int k = 1; k < n; ++k) g.fx[static_cast<size_t>(k)].delay = static_cast<uint32_t>(rng.next(1000) + 0x1e);
            e.f_fade.start(8, 100, true, now);
            g.t0 = now;
            damage_all();
            busy = true;
            ++g.stage;
          }
          break;
        case 0x1013:
          if (g.stage == 0) {
            if (i == 0 && !e.f.active()) {  // F.COMEHERE가 끝나면 눈송이가 30ms 뒤 나옴, 소리, 맞은 자세
              for (int k = 1; k < n; ++k) g.fx[static_cast<size_t>(k)].delay = 0x1e;
              g.t0 = now;
              battle_magic_sound(now);
              damage_all();
              ++g.stage;
            }
          } else if (g.stage == 1 && i != 0) {  // 눈송이: 크기([5])만큼 왼쪽 아래로 흘러감 (화면을 돌아 나옴)
            const float dt = static_cast<float>(now - g.t1);
            const float sz = static_cast<float>(e.extra) * 0.33333334f;
            e.x -= ftol(static_cast<double>(sz * dt * 0.5f)) + rng.next(8);
            e.y += ftol(static_cast<double>(sz * dt));
            while (e.x < 0) e.x += 0x280;
            while (e.y > 0x1e0) e.y -= 0x1e0;
            e.pinned = true;
            e.px = static_cast<int16_t>(e.x);
            e.py = static_cast<int16_t>(e.y);
            busy = true;
          }
          break;
        case 0x1014:  // 번개빛: 프레임 5에서 대상 맞은 자세, 노랗게 번쩍임 (R·G = (x+510)/3, B 80%), 소리
          if (c == 5 && g.last_counter != 5) {
            g.last_counter = c;
            battle_damage_pose(target_at(e.x, e.y));
            if (i < n - 1 && fader_.fading()) break;
            Palette t = fader_.target;
            for (int k = 0x20; k < 0xD0; ++k) {
              Rgb& cc = t[static_cast<size_t>(k)];
              cc.r = static_cast<uint8_t>((cc.r + 0x1fe) / 3);
              cc.g = static_cast<uint8_t>((cc.g + 0x1fe) / 3);
              cc.b = static_cast<uint8_t>(cc.b * 0x50 / 100);
            }
            fader_.fade(&t, 0x20, 0xb0, 0, now);
            flash(0x20, 0xb0, 0x3c, 2, now);
            battle_magic_sound(now);
          } else {
            g.last_counter = c;
          }
          break;
        case 0x101a:
          if (g.stage == 0) {
            if (i == 0 && !e.f.active()) {  // F.COMEHERE가 끝나면 번개 지연 30~2029ms, F.COMEHERE는 사라짐
              for (int k = 1; k < n; ++k) g.fx[static_cast<size_t>(k)].delay = static_cast<uint32_t>(rng.next(2000) + 0x1e);
              g.t0 = now;
              damage_all();
              e.f_fade.start(8, 100, true, now);
              ++g.stage;
            }
          } else if (g.stage == 1 && i != 0 && c == 1 && !fader_.fading()) {  // 번개마다 파랗게 번쩍임, 소리
            Palette t = fader_.target;
            for (int k = 0x20; k < 0xD0; ++k) t[static_cast<size_t>(k)].b = 0xff;
            fader_.fade(&t, 0x20, 0xb0, 0, now);
            flash(0x20, 0xb0, 0x3c, 2, now);
            battle_magic_sound(now);
          }
          break;
        case 0x1027:
          if (c == 10) battle_magic_sound(now);
          break;
        case 0x1029: case 0x1045:  // 소생: 프레임 1에서 소리, 프레임 12에서 대상 자세를 다시
          if (c == 1 && g.last_counter != 1) {
            battle_magic_sound(now);
            g.last_counter = 1;
          }
          if (g.stage == 0 && c == 0xc) {
            const int us = b.map->unit_at(e.x, e.y);
            if (us >= 0 && units_[static_cast<size_t>(us)]) rebuild_sprite(*units_[static_cast<size_t>(us)], false);
            g.stage = 1;
          }
          break;
        case 0x50:  // 프레임 2에서 대상 맞은 자세와 소리 (FT1 FUN_0041bed2·FT2 같음)
          if (c == 2 && g.last_counter != 2) {
            const int t = target_at(e.x, e.y);
            g.last_counter = c;
            if (t >= 0) {
              battle_damage_pose(t);
              battle_magic_sound(now);
            }
          } else {
            g.last_counter = c;
          }
          break;
        case 3: case 10: case 0x15: case 0x16: case 0x17: case 0x20: case 0x21: case 0x28: case 0x2c: case 0x41:
        case 0x43:
          if (c == 1 && g.last_counter != 1) battle_magic_sound(now);
          g.last_counter = c;
          break;
        case 5: case 0x33:
          if (fader_.fading()) busy = true;
          break;
        case 9:
          if (i < 1) {  // 피닉스: 1ms에 1px씩 왼쪽으로
            e.px = static_cast<int16_t>(0x3ac - static_cast<int16_t>(now - g.t0));
            int sx, sy;
            cell_screen(fx, fy, sx, sy);
            e.py = sy;
          }
          break;
        case 0x13: {
          g.t10 = elapsed10();
          if (i == 0 && c != g.last_counter) {
            if (c == 1 || c == 0xc || c == 0x18) battle_magic_sound(now, -1200);
            if (c == 6 || c == 0x11 || c == 0x2b) battle_magic_sound(now, 0);
            if (c == 0x23) {
              g.t0 = now;
              named("magic07");
            }
            g.last_counter = c;
          }
          if (i > 0 && g.last_counter > 0x22) {
            if (!e.f_shown) {
              e.f_shown = true;
              e.f.resume();
            }
            const int q = g.t10 / 4;
            e.y = (q + e.y) % 0x168;
            const int rr = fsin(e.x, std::min(q, 0x5a));
            e.pinned = true;
            e.px = static_cast<int16_t>(fcos(rr, e.y) + 0x140);
            e.py = static_cast<int16_t>(fsin(rr, e.y) + 0xf0);
          }
          break;
        }
        case 0x14: case 0x52: case 0x59:
          if (c == 3 && g.last_counter != 3) {
            g.last_counter = c;
            if (i < n - 1 && fader_.fading()) break;
            tint(i, e, true);
            battle_damage_pose(target_at(e.x, e.y));
            battle_magic_sound(now);
          } else {
            g.last_counter = c;
          }
          break;
        case 0x1e:
          if (c == 0xc && e.f_fade.level == 0 && e.f_fade.mode == 0) e.f_fade.start(8, 10, true, now);  // FUN_0040d6de
          break;
        case 0x29: case 0x45:
          if (c == 0x14 && g.last_counter != 0x14) {
            battle_magic_sound(now);
            g.last_counter = c;
          }
          if (g.stage == 0 && c == 0x1b) {
            const int us = b.map->unit_at(e.x, e.y);
            if (us >= 0 && units_[static_cast<size_t>(us)]) rebuild_sprite(*units_[static_cast<size_t>(us)], false);
            g.stage = 1;
          }
          break;
        case 0x2f: {
          if (i == 0) g.t10 = elapsed10();
          switch (g.stage) {
            case 0:
              if (i == 0) {  // ACTION1이 화면 위에서 내려옴
                e.pinned = true;
                e.px = 0x140;
                e.py = static_cast<int16_t>(g.t10);
                if (g.t10 > 0x140) g.stage = 1;
              } else if (!e.f.active()) {  // 별: 끝날 때마다 다른 자리에서 다시
                const int v = rng.next(300);
                const int d = v - 0x96;
                e.pinned = true;
                e.px = static_cast<int16_t>(v + 0xaa);
                e.py = static_cast<int16_t>(g.t10 - std::abs(d) / 3 - 0x8c);
                anim(e.f, "STAR", kAnimPlay);
              }
              break;
            case 1:
              if (i == 0) {
                anim(e.f, "ACTION2", kAnimPlay);
                g.stage = 2;
              }
              break;
            case 2:
              if (i == 0 && !e.f.active()) {
                g.stage = 3;
                busy = true;
              }
              break;
            case 3:
              if (i == 0) {  // 흰색 번쩍임 뒤 60%로, 별이 가운데에서 퍼짐
                e.f_shown = false;
                fader_.fade(&white_palette(), 0x20, 0xb0, 0, now);
                flash(0x20, 0xb0, 0x3c, 2, now);
                g.t0 = now - 0x28;
                g.t10 = elapsed10();
                battle_magic_sound(now);
                g.stage = 4;
              } else {  // ACTION2가 끝난 그 프레임의 별들 (항목 0이 먼저 단계를 3으로 바꿈)
                const int rr = rng.next(400) + 100;
                const int a = rng.next(0x168);
                e.x = fcos(rr, a);
                e.y = fsin(rr, a);
                anim(e.f, "STAR", kAnimPlay);
              }
              [[fallthrough]];
            case 4:
              if (i > 0) {
                const int q = std::min(g.t10 / 2, 0x5a);
                e.pinned = true;
                e.px = static_cast<int16_t>(fsin(e.x, q) + 0x140);
                e.py = static_cast<int16_t>(fsin(e.y, q) + 0xf0);
              }
              break;
            default:
              break;
          }
          break;
        }
        case 0xc:
          if (g.stage == 0) {  // 눈: 반지름·각도가 늘며 이펙트 칸 둘레를 돎, 높이에 따라 포즈 0~2
            const uint32_t dt = now - g.t1;
            e.x += static_cast<int>(dt >> 1);
            e.y += static_cast<int>(dt >> 2);
            while (e.x > 0x1c2) e.x -= 400;
            while (e.y > 0x168) e.y -= 0x168;
            int sx, sy;
            cell_screen(fx, fy, sx, sy);
            e.pinned = true;
            e.px = static_cast<int16_t>(sx + fcos(e.x, e.y));
            e.py = static_cast<int16_t>(sy - fsin(e.x, e.y) / 2);
            const int pose = std::min(e.py / 200, 2);
            if (pose >= 0 && g.fx_sheet && pose < static_cast<int>(g.fx_sheet->sheet.apd().poses.size()))
              e.f.show_pose(pose, 0);  // FUN_0040c7f1
            busy = true;
          }
          break;
        case 0x1d:
          switch (g.stage) {
            case 0:  // 맵이 어두워지면 shine 그림, TOUCH_DOWN 재생
              busy = true;
              if (!fader_.fading()) {
                load_bg("shine");
                e.f.set_play(1);
                e.f_shown = true;
                g.stage = 1;
              }
              break;
            case 1:
              if (c == g.last_counter || c != 10) {
                g.last_counter = c;
              } else {
                g.last_counter = c;
                battle_magic_sound(now);
                damage_all();
                g.t1 = g.t0 = now;
                g.stage = 2;
              }
              break;
            case 2:
              busy = true;
              if (!e.f.active()) g.stage = 3;
              [[fallthrough]];
            case 3:
              if (now - g.t0 < 0xfa1) {  // 4초 동안 10ms마다 색 0x20~0x5F를 한 칸씩 돌림
                busy = true;
                if (now - g.t1 > 9) {
                  g.t1 = now;
                  for (int k = 0x20 + 0x40; k > 0x20; --k) g.buf[static_cast<size_t>(k)] = g.buf[static_cast<size_t>(k - 1)];
                  g.buf[0x20] = g.buf[0x60];
                  apply_buf(0x40, 0);
                }
              } else {
                if (sound_) sound_->sound("magic13");
                white_all();
                g.stage = 4;
              }
              break;
            default:
              break;
          }
          break;
        case 0x3a:
          if (i >= ntargets) {  // 박쥐: 화면 밖으로 나가면 방향을 바꾸고 그 자리에서 다시
            const int sx = e.px + e.f.disp_x(), sy = e.py + e.f.disp_y();  // FUN_0040b725
            if (sx < 0 || sx > 0x27f || sy < 0 || sy > 0x1df) {
              static const int kBounceX[4] = {1, 0, 3, 2}, kBounceY[4] = {2, 3, 0, 1};  // DAT_00453c28, DAT_00453c38
              int nx = sx, ny = sy;
              if (sx < 0 || sx > 0x27f) {
                e.extra = kBounceX[e.extra & 3];
                if (nx > 0x27e) nx = 0x27f;
                if (nx < 1) nx = 0;
              }
              if (sy < 0 || sy > 0x1df) {
                e.extra = kBounceY[e.extra & 3];
                if (ny > 0x1de) ny = 0x1df;
                if (ny < 1) ny = 0;
              }
              e.x = nx;
              e.y = ny;
              e.px = static_cast<int16_t>(nx);
              e.py = static_cast<int16_t>(ny);
              const uint8_t fl = (e.extra == 1 || e.extra == 2) ? kAnimFlipX : 0;
              e.has_f = anim(e.f, (e.extra == 0 || e.extra == 1) ? "F.run1" : "B.run1", fl | kAnimPlay | kAnimLoop);
            }
          }
          break;
        case 0x25:  // 발처
          if (i != 0) break;
          switch (g.stage) {
            case 0:  // 한 동작마다 한 칸(64, −32)씩 다가옴, 다 오면 f.standa
              if (!e.f.active()) {
                --e.extra;
                if (e.extra == 0) {
                  anim(e.f, "f.standa", kAnimPlay);
                  ++g.stage;
                } else {
                  anim(e.f, "f.run", kAnimPlay);
                }
                e.px = static_cast<int16_t>(e.extra * 0x40 + e.x);
                e.py = static_cast<int16_t>(e.y - std::abs(e.extra) * 0x20);
                busy = true;
              }
              break;
            case 1:
              if (!e.f.active()) {
                anim(e.f, "f.standa", kAnimPlay);
                ++g.stage;
              }
              busy = true;
              break;
            case 2:  // 바위를 떨어뜨림 crash1 (이펙트 칸 위 0x60)
              if (!e.f.active()) {
                int sx, sy;
                cell_screen(fx, fy, sx, sy);
                e.b_kind = 5;
                e.has_b = anim(e.b, "crash1", kAnimPlay);
                e.b_shown = true;
                e.b_pinned = true;
                e.bpx = static_cast<int16_t>(sx);
                e.bpy = static_cast<int16_t>(sy - 0x60);
                e.px = static_cast<int16_t>(e.x);
                e.py = static_cast<int16_t>(e.y);
                anim(e.f, "f.standb", kAnimPlay | kAnimLoop);
                ++g.stage;
                busy = true;
              }
              break;
            case 3:  // 땅에 닿음 crash2, 첫 대상 맞은 자세, 독수리는 돌아감
              if (!e.b.active()) {
                anim(e.f, "b.run", kAnimFlipX | kAnimPlay);
                e.has_b = anim(e.b, "crash2", kAnimPlay);
                int sx, sy;
                cell_screen(fx, fy, sx, sy);
                e.bpx = static_cast<int16_t>(sx);
                e.bpy = static_cast<int16_t>(sy);
                if (!g.targets.empty()) battle_damage_pose(g.targets[0]);
                named("battle13");
                ++g.stage;
                busy = true;
              }
              break;
            case 4:
              if (!e.f.active()) {
                ++e.extra;
                anim(e.f, "b.run", kAnimFlipX | kAnimPlay);
                const int y = e.y - std::abs(e.extra) * 0x20;
                e.px = static_cast<int16_t>(e.x - e.extra * 0x40);
                e.py = static_cast<int16_t>(y);
                if (y < 0) ++g.stage;
                busy = true;
              }
              break;
            default:
              break;
          }
          break;
        case 0x26:  // 스탄피드: 한 동작마다 (∓128, +64)씩 6칸 너머까지 달림
          if (i == 0 && g.stage == 0 && !e.f.active()) {
            const int cdir = units_[static_cast<size_t>(g.slot)] ? units_[static_cast<size_t>(g.slot)]->u.dir : 0;
            const uint8_t fl = (cdir == 2 || cdir == 1) ? kAnimFlipX : 0;
            --e.extra;
            if (e.extra < -6) {
              ++g.stage;
            } else {
              anim(e.f, "f.run", fl | kAnimPlay);
              anim(e.b, "effecta", kAnimPlay);
            }
            e.px = e.bpx = static_cast<int16_t>((fl == 0 ? 0x80 : -0x80) * e.extra + e.x);
            e.py = e.bpy = static_cast<int16_t>(e.y - e.extra * 0x40);
            busy = true;
          }
          break;
        case 0x40: {
          g.t10 = elapsed10();
          const unsigned q = static_cast<unsigned>(g.t10) >> 2;
          e.y = static_cast<int>(q + static_cast<unsigned>(e.y)) % 0x168;
          const int rr = fsin(e.x, static_cast<int>(std::min(q, 0x5au)));
          const int rr2 = fsin(e.x, std::min(g.t10 / 4, 0x5a));
          e.pinned = true;
          e.px = static_cast<int16_t>(fcos(rr, e.y) + 0x140);
          e.py = static_cast<int16_t>(fsin(rr2, e.y) + 0xf0);
          e.f_shown = true;
          break;
        }
        default:
          break;
      }
      continue;
    }
    busy = true;
    if (now - g.t0 < e.delay) continue;
    // 효과 시작: 두 인스턴스를 보이고 재생
    if (e.has_f) {
      e.f_shown = true;
      e.f.resume();
    }
    if (e.has_b) {
      e.b_shown = true;
      e.b.resume();
    }
    e.delay = 0;
    bool damage = true;
    switch (id) {
      case 1: case 4:
        if (n - 1 <= i || !fader_.fading()) {
          tint(i, e, false);
          battle_magic_sound(now);
        }
        break;
      case 2: case 10: case 0xd: case 0x2d: case 0x44: {
        const int us = b.map->unit_at(e.x, e.y);
        if (us >= 0 && units_[static_cast<size_t>(us)]) rebuild_sprite(*units_[static_cast<size_t>(us)], false);
        if (!sound_playing()) battle_magic_sound(now);
        break;
      }
      case 3: case 0xb: case 0x1e: case 0x22: case 0x32: case 0x34: case 0x35: case 0x37: case 0x4e: case 0x4f:
      case 0x51: case 0x1035:
        if (!sound_playing()) battle_magic_sound(now);
        break;
      case 5: case 0x33:
        // FT1은 흰색에서, FT2(FUN_004180d0(목표, …, 0))는 목표 색에서 곧바로
        fader_.fade(ft2 ? nullptr : &white_palette(), 0x20, 0xb0, 0, now);
        flash(0x20, 0xb0, 0x3c, 4, now);
        battle_magic_sound(now);
        break;
      case 9: {  // 지금 도착 팔레트의 R을 (R+0xC0)/2로
        Palette p = fader_.dest();
        for (int k = 0x20; k < 0xD0; ++k)
          p[static_cast<size_t>(k)].r = static_cast<uint8_t>((p[static_cast<size_t>(k)].r + 0xc0) / 2);
        if (i == 0) {
          fader_.fade(&white_palette(), 0x20, 0xb0, 0, now);
          fader_.fade(&p, 0x20, 0xb0, 4, now);
          named("magic09");
        } else {
          if (i < 0x1e) battle_magic_sound(now);
          if (n - 1 == i) {
            fader_.fade(&p, 0x20, 0xb0, 0, now);
            fader_.fade(nullptr, 0x20, 0xb0, 0x10, now);
          }
        }
        break;
      }
      case 0x14: case 0x52: case 0x59:
      case 0x1014: case 0x101a: case 0x50:
        damage = false;  // 번개는 프레임 3에서 (FT2 번개빛 5, 0x50은 2), 번개폭풍은 시작 때
        break;
      case 0x1009:  // FT2 화염: F.SET은 멈춘 채 10ms마다 나타남, 불꽃은 소리
        if (i == 0) {
          e.f.set_play(0x81);
          e.f_fade.start(0, 10, false, now);
        } else {
          battle_magic_sound(now);
        }
        break;
      case 0x2f:
        if (i == 0) {
          e.f.set_play(3);
        } else {
          const int v = rng.next(300);
          const int d = v - 0x96;
          e.pinned = true;
          e.px = static_cast<int16_t>(v + 0xaa);
          e.py = static_cast<int16_t>(g.t10 - std::abs(d) / 3 - 0x8c);
        }
        break;
      case 0x3e: case 0x103e:
        if (i == 0) {
          const int cdir = units_[static_cast<size_t>(g.slot)] ? units_[static_cast<size_t>(g.slot)]->u.dir : 0;
          uint8_t fl;
          const std::string nm = dir_name(cdir, "effect1", fl);
          anim(e.f, nm.c_str(), fl | kAnimPlay | kAnimLoop);
        }
        if (e.has_f) e.f.set_play(3);
        if (e.has_b) e.b.set_play(3);
        break;
      case 0x3a:
        if (i == 0) {  // 검정 화면에 moon 그림, 팔레트를 그 색으로 (속도 8), 소리
          load_bg("moon");
          apply_buf(0x70, 8);
          battle_magic_sound(now);
        }
        if (e.has_f) e.f.set_play(3);
        break;
      case 0x40:
        if (i == 0) battle_magic_sound(now);
        e.f_shown = false;
        damage = false;
        break;
      case 0x47: case 0x48: case 0x49: case 0x4a: case 0x4b: case 0x4c:
        battle_magic_sound(now);
        break;
      case 0x53: case 0x54: case 0x55: case 0x56: case 0x57: case 0x58:
        if (g.t1 == 0) {
          int sx, sy;
          cell_pos(fx, fy, sx, sy);
          set_center(sx, sy);
          g.t1 = now;
        }
        battle_magic_sound(now);
        break;
      default:
        break;
    }
    if (damage && mg[Magic::kTarget] != 1) battle_damage_pose(target_at(e.x, e.y));
  }
  switch (id) {
    // ---- FT2 FUN_00434880 (프레임 끝) ----
    case 0x1013:  // 큰눈보라: 눈송이가 나온 지 4초면 목표 색으로, 얼어붙은 대상 자세를 다시, 눈송이를 숨김
      g.t1 = now;
      if (g.stage == 1) {
        busy = true;
        if (now - g.t0 > 3999) {
          fader_.fade(nullptr, 0x20, 0xd0, 0, now);
          for (int s2 : g.targets) {
            if (s2 < 0 || !units_[static_cast<size_t>(s2)]) continue;
            Unit& u = *units_[static_cast<size_t>(s2)];
            if (u.u.status == 5) {
              rebuild_sprite(u, false);
              u.player.resume();
            }
          }
          flash(0x20, 0xd0, 100, 4, now);
          for (auto& e : g.fx) {
            e.f_shown = false;
            e.f.set_play(0x80);
          }
          g.stage = 2;
        }
      } else if (g.stage == 2 && fader_.fading()) {
        busy = true;
      }
      break;
    case 0x1035:  // 저주: MARE가 끝나면 대상의 F.EFFECT를 보이고 맞은 자세·소리, 다 끝나면 숨김
      busy = true;
      if (g.stage == 0) {
        Battle::MagicFx& e0 = g.fx.empty() ? g.fx.emplace_back() : g.fx[0];
        if (!e0.f.active()) {
          g.stage = -2;
        } else if (g.last_counter != 4 && e0.f.counter() == 4) {  // 프레임 4에서 한 번 loud
          named("loud");
          g.last_counter = 4;
        }
      } else if (g.stage == -2) {
        set_all_sprites_visible(true);
        damage_all();
        for (size_t k = 1; k < g.fx.size(); ++k) {
          g.fx[k].f_shown = true;
          g.fx[k].f.resume();
          g.fx[k].delay = 1;
        }
        g.t0 = now;
        battle_magic_sound(now);
        g.stage = -3;
      } else if (g.stage == -3) {
        busy = false;
        for (size_t k = 1; k < g.fx.size(); ++k) busy = busy || g.fx[k].f.active() || g.fx[k].delay != 0;
        if (!busy)
          for (size_t k = 1; k < g.fx.size(); ++k) g.fx[k].f_shown = false;
      }
      break;
    case 0x104d:  // 균열: CRACK이 끝나면 숨기고 투사체 (오르막에서 멈춤)
      if (g.stage == 0 && !g.fx.empty() && !g.fx[0].f.active()) {
        g.stage = 1;
        g.fx[0].f_shown = false;
        start_walker();
        busy = true;
      }
      break;
    case 0x104e: {  // 미사일: 시전 b 프레임 4·7·11(+16)에서 두 발씩, 다 나가면 대상마다 300ms 간격으로 떨어짐
      Unit* cu = units_[static_cast<size_t>(g.slot)].get();
      if (g.stage == 0) {
        busy = true;
        if (!cu || !cu->player.active()) ++g.stage;
        const int c = cu ? cu->player.counter() : -1;
        const int pair = (c == 4 || c == 0x14) ? 0 : (c == 7 || c == 0x17) ? 2 : (c == 0xb || c == 0x1b) ? 4 : -1;
        if (pair >= 0 && c != g.last_counter && static_cast<size_t>(pair + 1) < g.fx.size()) {
          for (int k = pair; k < pair + 2; ++k) {
            g.fx[static_cast<size_t>(k)].f_shown = true;
            g.fx[static_cast<size_t>(k)].f.resume();
          }
          named("missile");
        }
        g.last_counter = c;
      } else if (g.stage == 1) {
        bool up = false;
        for (size_t k = 0; k < 6 && k < g.fx.size(); ++k) up = up || g.fx[k].f.active();
        if (!up) {
          for (size_t k = 6; k < g.fx.size(); ++k) g.fx[k].delay = static_cast<uint32_t>((k - 5) * 300);
          g.t0 = now;
          ++g.stage;
        }
        busy = true;
      } else if (g.stage == 2) {  // 떨어진 미사일의 첫 프레임: 그 대상 맞은 자세, 소리 (원본은 그 프레임 동안 매번)
        for (size_t k = 6; k < g.fx.size(); ++k) {
          Battle::MagicFx& e = g.fx[k];
          if (e.delay != 0 || !e.f_shown || e.extra != 0 || e.f.counter() != 0) continue;
          e.extra = 1;
          const size_t ti = k - 6;
          if (ti < g.targets.size()) battle_damage_pose(g.targets[ti]);
          battle_magic_sound(now);
        }
      }
      break;
    }
    case 0x1052:  // 천사 소환: 옮겨 놓은 유닛이 다 나타날 때까지
      for (int s2 : g.summoned)
        if (Unit* un = units_[static_cast<size_t>(s2)].get(); un && un->main_fade.mode != 0) busy = true;
      break;
    case 0x1053:  // 별낙하: 맵 색이 어두워지면 5초 동안 별이 화면 가운데로 다가옴, 끝에 소리·맞은 자세
      busy = true;
      if (g.stage == 0) {
        if (!fader_.fading()) {
          g.t0 = now;
          g.t1 = 0;
          g.stage = 1;
        }
      } else if (g.stage == 1) {
        if (now >= g.t0 + 5000) {
          for (auto& e : g.fx) e.f_shown = false;
          battle_magic_sound(now);
          fader_.fade(nullptr, 0x20, 0xb0, 0, now);
          damage_all();
          g.stage = 2;
        } else if (now > g.t1 + 0x14) {
          g.t1 = now;
          for (auto& e : g.fx) {
            e.extra -= 0x14;
            if (e.extra < 100) {
              e.x = rng.next(0x780) - 0x3c0;
              e.y = rng.next(0x5a0) - 0x2d0;
              e.extra += 300;
            }
            const int k = std::min((e.extra - 100) / 0x32, 4);
            char nm[16];
            std::snprintf(nm, sizeof nm, "STAR%d", 4 - k);
            const int d = e.extra + 0x32;
            const int sx = e.x * 100 / d + 0x140, sy = e.y * 100 / d + 0xf0;
            if (sx < 0 || sy < 0 || sx > 0x280 || sy > 0x1e0) e.extra = 0;
            e.f_shown = true;
            e.has_f = anim(e.f, nm, kAnimPlay);
            e.pinned = true;
            e.px = static_cast<int16_t>(sx);
            e.py = static_cast<int16_t>(sy);
          }
        }
      } else if (g.stage == 2 && !sound_playing()) {
        busy = false;
        ++g.stage;
      }
      break;
    case 0xc:
      g.t1 = now;
      if (g.stage == 0) {
        busy = true;
        if (now - g.t0 > 3999) {  // 4초: 흰색 → 목표, 얼어붙은 대상은 자세를 다시, 눈을 숨김
          white_all();
          for (int s : g.targets) {
            if (s < 0 || !units_[static_cast<size_t>(s)]) continue;
            Unit& u = *units_[static_cast<size_t>(s)];
            if (u.u.status == 5) {
              rebuild_sprite(u, false);
              u.player.resume();
            }
          }
          flash(0x20, 0xd0, 100, 4, now);
          for (auto& e : g.fx) {
            e.f_shown = false;
            e.f.set_play(0x80);
          }
          g.stage = 1;
        }
      } else if (g.stage == 1 && fader_.fading()) {
        busy = true;
      }
      break;
    case 0x23: {
      busy = true;  // 효과 재생과 상관없이 단계로 끝을 정함
      if (g.stage == -2) {
        if (static_cast<int32_t>(g.t0 - now) < 0) {  // 끝: 바위를 숨기고 흰색
          for (auto& e : g.fx) e.f_shown = false;
          busy = false;
          g.shake_x = g.shake_y = 0;
          white_all();
        } else {
          const uint32_t left = g.t0 - now;
          for (auto& e : g.fx) {  // 바위: 위로 올라감, 화면 아래로 넘어간 것은 새 x
            const int y = static_cast<int>((left / static_cast<uint32_t>(std::max(e.extra, 1)) + static_cast<uint32_t>(e.y)) % 600);
            e.pinned = true;
            e.px = static_cast<int16_t>(e.x);
            e.py = static_cast<int16_t>(y);
            e.f_shown = true;
            if (y > 0x1e0) e.x = rng.next(0x280);
          }
          // 흔들기 (스프라이트가 바뀐 프레임마다): 폭 min(남은/100, 6)
          const int u = static_cast<int>(std::min<uint32_t>(left / 100, 6));
          const int oy = rng.next(u + 1) - 3;
          const int ox = rng.next(u + 1) - 3;
          g.shake_x = ox;
          g.shake_y = oy;
        }
      } else if (g.stage == -1) {  // 맵 색을 되돌리고 바위 재생, 맞은 자세, 4초
        flash(0x20, 0x70, 100, 8, now);
        for (auto& e : g.fx)
          if (e.has_f) e.f.set_play(3);
        damage_all();
        g.bg = false;
        g.t0 = now + 4000;
        battle_magic_sound(now);
        g.stage = -2;
      } else if (g.stage == 0) {
        if (!fader_.fading()) {  // 검정 화면에 타원 90겹 (색 0x20 + k, 반지름 600 sin k°)
          for (auto& c : g.buf) c = Rgb{0, 0, 0};
          g.t0 = now;
          g.stage = 2;
          g.bg_img = Surface8(0x280, 0x1e0, 0);
          g.bg = true;
          for (int k = 0x5a; k > 0; --k) {  // FUN_0041fd97: 가로 반지름 r, 세로 r/2
            const int r = fsin(600, k);
            const uint8_t col = static_cast<uint8_t>(k + 0x20);
            const auto span = [&](int y, int half) {
              if (y < 0 || y >= 0x1e0) return;
              const int len = std::min(half * 2, 0x280);
              const int x0 = std::max(0x140 - half, 0);
              uint8_t* row = g.bg_img.row(y);
              for (int x = x0; x < x0 + len && x < 0x280; ++x) row[x] = col;
            };
            int a = 0, bb = r, err = r;
            while (a <= bb) {
              span(0xf0 - a / 2, bb);
              span(0xf0 - bb / 2, a);
              span(0xf0 + a / 2, bb);
              span(0xf0 + bb / 2, a);
              err -= a * 2 - 1;
              ++a;
              if (err < 0) {
                err += bb * 2;
                --bb;
              }
            }
          }
        }
      } else {
        if (static_cast<int>((now - g.t0) / 0x14) < g.stage) break;  // 20ms마다 한 걸음
        const int top = std::min(g.stage, 0x5a);
        for (int k = 0; k <= top; ++k) {  // 지나간 고리는 어두워짐 (R −2, G −1)
          Rgb& c = g.buf[static_cast<size_t>(0x20 + k)];
          if (c.r != 0) c.r = static_cast<uint8_t>(c.r - 2);
          if (c.g != 0) c.g = static_cast<uint8_t>(c.g - 1);
        }
        if (g.stage < 0x5b) {
          g.buf[static_cast<size_t>(0x20 + g.stage)] = Rgb{0xfe, 0x7f, 0};
          ++g.stage;
        } else if (g.buf[0x20 + 0x5a].r == 0) {
          g.stage = -1;
        }
        apply_buf(0x70, 0);
      }
      break;
    }
    case 0x1c:  // 사일렌스: BGM이 0이 된 뒤 2초 동안 다시 키우고, 다 커지면 끝
      busy = true;
      if (g.stage == 0) {
        if (!sound_ || !sound_->bgm_fading()) {
          ++g.stage;
          if (sound_) sound_->bgm_fade(2000, 1, now);
        }
      } else if (g.stage == 1 && (!sound_ || !sound_->bgm_fading())) {
        busy = false;
      }
      break;
    case 0x1f:  // 오더: 1.5초 뒤 모든 유닛 자세를 다시 (방향이 바뀐 것을 보임)
      busy = true;
      if (g.stage == 0) {
        if (now - g.t0 > 0x5dc) g.stage = 1;
      } else if (g.stage == 1) {
        for (auto& up : units_)
          if (up) rebuild_sprite(*up, false);
        busy = false;
      }
      break;
    case 0x3d: {  // 데스폴토: 100ms마다 두 장이 선을 따라 벌어짐, 1초 뒤 검게, 4초 뒤 끝
      const int t = static_cast<int>((now - g.t0) / 100);
      busy = true;
      g.t10 = t;
      if (t > 10 && !fader_.fading() && g.t1 == 0) {
        static const Palette kBlack{};
        fader_.fade(&kBlack, 0x20, 0xb0, 0x10, now);
        g.t1 = now;
      }
      if (t > 0x28) {
        g.split = false;
        for (auto& up : units_)  // FUN_004400d8(1)
          if (up) up->main_visible = up->shadow_visible = up->icon_visible = true;
        damage_all();
        busy = false;
      }
      break;
    }
    case 0x3e: {  // 패왕후: 50ms마다 색 0xD0~0xD7을 돌림, 3초 뒤 끝
      const int step = static_cast<int>((now - g.t0) / 0x32);
      const int cdir = units_[static_cast<size_t>(g.slot)] ? units_[static_cast<size_t>(g.slot)]->u.dir : 0;
      Palette p = fader_.dest();
      for (int k = 0; k < 8; ++k) {
        const int src = (cdir == 3 || cdir == 2) ? ((step + 8 - k) & 7) : ((k + step) & 7);
        p[static_cast<size_t>(0xd0 + k)] = g.buf2[static_cast<size_t>(0xd0 + src)];
      }
      fader_.fade(&p, 0xd0, 8, 0, now);
      if (now - g.t0 > 3000) busy = false;
      break;
    }
    case 0x3a:
      if (now - g.t0 > 5000) {  // 5초: 소리, 흰색, 배경 지움
        if (sound_) sound_->sound("magic13");
        white_all();
        g.bg = false;
        busy = false;
      }
      break;
    default:
      break;
  }
  if (busy || sound_playing()) return;
  // 끝: 인스턴스를 지우고 시전자를 본 자세로 (FUN_0043e288), 팔레트를 목표로
  if (id == 0x4d || id == 0x26) named("");  // 반복 소리를 멈춤 (원본은 0x4D만, 0x26 horse는 다음 소리까지 남음)
  g.fx.clear();
  g.fx_sheet.reset();
  g.hit_sheet.reset();
  g.walker.reset();
  g.walker_on = false;
  g.split = false;
  g.bg = false;
  g.shake_x = g.shake_y = 0;
  if (g.caster_sheet) {
    if (Unit* u = units_[static_cast<size_t>(g.slot)].get()) {
      set_record(*u, state_.units[static_cast<size_t>(g.slot)]);
      rebuild_sprite(*u, false);
    }
    clear_pos_overrides();
    g.caster_sheet.reset();
  }
  flash(0x20, 0xd0, 100, 4, now);
  g.active = false;
  battle_show_results(g.enemy ? 1 : 0, g.slot);
}

void EventScene::battle_magic_sprites(std::vector<SpriteDraw>& sprites, bool overlay) {
  Battle::MagicAnim& g = battle_->magic;
  if (!g.active || g.overlay != overlay) return;
  if (g.walker && g.walker_on && g.walker->sheet && g.walker->sheet->ok) {  // 투사체 (종류 3)와 그림자 (종류 2)
    Unit* w = g.walker.get();
    int depth = w->u.x + w->u.y;
    if (w->walking && w->step < w->path.size() && (w->path[w->step] == 0 || w->path[w->step] == 1)) ++depth;
    if (w->has_sprite && w->player_sheet == w->sheet) {
      SpriteDraw d;
      d.depth = depth;
      d.mode = 3;
      d.draw = [this, w](Surface8& dst) {
        int sx, sy;
        cell_screen(w->u.x, w->u.y, sx, sy);
        return w->sheet->sheet.draw_pose(dst, w->player.pose(), w->player.draw_flip(), sx + w->player.disp_x(),
                                         sy + w->player.disp_y());
      };
      sprites.push_back(std::move(d));
    }
    if (w->has_shadow) {
      SpriteDraw d;
      d.depth = depth;
      d.mode = 2;
      d.draw = [this, w](Surface8& dst) {
        int x, y;
        shadow_pos(*w, x, y);
        return system_sheet_.sheet.draw_pose(dst, w->shadow.pose(), w->shadow.draw_flip(), x - scroll_x_, y - scroll_y_);
      };
      sprites.push_back(std::move(d));
    }
  }
  for (auto& e : g.fx) {
    Sheet* sh = e.sheet ? e.sheet : g.fx_sheet.get();
    if (!sh) continue;
    for (int k = 0; k < 2; ++k) {
      if (!(k == 0 ? e.has_f && e.f_shown : e.has_b && e.b_shown)) continue;
      AnimPlayer* pl = k == 0 ? &e.f : &e.b;
      const int level = k == 0 ? e.f_fade.level : 0;
      SpriteDraw d;
      d.depth = e.cx + e.cy;
      d.mode = k == 0 ? e.f_kind : e.b_kind;
      const bool pinned = k == 0 ? e.pinned : e.b_pinned;
      const int px = k == 0 ? e.px : e.bpx, py = k == 0 ? e.py : e.bpy;
      const int x = e.cx, y = e.cy;
      d.draw = [this, sh, pl, x, y, pinned, px, py, level](Surface8& dst) {
        int sx, sy;
        if (pinned) {  // FUN_0040cc83: 화면 좌표
          sx = px;
          sy = py;
        } else {
          cell_screen(x, y, sx, sy);
        }
        return sh->sheet.draw_pose(dst, pl->pose(), pl->draw_flip(), sx + pl->disp_x(), sy + pl->disp_y(), level);
      };
      sprites.push_back(std::move(d));
    }
  }
}

bool EventScene::battle_magic_background(Surface8& screen) {
  const Battle::MagicAnim& g = battle_->magic;
  if (g.active && g.split) {  // 0x3D: 검정 위에 A·B를 반대쪽으로 (색 0은 투명)
    const int t = g.t10;
    const bool d03 = g.stage == 3 || g.stage == 0;
    screen.fill(0);
    screen.blit(g.split_a, Rect{0, 0, 0x280, 0x1e0}, -2 * t, d03 ? t : -t, 0);
    screen.blit(g.split_b, Rect{0, 0, 0x280, 0x1e0}, 2 * t, d03 ? -t : t, 0);
    return true;
  }
  if (!g.active || !g.bg || g.bg_img.width() == 0) return false;
  screen.blit(g.bg_img, Rect{0, 0, g.bg_img.width(), g.bg_img.height()}, 0, 0);
  return true;
}

void EventScene::battle_magic_shake(int& sx, int& sy) const {
  sx = sy = 0;
  if (!battle_ || !battle_->magic.active) return;
  sx = battle_->magic.shake_x;
  sy = battle_->magic.shake_y;
}

void EventScene::battle_magic_overlay(Surface8& screen) {
  // 화면을 고정한 마법: 효과를 맵 조각에 가리지 않고 종류(3 → 5)·깊이 순으로
  std::vector<SpriteDraw> sprites;
  battle_magic_sprites(sprites, true);
  std::stable_sort(sprites.begin(), sprites.end(), [](const SpriteDraw& a, const SpriteDraw& c) {
    return a.mode != c.mode ? a.mode < c.mode : a.depth < c.depth;
  });
  for (auto& d : sprites) d.draw(screen);
}

}  // namespace ft
