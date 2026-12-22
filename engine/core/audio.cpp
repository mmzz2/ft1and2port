#include "core/audio.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "core/gamefs.h"

#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"

namespace ft {

// ---------------------------------------------------------------- WAV

PcmSound load_wav(const Bytes& d) {
  if (d.size() < 12 || std::memcmp(d.data(), "RIFF", 4) != 0 || std::memcmp(d.data() + 8, "WAVE", 4) != 0) {
    throw FormatError("wav: RIFF/WAVE가 아님");
  }
  PcmSound s;
  int bits = 0, fmt = 0;
  bool have_fmt = false;
  size_t i = 12;
  while (i + 8 <= d.size()) {
    const uint32_t sz = rd_u32(d, i + 4);
    const size_t body = i + 8;
    if (std::memcmp(d.data() + i, "fmt ", 4) == 0) {
      fmt = rd_u16(d, body);
      s.channels = rd_u16(d, body + 2);
      s.rate = static_cast<int>(rd_u32(d, body + 4));
      bits = rd_u16(d, body + 14);
      have_fmt = true;
    } else if (std::memcmp(d.data() + i, "data", 4) == 0 && have_fmt) {
      const size_t n = std::min<size_t>(sz, d.size() - body);
      if (fmt != 1 || (bits != 8 && bits != 16) || s.channels < 1 || s.channels > 2) {
        throw FormatError("wav: PCM 8/16비트만 지원");
      }
      if (bits == 8) {
        s.samples.resize(n);
        for (size_t k = 0; k < n; ++k) s.samples[k] = static_cast<int16_t>((d[body + k] - 128) << 8);
      } else {
        s.samples.resize(n / 2);
        for (size_t k = 0; k < n / 2; ++k) s.samples[k] = rd_i16(d, body + k * 2);
      }
      return s;
    }
    i = body + sz + (sz & 1);
  }
  throw FormatError("wav: data 청크 없음");
}

// ---------------------------------------------------------------- OGG

std::unique_ptr<OggStream> OggStream::open(Bytes data) {
  std::unique_ptr<OggStream> s(new OggStream());
  s->data_ = std::move(data);
  int err = 0;
  stb_vorbis* v = stb_vorbis_open_memory(s->data_.data(), static_cast<int>(s->data_.size()), &err, nullptr);
  if (!v) return nullptr;
  const stb_vorbis_info info = stb_vorbis_get_info(v);
  s->vorbis_ = v;
  s->rate_ = static_cast<int>(info.sample_rate);
  s->channels_ = info.channels;
  return s;
}

OggStream::~OggStream() {
  if (vorbis_) stb_vorbis_close(static_cast<stb_vorbis*>(vorbis_));
}

int OggStream::read(int16_t* out, int frames) {
  return stb_vorbis_get_samples_short_interleaved(static_cast<stb_vorbis*>(vorbis_), channels_, out, frames * channels_);
}

void OggStream::rewind() { stb_vorbis_seek_start(static_cast<stb_vorbis*>(vorbis_)); }

// ---------------------------------------------------------------- WAV 스트림

std::unique_ptr<WavStream> WavStream::open(const std::filesystem::path& path) {
#ifdef _WIN32
  std::FILE* f = _wfopen(path.c_str(), L"rb");
#else
  std::FILE* f = std::fopen(path.c_str(), "rb");
#endif
  if (!f) return nullptr;
  std::unique_ptr<WavStream> s(new WavStream());
  s->f_ = f;
  uint8_t h[12];
  if (std::fread(h, 1, 12, f) != 12 || std::memcmp(h, "RIFF", 4) != 0 || std::memcmp(h + 8, "WAVE", 4) != 0)
    return nullptr;
  uint64_t at = 12;
  bool fmt_ok = false;
  for (;;) {
    uint8_t c[8];
    if (std::fread(c, 1, 8, f) != 8) return nullptr;
    const uint32_t sz = static_cast<uint32_t>(c[4] | (c[5] << 8) | (c[6] << 16)) | (static_cast<uint32_t>(c[7]) << 24);
    at += 8;
    if (std::memcmp(c, "fmt ", 4) == 0) {
      uint8_t b[16];
      if (sz < 16 || std::fread(b, 1, 16, f) != 16) return nullptr;
      const int fmt = b[0] | (b[1] << 8), bits = b[14] | (b[15] << 8);
      s->channels_ = b[2] | (b[3] << 8);
      s->rate_ = static_cast<int>(b[4] | (b[5] << 8) | (b[6] << 16) | (static_cast<uint32_t>(b[7]) << 24));
      if (fmt != 1 || bits != 16 || s->channels_ < 1 || s->channels_ > 2 || s->rate_ <= 0) return nullptr;
      fmt_ok = true;
    } else if (std::memcmp(c, "data", 4) == 0) {
      if (!fmt_ok) return nullptr;
      s->data_off_ = at;
      s->frames_ = sz / (2u * static_cast<uint32_t>(s->channels_));
      return s;
    }
    at += sz + (sz & 1);
#ifdef _WIN32
    if (_fseeki64(f, static_cast<long long>(at), SEEK_SET) != 0) return nullptr;
#else
    if (fseeko(f, static_cast<off_t>(at), SEEK_SET) != 0) return nullptr;
#endif
  }
}

WavStream::~WavStream() {
  if (f_) std::fclose(f_);
}

int WavStream::read(int16_t* out, int frames) {
  if (pos_ >= frames_ || frames <= 0) return 0;
  const uint64_t n = std::min<uint64_t>(static_cast<uint64_t>(frames), frames_ - pos_);
  const uint64_t off = data_off_ + pos_ * 2u * static_cast<uint64_t>(channels_);
#ifdef _WIN32
  if (_fseeki64(f_, static_cast<long long>(off), SEEK_SET) != 0) return 0;
#else
  if (fseeko(f_, static_cast<off_t>(off), SEEK_SET) != 0) return 0;
#endif
  const size_t got = std::fread(out, 2u * static_cast<size_t>(channels_), static_cast<size_t>(n), f_);
  // 파일은 리틀엔디언: 빅엔디언 기계는 없다고 본다 (x86, ARM)
  pos_ += got;
  return static_cast<int>(got);
}

// ---------------------------------------------------------------- Mixer

void Mixer::play_sfx(std::shared_ptr<const PcmSound> s, bool loop, float gain) {
  std::lock_guard<std::mutex> l(m_);
  sfx_ = std::move(s);
  sfx_loop_ = loop;
  sfx_gain_ = gain;
  sfx_pos_ = 0;
}

void Mixer::play_voice(const std::string& key, std::shared_ptr<const PcmSound> s, float gain) {
  std::lock_guard<std::mutex> l(m_);
  for (auto& v : voices_)
    if (v.key == key) {
      v.s = std::move(s);
      v.pos = 0;
      v.gain = gain;
      return;
    }
  if (voices_.size() >= 16) voices_.erase(voices_.begin());
  voices_.push_back(Voice{key, std::move(s), 0, gain});
}

void Mixer::stop_voice(const std::string& key) {
  std::lock_guard<std::mutex> l(m_);
  voices_.erase(std::remove_if(voices_.begin(), voices_.end(), [&](const Voice& v) { return v.key == key; }),
                voices_.end());
}

bool Mixer::voice_playing(const std::string& key) {
  std::lock_guard<std::mutex> l(m_);
  for (const auto& v : voices_)
    if (v.key == key) return true;
  return false;
}

bool Mixer::sfx_playing() {
  std::lock_guard<std::mutex> l(m_);
  return sfx_ != nullptr;
}

void Mixer::stop_sfx() {
  std::lock_guard<std::mutex> l(m_);
  sfx_.reset();
}

void Mixer::play_bgm(std::unique_ptr<BgmStream> s, bool loop) {
  std::lock_guard<std::mutex> l(m_);
  bgm_ = std::move(s);
  bgm_loop_ = loop;
  bgm_buf_.clear();
  bgm_have_ = 0;
  bgm_pos_ = 0;
}

void Mixer::stop_bgm() {
  std::lock_guard<std::mutex> l(m_);
  bgm_.reset();
}

void Mixer::set_bgm_volume(float v) {
  std::lock_guard<std::mutex> l(m_);
  bgm_vol_ = std::clamp(v, 0.0f, 1.0f);
}

bool Mixer::bgm_playing() {
  std::lock_guard<std::mutex> l(m_);
  return bgm_ != nullptr;
}

namespace {
inline int16_t clip(int v) { return static_cast<int16_t>(std::clamp(v, -32768, 32767)); }
// 교차 샘플 버퍼에서 위치 pos(소스 프레임)의 좌우 값 (선형 보간)
inline void sample_at(const int16_t* buf, size_t frames, int ch, double pos, int& l, int& r) {
  const size_t i = static_cast<size_t>(pos);
  const double f = pos - static_cast<double>(i);
  const size_t j = std::min(i + 1, frames - 1);
  auto at = [&](size_t k, int c) { return static_cast<double>(buf[k * ch + (ch == 2 ? c : 0)]); };
  l = static_cast<int>(at(i, 0) + (at(j, 0) - at(i, 0)) * f);
  r = static_cast<int>(at(i, 1) + (at(j, 1) - at(i, 1)) * f);
}
}  // namespace

void Mixer::render(int16_t* out, int frames) {
  std::lock_guard<std::mutex> lock(m_);
  std::fill(out, out + frames * 2, int16_t{0});
  // BGM
  if (bgm_) {
    const int ch = bgm_->channels();
    const double step = static_cast<double>(bgm_->rate()) / kRate;
    for (int k = 0; k < frames && bgm_; ++k) {
      while (bgm_pos_ + 1 >= static_cast<double>(bgm_have_)) {
        // 남은 마지막 프레임을 앞으로 옮기고 더 디코딩
        std::vector<int16_t> keep;
        if (bgm_have_ > 0) keep.assign(bgm_buf_.end() - ch, bgm_buf_.end());
        bgm_buf_.assign(keep.begin(), keep.end());
        bgm_pos_ -= bgm_have_ > 0 ? static_cast<double>(bgm_have_ - 1) : 0.0;
        const size_t base = bgm_buf_.size() / static_cast<size_t>(ch);
        bgm_buf_.resize((base + 4096) * static_cast<size_t>(ch));
        int got = bgm_->read(bgm_buf_.data() + base * ch, 4096);
        if (got <= 0 && !bgm_loop_) {  // 한 번만 재생: 끝
          bgm_.reset();
          break;
        }
        if (got <= 0) {  // 끝: 처음부터 (원본은 곡이 끝나면 다시 재생)
          bgm_->rewind();
          got = bgm_->read(bgm_buf_.data() + base * ch, 4096);
          if (got <= 0) {
            bgm_.reset();
            break;
          }
        }
        bgm_buf_.resize((base + static_cast<size_t>(got)) * ch);
        bgm_have_ = base + static_cast<size_t>(got);
      }
      if (!bgm_) break;
      int l, r;
      sample_at(bgm_buf_.data(), bgm_have_, ch, bgm_pos_, l, r);
      out[k * 2] = clip(out[k * 2] + static_cast<int>(l * bgm_vol_));
      out[k * 2 + 1] = clip(out[k * 2 + 1] + static_cast<int>(r * bgm_vol_));
      bgm_pos_ += step;
    }
  }
  // 효과음
  if (sfx_ && !sfx_->samples.empty()) {
    const PcmSound& s = *sfx_;
    const size_t n = s.samples.size() / static_cast<size_t>(s.channels);
    const double step = static_cast<double>(s.rate) / kRate;
    for (int k = 0; k < frames; ++k) {
      if (sfx_pos_ >= static_cast<double>(n)) {
        if (!sfx_loop_) {
          sfx_.reset();
          break;
        }
        sfx_pos_ -= static_cast<double>(n);
      }
      int l, r;
      sample_at(s.samples.data(), n, s.channels, sfx_pos_, l, r);
      out[k * 2] = clip(out[k * 2] + static_cast<int>(l * sfx_gain_));
      out[k * 2 + 1] = clip(out[k * 2 + 1] + static_cast<int>(r * sfx_gain_));
      sfx_pos_ += step;
    }
  }
  for (auto& v : voices_) {
    if (!v.s || v.s->samples.empty()) continue;
    const PcmSound& s = *v.s;
    const size_t n = s.samples.size() / static_cast<size_t>(s.channels);
    const double step = static_cast<double>(s.rate) / kRate;
    for (int k = 0; k < frames && v.pos < static_cast<double>(n); ++k) {
      int l, r;
      sample_at(s.samples.data(), n, s.channels, v.pos, l, r);
      if (v.gain != 1.0f) {
        l = static_cast<int>(static_cast<float>(l) * v.gain);
        r = static_cast<int>(static_cast<float>(r) * v.gain);
      }
      out[k * 2] = clip(out[k * 2] + l);
      out[k * 2 + 1] = clip(out[k * 2 + 1] + r);
      v.pos += step;
    }
  }
  voices_.erase(std::remove_if(voices_.begin(), voices_.end(),
                               [](const Voice& v) {
                                 return !v.s || v.pos >= static_cast<double>(v.s->samples.size() /
                                                                              static_cast<size_t>(v.s->channels));
                               }),
                voices_.end());
}

// ---------------------------------------------------------------- SoundSystem

void SoundSystem::apply_volume() {
  if (mixer_) mixer_->set_bgm_volume(static_cast<float>(volume_) / kMaxVolume);
}

bool SoundSystem::bgm_playing() const { return mixer_ && mixer_->bgm_playing(); }

void SoundSystem::bgm(int n, bool loop) {
  if (n < 0) {
    if (mixer_) mixer_->stop_bgm();
    bgm_ = -1;
  } else {
    char path[32];
    std::snprintf(path, sizeof path, "MUSIC/Track%02d.ogg", n + 2);  // CD 트랙 n+2
    bgm_ = n;
    if (mixer_) {
      // 엔진: OGG(개인판·PC 도구 압축)가 없으면 가져온 CD 트랙 원음 WAV
      auto data = fs_.read(path);
      std::unique_ptr<BgmStream> s;
      if (data) s = OggStream::open(std::move(*data));
      if (!s) {
        std::snprintf(path, sizeof path, "MUSIC/Track%02d.wav", n + 2);
        if (auto p = fs_.locate(path)) s = WavStream::open(*p);
      }
      if (s) mixer_->play_bgm(std::move(s), loop);
      else mixer_->stop_bgm();
    }
  }
  // op 0E는 이어서 FUN_00419a1b(0, 1): 페이드 취소, 최대 음량
  step_ = 0;
  volume_ = kMaxVolume;
  apply_volume();
}

void SoundSystem::bgm_fade(int ms, int dir, uint32_t now) {
  fade_dir_ = dir;
  if (dir == 0) step_ = -((volume_ + 0x1F) / 32);
  else step_ = (kMaxVolume - volume_ + 0x1F) / 32;
  if (ms == 0) {
    step_ = 0;
    volume_ = dir == 0 ? 0 : kMaxVolume;
    apply_volume();
    return;
  }
  interval_ = static_cast<uint32_t>(ms / 50);
  last_tick_ = now;
}

void SoundSystem::update(uint32_t now) {
  // WM_TIMER 0x113: 간격마다 한 걸음 (간격 0은 Windows가 최소 간격으로 처리: 프레임마다 한 번)
  while (step_ != 0 && now - last_tick_ >= std::max<uint32_t>(interval_, 1)) {
    last_tick_ += std::max<uint32_t>(interval_, 1);
    volume_ = std::clamp(volume_ + step_, 0, kMaxVolume);
    if (volume_ == 0 || volume_ == kMaxVolume) step_ = 0;
  }
  apply_volume();
}

std::shared_ptr<const PcmSound> SoundSystem::load_sfx(const std::string& name) {
  for (const auto& e : sfx_cache_)
    if (e.first == name) return e.second;
  auto data = fs_.read("wave/" + name + ".wav");
  if (!data) return nullptr;
  std::shared_ptr<const PcmSound> pcm;
  try {
    pcm = std::make_shared<PcmSound>(load_wav(*data));
  } catch (const FormatError&) {
    return nullptr;
  }
  sfx_cache_.emplace_back(name, pcm);
  if (sfx_cache_.size() > 64) sfx_cache_.erase(sfx_cache_.begin());
  return pcm;
}

void SoundSystem::voice(const std::string& name, int volume) {
  if (!mixer_) return;
  if (auto pcm = load_sfx(name))
    mixer_->play_voice(name, std::move(pcm), static_cast<float>(std::pow(10.0, volume / 2000.0)));
}

void SoundSystem::stop_voice_sfx() {
  if (mixer_) mixer_->stop_voice(kPatchVoice);
}

std::string SoundSystem::fix_patch_voice(const std::string& name) {
  // FT2 음성 패치(shinvee 0.9v) 3장 훔쳐보기 쪽 전투 대사(EVENT03 battle18·beat04·beat19·beat18·beat18_a·v.s.sala)는
  // 음성이 한 줄씩 밀려 있다 (패치 안내 "알려진 문제 1"). 음성 인식으로 확인한 실제 내용:
  //   Aangry 01 아리스 음성 (한글판 battle19는 얼굴만 있고 글이 없음)
  //   Aangry 02 카린 음성 (v.s.sala, 맞음)  Aangry 03~09 = Amarry 03~09 복사본(결혼 고백 쪽)
  //   Aangry 10 카린 음성 (beat19 카린 대사)  Aangry 11 알 음성 (beat19 알 대사)
  //   Amarry 01 사라 음성 (beat04 사라 대사)
  // 맞는 음성이 있는 줄은 그 파일로 바꾸고, 없는 줄은 틀지 않는다 (글만, 앞 음성은 새 대사처럼 멈춤)
  std::string n;
  for (char c : name) n.push_back(c == '/' ? '\\' : static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
  static const struct { const char* from; const char* to; } kFix[] = {
      {"stage03\\aangry\\01", ""},                  // battle18 카린 대사 (아리스 음성)
      {"stage03\\aangry\\03", ""},                  // beat18_a 아리스 항복 대사
      {"stage03\\aangry\\04", ""},                  // v.s.sala 알 대사
      {"stage03\\aangry\\05", ""},
      {"stage03\\aangry\\06", "stage03\\amarry\\01"},  // beat04 사라 대사
      {"stage03\\amarry\\01", ""},                  // beat19 아리스 대사 (사라 음성)
      {"stage03\\aangry\\07", ""},                  // beat19 카린 대사 1
      {"stage03\\aangry\\08", ""},                  // beat19 알 대사 1
      {"stage03\\aangry\\09", "stage03\\aangry\\10"},  // beat19 카린 대사 2
      {"stage03\\aangry\\10", "stage03\\aangry\\11"},  // beat19 알 대사 2
      {"stage03\\aangry\\11", ""},                  // beat18 카린 대사 (알 음성)
  };
  for (const auto& f : kFix)
    if (n == f.from) return f.to;
  return name;
}

void SoundSystem::sound(const std::string& name_in, int volume) {
  bool loop = false;
  std::string name = name_in;
  if (!name.empty() && name[0] == '*') {
    loop = true;
    name = name.substr(1);
  }
  if (!mixer_) return;
  if (name.empty()) {
    mixer_->stop_sfx();
    mixer_->stop_voice(kPatchVoice);
    return;
  }
  const bool patch_voice = is_patch_voice(name);
  if (patch_voice) {
    name = fix_patch_voice(name);
    if (name.empty()) {  // 맞는 음성이 없음: 글만 (이전 음성은 새 대사처럼 멈춤)
      mixer_->stop_voice(kPatchVoice);
      return;
    }
  }
  std::shared_ptr<const PcmSound> pcm;
  for (const auto& e : sfx_cache_)
    if (e.first == name) pcm = e.second;
  if (!pcm) {
    auto data = fs_.read("wave/" + name + ".wav");
    if (!data) {
      if (!patch_voice) mixer_->stop_sfx();  // 원본: 이전 소리는 먼저 멈춘다
      return;
    }
    try {
      pcm = std::make_shared<PcmSound>(load_wav(*data));
    } catch (const FormatError&) {
      if (!patch_voice) mixer_->stop_sfx();
      return;
    }
    sfx_cache_.emplace_back(name, pcm);
    if (sfx_cache_.size() > 64) sfx_cache_.erase(sfx_cache_.begin());
  }
  // FUN_0043692b(sound, volume): IDirectSoundBuffer::SetVolume (1/100 dB)
  const float gain = static_cast<float>(std::pow(10.0, volume / 2000.0));
  if (patch_voice) mixer_->play_voice(kPatchVoice, pcm, gain);  // 음성 패치: 효과음 채널을 끊지 않음 (위 설명)
  else mixer_->play_sfx(pcm, loop, gain);
}

}  // namespace ft
