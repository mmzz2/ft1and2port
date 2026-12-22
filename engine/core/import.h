// 원본 게임 가져오기 (공개 배포판: docs/PUBLIC_DIST_PLAN.md 3절).
//
// DOSBox 이미지 묶음(image.img + CD 이미지 Audio.cue/Audio.bin)에서 게임 폴더와 CD 음악을 꺼내
// 엔진이 읽는 게임 폴더를 만든다. 앱(안드로이드)과 PC 도구(fttool import)가 같이 쓴다.
//
// 꺼낸 폴더:
//   <게임 폴더의 하위 폴더들> (Save 제외)   Bmp, Data, Map, Midi, Sprite, Wave, …
//   Ft.exe                                  원본판 exe (FTO_O.EXE)
//   MUSIC/TrackNN.wav                       CD 음악 트랙 (44.1kHz 16비트 스테레오, 원음 그대로)
//   ftimport.txt                            가져온 데이터 도장 (판본, 파일 수, 크기 합)
#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "core/fatimage.h"
#include "core/gamefs.h"

namespace ft {

struct ImportFile {
  const char* path;  // 게임 폴더 기준 '/' 구분
  uint32_t size;
};

// 알려진 판본 (engine/core/import_table.inc, tools/gen_import_table.py로 만듦)
struct ImportVersion {
  const char* name;  // 묶음 이름 (예: FT2_Win95_260819)
  int game;          // 1 = FT1, 2 = FT2
  const char* root;  // 이미지 안 게임 폴더
  const char* exe;   // 가져올 exe (→ Ft.exe)
  uint32_t exe_size;
  uint32_t exe_crc;
  const ImportFile* files;
  size_t file_count;
  int tracks;         // CD 음악 트랙 수 (트랙 2부터)
  uint64_t bin_size;  // CD 이미지(Audio.bin) 크기
};

std::vector<const ImportVersion*> import_versions();
const ImportVersion* find_import_version(const std::string& name);

uint32_t crc32(const uint8_t* p, size_t n, uint32_t prev = 0);

struct CueTrack {
  int number = 0;
  bool audio = false;
  uint64_t frame = 0;  // INDEX 01 (1/75초 섹터, 섹터 = 2352바이트)
};
// FILE이 하나인 BINARY cue만. 맞지 않으면 FormatError
std::vector<CueTrack> parse_cue(const std::string& text);

// 묶음 폴더에서 image.img, Audio.cue, Audio.bin 찾기 (폴더 3단계 안쪽까지)
struct BundlePaths {
  std::filesystem::path image, cue, bin;
};
std::optional<BundlePaths> find_bundle(const std::filesystem::path& dir);

// 진행: 지금까지·전체 바이트. false를 돌려주면 멈춤 (FormatError "취소")
using ImportProgress = std::function<bool(uint64_t done, uint64_t total)>;

struct ImportResult {
  const ImportVersion* version = nullptr;
  size_t files = 0;   // exe, 음악 포함
  uint64_t bytes = 0;
};

// image·bin을 읽어 out에 게임 폴더를 만든다. game = 0이면 아무 게임, 1/2면 그 게임만.
// out은 먼저 out.part에 만든 뒤 바꾼다 (실패하면 out.part를 지우고 out은 그대로). 실패하면 FormatError (사용자에게 보일 문장)
ImportResult import_bundle(Source& image, Source& bin, const std::string& cue_text, const std::filesystem::path& out,
                           int game, const ImportProgress& progress = {});

// 판본 선택 (가져온 폴더의 ftoptions.txt: "voice 1\nhard 0")
//   voice: 음성 이벤트 (FT1 EvntV / FT2 VDAT). 끄면 FT1 EvntN, FT2 DATA 그대로 (음성 파일은 있어도 틀지 않음)
//   hard:  FT1 난이도 상향 패치 자료 (DatH: ITEM·MAGIC·RACE.DAT 등)
struct ImportOptions {
  bool voice = true;
  bool hard = false;
};
// "voice=0,hard=1" 또는 파일 내용 ("voice 0\nhard 1"). 모르는 항목은 무시, 빠진 항목은 base 값
ImportOptions parse_import_options(const std::string& text, ImportOptions base = {});
ImportOptions load_import_options(const std::filesystem::path& dir);
void save_import_options(const std::filesystem::path& dir, const ImportOptions& o);

// 가져온 폴더면(도장이 있으면) 판본대로 덧씌운다: FT1 [DatH →] EvntN/EvntV → Data, FT2 VDAT → DATA.
// 환경 변수 FT_IMPORT ("voice=0,hard=1")가 있으면 ftoptions.txt 위에 덮는다. 가져온 폴더가 아니면 false
bool apply_import_overlays(GameFS& fs);

// PC 도구(ftimport --zip)의 ZIP: 압축 없이 저장(store)만, ZIP64 없음 (4GB 미만)
// dir 안의 파일을 모두 zip_path에 쓴다 (경로는 dir 기준)
void write_store_zip(const std::filesystem::path& dir, const std::filesystem::path& zip_path,
                     const ImportProgress& progress = {});
// store ZIP을 out에 푼다 (out.part에 푼 뒤 바꿈). 압축(deflate)된 항목이나 CRC가 틀리면 FormatError
void extract_store_zip(Source& zip, const std::filesystem::path& out, const ImportProgress& progress = {});

// 사용자가 고른 폴더(안드로이드 SAF) 안의 파일. rel = 고른 폴더 기준 '/' 구분, open은 읽을 때 연다
struct PickedFile {
  std::string rel;
  uint64_t size = 0;
  std::function<std::unique_ptr<Source>()> open;
};
// 고른 것이 무엇인지: 이미지 묶음(*.img + *.cue + cue가 가리키는 bin, 3단계 안쪽까지),
// 꺼낸 폴더(ftimport.txt가 있는 폴더), PC 도구 ZIP(*.zip)
enum class PickedKind { None, Bundle, Folder, Zip };
PickedKind classify_picked(const std::vector<PickedFile>& files);
// 고른 것에서 out에 게임 폴더를 만든다. game = 1/2 (다른 게임이면 오류). 꺼낸 폴더·ZIP은 먼저 out.new에 만들어
// check_imported로 검사한 뒤 out과 바꾼다 (실패하면 out은 그대로). 실패하면 FormatError (사용자에게 보일 문장)
ImportResult import_picked(const std::vector<PickedFile>& files, const std::filesystem::path& out, int game,
                           const ImportProgress& progress = {});

// PC 도구가 원본 글꼴(이용자 PC의 Windows 글꼴)로 만든 dir/fonts (game/fontgen.h). fonts.txt에 적힌 파일이
// 모두 그 크기로 있으면 그 폴더, 아니면 빈 경로 (앱에 든 글꼴을 쓴다)
std::filesystem::path imported_fonts(const std::filesystem::path& dir);
// 꺼낸 폴더 검사 (앱 시작할 때): 도장, 표의 파일·크기, Ft.exe, 음악 트랙. 맞으면 판본, 아니면 nullptr과 이유
const ImportVersion* check_imported(const std::filesystem::path& dir, std::string* why = nullptr);

}  // namespace ft
