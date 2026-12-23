// 헤드리스 검증 도구. Python 도구(tools/)와 결과를 비교하는 테스트에서 쓴다.
//
//   fttool szdd <in> <out>                       SZDD 압축 해제
//   fttool render-map <game_dir> <map> <out.bmp> [--bg] [--fill r,g,b]
//                                                맵 이미지를 24비트 BMP로 저장
//   fttool apd-compile <game_dir> <apd>          애니메이션 컴파일 결과 표를 텍스트로 출력
//   fttool apd-play <game_dir> <apd> <anim> <flags> <now...>
//                                                재생하며 갱신마다 상태 출력
//   fttool render-pose <game_dir> <apd> <pose> <flip> <out.bmp>
//                                                포즈를 256x256 캔버스 (기준점 128,192)에 그림
//   fttool render-scene <game_dir> <map> <stage_no> <time_ms> <out.bmp> [--bg | --no-bg]
//                                                (배경 기본값: 깖)
//                                                맵 + 유닛 장면 전체를 그림
//   fttool render-text <game_dir> <fonts_dir> <jobs.txt> <out.bin>
//                                                줄마다 "size color style 16진수"인 글자를 그려
//                                                (u16 cx, u16 cy, cx*cy 바이트, 투명 0xFE)를 이어 씀
//   fttool event-decode <game_dir> <event.dat>    정적 디코딩 (오프셋 op sub raw 인자...)
//   fttool event-run <game_dir> <event.dat> <label> [max_frames]
//                                                모든 대기를 바로 끝내는 호스트로 실행하며 명령 위치를 출력
//   fttool render-event <game_dir> <fonts_dir> <event_no> <label> <clicks> <out.bmp> [extra_ms]
//   fttool render-visual <game_dir> <fonts_dir> <index> <out_prefix> <ms,ms,...>   (FT1 op 34 비주얼 장면)
//                                                이벤트를 16ms 프레임으로 실행, 클릭 대기 N번째에서 (extra_ms 뒤) 화면 저장
//                                                clicks를 "@ms"로 주면 그 시각(시작 = 1000)에서 저장 (클릭은 자동)
//   fttool audio-info <game_dir> <file...>      WAV/OGG 디코딩 결과 요약 (rate ch frames 합계)
//   fttool event-audio <game_dir> <fonts_dir> <event_no> <label> <seconds> <out.wav>
//                                                이벤트를 실행하며 (클릭 자동) 믹서 출력을 WAV로 저장
//   fttool rules-batch <game_dir> <in.txt>      규칙 계산 일괄 실행 (tools/compare_rules.py 형식)
//   fttool walk-trace <game_dir> <fonts_dir> <event_no> <label> <unit_id> <ms>
//                                                16ms 프레임마다 유닛이 그려지는 좌표 출력 (걷기 점검용)
//   fttool render-message <game_dir> <fonts_dir> <dialog.txt> <clicks> <out.bmp> [<map> <stage_no>]
//                                                대화 스크립트를 click N번째까지 실행한 화면
//   fttool save-dump <ft1|ft2> <save.dat>        세이브 필드 출력 (tools/ftlib/savefmt.py와 비교)
//   fttool save-roundtrip <ft1|ft2> <save.dat>   읽고 다시 써서 바이트가 같은지
//   fttool new-game <game_dir> <fonts_dir> <slot> <out.dat> [max_s]
//                                                새 게임부터 실행 (클릭 자동, 다음 스테이지로 진행),
//                                                슬롯 <slot> 저장 요청이 오면 그 내용을 out.dat로 쓰고 끝
//                                                FT_TOWN=outfield,…: 마을 화면에서 차례로 고를 메뉴 라벨
//   fttool sprite-batch <game_dir> <fonts_dir> <in.txt>
//                                                줄마다 "<맵 번호> <모드 4=이벤트> <워드 62개>"로 유닛 스프라이트를
//                                                만들어 결과 출력 (tools/compare_sprite.py)
//   fttool battle-batch <game_dir> <in.txt>      전투 맵 계산 일괄 실행 (tools/compare_battle.py 형식):
//                                                map <이름> / clear / unit <칸> <워드 62개> / build <칸> <param> /
//                                                reset / path <x> <y> / cursor <x> <y>
//   fttool battle-sim <game_dir> <save.dat> <map> <rounds>
//                                                세이브의 유닛으로 전투를 진행 (플레이어는 턴 끝만):
//                                                적 AI·상태이상·행동 뒤 처리·턴 시작을 화면 없이 확인
//   fttool render-battle <game_dir> <fonts_dir> <save.dat|new> <out.bmp> [동작...]
//                                                세이브를 불러와 이벤트를 자동 클릭으로 진행하고 전투 모드로 들어간 뒤
//                                                동작을 차례로: h:x,y(마우스) c:x,y(클릭) r:x,y(오른쪽) C:x,y / H:x,y /
//                                                R:x,y(칸 기준) m:n(팝업 메뉴 n번째) b:id(확인 창 단추) d:n(방향키) w:ms(기다림)
//                                                p:ms(다음 동작 뒤 ms만 진행하고 끝: 애니메이션 중간)
//   fttool import <묶음 폴더> <out_dir> [ft1|ft2]
//                                                DOSBox 이미지 묶음(image.img + Audio.cue/bin)에서 게임 폴더를 꺼냄
//   fttool import-check <dir>                   꺼낸 폴더 검사 (도장·파일·크기)
//   fttool import-zip <data.zip> <out_dir>      PC 도구(ftimport)가 만든 ZIP을 풀고 검사
//   fttool import-picked <dir> <out_dir> <ft1|ft2>  앱의 폴더 고르기처럼: 묶음·꺼낸 폴더·ZIP을 가려 가져옴
//   fttool render-import <fonts_dir> <ft1|ft2> <main|info|working|error> <out.bmp> [x,y...]  공개판 가져오기 화면
//   fttool fs-which <game_dir> <rel...>         게임 파일이 실제로 읽히는 경로 (덧씌우기·FT_IMPORT 확인)
//   fttool exe-dump <game_dir> [top:cmd[:p]...] Ft.exe에서 읽은 대화상자 템플릿과 메뉴 글 (글은 16진수 CP949)
//   fttool font-gen <game_dir> <ft1|ft2> <out_dir> [name_size...]  원본 글꼴(Windows GDI)로 .ftf (ftimport와 같은 코드)
//   fttool font-gen-ttf <game_dir> <ft1|ft2> <out_dir> <글꼴 파일...> [-- name_size...]  글꼴 파일로 FreeType (앱과 같은 코드)
//   fttool fonts-which <game_dir>               엔진이 쓸 가져온 글꼴 폴더 (없으면 "-")
//   render-event에서 환경 변수 FT_SAVE=<save.dat>면 그 세이브를 불러온 상태에서 이벤트를 시작한다
#include <array>
#include <cstdio>
#if defined(_MSC_VER) && defined(_DEBUG)
#include <crtdbg.h>
#endif
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <iostream>
#include <iterator>
#include <memory>
#include <string>

#include "core/audio.h"
#include "core/gamefs.h"
#include "core/import.h"
#include "core/szdd.h"
#include "game/anim.h"
#include "game/apd.h"
#include "game/battle.h"
#include "game/mapdata.h"
#include "game/event.h"
#include "game/event_scene.h"
#include "game/exetext.h"
#include "game/fontgen.h"
#include "game/fontgen_ft.h"
#include "game/import_screen.h"
#include "game/win32ui.h"
#include "game/maprender.h"
#include "game/message.h"
#include "game/text.h"
#include "game/rules.h"
#include "game/scene.h"
#include "game/state.h"

namespace {

void write_u16(std::ofstream& f, uint16_t v) { f.put(char(v & 0xFF)).put(char(v >> 8)); }
void write_u32(std::ofstream& f, uint32_t v) {
  for (int i = 0; i < 4; ++i) f.put(char((v >> (8 * i)) & 0xFF));
}

// rgb: 위→아래, 픽셀당 3바이트 (R, G, B)
bool write_bmp24(const std::string& path, int w, int h, const std::vector<uint8_t>& rgb) {
  std::ofstream f(path, std::ios::binary);
  if (!f) return false;
  const uint32_t stride = (uint32_t(w) * 3 + 3) & ~3u;
  const uint32_t size = 54 + stride * h;
  f.put('B').put('M');
  write_u32(f, size);
  write_u32(f, 0);
  write_u32(f, 54);
  write_u32(f, 40);
  write_u32(f, uint32_t(w));
  write_u32(f, uint32_t(h));
  write_u16(f, 1);
  write_u16(f, 24);
  for (int i = 0; i < 6; ++i) write_u32(f, 0);
  std::vector<char> row(stride, 0);
  for (int y = h - 1; y >= 0; --y) {
    for (int x = 0; x < w; ++x) {
      const size_t s = (size_t(y) * w + x) * 3;
      row[x * 3 + 0] = char(rgb[s + 2]);
      row[x * 3 + 1] = char(rgb[s + 1]);
      row[x * 3 + 2] = char(rgb[s + 0]);
    }
    f.write(row.data(), stride);
  }
  return bool(f);
}

int cmd_szdd(int argc, char** argv) {
  if (argc < 4) return 2;
  std::ifstream in(argv[2], std::ios::binary);
  ft::Bytes data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  const ft::Bytes out = ft::szdd::load(std::move(data));
  std::ofstream o(argv[3], std::ios::binary);
  o.write(reinterpret_cast<const char*>(out.data()), std::streamsize(out.size()));
  return o ? 0 : 1;
}

int cmd_render_map(int argc, char** argv) {
  if (argc < 5) return 2;
  bool bg = false;
  ft::Rgb fill{24, 24, 32};
  for (int i = 5; i < argc; ++i) {
    if (std::strcmp(argv[i], "--bg") == 0) bg = true;
    if (std::strcmp(argv[i], "--fill") == 0 && i + 1 < argc) {
      int r, g, b;
      if (std::sscanf(argv[++i], "%d,%d,%d", &r, &g, &b) == 3) fill = ft::Rgb{uint8_t(r), uint8_t(g), uint8_t(b)};
    }
  }
  ft::GameFS fs(argv[2]);
  ft::apply_import_overlays(fs);  // 가져온 폴더면 판본대로 (FT_IMPORT)
  ft::exetext::load(fs, ft::detect_game(fs) == ft::Game::FT2);  // 원본 글 (Ft.exe)
  if (const char* patch = std::getenv("FT_PATCH")) fs.add_overlay(patch);  // 음성 패치 등
  std::string name = argv[3];
  if (name.size() < 4 || (name.substr(name.size() - 4) != ".map" && name.substr(name.size() - 4) != ".MAP"))
    name += ".map";
  const ft::MapData map = ft::MapData::parse(fs.read_required("map/" + name));
  // 빈 곳 판별: 채움 인덱스 0과 1로 두 번 그려서 결과가 다르면 빈 곳
  const ft::MapImage a = ft::render_map(fs, map, 0, bg);
  const ft::MapImage b = ft::render_map(fs, map, 1, bg);
  const int w = a.pixels.width(), h = a.pixels.height();
  std::vector<uint8_t> rgb(size_t(w) * h * 3);
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x) {
      const uint8_t ia = a.pixels.at(x, y);
      const ft::Rgb c = (ia != b.pixels.at(x, y)) ? fill : a.palette[ia];
      const size_t s = (size_t(y) * w + x) * 3;
      rgb[s] = c.r;
      rgb[s + 1] = c.g;
      rgb[s + 2] = c.b;
    }
  if (!write_bmp24(argv[4], w, h, rgb)) return 1;
  std::cout << name << " " << w << "x" << h << "\n";
  return 0;
}

ft::AnimTables compile_tables(const ft::GameFS& fs, const std::string& apd_name, bool& ok) {
  const ft::ApdData a = ft::ApdData::parse(fs.read_required("sprite/" + apd_name));
  std::vector<std::pair<std::string, std::string>> anims;
  for (const auto& an : a.anims) anims.emplace_back(an.name, an.script);
  ft::AnimTables t;
  ok = ft::compile_apd(t, 0, anims);
  return t;
}

int cmd_apd_compile(int argc, char** argv) {
  if (argc < 4) return 2;
  ft::GameFS fs(argv[2]);
  ft::apply_import_overlays(fs);  // 가져온 폴더면 판본대로 (FT_IMPORT)
  ft::exetext::load(fs, ft::detect_game(fs) == ft::Game::FT2);  // 원본 글 (Ft.exe)
  if (const char* patch = std::getenv("FT_PATCH")) fs.add_overlay(patch);  // 음성 패치 등
  bool ok = false;
  const ft::AnimTables t = compile_tables(fs, argv[3], ok);
  std::printf("ok %d\n", ok ? 1 : 0);
  if (!ok) return 0;
  for (size_t i = 0; i < t.anims.size(); ++i)
    std::printf("A %zu %d %d %d\n", i, t.anims[i].first, t.anims[i].count, t.anims[i].name_id);
  for (size_t i = 0; i < t.steps.size(); ++i) {
    const ft::AnimStep& s = t.steps[i];
    uint32_t bx, by;
    std::memcpy(&bx, &s.vx, 4);
    std::memcpy(&by, &s.vy, 4);
    std::printf("S %zu %d %d %08x %08x %d %d %d\n", i, s.first, s.count, bx, by, s.dx, s.dy, s.no_move);
  }
  for (size_t i = 0; i < t.frames.size(); ++i) {
    const ft::AnimFrame& f = t.frames[i];
    std::printf("F %zu %d %d %d %d %d %d\n", i, f.duration, f.pose, f.param, f.pflag, f.flip, f.marker);
  }
  return 0;
}

int cmd_apd_play(int argc, char** argv) {
  if (argc < 6) return 2;
  ft::GameFS fs(argv[2]);
  ft::apply_import_overlays(fs);  // 가져온 폴더면 판본대로 (FT_IMPORT)
  ft::exetext::load(fs, ft::detect_game(fs) == ft::Game::FT2);  // 원본 글 (Ft.exe)
  if (const char* patch = std::getenv("FT_PATCH")) fs.add_overlay(patch);  // 음성 패치 등
  bool ok = false;
  const ft::AnimTables t = compile_tables(fs, argv[3], ok);
  if (!ok) return 1;
  ft::AnimPlayer pl;
  pl.start(t, std::atoi(argv[4]), static_cast<uint8_t>(std::strtol(argv[5], nullptr, 0)));
  for (int i = 6; i < argc; ++i) {
    const bool r = pl.update(t, static_cast<uint32_t>(std::strtoul(argv[i], nullptr, 10)));
    std::printf("%d", r ? 1 : 0);
    for (long long v : pl.state()) std::printf(" %lld", v);
    std::printf("\n");
  }
  return 0;
}

int cmd_render_pose(int argc, char** argv) {
  if (argc < 7) return 2;
  ft::GameFS fs(argv[2]);
  ft::apply_import_overlays(fs);  // 가져온 폴더면 판본대로 (FT_IMPORT)
  ft::exetext::load(fs, ft::detect_game(fs) == ft::Game::FT2);  // 원본 글 (Ft.exe)
  if (const char* patch = std::getenv("FT_PATCH")) fs.add_overlay(patch);  // 음성 패치 등
  const ft::SpriteSheet sheet = ft::SpriteSheet::load(fs, argv[3], ft::kSlotCharacter);
  // 빈 곳 판별: 채움 인덱스 0과 1로 두 번 그림
  ft::Surface8 a(256, 256, 0), b(256, 256, 1);
  const int pose = std::atoi(argv[4]), flip = std::atoi(argv[5]);
  sheet.draw_pose(a, pose, flip, 128, 192);
  sheet.draw_pose(b, pose, flip, 128, 192);
  std::vector<uint8_t> rgb(256 * 256 * 3);
  for (int y = 0; y < 256; ++y)
    for (int x = 0; x < 256; ++x) {
      const uint8_t ia = a.at(x, y);
      const ft::Rgb c = ia != b.at(x, y) ? ft::Rgb{24, 24, 32} : sheet.palette()[ia];
      const size_t s = (size_t(y) * 256 + x) * 3;
      rgb[s] = c.r;
      rgb[s + 1] = c.g;
      rgb[s + 2] = c.b;
    }
  return write_bmp24(argv[6], 256, 256, rgb) ? 0 : 1;
}

int cmd_render_scene(int argc, char** argv) {
  if (argc < 7) return 2;
  ft::GameFS fs(argv[2]);
  ft::apply_import_overlays(fs);  // 가져온 폴더면 판본대로 (FT_IMPORT)
  ft::exetext::load(fs, ft::detect_game(fs) == ft::Game::FT2);  // 원본 글 (Ft.exe)
  if (const char* patch = std::getenv("FT_PATCH")) fs.add_overlay(patch);  // 음성 패치 등
  bool bg = true;  // 원본은 두 게임 모두 배경을 깐다
  if (argc > 7 && std::strcmp(argv[7], "--bg") == 0) bg = true;
  if (argc > 7 && std::strcmp(argv[7], "--no-bg") == 0) bg = false;
  ft::FieldScene scene(fs);
  scene.load(argv[3], std::atoi(argv[4]), bg);
  const uint32_t t_end = static_cast<uint32_t>(std::strtoul(argv[5], nullptr, 10));
  for (uint32_t t = 1; t <= t_end; t += 16) scene.update(t);
  const ft::Surface8& m = scene.map_image().pixels;
  ft::Surface8 screen(m.width(), m.height());
  scene.draw(screen, 0, 0);
  std::vector<uint8_t> rgb(size_t(screen.width()) * screen.height() * 3);
  for (int y = 0; y < screen.height(); ++y)
    for (int x = 0; x < screen.width(); ++x) {
      const ft::Rgb c = scene.palette()[screen.at(x, y)];
      const size_t s = (size_t(y) * screen.width() + x) * 3;
      rgb[s] = c.r;
      rgb[s + 1] = c.g;
      rgb[s + 2] = c.b;
    }
  std::cout << "units " << scene.unit_count() << "\n";
  return write_bmp24(argv[6], screen.width(), screen.height(), rgb) ? 0 : 1;
}

std::string read_text_file(const char* path) {
  std::ifstream f(path, std::ios::binary);
  if (!f) throw ft::FormatError(std::string("파일을 열 수 없음: ") + path);
  return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

int cmd_render_text(int argc, char** argv) {
  if (argc < 6) return 2;
  ft::GameFS fs(argv[2]);
  ft::apply_import_overlays(fs);  // 가져온 폴더면 판본대로 (FT_IMPORT)
  ft::exetext::load(fs, ft::detect_game(fs) == ft::Game::FT2);  // 원본 글 (Ft.exe)
  if (const char* patch = std::getenv("FT_PATCH")) fs.add_overlay(patch);  // 음성 패치 등
  ft::FontLibrary fonts(argv[3]);
  ft::TextRenderer tr(fonts, ft::detect_game(fs));
  const std::string jobs = read_text_file(argv[4]);
  std::ofstream out(argv[5], std::ios::binary);
  ft::Surface8 canvas(640, 480);
  size_t p = 0;
  while (p < jobs.size()) {
    size_t e = jobs.find('\n', p);
    if (e == std::string::npos) e = jobs.size();
    const std::string line = jobs.substr(p, e - p);
    p = e + 1;
    int size = 0, color = 0, style = 0;
    char hex[2048] = {};
    if (std::sscanf(line.c_str(), "%d %d %d %2047s", &size, &color, &style, hex) < 3) continue;
    std::string text;
    for (size_t i = 0; hex[i] && hex[i + 1]; i += 2) text += char(std::stoi(std::string(hex + i, 2), nullptr, 16));
    tr.set(size, color, style);
    canvas.fill(ft::TextRenderer::kKey);
    const ft::Rect r = tr.draw(canvas, 0, 0, text);
    write_u16(out, uint16_t(r.w));
    write_u16(out, uint16_t(r.h));
    for (int y = 0; y < r.h; ++y)
      for (int x = 0; x < r.w; ++x) out.put(char(x < 640 && y < 480 ? canvas.at(x, y) : ft::TextRenderer::kKey));
  }
  return out ? 0 : 1;
}

int cmd_render_message(int argc, char** argv) {
  if (argc < 7) return 2;
  ft::GameFS fs(argv[2]);
  ft::apply_import_overlays(fs);  // 가져온 폴더면 판본대로 (FT_IMPORT)
  ft::exetext::load(fs, ft::detect_game(fs) == ft::Game::FT2);  // 원본 글 (Ft.exe)
  if (const char* patch = std::getenv("FT_PATCH")) fs.add_overlay(patch);  // 음성 패치 등
  ft::FontLibrary fonts(argv[3]);
  ft::MessageBox box(fs, fonts);
  ft::FieldScene scene(fs);
  const bool with_map = argc >= 9;
  if (with_map) {
    scene.load(argv[7], std::atoi(argv[8]), true);
    for (uint32_t t = 1; t <= 1000; t += 16) scene.update(t);
    box.find_unit = [&scene](int id) { return scene.find_unit(id); };
  }
  ft::DialogPlayer player(ft::parse_dialog_script(read_text_file(argv[4])));
  const int clicks = std::atoi(argv[5]);
  for (int c = 0, guard = 0; c < clicks && !player.finished() && guard < 100000; ++guard) {
    if (player.step_frame(box)) ++c;
  }
  ft::Surface8 screen(640, 480, 0);
  ft::Palette pal = box.system_palette();
  if (with_map) {
    scene.draw(screen, 0, 0);
    pal = scene.palette();
  }
  box.apply_palette(pal, !with_map || scene.unit_count() == 0);
  box.draw(screen);
  std::vector<uint8_t> rgb(size_t(640) * 480 * 3);
  for (int y = 0; y < 480; ++y)
    for (int x = 0; x < 640; ++x) {
      const ft::Rgb c = pal[screen.at(x, y)];
      const size_t s = (size_t(y) * 640 + x) * 3;
      rgb[s] = c.r;
      rgb[s + 1] = c.g;
      rgb[s + 2] = c.b;
    }
  return write_bmp24(argv[6], 640, 480, rgb) ? 0 : 1;
}

int cmd_event_decode(int argc, char** argv) {
  if (argc < 4) return 2;
  ft::GameFS fs(argv[2]);
  ft::apply_import_overlays(fs);  // 가져온 폴더면 판본대로 (FT_IMPORT)
  ft::exetext::load(fs, ft::detect_game(fs) == ft::Game::FT2);  // 원본 글 (Ft.exe)
  if (const char* patch = std::getenv("FT_PATCH")) fs.add_overlay(patch);  // 음성 패치 등
  const ft::EventScript sc = ft::EventScript::parse(fs.read_required(std::string("data/") + argv[3]));
  for (const auto& ins : sc.decode(ft::detect_game(fs))) {
    std::cout << ins.offset << ' ' << ins.op << ' ' << ins.sub << ' ' << (ins.raw ? 1 : 0);
    for (const auto& a : ins.args) std::cout << ' ' << a;
    std::cout << '\n';
  }
  return 0;
}

// 모든 유닛이 있고, 모든 대기가 곧바로 끝나는 호스트 (흐름 확인용)
class NullHost : public ft::EventHost {
 public:
  bool unit_exists(int id) override { return id != 0; }
  bool face(bool, int, char) override { return true; }
  void text(std::string_view) override {}
  bool fading() override { return false; }
  bool unit_busy(int) override { return false; }
  bool scrolling() override { return false; }
  bool bgm_fading() override { return false; }
  void command(const ft::EventCommand&, uint32_t) override {}
  ft::Bytes load_event(int n) override {
    char path[32];
    std::snprintf(path, sizeof path, "data/event%02d.dat", n);
    auto d = fs_ ? fs_->read(path) : std::nullopt;
    return d ? *d : ft::Bytes{};
  }
  const ft::GameFS* fs_ = nullptr;
};

int cmd_event_run(int argc, char** argv) {
  if (argc < 5) return 2;
  ft::GameFS fs(argv[2]);
  ft::apply_import_overlays(fs);  // 가져온 폴더면 판본대로 (FT_IMPORT)
  ft::exetext::load(fs, ft::detect_game(fs) == ft::Game::FT2);  // 원본 글 (Ft.exe)
  if (const char* patch = std::getenv("FT_PATCH")) fs.add_overlay(patch);  // 음성 패치 등
  ft::EventVM vm(ft::detect_game(fs));
  vm.set_trace(true);
  NullHost host;
  host.fs_ = &fs;
  if (!vm.start(ft::EventScript::parse(fs.read_required(std::string("data/") + argv[3])), argv[4])) {
    std::cout << "no-label\n";
    return 0;
  }
  const int max_frames = argc > 5 ? std::atoi(argv[5]) : 100000;
  uint32_t now = 1000;
  int frames = 0;
  for (; frames < max_frames && vm.state() == ft::EventVM::State::Running; ++frames) {
    vm.step(host, now, false);
    if (vm.waiting_click()) vm.click();
    now += 1000;  // 시간 대기는 1초 단위로 넘긴다
  }
  for (int off : vm.trace()) std::cout << off << '\n';
  std::cout << "end " << (vm.state() == ft::EventVM::State::Ended ? "ended" : "running") << ' ' << vm.end_op() << ' '
            << frames << '\n';
  return 0;
}

int cmd_render_event(int argc, char** argv) {
  if (argc < 8) return 2;
  ft::GameFS fs(argv[2]);
  ft::apply_import_overlays(fs);  // 가져온 폴더면 판본대로 (FT_IMPORT)
  ft::exetext::load(fs, ft::detect_game(fs) == ft::Game::FT2);  // 원본 글 (Ft.exe)
  if (const char* patch = std::getenv("FT_PATCH")) fs.add_overlay(patch);  // 음성 패치 등
  ft::FontLibrary fonts(argv[3]);
  ft::EventScene scene(fs, fonts);
  if (const char* sp = std::getenv("FT_SAVE")) {
    std::ifstream f(sp, std::ios::binary);
    const ft::Bytes data((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    scene.load_game(ft::read_save(data, ft::detect_game(fs)));
  }
  if (const char* m = std::getenv("FT_MAP")) scene.debug_load_map(std::atoi(m));  // 전투 맵 등을 먼저 깔기
  if (const char* sc = std::getenv("FT_SCROLL")) {  // 앞 장면(마을 화면 등)이 남긴 스크롤 "x,y"
    int x = 0, y = 0;
    std::sscanf(sc, "%d,%d", &x, &y);
    scene.debug_set_scroll(x, y);
  }
  if (const char* bv = std::getenv("FT_BEVT")) {  // FT2 결과 이벤트의 대상·행동자 칸 ("대상 행동자")
    int t = -1, a = -1;
    std::sscanf(bv, "%d %d", &t, &a);
    scene.debug_set_battle_event(t, a);
  }
  if (!scene.start(std::atoi(argv[4]), argv[5])) {
    std::cerr << "event start failed\n";
    return 1;
  }
  scene.vm().set_trace(true);
  // FT_ACTIONS="b:1079 t:1 S:1035,0 p:0 b:1005": 대화상자(상점 등)가 뜨면 기본 단추 대신 차례로 (b 단추, t 탭,
  // S 목록 두 번 누름, l 목록 고르기, p 팝업 메뉴 n번째)
  std::vector<std::string> ui_actions;
  if (const char* acts = std::getenv("FT_ACTIONS")) {
    std::string cur;
    for (const char* q = acts;; ++q) {
      if (*q == ' ' || *q == 0) {
        if (!cur.empty()) ui_actions.push_back(cur);
        cur.clear();
        if (*q == 0) break;
      } else {
        cur += *q;
      }
    }
  }
  size_t ui_next = 0;
  const bool at_time = argv[6][0] == '@';
  const int clicks = at_time ? 1 << 30 : std::atoi(argv[6]);
  const uint32_t extra = argc > 8 ? static_cast<uint32_t>(std::atoi(argv[8])) : 0;
  uint32_t now = 1000;
  int c = 0;
  uint32_t until = at_time ? 1000u + static_cast<uint32_t>(std::atoi(argv[6] + 1)) : 0;
  for (int frame = 0; frame < 200000; ++frame, now += 16) {
    scene.update(now, false);
    if (const char* ul = std::getenv("FT_UNITLOG")) {  // 검증: 그 번호 유닛의 상태를 프레임마다 (바뀔 때만)
      static std::string last;
      const std::string key = std::string("unit ") + ul + " ";
      for (const std::string& l : scene.debug_units())
        if (l.rfind(key, 0) == 0 && l != last) {
          std::cout << "t " << (now - 1000) << " pc " << scene.vm().pc() << " " << l << "\n";
          last = l;
        }
    }
    if (until && now >= until) break;
    const bool ui = scene.ui_modal_active();  // FT2 특수 08 예/아니오, 09 경험치 배분 (FT_YESNO = 6/7, 162는 결정)
    const bool waiting = scene.vm().waiting_click() || scene.banner_waiting() || ui;
    const auto press = [&] {
      if (!ui) {
        if (scene.banner_waiting()) std::cout << "  msg " << scene.banner_text() << "\n";
        scene.click();
        return;
      }
      if (ui_next < ui_actions.size()) {
        const std::string& a = ui_actions[ui_next++];
        int ax = 0, ay = 0;
        if (a.size() > 2) std::sscanf(a.c_str() + 2, "%d,%d", &ax, &ay);
        std::cout << "  ui " << scene.battle_dialog_id() << " act " << a << "\n";
        switch (a[0]) {
          case 'b': scene.battle_dialog_button(ax); break;
          case 't': scene.battle_dialog_tab(ax); break;
          case 'S': scene.battle_dialog_list(ay, true, ax); break;
          case 'l': scene.battle_dialog_list(ax, false); break;
          case 'p': scene.battle_menu_pick_index(ax); break;
          default: break;
        }
        return;
      }
      int id = scene.battle_dialog_id() == 162 ? 1 : scene.battle_dialog_default();
      if (scene.battle_dialog_id() == 0 && std::getenv("FT_YESNO")) id = std::atoi(std::getenv("FT_YESNO"));
      std::cout << "  ui " << scene.battle_dialog_id() << " press " << id << "\n";
      scene.battle_dialog_button(id);
    };
    if (at_time && waiting) {
      press();  // 시각 지정: 클릭 대기는 바로 넘긴다
      ++c;
      continue;
    }
    if (!until && waiting) {
      if (c == clicks) {
        until = now + extra;
        if (!extra) break;
        continue;
      }
      ++c;
      press();
    }
    if (scene.vm().state() != ft::EventVM::State::Running && !until) break;
  }
  if (scene.banner_waiting()) std::cout << "banner " << scene.banner_text() << "\n";
  if (scene.title_active()) std::cout << "title\n";
  std::cout << "money " << scene.state().money << "\n";
  ft::Surface8 screen(640, 480, 0);
  // FT_PREDRAW=n: 마지막 화면 전에 n번 더 그린다 (검증: 그릴 때마다 바뀌는 지진 흔들기)
  for (int k = std::getenv("FT_PREDRAW") ? std::atoi(std::getenv("FT_PREDRAW")) : 0; k > 0; --k) scene.draw(screen);
  scene.draw(screen);
  const ft::Palette& pal = scene.palette();
  std::vector<uint8_t> rgb(size_t(640) * 480 * 3);
  for (int y = 0; y < 480; ++y)
    for (int x = 0; x < 640; ++x) {
      const ft::Rgb col = pal[screen.at(x, y)];
      const size_t o = (size_t(y) * 640 + x) * 3;
      rgb[o] = col.r;
      rgb[o + 1] = col.g;
      rgb[o + 2] = col.b;
    }
  std::cout << "clicks " << c << " time " << now << " state " << int(scene.vm().state()) << " end_op "
            << scene.vm().end_op() << " scroll " << scene.debug_scroll_x() << "," << scene.debug_scroll_y() << "\n";
  for (const auto& l : scene.log()) std::cout << "  " << l << "\n";
  if (std::getenv("FT_UNITS"))
    for (const auto& l : scene.debug_units()) std::cout << "  " << l << "\n";
  const auto& tr = scene.vm().trace();
  std::cout << "last:";
  for (size_t i = tr.size() > 6 ? tr.size() - 6 : 0; i < tr.size(); ++i) std::cout << ' ' << tr[i];
  std::cout << " pc " << scene.vm().pc() << "\n";
  return write_bmp24(argv[7], 640, 480, rgb) ? 0 : 1;
}

// render-visual <game_dir> <fonts_dir> <index> <out_prefix> <ms,ms,...>: op 34 비주얼 장면을 바로 시작해
// 지정 시각(시작부터 ms)의 화면을 <out_prefix>_<ms>.bmp로. 끝난 시각과 장면 단계 변화를 출력
// playthrough <game_dir> <fonts_dir> [시작 스테이지] [끝 스테이지]: FT1 전체 진행 검증.
// 새 게임(또는 클리어 보너스처럼 그 스테이지 begin)부터 이벤트는 클릭을 넘기고, 상점은 바로 나가고, 전투는 치트 모드
// 강제 클리어(40020, 지금 이벤트의 complete)로 넘겨 다음 스테이지로. 제목 화면(엔딩·게임 오버)이나 끝 스테이지에서 멈춘다.
// 스테이지마다 걸린 시간(게임 시각)·전투 수·로그(미구현 명령 등)를 출력하고, 오래 진행이 없으면 멈춤으로 보고
ft::Bytes read_file(const char* path);
int cmd_playthrough(int argc, char** argv) {
  if (argc < 4) return 2;
  ft::GameFS fs(argv[2]);
  ft::apply_import_overlays(fs);  // 가져온 폴더면 판본대로 (FT_IMPORT)
  ft::exetext::load(fs, ft::detect_game(fs) == ft::Game::FT2);  // 원본 글 (Ft.exe)
  if (const char* patch = std::getenv("FT_PATCH")) fs.add_overlay(patch);  // 음성 패치 등
  ft::FontLibrary fonts(argv[3]);
  ft::EventScene scene(fs, fonts);
  const int first = argc > 4 ? std::atoi(argv[4]) : 1;
  const int last = argc > 5 ? std::atoi(argv[5]) : 99;
  uint32_t now = 1000;
  // 세이브는 메모리에 (특수 2F의 저장 → 제목 화면에서 그것을 불러와 2부로)
  std::map<int, ft::Bytes> slots;
  scene.on_save = [&](int slot, const ft::GameState& st) {
    slots[slot] = ft::write_save(st, ft::SaveTime{2026, 12, 17, 4, 12, 0, 0, 0});
    std::cout << "  save slot " << slot << " event " << st.event_no << "\n";
    return true;
  };
  scene.read_slot = [&](int slot) { return slots.count(slot) ? slots[slot] : ft::Bytes{}; };
  bool resumed = false;
  const int end_turns = std::getenv("FT_TURNS") ? std::atoi(std::getenv("FT_TURNS")) : 2;
  int turns_left = 0, turns_total = 0;
  if (const char* lp = std::getenv("FT_LOAD"))  // 검증: 세이브(FT_DUMP_STAGE로 뜬 전투 시작 등)에서 이어 진행
    scene.load_game(ft::read_save(read_file(lp), ft::detect_game(fs)));
  else if (first <= 1) scene.new_game();
  else scene.clear_bonus_start(first);
  int stage = scene.state().event_no, battles = 0, shop_step = 0;
  uint32_t stage_t0 = now, last_change = now;
  size_t logged = 0;
  std::string last_sig;
  int stuck = 0, fails = 0;
  std::map<std::pair<int, std::string>, int> visits;  // FT2 마을: (이벤트 번호, 라벨) 고른 횟수
  int town_picks = 0;                                  // 지금 이벤트 번호에서 마을 항목을 고른 횟수
  auto report = [&](const char* why) {
    std::cout << "stage " << stage << " " << why << " time " << (now - stage_t0) / 1000 << "s battles " << battles
              << " turns " << turns_total
              << " money " << scene.state().money << "\n";
  };
  // FT_TITLESHOT=폴더: 스테이지 시작 제목(op 1D)이 뜨면 0.5초 뒤 화면을 title_NN.bmp로 (스테이지별 확인)
  const char* title_shot = std::getenv("FT_TITLESHOT");
  int title_frames = 0, title_shot_event = -1;
  for (int frame = 0; frame < 4000000; ++frame, now += 16) {
    scene.update(now, false);
    for (; logged < scene.log().size(); ++logged) std::cout << "  log [" << stage << "] " << scene.log()[logged] << "\n";
    if (title_shot && scene.stage_title_active() && title_shot_event != scene.state().event_no) {
      if (++title_frames < 32) continue;  // 클릭하지 않고 기다림
      title_frames = 0;
      title_shot_event = scene.state().event_no;
      ft::Surface8 scr(640, 480, 0);
      scene.draw(scr);
      const ft::Palette& pl = scene.palette();
      std::vector<uint8_t> px(size_t(640) * 480 * 3);
      for (int yy = 0; yy < 480; ++yy)
        for (int xx = 0; xx < 640; ++xx) {
          const ft::Rgb col = pl[scr.at(xx, yy)];
          const size_t o = (size_t(yy) * 640 + xx) * 3;
          px[o] = col.r;
          px[o + 1] = col.g;
          px[o + 2] = col.b;
        }
      char path[512];
      std::snprintf(path, sizeof path, "%s/title_%02d.bmp", title_shot, title_shot_event);
      write_bmp24(path, 640, 480, px);
      std::cout << "  title " << title_shot_event << " pal1E " << int(pl[0x1E].r) << "," << int(pl[0x1E].g) << ","
                << int(pl[0x1E].b) << "\n";
    }
    if (scene.title_active()) {
      if (slots.count(0) && !resumed) {  // 2F에서 저장한 슬롯 0을 불러옴 (플레이어가 다시 켜서 이어 하기)
        report("-> title, load slot 0");
        resumed = true;
        scene.load_game(ft::read_save(slots[0], ft::detect_game(fs)));
        stage = scene.state().event_no;
        stage_t0 = now;
        continue;
      }
      report("-> title (end)");
      return fails;
    }
    if (scene.state().event_no != stage && scene.state().event_no > 0) {
      report("done");
      if (std::getenv("FT_SHOPBUY"))
        std::cout << "  next: eq " << [&] {
          std::string o;
          for (int u = 0; u < 10; ++u)
            for (int w = 10; w < 18; ++w) o += std::to_string(scene.state().units[size_t(u)][size_t(w)]) + (w == 17 ? "|" : ",");
          return o;
        }() << "\n";
      stage = scene.state().event_no;
      stage_t0 = now;
      battles = 0;
      town_picks = 0;
      if (stage > last) return fails;
    }
    // 진행 표시: 이벤트 위치·전투 단계·비주얼
    const std::string sig = std::to_string(scene.vm().pc()) + "/" + std::to_string(int(scene.vm().state())) + "/" +
                            std::to_string(scene.battle_active()) + "/" + std::to_string(scene.battle_stage()) + "/" +
                            std::to_string(scene.visual_active()) + "/" + std::to_string(scene.ui_modal_active());
    if (sig != last_sig) {
      last_sig = sig;
      last_change = now;
      stuck = 0;
    } else if (now - last_change > (scene.visual_active() ? 300000u : 180000u)) {
      // 게임 시각 3분 동안 그대로 (비주얼은 5분: FT2 엔딩 스태프 롤 장면 12가 약 200초)
      std::cout << "  STUCK [" << stage << "] " << sig << " dialog " << scene.battle_dialog_id() << " wait "
                << scene.battle_wait_reason() << "\n";
      ++fails;
      if (++stuck > 3) {
        report("stuck");
        return fails;
      }
      last_change = now;
      scene.click();
      scene.battle_dismiss();
    }
    if (scene.ui_modal_active()) {
      if ((frame & 15) == 0) {
        if (scene.battle_dialog_id() == 162) {  // FT2 경험치 배분: 확인
          scene.battle_dialog_button(1);
        } else if (scene.battle_dialog_id() == 143) {  // 특수 2F 저장: 슬롯 0 → 선택 (덮어쓰기면 예)
          scene.battle_dialog_list(0, false);
          scene.battle_dialog_button(1);
          scene.battle_dialog_button(6);
        } else if (std::getenv("FT_SHOPBUY") && shop_step == 0 && scene.battle_dialog_id() == 150) {
          // 검증: 약초 3개, 쇼트소드를 랄프에게 (test_shop과 같은 조작) 뒤 나가기
          scene.battle_dialog_list(0, false);
          scene.battle_dialog_button(2);
          scene.battle_dialog_spin(2);
          scene.battle_dialog_button(1);
          for (int k = 0; k < 4; ++k, now += 16) scene.update(now, false);
          scene.battle_dialog_list(3, false);
          scene.battle_dialog_button(2);
          scene.battle_dialog_list(1, false);
          scene.battle_dialog_button(1);
          for (int k = 0; k < 4; ++k, now += 16) scene.update(now, false);
          shop_step = 2;
          std::cout << "  bought: money " << scene.state().money << " eq " << [&] {
            std::string o;
            for (int u = 0; u < 10; ++u)
              for (int w = 10; w < 18; ++w) o += std::to_string(scene.state().units[size_t(u)][size_t(w)]) + (w == 17 ? "|" : ",");
            return o;
          }() << "\n";
        } else {  // 이벤트 상점: 그만두다 → 예
          scene.battle_dialog_button(shop_step++ % 2 == 0 ? 1078 : 6);
        }
      }
      continue;
    }
    if (scene.vm().waiting_click() || scene.banner_waiting()) {
      if ((frame & 3) == 0) scene.click();
      continue;
    }
    if (scene.vm().state() == ft::EventVM::State::Running) continue;
    if (scene.next() == ft::EventScene::Next::Town) {  // FT2 마을: 출격 (FT_TOWNPICK으로 바꿀 수 있음)
      if (!scene.town_active()) continue;
      if (const char* mb = std::getenv("FT_MAXBATTLES"); mb && battles >= std::atoi(mb)) {  // 검증: 전투 n번 뒤 끝
        report("max battles");
        return fails;
      }
      // FT_TOWNPICK: 고를 라벨 (기본 story = 이야기 진행 규칙). story: 사용 가능한 항목 중 지금 이벤트 파일에 라벨이
      // 있는 것(없으면 사용 가능한 전부)에서 이 이벤트 번호로 가장 적게 고른 것, 같으면 표 순서
      std::string pick = std::getenv("FT_TOWNPICK") ? std::getenv("FT_TOWNPICK") : "story";
      std::string cands;
      if (pick == "story") {
        const int ev = scene.state().event_no;
        const std::vector<std::string> avail = scene.town_available();
        std::vector<std::string> cand;
        for (const std::string& l : avail)
          if (scene.event_has_label(ev, l)) cand.push_back(l);
        if (cand.empty()) cand = avail;
        if (cand.empty()) {
          report("town nothing to choose");
          return fails + 1;
        }
        pick = cand[0];
        for (const std::string& l : cand) {
          if (visits[{ev, l}] < visits[{ev, pick}]) pick = l;
          cands += (cands.empty() ? "" : ",") + l + ":" + std::to_string(visits[{ev, l}]);
        }
        ++visits[{ev, pick}];
        const int limit = std::getenv("FT_TOWNLIMIT") ? std::atoi(std::getenv("FT_TOWNLIMIT")) : 40;
        if (++town_picks > limit) {  // 같은 이벤트 번호에서 너무 오래 머묾
          report("story stuck in town");
          return fails + 1;
        }
      }
      std::cout << "  town [" << scene.state().event_no << "] -> " << pick << (cands.empty() ? "" : " (" + cands + ")")
                << "\n";
      if (!scene.town_choose(pick)) {
        report("town choose failed");
        return fails + 1;
      }
      continue;
    }
    if (scene.next() == ft::EventScene::Next::NextStage) {
      if (!scene.start_next_stage()) {
        report("next stage failed");
        return fails + 1;
      }
      continue;
    }
    if (!scene.battle_active()) {
      if (scene.battle_begin()) {
        ++battles;
        // FT_DUMP_SKIP=n: 그 스테이지의 n+1번째 전투 (이벤트 3의 사라 전투처럼 한 이벤트에 전투가 여럿)
        static int dump_seen = 0;
        const char* ds = std::getenv("FT_DUMP_STAGE");
        const bool dump_here = ds && std::atoi(ds) == stage &&
                               dump_seen++ >= (std::getenv("FT_DUMP_SKIP") ? std::atoi(std::getenv("FT_DUMP_SKIP")) : 0);
        if (dump_here) {  // 이 스테이지 전투 시작 세이브
          const ft::Bytes b = ft::write_save(scene.capture_state(), ft::SaveTime{2026, 12, 17, 4, 12, 0, 0, 0});
          std::ofstream f(std::getenv("FT_DUMP_FILE") ? std::getenv("FT_DUMP_FILE") : "stage.dat", std::ios::binary);
          f.write(reinterpret_cast<const char*>(b.data()), static_cast<std::streamsize>(b.size()));
          std::cout << "  dumped stage " << stage << "\n";
          return 0;
        }
        scene.battle_command(40022);  // 무적
        turns_left = end_turns;
      }
      continue;
    }
    scene.battle_dismiss();
    if (scene.battle_dialog_active()) {  // 턴 종료 확인 창: 예
      if ((frame & 15) == 0) scene.battle_dialog_button(6);
      continue;
    }
    if (scene.battle_input_ready() && (frame & 63) == 0) {
      if (turns_left > 0) {  // 턴 종료 (적 턴·상태이상·턴 시작 이벤트)
        --turns_left;
        ++turns_total;
        scene.battle_command(0x9C49);
      } else {
        scene.battle_command(40020);  // 강제 클리어
      }
    }
  }
  report("frame limit");
  return fails + 1;
}

// render-town <game_dir> <fonts_dir> <new|title|save.dat> <out.bmp> [동작…]: FT2 마을 화면 검증 (title = 제목 화면에서 새 게임).
// 새 게임(또는 세이브의 Restart)을 클릭을 넘기며 마을(op 0x36)까지 돌린 뒤 동작:
//   m:x,y 마우스 이동  c:x,y 왼쪽 클릭  r:x,y 오른쪽 클릭  p:n 팝업 메뉴 n번째 항목  b:id 대화상자 단추
//   g:u/d/l/r/a/b/x/y/L/R/s/C/e 게임패드  w:ms 진행 (이벤트 클릭은 넘김)
int cmd_render_town(int argc, char** argv) {
  if (argc < 6) return 2;
  ft::GameFS fs(argv[2]);
  ft::apply_import_overlays(fs);  // 가져온 폴더면 판본대로 (FT_IMPORT)
  ft::exetext::load(fs, ft::detect_game(fs) == ft::Game::FT2);  // 원본 글 (Ft.exe)
  if (const char* patch = std::getenv("FT_PATCH")) fs.add_overlay(patch);  // 음성 패치 등
  ft::FontLibrary fonts(argv[3]);
  ft::EventScene scene(fs, fonts);
  if (std::getenv("FT_PAL"))
    for (int i : {0x10, 0x1E, 0x90})
      std::cout << "init target " << i << " " << int(scene.target_palette()[size_t(i)].r) << ","
                << int(scene.target_palette()[size_t(i)].g) << "\n";
  if (std::getenv("FT_COMPLETE")) scene.settings().complete_flag = true;  // 클리어 보너스 (팝업 BGM 선택)
  if (std::string(argv[4]) == "new") {
    scene.new_game();
  } else if (std::string(argv[4]) == "title") {  // 실제 게임처럼 제목 화면 → 새 게임 단추 (FT2 8000)
    scene.title_begin(1000);
    for (int k = 0; k < 20; ++k) scene.update(1000 + 16 * uint32_t(k), false);
    scene.battle_dialog_button(8000);
  } else {
    std::ifstream f(argv[4], std::ios::binary);
    const ft::Bytes data((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    scene.load_game(ft::read_save(data, ft::detect_game(fs)));
  }
  std::map<int, ft::Bytes> slots;
  scene.on_save = [&](int slot, const ft::GameState& st) {
    slots[slot] = ft::write_save(st, ft::SaveTime{2026, 12, 17, 4, 12, 0, 0, 0});
    std::cout << "save slot " << slot << " turn " << st.turn << "\n";
    return true;
  };
  scene.read_slot = [&](int slot) { return slots.count(slot) ? slots[slot] : ft::Bytes{}; };
  uint32_t now = 1000;
  const auto run = [&](uint32_t ms) {
    for (uint32_t t = 0; t < ms; t += 16, now += 16) {
      scene.update(now, false);
      if (scene.vm().waiting_click() || scene.banner_waiting()) scene.click();
    }
  };
  bool pal_zero = false;
  for (int i = 0; i < 20000 && !scene.town_active(); ++i) {
    run(16);
    if (std::getenv("FT_PAL") && !pal_zero && scene.target_palette()[0x1E].r == 0) {
      pal_zero = true;
      std::cout << "target 0x1E zero at pc " << scene.vm().pc() << " event " << scene.state().event_no << "\n";
    }
  }
  run(200);
  for (int i = 6; i < argc; ++i) {
    const std::string a = argv[i];
    int x = 0, y = 0;
    if (a.size() > 2) std::sscanf(a.c_str() + 2, "%d,%d", &x, &y);
    switch (a[0]) {
      case 'm': scene.town_mouse_move(x, y); break;
      case 'c': scene.town_mouse_move(x, y); scene.town_mouse(x, y, false); break;
      case 'r': scene.town_mouse_move(x, y); scene.town_mouse(x, y, true); break;
      case 'n': std::cout << "town choose " << a.substr(2) << " " << scene.town_choose(a.substr(2)) << "\n"; break;  // 장소 라벨
      case 'p': scene.battle_menu_pick_index(x); break;
      case 'b': scene.battle_dialog_button(x); break;
      case 'L': scene.battle_dialog_list(x, true); break;
      case 't': scene.battle_dialog_tab(x); break;              // 대화상자 탭 n (유니트 일람)
      case 'S': scene.battle_dialog_list(y, true, x); break;   // S:목록ID,n = 그 목록의 n번째 두 번 누름
      case 'k': {  // k:n = 클릭을 n번 넘긴 뒤 다음 클릭 대기(대화)에서 멈춤 (화면 확인)
        int left = x;
        for (int f = 0; f < 20000; ++f, now += 16) {
          scene.update(now, false);
          if (scene.vm().waiting_click() || scene.banner_waiting()) {
            if (left-- <= 0) break;
            scene.click();
          }
        }
        continue;
      }
      case 'g': {
        using P = ft::EventScene::Pad;
        const P map[] = {P::Up, P::Down, P::Left, P::Right, P::A, P::B, P::X, P::Y, P::L, P::R, P::Start, P::LR, P::Select};
        const char* keys = "udlrabxyLRsCe";  // render-battle과 같음
        for (int k = 0; keys[k]; ++k)
          if (a.size() > 2 && keys[k] == a[2]) scene.pad(map[k]);
        break;
      }
      case 'w': run(static_cast<uint32_t>(x)); continue;
      default: break;
    }
    run(100);
  }
  const ft::GameState& st = scene.state();
  std::cout << "town " << (scene.town_active() ? 1 : 0) << " event " << st.event_no << " turn " << st.turn
            << " vm " << int(scene.vm().state()) << " battle " << (scene.battle_active() ? 1 : 0) << "\n";
  std::cout << "menu";
  for (int k = 0; k < 13; ++k) std::cout << ' ' << st.town.menu[size_t(k)];
  std::cout << "\nhover";
  for (int k = 0; k < 13; ++k) std::cout << ' ' << st.town.hover[size_t(k)];
  std::cout << "\nhighlight " << st.town.highlight << " evening " << st.town.evening << " night " << st.town.night
            << " c72c " << st.town.flag_c72c << " dialog " << scene.battle_dialog_id() << "\n";
  if (scene.battle_dialog_id() == 143)  // 저장·불러오기 목록 앞 세 줄
    for (int r = 0; r < 3; ++r) std::cout << "row " << scene.save_row_text(r).first << "\n";
  for (const auto& it : scene.battle_menu()) std::cout << "  menu " << it.command << (it.enabled ? "" : " (off)") << "\n";
  std::cout << "pc " << scene.vm().pc() << " ui " << (scene.ui_modal_active() ? 1 : 0) << " visual "
            << (scene.visual_active() ? 1 : 0) << " next " << int(scene.next()) << "\n";
  for (const auto& l : scene.log()) std::cout << "  log " << l << "\n";
  if (std::getenv("FT_PAL")) {
    for (int i : {0x10, 0x14, 0x18, 0x1E, 0x90, 0xA0, 0xC0}) {
      const ft::Rgb& c = scene.palette()[size_t(i)];
      const ft::Rgb& t = scene.target_palette()[size_t(i)];
      std::cout << "pal " << i << " " << int(c.r) << "," << int(c.g) << "," << int(c.b) << " target " << int(t.r) << ","
                << int(t.g) << "," << int(t.b) << "\n";
    }
  }
  ft::Surface8 screen(640, 480, 0);
  scene.draw(screen);
  const ft::Palette& pal = scene.palette();
  std::vector<uint8_t> rgb(size_t(640) * 480 * 3);
  for (int yy = 0; yy < 480; ++yy)
    for (int xx = 0; xx < 640; ++xx) {
      const ft::Rgb col = pal[screen.at(xx, yy)];
      const size_t o = (size_t(yy) * 640 + xx) * 3;
      rgb[o] = col.r;
      rgb[o + 1] = col.g;
      rgb[o + 2] = col.b;
    }
  return write_bmp24(argv[5], 640, 480, rgb) ? 0 : 1;
}

int cmd_render_visual(int argc, char** argv) {
  if (argc < 7) return 2;
  ft::GameFS fs(argv[2]);
  ft::apply_import_overlays(fs);  // 가져온 폴더면 판본대로 (FT_IMPORT)
  ft::exetext::load(fs, ft::detect_game(fs) == ft::Game::FT2);  // 원본 글 (Ft.exe)
  if (const char* patch = std::getenv("FT_PATCH")) fs.add_overlay(patch);  // 음성 패치 등
  ft::FontLibrary fonts(argv[3]);
  ft::EventScene scene(fs, fonts);
  std::vector<uint32_t> times;
  for (const char* p = argv[6]; *p;) {
    times.push_back(static_cast<uint32_t>(std::strtoul(p, const_cast<char**>(&p), 10)));
    if (*p == ',') ++p;
  }
  const uint32_t t0 = 1000;
  if (!scene.visual_begin(std::atoi(argv[4]), t0)) {
    std::cerr << "visual start failed\n";
    return 1;
  }
  auto save = [&](uint32_t ms) {
    ft::Surface8 screen(640, 480, 0);
    scene.draw(screen);
    const ft::Palette& pal = scene.palette();
    std::vector<uint8_t> rgb(size_t(640) * 480 * 3);
    for (int y = 0; y < 480; ++y)
      for (int x = 0; x < 640; ++x) {
        const ft::Rgb col = pal[screen.at(x, y)];
        const size_t o = (size_t(y) * 640 + x) * 3;
        rgb[o] = col.r;
        rgb[o + 1] = col.g;
        rgb[o + 2] = col.b;
      }
    write_bmp24(std::string(argv[5]) + "_" + std::to_string(ms) + ".bmp", 640, 480, rgb);
  };
  size_t next = 0;
  int last_type = -1, last_sub = -1, last_step = -1;
  uint32_t now = t0;
  bool ended = false;
  for (; now < t0 + 400000; now += 16) {
    scene.update(now, false);
    if (const ft::VisualPlayer2* v = scene.visual2(); v && v->active()) {  // FT2: 장면·부분·단계
      if (v->scene() != last_type || v->part() != last_sub || v->step() != last_step) {
        std::cout << "t " << now - t0 << " scene " << v->scene() << " part " << v->part() << " step " << v->step() << "\n";
        last_type = v->scene(), last_sub = v->part(), last_step = v->step();
      }
    }
    if (const ft::VisualPlayer* v = scene.visual(); v && scene.visual_active()) {
      if (v->type() != last_type || v->sub() != last_sub || v->step() != last_step) {
        std::cout << "t " << now - t0 << " type " << v->type() << " sub " << v->sub() << " step " << v->step() << "\n";
        last_type = v->type(), last_sub = v->sub(), last_step = v->step();
      }
    } else if (!ended) {
      std::cout << "end " << now - t0 << "\n";
      ended = true;
    }
    while (next < times.size() && now - t0 >= times[next]) save(times[next++]);
    if (ended && next >= times.size()) break;
  }
  return 0;
}

ft::Bytes read_file(const char* path);

int cmd_render_battle(int argc, char** argv) {
  if (argc < 6) return 2;
  ft::GameFS fs(argv[2]);
  ft::apply_import_overlays(fs);  // 가져온 폴더면 판본대로 (FT_IMPORT)
  ft::exetext::load(fs, ft::detect_game(fs) == ft::Game::FT2);  // 원본 글 (Ft.exe)
  if (const char* patch = std::getenv("FT_PATCH")) fs.add_overlay(patch);  // 음성 패치 등
  ft::FontLibrary fonts(argv[3]);
  ft::EventScene scene(fs, fonts);
  // 검증: FT_SETTINGS="EnablePermiation=1,..." (ft.ini 형식 줄을 쉼표로), FT_PEEK=1 (Shift를 누른 채)
  if (const char* st = std::getenv("FT_SETTINGS")) {
    std::string t = st;
    for (char& ch : t)
      if (ch == ',') ch = '\n';
    scene.settings() = ft::Settings::parse(t);
  }
  if (std::getenv("FT_PEEK")) scene.set_peek(true);
  // FT_SAVE_DIR: 저장·불러오기 대화상자가 쓰고 읽는 save%02d.dat 폴더 (없으면 저장은 출력만, 목록은 빈 칸)
  const char* save_dir = std::getenv("FT_SAVE_DIR");
  const auto slot_file = [&](int slot) {
    char name[32];
    std::snprintf(name, sizeof name, "/save%02d.dat", slot);
    return std::string(save_dir) + name;
  };
  scene.on_save = [&](int slot, const ft::GameState& st) {
    std::cout << "save " << slot << "\n";
    if (!save_dir) return true;
    const ft::Bytes b = ft::write_save(st, ft::SaveTime{2026, 12, 3, 16, 12, 34, 0, 0});
    std::ofstream f(slot_file(slot), std::ios::binary);
    f.write(reinterpret_cast<const char*>(b.data()), static_cast<std::streamsize>(b.size()));
    return bool(f);
  };
  scene.read_slot = [&](int slot) {
    if (!save_dir) return ft::Bytes{};
    std::ifstream f(slot_file(slot), std::ios::binary);
    if (!f) return ft::Bytes{};
    return ft::Bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  };
  // 세이브 대신 "new"면 새 게임 (FT1 이벤트 1 begin부터, 이벤트 화면을 자동 클릭으로 넘김)
  const bool title_mode = std::string(argv[4]) == "title";  // 제목 화면부터 (FT1)
  if (std::getenv("FT_COMPLETE")) scene.settings().complete_flag = true;  // 클리어 보너스 (CompleteFlag)
  if (std::getenv("FT_PADGREEN")) scene.settings().pad_cursor_green = true;  // 게임패드 커서 초록
  if (title_mode) scene.title_begin(1000);
  else if (std::string(argv[4]) == "new") scene.new_game();
  else {
    ft::GameState gs = ft::read_save(read_file(argv[4]), ft::detect_game(fs));
    // FT_SETW="칸:워드=값,…": 불러오기 전에 유닛 레코드 워드를 바꾼다 (검증: 마법·MP·레벨)
    if (const char* sw = std::getenv("FT_SETW")) {
      const char* q = sw;
      int slot = 0, word = 0, val = 0, used = 0;
      while (std::sscanf(q, "%d:%d=%d%n", &slot, &word, &val, &used) == 3) {
        if (slot >= 0 && slot < 50 && word >= 0 && word < 62) gs.units[size_t(slot)][size_t(word)] = static_cast<int16_t>(val);
        q += used;
        if (*q == ',') ++q;
      }
    }
    scene.load_game(gs);
  }
  uint32_t now = 1000;
  // FT_SHOP=1,3,7: 불러온 뒤 상점(op 31)을 바로 연다 (제목 화면과 같은 동작 처리)
  bool shop_mode = false;
  if (const char* shop = std::getenv("FT_SHOP")) {
    std::vector<int> items;
    for (const char* p = shop; *p;) {
      items.push_back(std::atoi(p));
      while (*p && *p != ',') ++p;
      if (*p == ',') ++p;
    }
    for (int k = 0; k < 20; ++k, now += 16) scene.update(now, false);
    scene.shop_open(items);
    shop_mode = true;
  }
  // FT_TITLE: 전투 시작 제목(op 1D)이 보일 때의 화면을 쓰고 끝
  const bool want_title = std::getenv("FT_TITLE") != nullptr;
  const auto run = [&](uint32_t ms) {
    for (uint32_t t = 0; t < ms; t += 16, now += 16) {
      scene.update(now, false);
      if (scene.vm().waiting_click() && !(want_title && scene.stage_title_active())) scene.click();
    }
  };
  const auto write_screen = [&](const char* path) {
    ft::Surface8 scr(640, 480, 0);
    scene.draw(scr);
    const ft::Palette& pl = scene.palette();
    std::vector<uint8_t> px(size_t(640) * 480 * 3);
    for (int yy = 0; yy < 480; ++yy)
      for (int xx = 0; xx < 640; ++xx) {
        const ft::Rgb col = pl[scr.at(xx, yy)];
        const size_t o = (size_t(yy) * 640 + xx) * 3;
        px[o] = col.r;
        px[o + 1] = col.g;
        px[o + 2] = col.b;
      }
    return write_bmp24(path, 640, 480, px);
  };
  if (title_mode || shop_mode) {
    // 제목 화면 동작: c:x,y 누름 (L = 두 번), b:id 단추, l:n / L:n 목록, g:버튼 패드. 끝나면 상태 출력
    for (int i = 6; i < argc && scene.ui_modal_active(); ++i) {
      const std::string a = argv[i];
      int x = 0, y = 0;
      if (a.size() > 2) std::sscanf(a.c_str() + 2, "%d,%d", &x, &y);
      switch (a[0]) {
        case 'c': scene.title_mouse(x, y, false); break;
        case 'b': scene.battle_dialog_button(x); break;
        case 'l': scene.battle_dialog_list(x, false); break;
        case 'L': scene.battle_dialog_list(x, true); break;
        case 's': scene.battle_dialog_list(y, false, x); break;
        case 'v': scene.battle_dialog_spin(x); break;
        case 'g': {
          using P = ft::EventScene::Pad;
          const P map[] = {P::Up, P::Down, P::Left, P::Right, P::A, P::B, P::X, P::Y, P::L, P::R, P::Start, P::LR, P::Select};
          const char* keys = "udlrabxyLRsCe";
          for (int ki = 0; keys[ki]; ++ki)
            if (a.size() > 2 && keys[ki] == a[2]) scene.pad(map[ki]);
          break;
        }
        default: break;
      }
      for (int k = 0; k < 4; ++k, now += 16) scene.update(now, false);
    }
    std::cout << "title " << (scene.title_active() ? 1 : 0) << " quit " << (scene.quit_requested() ? 1 : 0)
              << " event " << scene.state().event_no << " dialog " << scene.battle_dialog_id() << " ui "
              << (scene.ui_modal_active() ? 1 : 0) << " money " << scene.state().money << "\n";
    for (int i = 0; i < 50; ++i) {
      const ft::UnitRec& u = scene.state().units[size_t(i)];
      if (u[0] == 0 || i >= 10) continue;
      std::cout << "  unit " << i << " items";
      for (int w = 10; w < 18; ++w) std::cout << " " << u[size_t(w)];
      std::cout << "\n";
    }
    for (int i = 0; i < 80; ++i)
      if (scene.state().inventory[size_t(i * 2)] != 0)
        std::cout << "  inv " << scene.state().inventory[size_t(i * 2)] << " x" << scene.state().inventory[size_t(i * 2 + 1)] << "\n";
    for (int k = 0; k < 4; ++k, now += 16) scene.update(now, false);
    return write_screen(argv[5]) ? 0 : 1;
  }
  for (int i = 0; i < 20000 && scene.vm().state() == ft::EventVM::State::Running; ++i) {
    if (want_title && scene.stage_title_active()) break;
    run(16);
  }
  if (want_title) {
    for (int k = 0; k < 4; ++k) {  // 팔레트를 반영할 만큼 몇 프레임 (클릭은 하지 않음)
      scene.update(now, false);
      now += 16;
    }
    return write_screen(argv[5]) ? 0 : 1;
  }
  // 원본: 이벤트가 없고 맵이 있으면 필드(전투) 입력 (다음 스테이지·마을이 아니면)
  if (scene.next() == ft::EventScene::Next::NextStage || scene.next() == ft::EventScene::Next::Town ||
      !scene.battle_begin()) {
    std::cerr << "battle not started (next " << int(scene.next()) << ")\n";
    return 1;
  }
  run(200);
  int hold = -1;
  for (int i = 6; i < argc; ++i) {
    const std::string a = argv[i];
    int x = 0, y = 0;
    const char k = a[0];
    if (a.size() > 2) std::sscanf(a.c_str() + 2, "%d,%d", &x, &y);
    if (k == 'C' || k == 'H' || k == 'R') {
      int sx, sy;
      scene.cell_screen(x, y, sx, sy);
      x = sx;
      y = sy;
    }
    switch (k) {
      case 'h': case 'H': scene.battle_hover(x, y); break;
      case 'c': case 'C': scene.battle_mouse(x, y, false); break;
      case 'r': case 'R': scene.battle_mouse(x, y, true); break;
      case 'm': scene.battle_menu_pick_index(x); break;  // 가장 깊은 팝업 메뉴의 n번째 (구분선 포함, 하위 메뉴면 연다)
      case 'b': scene.battle_dialog_button(x); break;     // 확인 창 단추 (6 예, 7 아니오) / 대화상자 컨트롤 ID
      case 'l': scene.battle_dialog_list(x, false); break;  // 대화상자 목록의 n번째 고르기
      case 'L': scene.battle_dialog_list(x, true); break;   // 같은데 두 번 누름
      case 's': scene.battle_dialog_list(y, false, x); break;  // s:목록ID,n = 그 목록의 n번째
      case 'S': scene.battle_dialog_list(y, true, x); break;   // 같은데 두 번 누름
      case 't': scene.battle_dialog_tab(x); break;          // 탭 n
      case 'v': scene.battle_dialog_spin(x); break;         // 스핀 (값 + x)
      case 'g': {  // 게임패드: g:u d l r a b x y L R s C e (s = START, C = L+R, e = SELECT)
        using P = ft::EventScene::Pad;
        const char c = a.size() > 2 ? a[2] : ' ';
        const P map[] = {P::Up, P::Down, P::Left, P::Right, P::A, P::B, P::X, P::Y, P::L, P::R, P::Start, P::LR, P::Select};
        const char* keys = "udlrabxyLRsCe";
        for (int ki = 0; keys[ki]; ++ki)
          if (keys[ki] == c) scene.pad(map[ki]);
        break;
      }
      case 'u': scene.battle_hover(x, y); scene.battle_mouse_up(x, y); break;  // 끌던 마우스를 (x, y)로 옮겨 뗌
      case 'd': scene.battle_key_dir(x); break;
      case 'G':  // 게임 오버 이벤트 (아군 전멸과 같은 처리: FT1 이벤트 99, FT2 이벤트 0)
        scene.battle_queue_event(scene.game() == ft::Game::FT2 ? 0 : 99, "GAMEOVER");
        break;
      case 'K': scene.battle_debug_defeat(); break;  // 아군 전멸 (기절) 뒤 결과 판정: 실제 게임 오버 경로
      case 'P': {  // P:slot,x,y 유닛 칸 옮기기 (검증용)
        int s = 0, px = 0, py = 0;
        std::sscanf(a.c_str() + 2, "%d,%d,%d", &s, &px, &py);
        scene.battle_debug_place(s, px, py);
        break;
      }
      case 'X': scene.battle_command(x); break;  // 메뉴 명령 번호 (예: 40022 무적, 치트 모드 g:C 뒤)
      case 'w': run(static_cast<uint32_t>(x)); break;
      case 'p': hold = x; continue;  // 다음 동작 뒤 x ms만 진행하고 멈춤 (애니메이션 중간 화면)
      default: break;
    }
    if (hold >= 0) {
      run(static_cast<uint32_t>(hold));
      hold = -1;
      break;
    }
    run(100);
    if (scene.vm().state() == ft::EventVM::State::Running || !scene.battle_input_ready()) {
      for (int j = 0; j < 20000 && !scene.battle_input_ready(); ++j) {
        run(16);
        scene.battle_dismiss();
        // 불러오기·새 게임 뒤: 이벤트가 끝나면 전투 시작 (데스크톱과 같음)
        if (scene.title_active()) break;
        if (!scene.battle_active() && scene.vm().state() != ft::EventVM::State::Running &&
            scene.next() != ft::EventScene::Next::NextStage && scene.next() != ft::EventScene::Next::Town)
          scene.battle_begin();
      }
    }
  }
  if (std::getenv("FT_LOG"))
    for (const auto& l : scene.log()) std::cout << "  log " << l << "\n";
  if (std::getenv("FT_UNITS"))
    for (const auto& l : scene.debug_units()) std::cout << "  " << l << "\n";
  for (const auto& l : scene.battle_attack_log()) std::cout << "  attack " << l << "\n";
  std::cout << "battle " << (scene.battle_active() ? 1 : 0) << " event " << scene.state().event_no << " map " << scene.map_no() << "\n";
  if (scene.title_active()) std::cout << "title dialog " << scene.battle_dialog_id() << "\n";
  std::cout << "stage " << scene.battle_stage() << " help '" << scene.battle_help() << "'\n";
  if (scene.battle_dialog_id() == 143)  // 저장·불러오기 목록 앞 세 줄
    for (int r = 0; r < 3; ++r) std::cout << "row " << scene.save_row_text(r).first << "\n";
  if (int px = 0, py = 0; scene.battle_pad_cursor(px, py)) std::cout << "pad " << px << "," << py << "\n";
  {
    int fx = 0, started = 0;
    const int mode = scene.battle_anim_mode(&fx, &started);
    if (mode != 0) std::cout << "anim " << mode << " fx " << fx << " started " << started << "\n";
  }
  if (std::getenv("FT_PAL")) {
    for (int i = 0x10; i < 0x20; ++i)
      std::cout << " " << int(scene.palette()[size_t(i)].r) << "," << int(scene.palette()[size_t(i)].g) << ","
                << int(scene.palette()[size_t(i)].b);
    std::cout << "\n";
  }
  {
    int idx = 0;
    for (const auto& it : scene.battle_menu()) {
      std::string t = it.text;
      for (char& ch : t)
        if (ch == '\t') ch = ' ';
      std::cout << "  menu " << idx++ << " " << it.command << (it.indent ? " >" : "") << (it.enabled ? "" : " (off)")
                << " " << t << "\n";
    }
  }
  {
    int px, py;
    if (scene.battle_pad_cursor(px, py)) std::cout << "  pad " << px << "," << py << "\n";
  }
  {
    int ax, ay;
    if (scene.battle_actor_pos(0, ax, ay)) std::cout << "  actor0 " << ax << "," << ay << "\n";
    const std::string react = scene.battle_react_anims();
    if (!react.empty()) std::cout << "  react" << react << "\n";
  }
  if (scene.battle_move_cells() > 0) std::cout << "  move cells " << scene.battle_move_cells() << "\n";
  if (scene.battle_satellite_active()) std::cout << "  satellite\n";
  else if (scene.battle_dialog_active())
    std::cout << "  dialog " << scene.battle_dialog_id() << " focus " << scene.battle_dialog_focus() << "\n";
  for (int i = 0; i < 50; ++i) {
    const ft::UnitRec& u = scene.state().units[size_t(i)];
    if (u[0] == 0) continue;
    std::cout << "  slot " << i << " id " << u[0] << " (" << ft::unit_x(u) << "," << ft::unit_y(u) << ") hp " << u[19]
              << "/" << u[18] << " st " << u[8] << " exp " << u[22] << " lv " << u[2] << " moved " << u[0x2E]
              << " acted " << u[0x30] << " dir " << u[3] << "\n";
  }
  std::cout << "turn " << scene.state().turn << " money " << scene.state().money << "\n";
  ft::Surface8 screen(640, 480, 0);
  scene.draw(screen);
  const ft::Palette& pal = scene.palette();
  std::vector<uint8_t> rgb(size_t(640) * 480 * 3);
  for (int yy = 0; yy < 480; ++yy)
    for (int xx = 0; xx < 640; ++xx) {
      const ft::Rgb col = pal[screen.at(xx, yy)];
      const size_t o = (size_t(yy) * 640 + xx) * 3;
      rgb[o] = col.r;
      rgb[o + 1] = col.g;
      rgb[o + 2] = col.b;
    }
  return write_bmp24(argv[5], 640, 480, rgb) ? 0 : 1;
}

int cmd_audio_info(int argc, char** argv) {
  if (argc < 4) return 2;
  ft::GameFS fs(argv[2]);
  ft::apply_import_overlays(fs);  // 가져온 폴더면 판본대로 (FT_IMPORT)
  ft::exetext::load(fs, ft::detect_game(fs) == ft::Game::FT2);  // 원본 글 (Ft.exe)
  if (const char* patch = std::getenv("FT_PATCH")) fs.add_overlay(patch);  // 음성 패치 등
  for (int i = 3; i < argc; ++i) {
    const std::string name = argv[i];
    auto data = fs.read(name);
    if (!data) {
      std::cout << name << " missing\n";
      continue;
    }
    long long sum = 0;
    long long frames = 0;
    int rate = 0, ch = 0;
    if (name.size() > 4 && (name.substr(name.size() - 4) == ".ogg" || name.substr(name.size() - 4) == ".OGG")) {
      auto s = ft::OggStream::open(std::move(*data));
      if (!s) {
        std::cout << name << " bad\n";
        continue;
      }
      rate = s->rate();
      ch = s->channels();
      std::vector<int16_t> buf(4096 * 2);
      for (int got; (got = s->read(buf.data(), 4096)) > 0;) {
        frames += got;
        for (int k = 0; k < got * ch; ++k) sum += buf[k];
      }
    } else {
      const ft::PcmSound p = ft::load_wav(*data);
      rate = p.rate;
      ch = p.channels;
      frames = static_cast<long long>(p.samples.size()) / ch;
      for (int16_t v : p.samples) sum += v;
    }
    std::cout << name << ' ' << rate << ' ' << ch << ' ' << frames << ' ' << sum << '\n';
  }
  return 0;
}

int cmd_event_audio(int argc, char** argv) {
  if (argc < 8) return 2;
  ft::GameFS fs(argv[2]);
  ft::apply_import_overlays(fs);  // 가져온 폴더면 판본대로 (FT_IMPORT)
  ft::exetext::load(fs, ft::detect_game(fs) == ft::Game::FT2);  // 원본 글 (Ft.exe)
  if (const char* patch = std::getenv("FT_PATCH")) fs.add_overlay(patch);  // 덧씌울 패치 폴더 (음성 패치 등)
  ft::FontLibrary fonts(argv[3]);
  ft::EventScene scene(fs, fonts);
  ft::Mixer mixer;
  ft::SoundSystem sound(fs, &mixer);
  scene.set_sound(&sound);
  if (const char* sp = std::getenv("FT_SAVE"))  // 세이브의 상태(유닛·변수·BGM)에서 그 라벨을 시작
    scene.load_game(ft::read_save(read_file(sp), ft::detect_game(fs)));
  if (!scene.start(std::atoi(argv[4]), argv[5])) return 1;
  const int seconds = std::atoi(argv[6]);
  // 16ms 프레임마다 장면을 갱신하고, 그 시간만큼 믹서 출력을 모은다 (16ms = 705.6프레임 → 누적 반올림)
  std::vector<int16_t> pcm;
  std::vector<int16_t> buf;
  uint32_t now = 1000;
  long long produced = 0;
  // FT_CLICK_MS: 클릭 대기에서 그만큼 기다렸다 클릭 (음성 패치 확인용, 기본 0 = 바로)
  const uint32_t click_ms = std::getenv("FT_CLICK_MS") ? static_cast<uint32_t>(std::atoi(std::getenv("FT_CLICK_MS"))) : 0;
  uint32_t wait_since = 0;
  for (; now < 1000u + static_cast<uint32_t>(seconds) * 1000u; now += 16) {
    scene.update(now, false);
    if (scene.vm().waiting_click()) {
      if (wait_since == 0) wait_since = now;
      if (now - wait_since >= click_ms) {
        scene.click();
        wait_since = 0;
      }
    }
    const long long want = static_cast<long long>(now - 1000 + 16) * ft::Mixer::kRate / 1000;
    const int n = static_cast<int>(want - produced);
    buf.resize(static_cast<size_t>(n) * 2);
    mixer.render(buf.data(), n);
    pcm.insert(pcm.end(), buf.begin(), buf.end());
    produced = want;
    if (std::getenv("FT_SFXLOG")) {  // 검증: 효과음 채널·음성 패치 채널의 시작·끝 시각 (ms)과 VM 위치
      static bool was[3] = {false, false, false};
      const bool on[3] = {mixer.sfx_playing(), mixer.voice_playing(ft::SoundSystem::kPatchVoice), mixer.bgm_playing()};
      static const char* const kName[3] = {"sfx ", "voice ", "bgm "};
      for (int k = 0; k < 3; ++k) {
        if (on[k] != was[k])
          std::cout << kName[k] << (on[k] ? "on" : "off") << " " << (now - 1000) << " pc "
                    << scene.vm().pc() << "\n";
        was[k] = on[k];
      }
    }
  }
  std::ofstream f(argv[7], std::ios::binary);
  const uint32_t bytes = static_cast<uint32_t>(pcm.size() * 2);
  f.write("RIFF", 4);
  write_u32(f, 36 + bytes);
  f.write("WAVEfmt ", 8);
  write_u32(f, 16);
  write_u16(f, 1);
  write_u16(f, 2);
  write_u32(f, ft::Mixer::kRate);
  write_u32(f, ft::Mixer::kRate * 4);
  write_u16(f, 4);
  write_u16(f, 16);
  f.write("data", 4);
  write_u32(f, bytes);
  f.write(reinterpret_cast<const char*>(pcm.data()), bytes);
  for (const auto& l : scene.log()) std::cout << "  " << l << "\n";
  return f ? 0 : 1;
}

// 한 줄에 한 시험. 출력도 한 줄.
//   rng s1 s2 s3 m...                     → 값... s1 s2 s3
//   level s1 s2 s3 u[62]                  → u[62] s1 s2 s3
//   level2 s1 s2 s3 p2 u[62]              → u[62] s1 s2 s3 (p2 = 0이면 난수 없음, 마법 습득 포함)
//   phys s1 s2 s3 ax ay h_att h_def att[62] dfn[62] → damage crit status dfn[62] s1 s2 s3
//   magic id att[62] dfn[62]              → damage dfn[62]
int cmd_rules_batch(int argc, char** argv) {
  if (argc < 4) return 2;
  ft::GameFS fs(argv[2]);
  ft::apply_import_overlays(fs);  // 가져온 폴더면 판본대로 (FT_IMPORT)
  ft::exetext::load(fs, ft::detect_game(fs) == ft::Game::FT2);  // 원본 글 (Ft.exe)
  if (const char* patch = std::getenv("FT_PATCH")) fs.add_overlay(patch);  // 음성 패치 등
  const ft::GameTables t = ft::GameTables::load(fs);
  std::ifstream in(argv[3]);
  std::string kind;
  auto read_unit = [&](ft::UnitRec& u) {
    for (auto& v : u) {
      int x;
      in >> x;
      v = static_cast<int16_t>(x);
    }
  };
  auto put_unit = [](const ft::UnitRec& u) {
    for (int16_t v : u) std::cout << ' ' << v;
  };
  auto put_state = [](const ft::Rng& r) {
    for (int32_t v : r.state()) std::cout << ' ' << v;
  };
  while (in >> kind) {
    if (kind == "rng") {
      int a, b, c, n;
      in >> a >> b >> c >> n;
      ft::Rng r(a, b, c);
      std::cout << "rng";
      for (int i = 0; i < n; ++i) {
        int m;
        in >> m;
        std::cout << ' ' << r.next(m);
      }
      put_state(r);
    } else if (kind == "level") {
      int a, b, c;
      in >> a >> b >> c;
      ft::Rng r(a, b, c);
      ft::UnitRec u{};
      read_unit(u);
      ft::level_up(u, t.races.at(static_cast<size_t>(u[ft::uf::kRace])), &r);
      std::cout << "level";
      put_unit(u);
      put_state(r);
    } else if (kind == "level2") {  // FUN_0043f433(u, p2, 0) 전체: 능력치 + 아군 마법 습득
      int a, b, c, p2;
      in >> a >> b >> c >> p2;
      ft::Rng r(a, b, c);
      ft::UnitRec u{};
      read_unit(u);
      ft::level_up(u, t.races.at(static_cast<size_t>(u[ft::uf::kRace])), p2 ? &r : nullptr);
      ft::learn_magic(u, t, ft::Game::FT1);
      std::cout << "level2";
      put_unit(u);
      put_state(r);
    } else if (kind == "phys") {
      int a, b, c, ax, ay, ha, hd;
      in >> a >> b >> c >> ax >> ay >> ha >> hd;
      ft::Rng r(a, b, c);
      ft::UnitRec att{}, dfn{};
      read_unit(att);
      read_unit(dfn);
      const ft::AttackResult res = ft::physical_attack(att, dfn, ax, ay, t, r, ha, hd);
      std::cout << "phys " << res.damage << ' ' << (res.hit && res.critical ? 1 : 0) << ' ' << res.status;
      put_unit(dfn);
      put_state(r);
    } else if (kind == "calc") {
      int a, b, c, param, ax, ay, ha, hd, slot, same, first, flash, status;
      in >> a >> b >> c >> param >> ax >> ay >> ha >> hd >> slot >> same >> first >> flash >> status;
      ft::Rng r(a, b, c);
      ft::UnitRec att{}, dfn{};
      read_unit(att);
      read_unit(dfn);
      ft::CalcEntry e;
      e.ax = ax;
      e.ay = ay;
      e.flash = flash;
      e.status = status;
      ft::battle_calc(att, same ? att : dfn, e, param, t, r, ha, hd, slot, first);
      std::cout << "calc " << e.hit << ' ' << e.flash << ' ' << e.result << ' ' << e.status;
      put_unit(att);
      put_unit(same ? att : dfn);
      put_state(r);
    } else if (kind == "magic") {
      int id;
      in >> id;
      ft::UnitRec att{}, dfn{};
      read_unit(att);
      read_unit(dfn);
      const int dmg = ft::magic_attack(att, dfn, id, t);
      std::cout << "magic " << dmg;
      put_unit(dfn);
    } else {
      std::cerr << "unknown " << kind << "\n";
      return 1;
    }
    std::cout << '\n';
  }
  return 0;
}

int cmd_walk_trace(int argc, char** argv) {
  if (argc < 8) return 2;
  ft::GameFS fs(argv[2]);
  ft::apply_import_overlays(fs);  // 가져온 폴더면 판본대로 (FT_IMPORT)
  ft::exetext::load(fs, ft::detect_game(fs) == ft::Game::FT2);  // 원본 글 (Ft.exe)
  if (const char* patch = std::getenv("FT_PATCH")) fs.add_overlay(patch);  // 음성 패치 등
  ft::FontLibrary fonts(argv[3]);
  ft::EventScene scene(fs, fonts);
  if (!scene.start(std::atoi(argv[4]), argv[5])) return 1;
  const int id = std::atoi(argv[6]);
  const uint32_t end = 1000 + static_cast<uint32_t>(std::atoi(argv[7]));
  for (uint32_t now = 1000; now < end; now += 16) {
    scene.update(now, false);
    if (scene.vm().waiting_click()) scene.click();
    // id 0 = 모든 유닛 (출력 앞에 유닛 번호)
    const std::vector<int> ids = id == 0 ? scene.unit_ids() : std::vector<int>{id};
    for (int uid : ids) {
      int x, y, pose;
      bool walking;
      if (id == 0) std::cout << uid << ' ';
      if (scene.unit_draw_pos(uid, x, y, pose, walking)) {
        std::cout << now << ' ' << x << ' ' << y << ' ' << pose << ' ' << (walking ? 1 : 0);
        int shx, shy, shd;
        if (scene.shadow_draw_pos(uid, shx, shy, shd)) std::cout << " shadow " << shx << ' ' << shy << ' ' << shd;
        std::cout << '\n';
      } else {
        std::cout << now << " - - - -\n";
      }
    }
  }
  return 0;
}

ft::Bytes read_file(const char* path) {
  std::ifstream f(path, std::ios::binary);
  if (!f) throw ft::FormatError(std::string("파일 없음: ") + path);
  return ft::Bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

ft::Game game_arg(const char* s) { return std::strcmp(s, "ft2") == 0 ? ft::Game::FT2 : ft::Game::FT1; }

int cmd_save_dump(int argc, char** argv) {
  if (argc < 4) return 2;
  ft::SaveTime t{};
  const ft::GameState s = ft::read_save(read_file(argv[3]), game_arg(argv[2]), &t);
  std::cout << "event " << s.event_no << " turn " << s.turn << " bgm " << s.bgm << " money " << s.money << "\n";
  std::cout << "time";
  for (auto v : t) std::cout << ' ' << v;
  std::cout << "\nvars";
  for (auto v : s.vars) std::cout << ' ' << v;
  std::cout << "\ninventory";
  for (auto v : s.inventory) std::cout << ' ' << v;
  std::cout << "\nepisode " << s.episode.size() << " objective " << s.objective.size() << "\n";
  std::cout << "town " << s.town.highlight << ' ' << s.town.evening << ' ' << s.town.flag_c72c << ' ' << s.town.night;
  for (auto v : s.town.menu) std::cout << ' ' << v;
  std::cout << "\n";
  for (size_t i = 0; i < s.units.size(); ++i) {
    std::cout << "unit " << i;
    for (auto w : s.units[i]) std::cout << ' ' << w;
    std::cout << "\n";
  }
  return 0;
}

int cmd_save_roundtrip(int argc, char** argv) {
  if (argc < 4) return 2;
  const ft::Bytes in = read_file(argv[3]);
  ft::SaveTime t{};
  const ft::GameState s = ft::read_save(in, game_arg(argv[2]), &t);
  const ft::Bytes out = ft::write_save(s, t);
  for (size_t i = 0; i < in.size() && i < out.size(); ++i) {
    if (in[i] != out[i]) {
      std::cout << "diff at " << i << "\n";
      return 1;
    }
  }
  std::cout << (in.size() == out.size() ? "same\n" : "size differs\n");
  return in.size() == out.size() ? 0 : 1;
}

int cmd_sprite_batch(int argc, char** argv) {
  if (argc < 5) return 2;
  ft::GameFS fs(argv[2]);
  ft::apply_import_overlays(fs);  // 가져온 폴더면 판본대로 (FT_IMPORT)
  ft::exetext::load(fs, ft::detect_game(fs) == ft::Game::FT2);  // 원본 글 (Ft.exe)
  if (const char* patch = std::getenv("FT_PATCH")) fs.add_overlay(patch);  // 음성 패치 등
  ft::FontLibrary fonts(argv[3]);
  ft::EventScene scene(fs, fonts);
  std::ifstream in(argv[4]);
  int map_no = 0, mode = 0;
  while (in >> map_no >> mode) {
    ft::UnitRec r{};
    for (auto& w : r) {
      int v = 0;
      in >> v;
      w = static_cast<int16_t>(v);
    }
    std::cout << scene.debug_sprite(r, map_no, mode == 4) << "\n";
  }
  return 0;
}

int cmd_battle_batch(int argc, char** argv) {
  if (argc < 4) return 2;
  ft::GameFS fs(argv[2]);
  ft::apply_import_overlays(fs);  // 가져온 폴더면 판본대로 (FT_IMPORT)
  ft::exetext::load(fs, ft::detect_game(fs) == ft::Game::FT2);  // 원본 글 (Ft.exe)
  if (const char* patch = std::getenv("FT_PATCH")) fs.add_overlay(patch);  // 음성 패치 등
  const ft::GameTables tables = ft::GameTables::load(fs);
  ft::GameState gs;
  gs.game = ft::detect_game(fs);
  std::array<ft::UnitRec, ft::BattleMap::kUnits>& units = gs.units;
  std::unique_ptr<ft::MapData> map;
  std::unique_ptr<ft::BattleMap> bm;
  std::vector<int> last_path;
  std::ifstream in(argv[3]);
  std::string cmd;
  while (in >> cmd) {
    if (cmd == "map") {
      std::string name;
      in >> name;
      map = std::make_unique<ft::MapData>(ft::MapData::parse(fs.read_required("map/" + name + ".map")));
      bm = std::make_unique<ft::BattleMap>(*map, tables, units);
      bm->game = gs.game;
      last_path.clear();
      // 검증용 스프라이트 높이: 레코드 +0x70(워드 0x38)에 둔 핸들에서 (compare_battle.py와 같은 식)
      bm->sprite_height = [&units](int slot) {
        const int hnd = static_cast<uint16_t>(units[static_cast<size_t>(slot)][0x38]);
        return hnd ? (hnd * 37) % 50 + 20 : 0;
      };
    } else if (cmd == "clear") {
      units = {};
    } else if (cmd == "unit") {
      int slot = 0;
      in >> slot;
      for (auto& w : units[static_cast<size_t>(slot)]) {
        int v = 0;
        in >> v;
        w = static_cast<int16_t>(v);
      }
    } else if (cmd == "reset") {
      bm->clear();
    } else if (cmd == "build") {
      int slot = 0, param = 0;
      in >> slot >> param;
      std::cout << "build " << bm->build(slot, param);
      for (int dy = -10; dy <= 10; ++dy)
        for (int dx = -10; dx <= 10; ++dx) {
          const ft::RangeCell* g = bm->at(dx, dy);
          if (g->move || g->mark) std::cout << " " << dx << "," << dy << "," << g->move << "," << g->mark;
        }
      std::cout << "\n";
    } else if (cmd == "exec") {
      int param = 0, a = 0, b = 0, c = 0;
      in >> param >> a >> b >> c;
      ft::Rng rng(a, b, c);
      const ft::ActionOutcome o = bm->execute(param, last_path, rng);
      std::cout << "exec " << o.charge;
      for (const auto& e : bm->targets())
        std::cout << " " << e.slot << ":" << e.hit << "," << e.flash << "," << e.result << "," << e.status;
      const auto st = rng.state();
      std::cout << " rng " << st[0] << "," << st[1] << "," << st[2] << " units";
      for (int i = 0; i < ft::BattleMap::kUnits; ++i) {
        if (units[static_cast<size_t>(i)][0] == 0) continue;
        std::cout << " " << i << ":";
        for (int w = 0; w < 62; ++w) std::cout << units[static_cast<size_t>(i)][static_cast<size_t>(w)] << (w < 61 ? "," : "");
      }
      std::cout << "\n";
    } else if (cmd == "path") {
      int x = 0, y = 0;
      in >> x >> y;
      std::cout << "path";
      last_path = bm->path(x, y);
      for (int d : last_path) std::cout << " " << d;
      std::cout << "\n";
    } else if (cmd == "select") {
      int x = 0, y = 0, param = 0;
      in >> x >> y >> param;
      const int n = bm->select_targets(x, y, param);
      std::cout << "select " << n << " dir " << units[static_cast<size_t>(bm->acting_slot())][ft::uf::kDir] << " fx "
                << bm->effect_x() << "," << bm->effect_y();
      for (const auto& e : bm->targets()) std::cout << " " << e.slot << "," << e.ax << "," << e.ay;
      std::cout << " marks";
      for (int dy = -10; dy <= 10; ++dy)
        for (int dx = -10; dx <= 10; ++dx) {
          const ft::RangeCell* g = bm->at(dx, dy);
          if (g && (g->move || g->mark)) std::cout << " " << dx << "," << dy << "," << g->move << "," << g->mark;
        }
      std::cout << "\n";
    } else if (cmd == "ai") {
      int slot = 0;
      in >> slot;
      int x = 0, y = 0;
      bm->ai_decide(slot, x, y);
      std::cout << "ai " << x << "," << y;
      for (int dx = -10; dx <= 10; ++dx)
        for (int dy = -10; dy <= 10; ++dy) {
          const ft::AiCell& c = bm->ai_cell(dx, dy);
          if (c.move || c.attack || c.magic || c.magic_id || c.attack_idx)
            std::cout << " " << dx << "," << dy << ":" << c.move << "," << c.attack << "," << c.magic << ","
                      << c.magic_id << "," << c.attack_idx << "," << c.mx << "," << c.my;
        }
      std::cout << " list";
      for (const auto& a : bm->ai_attacks()) std::cout << " " << a.slot << "," << a.x << "," << a.y << "," << a.score;
      std::cout << "\n";
    } else if (cmd == "enemyturn" || cmd == "status") {
      int a = 0, b = 0, c = 0, allies = 0;
      in >> a >> b >> c;
      if (cmd == "status") in >> allies;
      ft::Rng rng(a, b, c);
      std::cout << cmd;
      if (cmd == "enemyturn") {
        bm->begin_enemy_turn();
        for (int i = 0; i < 2000 && bm->enemy_step(rng, nullptr) != 2; ++i) {
        }
        last_path.clear();
      } else {
        bm->begin_status(allies != 0);
        for (int i = 0; i < 200; ++i) {
          const bool done = bm->status_step(rng);
          if (done) break;
          if (!bm->targets().empty()) std::cout << " " << bm->targets()[0].slot << ":" << bm->targets()[0].result;
        }
      }
      const auto st = rng.state();
      std::cout << " rng " << st[0] << "," << st[1] << "," << st[2] << " units";
      for (int i = 0; i < ft::BattleMap::kUnits; ++i) {
        if (units[static_cast<size_t>(i)][0] == 0) continue;
        std::cout << " " << i << ":";
        for (int w = 0; w < 62; ++w) std::cout << units[static_cast<size_t>(i)][static_cast<size_t>(w)] << (w < 61 ? "," : "");
      }
      std::cout << "\n";
    } else if (cmd == "pickup") {
      int slot = 0;
      in >> slot;
      bm->pickup(
          slot,
          [&gs](int g) {
            int64_t v = static_cast<int64_t>(gs.money) + g;
            if (v > 999998) v = 999999;
            if (v < 1) v = 0;
            gs.money = static_cast<int32_t>(v);
          },
          [&](int who, int item) {
            return ft::give_item_to(gs, tables, units[static_cast<size_t>(who)], item, 1);
          });
      std::cout << "pickup money " << gs.money << " inv";
      for (size_t i = 0; i < 160; i += 2)
        if (gs.inventory[i] || gs.inventory[i + 1]) std::cout << " " << gs.inventory[i] << "x" << gs.inventory[i + 1];
      std::cout << " units";
      for (int i = 0; i < ft::BattleMap::kUnits; ++i) {
        if (units[static_cast<size_t>(i)][0] == 0) continue;
        std::cout << " " << i << ":";
        for (int w = 0; w < 62; ++w) std::cout << units[static_cast<size_t>(i)][static_cast<size_t>(w)] << (w < 61 ? "," : "");
      }
      std::cout << "\n";
    } else if (cmd == "resolve") {
      int a = 0, b = 0, c = 0;
      in >> a >> b >> c;
      ft::Rng rng(a, b, c);
      ft::ResolveOutcome o = bm->resolve(rng, bm->game);
      std::cout << "resolve";
      if (bm->game == ft::Game::FT2) {  // 원본이 시도하는 순서 그대로 (단계 4 라벨, levelup, GAMEOVER, COMPLETE)
        for (const auto& l : o.labels) {
          if (l == "COMPLETE") continue;
          for (size_t p = 0, q; p <= l.size(); p = q + 1) {
            q = l.find('|', p);
            if (q == std::string::npos) q = l.size();
            std::cout << " " << l.substr(p, q - p);
          }
        }
        if (!o.levelup_label.empty()) std::cout << " " << o.levelup_label;
        if (o.game_over) std::cout << " GAMEOVER";
        if (!o.labels.empty() && o.labels.back() == "COMPLETE") std::cout << " COMPLETE";
      }
      for (const auto& l : (bm->game == ft::Game::FT2 ? std::vector<std::string>{} : o.labels)) {
        if (l == "COMPLETE" && o.game_over) std::cout << " GAMEOVER";
        std::cout << " " << l;
      }
      if (bm->game == ft::Game::FT1 && o.game_over && (o.labels.empty() || o.labels.back() != "COMPLETE"))
        std::cout << " GAMEOVER";
      const auto st = rng.state();
      std::cout << " rng " << st[0] << "," << st[1] << "," << st[2] << " units";
      for (int i = 0; i < ft::BattleMap::kUnits; ++i) {
        if (units[static_cast<size_t>(i)][0] == 0) continue;
        std::cout << " " << i << ":";
        for (int w = 0; w < 62; ++w) std::cout << units[static_cast<size_t>(i)][static_cast<size_t>(w)] << (w < 61 ? "," : "");
      }
      std::cout << "\n";
    } else if (cmd == "bow") {
      int sx = 0, sy = 0, tgt = 0;
      in >> sx >> sy >> tgt;
      std::cout << "bow " << bm->bow_target(sx, sy, tgt) << "\n";
    } else if (cmd == "cursor") {
      int x = 0, y = 0;
      in >> x >> y;
      std::cout << "cursor " << static_cast<int>(bm->cursor(x, y)) << "\n";
    }
  }
  return 0;
}

int cmd_battle_sim(int argc, char** argv) {
  if (argc < 6) return 2;
  ft::GameFS fs(argv[2]);
  ft::apply_import_overlays(fs);  // 가져온 폴더면 판본대로 (FT_IMPORT)
  ft::exetext::load(fs, ft::detect_game(fs) == ft::Game::FT2);  // 원본 글 (Ft.exe)
  if (const char* patch = std::getenv("FT_PATCH")) fs.add_overlay(patch);  // 음성 패치 등
  const ft::GameTables tables = ft::GameTables::load(fs);
  ft::SaveTime tm{};
  const ft::Game game = ft::detect_game(fs);
  ft::GameState gs = ft::read_save(read_file(argv[3]), game, &tm);
  const ft::MapData map = ft::MapData::parse(fs.read_required(std::string("map/") + argv[4] + ".map"));
  ft::BattleMap bm(map, tables, gs.units);
  bm.game = game;
  ft::Rng rng;
  ft::BattleHooks hooks;
  hooks.has_label = [](const std::string&) { return false; };
  hooks.run_event = [](int ev, const std::string& label) { std::cout << "  event " << ev << " " << label << "\n"; };
  hooks.save = [](int slot) { std::cout << "  save " << slot << "\n"; };
  hooks.turn_banner = [](int t) { std::cout << "  banner turn " << t << "\n"; };
  ft::BattleTurn bt(bm, gs, tables, rng, game, hooks);
  const auto summary = [&]() {
    for (int i = 0; i < 50; ++i) {
      const ft::UnitRec& u = gs.units[static_cast<size_t>(i)];
      if (u[0] == 0) continue;
      std::cout << "  unit " << i << " id " << u[0] << " ai " << u[9] << " (" << ft::unit_x(u) << "," << ft::unit_y(u)
                << ") hp " << u[19] << "/" << u[18] << " st " << u[8] << " dir " << u[3] << "\n";
    }
  };
  summary();
  const int rounds = std::atoi(argv[5]);
  for (int r = 0; r < rounds && !bt.game_over(); ++r) {
    std::cout << "round " << r + 1 << "\n";
    bt.end_player_turn();
    summary();
  }
  std::cout << "turn " << gs.turn << " money " << gs.money << "\n";
  return 0;
}

int cmd_new_game(int argc, char** argv) {
  if (argc < 6) return 2;
  ft::GameFS fs(argv[2]);
  ft::apply_import_overlays(fs);  // 가져온 폴더면 판본대로 (FT_IMPORT)
  ft::exetext::load(fs, ft::detect_game(fs) == ft::Game::FT2);  // 원본 글 (Ft.exe)
  if (const char* patch = std::getenv("FT_PATCH")) fs.add_overlay(patch);  // 음성 패치 등
  ft::FontLibrary fonts(argv[3]);
  ft::EventScene scene(fs, fonts);
  const int want = std::atoi(argv[4]);
  const uint32_t max_ms = (argc > 6 ? static_cast<uint32_t>(std::atoi(argv[6])) : 3600) * 1000u;
  bool saved = false;
  scene.on_save = [&](int slot, const ft::GameState& st) {
    std::cout << "save " << slot << " event " << st.event_no << " turn " << st.turn << "\n";
    if (slot != want || saved) return true;
    const ft::Bytes b = ft::write_save(st, ft::SaveTime{});
    std::ofstream f(argv[5], std::ios::binary);
    f.write(reinterpret_cast<const char*>(b.data()), static_cast<std::streamsize>(b.size()));
    saved = true;
    return true;
  };
  if (!scene.new_game()) {
    std::cerr << "new game failed\n";
    return 1;
  }
  // FT_TOWN=outfield,inn,…: 마을 화면이 올 때마다 차례로 고를 라벨
  std::vector<std::string> towns;
  if (const char* t = std::getenv("FT_TOWN")) {
    std::string cur;
    for (const char* p = t;; ++p) {
      if (*p == ',' || *p == 0) {
        if (!cur.empty()) towns.push_back(cur);
        cur.clear();
        if (!*p) break;
      } else {
        cur += *p;
      }
    }
  }
  size_t town = 0;
  uint32_t now = 1000;
  for (; now < max_ms && !saved; now += 16) {
    scene.update(now, false);
    if (scene.vm().waiting_click() || scene.banner_waiting()) scene.click();
    if (scene.ui_modal_active()) {  // FT2 특수 08 예/아니오 (FT_YESNO, 기본 예), 09 경험치 배분은 결정
      int id = scene.battle_dialog_id() == 162 ? 1 : 6;
      if (scene.battle_dialog_id() == 0 && std::getenv("FT_YESNO")) id = std::atoi(std::getenv("FT_YESNO"));
      scene.battle_dialog_button(id);
    }
    if (scene.vm().state() != ft::EventVM::State::Running) {
      std::cout << "event " << scene.state().event_no << " ended op " << scene.vm().end_op() << " next "
                << int(scene.next()) << "\n";
      if (scene.next() == ft::EventScene::Next::NextStage) {
        if (!scene.start_next_stage()) break;
      } else if (scene.next() == ft::EventScene::Next::Town && town < towns.size()) {
        std::cout << "town " << towns[town] << "\n";
        if (!scene.town_choose(towns[town++])) break;
      } else {
        break;
      }
    }
  }
  for (const auto& l : scene.log()) std::cout << "  " << l << "\n";
  std::cout << "event " << scene.state().event_no << " pc " << scene.vm().pc() << " state " << int(scene.vm().state())
            << " time " << now << "\n";
  std::cout << (saved ? "saved\n" : "not saved\n");
  return saved ? 0 : 1;
}

// fttool import <묶음 폴더> <out_dir> [ft1|ft2]
int cmd_import(int argc, char** argv) {
  if (argc < 4) {
    std::cerr << "usage: fttool import <bundle_dir> <out_dir> [ft1|ft2]\n";
    return 2;
  }
  const auto b = ft::find_bundle(std::filesystem::u8path(argv[2]));
  if (!b) {
    std::cerr << "묶음 폴더에서 image.img / *.cue / bin을 찾지 못함\n";
    return 1;
  }
  int game = 0;
  if (argc >= 5) game = std::strcmp(argv[4], "ft2") == 0 ? 2 : 1;
  auto img = ft::open_file_source(b->image);
  auto bin = ft::open_file_source(b->bin);
  std::ifstream cf(b->cue);
  const std::string cue((std::istreambuf_iterator<char>(cf)), std::istreambuf_iterator<char>());
  if (!img || !bin) {
    std::cerr << "파일을 열지 못함\n";
    return 1;
  }
  int last = -1;
  const ft::ImportResult r = ft::import_bundle(*img, *bin, cue, std::filesystem::u8path(argv[3]), game,
                                               [&](uint64_t done, uint64_t total) {
                                                 const int pct = static_cast<int>(done * 10 / (total ? total : 1));
                                                 if (pct != last) {
                                                   last = pct;
                                                   std::cerr << pct * 10 << "%\n";
                                                 }
                                                 return true;
                                               });
  std::cout << "version " << r.version->name << " game " << r.version->game << " files " << r.files << " bytes "
            << r.bytes << "\n";
  return 0;
}

// fttool import-check <dir>
int cmd_import_check(int argc, char** argv) {
  if (argc < 3) {
    std::cerr << "usage: fttool import-check <dir>\n";
    return 2;
  }
  std::string why;
  const ft::ImportVersion* v = ft::check_imported(std::filesystem::u8path(argv[2]), &why);
  if (!v) {
    std::cout << "bad " << why << "\n";
    return 1;
  }
  std::cout << "ok " << v->name << "\n";
  return 0;
}

// fttool import-zip <data.zip> <out_dir>
int cmd_import_zip(int argc, char** argv) {
  if (argc < 4) {
    std::cerr << "usage: fttool import-zip <data.zip> <out_dir>\n";
    return 2;
  }
  auto src = ft::open_file_source(std::filesystem::u8path(argv[2]));
  if (!src) {
    std::cerr << "ZIP을 열지 못함\n";
    return 1;
  }
  ft::extract_store_zip(*src, std::filesystem::u8path(argv[3]));
  std::string why;
  const ft::ImportVersion* v = ft::check_imported(std::filesystem::u8path(argv[3]), &why);
  std::cout << (v ? std::string("ok ") + v->name : "bad " + why) << "\n";
  return v ? 0 : 1;
}

// fttool import-picked <picked_dir> <out_dir> <ft1|ft2>: 앱에서 폴더를 고른 것처럼 (안드로이드 가져오기 화면과 같은 코드)
// 폴더 안 파일 목록으로 묶음·꺼낸 폴더·ZIP을 가려 가져온다. 출력: "kind <bundle|folder|zip|none>" 다음 "ok <판본>",
// 고른 곳에 글꼴 파일(gulim.ttc·batang.ttc)이 있으면 "fonts made" 또는 "fonts kept|failed <알림>"
int cmd_import_picked(int argc, char** argv) {
  if (argc < 5) {
    std::cerr << "usage: fttool import-picked <picked_dir> <out_dir> <ft1|ft2>\n";
    return 2;
  }
  const std::filesystem::path dir = std::filesystem::u8path(argv[2]);
  std::vector<ft::PickedFile> files;
  std::error_code ec;
  for (auto it = std::filesystem::recursive_directory_iterator(dir, ec); it != std::filesystem::recursive_directory_iterator();
       it.increment(ec)) {
    if (!it->is_regular_file()) continue;
    const std::filesystem::path p = it->path();
    files.push_back({std::filesystem::relative(p, dir).generic_u8string(), std::filesystem::file_size(p),
                     [p] { return ft::open_file_source(p); }});
  }
  const char* kinds[] = {"none", "bundle", "folder", "zip"};
  std::cout << "kind " << kinds[static_cast<int>(ft::classify_picked(files))] << "\n";
  try {
    const int game = std::strcmp(argv[4], "ft2") == 0 ? 2 : 1;
    const ft::ImportResult r = ft::import_picked(files, std::filesystem::u8path(argv[3]), game);
    std::cout << "ok " << (r.version ? r.version->name : "?") << "\n";
    const auto f = ft::fontgen::make_fonts_picked(files, std::filesystem::u8path(argv[3]),
                                                  game == 2 ? ft::Game::FT2 : ft::Game::FT1);
    if (f.found) std::cout << "fonts " << (f.made ? "made" : f.message.rfind("PC", 0) == 0 ? "kept " + f.message : "failed " + f.message) << "\n";
    return 0;
  } catch (const std::exception& e) {
    std::cout << "error " << e.what() << "\n";
    return 1;
  }
}

// fttool render-import <fonts_dir> <ft1|ft2> <main|info|working|error> <out.bmp> [x,y...]
// 공개판 가져오기 화면을 그린다. x,y를 주면 차례로 누른 뒤 (선택 상자), 누른 결과를 "action N"으로 출력
int cmd_render_import(int argc, char** argv) {
  if (argc < 6) {
    std::cerr << "usage: fttool render-import <fonts_dir> <ft1|ft2> <main|info|working|error> <out.bmp> [x,y...]\n";
    return 2;
  }
  ft::FontLibrary fonts(argv[2]);
  ft::ImportScreen ui(std::strcmp(argv[3], "ft2") == 0 ? 2 : 1, "1.0.1");
  const std::string page = argv[4];
  if (page == "info") ui.page = ft::ImportScreen::Page::Info;
  if (page == "working") {
    ui.page = ft::ImportScreen::Page::Working;
    ui.status = "이미지 묶음에서 꺼내는 중… (파일 1234개)";
    ui.progress = 0.42;
  }
  if (page == "error") {
    ui.message = "가져오지 못했습니다: 다른 게임의 데이터 (FT2_Win95_260819: FT2). 이 앱은 Farland Tactics용입니다.";
    ui.message_error = true;
  }
  for (int i = 6; i < argc; ++i) {
    int x = 0, y = 0;
    if (std::sscanf(argv[i], "%d,%d", &x, &y) == 2)
      std::printf("action %d\n", static_cast<int>(ui.click(x, y)));
  }
  std::printf("voice %d hard %d\n", ui.options.voice ? 1 : 0, ui.options.hard ? 1 : 0);
  ft::Surface8 s(640, 480);
  ui.draw(s, fonts);
  const ft::Palette pal = ft::ImportScreen::palette();
  std::vector<uint8_t> rgb(640 * 480 * 3);
  for (int y = 0; y < 480; ++y)
    for (int x = 0; x < 640; ++x) {
      const ft::Rgb c = pal[s.at(x, y)];
      uint8_t* o = &rgb[(static_cast<size_t>(y) * 640 + x) * 3];
      o[0] = c.r;
      o[1] = c.g;
      o[2] = c.b;
    }
  return write_bmp24(argv[5], 640, 480, rgb) ? 0 : 1;
}

// fttool exe-dump <game_dir> [top:cmd...]
// D id 제목 스타일 x y w h 글꼴 pt / C id 클래스 스타일 글 x y w h / M top:cmd[:p] 글 (글은 16진수, 없으면 -)
int cmd_exe_dump(int argc, char** argv) {
  if (argc < 3) {
    std::cerr << "usage: fttool exe-dump <game_dir> [top:cmd...]\n";
    return 2;
  }
  ft::GameFS fs(argv[2]);
  const bool ft2 = ft::detect_game(fs) == ft::Game::FT2;
  if (!ft::exetext::load(fs, ft2)) {
    std::cerr << "Ft.exe not loaded\n";
    return 1;
  }
  ft::w32::select_dialog_templates(ft2);
  auto hex = [](const char* t) {
    std::string o;
    char b[4];
    for (const unsigned char* q = reinterpret_cast<const unsigned char*>(t ? t : ""); *q; ++q) {
      std::snprintf(b, sizeof b, "%02X", *q);
      o += b;
    }
    return o.empty() ? std::string("-") : o;
  };
  for (int id = 100; id < 200; ++id) {
    const ft::w32::DialogTemplate* t = ft::w32::find_dialog_template(id);
    if (!t) continue;
    std::printf("D %d %s %08X %d %d %d %d %s %d\n", t->id, hex(t->title).c_str(), t->style, t->x, t->y, t->w, t->h,
                hex(t->font).c_str(), t->font_pt);
    for (int i = 0; i < t->n; ++i) {
      const ft::w32::DialogControl& c = t->ctrls[i];
      std::printf("C %d %s %08X %s %d %d %d %d\n", c.id, c.cls, c.style, hex(c.text).c_str(), c.x, c.y, c.w, c.h);
    }
  }
  for (int i = 3; i < argc; ++i) {
    int top = 0, cmd = 0;
    if (std::sscanf(argv[i], "%d:%d", &top, &cmd) != 2) continue;
    // top:cmd:p = 그 항목이 든 팝업의 글
    const bool popup = std::strstr(argv[i], ":p") != nullptr;
    const std::string t = popup ? ft::exetext::menu_popup(top, cmd) : ft::exetext::menu_item(top, cmd);
    std::printf("M %s %s\n", argv[i], hex(t.c_str()).c_str());
  }
  return ft::exetext::misses() ? 1 : 0;
}

// fttool fs-which <game_dir> <rel...>
int cmd_fs_which(int argc, char** argv) {
  if (argc < 4) {
    std::cerr << "usage: fttool fs-which <game_dir> <rel...>\n";
    return 2;
  }
  ft::GameFS fs(argv[2]);
  ft::apply_import_overlays(fs);
  if (const char* patch = std::getenv("FT_PATCH")) fs.add_overlay(patch);
  for (int i = 3; i < argc; ++i) {
    const auto p = fs.locate(argv[i]);
    std::cout << argv[i] << " " << (p ? p->generic_u8string() : std::string("-")) << "\n";
  }
  return 0;
}

// fttool font-gen <game_dir> <ft1|ft2> <out_dir> [name_size...]: 이름을 주면 그 글꼴만 (fonts.txt 없이)
int cmd_font_gen(int argc, char** argv) {
  if (argc < 5) {
    std::cerr << "usage: fttool font-gen <game_dir> <ft1|ft2> <out_dir> [name_size...]\n";
    return 2;
  }
  const ft::Game game = std::strcmp(argv[3], "ft2") == 0 ? ft::Game::FT2 : ft::Game::FT1;
#ifdef _WIN32
  const std::filesystem::path out = std::filesystem::u8path(argv[4]);
  if (argc == 5) {
    ft::fontgen::make_fonts(std::filesystem::u8path(argv[2]), game, out);
    std::cout << "ok\n";
    return 0;
  }
  const auto codes = ft::fontgen::charset(std::filesystem::u8path(argv[2]), game);
  std::filesystem::create_directories(out);
  for (int i = 5; i < argc; ++i) {
    bool found = false;
    for (const auto& j : ft::fontgen::jobs(game)) {
      if (j.name + "_" + std::to_string(j.size) != argv[i]) continue;
      const ft::Bytes data = ft::fontgen::build(j, codes);
      std::ofstream o(out / (std::string(argv[i]) + ".ftf"), std::ios::binary);
      o.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
      found = true;
      break;
    }
    if (!found) throw ft::FormatError(std::string("모르는 글꼴: ") + argv[i]);
  }
  std::cout << "ok\n";
  return 0;
#else
  (void)game;
  std::cerr << "Windows 전용\n";
  return 1;
#endif
}

// fttool font-gen-ttf <game_dir> <ft1|ft2> <out_dir> <글꼴 파일...> [-- name_size...]: 이름을 주면 그 글꼴만 (fonts.txt 없이)
int cmd_font_gen_ttf(int argc, char** argv) {
  if (argc < 6) {
    std::cerr << "usage: fttool font-gen-ttf <game_dir> <ft1|ft2> <out_dir> <font files...> [-- name_size...]\n";
    return 2;
  }
  const ft::Game game = std::strcmp(argv[3], "ft2") == 0 ? ft::Game::FT2 : ft::Game::FT1;
  const std::filesystem::path out = std::filesystem::u8path(argv[4]);
  std::vector<ft::fontgen::FontFile> files;
  int i = 5;
  for (; i < argc && std::strcmp(argv[i], "--") != 0; ++i) {
    std::ifstream f(std::filesystem::u8path(argv[i]), std::ios::binary);
    if (!f) throw ft::FormatError(std::string("파일을 열지 못함: ") + argv[i]);
    files.push_back({argv[i], ft::Bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>())});
  }
  ft::fontgen::TtfFonts fonts(std::move(files));
  if (i >= argc) {
    ft::fontgen::make_fonts_ttf(fonts, std::filesystem::u8path(argv[2]), game, out);
    std::cout << "ok\n";
    return 0;
  }
  const auto codes = ft::fontgen::charset(std::filesystem::u8path(argv[2]), game);
  std::filesystem::create_directories(out);
  for (++i; i < argc; ++i) {
    bool found = false;
    for (const auto& j : ft::fontgen::jobs(game)) {
      if (j.name + "_" + std::to_string(j.size) != argv[i]) continue;
      const ft::Bytes data = fonts.build(j, codes);
      std::ofstream o(out / (std::string(argv[i]) + ".ftf"), std::ios::binary);
      o.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
      found = true;
      break;
    }
    if (!found) throw ft::FormatError(std::string("모르는 글꼴: ") + argv[i]);
  }
  std::cout << "ok\n";
  return 0;
}

// fttool fonts-which <game_dir>
int cmd_fonts_which(int argc, char** argv) {
  if (argc < 3) {
    std::cerr << "usage: fttool fonts-which <game_dir>\n";
    return 2;
  }
  const auto d = ft::imported_fonts(std::filesystem::u8path(argv[2]));
  std::cout << (d.empty() ? std::string("-") : d.generic_u8string()) << "\n";
  return 0;
}

}  // namespace

int main(int argc, char** argv) {
#if defined(_MSC_VER) && defined(_DEBUG)
  // 디버그 빌드: CRT 검사 실패를 대화상자 대신 stderr로
  _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
  _CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
  _CrtSetReportMode(_CRT_ERROR, _CRTDBG_MODE_FILE);
  _CrtSetReportFile(_CRT_ERROR, _CRTDBG_FILE_STDERR);
#endif
  try {
    if (argc >= 2 && std::strcmp(argv[1], "szdd") == 0) return cmd_szdd(argc, argv);
    if (argc >= 2 && std::strcmp(argv[1], "render-map") == 0) return cmd_render_map(argc, argv);
    if (argc >= 2 && std::strcmp(argv[1], "apd-compile") == 0) return cmd_apd_compile(argc, argv);
    if (argc >= 2 && std::strcmp(argv[1], "apd-play") == 0) return cmd_apd_play(argc, argv);
    if (argc >= 2 && std::strcmp(argv[1], "render-pose") == 0) return cmd_render_pose(argc, argv);
    if (argc >= 2 && std::strcmp(argv[1], "render-scene") == 0) return cmd_render_scene(argc, argv);
    if (argc >= 2 && std::strcmp(argv[1], "render-text") == 0) return cmd_render_text(argc, argv);
    if (argc >= 2 && std::strcmp(argv[1], "event-decode") == 0) return cmd_event_decode(argc, argv);
    if (argc >= 2 && std::strcmp(argv[1], "event-run") == 0) return cmd_event_run(argc, argv);
    if (argc >= 2 && std::strcmp(argv[1], "render-event") == 0) return cmd_render_event(argc, argv);
    if (argc >= 2 && std::strcmp(argv[1], "render-visual") == 0) return cmd_render_visual(argc, argv);
    if (argc >= 2 && std::strcmp(argv[1], "playthrough") == 0) return cmd_playthrough(argc, argv);
    if (argc >= 2 && std::strcmp(argv[1], "render-town") == 0) return cmd_render_town(argc, argv);
    if (argc >= 2 && std::strcmp(argv[1], "audio-info") == 0) return cmd_audio_info(argc, argv);
    if (argc >= 2 && std::strcmp(argv[1], "rules-batch") == 0) return cmd_rules_batch(argc, argv);
    if (argc >= 2 && std::strcmp(argv[1], "walk-trace") == 0) return cmd_walk_trace(argc, argv);
    if (argc >= 2 && std::strcmp(argv[1], "event-audio") == 0) return cmd_event_audio(argc, argv);
    if (argc >= 2 && std::strcmp(argv[1], "render-message") == 0) return cmd_render_message(argc, argv);
    if (argc >= 2 && std::strcmp(argv[1], "save-dump") == 0) return cmd_save_dump(argc, argv);
    if (argc >= 2 && std::strcmp(argv[1], "save-roundtrip") == 0) return cmd_save_roundtrip(argc, argv);
    if (argc >= 2 && std::strcmp(argv[1], "new-game") == 0) return cmd_new_game(argc, argv);
    if (argc >= 2 && std::strcmp(argv[1], "sprite-batch") == 0) return cmd_sprite_batch(argc, argv);
    if (argc >= 2 && std::strcmp(argv[1], "battle-batch") == 0) return cmd_battle_batch(argc, argv);
    if (argc >= 2 && std::strcmp(argv[1], "battle-sim") == 0) return cmd_battle_sim(argc, argv);
    if (argc >= 2 && std::strcmp(argv[1], "render-battle") == 0) return cmd_render_battle(argc, argv);
    if (argc >= 2 && std::strcmp(argv[1], "import") == 0) return cmd_import(argc, argv);
    if (argc >= 2 && std::strcmp(argv[1], "import-check") == 0) return cmd_import_check(argc, argv);
    if (argc >= 2 && std::strcmp(argv[1], "fs-which") == 0) return cmd_fs_which(argc, argv);
    if (argc >= 2 && std::strcmp(argv[1], "exe-dump") == 0) return cmd_exe_dump(argc, argv);
    if (argc >= 2 && std::strcmp(argv[1], "import-zip") == 0) return cmd_import_zip(argc, argv);
    if (argc >= 2 && std::strcmp(argv[1], "import-picked") == 0) return cmd_import_picked(argc, argv);
    if (argc >= 2 && std::strcmp(argv[1], "render-import") == 0) return cmd_render_import(argc, argv);
    if (argc >= 2 && std::strcmp(argv[1], "font-gen") == 0) return cmd_font_gen(argc, argv);
    if (argc >= 2 && std::strcmp(argv[1], "font-gen-ttf") == 0) return cmd_font_gen_ttf(argc, argv);
    if (argc >= 2 && std::strcmp(argv[1], "fonts-which") == 0) return cmd_fonts_which(argc, argv);
  } catch (const std::exception& e) {
    std::cerr << "error: " << e.what() << "\n";
    return 1;
  }
  std::cerr << "usage: fttool szdd <in> <out> | render-map <game_dir> <map> <out.bmp> [--bg]\n";
  return 2;
}
