// [U-777] Exercise the real mixer on SDL's silent backend. Optional stereo
// preview on stdout as f32le at 44100 Hz. Diagnostics always go to stderr.
#include "client/audio.hpp"
#include "game/match/maps.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <string_view>

namespace em {
struct AudioCheck {
    static void require(bool test, const char *message) {
        if (!test)
            throw std::runtime_error(message);
    }

    static void run(bool preview) {
        Resources res;
        res.init(nullptr, "default");
        const auto load = [&](const char *name, bool music = false) {
            const auto *s = music ? res.music(name) : res.sound(name);
            require(s && s->frames() && !std::ranges::all_of(s->samples, [](auto v) { return v == 0; }), name);
            return s;
        };
        auto *menu = load("menu", true);
        auto *match = load("match", true);
        auto *won = load("victory", true);
        auto *lost = load("defeat", true);
        auto *river = load("ambience/stream");
        auto *air = load("ambience/highland");
        auto *birds = load("ambience/leaves");
        auto *night = load("ambience/dusk");
        // [U-784] Reuse the same Resources across maps so a cached default WAV cannot hide a local Ogg.
        res.init(nullptr, "");
        set_map(map_index("crescent_hollow"));
        const auto check_bed = [&](const char* name, const Sound* base, int tenths) {
            const auto* bed = load(name);
            require(bed != base && bed->channels == 2 && bed->frames() == tenths * 4410, name);
        };
        check_bed("ambience/leaves", birds, 184);
        check_bed("ambience/stream", river, 173);
        check_bed("ambience/highland", air, 207);
        check_bed("ambience/dusk", night, 223);
        const auto* west = load("world/altar_west");
        const auto* east = load("world/altar_east");
        require(west->channels == 2 && east->channels == 2 && west->samples != east->samples, "Indistinguishable altar locks");
        set_map(map_index("elemental_world"));
        require(load("ambience/stream") == river, "Hollow ambience escaped to the next map");
        auto *word = load("en/announce/welcome");
        auto *alert = load("ping_1");
        auto *tap = load("ui/click");
        auto *turn = load("ui/page");
        auto *buy = load("ui/buy");
        auto *award = load("ui/level_up");
        auto *fall = load("world/structure_down");
        auto *foot = load("world/step_stone_0");
        auto *splash = load("world/step_water_1");
        for (auto *s : {menu, match, river, air, birds, night}) {
            require(s->channels == 2 && s->frames() > 44100 * 4, "Expected long stereo bed");
            double error = 0;
            for (std::size_t i = 1024; i < 88200 - 1024; ++i)
                error += std::abs(int(s->samples[i]) - int(s->samples[s->samples.size() - 88200 + i]));
            require(error / 86152 < 12, "Non-matching loop handles after decoding");
        }
        Audio audio;
        require(audio.init(), SDL_GetError());
        require(SDL_PauseAudioStreamDevice(audio.stream_), "Could not pause test stream");
        audio.set_volumes(Settings{});
        std::array<float, 882> out{};
        auto render = [&](int hundredths, bool write = false) {
            double energy = 0;
            for (int i = 0; i < hundredths; ++i) {
                out.fill(0);
                audio.mix(out.data(), 441);
                for (float s : out) {
                    require(std::isfinite(s) && std::abs(s) <= 1, "Invalid output sample");
                    energy += double(s) * s;
                }
                if (write)
                    require(std::fwrite(out.data(), sizeof(float), out.size(), stdout) == out.size(), "Output error");
            }
            return energy;
        };
        audio.play_music(menu);
        require(render(100) > 0, "Silent menu");
        auto pos = audio.voices_.front().pos;
        audio.play_music(menu);
        require(audio.voices_.front().pos == pos, "Menu restarted");
        audio.play_music(match);
        require(render(74) > 0 && audio.voices_.size() == 1 && audio.voices_[0].s == match, "Crossfade failed");
        audio.ambience(birds);
        audio.ambience(river);
        render(18);
        audio.ambience(birds);
        render(180);
        require(audio.voices_.size() == 2, "Ambient layers accumulated");
        auto &bed = audio.voices_.front();
        bed.pos = bed.s->frames() - 124;
        render(1);
        require(bed.pos == 44100 + 317, "Loop lost its pickup");
        audio.play(tap, SoundCat::Ui);
        audio.play(tap, SoundCat::Ui);
        require(audio.voices_.size() == 3, "Duplicate sound at one position");
        render(66);
        audio.play(word, SoundCat::Voice);
        std::array<Sound, 80> impacts;
        for (auto &hit : impacts) {
            hit.samples.assign(1500, 10000);
            audio.play(&hit, SoundCat::Effects);
        }
        require(audio.voices_.size() <= 48, "Unbounded voices");
        for (const auto *sound : {match, birds, word})
            require(std::ranges::any_of(audio.voices_, [sound](auto &v) { return v.s == sound; }), "Protected sound lost");
        render(15);
        require(audio.duck_ < .52f, "Announcer did not duck the score");
        render(480);
        require(audio.duck_ > .99f, "Score did not recover");
        audio.ambience(nullptr);
        audio.play_music(lost, false);
        render(int(lost->frames() / 441) + 180);
        require(audio.voices_.empty(), "One-shot result looped");
        audio.play_at(foot, 400, 0, 350);
        require(render(1) == 0, "Out of range effect audible");
        audio.play_at(foot, 300, 0, 450);
        render(2);
        require(audio.voices_.size() == 1 && audio.voices_[0].gr > audio.voices_[0].gl, "Wrong stereo placement");
        Settings settings{};
        settings.vol_master = 0;
        audio.set_volumes(settings);
        require(render(56) == 0, "Mute failed");
        audio.set_volumes(Settings{});
        std::fprintf(stderr, "Audio checks passed. Stereo, loop handles, crossfades, one-shots, ducking, 80 impacts, pan and mute.\n");
        if (!preview)
            return;
        audio.play_music(menu);
        render(305, true);
        audio.play(turn, SoundCat::Ui, .48f);
        render(188, true);
        audio.play(tap, SoundCat::Ui, .48f);
        render(780, true);
        audio.play_music(match);
        audio.ambience(birds);
        render(66, true);
        audio.play(word, SoundCat::Voice);
        render(263, true);
        for (int i = 0; i < 6; ++i) {
            audio.play(foot, SoundCat::Effects, .22f);
            render(29, true);
        }
        audio.ambience(river);
        render(40, true);
        for (int i = 0; i < 4; ++i) {
            audio.play(splash, SoundCat::Effects, .22f);
            render(32, true);
        }
        audio.play(buy, SoundCat::Ui);
        render(132, true);
        audio.play(alert, SoundCat::Ui, .9f);
        render(136, true);
        audio.play(award, SoundCat::Ui);
        render(206, true);
        audio.play_at(fall, 200, 30, 900);
        render(321, true);
        audio.ambience(air);
        render(290, true);
        audio.play_music(won, false);
        audio.ambience(nullptr);
        render(int(won->frames() / 441) + 50, true);
    }
};
} // namespace em

int main(int argc, char **argv) {
    SDL_SetHintWithPriority(SDL_HINT_AUDIO_DRIVER, "dummy", SDL_HINT_OVERRIDE);
    try {
        em::AudioCheck::run(argc > 1 && std::string_view(argv[1]) == "--preview");
    } catch (const std::exception &e) {
        std::fprintf(stderr, "Audio check failed: %s\n", e.what());
        return 1;
    }
    SDL_Quit();
}
