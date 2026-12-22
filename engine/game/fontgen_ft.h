// 이용자가 넣은 Windows 글꼴 파일(gulim.ttc·batang.ttc)로 엔진용 비트맵 글꼴 만들기 (FreeType).
//
// 앱(안드로이드 공개판)은 GDI가 없어서, 가져오기 때 고른 폴더에 글꼴 파일이 있으면 FreeType으로 GDI 결과를 흉내 낸다
// (docs/PUBLIC_DIST_PLAN.md P6b). 맞춘 규칙 (fonts/의 GDI 결과와 비교해 정함):
//   - 크기: CreateFont 높이 = 글자 칸 높이 → ppem = 높이 × unitsPerEm / (winAscent + winDescent), 최소 2
//   - 글꼴 안 비트맵(굴림·바탕 11~25px)이 있으면 그것 (기울임은 외곽선), 없으면 모노 힌팅 외곽선
//   - 굵게: 오른쪽으로 1픽셀 덧칠 (ppem 50 넘으면 2픽셀), 너비 +1 (고정폭이 아니고 ppem 50 넘으면 +0)
//   - 기울임: 힌팅한 외곽선을 1/3 기울이고 1/8픽셀 오른쪽으로
//   - 고정폭(굴림체·바탕체): 너비 = 'A' 너비 × (한 바이트 1, 두 바이트 2)
// 비트맵이 든 크기는 GDI와 같고, 큰 크기·기울임은 몇 픽셀씩 다르다 (tests/test_fontgen_ft.py)
#pragma once

#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "core/import.h"
#include "game/fontgen.h"

namespace ft::fontgen {

struct FontFile {
  std::string name;  // 알리기용 (파일 이름)
  Bytes data;
};

class TtfFonts {
 public:
  // 파일들(.ttc·.ttf)에서 굴림·굴림체·바탕·바탕체를 찾는다 (그 밖의 글꼴은 버림)
  explicit TtfFonts(std::vector<FontFile> files);
  ~TtfFonts();
  TtfFonts(const TtfFonts&) = delete;
  TtfFonts& operator=(const TtfFonts&) = delete;

  // game에 필요한데 없는 글꼴 이름 (굴림체 등)
  std::vector<std::string> missing(Game game) const;
  // .ftf 하나. 글꼴이 없으면 FormatError
  Bytes build(const Job& job, const std::vector<uint16_t>& codes);

 private:
  struct Impl;
  std::unique_ptr<Impl> p_;
};

// game_dir의 글자로 out(보통 game_dir/fonts)에 모두 만든다. progress가 false면 멈춤 (FormatError "취소")
void make_fonts_ttf(TtfFonts& fonts, const std::filesystem::path& game_dir, Game game, const std::filesystem::path& out,
                    const std::function<bool(size_t, size_t)>& progress = {});

// 글꼴 파일 이름인지 (gulim*.ttc|ttf, batang*.ttc|ttf, 대소문자 무시)
bool is_font_file_name(const std::string& name);

struct PickedFonts {
  bool found = false;  // 고른 곳에 글꼴 파일이 있었음
  bool made = false;   // game_dir/fonts를 만듦
  std::string message; // 알릴 말 (UTF-8). 만들었거나 글꼴이 없으면 빈 문자열
};
// 가져오기 뒤에: 고른 파일 중 글꼴 파일(3단계 안쪽)로 game_dir/fonts를 만든다. PC 도구가 만든 원본 글꼴이 이미 있으면
// 그대로 둔다. 실패하거나 progress가 false를 돌려줘 멈춰도 예외 없이 message로 (가져온 데이터는 쓸 수 있으므로)
PickedFonts make_fonts_picked(const std::vector<PickedFile>& files, const std::filesystem::path& game_dir, Game game,
                              const std::function<bool(size_t, size_t)>& progress = {});

}  // namespace ft::fontgen
