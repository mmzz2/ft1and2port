#include "core/import.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>

#include "core/bytes.h"

namespace ft {

namespace {

#include "core/import_table.inc"

constexpr uint64_t kSector = 2352;  // CD-DA 섹터 (1/75초)
constexpr const char* kStamp = "ftimport.txt";
constexpr int kStampVersion = 1;

std::string upper(std::string s) {
  for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
  return s;
}

std::string hex8(uint32_t v) {
  char b[16];
  std::snprintf(b, sizeof b, "%08X", v);
  return b;
}

class OutFile {
 public:
  explicit OutFile(const std::filesystem::path& p) {
    std::filesystem::create_directories(p.parent_path());
#ifdef _WIN32
    f_ = _wfopen(p.c_str(), L"wb");
#else
    f_ = std::fopen(p.c_str(), "wb");
#endif
    if (!f_) throw FormatError("파일을 만들지 못함: " + p.string() + " (저장 공간을 확인하세요)");
    path_ = p;
  }
  ~OutFile() {
    if (f_) std::fclose(f_);
  }
  void write(const void* p, size_t n) {
    if (n && std::fwrite(p, 1, n, f_) != n) throw FormatError("파일을 쓰지 못함: " + path_.string() + " (저장 공간을 확인하세요)");
  }
  void close() {
    const int r = std::fclose(f_);
    f_ = nullptr;
    if (r != 0) throw FormatError("파일을 쓰지 못함: " + path_.string() + " (저장 공간을 확인하세요)");
  }

 private:
  std::FILE* f_ = nullptr;
  std::filesystem::path path_;
};

void wav_header(uint8_t* h, uint32_t data_bytes) {
  auto p32 = [&](int off, uint32_t v) {
    for (int i = 0; i < 4; ++i) h[off + i] = static_cast<uint8_t>(v >> (8 * i));
  };
  auto p16 = [&](int off, uint16_t v) {
    h[off] = static_cast<uint8_t>(v);
    h[off + 1] = static_cast<uint8_t>(v >> 8);
  };
  std::memcpy(h, "RIFF", 4);
  p32(4, 36 + data_bytes);
  std::memcpy(h + 8, "WAVEfmt ", 8);
  p32(16, 16);
  p16(20, 1);              // PCM
  p16(22, 2);              // 스테레오
  p32(24, 44100);
  p32(28, 44100 * 4);
  p16(32, 4);
  p16(34, 16);
  std::memcpy(h + 36, "data", 4);
  p32(40, data_bytes);
}

uint16_t u16le(const uint8_t* p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }
uint32_t u32le(const uint8_t* p) {
  return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) | (static_cast<uint32_t>(p[2]) << 16) |
         (static_cast<uint32_t>(p[3]) << 24);
}

std::string music_name(int track) {
  char b[32];
  std::snprintf(b, sizeof b, "MUSIC/Track%02d.wav", track);
  return b;
}

}  // namespace

std::vector<const ImportVersion*> import_versions() {
  std::vector<const ImportVersion*> v;
  for (const ImportVersion& x : kVersions) v.push_back(&x);
  return v;
}

const ImportVersion* find_import_version(const std::string& name) {
  for (const ImportVersion& x : kVersions)
    if (name == x.name) return &x;
  return nullptr;
}

uint32_t crc32(const uint8_t* p, size_t n, uint32_t prev) {
  static const std::array<uint32_t, 256> table = [] {
    std::array<uint32_t, 256> t{};
    for (uint32_t i = 0; i < 256; ++i) {
      uint32_t c = i;
      for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
      t[i] = c;
    }
    return t;
  }();
  uint32_t c = ~prev;
  for (size_t i = 0; i < n; ++i) c = table[(c ^ p[i]) & 0xFF] ^ (c >> 8);
  return ~c;
}

std::vector<CueTrack> parse_cue(const std::string& text) {
  std::vector<CueTrack> out;
  std::istringstream in(text);
  std::string line;
  int files = 0;
  while (std::getline(in, line)) {
    std::istringstream ls(line);
    std::string kw;
    ls >> kw;
    kw = upper(kw);
    if (kw == "FILE") {
      if (++files > 1) throw FormatError("CD 이미지: 파일이 여러 개인 cue는 지원하지 않음");
      if (upper(line).find("BINARY") == std::string::npos) throw FormatError("CD 이미지: BINARY cue가 아님");
    } else if (kw == "TRACK") {
      CueTrack t;
      std::string mode;
      ls >> t.number >> mode;
      mode = upper(mode);
      t.audio = mode == "AUDIO";
      if (!t.audio && mode.find("/2352") == std::string::npos)
        throw FormatError("CD 이미지: 섹터가 2352바이트가 아님 (" + mode + ")");
      t.frame = ~0ull;
      out.push_back(t);
    } else if (kw == "INDEX") {
      int idx = -1;
      std::string msf;
      ls >> idx >> msf;
      int m = 0, s = 0, f = 0;
      if (out.empty() || std::sscanf(msf.c_str(), "%d:%d:%d", &m, &s, &f) != 3)
        throw FormatError("CD 이미지: cue INDEX를 읽지 못함");
      if (idx == 1) out.back().frame = (static_cast<uint64_t>(m) * 60 + s) * 75 + f;
    } else if (kw == "PREGAP" || kw == "POSTGAP") {
      throw FormatError("CD 이미지: PREGAP/POSTGAP이 있는 cue는 지원하지 않음");
    }
  }
  if (out.empty()) throw FormatError("CD 이미지: cue에 트랙이 없음");
  for (size_t i = 0; i < out.size(); ++i) {
    if (out[i].frame == ~0ull) throw FormatError("CD 이미지: INDEX 01이 없는 트랙");
    if (i > 0 && out[i].frame < out[i - 1].frame) throw FormatError("CD 이미지: 트랙 순서가 맞지 않음");
  }
  return out;
}

std::optional<BundlePaths> find_bundle(const std::filesystem::path& dir) {
  BundlePaths b;
  std::error_code ec;
  // 바로 아래부터: image.img, *.cue (cue의 FILE과 같은 폴더의 .bin)
  std::function<void(const std::filesystem::path&, int)> rec = [&](const std::filesystem::path& d, int depth) {
    std::vector<std::filesystem::path> subs;
    for (const auto& e : std::filesystem::directory_iterator(d, ec)) {
      const std::string n = upper(e.path().filename().string());
      if (e.is_directory(ec)) {
        subs.push_back(e.path());
      } else if (b.image.empty() && n.size() > 4 && n.substr(n.size() - 4) == ".IMG") {
        b.image = e.path();
      } else if (b.cue.empty() && n.size() > 4 && n.substr(n.size() - 4) == ".CUE") {
        b.cue = e.path();
      }
    }
    if (depth < 3)
      for (const auto& s : subs) rec(s, depth + 1);
  };
  rec(dir, 0);
  if (b.image.empty() || b.cue.empty()) return std::nullopt;
  std::ifstream f(b.cue);
  std::string line;
  while (std::getline(f, line)) {
    const size_t q1 = line.find('"'), q2 = line.rfind('"');
    if (upper(line).rfind("FILE", 0) == 0 && q1 != std::string::npos && q2 > q1) {
      b.bin = b.cue.parent_path() / line.substr(q1 + 1, q2 - q1 - 1);
      break;
    }
  }
  if (b.bin.empty() || !std::filesystem::is_regular_file(b.bin, ec)) return std::nullopt;
  return b;
}

ImportResult import_bundle(Source& image, Source& bin, const std::string& cue_text, const std::filesystem::path& out,
                           int game, const ImportProgress& progress) {
  const FatImage fat(image);

  // 1. 게임 폴더와 exe로 판본 찾기
  const ImportVersion* ver = nullptr;
  std::string root;
  std::string why = "이미지에서 게임 폴더를 찾지 못함";
  for (const FatImage::Entry& top : fat.list("")) {
    if (!top.dir) continue;
    for (const ImportVersion& v : kVersions) {
      if (upper(top.path) != upper(v.root) || ver) continue;
      for (const FatImage::Entry& e : fat.list(top.path)) {
        if (e.dir || upper(e.path) != upper(v.exe)) continue;
        uint32_t crc = 0;
        if (e.size == v.exe_size) fat.read(e, [&](const uint8_t* p, size_t n) { crc = crc32(p, n, crc); });
        if (e.size == v.exe_size && crc == v.exe_crc) {
          ver = &v;
          root = top.path;
        } else {
          why = "지원하지 않는 판본 (" + top.path + "/" + e.path + " 크기 " + std::to_string(e.size) + ", CRC " +
                hex8(crc) + ")";
        }
      }
    }
  }
  if (!ver) throw FormatError(why);
  if (game != 0 && ver->game != game)
    throw FormatError("다른 게임의 데이터 (" + std::string(ver->name) + ": FT" + std::to_string(ver->game) + ")");

  // 2. 표의 파일이 모두 있는지 (쓰기 전에)
  std::map<std::string, FatImage::Entry> entries;
  for (FatImage::Entry& e : fat.walk(root))
    if (!e.dir) entries[upper(e.path)] = e;
  std::vector<std::pair<const ImportFile*, const FatImage::Entry*>> plan;
  uint64_t total = ver->exe_size;
  for (size_t i = 0; i < ver->file_count; ++i) {
    const ImportFile& f = ver->files[i];
    auto it = entries.find(upper(f.path));
    if (it == entries.end()) throw FormatError(std::string("이미지에 파일이 없음: ") + f.path);
    if (it->second.size != f.size)
      throw FormatError(std::string("이미지의 파일 크기가 다름: ") + f.path + " (" + std::to_string(it->second.size) +
                        ", 기대 " + std::to_string(f.size) + ")");
    plan.emplace_back(&f, &it->second);
    total += f.size;
  }
  const FatImage::Entry& exe = entries.at(upper(ver->exe));

  // 3. CD 음악 트랙
  const std::vector<CueTrack> cue = parse_cue(cue_text);
  if (bin.size() != ver->bin_size)
    throw FormatError("CD 이미지(Audio.bin) 크기가 다름: " + std::to_string(bin.size()) + " (기대 " +
                      std::to_string(ver->bin_size) + ")");
  struct Track {
    int number;
    uint64_t off, bytes;
  };
  std::vector<Track> tracks;
  for (size_t i = 0; i < cue.size(); ++i) {
    if (!cue[i].audio) continue;
    const uint64_t off = cue[i].frame * kSector;
    const uint64_t end = i + 1 < cue.size() ? cue[i + 1].frame * kSector : bin.size();
    if (end > bin.size() || end <= off) throw FormatError("CD 이미지: 트랙 위치가 파일 밖");
    tracks.push_back({cue[i].number, off, end - off});
    total += end - off;
  }
  if (static_cast<int>(tracks.size()) != ver->tracks)
    throw FormatError("CD 이미지: 음악 트랙 수가 다름 (" + std::to_string(tracks.size()) + ", 기대 " +
                      std::to_string(ver->tracks) + ")");

  // 4. out.part에 쓰기
  std::filesystem::path tmp = out;
  tmp += ".part";
  std::error_code ec;
  std::filesystem::remove_all(tmp, ec);
  ImportResult res;
  res.version = ver;
  uint64_t done = 0;
  auto step = [&](uint64_t n) {
    done += n;
    if (progress && !progress(done, total)) throw FormatError("취소");
  };
  try {
    std::filesystem::create_directories(tmp);
    auto copy = [&](const FatImage::Entry& e, const std::string& rel) {
      OutFile o(tmp / std::filesystem::u8path(rel));
      fat.read(e, [&](const uint8_t* p, size_t n) {
        o.write(p, n);
        step(n);
      });
      o.close();
      ++res.files;
      res.bytes += e.size;
    };
    for (const auto& [f, e] : plan) copy(*e, f->path);
    copy(exe, "Ft.exe");
    std::vector<uint8_t> buf;
    for (const Track& t : tracks) {
      if (t.bytes > 0xFFFFFFFFull - 36) throw FormatError("CD 이미지: 트랙이 너무 김");
      OutFile o(tmp / music_name(t.number));
      uint8_t h[44];
      wav_header(h, static_cast<uint32_t>(t.bytes));
      o.write(h, sizeof h);
      for (uint64_t at = 0; at < t.bytes;) {
        const size_t n = static_cast<size_t>(std::min<uint64_t>(t.bytes - at, 1u << 20));
        buf.resize(n);
        bin.read(t.off + at, buf.data(), n);
        o.write(buf.data(), n);
        at += n;
        step(n);
      }
      o.close();
      ++res.files;
      res.bytes += t.bytes + sizeof h;
    }
    // 도장은 마지막에 (도장이 있으면 다 꺼낸 것)
    {
      std::ostringstream s;
      s << "ftimport " << kStampVersion << "\nversion " << ver->name << "\ngame " << ver->game << "\nfiles "
        << res.files << "\nbytes " << res.bytes << "\ntracks " << tracks.size() << "\n";
      const std::string t = s.str();
      OutFile o(tmp / kStamp);
      o.write(t.data(), t.size());
      o.close();
    }
    std::filesystem::remove_all(out);
    std::filesystem::rename(tmp, out);
  } catch (...) {
    std::filesystem::remove_all(tmp, ec);
    throw;
  }
  return res;
}

ImportOptions parse_import_options(const std::string& text, ImportOptions o) {
  std::string t = text;
  for (char& c : t)
    if (c == ',' || c == '=' || c == '\r') c = ' ';
  std::istringstream in(t);
  std::string k;
  int v = 0;
  while (in >> k >> v) {
    if (k == "voice") o.voice = v != 0;
    else if (k == "hard") o.hard = v != 0;
  }
  return o;
}

ImportOptions load_import_options(const std::filesystem::path& dir) {
  std::ifstream f(dir / "ftoptions.txt");
  const std::string t((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  return parse_import_options(t);
}

void save_import_options(const std::filesystem::path& dir, const ImportOptions& o) {
  std::ofstream f(dir / "ftoptions.txt", std::ios::trunc);
  f << "voice " << (o.voice ? 1 : 0) << "\nhard " << (o.hard ? 1 : 0) << "\n";
  if (!f) throw FormatError("설정을 저장하지 못함");
}

bool apply_import_overlays(GameFS& fs) {
  const std::filesystem::path dir = fs.root();
  std::ifstream f(dir / kStamp);
  if (!f) return false;
  int game = 0;
  std::string k, v;
  while (f >> k >> v)
    if (k == "game") game = std::atoi(v.c_str());
  ImportOptions o = load_import_options(dir);
  if (const char* env = std::getenv("FT_IMPORT")) o = parse_import_options(env, o);
  // 폴더 이름은 이미지에 적힌 대소문자 그대로: 대소문자 무시로 찾는다
  auto sub = [&](const char* name) -> std::filesystem::path {
    std::error_code ec;
    for (const auto& e : std::filesystem::directory_iterator(dir, ec))
      if (e.is_directory(ec) && upper(e.path().filename().string()) == name) return e.path();
    return {};
  };
  auto overlay = [&](const char* name, const char* prefix) {
    const std::filesystem::path p = sub(name);
    if (!p.empty()) fs.add_overlay(p, prefix);
  };
  if (game == 1) {
    if (o.hard) overlay("DATH", "Data");
    overlay(o.voice ? "EVNTV" : "EVNTN", "Data");  // 이미지의 Data에는 이벤트가 없다
  } else if (game == 2) {
    if (o.voice) overlay("VDAT", "DATA");
  }
  return true;
}

// ---------------------------------------------------------------- store ZIP

namespace {
void put16(std::vector<uint8_t>& b, uint32_t v) {
  b.push_back(static_cast<uint8_t>(v));
  b.push_back(static_cast<uint8_t>(v >> 8));
}
void put32(std::vector<uint8_t>& b, uint32_t v) {
  put16(b, v & 0xFFFF);
  put16(b, v >> 16);
}
}  // namespace

void write_store_zip(const std::filesystem::path& dir, const std::filesystem::path& zip_path,
                     const ImportProgress& progress) {
  std::vector<std::pair<std::string, std::filesystem::path>> files;
  uint64_t total = 0;
  for (const auto& e : std::filesystem::recursive_directory_iterator(dir)) {
    if (!e.is_regular_file()) continue;
    const auto u8 = std::filesystem::relative(e.path(), dir).generic_u8string();
    files.emplace_back(std::string(u8.begin(), u8.end()), e.path());
    total += e.file_size();
  }
  std::sort(files.begin(), files.end());
  if (files.size() >= 0xFFFF) throw FormatError("ZIP: 파일이 너무 많음");
  if (total + files.size() * 200 >= 0xFFFFFFFFull) throw FormatError("ZIP: 4GB를 넘음 (ZIP 없이 폴더로 옮기세요)");
  std::FILE* f = nullptr;
#ifdef _WIN32
  f = _wfopen(zip_path.c_str(), L"wb");
#else
  f = std::fopen(zip_path.c_str(), "wb");
#endif
  if (!f) throw FormatError("ZIP을 만들지 못함: " + zip_path.string());
  std::unique_ptr<std::FILE, int (*)(std::FILE*)> guard(f, &std::fclose);
  uint64_t pos = 0;  // ftell은 Windows에서 2GB까지라 직접 센다
  auto write = [&](const void* p, size_t n) {
    if (n && std::fwrite(p, 1, n, f) != n) throw FormatError("ZIP을 쓰지 못함 (저장 공간을 확인하세요)");
    pos += n;
  };
  std::vector<uint8_t> central;
  uint64_t done = 0;
  std::vector<uint8_t> buf(1 << 20);
  for (const auto& [name, path] : files) {
    // 내용을 먼저 읽어 CRC를 구한다 (머리에 크기·CRC를 적기 위해 두 번 읽음)
    uint32_t crc = 0;
    uint64_t size = 0;
    {
      std::ifstream in(path, std::ios::binary);
      while (in) {
        in.read(reinterpret_cast<char*>(buf.data()), static_cast<std::streamsize>(buf.size()));
        const size_t n = static_cast<size_t>(in.gcount());
        crc = crc32(buf.data(), n, crc);
        size += n;
      }
    }
    const uint64_t off = pos;
    std::vector<uint8_t> h;
    put32(h, 0x04034B50);
    put16(h, 10);
    put16(h, 0x0800);  // UTF-8 이름
    put16(h, 0);       // store
    put16(h, 0);
    put16(h, 0x21);    // 1980-01-01
    put32(h, crc);
    put32(h, static_cast<uint32_t>(size));
    put32(h, static_cast<uint32_t>(size));
    put16(h, static_cast<uint32_t>(name.size()));
    put16(h, 0);
    write(h.data(), h.size());
    write(name.data(), name.size());
    std::ifstream in(path, std::ios::binary);
    while (in) {
      in.read(reinterpret_cast<char*>(buf.data()), static_cast<std::streamsize>(buf.size()));
      const size_t n = static_cast<size_t>(in.gcount());
      write(buf.data(), n);
      done += n;
      if (progress && !progress(done, total)) throw FormatError("취소");
    }
    put32(central, 0x02014B50);
    put16(central, 0x031E);  // 만든 곳: Unix, 3.0
    put16(central, 10);
    put16(central, 0x0800);
    put16(central, 0);
    put16(central, 0);
    put16(central, 0x21);
    put32(central, crc);
    put32(central, static_cast<uint32_t>(size));
    put32(central, static_cast<uint32_t>(size));
    put16(central, static_cast<uint32_t>(name.size()));
    put16(central, 0);
    put16(central, 0);
    put16(central, 0);
    put16(central, 0);
    put32(central, 0x81A40000u);  // -rw-r--r--
    put32(central, static_cast<uint32_t>(off));
    central.insert(central.end(), name.begin(), name.end());
  }
  const uint64_t cd_off = pos;
  write(central.data(), central.size());
  std::vector<uint8_t> end;
  put32(end, 0x06054B50);
  put16(end, 0);
  put16(end, 0);
  put16(end, static_cast<uint32_t>(files.size()));
  put16(end, static_cast<uint32_t>(files.size()));
  put32(end, static_cast<uint32_t>(central.size()));
  put32(end, static_cast<uint32_t>(cd_off));
  put16(end, 0);
  write(end.data(), end.size());
  if (std::fclose(guard.release()) != 0) throw FormatError("ZIP을 쓰지 못함 (저장 공간을 확인하세요)");
}

void extract_store_zip(Source& zip, const std::filesystem::path& out, const ImportProgress& progress) {
  const uint64_t zsize = zip.size();
  if (zsize < 22) throw FormatError("ZIP이 아님");
  // 끝 레코드 (주석 최대 64KB)
  const uint64_t tail_n = std::min<uint64_t>(zsize, 22 + 0xFFFF);
  std::vector<uint8_t> tail(static_cast<size_t>(tail_n));
  zip.read(zsize - tail_n, tail.data(), tail.size());
  size_t e = std::string::npos;
  for (size_t i = tail.size() - 22 + 1; i-- > 0;)
    if (u32le(tail.data() + i) == 0x06054B50) {
      e = i;
      break;
    }
  if (e == std::string::npos) throw FormatError("ZIP이 아님 (끝 레코드 없음)");
  const uint32_t count = u16le(tail.data() + e + 10);
  const uint32_t cd_size = u32le(tail.data() + e + 12), cd_off = u32le(tail.data() + e + 16);
  if (count == 0xFFFF || cd_off == 0xFFFFFFFFu) throw FormatError("ZIP64는 지원하지 않음");
  if (static_cast<uint64_t>(cd_off) + cd_size > zsize) throw FormatError("ZIP이 잘림");
  std::vector<uint8_t> cd(cd_size);
  zip.read(cd_off, cd.data(), cd.size());
  struct Item {
    std::string name;
    uint32_t crc, size, local;
  };
  std::vector<Item> items;
  uint64_t total = 0;
  for (size_t at = 0, i = 0; i < count; ++i) {
    if (at + 46 > cd.size() || u32le(cd.data() + at) != 0x02014B50) throw FormatError("ZIP 목록이 망가짐");
    const uint8_t* c = cd.data() + at;
    const uint32_t method = u16le(c + 10), nlen = u16le(c + 28), xlen = u16le(c + 30), clen = u16le(c + 32);
    if (at + 46 + nlen > cd.size()) throw FormatError("ZIP 목록이 망가짐");
    Item it{std::string(reinterpret_cast<const char*>(c + 46), nlen), u32le(c + 16), u32le(c + 24), u32le(c + 42)};
    at += 46 + nlen + xlen + clen;
    if (!it.name.empty() && it.name.back() == '/') continue;  // 폴더
    if (method != 0 || u32le(c + 20) != it.size)
      throw FormatError("압축된 ZIP은 지원하지 않음: " + it.name + " (PC 도구 ftimport --zip으로 만든 ZIP을 쓰세요)");
    if (it.name.find("..") != std::string::npos || it.name[0] == '/' || it.name.find(':') != std::string::npos)
      throw FormatError("ZIP 안의 경로가 올바르지 않음: " + it.name);
    total += it.size;
    items.push_back(std::move(it));
  }
  std::filesystem::path tmp = out;
  tmp += ".part";
  std::error_code ec;
  std::filesystem::remove_all(tmp, ec);
  uint64_t done = 0;
  try {
    std::vector<uint8_t> buf;
    for (const Item& it : items) {
      uint8_t lh[30];
      zip.read(it.local, lh, sizeof lh);
      if (u32le(lh) != 0x04034B50) throw FormatError("ZIP 항목이 망가짐: " + it.name);
      const uint64_t data = static_cast<uint64_t>(it.local) + 30 + u16le(lh + 26) + u16le(lh + 28);
      OutFile o(tmp / std::filesystem::u8path(it.name));
      uint32_t crc = 0;
      for (uint64_t at = 0; at < it.size;) {
        const size_t n = static_cast<size_t>(std::min<uint64_t>(it.size - at, 1u << 20));
        buf.resize(n);
        zip.read(data + at, buf.data(), n);
        crc = crc32(buf.data(), n, crc);
        o.write(buf.data(), n);
        at += n;
        done += n;
        if (progress && !progress(done, total)) throw FormatError("취소");
      }
      o.close();
      if (crc != it.crc) throw FormatError("ZIP 내용이 망가짐 (CRC): " + it.name);
    }
    std::filesystem::remove_all(out);
    std::filesystem::rename(tmp, out);
  } catch (...) {
    std::filesystem::remove_all(tmp, ec);
    throw;
  }
}

namespace {
bool ends_with_ci(const std::string& s, const char* suf) {
  const std::string u = upper(s), t = upper(suf);
  return u.size() >= t.size() && u.compare(u.size() - t.size(), t.size(), t) == 0;
}
int depth_of(const std::string& rel) { return static_cast<int>(std::count(rel.begin(), rel.end(), '/')); }
std::string parent_of(const std::string& rel) {
  const size_t p = rel.rfind('/');
  return p == std::string::npos ? std::string() : rel.substr(0, p);
}
std::string name_of(const std::string& rel) {
  const size_t p = rel.rfind('/');
  return p == std::string::npos ? rel : rel.substr(p + 1);
}
// 가장 얕은 곳의 이름이 맞는 파일
const PickedFile* shallowest(const std::vector<PickedFile>& files, const std::function<bool(const PickedFile&)>& ok,
                             int max_depth) {
  const PickedFile* best = nullptr;
  for (const PickedFile& f : files)
    if (depth_of(f.rel) <= max_depth && ok(f) && (!best || depth_of(f.rel) < depth_of(best->rel))) best = &f;
  return best;
}
std::string read_all(Source& s) {
  if (s.size() > (1u << 20)) throw FormatError("cue 파일이 너무 큼");
  std::string t(static_cast<size_t>(s.size()), '\0');
  if (!t.empty()) s.read(0, t.data(), t.size());
  return t;
}
std::unique_ptr<Source> open_picked(const PickedFile& f) {
  std::unique_ptr<Source> s = f.open ? f.open() : nullptr;
  if (!s) throw FormatError("파일을 열지 못함: " + f.rel);
  return s;
}
struct BundlePick {
  const PickedFile *image = nullptr, *cue = nullptr, *bin = nullptr;
};
BundlePick find_bundle_picked(const std::vector<PickedFile>& files) {
  BundlePick b;
  b.image = shallowest(files, [](const PickedFile& f) { return ends_with_ci(f.rel, ".img"); }, 3);
  b.cue = shallowest(files, [](const PickedFile& f) { return ends_with_ci(f.rel, ".cue"); }, 3);
  if (!b.image || !b.cue) return {};
  // cue의 FILE "…" (없으면 cue와 같은 폴더의 .bin 하나)
  std::string bin_name;
  try {
    std::istringstream in(read_all(*open_picked(*b.cue)));
    std::string line;
    while (std::getline(in, line)) {
      const size_t q1 = line.find('"'), q2 = line.rfind('"');
      if (upper(line).rfind("FILE", 0) == 0 && q1 != std::string::npos && q2 > q1) {
        bin_name = line.substr(q1 + 1, q2 - q1 - 1);
        break;
      }
    }
  } catch (const FormatError&) {
  }
  const std::string dir = parent_of(b.cue->rel);
  for (const PickedFile& f : files) {
    if (parent_of(f.rel) != dir) continue;
    if (bin_name.empty() ? ends_with_ci(f.rel, ".bin") : upper(name_of(f.rel)) == upper(bin_name)) {
      b.bin = &f;
      break;
    }
  }
  if (!b.bin) return {};
  return b;
}
const PickedFile* find_stamp_picked(const std::vector<PickedFile>& files) {
  return shallowest(files, [](const PickedFile& f) { return upper(name_of(f.rel)) == upper(kStamp); }, 3);
}
const PickedFile* find_zip_picked(const std::vector<PickedFile>& files) {
  return shallowest(files, [](const PickedFile& f) { return ends_with_ci(f.rel, ".zip"); }, 3);
}
// staging(검사를 마친 폴더)을 out으로 바꾼다
void replace_dir(const std::filesystem::path& staging, const std::filesystem::path& out) {
  std::error_code ec;
  std::filesystem::remove_all(out, ec);
  std::filesystem::rename(staging, out);
}
void check_staged(const std::filesystem::path& staging, int game) {
  std::string why;
  const ImportVersion* v = check_imported(staging, &why);
  std::error_code ec;
  if (!v) {
    std::filesystem::remove_all(staging, ec);
    throw FormatError("가져온 데이터가 올바르지 않음: " + why);
  }
  if (game != 0 && v->game != game) {
    std::filesystem::remove_all(staging, ec);
    throw FormatError("다른 게임의 데이터 (" + std::string(v->name) + ": FT" + std::to_string(v->game) + ")");
  }
}
}  // namespace

PickedKind classify_picked(const std::vector<PickedFile>& files) {
  if (find_bundle_picked(files).image) return PickedKind::Bundle;
  if (find_stamp_picked(files)) return PickedKind::Folder;
  if (find_zip_picked(files)) return PickedKind::Zip;
  return PickedKind::None;
}

ImportResult import_picked(const std::vector<PickedFile>& files, const std::filesystem::path& out, int game,
                           const ImportProgress& progress) {
  std::filesystem::path staging = out;
  staging += ".new";
  std::error_code ec;
  if (const BundlePick b = find_bundle_picked(files); b.image) {
    auto image = open_picked(*b.image);
    auto cue = open_picked(*b.cue);
    auto bin = open_picked(*b.bin);
    return import_bundle(*image, *bin, read_all(*cue), out, game, progress);
  }
  if (const PickedFile* stamp = find_stamp_picked(files)) {
    // 꺼낸 폴더: 도장이 있는 폴더 아래를 그대로 복사
    const std::string base = parent_of(stamp->rel);
    const std::string prefix = base.empty() ? std::string() : base + "/";
    uint64_t total = 0, done = 0;
    for (const PickedFile& f : files)
      if (f.rel.compare(0, prefix.size(), prefix) == 0) total += f.size;
    std::filesystem::path tmp = staging;
    tmp += ".part";
    std::filesystem::remove_all(tmp, ec);
    std::filesystem::remove_all(staging, ec);
    ImportResult res;
    try {
      std::vector<uint8_t> buf;
      for (const PickedFile& f : files) {
        if (f.rel.compare(0, prefix.size(), prefix) != 0) continue;
        const std::string rel = f.rel.substr(prefix.size());
        if (rel.find("..") != std::string::npos) continue;
        auto src = open_picked(f);
        OutFile o(tmp / std::filesystem::u8path(rel));
        const uint64_t n_all = src->size();
        for (uint64_t at = 0; at < n_all;) {
          const size_t n = static_cast<size_t>(std::min<uint64_t>(n_all - at, 1u << 20));
          buf.resize(n);
          src->read(at, buf.data(), n);
          o.write(buf.data(), n);
          at += n;
          done += n;
          if (progress && !progress(done, total)) throw FormatError("취소");
        }
        o.close();
        ++res.files;
        res.bytes += n_all;
      }
      std::filesystem::rename(tmp, staging);
    } catch (...) {
      std::filesystem::remove_all(tmp, ec);
      throw;
    }
    check_staged(staging, game);
    res.version = check_imported(staging);
    replace_dir(staging, out);
    return res;
  }
  if (const PickedFile* z = find_zip_picked(files)) {
    auto src = open_picked(*z);
    std::filesystem::remove_all(staging, ec);
    extract_store_zip(*src, staging, progress);
    check_staged(staging, game);
    ImportResult res;
    res.version = check_imported(staging);
    res.bytes = src->size();
    replace_dir(staging, out);
    return res;
  }
  throw FormatError("고른 곳에서 이미지 묶음(image.img, DosBox\\CD\\Audio.cue·Audio.bin)이나 PC 도구로 꺼낸 데이터(ftimport.txt, ZIP)를 찾지 못함");
}

std::filesystem::path imported_fonts(const std::filesystem::path& dir) {
  const auto fdir = dir / "fonts";
  std::ifstream f(fdir / "fonts.txt");
  std::string k, v;
  if (!(f >> k >> v) || k != "ftfonts" || v != "1") return {};
  size_t n = 0;
  std::string name;
  uint64_t size = 0;
  while (f >> name >> size) {
    std::error_code ec;
    if (name.find('/') != std::string::npos || name.find('\\') != std::string::npos ||
        std::filesystem::file_size(fdir / std::filesystem::u8path(name), ec) != size || ec)
      return {};
    ++n;
  }
  return n ? fdir : std::filesystem::path{};
}

const ImportVersion* check_imported(const std::filesystem::path& dir, std::string* why) {
  auto fail = [&](const std::string& m) -> const ImportVersion* {
    if (why) *why = m;
    return nullptr;
  };
  std::ifstream f(dir / kStamp);
  if (!f) return fail("가져온 데이터가 없음");
  std::map<std::string, std::string> kv;
  std::string k, v;
  while (f >> k >> v) kv[k] = v;
  if (kv["ftimport"] != std::to_string(kStampVersion)) return fail("도장 형식이 다름");
  const ImportVersion* ver = find_import_version(kv["version"]);
  if (!ver) return fail("알 수 없는 판본: " + kv["version"]);
  std::error_code ec;
  auto size_is = [&](const std::filesystem::path& p, uint64_t want) {
    const uint64_t s = std::filesystem::file_size(p, ec);
    return !ec && s == want;
  };
  for (size_t i = 0; i < ver->file_count; ++i)
    if (!size_is(dir / std::filesystem::u8path(ver->files[i].path), ver->files[i].size))
      return fail(std::string("파일이 없거나 크기가 다름: ") + ver->files[i].path);
  if (!size_is(dir / "Ft.exe", ver->exe_size)) return fail("Ft.exe가 없거나 크기가 다름");
  for (int t = 2; t < 2 + ver->tracks; ++t) {
    // 원음 WAV 또는 PC 도구가 압축한 OGG (ftimport --ogg)
    std::string name = music_name(t);
    uint64_t s = std::filesystem::file_size(dir / name, ec);
    if (ec) {
      name.replace(name.size() - 3, 3, "ogg");
      s = std::filesystem::file_size(dir / name, ec);
    }
    if (ec || s <= 44) return fail("음악 파일이 없음: " + music_name(t));
  }
  return ver;
}

}  // namespace ft
