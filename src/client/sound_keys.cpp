// [U-705] See sound_keys.hpp.
#include "client/sound_keys.hpp"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>
#include <format>
#include <numbers>

#include "client/draw.hpp"
#include "client/locale.hpp"

namespace em {

namespace {
constexpr int kBins = SoundRecognizer::kWin / 2 + 1;
constexpr float kHz = float(SoundRecognizer::kRate) / float(SoundRecognizer::kWin);  // one bin = 31.25 Hz

void fft(std::array<std::complex<float>, SoundRecognizer::kWin>& a) {  // in place, radix 2
    constexpr int n = SoundRecognizer::kWin;
    for (int i = 1, j = 0; i < n; ++i) {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[std::size_t(i)], a[std::size_t(j)]);
    }
    for (int len = 2; len <= n; len <<= 1) {
        const float ang = -2 * std::numbers::pi_v<float> / float(len);
        const std::complex<float> wl(std::cos(ang), std::sin(ang));
        for (int i = 0; i < n; i += len) {
            std::complex<float> w(1);
            for (int k = 0; k < len / 2; ++k, w *= wl) {
                const auto u = a[std::size_t(i + k)], v = a[std::size_t(i + k + len / 2)] * w;
                a[std::size_t(i + k)] = u + v, a[std::size_t(i + k + len / 2)] = u - v;
            }
        }
    }
}

// the formants: LPC (order 10) of the cleaned spectrum below 4 kHz (as if sampled at 8 kHz), its roots → F1, F2 (Hz)
std::pair<float, float> formants(const std::array<float, kBins>& c) {
    constexpr int kOrder = 10, kTop = 128;  // bin 128 = 4 kHz
    std::array<double, kOrder + 1> r{};
    for (int m = 0; m <= kOrder; ++m)
        for (int k = 0; k <= kTop; ++k) {
            const double pre = 1.9409 - 1.94 * std::cos(2 * std::numbers::pi * k / SoundRecognizer::kWin);  // pre-emphasis: the slope of the voice taken out
            r[std::size_t(m)] += (k == 0 || k == kTop ? 0.5 : 1.0) * c[std::size_t(k)] * pre * std::cos(std::numbers::pi * k * m / kTop);
        }
    if (r[0] <= 0) return {0, 0};
    r[0] *= 1.0001;
    std::array<double, kOrder + 1> a{1}, t{};  // Levinson-Durbin
    double e = r[0];
    for (int i = 1; i <= kOrder; ++i) {
        double acc = r[std::size_t(i)];
        for (int j = 1; j < i; ++j) acc += a[std::size_t(j)] * r[std::size_t(i - j)];
        const double k = -acc / e;
        t = a;
        for (int j = 1; j < i; ++j) a[std::size_t(j)] = t[std::size_t(j)] + k * t[std::size_t(i - j)];
        a[std::size_t(i)] = k;
        e *= 1 - k * k;
        if (e <= 0) return {0, 0};
    }
    // the roots of z^10 + a1 z^9 + … + a10 (Durand-Kerner)
    std::array<std::complex<double>, kOrder> z{};
    const std::complex<double> seed(0.4, 0.9);
    z[0] = 1;
    for (int i = 0; i < kOrder; ++i) z[std::size_t(i)] = std::pow(seed, i);
    for (int it = 0; it < 120; ++it) {
        double moved = 0;
        for (int i = 0; i < kOrder; ++i) {
            std::complex<double> p = 1, q = 1;
            for (int j = 1; j <= kOrder; ++j) p = p * z[std::size_t(i)] + a[std::size_t(j)];
            for (int j = 0; j < kOrder; ++j)
                if (j != i) q *= z[std::size_t(i)] - z[std::size_t(j)];
            if (std::abs(q) < 1e-14) continue;
            const auto d = p / q;
            z[std::size_t(i)] -= d, moved = std::max(moved, std::abs(d));
        }
        if (moved < 1e-9) break;
    }
    std::array<float, kOrder> f{};
    int n = 0;
    for (const auto& root : z) {
        if (root.imag() <= 0.01) continue;
        const double hz = std::arg(root) * 8000 / (2 * std::numbers::pi), bw = -std::log(std::max(1e-9, std::abs(root))) * 8000 / std::numbers::pi;
        if (hz > 180 && hz < 3800 && bw < 700) f[std::size_t(n++)] = float(hz);
    }
    std::sort(f.begin(), f.begin() + n);
    if (n == 0) return {0, 0};
    return {f[0], n > 1 ? f[1] : f[0] * 2};
}

// the built-in averages and how far each feature may be from them: log2 F1/500, log2 F2/1500, log10 of the share above 3 kHz, the share below
// 400 Hz, log10 mid (0.5-1.5 kHz) / low, the hiss's peak (kHz), voicing. Measured on two generated voices (a man's and a woman's, espeak-ng
// Polish; the test voices are others): the middle of the two, as far apart as they are (at least a floor). A feature that does not matter
// for a sound is wide (formants of a hiss, the hiss's peak of a vowel). The s and z peaks are wider: people's s sits at 5-8 kHz.
struct Model { SoundRecognizer::Feat mean, spread; };
constexpr Model kModel[kSounds] = {
    {{0.73f, -0.27f, -2.12f, 0.04f, 1.34f, 3.29f, 0.75f}, {0.25f, 0.20f, 0.49f, 0.15f, 0.50f, 3.00f, 0.25f}},   // a  F1 829 F2 1241
    {{0.57f, -0.03f, -1.48f, 0.05f, 1.10f, 2.85f, 0.75f}, {0.25f, 0.29f, 0.40f, 0.15f, 0.50f, 3.00f, 0.25f}},   // e  F1 742 F2 1471
    {{0.35f, -0.57f, -2.11f, 0.08f, 1.01f, 2.98f, 0.80f}, {0.25f, 0.20f, 0.59f, 0.15f, 0.50f, 3.00f, 0.25f}},   // o  F1 637 F2 1007
    {{-0.34f, -0.86f, -2.30f, 0.57f, -0.50f, 4.20f, 0.88f}, {0.32f, 0.24f, 0.40f, 0.31f, 0.50f, 3.00f, 0.25f}}, // u  F1 395 F2 826
    {{-0.63f, 0.67f, -1.02f, 0.71f, -2.55f, 3.07f, 0.79f}, {0.36f, 0.20f, 0.42f, 0.15f, 0.67f, 3.00f, 0.25f}},  // i  F1 322 F2 2385
    {{-0.13f, 0.28f, -1.46f, 0.39f, -0.66f, 2.71f, 0.82f}, {0.29f, 0.20f, 0.40f, 0.15f, 0.82f, 3.00f, 0.25f}},  // y  F1 456 F2 1822
    {{-0.77f, 0.06f, -0.93f, 0.81f, -1.96f, 4.89f, 0.85f}, {5.00f, 5.00f, 0.40f, 0.15f, 0.50f, 1.00f, 0.25f}},  // z  a high hiss, voiced
    {{0.90f, 0.27f, -0.03f, 0.01f, 0.62f, 5.20f, 0.19f}, {5.00f, 5.00f, 0.40f, 0.15f, 0.50f, 1.20f, 0.25f}},   // s  a high hiss, unvoiced
    {{-0.21f, 0.48f, -0.48f, 0.33f, -1.02f, 3.05f, 0.51f}, {5.00f, 5.00f, 0.40f, 0.15f, 0.50f, 0.70f, 0.25f}},  // ż / zh  a middle hiss, voiced
    {{-0.71f, -0.38f, -2.31f, 0.90f, -1.23f, 3.50f, 0.73f}, {0.36f, 0.20f, 0.40f, 0.15f, 0.50f, 3.00f, 0.36f}}, // m  the hum below 400 Hz
};
constexpr float kReject = 30;  // farther than this from every sound: not one of them
}  // namespace

SoundRecognizer::SoundRecognizer() {
    for (int i = 0; i < kSounds; ++i) mean_[std::size_t(i)] = kModel[i].mean, spread_[std::size_t(i)] = kModel[i].spread;
}

SoundRecognizer::Feat SoundRecognizer::features_of(VoiceSound s) { return kModel[int(s)].mean; }

float SoundRecognizer::gate_snr() const { return 4 + float(100 - std::clamp(gate_pct_, 0, 100)) * 0.16f; }

void SoundRecognizer::push(const float* x, int n) {
    buf_.insert(buf_.end(), x, x + n);
    std::size_t at = 0;
    for (; at + kWin <= buf_.size(); at += kHop) frame(buf_.data() + at), done_ += kHop;
    buf_.erase(buf_.begin(), buf_.begin() + std::ptrdiff_t(at));
}

void SoundRecognizer::frame(const float* x) {
    static const auto hann = [] {
        std::array<float, kWin> w{};
        for (int i = 0; i < kWin; ++i) w[std::size_t(i)] = 0.5f - 0.5f * std::cos(2 * std::numbers::pi_v<float> * float(i) / float(kWin - 1));
        return w;
    }();
    float mean = 0;
    for (int i = 0; i < kWin; ++i) mean += x[i];
    mean /= kWin;
    std::array<float, kWin> s{};
    double e = 0;
    for (int i = 0; i < kWin; ++i) s[std::size_t(i)] = x[i] - mean, e += double(s[std::size_t(i)]) * s[std::size_t(i)];
    Frame fr;
    fr.db = float(10 * std::log10(e / kWin + 1e-12));
    std::array<std::complex<float>, kWin> X{};
    for (int i = 0; i < kWin; ++i) X[std::size_t(i)] = s[std::size_t(i)] * hann[std::size_t(i)];
    fft(X);
    std::array<float, kBins> P{};
    for (int k = 0; k < kBins; ++k) P[std::size_t(k)] = std::norm(X[std::size_t(k)]);
    // the gate: how far the loudest of 8 bands (100 Hz … 8 kHz) is above the room's own noise in that band — a vowel stands out of a hiss, a
    // hiss out of a fan's hum, even when the whole sound is not much louder than the room. The room: learnt in the first 0.3 s, then whenever
    // nothing is said (and quickly again after 3 s of "a sound": that was the room getting louder, nobody says a sound that long)
    ++frames_seen_;
    const bool learning = frames_seen_ <= 30;
    if (!learning) {
        constexpr float kEdges[] = {100, 300, 600, 1000, 1600, 2500, 4000, 6000, 8000};
        for (int b = 0; b + 1 < int(std::size(kEdges)); ++b) {
            double sp = 0, sn = 0;
            for (int k = int(kEdges[b] / kHz); k < std::min(kBins, int(kEdges[b + 1] / kHz)); ++k) sp += P[std::size_t(k)], sn += noise_[std::size_t(k)];
            fr.snr = std::max(fr.snr, float(10 * std::log10((sp + 1e-12) / (sn + 1e-12))));
        }
    }
    fr.loud = !learning && fr.snr > gate_snr() && fr.db > -75;
    const bool stuck = run_ > 300;
    const float k_noise = learning ? (frames_seen_ == 1 ? 1.f : 0.2f) : (fr.loud || run_ > 0) && !stuck ? 0.001f : 0.05f;
    for (int k = 0; k < kBins; ++k) noise_[std::size_t(k)] += (P[std::size_t(k)] - noise_[std::size_t(k)]) * k_noise;
    if (fr.loud) {
        std::array<float, kBins> C{};  // the spectrum without the room's noise
        for (int k = 0; k < kBins; ++k) C[std::size_t(k)] = std::max(P[std::size_t(k)] - 2 * noise_[std::size_t(k)], 0.02f * P[std::size_t(k)]);
        const auto band = [&](float lo, float hi) {
            double v = 0;
            for (int k = int(lo / kHz); k <= std::min(kBins - 1, int(hi / kHz)); ++k) v += C[std::size_t(k)];
            return float(v) + 1e-12f;
        };
        const float all = band(62, 8000), low = band(62, 400), mid = band(500, 1500), high = band(3000, 8000);
        // where the hiss is loudest between 2 and 8 kHz (in steps of ~0.5 kHz): s and z high, ż / zh in the middle
        float peak = 2, best_e = -1, run_e = 0;
        constexpr int kSpan = 17, kFrom = int(2000 / kHz);
        for (int k = kFrom; k < kBins; ++k) {
            run_e += C[std::size_t(k)];
            if (k - kFrom >= kSpan) run_e -= C[std::size_t(k - kSpan)];
            if (k - kFrom >= kSpan - 1 && run_e > best_e) best_e = run_e, peak = (float(k) - kSpan / 2.f) * kHz / 1000;
        }
        float voiced = 0;  // the voice's own beat: the best match of the sound with itself 2.5 … 12.5 ms later (80 … 400 Hz)
        for (int lag = 40; lag <= 200; ++lag) {
            double xy = 0, xx = 0, yy = 0;
            for (int i = 0; i + lag < kWin; ++i) xy += double(s[std::size_t(i)]) * s[std::size_t(i + lag)], xx += double(s[std::size_t(i)]) * s[std::size_t(i)], yy += double(s[std::size_t(i + lag)]) * s[std::size_t(i + lag)];
            voiced = std::max(voiced, float(xy / std::sqrt(xx * yy + 1e-20)));
        }
        const auto [f1, f2] = formants(C);
        fr.f = {std::log2(std::max(f1, 100.f) / 500.f), std::log2(std::max(f2, 200.f) / 1500.f), std::clamp(std::log10(high / all), -4.f, 0.f), low / all,
                std::clamp(std::log10(mid / low), -3.f, 3.f), peak, std::max(0.f, voiced)};
        float best = kReject;
        for (int c = 0; c < kSounds; ++c) {
            float d = 0;
            for (int i = 0; i < kDims; ++i) {
                const float z = (fr.f[std::size_t(i)] - mean_[std::size_t(c)][std::size_t(i)]) / spread_[std::size_t(c)][std::size_t(i)];
                d += z * z;
            }
            if (d < best) best = d, fr.guess = c;
        }
    }
    last_ = fr;
    if (fr.loud) {
        quiet_ = 0;
        if (++run_ > 2 && run_ <= 300) {  // (the first 20 ms of a sound are its start: not counted; nor the room getting louder)
            votes_.push_back(fr.guess);
            if (cal_want_ >= 0) cal_frames_.push_back(fr.f);
            // one press per sound, as soon as 6 frames in a row (60 ms) agree
            if (!fired_ && cal_want_ < 0 && votes_.size() >= 6 && fr.guess >= 0 && std::all_of(votes_.end() - 6, votes_.end(), [&](int v) { return v == fr.guess; }))
                fired_ = true, heard_.push_back(VoiceSound(fr.guess));
        }
    } else if (run_ > 0 && ++quiet_ >= 8) {  // 80 ms of quiet: the sound is over
        sound_end();
    }
}

void SoundRecognizer::sound_end() {
    if (cal_want_ >= 0 && cal_frames_.size() >= 8) {  // calibration: the middle of the sound (not its start and end) is the player's own
        const std::size_t a = cal_frames_.size() / 5, b = cal_frames_.size() - cal_frames_.size() / 5;
        Feat m{};
        for (std::size_t i = a; i < b; ++i)
            for (int d = 0; d < kDims; ++d) m[std::size_t(d)] += cal_frames_[i][std::size_t(d)] / float(b - a);
        mean_[std::size_t(cal_want_)] = m, own_[std::size_t(cal_want_)] = true;
        cal_want_ = -1;
    }
    cal_frames_.clear();
    run_ = 0, quiet_ = 0, fired_ = false;
    votes_.clear();
}

std::string SoundRecognizer::save_cal() const {
    std::string out;
    for (int c = 0; c < kSounds; ++c) {
        if (!own_[std::size_t(c)]) continue;
        out += std::format("{}{}=", out.empty() ? "" : ";", kSoundIds[c]);
        for (int d = 0; d < kDims; ++d) out += std::format("{}{:.3f}", d ? "," : "", mean_[std::size_t(c)][std::size_t(d)]);
    }
    return out;
}

void SoundRecognizer::load_cal(const std::string& s) {
    clear_cal();
    std::size_t at = 0;
    while (at < s.size()) {
        const std::size_t end = std::min(s.find(';', at), s.size()), eq = s.find('=', at);
        if (eq < end)
            for (int c = 0; c < kSounds; ++c) {
                if (s.compare(at, eq - at, kSoundIds[c]) != 0) continue;
                Feat m{};
                int d = 0;
                for (const char* p = s.c_str() + eq + 1; d < kDims; ++d) {
                    char* e = nullptr;
                    m[std::size_t(d)] = std::strtof(p, &e);
                    if (e == p) break;
                    p = *e == ',' ? e + 1 : e;
                }
                if (d == kDims) mean_[std::size_t(c)] = m, own_[std::size_t(c)] = true;
            }
        at = end + 1;
    }
}

void SoundRecognizer::clear_cal() {
    for (int i = 0; i < kSounds; ++i) mean_[std::size_t(i)] = kModel[i].mean, own_[std::size_t(i)] = false;
    cal_want_ = -1;
}

// ---- the microphone
void SoundKeys::stop() {
    if (stream_) SDL_DestroyAudioStream(stream_), stream_ = nullptr;
    wav_.clear(), wav_at_ = 0, wav_t0_ = -1;
}

std::vector<std::string> SoundKeys::devices() {
    std::vector<std::string> out;
    if (!SDL_WasInit(SDL_INIT_AUDIO) && !SDL_InitSubSystem(SDL_INIT_AUDIO)) return out;
    int n = 0;
    if (SDL_AudioDeviceID* ids = SDL_GetAudioRecordingDevices(&n)) {
        for (int i = 0; i < n; ++i)
            if (const char* name = SDL_GetAudioDeviceName(ids[i])) out.emplace_back(name);
        SDL_free(ids);
    }
    return out;
}

void SoundKeys::step(bool on, const std::string& device, int gate_pct, const std::string& cal) {
    if (cal != cal_) rec.load_cal(cal), cal_ = cal;
    rec.set_gate(gate_pct);
    if (!on || device != device_) stop(), device_ = device;
    if (!on) return;
    const double now = double(SDL_GetTicks()) / 1000.0;
    if (const char* file = SDL_getenv("EM_VOICE_KEYS_WAV")) {  // (a test: the file plays in real time, the microphone stays closed)
        if (wav_t0_ < 0) {
            wav_t0_ = now;
            SDL_AudioSpec spec{};
            Uint8* data = nullptr;
            Uint32 len = 0;
            if (SDL_LoadWAV(file, &spec, &data, &len)) {
                const SDL_AudioSpec want{SDL_AUDIO_F32, 1, SoundRecognizer::kRate};
                Uint8* out = nullptr;
                int out_len = 0;
                if (SDL_ConvertAudioSamples(&spec, data, int(len), &want, &out, &out_len)) wav_.assign(reinterpret_cast<float*>(out), reinterpret_cast<float*>(out) + out_len / 4), SDL_free(out);
                SDL_free(data);
            }
            if (wav_.empty()) problem_ = "The sound file cannot be read";
        }
        const std::size_t want = std::min(wav_.size(), std::size_t((now - wav_t0_) * SoundRecognizer::kRate));
        if (want > wav_at_) rec.push(wav_.data() + wav_at_, int(want - wav_at_)), wav_at_ = want;
        return;
    }
    if (!stream_ && now >= retry_at_) {
        retry_at_ = now + 5;
        if (!SDL_WasInit(SDL_INIT_AUDIO)) SDL_InitSubSystem(SDL_INIT_AUDIO);
        SDL_AudioDeviceID id = SDL_AUDIO_DEVICE_DEFAULT_RECORDING;
        int n = 0;
        if (SDL_AudioDeviceID* ids = SDL_GetAudioRecordingDevices(&n)) {
            for (int i = 0; i < n; ++i)
                if (const char* name = SDL_GetAudioDeviceName(ids[i]); name && !device.empty() && device == name) id = ids[i];
            SDL_free(ids);
        }
        const SDL_AudioSpec spec{SDL_AUDIO_F32, 1, SoundRecognizer::kRate};
        stream_ = SDL_OpenAudioDeviceStream(id, &spec, nullptr, nullptr);
        if (!stream_) problem_ = SDL_GetError();
        else problem_.clear(), SDL_ResumeAudioStreamDevice(stream_);
    }
    if (!stream_) return;
    float buf[1024];
    for (int got; (got = SDL_GetAudioStreamData(stream_, buf, sizeof buf)) > 0;) rec.push(buf, got / int(sizeof(float)));
}

// [U-705] what the screen shows: the loudness against the gate, the sound heard now, the last sound recognised and what it did
void SoundKeys::draw(SDL_Renderer* r, float x, float y, float w, double now_s, const std::string& did) const {
    using namespace gfx;
    const float h = 92;
    fill_rect(r, x, y, w, h, {10, 12, 18, 200});
    rect(r, x, y, w, h, {90, 90, 110});
    text(r, x + 4, y + 3, fit_text(tr("Voice control"), w - 8), {200, 200, 210});
    const auto& f = rec.last();
    const auto at = [&](float snr) { return x + 6 + (w - 12) * std::clamp(snr / 40, 0.f, 1.f); };  // how far above the room (0 … 40 dB)
    fill_rect(r, x + 6, y + 20, w - 12, 8, {40, 40, 50});
    fill_rect(r, x + 6, y + 20, at(f.snr) - x - 6, 8, f.loud ? Rgba{120, 230, 140} : Rgba{110, 110, 130});
    const float g = at(rec.gate_snr());
    line(r, g, y + 17, g, y + 31, {255, 200, 90});
    if (!problem_.empty()) {
        text(r, x + 4, y + 36, fit_text(tr(problem_), w - 8), {255, 170, 130});
    } else if (rec.calibrating()) {
        text(r, x + 4, y + 36, fit_text(tr("calibrating: say the sound"), w - 8), {255, 220, 90});
    } else if (rec.in_sound() && f.guess >= 0) {
        text(r, x + 4, y + 36, fit_text(std::format("{} {}", tr("hearing:"), tr(kSoundNames[f.guess])), w - 8), {170, 240, 180});
    }
    if (said >= 0 && now_s - said_at < 1.5) {
        text(r, x + 6, y + 52, kSoundIds[said], {255, 220, 90}, 2);
        text(r, x + 34, y + 58, fit_text("= " + did, w - 40), {255, 220, 90});
    }
}

}  // namespace em
