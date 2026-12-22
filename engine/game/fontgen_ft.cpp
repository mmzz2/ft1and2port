#include "game/fontgen_ft.h"

#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_OUTLINE_H
#include FT_TRUETYPE_TABLES_H

#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>

#include "core/pe.h"

namespace ft::fontgen {

namespace {

// GDI 글꼴 이름 → FreeType family_name
const char* family_of(const std::wstring& face) {
  if (face == L"\uAD74\uB9BC") return "Gulim";
  if (face == L"\uAD74\uB9BC\uCCB4") return "GulimChe";
  if (face == L"\uBC14\uD0D5") return "Batang";
  if (face == L"\uBC14\uD0D5\uCCB4") return "BatangChe";
  return "";
}
const char* korean_of(const std::string& family) {
  if (family == "Gulim") return "굴림";
  if (family == "GulimChe") return "굴림체";
  if (family == "Batang") return "바탕";
  return "바탕체";
}

std::string lower(std::string s) {
  for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

// 0/1 비트맵 (행 우선)
struct Mask {
  int w = 0, h = 0;
  std::vector<uint8_t> px;
  uint8_t at(int x, int y) const { return px[static_cast<size_t>(y) * w + x]; }
};

}  // namespace

struct TtfFonts::Impl {
  FT_Library lib = nullptr;
  std::vector<FontFile> files;
  std::map<std::string, FT_Face> faces;  // family_name → 얼굴

  ~Impl() {
    for (auto& [k, f] : faces) FT_Done_Face(f);
    if (lib) FT_Done_FreeType(lib);
  }
};

TtfFonts::TtfFonts(std::vector<FontFile> files) : p_(std::make_unique<Impl>()) {
  if (FT_Init_FreeType(&p_->lib)) throw FormatError("FreeType를 시작하지 못함");
  p_->files = std::move(files);
  for (const FontFile& file : p_->files) {
    const auto* data = reinterpret_cast<const FT_Byte*>(file.data.data());
    const auto size = static_cast<FT_Long>(file.data.size());
    FT_Face probe = nullptr;
    if (FT_New_Memory_Face(p_->lib, data, size, -1, &probe)) continue;
    const FT_Long n = probe->num_faces;
    FT_Done_Face(probe);
    for (FT_Long i = 0; i < n; ++i) {
      FT_Face f = nullptr;
      if (FT_New_Memory_Face(p_->lib, data, size, i, &f)) continue;
      const std::string fam = f->family_name ? f->family_name : "";
      if ((fam == "Gulim" || fam == "GulimChe" || fam == "Batang" || fam == "BatangChe") && !p_->faces.count(fam))
        p_->faces[fam] = f;
      else
        FT_Done_Face(f);
    }
  }
}

TtfFonts::~TtfFonts() = default;

std::vector<std::string> TtfFonts::missing(Game game) const {
  std::vector<std::string> out;
  for (const Job& j : jobs(game)) {
    const std::string fam = family_of(j.face);
    const std::string ko = korean_of(fam);
    if (!p_->faces.count(fam) && std::find(out.begin(), out.end(), ko) == out.end()) out.push_back(ko);
  }
  return out;
}

Bytes TtfFonts::build(const Job& job, const std::vector<uint16_t>& codes) {
  const auto it = p_->faces.find(family_of(job.face));
  if (it == p_->faces.end()) throw FormatError("글꼴 파일에 " + std::string(korean_of(family_of(job.face))) + "이 없음");
  FT_Face f = it->second;
  const auto* os2 = static_cast<const TT_OS2*>(FT_Get_Sfnt_Table(f, FT_SFNT_OS2));
  const double upem = f->units_per_EM;
  const double wa = os2 ? os2->usWinAscent : f->ascender;
  const double wd = os2 ? os2->usWinDescent : -f->descender;
  // CreateFont 높이(양수) = 글자 칸 높이 (winAscent + winDescent)
  const int ppem = std::max(2, static_cast<int>(std::lround(job.size * upem / (wa + wd))));
  const int cy = static_cast<int>(std::lround((wa + wd) * ppem / upem));
  const int ascent = static_cast<int>(std::lround(wa * ppem / upem));
  if (FT_Set_Pixel_Sizes(f, 0, static_cast<FT_UInt>(ppem))) throw FormatError("글꼴 크기를 정하지 못함");

  const bool bold = job.weight >= 600, italic = job.italic;
  const bool fixed = FT_IS_FIXED_WIDTH(f);
  const int smear = bold ? (ppem > 50 ? 2 : 1) : 0;
  const int bold_adv = bold && (fixed || ppem <= 50) ? 1 : 0;
  int half = 0;  // 고정폭: 한 바이트 글자 너비 ('A')
  if (fixed) {
    if (FT_Load_Char(f, 'A', FT_LOAD_TARGET_MONO)) throw FormatError("글자를 읽지 못함");
    half = static_cast<int>(f->glyph->advance.x >> 6);
  }
  const FT_Int32 flags = FT_LOAD_TARGET_MONO | (italic ? FT_LOAD_NO_BITMAP : 0);

  std::vector<FtfGlyph> gs;
  Mask m;
  for (uint16_t code : codes) {
    const uint16_t u = cp949_to_unicode(code);
    if (!u) continue;
    FT_GlyphSlot g = f->glyph;
    if (FT_Load_Glyph(f, FT_Get_Char_Index(f, u), flags)) throw FormatError("글자를 읽지 못함");
    int adv = static_cast<int>(g->advance.x >> 6);
    if (g->format == FT_GLYPH_FORMAT_OUTLINE) {
      if (italic) {
        FT_Matrix sh{0x10000, 0x5555, 0, 0x10000};  // x += y / 3
        FT_Outline_Transform(&g->outline, &sh);
        FT_Outline_Translate(&g->outline, 8, 0);
      }
      if (FT_Render_Glyph(g, FT_RENDER_MODE_MONO)) throw FormatError("글자를 그리지 못함");
    }
    const FT_Bitmap& b = g->bitmap;
    // 덧칠한 그림 (오른쪽으로 smear 픽셀)
    m.w = static_cast<int>(b.width) + smear;
    m.h = static_cast<int>(b.rows);
    m.px.assign(static_cast<size_t>(m.w) * m.h, 0);
    for (int y = 0; y < m.h; ++y) {
      const uint8_t* row = b.buffer + static_cast<ptrdiff_t>(y) * b.pitch;
      for (int x = 0; x < static_cast<int>(b.width); ++x) {
        const bool on = b.pixel_mode == FT_PIXEL_MODE_MONO ? ((row[x >> 3] >> (7 - (x & 7))) & 1) != 0
                                                           : b.pixel_mode == FT_PIXEL_MODE_GRAY && row[x] >= 128;
        if (on)
          for (int s = 0; s <= smear; ++s) m.px[static_cast<size_t>(y) * m.w + x + s] = 1;
      }
    }
    adv += bold_adv;
    if (fixed) adv = (code < 0x80 ? 1 : 2) * half + (bold ? 1 : 0);
    // 잉크가 있는 곳만
    int x0 = m.w, x1 = -1, y0 = m.h, y1 = -1;
    for (int y = 0; y < m.h; ++y)
      for (int x = 0; x < m.w; ++x)
        if (m.at(x, y)) x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
    FtfGlyph o;
    o.code = code;
    o.adv = adv;
    if (x1 >= 0) {
      o.left = g->bitmap_left + x0;
      o.top = ascent - g->bitmap_top + y0;
      o.w = x1 - x0 + 1;
      o.h = y1 - y0 + 1;
      const int rb = (o.w + 7) / 8;
      o.rows.assign(static_cast<size_t>(rb) * o.h, 0);
      for (int y = 0; y < o.h; ++y)
        for (int x = 0; x < o.w; ++x)
          if (m.at(x0 + x, y0 + y)) o.rows[static_cast<size_t>(y) * rb + (x >> 3)] |= static_cast<uint8_t>(0x80 >> (x & 7));
    }
    gs.push_back(std::move(o));
  }
  return encode_ftf(job.size, cy, ascent, gs);
}

void make_fonts_ttf(TtfFonts& fonts, const std::filesystem::path& game_dir, Game game, const std::filesystem::path& out,
                    const std::function<bool(size_t, size_t)>& progress) {
  const auto miss = fonts.missing(game);
  if (!miss.empty()) {
    std::string names;
    for (const auto& n : miss) names += (names.empty() ? "" : "·") + n;
    throw FormatError("글꼴 파일에 " + names + "이 없음");
  }
  const auto codes = charset(game_dir, game);
  write_fonts(jobs(game), [&](const Job& j) { return fonts.build(j, codes); }, out, [&](size_t d, size_t t) {
    if (progress && !progress(d, t)) throw FormatError("취소");
  });
}

bool is_font_file_name(const std::string& name) {
  const std::string n = lower(name);
  const bool ext = n.size() > 4 && (n.compare(n.size() - 4, 4, ".ttc") == 0 || n.compare(n.size() - 4, 4, ".ttf") == 0);
  return ext && (n.rfind("gulim", 0) == 0 || n.rfind("batang", 0) == 0);
}

PickedFonts make_fonts_picked(const std::vector<PickedFile>& files, const std::filesystem::path& game_dir, Game game,
                              const std::function<bool(size_t, size_t)>& progress) {
  PickedFonts r;
  std::vector<const PickedFile*> picked;
  for (const PickedFile& f : files) {
    const size_t slash = f.rel.rfind('/');
    const std::string name = slash == std::string::npos ? f.rel : f.rel.substr(slash + 1);
    if (std::count(f.rel.begin(), f.rel.end(), '/') <= 3 && is_font_file_name(name)) picked.push_back(&f);
  }
  if (picked.empty()) return r;
  r.found = true;
  if (!imported_fonts(game_dir).empty()) {
    r.message = "PC 도구로 만든 원본 글꼴이 있어 그것을 씁니다.";
    return r;
  }
  try {
    std::vector<FontFile> data;
    for (const PickedFile* f : picked) {
      if (f->size > (64u << 20)) continue;
      std::unique_ptr<Source> s = f->open ? f->open() : nullptr;
      if (!s) throw FormatError("파일을 열지 못함: " + f->rel);
      FontFile ff{f->rel, Bytes(static_cast<size_t>(s->size()))};
      if (!ff.data.empty()) s->read(0, ff.data.data(), ff.data.size());
      data.push_back(std::move(ff));
    }
    TtfFonts fonts(std::move(data));
    make_fonts_ttf(fonts, game_dir, game, game_dir / "fonts", progress);
    r.made = true;
  } catch (const std::exception& e) {
    r.message = std::string(e.what()) == "취소"
                    ? std::string("원본 글꼴 만들기를 멈춰 앱에 든 글꼴을 씁니다.")
                    : std::string("원본 글꼴을 만들지 못해 앱에 든 글꼴을 씁니다 (") + e.what() + ").";
  }
  return r;
}

}  // namespace ft::fontgen
