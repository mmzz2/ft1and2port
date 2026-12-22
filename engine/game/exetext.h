// 원본 Ft.exe 안의 글을 엔진에 넣지 않고 실행할 때 읽는다 (공개 배포판, docs/PUBLIC_DIST_PLAN.md 4절).
//
// 소스의 원본 글 자리에는 XS(FT1 주소, FT2 주소, 길이[, FT2 길이])를 둔다 (tools/gen_exe_text.py가 바꿈).
// 주소는 원본 exe의 가상 주소: FT1 ft1/Ft.exe = 묶음 FTO_O.EXE, FT2 ft2/backup/Ft.exe = 묶음 FTO_O.EXE (배치가 같음).
// 한쪽 게임 exe에 없는 글은 그 주소가 0 (그 게임에서는 쓰이지 않는 자리).
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace ft {

class GameFS;
class PeImage;

struct ExeStr {
  uint32_t ft1 = 0;  // FT1 exe의 가상 주소 (0 = 없음)
  uint32_t ft2 = 0;  // FT2 exe의 가상 주소 (0 = 없음)
  uint32_t len = 0;   // FT1 글의 바이트 수 (끝의 NUL 제외)
  uint32_t len2 = 0;  // FT2 글의 바이트 수 (FT1과 다른 글일 때)
  const char* lit = nullptr;  // exe에서 읽지 않는 글 (ASCII·엔진 글, 표에 섞인 것). nullptr 그대로도 됨

  constexpr ExeStr(uint32_t a, uint32_t b, uint32_t n) : ft1(a), ft2(b), len(n), len2(n) {}
  // 게임마다 다른 글 (FT2 exe에 같은 자리의 다른 문구가 있을 때)
  constexpr ExeStr(uint32_t a, uint32_t b, uint32_t n, uint32_t n2) : ft1(a), ft2(b), len(n), len2(n2) {}
  constexpr ExeStr(const char* s) : lit(s) {}  // NOLINT: 표 안의 보통 글
  constexpr ExeStr(std::nullptr_t) {}          // NOLINT
  // 지금 게임 exe의 글 (CP949, NUL로 끝남). 보통 글이면 그대로 (nullptr 포함). 읽지 못하면 ""
  const char* c() const;
  operator const char*() const { return c(); }
  std::string str() const {
    const char* p = c();
    return p ? p : "";
  }
};

#define XS(...) (::ft::ExeStr(__VA_ARGS__))

namespace exetext {
// 게임 폴더의 Ft.exe를 읽는다 (ft2: FT2 주소를 씀). 이미 같은 폴더·게임이면 그대로. 실패하면 false
bool load(const GameFS& fs, bool ft2);
bool loaded();
bool is_ft2();
const PeImage* exe();
// 지금 게임 주소가 0이거나 exe를 읽지 못해 ""를 돌려준 횟수 (검증용)
int misses();

// 메뉴 리소스 (RT_MENU 103). top = 맨 위 팝업 번호 (FT1/FT2: 0 [맵], 1 [도구], 2 [팔다], 3 [디버그],
// 4 [마법1], 5 [마법2], FT2 6 [시스템] (마을)). 글은 CP949. 없으면 "" (misses가 늘어남)
// top 안(하위 팝업 포함)의 명령 번호 cmd 항목의 글
std::string menu_item(int top, int cmd);
// top 안에서 명령 cmd를 품은 하위 팝업의 글 (예: [시스템(&S)])
std::string menu_popup(int top, int cmd);
}  // namespace exetext

}  // namespace ft
