#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>

namespace em::rvc {

// Native speech effect, independent of neural RVC. Own one instance per stream.
// Every call consumes and writes one 40 ms packet at 16 kHz. In-place use is OK.
class VoiceEffect {
    static constexpr int rate = 16000, packet = 640, hop = 80;
    static constexpr int search = 112, capacity = 1024;
    static constexpr float maxRatio = 4.f;
    static constexpr float omega = 2.f * std::numbers::pi_v<float> / rate;
    static_assert(packet * 1000 == 40 * rate && packet % hop == 0);
    static_assert((capacity & (capacity - 1)) == 0);
    // Two resampled hops plus both ends of the alignment search and cubic taps.
    static_assert(capacity > 2 * hop * maxRatio + 2 * search + 5);

    struct Color {
        float semitones, lowerHz, lowerDb, upperHz, upperDb, drive;
    };
    static constexpr std::array<Color, 4> colors{{
        {-5.f,  410.f, 4.f, 2100.f,  2.f, 1.18f}, // Stone
        {-1.8f, 780.f, 3.f, 2900.f,  4.f, 1.65f}, // Ember
        { 4.f,  520.f,-3.f, 3700.f,  3.f, 1.02f}, // Gale
        { 1.8f, 540.f, 4.f, 2400.f, -3.f, 1.10f}, // Tide
    }};

    // Normalized biquad with persistent transposed direct form II state.
    struct Filter {
        float b0 = 1, b1{}, b2{}, a1{}, a2{}, z1{}, z2{};
        void peak(float hz, float db) noexcept {
            const float gain = std::pow(10.f, db / 40.f);
            const float alpha = std::sin(omega * hz) / 2.4f;
            const float scale = 1.f / (1.f + alpha / gain);
            b0 = (1.f + alpha * gain) * scale;
            b1 = a1 = -2.f * std::cos(omega * hz) * scale;
            b2 = (1.f - alpha * gain) * scale;
            a2 = (1.f - alpha / gain) * scale;
        }
        void lowpass(float hz, float q) noexcept {
            const float c = std::cos(omega * hz);
            const float alpha = std::sin(omega * hz) / (2.f * q);
            const float scale = 1.f / (1.f + alpha);
            b1 = (1.f - c) * scale;
            b0 = b2 = b1 * .5f;
            a1 = -2.f * c * scale;
            a2 = (1.f - alpha) * scale;
        }
        float run(float x) noexcept {
            const float y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
    };
    Filter lp1{}, lp2{}, lower{}, upper{};
    float dc{};
    std::array<float, capacity> history{};
    std::array<float, hop> tail{};
    int cursor{};

    float sample(int i) const noexcept {
        return history[static_cast<unsigned>(i) & (capacity - 1)];
    }
    float cubic(float pos) const noexcept {
        const int i = static_cast<int>(pos); // positions are always positive
        const float t = pos - static_cast<float>(i);
        const float a = sample(i - 1), b = sample(i), c = sample(i + 1), d = sample(i + 2);
        return b + .5f * t * ((c - a) + t * ((2.f*a - 5.f*b + 4.f*c - d)
                                                + t * (3.f*(b - c) + d - a)));
    }

    // Find a phase match with the preceding grain's second half. Prefer the
    // nominal delay on silence and unvoiced consonants to limit timing jitter.
    int align(int center, float ratio) const noexcept {
        float energy = 0.f;
        for (int j = 0; j < hop; j += 2) energy += tail[j] * tail[j];
        if (energy < 1.e-7f) return center;
        float best = -2.f;
        int start = center;
        for (int offset = -search; offset <= search; ++offset) {
            float dot = 0.f, norm = energy;
            for (int j = 0; j < hop; j += 2) {
                const float v = sample(center + offset + static_cast<int>(ratio * static_cast<float>(j) + .5f));
                dot += tail[j] * v;
                norm += v * v;
            }
            const float distance = static_cast<float>(offset) / search;
            const float score = 2.f * dot / norm - .13f * distance * distance;
            if (score > best) {
                best = score;
                start = center + offset;
            }
        }
        return start;
    }

public:
    void reset() noexcept { *this = VoiceEffect{}; }

    void process(const std::int16_t* in, std::int16_t* out, int preset, int pitch,
                 std::uint32_t seed, bool pitch_only=false) noexcept {
        constexpr Color neutral{0.f,500.f,0.f,2400.f,0.f,1.f};
        const Color& color = pitch_only ? neutral : colors[static_cast<unsigned>(std::clamp(preset, 0, 3))];
        // Spread consecutive character IDs over independent pitch and EQ ranges.
        seed ^= seed >> 16;
        seed *= 0x9e3779b9u;
        seed ^= seed >> 13;
        const auto variation = [seed](int shift) {
            return static_cast<float>((seed >> shift) & 255u) / 127.5f - 1.f;
        };
        const float semis = static_cast<float>(std::clamp(pitch, -24, 24))
                          + color.semitones + (pitch_only ? 0.f : .8f * variation(0));
        const float ratio = std::exp2(std::clamp(semis, -24.f, 24.f) / 12.f);
        // A fourth-order Butterworth filter suppresses aliases on upward shifts.
        const float cutoff = 7050.f / std::max(1.f, ratio);
        lp1.lowpass(cutoff, .5411961f);
        lp2.lowpass(cutoff, 1.306563f);
        lower.peak(color.lowerHz * (1.f + .14f * variation(8)), color.lowerDb);
        upper.peak(color.upperHz * (1.f + .12f * variation(16)), color.upperDb);

        const int delay = static_cast<int>(std::ceil(2 * hop * ratio)) + search + 4;
        for (int block = 0; block < packet; block += hop) {
            for (int j = 0; j < hop; ++j) {
                const float x = static_cast<float>(in[block + j]) / 32768.f;
                dc += .022f * (x - dc);
                history[cursor] = lp2.run(lp1.run(x - dc));
                cursor = (cursor + 1) & (capacity - 1);
            }
            const int start = align(cursor + capacity - delay, ratio);
            for (int j = 0; j < hop; ++j) {
                const float u = static_cast<float>(j) / (hop - 1);
                const float fade = u * u * (3.f - 2.f * u);
                const float pos = static_cast<float>(start) + ratio * static_cast<float>(j);
                const float speech = std::lerp(tail[j], cubic(pos), fade);
                tail[j] = cubic(pos + ratio * hop);
                const float shaped = upper.run(lower.run(speech)) * color.drive;
                out[block + j] = static_cast<std::int16_t>(std::lround(31500.f * std::tanh(shaped)));
            }
        }
    }
};

} // namespace em::rvc
