// Software mixer. See audio.hpp.
#include "client/audio.hpp"

#include <algorithm>
#include <cmath>

namespace em {

Audio::~Audio() {
    if (stream_)
        SDL_DestroyAudioStream(stream_);
}

bool Audio::init() {
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO))
        return false;
    const SDL_AudioSpec spec{SDL_AUDIO_F32, 2, 44'100};
    voices_.reserve(52);
    scratch_.reserve(8192);
    stream_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, &Audio::callback, this);
    if (!stream_)
        return false;
    SDL_ResumeAudioStreamDevice(stream_);
    return true;
}

void Audio::set_volumes(const Settings &s) {
    std::scoped_lock lk(mu_);
    vol_[std::size_t(SoundCat::Champion)] = float(s.vol_champion * s.vol_voice) / 10000.f;
    master_ = float(s.vol_master) / 100.f;
    vol_[std::size_t(SoundCat::Effects)] = float(s.vol_effects) / 100.f;
    vol_[std::size_t(SoundCat::Music)] = float(s.vol_music) / 100.f;
    vol_[std::size_t(SoundCat::Ui)] = float(s.vol_ui) / 100.f;
    vol_[std::size_t(SoundCat::Ambient)] = float(s.vol_ambient) / 100.f;
    vol_[std::size_t(SoundCat::Voice)] = float(s.vol_voice) / 100.f;
}

void Audio::play(const Sound *s, SoundCat cat, float gain, float pan) {
    play_clip(s, cat, gain, pan, {});
}

void Audio::play_clip(const Sound *s, SoundCat cat, float gain, float pan, std::shared_ptr<const Sound> keep) {
    if (!s || !stream_ || s->samples.empty() || gain <= 0.001f)
        return;
    pan = std::clamp(pan, -1.f, 1.f);
    std::scoped_lock lk(mu_);
    // One volley of the same sample can arrive in a single snapshot. Keep
    // independent sources to the left and right, merging coincident arrivals.
    const float gl = gain * std::min(1.f, 1 - pan), gr = gain * std::min(1.f, 1 + pan);
    for (auto &v : voices_) {
        if (v.cat == cat && v.s == s && v.pos < 882 && !v.fading_out) {
            v.gl = std::max(gl, v.gl);
            v.gr = std::max(gr, v.gr);
            return;
        }
    }
    if (cat == SoundCat::Voice || cat == SoundCat::Champion) {
        for (auto &v : voices_)
            if (v.cat == cat && !v.fading_out)
                v.fading_out = true, v.delta = -1.f / 2205;
    }
    if (voices_.size() >= 48) {
        // Never evict the score, environmental beds or announcer for a crowd.
        auto weakest = voices_.end();
        for (auto it = voices_.begin(); it != voices_.end(); ++it)
            if (it->cat == SoundCat::Effects && (weakest == voices_.end() || it->gl + it->gr < weakest->gl + weakest->gr))
                weakest = it;
        if (weakest == voices_.end() && cat != SoundCat::Effects)
            weakest = std::ranges::find(voices_, SoundCat::Ui, &Voice::cat);
        if (weakest == voices_.end() || (cat == SoundCat::Effects && gl + gr < weakest->gl + weakest->gr))
            return;
        voices_.erase(weakest);
    }
    voices_.push_back({s, 0, gl, gr, cat});
    voices_.back().keep = std::move(keep);
}

Audio::Cue Audio::champion(Resources& resources, int id, std::string_view skin, std::string_view event,
                          float dx, float dy, float range, bool speech, bool effects) {
    Cue result;
    if (id < 0 || !stream_ || (range > 0 && dx*dx + dy*dy > range*range) || !resources.champion_audio_enabled()) return result;
    const auto now = SDL_GetTicks();
    const bool priority = event == "lock" || event == "ban" || event == "death" ||
                          event == "victory" || event == "defeat" || event == "respawn";
    const bool movement = event == "move" || event == "long_move" || event == "first_move";
    const bool frequent = event == "attack" || event.starts_with("attack_") || movement || event == "hurt" || event.starts_with("hit_");
    const auto gain = range > 0 ? 1.f - .85f * std::hypot(dx, dy) / range : 1.f;
    const auto pan = range > 0 ? dx / std::max(400.f, range * .6f) : 0.f;
    if (effects) {
        const auto take = resources.champion_sound(id, skin, event, "sfx", master_ > 0 && vol_[std::size_t(SoundCat::Effects)] > 0);
        result.effect = take.mapped;
        if (take.clip) play_clip(take.clip.get(), SoundCat::Effects, gain, pan, take.clip);
    }
    // A throttled or muted line still owns the event. Otherwise a legacy
    // recording of the same words could play through the effects bus.
    const bool allowed = priority || (now >= next_phrase_ && (!frequent || now >= next_chatter_));
    const bool audible = speech && allowed && master_ > 0 && vol_[std::size_t(SoundCat::Champion)] > 0;
    const auto take = resources.champion_sound(id, skin, event, "voice", audible);
    result.voice = take.mapped;
    if (take.clip) {
        play_clip(take.clip.get(), SoundCat::Champion, gain * .9f, pan, take.clip);
        next_phrase_ = now + std::max<std::uint64_t>(800, take.clip->frames() * 1000 / 44'100 + 180);
        if (frequent) next_chatter_ = now + (movement ? 8500 : 3500);
    }
    return result;
}

void Audio::reset_champion_audio() {
    std::scoped_lock lk(mu_);
    champion_match = {};
    next_phrase_ = next_chatter_ = 0;
    std::erase_if(voices_, [](const Voice& v) { return v.cat == SoundCat::Champion; });
}

void Audio::play_music(const Sound *s, bool repeat) {
    background(s, SoundCat::Music, repeat);
}
void Audio::ambience(const Sound *s) {
    background(s, SoundCat::Ambient, true);
}

// At most two beds per bus, so repeated travel across a shore cannot build up
// voices. A return during a fade continues at the same sample position.
void Audio::background(const Sound *s, SoundCat cat, bool repeat) {
    if (!stream_)
        return;
    if (s && !s->frames())
        s = nullptr;
    std::scoped_lock lk(mu_);
    const float rise = 1.f / (cat == SoundCat::Ambient ? 57330.f : repeat ? 22050.f : 4410.f);
    const float fall = -1.f / (cat == SoundCat::Ambient ? 61740.f : 26460.f);
    bool resume = false;
    for (auto &v : voices_) {
        if (v.cat != cat || v.s != s)
            continue;
        if (!v.fading_out)
            return;
        v.fading_out = false;
        v.delta = rise;
        v.loop = repeat;
        resume = true;
    }
    if (s && !resume)
        std::erase_if(voices_, [cat](const Voice &v) { return v.cat == cat && v.fading_out; });
    for (auto &v : voices_)
        if (v.cat == cat && v.s != s)
            v.fading_out = true, v.delta = fall;
    if (s && !resume) {
        const float gain = cat == SoundCat::Ambient ? .67f : .91f;
        voices_.push_back({s, 0, gain, gain, cat, repeat, 0.f, rise});
    }
}

void Audio::play_at(const Sound *s, float dx, float dy, float hear_range, SoundCat cat) {
    const float d = std::sqrt(dx * dx + dy * dy);
    if (d > hear_range)
        return; // [U-201] out of hearing range: silent (the same rule as the sound waves)
    const float gain = 1.f - 0.85f * d / hear_range;
    play(s, cat, gain, dx / std::max(400.f, hear_range * 0.6f));
}

void SDLCALL Audio::callback(void *self, SDL_AudioStream *stream, int additional, int) {
    auto *a = static_cast<Audio *>(self);
    const int frames = additional / int(sizeof(float) * 2);
    if (frames <= 0)
        return;
    a->scratch_.assign(std::size_t(frames) * 2, 0.f);
    a->mix(a->scratch_.data(), frames);
    SDL_PutAudioStreamData(stream, a->scratch_.data(), frames * int(sizeof(float) * 2));
}

// [U-445] the mix: effects first, the music ducks under busy moments (up to −6 dB), a 1 s crossfade where a looping
// track starts again (no click), and a soft limiter instead of hard clipping (no distortion when many sounds play)
void Audio::mix(float *out, int frames) {
    std::scoped_lock lk(mu_);
    // Time constants in samples keep the same response across driver buffer sizes.
    float busy = 0;
    bool speech = false;
    for (const Voice &v : voices_) {
        const float weight = std::max(v.gl, v.gr) * vol_[std::size_t(v.cat)];
        if (v.cat == SoundCat::Effects)
            busy += weight;
        if ((v.cat == SoundCat::Voice || v.cat == SoundCat::Champion) && weight > .001f)
            speech = true;
    }
    const float target = speech ? .39f : 1.f - .47f * std::clamp((busy - 1.f) / 5.f, 0.f, 1.f);
    const float next = target + (duck_ - target) * std::exp(-float(frames) / (target < duck_ ? 2050.f : 24100.f));
    const float step = (next - duck_) / float(frames);
    constexpr std::size_t overlap = 44'100;
    for (Voice &v : voices_) {
        const float g = master_ * vol_[std::size_t(v.cat)] / 32768.f;
        const auto &pcm = v.s->samples;
        const std::size_t n = v.s->frames(), ch = std::size_t(v.s->channels);
        const bool blend = v.loop && n > 4 * overlap;
        const bool score = v.cat == SoundCat::Music;
        for (int i = 0; i < frames; ++i) {
            if (v.pos >= n) {
                if (!v.loop)
                    break;
                v.pos = blend ? overlap : 0;
            }
            if (v.delta != 0) {
                v.level += v.delta;
                if (v.level <= 0)
                    break;
                if (v.level >= 1)
                    v.level = 1, v.delta = 0;
            }
            const auto index = v.pos * ch;
            float l = pcm[index], r = pcm[index + ch - 1];
            if (blend && v.pos >= n - overlap) {
                const auto j = v.pos - (n - overlap);
                const float t = float(j) / float(overlap);
                l += (float(pcm[j * ch]) - l) * t;
                r += (float(pcm[j * ch + ch - 1]) - r) * t;
            }
            ++v.pos;
            const float scale = g * v.level * (score ? duck_ + step * float(i) : 1.f);
            out[i * 2] += l * scale * v.gl;
            out[i * 2 + 1] += r * scale * v.gr;
        }
    }
    duck_ = next;
    std::erase_if(voices_, [](const Voice &v) { return (v.fading_out && v.level <= 0) || (!v.loop && v.pos >= v.s->frames()); });
    for (int i = 0; i < frames * 2; ++i) { // soft limiter: linear up to 0.6, then a smooth knee towards ±1
        const float a = std::abs(out[i]);
        if (a > 0.6f)
            out[i] = std::copysign(0.6f + 0.4f * std::tanh((a - 0.6f) / 0.4f), out[i]);
    }
}

} // namespace em
