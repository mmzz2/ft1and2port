// ftimport: PC에서 이미지 묶음을 꺼내 휴대폰으로 옮길 데이터를 만든다 (docs/PUBLIC_DIST_PLAN.md 3.1의 B).
//
//   ftimport <묶음 폴더> [<출력>] [--wav] [--folder] [--ft1|--ft2] [--quality <0~1>] [--no-fonts]
//
// 기본: 음악을 OGG로 압축하고(--wav면 원음 WAV 그대로) ZIP 하나로 묶는다(--folder면 폴더).
// 이 PC에 원본 글꼴(굴림·바탕)이 있으면 그것으로 게임 글꼴을 만들어 fonts/에 넣는다 (--no-fonts면 빼고,
// 앱은 자기 글꼴을 쓴다). 원본 글꼴 파일은 넣지 않고, 이 PC의 Windows가 그린 글자 비트맵만 넣는다.
// 출력을 주지 않으면 묶음 폴더 옆에 "<묶음 이름>-data.zip" (또는 폴더).
// 인자 없이 실행하거나 묶음 폴더를 exe에 끌어다 놓으면 묻고, 끝나면 엔터를 기다린다.
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#include <vorbis/vorbisenc.h>

#include "core/bytes.h"
#include "core/import.h"
#include "game/fontgen.h"

namespace fs = std::filesystem;

namespace {

std::string u8(const fs::path& p) {
  const auto s = p.u8string();
  return std::string(s.begin(), s.end());
}

void say(const std::string& s) {
  std::fwrite(s.data(), 1, s.size(), stdout);
  std::fflush(stdout);
}

// 44.1kHz 16비트 스테레오 WAV(가져오기가 쓴 44바이트 머리) → OGG Vorbis (품질 q, VBR)
void encode_ogg(const fs::path& wav, const fs::path& ogg, float q) {
  std::ifstream in(wav, std::ios::binary);
  uint8_t h[44];
  if (!in.read(reinterpret_cast<char*>(h), sizeof h) || std::memcmp(h, "RIFF", 4) != 0 ||
      std::memcmp(h + 36, "data", 4) != 0 || h[22] != 2 || h[34] != 16)
    throw ft::FormatError("WAV 형식이 다름: " + u8(wav));
  std::ofstream out(ogg, std::ios::binary | std::ios::trunc);
  if (!out) throw ft::FormatError("파일을 만들지 못함: " + u8(ogg));

  vorbis_info vi;
  vorbis_info_init(&vi);
  if (vorbis_encode_init_vbr(&vi, 2, 44100, q) != 0) throw ft::FormatError("Vorbis 인코더 초기화 실패");
  vorbis_comment vc;
  vorbis_comment_init(&vc);
  vorbis_comment_add_tag(&vc, "ENCODER", "ftimport");
  vorbis_dsp_state vd;
  vorbis_block vb;
  vorbis_analysis_init(&vd, &vi);
  vorbis_block_init(&vd, &vb);
  ogg_stream_state os;
  ogg_stream_init(&os, 0x46540000 + static_cast<int>(std::hash<std::string>{}(u8(ogg)) & 0xFFFF));
  ogg_packet hp, hc, hcode;
  vorbis_analysis_headerout(&vd, &vc, &hp, &hc, &hcode);
  ogg_stream_packetin(&os, &hp);
  ogg_stream_packetin(&os, &hc);
  ogg_stream_packetin(&os, &hcode);
  ogg_page og;
  auto put_page = [&]() {
    out.write(reinterpret_cast<const char*>(og.header), og.header_len);
    out.write(reinterpret_cast<const char*>(og.body), og.body_len);
  };
  while (ogg_stream_flush(&os, &og) != 0) put_page();

  std::vector<int16_t> buf(4096 * 2);
  bool eos = false;
  while (!eos) {
    in.read(reinterpret_cast<char*>(buf.data()), static_cast<std::streamsize>(buf.size() * 2));
    const long frames = static_cast<long>(in.gcount() / 4);
    if (frames == 0) {
      vorbis_analysis_wrote(&vd, 0);
    } else {
      float** b = vorbis_analysis_buffer(&vd, frames);
      for (long i = 0; i < frames; ++i) {
        b[0][i] = buf[i * 2] / 32768.0f;
        b[1][i] = buf[i * 2 + 1] / 32768.0f;
      }
      vorbis_analysis_wrote(&vd, frames);
    }
    while (vorbis_analysis_blockout(&vd, &vb) == 1) {
      vorbis_analysis(&vb, nullptr);
      vorbis_bitrate_addblock(&vb);
      ogg_packet op;
      while (vorbis_bitrate_flushpacket(&vd, &op)) {
        ogg_stream_packetin(&os, &op);
        while (!eos && ogg_stream_pageout(&os, &og) != 0) {
          put_page();
          if (ogg_page_eos(&og)) eos = true;
        }
      }
    }
    if (frames == 0) eos = true;  // 마지막 쪽은 위에서 썼다
  }
  while (ogg_stream_flush(&os, &og) != 0) put_page();
  ogg_stream_clear(&os);
  vorbis_block_clear(&vb);
  vorbis_dsp_clear(&vd);
  vorbis_comment_clear(&vc);
  vorbis_info_clear(&vi);
  out.close();
  if (!out) throw ft::FormatError("파일을 쓰지 못함 (저장 공간을 확인하세요): " + u8(ogg));
}

// MUSIC/TrackNN.wav를 모두 OGG로 (트랙마다 스레드). 한 트랙씩 .ogg를 다 쓴 뒤 .wav를 지운다
void compress_music(const fs::path& dir, float q) {
  std::vector<fs::path> wavs;
  for (const auto& e : fs::directory_iterator(dir / "MUSIC"))
    if (e.path().extension() == ".wav") wavs.push_back(e.path());
  std::atomic<size_t> next{0}, done{0};
  std::mutex m;
  std::string error;
  auto work = [&]() {
    for (size_t i; (i = next++) < wavs.size();) {
      try {
        fs::path ogg = wavs[i];
        ogg.replace_extension(".ogg");
        fs::path part = ogg;
        part += ".part";
        encode_ogg(wavs[i], part, q);
        fs::rename(part, ogg);
        fs::remove(wavs[i]);
        std::lock_guard<std::mutex> lk(m);
        say("  음악 " + std::to_string(++done) + "/" + std::to_string(wavs.size()) + " " +
            u8(ogg.filename()) + "\n");
      } catch (const std::exception& ex) {
        std::lock_guard<std::mutex> lk(m);
        if (error.empty()) error = ex.what();
        next = wavs.size();
      }
    }
  };
  const unsigned n = std::max(1u, std::min(8u, std::thread::hardware_concurrency()));
  std::vector<std::thread> ts;
  for (unsigned i = 0; i < n; ++i) ts.emplace_back(work);
  for (auto& t : ts) t.join();
  if (!error.empty()) throw ft::FormatError(error);
}

std::string strip_quotes(std::string s) {
  while (!s.empty() && (s.back() == '\r' || s.back() == '\n' || s.back() == ' ')) s.pop_back();
  while (!s.empty() && s.front() == ' ') s.erase(s.begin());
  if (s.size() >= 2 && s.front() == '"' && s.back() == '"') s = s.substr(1, s.size() - 2);
  return s;
}

int run(std::vector<std::string> args) {
  bool ogg = true, zip = true, fonts = true;
  int game = 0;
  float quality = 0.5f;
  std::vector<std::string> pos;
  for (size_t i = 0; i < args.size(); ++i) {
    const std::string& a = args[i];
    if (a == "--wav") ogg = false;
    else if (a == "--folder") zip = false;
    else if (a == "--no-fonts") fonts = false;
    else if (a == "--ft1") game = 1;
    else if (a == "--ft2") game = 2;
    else if (a == "--quality" && i + 1 < args.size()) quality = static_cast<float>(std::atof(args[++i].c_str()));
    else if (a == "-h" || a == "--help") {
      say("사용법: ftimport <묶음 폴더> [<출력>] [--wav] [--folder] [--ft1|--ft2] [--quality 0~1] [--no-fonts]\n");
      return 0;
    } else pos.push_back(a);
  }
  if (pos.empty()) {
    say("파랜드 택틱스 1/2 이미지 묶음 폴더(image.img와 DosBox 폴더가 있는 곳)를 이 창에 끌어다 놓거나\n"
        "경로를 입력한 뒤 엔터를 누르세요.\n> ");
    std::string line;
#ifdef _WIN32
    std::wstring w;
    std::getline(std::wcin, w);
    line = u8(fs::path(w));
#else
    std::getline(std::cin, line);
#endif
    pos.push_back(strip_quotes(line));
  }
  const fs::path bundle = fs::u8path(pos[0]);
  fs::path out;
  if (pos.size() >= 2) {
    out = fs::u8path(pos[1]);
  } else {
    out = fs::absolute(bundle).lexically_normal();
    if (!out.has_filename()) out = out.parent_path();
    out = out.parent_path() / (u8(out.filename()) + "-data");
  }
  if (zip && out.extension() == ".zip") out.replace_extension();
  fs::path zip_path = out;
  zip_path += ".zip";

  const auto b = ft::find_bundle(bundle);
  if (!b) throw ft::FormatError("묶음 폴더에서 image.img / Audio.cue / Audio.bin을 찾지 못함: " + u8(bundle));
  auto img = ft::open_file_source(b->image);
  auto bin = ft::open_file_source(b->bin);
  if (!img || !bin) throw ft::FormatError("이미지 파일을 열지 못함");
  std::ifstream cf(b->cue);
  const std::string cue((std::istreambuf_iterator<char>(cf)), std::istreambuf_iterator<char>());

  const fs::path work = zip ? fs::path(u8(out) + "-tmp") : out;
  say("이미지 묶음: " + u8(bundle) + "\n꺼내는 중...\n");
  const auto t0 = std::chrono::steady_clock::now();
  int last = -1;
  const ft::ImportResult r = ft::import_bundle(*img, *bin, cue, work, game, [&](uint64_t d, uint64_t t) {
    const int pct = static_cast<int>(d * 100 / (t ? t : 1));
    if (pct / 10 != last) {
      last = pct / 10;
      say("  " + std::to_string(pct) + "%\n");
    }
    return true;
  });
  say(std::string("판본: ") + r.version->name + " (FT" + std::to_string(r.version->game) + "), 파일 " +
      std::to_string(r.files) + "개\n");
  try {
    if (ogg) {
      say("음악을 OGG로 압축하는 중 (품질 " + std::to_string(quality).substr(0, 4) + ")...\n");
      compress_music(work, quality);
    }
#ifndef _WIN32
    // 원본 글꼴 만들기는 Windows GDI 전용 (game/fontgen.h). 다른 OS에서는 글꼴 없이 (앱은 자기 글꼴을 쓴다)
    if (fonts) say("글꼴 만들기는 Windows에서만 됩니다. 앱에 든 글꼴을 씁니다.\n");
    fonts = false;
#endif
    if (fonts) {
#ifdef _WIN32
      const ft::Game g = r.version->game == 2 ? ft::Game::FT2 : ft::Game::FT1;
      say("원본 글꼴(이 PC의 굴림·바탕)로 게임 글꼴을 만드는 중...\n");
      try {
        ft::fontgen::make_fonts(work, g, work / "fonts", [&](size_t d, size_t t) {
          if (d % 8 == 0 || d == t) say("  " + std::to_string(d) + "/" + std::to_string(t) + "\n");
        });
      } catch (const std::exception& e) {
        // 한국어 추가 글꼴이 없는 Windows 등: 글꼴 없이 계속 (앱은 자기 글꼴을 쓴다)
        say(std::string("  글꼴을 만들지 못함: ") + e.what() + "\n  앱에 든 글꼴을 씁니다.\n");
        std::error_code ec;
        fs::remove_all(work / "fonts", ec);
        fs::remove_all(work / "fonts.part", ec);
      }
#endif
    }
    std::string why;
    if (!ft::check_imported(work, &why)) throw ft::FormatError("꺼낸 데이터 검사 실패: " + why);
    if (zip) {
      say("ZIP으로 묶는 중...\n");
      fs::path part = zip_path;
      part += ".part";
      try {
        ft::write_store_zip(work, part);
      } catch (...) {
        std::error_code ec;
        fs::remove(part, ec);
        throw;
      }
      fs::remove(zip_path);
      fs::rename(part, zip_path);
      fs::remove_all(work);
    }
  } catch (...) {
    if (zip) {
      std::error_code ec;
      fs::remove_all(work, ec);
    }
    throw;
  }
  const auto secs = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - t0).count();
  const fs::path result = zip ? zip_path : out;
  uint64_t size = 0;
  if (zip) {
    size = fs::file_size(zip_path);
  } else {
    for (const auto& e : fs::recursive_directory_iterator(out))
      if (e.is_regular_file()) size += e.file_size();
  }
  say("완료 (" + std::to_string(secs) + "초): " + u8(result) + " (" + std::to_string(size / (1024 * 1024)) +
      " MB)\n이 " + std::string(zip ? "ZIP 파일을" : "폴더를") + " 휴대폰에 복사한 뒤 앱에서 고르세요.\n");
  return 0;
}

}  // namespace

#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
  SetConsoleOutputCP(CP_UTF8);
  std::vector<std::string> args;
  for (int i = 1; i < argc; ++i) args.push_back(u8(fs::path(argv[i])));
#else
int main(int argc, char** argv) {
  std::vector<std::string> args(argv + 1, argv + argc);
#endif
  // 인자 없이 실행했거나 폴더 하나를 끌어다 놓았으면 창이 바로 닫히지 않게 기다린다
  const bool pause = args.empty() || (args.size() == 1 && args[0].rfind("--", 0) != 0);
  int rc = 0;
  try {
    rc = run(args);
  } catch (const std::exception& e) {
    say(std::string("오류: ") + e.what() + "\n");
    rc = 1;
  }
  if (pause) {
    say("엔터를 누르면 닫힙니다.");
    std::string s;
    std::getline(std::cin, s);
  }
  return rc;
}
