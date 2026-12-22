#include "game/exetext.h"

#include <cstdio>
#include <cstdlib>
#include <memory>
#include <unordered_map>
#include <vector>

#include "core/gamefs.h"
#include "core/pe.h"

namespace ft {

namespace {

struct State {
  std::unique_ptr<PeImage> exe;
  std::string root;  // 읽은 게임 폴더
  bool ft2 = false;
  std::unordered_map<uint64_t, std::string> cache;  // (주소 << 20 | 길이) → 글. 노드라 c_str()이 변하지 않음
  int misses = 0;
};

State& st() {
  static State s;
  return s;
}

void miss(const ExeStr& s) {
  State& g = st();
  ++g.misses;
  if (g.misses <= 8)
    std::fprintf(stderr, "exetext: 글을 읽지 못함 (FT1 %08X, FT2 %08X, %u바이트, exe %s)\n", s.ft1, s.ft2, s.len,
                 g.exe ? (g.ft2 ? "FT2" : "FT1") : "없음");
  if (const char* log = std::getenv("FT_EXETEXT_LOG")) {  // 검증: 읽지 못한 글을 파일에 모은다
    if (std::FILE* f = std::fopen(log, "a")) {
      std::fprintf(f, "%s %08X %08X %u\n", g.exe ? (g.ft2 ? "FT2" : "FT1") : "-", s.ft1, s.ft2, s.len);
      std::fclose(f);
    }
  }
  if (std::getenv("FT_EXETEXT_STRICT")) std::abort();
}

}  // namespace

const char* ExeStr::c() const {
  if (ft1 == 0 && ft2 == 0) return lit;
  State& g = st();
  const uint32_t va = g.ft2 ? ft2 : ft1;
  const uint32_t n = g.ft2 ? len2 : len;
  if (!g.exe || va == 0) {
    miss(*this);
    return "";
  }
  const uint64_t key = (static_cast<uint64_t>(va) << 20) | n;
  auto it = g.cache.find(key);
  if (it != g.cache.end()) return it->second.c_str();
  const uint8_t* p = g.exe->at_va(va, n);
  if (!p) {
    miss(*this);
    return "";
  }
  return g.cache.emplace(key, std::string(reinterpret_cast<const char*>(p), n)).first->second.c_str();
}

namespace exetext {

bool load(const GameFS& fs, bool ft2) {
  State& g = st();
  const auto u8root = fs.root().generic_u8string();
  const std::string root(u8root.begin(), u8root.end());
  if (g.exe && g.root == root) {
    if (g.ft2 != ft2) g.cache.clear();
    g.ft2 = ft2;
    return true;
  }
  auto data = fs.read("Ft.exe");
  if (!data) {
    std::fprintf(stderr, "exetext: %s에 Ft.exe가 없음\n", root.c_str());
    return false;
  }
  try {
    g.exe = std::make_unique<PeImage>(std::move(*data));
  } catch (const std::exception& e) {
    std::fprintf(stderr, "exetext: Ft.exe를 읽지 못함: %s\n", e.what());
    g.exe.reset();
    return false;
  }
  g.root = root;
  g.ft2 = ft2;
  g.cache.clear();
  return true;
}

bool loaded() { return st().exe != nullptr; }
bool is_ft2() { return st().ft2; }
const PeImage* exe() { return st().exe.get(); }
int misses() { return st().misses; }

namespace {
struct MenuNode {
  std::string text;
  int id = -1;
  bool popup = false;
  std::vector<MenuNode> sub;
};

// 표준 MENU 템플릿: MENUHEADER 4바이트 뒤 항목들. 항목 = 플래그 2바이트, 팝업(0x10)이 아니면 번호 2바이트,
// UTF-16 글. 팝업은 바로 뒤에 하위 항목이 오고, 0x80(MF_END)이 붙은 항목이 그 단계의 마지막
size_t parse_level(const uint8_t* d, size_t n, size_t p, std::vector<MenuNode>& out, int depth) {
  auto u16 = [&](size_t at) -> uint16_t {
    if (at + 2 > n) throw FormatError("exe: 메뉴가 잘림");
    return static_cast<uint16_t>(d[at] | (d[at + 1] << 8));
  };
  if (depth > 8) throw FormatError("exe: 메뉴가 너무 깊음");
  for (;;) {
    const uint16_t flags = u16(p);
    p += 2;
    MenuNode node;
    node.popup = (flags & 0x10) != 0;
    if (!node.popup) {
      node.id = u16(p);
      p += 2;
    }
    std::vector<uint16_t> w;
    for (uint16_t c; (c = u16(p)) != 0; p += 2) w.push_back(c);
    p += 2;
    node.text = utf16_to_cp949(w.data(), w.size());
    if (node.popup) p = parse_level(d, n, p, node.sub, depth + 1);
    out.push_back(std::move(node));
    if (flags & 0x80) return p;
  }
}

std::vector<MenuNode> parse_menu(const uint8_t* d, size_t n) {
  std::vector<MenuNode> root;
  parse_level(d, n, 4, root, 0);
  return root;
}

const std::vector<MenuNode>* menu_root() {
  State& g = st();
  static std::vector<MenuNode> cache;
  static const PeImage* cached_for = nullptr;
  if (!g.exe) return nullptr;
  if (cached_for != g.exe.get()) {
    cache.clear();
    if (auto r = g.exe->resource(4, 103)) cache = parse_menu(r->first, r->second);
    cached_for = g.exe.get();
  }
  return &cache;
}

const MenuNode* find_cmd(const std::vector<MenuNode>& v, int cmd, const MenuNode** parent, const MenuNode* self) {
  for (const MenuNode& m : v) {
    if (!m.popup && m.id == cmd) {
      if (parent) *parent = self;
      return &m;
    }
    if (m.popup)
      if (const MenuNode* r = find_cmd(m.sub, cmd, parent, &m)) return r;
  }
  return nullptr;
}

void menu_miss(int top, int cmd) {
  ++st().misses;
  std::fprintf(stderr, "exetext: 메뉴 글을 찾지 못함 (위 %d, 명령 %d)\n", top, cmd);
  if (const char* log = std::getenv("FT_EXETEXT_LOG"))
    if (std::FILE* f = std::fopen(log, "a")) {
      std::fprintf(f, "menu %d %d\n", top, cmd);
      std::fclose(f);
    }
  if (std::getenv("FT_EXETEXT_STRICT")) std::abort();
}
}  // namespace

std::string menu_item(int top, int cmd) {
  const auto* root = menu_root();
  if (root && top >= 0 && top < static_cast<int>(root->size()))
    if (const MenuNode* m = find_cmd((*root)[static_cast<size_t>(top)].sub, cmd, nullptr, nullptr)) return m->text;
  menu_miss(top, cmd);
  return "";
}

std::string menu_popup(int top, int cmd) {
  const auto* root = menu_root();
  if (root && top >= 0 && top < static_cast<int>(root->size())) {
    const MenuNode* parent = nullptr;
    if (find_cmd((*root)[static_cast<size_t>(top)].sub, cmd, &parent, nullptr) && parent) return parent->text;
  }
  menu_miss(top, cmd);
  return "";
}

}  // namespace exetext

}  // namespace ft
