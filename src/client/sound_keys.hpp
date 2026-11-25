#pragma once
// [U-705] Control by the voice: short sounds into the microphone press keys. a e o u i y (the Polish y) = Q W E R T Y, z = A, s = D,
// ż (the English j) = F, m = G — each one can be set in Options. Our own signal processing, 16 000 samples a second, a frame of 32 ms every 10 ms:
//   vowels by their formants F1 / F2 (LPC of the spectrum below 4 kHz), fricatives by where their hiss peaks (2 … 8 kHz) and how
//   much of it there is (s high and unvoiced, z high and voiced, ż / zh in the middle and voiced), m by its low nasal hum (nearly all below 400 Hz).
// A noise gate follows the room's own noise per band (and takes that noise out of the spectrum). One sound = one press, as soon as 60 ms of it agree.
// The player's own sounds (calibration: each said once) replace the built-in averages. SoundRecognizer is pure numbers (a check program
// feeds it WAV files); SoundKeys opens the microphone with SDL (only while the setting is on). Test hook: EM_VOICE_KEYS_WAV=<file.wav>
// plays a file instead of the microphone.
#include <SDL3/SDL.h>

#include <array>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace em {

enum class VoiceSound : std::uint8_t { A, E, O, U, I, Y, Z, S, Zh, M, Count };
inline constexpr int kSounds = int(VoiceSound::Count);
inline constexpr const char* kSoundIds[kSounds] = {"a", "e", "o", "u", "i", "y", "z", "s", "zh", "m"};
inline constexpr const char* kSoundNames[kSounds] = {"a", "e", "o", "u", "i", "y (Polish)", "z", "s", "zh (Polish ż, English j)", "m"};

class SoundRecognizer {
public:
    static constexpr int kRate = 16'000, kWin = 512, kHop = 160;
    static constexpr int kDims = 7;  // log2 F1/500, log2 F2/1500, log10 high share (3-8 kHz), low share (<400 Hz), log10 mid / low, the hiss's peak (kHz), voicing
    using Feat = std::array<float, kDims>;
    struct Frame { float db = -100, snr = 0; bool loud = false; int guess = -1; Feat f{}; };  // snr: the loudest band above the room (dB)
    SoundRecognizer();
    void push(const float* x, int n);              // samples (−1 … 1), any count
    [[nodiscard]] std::vector<VoiceSound> take() { return std::exchange(heard_, {}); }  // recognised since the last call (one per sound said)
    void set_gate(int pct) { gate_pct_ = pct; }    // sensitivity 0 … 100: how far above the room's noise a sound must be
    // calibration: the next sound said becomes the player's own `s` (done() = it is taken)
    void calibrate(VoiceSound s) { cal_want_ = int(s), cal_frames_.clear(); }
    [[nodiscard]] bool calibrating() const { return cal_want_ >= 0; }
    [[nodiscard]] std::string save_cal() const;    // "a=v,v,…;e=…" (only the calibrated sounds)
    void load_cal(const std::string& s);
    void clear_cal();
    [[nodiscard]] bool calibrated(VoiceSound s) const { return own_[std::size_t(s)]; }
    // what the screen shows
    [[nodiscard]] const Frame& last() const { return last_; }
    [[nodiscard]] float gate_snr() const;          // how far above the room a sound must be (dB), from the sensitivity
    [[nodiscard]] bool in_sound() const { return run_ > 0; }
    [[nodiscard]] double time() const { return double(done_) / kRate; }  // seconds of sound analysed
    [[nodiscard]] static Feat features_of(VoiceSound s);  // the built-in average of a sound (diagnostics)

private:
    std::vector<float> buf_;
    std::size_t done_ = 0;                         // samples analysed
    std::array<float, kWin / 2 + 1> noise_{};      // the room's own noise, per frequency
    int gate_pct_ = 70, run_ = 0, quiet_ = 0, frames_seen_ = 0;
    bool fired_ = false;
    std::vector<int> votes_;
    std::array<Feat, kSounds> mean_{}, spread_{};
    std::array<bool, kSounds> own_{};
    int cal_want_ = -1;
    std::vector<Feat> cal_frames_;
    std::vector<VoiceSound> heard_;
    Frame last_;
    void frame(const float* x);
    void sound_end();
};

// the microphone side: opens the device only while it is wanted, feeds SoundRecognizer
class SoundKeys {
public:
    ~SoundKeys() { stop(); }
    // on: listen (opens the microphone, by its name; "" = the default); off: closes it
    void step(bool on, const std::string& device, int gate_pct, const std::string& cal);
    void stop();
    [[nodiscard]] bool running() const { return stream_ != nullptr || !wav_.empty(); }
    [[nodiscard]] const std::string& problem() const { return problem_; }
    SoundRecognizer rec;
    static std::vector<std::string> devices();     // the microphones' names (none is opened)
    // what was heard last (for the screen): the sound and when
    int said = -1;
    double said_at = -10;
    void draw(SDL_Renderer* r, float x, float y, float w, double now_s, const std::string& did) const;  // did = what the last sound did

private:
    SDL_AudioStream* stream_ = nullptr;
    std::string device_, cal_, problem_;
    std::vector<float> wav_;   // [U-705] EM_VOICE_KEYS_WAV: a file instead of the microphone (tests)
    std::size_t wav_at_ = 0;
    double wav_t0_ = -1, retry_at_ = 0;
};

}  // namespace em
