// 전투·성장 규칙 (원본 FT1 Ft.exe 기준, FT2도 같은 코드). 분석: docs/re/BATTLE.md
// 참조 구현 tools/ftlib/rules.py를 옮긴 것이며, tools/compare_rules.py가 원본 기계어(unicorn)와 직접 비교한다.
//
// 유닛은 124바이트 레코드를 i16 62개로 본다 (세이브·메모리 구조 그대로).
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <utility>

#include "game/tables.h"
#include "game/text.h"

namespace ft {

using UnitRec = std::array<int16_t, 62>;

namespace uf {  // 유닛 필드 (i16 인덱스)
enum : int {
  kId = 0, kRace = 1, kLevel = 2, kDir = 3, kX = 4, kY = 6, kStatus = 8, kAi = 9,
  kWeapon = 10, kArmor = 11, kEquip1 = 12, kEquip2 = 13,
  kMaxHp = 18, kHp = 19, kMaxMp = 20, kMp = 21, kExp = 22,
  kAtk = 23, kDef = 24, kInt = 25, kRes = 26, kAgi = 27, kMagic0 = 28,
  kBuffAtk = 38, kBuffDef = 39, kBuffInt = 40, kBuffRes = 41, kBuffAgi = 42, kBuffElem0 = 43,
};
}

// FUN_004074ed: Wichmann–Hill 정수 변형. 프로세스 시작 값에서 다시 시드하지 않는다
class Rng {
 public:
  Rng() = default;
  Rng(int32_t a, int32_t b, int32_t c) : s1_(a), s2_(b), s3_(c) {}
  int32_t next(int32_t n = 0);  // n <= 0이면 합 그대로
  std::array<int32_t, 3> state() const { return {s1_, s2_, s3_}; }

 private:
  int32_t s1_ = 167, s2_ = 19960, s3_ = 5150;
};

int c_div(int a, int b);  // C 나눗셈 (0 방향 절사)
int unit_x(const UnitRec& u);
int unit_y(const UnitRec& u);

// FUN_0043f433의 능력치 부분 (rng = nullptr이면 난수 없이). 능력치당 난수 2회
void level_up(UnitRec& u, const Race& race, Rng* rng);

// FUN_0043f433 끝부분: 아군(AI 0)이면 마법 표에서 배울 수 있는 마법을 마법 1부터 다시 채운다.
// 조건: 사용자 비트 (1 << (ID − 1)), 습득 레벨 1 이상이고 레벨 이하. FT1은 종족 0xC를 건너뛴다
void learn_magic(UnitRec& u, const GameTables& t, Game game);

// FUN_0043f017: (x1,y1)에서 (x2,y2)를 보는 방향. 0=s(+y), 1=e(+x), 2=w(−x), 3=n(−y)
int direction(int x1, int y1, int x2, int y2);

// 속성 보정 (축, %). 양수 = 증가, 음수 = 감소
using ElemMod = std::optional<std::pair<int, int>>;

int agi_total(const UnitRec& u, const GameTables& t);
bool chance_roll(const UnitRec& a, const UnitRec& b, int base, Rng& rng, const GameTables& t);  // FUN_00426bdc
ElemMod element_modifier(const UnitRec& att, const UnitRec& dfn, const GameTables& t, const int src_elem[3]);
int exp_for_damage(const UnitRec& actor, const UnitRec& target, const GameTables& t, int damage);  // FUN_004223ca

constexpr int kMiss = 90006;

struct AttackResult {
  bool hit = false;
  int damage = 0;  // 회피 시 kMiss
  bool critical = false;
  int status = 0;
  int multiplier = 0;
  ElemMod element;
};

// FUN_00423a03(param_3 = 0): 물리 공격. dfn을 직접 고친다
AttackResult physical_attack(const UnitRec& att, UnitRec& dfn, int att_x, int att_y, const GameTables& t, Rng& rng,
                             int height_att, int height_def, bool charging = false, bool preset_flash = false);
// preset_flash: 항목 +0x10에 미리 1이 들어 있으면 (돌격 이동) 크리티컬이 아니어도 배율 +80

// FUN_00423a03(param_3 = 마법 번호)의 공통 피해 계산 (특수 마법 46개 제외). 난수 없음
int magic_attack(const UnitRec& att, UnitRec& dfn, int magic_id, const GameTables& t);

// FUN_00426e45: 상태이상 마법 성공 판정. (지력 + 민첩) × base / (마항 + 민첩), 난수 1회
bool status_roll(const UnitRec& a, const UnitRec& b, int base, Rng& rng, const GameTables& t);

// 대상 목록 한 항목 (DAT_00461940, 0x1C바이트)의 계산용 칸
struct CalcEntry {
  int ax = 0, ay = 0;  // +4, +8: 행동한 유닛 칸 (물리 공격의 방향·높이 기준)
  int hit = 0;         // +0xC: 피해 계산까지 갔으면 1 (회피하면 0)
  int flash = 0;       // +0x10: 크리티컬이면 1. 행동 실행이 미리 돌격 여부를 넣어 둔다
  int result = 0;      // +0x14: 피해(양수)·회복(음수)·결과 코드 (90000 효과, 90001~ 능력 상승, 90006 빗나감/효과 없음, 90007 치료)
  int status = 0;      // +0x18: 무기 상태이상 후보 (걸지는 않음)
};

// FUN_00423a03(행동자, 항목, param): 대상 하나에 행동을 적용한다. param 0 = 무기, 마법 번호, 1000 + 아이템.
//   target_slot: 대상 칸 번호 (아이템은 0~9번에만 효과), first_result: 0번 항목의 결과 (흡수 0x37·0x51이 자기 회복에 씀).
//   대상이 행동자 자신이면 att와 dfn에 같은 레코드를 넘긴다. h_att, h_def는 항목 칸과 대상 칸의 높이
void battle_calc(UnitRec& att, UnitRec& dfn, CalcEntry& e, int param, const GameTables& t, Rng& rng, int h_att,
                 int h_def, int target_slot, int first_result);

// FT1 FUN_00423a03 switch에서 따로 처리하는 마법 번호
bool is_special_magic_ft1(int id);

}  // namespace ft
