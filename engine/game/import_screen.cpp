#include "game/import_screen.h"

#include <algorithm>
#include <cstdio>

#include "core/pe.h"

namespace ft {

namespace {

enum : uint8_t { kBg = 0, kText, kDim, kFace, kBorder, kError, kBar, kOk, kBox };

bool inside(Rect r, int x, int y) { return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h; }

// 폭 안에 들어가게 띄어쓰기에서 줄을 나눈다 (CP949)
std::vector<std::string> wrap(const BitmapFont& f, const std::string& text, int width) {
  std::vector<std::string> lines;
  std::string line;
  size_t p = 0;
  while (p <= text.size()) {
    size_t e = text.find(' ', p);
    if (e == std::string::npos) e = text.size();
    const std::string word = text.substr(p, e - p);
    const std::string next = line.empty() ? word : line + " " + word;
    if (!line.empty() && f.measure(next) > width) {
      lines.push_back(line);
      line = word;
    } else {
      line = next;
    }
    p = e + 1;
  }
  if (!line.empty()) lines.push_back(line);
  return lines;
}

void frame(Surface8& d, Rect r, uint8_t v) {
  d.fill_rect({r.x, r.y, r.w, 1}, v);
  d.fill_rect({r.x, r.y + r.h - 1, r.w, 1}, v);
  d.fill_rect({r.x, r.y, 1, r.h}, v);
  d.fill_rect({r.x + r.w - 1, r.y, 1, r.h}, v);
}

}  // namespace

ImportScreen::ImportScreen(int game, std::string version) : game_(game), version_(std::move(version)) {}

Palette ImportScreen::palette() {
  Palette p{};
  const Rgb c[] = {{16, 24, 48},   {240, 240, 240}, {170, 182, 205}, {52, 72, 132}, {140, 160, 220},
                   {255, 130, 115}, {250, 200, 80},  {150, 225, 150}, {30, 42, 84}};
  for (size_t i = 0; i < sizeof c / sizeof c[0]; ++i) p[i] = c[i];
  return p;
}

std::vector<ImportScreen::Button> ImportScreen::buttons() const {
  if (page == Page::Info) return {{{250, 424, 140, 36}, "돌아가기", Action::Back}};
  if (page == Page::Working) return {};
  return {{{24, 424, 170, 36}, "폴더 고르기", Action::PickFolder},
          {{204, 424, 170, 36}, "ZIP 파일 고르기", Action::PickZip},
          {{384, 424, 110, 36}, "정보", Action::Info},
          {{504, 424, 112, 36}, "끝내기", Action::Quit}};
}

ImportScreen::Action ImportScreen::click(int x, int y) {
  for (const Button& b : buttons())
    if (inside(b.r, x, y)) return b.action;
  if (page == Page::Main) {
    if (inside(voice_box(), x, y)) options.voice = !options.voice;
    if (game_ == 1 && inside(hard_box(), x, y)) options.hard = !options.hard;
  }
  return Action::None;
}

void ImportScreen::draw(Surface8& d, FontLibrary& fonts) const {
  const BitmapFont& f = fonts.get("gulim_b", 16);
  d.fill(kBg);
  const std::string app = game_ == 2 ? "FT2 Port" : "FT1 Port";
  const std::string orig = game_ == 2 ? "Farland Tactics 2" : "Farland Tactics";
  int y = 0;
  auto text = [&](int x, int yy, const std::string& utf8, uint8_t v) { f.draw(d, x, yy, utf8_to_cp949(utf8), v); };
  auto para = [&](const std::string& utf8, uint8_t v, int x = 24, int gap = 6) {
    for (const std::string& l : wrap(f, utf8_to_cp949(utf8), 640 - x - 24)) {
      f.draw(d, x, y, l, v);
      y += 20;
    }
    y += gap;
  };

  if (page == Page::Info) {
    text(24, 18, app + " " + version_ + " 정보", kText);
    d.fill_rect({24, 42, 592, 1}, kBorder);
    y = 56;
    para(orig + "를 휴대폰에서 즐기기 위해 만든 비공식 팬 제작 엔진입니다. 원작의 개발사·판매사와는 관계가 없습니다.",
         kText);
    para("이 앱에는 원작의 게임 데이터·음악·글꼴이 들어 있지 않습니다. 화면의 글·대화상자·메뉴도 가져온 원본 "
         "Ft.exe에서 읽습니다.",
         kText);
    para("이 앱은 GNU GPL v3.0 이상으로 배포합니다 (배포본의 LICENSE.txt).", kText);
    para("사용한 것:", kText, 24, 0);
    para("SDL3 - zlib License", kDim, 40, 0);
    para("stb_vorbis - Public Domain / MIT License", kDim, 40, 0);
    para("FreeType - FreeType License (Portions (C) 2024 The FreeType Project)", kDim, 40, 0);
    para("Noto Sans KR·Noto Serif KR - SIL Open Font License 1.1 (글꼴을 비트맵으로 바꿔 넣음, 앱 안 "
         "fonts/OFL*.txt)", kDim, 40, 8);
    para("PC 도구로 꺼낸 데이터나 고른 폴더에 넣은 Windows 글꼴 파일(gulim.ttc·batang.ttc)이 있으면 원본 "
         "글꼴(굴림·바탕)로 그린 글자를 씁니다. 글꼴 파일 자체는 앱에 남기지 않습니다.",
         kText);
    para("PC 도구 ftimport.exe는 libogg·libvorbis(BSD License)를 씁니다. 라이선스 전문은 배포본의 NOTICE.txt에 "
         "있습니다.",
         kText);
  } else if (page == Page::Working) {
    text(24, 18, app + " - 원본 데이터 가져오기", kText);
    d.fill_rect({24, 42, 592, 1}, kBorder);
    y = 170;
    para(status, kText, 80);
    if (progress >= 0) {
      const Rect bar{80, 230, 480, 22};
      frame(d, bar, kBorder);
      d.fill_rect({bar.x + 3, bar.y + 3, static_cast<int>((bar.w - 6) * std::clamp(progress, 0.0, 1.0)), bar.h - 6},
                  kBar);
      char pct[16];
      std::snprintf(pct, sizeof pct, "%d%%", static_cast<int>(progress * 100));
      text(80, 262, pct, kDim);
    }
    y = 330;
    para("끝날 때까지 앱을 닫지 마세요. 뒤로 가기를 누르면 멈춥니다.", kDim, 80);
  } else {
    text(24, 18, app + " - 원본 데이터 가져오기", kText);
    d.fill_rect({24, 42, 592, 1}, kBorder);
    y = 54;
    para("이 앱에는 게임 데이터가 들어 있지 않습니다. 갖고 계신 " + orig +
             " 데이터를 한 번 가져오면 다음부터는 바로 시작합니다. 아래 중 하나가 든 폴더를 고르세요.",
         kText);
    para("· 이미지 묶음: image.img와 DosBox\\CD의 Audio.cue·Audio.bin. 휴대폰에서 꺼냅니다 (저장 공간 약 0.9GB, "
         "끝난 뒤 묶음은 지워도 됩니다). PC의 C:\\Windows\\Fonts에서 gulim.ttc·batang.ttc를 같은 폴더에 넣으면 "
         "원본 글꼴로 나옵니다.",
         kText, 32, 2);
    para("· PC 도구 ftimport.exe로 꺼낸 폴더나 ZIP (음악을 압축해 약 0.35GB, PC의 원본 글꼴로 나옴). ZIP은 "
         "\"ZIP 파일 고르기\"로도 고를 수 있습니다.",
         kText, 32, 8);
    para("판본은 가져올 때 정합니다:", kText, 24, 0);
    auto check = [&](Rect r, bool on, const std::string& label) {
      const Rect b{r.x, r.y + 2, 20, 20};
      d.fill_rect(b, kBox);
      frame(d, b, kBorder);
      if (on) d.fill_rect({b.x + 5, b.y + 5, 10, 10}, kBar);
      text(r.x + 28, r.y + 4, label, kText);
    };
    check(voice_box(), options.voice, "대사 음성 넣기");
    if (game_ == 1) check(hard_box(), options.hard, "난이도 상향 패치 넣기");
    y = 318;
    // 알림(오류 등)이 있으면 그 자리에 알림만 (겹치지 않게)
    if (message.empty()) para("앱 저장소를 지우면 가져온 데이터와 세이브가 함께 지워집니다.", kDim, 24, 0);
    if (!message.empty()) {
      for (const std::string& l : wrap(f, utf8_to_cp949(message), 592)) {
        if (y > 400) break;
        f.draw(d, 24, y, l, message_error ? kError : kOk);
        y += 20;
      }
    }
  }
  for (const Button& b : buttons()) {
    d.fill_rect(b.r, kFace);
    frame(d, b.r, kBorder);
    const std::string l = utf8_to_cp949(b.label);
    f.draw(d, b.r.x + (b.r.w - f.measure(l)) / 2, b.r.y + (b.r.h - f.line_height()) / 2, l, kText);
  }
}

}  // namespace ft
