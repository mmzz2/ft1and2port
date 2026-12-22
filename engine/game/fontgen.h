// 원본 글꼴로 엔진용 비트맵 글꼴(.ftf) 만들기.
//
// 원본 글꼴(굴림체·바탕체·바탕·굴림)은 배포하지 않는다. 이용자의 Windows 글꼴로 가져온 게임 폴더의 fonts/에
// 만들어 두면, 엔진은 그것을 앱에 든 글꼴(Noto)보다 먼저 쓴다 (docs/PUBLIC_DIST_PLAN.md P6, P6b).
//   - PC 도구(ftimport): Windows GDI (tools/make_fonts.py와 바이트까지 같음)
//   - 앱 가져오기: 이용자가 고른 폴더에 넣은 gulim.ttc·batang.ttc를 FreeType으로 (fontgen_ft.cpp, GDI 흉내)
//
//   fonts/<이름>_<크기>.ftf   (fonts/ft1·ft2와 같은 이름·크기)
//   fonts/fonts.txt           "ftfonts 1" 다음 줄마다 "<파일> <크기>" (엔진이 다 있는지 본다)
#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include "core/bytes.h"
#include "game/text.h"

namespace ft::fontgen {

struct Job {
  std::string name;   // 파일 이름 앞부분 (gulimche_b)
  std::wstring face;  // GDI 글꼴 이름 (굴림체)
  int weight = 700;
  bool italic = false;
  int size = 16;
};

// tools/make_fonts.py의 FONTS × SIZES, UI_FONTS, EXTRA_FONTS (같은 차례)
std::vector<Job> jobs(Game game);

// 글자 목록 (CP949 코드 오름차순): ASCII, KS X 1001 기호·자모·한글 행, 게임 폴더의 event*.dat에 나오는 글자
std::vector<uint16_t> charset(const std::filesystem::path& game_dir, Game game);

// .ftf 글자 하나 (rows: 행마다 (w + 7) / 8 바이트, MSB가 왼쪽)
struct FtfGlyph {
  uint16_t code = 0;
  int adv = 0, left = 0, top = 0, w = 0, h = 0;
  std::vector<uint8_t> rows;
};
Bytes encode_ftf(int size, int cy, int ascent, const std::vector<FtfGlyph>& glyphs);
// js마다 build_one으로 만든 .ftf와 fonts.txt를 out에 쓴다 (out.part에 만든 뒤 바꿈)
void write_fonts(const std::vector<Job>& js, const std::function<Bytes(const Job&)>& build_one,
                 const std::filesystem::path& out, const std::function<void(size_t, size_t)>& progress = {});

#ifdef _WIN32
// 이 PC에 GDI 글꼴이 있는지 (CreateFont가 다른 글꼴로 바꾸지 않는지)
bool face_available(const std::wstring& face);
// .ftf 하나 (tools/make_fonts.py build와 바이트까지 같음). 글꼴이 없으면 FormatError
Bytes build(const Job& job, const std::vector<uint16_t>& codes);
// game_dir의 글자로 out(보통 game_dir/fonts)에 모두 만든다 (out.part에 만든 뒤 바꿈). progress(done, total)
void make_fonts(const std::filesystem::path& game_dir, Game game, const std::filesystem::path& out,
                const std::function<void(size_t, size_t)>& progress = {});
#endif

}  // namespace ft::fontgen
