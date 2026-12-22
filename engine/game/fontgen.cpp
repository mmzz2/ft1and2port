#include "game/fontgen.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <regex>
#include <set>

#include "core/pe.h"
#include "game/event.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace ft::fontgen {

namespace {

const std::wstring kGulim = L"\uAD74\uB9BC";               // 굴림
const std::wstring kGulimChe = L"\uAD74\uB9BC\uCCB4";      // 굴림체
const std::wstring kBatang = L"\uBC14\uD0D5";              // 바탕
const std::wstring kBatangChe = L"\uBC14\uD0D5\uCCB4";     // 바탕체

int hexval(char c) { return c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10; }

}  // namespace

std::vector<Job> jobs(Game game) {
  static const int kSizes[] = {1, 8, 10, 12, 14, 16, 20, 24, 32, 48, 60};
  std::vector<Job> out;
  auto add = [&](const char* name, const std::wstring& face, int weight, bool italic, std::initializer_list<int> sizes) {
    for (int s : sizes) out.push_back({name, face, weight, italic, s});
  };
  auto add_all = [&](const char* name, const std::wstring& face, bool italic) {
    for (int s : kSizes) out.push_back({name, face, 700, italic, s});
  };
  if (game == Game::FT1) {
    add_all("gulimche_b", kGulimChe, false);
    add_all("batangche_bi", kBatangChe, true);
  } else {
    add_all("batang_b", kBatang, false);
    add_all("batang_bi", kBatang, true);
  }
  add("gulim", kGulim, 400, false, {12});
  add("gulim_b", kGulim, 700, false, {16});
  if (game == Game::FT1) {
    add("gulimche_b", kGulimChe, 700, false, {18, 19, 28, 36});
    add("batangche_b", kBatangChe, 700, false, {18, 19, 24, 28, 36});
    add("batangche_bi", kBatangChe, 700, true, {18, 19, 28, 36});
  } else {
    add("batang_b", kBatang, 700, false, {23, 26, 28});
    add("batang_bi", kBatang, 700, true, {35, 37, 45, 57});
  }
  return out;
}

std::vector<uint16_t> charset(const std::filesystem::path& game_dir, Game game) {
  std::set<uint16_t> codes;
  for (uint16_t c = 0x20; c < 0x7F; ++c) codes.insert(c);
  // Python cp949 디코더·Windows 949 변환처럼 표에 없는 코드는 뺀다
  auto valid = [](uint16_t code) { return cp949_to_unicode(code) != 0; };
  std::vector<int> leads;
  for (int l = 0xA1; l <= 0xAC; ++l) leads.push_back(l);
  for (int l = 0xB0; l <= 0xC8; ++l) leads.push_back(l);
  for (int l : leads)
    for (int t = 0xA1; t <= 0xFE; ++t) {
      const auto code = static_cast<uint16_t>(l << 8 | t);
      if (valid(code)) codes.insert(code);
    }
  // 게임 데이터에 나오는 글자 (판본별 이벤트 폴더 EvntV·EvntN·VDAT 포함)
  static const std::regex kEvent(R"(event\d+\.dat)", std::regex::icase);
  std::error_code ec;
  for (auto it = std::filesystem::recursive_directory_iterator(game_dir, ec);
       !ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
    if (!it->is_regular_file()) continue;
    const auto name = it->path().filename().u8string();
    if (!std::regex_match(std::string(name.begin(), name.end()), kEvent)) continue;
    std::ifstream f(it->path(), std::ios::binary);
    Bytes data((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    std::vector<EventInstr> instrs;
    try {
      instrs = EventScript::parse(std::move(data)).decode(game);
    } catch (const std::exception&) {
      continue;
    }
    for (const auto& ins : instrs)
      for (const auto& a : ins.args) {
        if (a.rfind("s:", 0) != 0) continue;
        std::string s;
        for (size_t i = 2; i + 1 < a.size(); i += 2) s.push_back(static_cast<char>(hexval(a[i]) << 4 | hexval(a[i + 1])));
        // Python bytes.decode("cp949", "replace")처럼: 틀린 바이트는 하나씩 건너뛴다
        for (size_t i = 0; i < s.size();) {
          const auto b = static_cast<uint8_t>(s[i]);
          if (b < 0x80) {
            codes.insert(b);
            ++i;
            continue;
          }
          if (b >= 0x81 && b <= 0xFE && i + 1 < s.size()) {
            const auto code = static_cast<uint16_t>(b << 8 | static_cast<uint8_t>(s[i + 1]));
            if (valid(code)) {
              codes.insert(code);
              i += 2;
              continue;
            }
          }
          ++i;
        }
      }
  }
  codes.erase(0);
  return {codes.begin(), codes.end()};
}

namespace {
template <typename T>
void put(Bytes& b, T v) {
  const auto* p = reinterpret_cast<const uint8_t*>(&v);
  b.insert(b.end(), p, p + sizeof v);
}
}  // namespace

Bytes encode_ftf(int size, int cy, int ascent, const std::vector<FtfGlyph>& glyphs) {
  Bytes entries, blob;
  for (const FtfGlyph& g : glyphs) {
    put<uint16_t>(entries, g.code);
    put<int16_t>(entries, static_cast<int16_t>(g.adv));
    put<int16_t>(entries, static_cast<int16_t>(g.left));
    put<int16_t>(entries, static_cast<int16_t>(g.top));
    put<uint16_t>(entries, static_cast<uint16_t>(g.w));
    put<uint16_t>(entries, static_cast<uint16_t>(g.h));
    put<uint32_t>(entries, static_cast<uint32_t>(blob.size()));
    blob.insert(blob.end(), g.rows.begin(), g.rows.end());
  }
  Bytes out = {'F', 'T', 'F', '2'};
  put<uint16_t>(out, static_cast<uint16_t>(size));
  put<uint16_t>(out, static_cast<uint16_t>(cy));
  put<int16_t>(out, static_cast<int16_t>(ascent));
  put<uint16_t>(out, 0);
  put<uint32_t>(out, static_cast<uint32_t>(glyphs.size()));
  out.insert(out.end(), entries.begin(), entries.end());
  out.insert(out.end(), blob.begin(), blob.end());
  return out;
}

void write_fonts(const std::vector<Job>& js, const std::function<Bytes(const Job&)>& build_one,
                 const std::filesystem::path& out, const std::function<void(size_t, size_t)>& progress) {
  auto part = out;
  part += ".part";
  std::error_code ec;
  std::filesystem::remove_all(part, ec);
  std::filesystem::create_directories(part);
  try {
    std::string list = "ftfonts 1\n";
    for (size_t i = 0; i < js.size(); ++i) {
      const Bytes data = build_one(js[i]);
      const std::string file = js[i].name + "_" + std::to_string(js[i].size) + ".ftf";
      std::ofstream o(part / file, std::ios::binary);
      o.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
      o.close();
      if (!o) throw FormatError("글꼴 파일을 쓰지 못함 (저장 공간을 확인하세요)");
      list += file + " " + std::to_string(data.size()) + "\n";
      if (progress) progress(i + 1, js.size());
    }
    std::ofstream o(part / "fonts.txt", std::ios::binary);
    o << list;
    o.close();
    if (!o) throw FormatError("글꼴 목록을 쓰지 못함");
  } catch (...) {
    std::filesystem::remove_all(part, ec);
    throw;
  }
  std::filesystem::remove_all(out, ec);
  std::filesystem::rename(part, out);
}

#ifdef _WIN32
namespace {

// CP949 코드 → UTF-16 (표에 없는 코드는 실패)
bool to_wide(uint16_t code, std::wstring& w) {
  const uint16_t u = cp949_to_unicode(code);
  if (!u) return false;
  w.assign(1, static_cast<wchar_t>(u));
  return true;
}

}  // namespace

namespace {

// tools/ftlib/gdifont.py GdiFont: 1bpp DIB에 흰색·투명 배경으로 TextOut
class Gdi {
 public:
  Gdi(const Job& j) : face_(j.face), height_(j.size) {
    dc_ = CreateCompatibleDC(nullptr);
    font_ = CreateFontW(j.size, 0, 0, 0, j.weight, j.italic ? 1 : 0, 0, 0, HANGUL_CHARSET, 0, 0,
                        NONANTIALIASED_QUALITY, 2, j.face.c_str());
    if (!dc_ || !font_) throw FormatError("CreateFont 실패");
    old_ = SelectObject(dc_, font_);
    SetTextColor(dc_, 0xFFFFFF);
    SetBkMode(dc_, TRANSPARENT);
    wchar_t buf[64] = {};
    GetTextFaceW(dc_, 64, buf);
    selected_ = buf;
  }
  ~Gdi() {
    SelectObject(dc_, old_);
    DeleteObject(font_);
    if (bmp_) DeleteObject(bmp_);
    DeleteDC(dc_);
  }
  Gdi(const Gdi&) = delete;
  Gdi& operator=(const Gdi&) = delete;

  bool ok() const { return selected_ == face_; }
  SIZE extent(const std::wstring& s) {
    SIZE sz{};
    GetTextExtentPoint32W(dc_, s.c_str(), static_cast<int>(s.size()), &sz);
    return sz;
  }
  int ascent() {
    std::vector<uint8_t> buf(2048);
    if (!GetOutlineTextMetricsW(dc_, static_cast<UINT>(buf.size()), reinterpret_cast<OUTLINETEXTMETRICW*>(buf.data())))
      throw FormatError("GetOutlineTextMetrics 실패");
    return reinterpret_cast<OUTLINETEXTMETRICW*>(buf.data())->otmAscent;
  }

  struct Glyph {
    int adv = 0, cy = 0, left = 0, top = 0, w = 0, h = 0;
    std::vector<uint8_t> rows;  // 행마다 (w + 7) / 8 바이트, MSB가 왼쪽
  };
  Glyph glyph(const std::wstring& ch) {
    Glyph g;
    const SIZE sz = extent(ch);
    g.adv = sz.cx;
    g.cy = sz.cy;
    const int pad = height_ * 2 + 8;
    const int cw = sz.cx + pad * 2, chh = sz.cy + pad * 2;
    canvas(cw, chh);
    PatBlt(dc_, 0, 0, cw_, ch_, BLACKNESS);
    TextOutW(dc_, pad, pad, ch.c_str(), static_cast<int>(ch.size()));
    GdiFlush();
    const int stride = cw_ / 8;
    auto bit = [&](int x, int y) { return (bits_[y * stride + (x >> 3)] >> (7 - (x & 7))) & 1; };
    int x0 = cw, x1 = -1, y0 = chh, y1 = -1;
    for (int y = 0; y < chh; ++y)
      for (int x = 0; x < cw; ++x)
        if (bit(x, y)) {
          x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
        }
    if (x1 < 0) return g;
    if (x0 == 0 || y0 == 0 || x1 == cw - 1 || y1 == chh - 1) throw FormatError("글리프가 캔버스 가장자리에 닿음");
    g.left = x0 - pad, g.top = y0 - pad, g.w = x1 - x0 + 1, g.h = y1 - y0 + 1;
    const int rb = (g.w + 7) / 8;
    g.rows.assign(static_cast<size_t>(rb) * g.h, 0);
    for (int y = 0; y < g.h; ++y)
      for (int x = 0; x < g.w; ++x)
        if (bit(x0 + x, y0 + y)) g.rows[y * rb + (x >> 3)] |= static_cast<uint8_t>(0x80 >> (x & 7));
    return g;
  }

 private:
  void canvas(int w, int h) {
    w = (w + 31) / 32 * 32;
    if (w <= cw_ && h <= ch_) return;
    w = std::max(w, cw_), h = std::max(h, ch_);
    struct {
      BITMAPINFOHEADER h;
      RGBQUAD c[2];
    } bi{};
    bi.h.biSize = sizeof(BITMAPINFOHEADER);
    bi.h.biWidth = w;
    bi.h.biHeight = -h;
    bi.h.biPlanes = 1;
    bi.h.biBitCount = 1;
    bi.c[1] = {0xFF, 0xFF, 0xFF, 0};
    void* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(dc_, reinterpret_cast<BITMAPINFO*>(&bi), DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bmp) throw FormatError("CreateDIBSection 실패");
    SelectObject(dc_, bmp);
    if (bmp_) DeleteObject(bmp_);
    bmp_ = bmp, bits_ = static_cast<const uint8_t*>(bits), cw_ = w, ch_ = h;
  }

  std::wstring face_, selected_;
  int height_;
  HDC dc_ = nullptr;
  HFONT font_ = nullptr;
  HGDIOBJ old_ = nullptr;
  HBITMAP bmp_ = nullptr;
  const uint8_t* bits_ = nullptr;
  int cw_ = 0, ch_ = 0;
};

}  // namespace

bool face_available(const std::wstring& face) {
  Job j;
  j.face = face;
  return Gdi(j).ok();
}

Bytes build(const Job& job, const std::vector<uint16_t>& codes) {
  Gdi f(job);
  if (!f.ok()) throw FormatError("이 PC에 글꼴이 없음");
  const int cy = f.extent(L"A").cy;
  const int ascent = f.ascent();
  std::vector<FtfGlyph> gs;
  std::wstring w;
  for (uint16_t code : codes) {
    if (!to_wide(code, w)) continue;
    auto g = f.glyph(w);
    if (g.cy != cy) throw FormatError("글자 높이가 다름");
    gs.push_back({code, g.adv, g.left, g.top, g.w, g.h, std::move(g.rows)});
  }
  return encode_ftf(job.size, cy, ascent, gs);
}

void make_fonts(const std::filesystem::path& game_dir, Game game, const std::filesystem::path& out,
                const std::function<void(size_t, size_t)>& progress) {
  const auto js = jobs(game);
  for (const auto& j : js)
    if (!face_available(j.face)) throw FormatError("이 PC에 원본 글꼴(굴림·바탕)이 없음");
  const auto codes = charset(game_dir, game);
  write_fonts(js, [&](const Job& j) { return build(j, codes); }, out, progress);
}
#endif

}  // namespace ft::fontgen
