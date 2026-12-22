// 소리: WAV 효과음, OGG BGM(CD 트랙), 믹서, 원본 규칙의 BGM·효과음 제어.
//
// 원본 (FT1):
//   BGM   FUN_004123b2(n): CD 트랙 n+2 (음원 설정이 MIDI면 midi\bgm%02d[_gs].mid). n < 0 = 정지.
//         CD 트랙은 MUSIC\Track%02d.ogg로 들어 있다 (Win10 패치의 OGG-WinMM이 CD를 대신함).
//         곡이 끝나면 매 프레임 확인(FUN_00401000)으로 다시 재생 → 반복.
//   페이드 FUN_00419a1b(ms, dir) + WM_TIMER: ms/50 간격마다 시작 시 정한 한 걸음
//         (나갈 때 −ceil(현재/32), 들어올 때 +ceil((최대−현재)/32))씩, 0이나 최대에서 멈춤. ms = 0이면 즉시.
//   효과음 FUN_00436674(path, 0, loop): 채널 하나. 새 소리가 이전 소리를 멈춘다. 이름이 비면 멈추기만.
// 믹서는 SDL 없이 PCM을 만들고, 플랫폼 계층이 오디오 장치로 보낸다.
#pragma once

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "core/bytes.h"

namespace ft {

class GameFS;

struct PcmSound {
  int rate = 22050;
  int channels = 1;
  std::vector<int16_t> samples;  // 채널 교차
};

// PCM WAV (8비트 부호 없음, 16비트). 아니면 FormatError
PcmSound load_wav(const Bytes& data);

// 배경 음악 스트림 (CD 트랙)
class BgmStream {
 public:
  virtual ~BgmStream() = default;
  virtual int rate() const = 0;
  virtual int channels() const = 0;
  // 교차 샘플로 frames개까지. 끝이면 0
  virtual int read(int16_t* out, int frames) = 0;
  virtual void rewind() = 0;
};

// OGG Vorbis (stb_vorbis). 파일 전체를 메모리에 두고 필요한 만큼 디코딩한다
class OggStream : public BgmStream {
 public:
  static std::unique_ptr<OggStream> open(Bytes data);  // 실패하면 nullptr
  ~OggStream() override;
  int rate() const override { return rate_; }
  int channels() const override { return channels_; }
  int read(int16_t* out, int frames) override;
  void rewind() override;

 private:
  OggStream() = default;
  Bytes data_;
  void* vorbis_ = nullptr;
  int rate_ = 0, channels_ = 0;
};

// 16비트 PCM WAV를 파일에서 조금씩 읽는다 (가져온 CD 트랙 MUSIC/TrackNN.wav: 트랙 하나가 수십 MB)
class WavStream : public BgmStream {
 public:
  static std::unique_ptr<WavStream> open(const std::filesystem::path& path);  // 실패하면 nullptr
  ~WavStream() override;
  int rate() const override { return rate_; }
  int channels() const override { return channels_; }
  int read(int16_t* out, int frames) override;
  void rewind() override { pos_ = 0; }

 private:
  WavStream() = default;
  std::FILE* f_ = nullptr;
  uint64_t data_off_ = 0, frames_ = 0, pos_ = 0;
  int rate_ = 0, channels_ = 0;
};

// 44100 Hz 스테레오 16비트 믹서. render는 오디오 스레드에서 불린다
class Mixer {
 public:
  static constexpr int kRate = 44100;

  void play_sfx(std::shared_ptr<const PcmSound> s, bool loop, float gain = 1.0f);
  void stop_sfx();
  bool sfx_playing();  // 효과음 채널이 재생 중 (검증용)
  // 따로 된 버퍼처럼 겹쳐 나는 소리 (전투 효과음). 같은 key가 재생 중이면 처음부터 다시
  void play_voice(const std::string& key, std::shared_ptr<const PcmSound> s, float gain = 1.0f);
  void stop_voice(const std::string& key);
  bool voice_playing(const std::string& key);  // 검증용
  // loop: 끝나면 처음부터 반복 (아니면 끝에서 멈춤: 비주얼 장면의 FUN_00406aa6)
  void play_bgm(std::unique_ptr<BgmStream> s, bool loop = true);
  void stop_bgm();
  void set_bgm_volume(float v);  // 0..1
  bool bgm_playing();
  void render(int16_t* out, int frames);

 private:
  std::mutex m_;
  std::shared_ptr<const PcmSound> sfx_;
  bool sfx_loop_ = false;
  float sfx_gain_ = 1.0f;
  double sfx_pos_ = 0;
  struct Voice {
    std::string key;
    std::shared_ptr<const PcmSound> s;
    double pos = 0;
    float gain = 1.0f;
  };
  std::vector<Voice> voices_;
  std::unique_ptr<BgmStream> bgm_;
  bool bgm_loop_ = true;
  std::vector<int16_t> bgm_buf_;
  size_t bgm_have_ = 0;  // bgm_buf_ 안의 프레임 수
  double bgm_pos_ = 0;   // bgm_buf_ 안의 위치 (소스 프레임)
  float bgm_vol_ = 1.0f;
};

// 원본 규칙의 소리 제어 (게임 쪽). 믹서가 없으면 상태만 바꾼다
class SoundSystem {
 public:
  SoundSystem(const GameFS& fs, Mixer* mixer) : fs_(fs), mixer_(mixer) {}

  void bgm(int n, bool loop = true);         // op 0E (loop false = 한 번만: 비주얼 장면 FUN_00406aa6)
  bool bgm_playing() const;                  // DAT_00453130 (믹서가 없으면 false)
  void bgm_fade(int ms, int dir, uint32_t now);  // op 0F (dir 0 = 나감, 그 밖 = 들어옴)
  bool bgm_fading() const { return step_ != 0; }
  int last_fade_dir() const { return fade_dir_; }  // DAT_00462488
  // op 10 ('*' 앞 = 반복, 빈 이름 = 멈춤). volume: DirectSound 단위(1/100 dB, 0 = 원래 크기)
  void sound(const std::string& name, int volume = 0);
  // DirectSound 버퍼 하나의 재생 (FUN_00436610): 효과음 채널과 따로, 같은 이름은 처음부터 다시
  // volume: SetVolume 값 (1/100 dB, 0 = 원래 크기)
  void voice(const std::string& name, int volume = 0);
  // 엔진 보정: 음성 패치(ft1/ft2-voice-patch)는 대사 음성을 op 10 효과음(하위 폴더 이름 'stage02\guild\20')으로
  // 튼다. 원본은 효과음 버퍼가 하나라 (1) 음성이 반복 효과음(EVENT02 교회 '*church' 같은 배경 소리)을 끊고
  // (2) 멈추는 명령이 없어 대화창이 닫혀도 끝까지 나온다 (패치 안내의 "알려진 문제" 2).
  // 엔진은 하위 폴더 이름의 효과음을 따로 된 음성 채널(kPatchVoice)로 틀고, 대화창이 모두 닫히면 멈춘다
  static bool is_patch_voice(const std::string& name) { return name.find_first_of("\\/") != std::string::npos; }
  // 패치 데이터가 밀린 음성: 맞는 파일 이름, 맞는 음성이 없으면 빈 이름 (글만)
  static std::string fix_patch_voice(const std::string& name);
  static constexpr const char* kPatchVoice = "patch-voice";
  void stop_voice_sfx();
  void update(uint32_t now);                 // WM_TIMER 대신 매 프레임
  int bgm_number() const { return bgm_; }

  static constexpr int kMaxVolume = 0xFFFF;  // auxGetVolume 최대값 (DAT_00453138)

 private:
  void apply_volume();
  std::shared_ptr<const PcmSound> load_sfx(const std::string& name);

  const GameFS& fs_;
  Mixer* mixer_;
  int bgm_ = -1;          // DAT_00452830
  int volume_ = kMaxVolume;  // DAT_00460b08
  int step_ = 0;          // DAT_0045313c
  int fade_dir_ = 0;
  uint32_t interval_ = 0, last_tick_ = 0;
  std::vector<std::pair<std::string, std::shared_ptr<const PcmSound>>> sfx_cache_;
};

}  // namespace ft
