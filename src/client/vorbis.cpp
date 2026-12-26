// [U-784] Local resource packs only. Network emotes keep their WAV reader.
#include "client/resources.hpp"

#include <filesystem>
#include <fstream>

#define STB_VORBIS_NO_STDIO
#define STB_VORBIS_NO_PUSHDATA_API
#define STB_VORBIS_NO_COMMENTS
#define STB_VORBIS_MAX_CHANNELS 2
#include <stb_vorbis.c>

namespace em {

std::unique_ptr<Sound> Resources::load_vorbis(const std::string& path) {
    constexpr int max_file = 32 * 1024 * 1024;
    constexpr int arena_size = 4 * 1024 * 1024;
    constexpr std::int64_t max_samples = 64 * 1024 * 1024;  // 128 MiB of interleaved S16, before and after resampling
    constexpr int mix_rate = 44'100;

    std::ifstream input(std::filesystem::path(path), std::ios::binary | std::ios::ate);
    const auto bytes = std::streamoff(input.tellg());
    if (bytes <= 0 || bytes > max_file) return nullptr;
    auto encoded = std::make_unique_for_overwrite<unsigned char[]>(bytes);
    if (!input.seekg(0).read(reinterpret_cast<char*>(encoded.get()), bytes)) return nullptr;

    // Limit setup tables and temporary storage separately from the PCM buffer.
    auto arena = std::make_unique_for_overwrite<char[]>(arena_size);
    const stb_vorbis_alloc alloc{arena.get(), arena_size};
    std::unique_ptr<stb_vorbis, decltype(&stb_vorbis_close)> stream(
        stb_vorbis_open_memory(encoded.get(), int(bytes), nullptr, &alloc), stb_vorbis_close);
    if (!stream) return nullptr;
    const auto info = stb_vorbis_get_info(stream.get());
    if (info.channels < 1 || info.channels > 2 || info.sample_rate < 8'000 || info.sample_rate > 192'000) return nullptr;
    const auto frames = stb_vorbis_stream_length_in_samples64(stream.get());
    if (frames <= 0 || frames > max_samples / info.channels) return nullptr;
    const auto count = frames * info.channels;
    if (count * mix_rate > max_samples * info.sample_rate) return nullptr;

    auto sound = std::make_unique<Sound>();
    sound->channels = info.channels;
    sound->samples.resize(std::size_t(count));
    if (stb_vorbis_get_samples_short_interleaved(stream.get(), info.channels, sound->samples.data(), int(count)) != frames ||
        stb_vorbis_get_error(stream.get()) != VORBIS__no_error) return nullptr;
    if (info.sample_rate == mix_rate) return sound;

    const SDL_AudioSpec src{SDL_AUDIO_S16, info.channels, int(info.sample_rate)};
    const SDL_AudioSpec dst{SDL_AUDIO_S16, info.channels, mix_rate};
    Uint8* data = nullptr;
    int length = 0;
    if (!SDL_ConvertAudioSamples(&src, reinterpret_cast<const Uint8*>(sound->samples.data()), int(count * sizeof(short)), &dst, &data, &length))
        return nullptr;
    const std::unique_ptr<Uint8, decltype(&SDL_free)> output(data, SDL_free);
    if (length <= 0 || length > max_samples * int(sizeof(short))) return nullptr;
    const auto* pcm = reinterpret_cast<const std::int16_t*>(output.get());
    sound->samples.assign(pcm, pcm + length / sizeof(short));
    return sound;
}

}  // namespace em
