#pragma once
// [U-97][U-197][U-199][U-200] Resource packs. Folder layout (a custom pack may override any file; anything
// missing falls back to the "default" pack, and if that is missing too the game draws placeholders):
//
//   resourcepacks/<pack>/pack.txt                         [U-698] name, description, kind, author, … (resourcepacks/README.txt)
//   resourcepacks/<pack>/champions/<id>/base/             icon.bmp  splash.bmp   (no skin)
//   resourcepacks/<pack>/champions/<id>/skins/<skin>/     icon.bmp  splash.bmp  sounds/*.wav or *.ogg ([U-667] its 3D model: models3d/<id>__<skin>.glb)
//   resourcepacks/<pack>/textures/                        ground / trees / bushes / walls (*.png or *.bmp)
//   resourcepacks/<pack>/icons/skills/<slug>.png          skill icons   (slug: "Fire Lord's Mantle" → fire_lords_mantle)
//   resourcepacks/<pack>/icons/summoners/<slug>.png       summoner spell icons
//   resourcepacks/<pack>/icons/items/<slug>.png           item icons
//   resourcepacks/<pack>/screens/<name>.png               menu / loading / victory / defeat pictures
//   resourcepacks/<pack>/models3d/<id>.glb                [U-667] the 3D models (<champion>__<skin>.glb a skin's, <id>_lod.glb far away)
//   resourcepacks/<pack>/sounds/                          effects + interface sounds (*.wav or Vorbis *.ogg)
//   resourcepacks/<pack>/music/                           menu, match, victory, defeat (*.wav or Vorbis *.ogg)
//
// <id> = champion name in lower case with '_' for spaces (e.g. "toph_beifong").
// [U-698] manifest.json (tools/pack_index.py): files are found through it; numbered variants <file>_01, <file>_02 … are used in the order
// of the game key variant.<id> (game/packs.hpp, docs/making-a-pack.md).
#include <SDL3/SDL.h>

#include <cstdint>
#include <future>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace em {

struct SkillDef;

struct Sound {
    // [U-777] Keep recordings in compact interleaved PCM. The mixer
    // accumulates in float at 44.1 kHz, with one pan per positional effect.
    std::vector<std::int16_t> samples;
    int channels = 1;
    [[nodiscard]] std::size_t frames() const { return samples.size() / std::size_t(channels); }
};

class Resources {
public:
    ~Resources();
    void release_images();  // [U-776] before the renderer is destroyed
    // [U-478] packs in ORDER, comma-separated ("my_pack,autumn_realm"): like Minecraft, a file in an earlier pack wins;
    // then the game version's own pack, then the map's pack, then "default".
    void init(SDL_Renderer* r, std::string packs);
    void set_lobby_packs(const std::string& packs);  // [U-698] the lobby's packs (step 3): after mine, before the version's
    // [U-698] every file the packs give now and the folder it comes from (the first that has it), sorted by path
    [[nodiscard]] std::vector<std::pair<std::string, std::string>> sources() const;
    [[nodiscard]] const std::vector<std::string>& lobby_packs() const { return lobby_; }
    [[nodiscard]] static std::vector<std::string> split_packs(const std::string& packs);
    [[nodiscard]] std::vector<std::string> packs() const;          // folders in resourcepacks/
    [[nodiscard]] std::vector<std::string> skins_of(int champ) const;  // skin folders of a champion ([U-667] and its skins that are only a 3D model)
    SDL_Texture* champion_icon(int champ, const std::string& skin);
    SDL_Texture* champion_splash(int champ, const std::string& skin);
    SDL_Texture* texture(const std::string& relative);             // e.g. "textures/tree.bmp" (.png tried first)
    SDL_Texture* skill_icon(const SkillDef& skill);  // icons/{skills,summoners}/<slug>.png
    SDL_Texture* item_icon(std::string_view item_name);            // icons/items/<slug>.png [U-257]
    [[nodiscard]] static std::string slug(std::string_view name);  // "Fire Lord's Mantle" → "fire_lords_mantle"
    [[nodiscard]] std::string file(const std::string& relative) const { return find(relative); }  // path in the pack (or default), "" = none
    // A far mesh belongs to the selected full-size variant in the same folder.
    [[nodiscard]] std::string model_file(const std::string& id, bool far_mesh = false) const;
    SDL_Texture* texture_from_bmp(std::uint32_t key, const std::vector<std::uint8_t>& bytes);  // network skins
    const Sound* sound_from_wav(std::uint32_t key, const std::vector<std::uint8_t>& bytes);     // [U-414] network emotes
    [[nodiscard]] std::vector<std::uint8_t> skin_upload(int champ, const std::string& skin) const;  // [U-200]
    bool champion_audio_enabled();
    struct ChampionTake {
        bool mapped = false;
        std::shared_ptr<const Sound> clip;
    };
    ChampionTake champion_sound(int champion, std::string_view skin, std::string_view event, std::string_view channel, bool audible);
    const Sound* sound(const std::string& name);  // sounds/<name> (WAV first within each pack)
    const Sound* music(const std::string& name);  // music/<name>
    // [U-721] a match's sounds read behind the loading screen: preload_sounds lists every sound of the packs and the match music
    // (champions' own folders only of `champions`: their ids), preload_sounds_step reads them for about `ms` milliseconds; both
    // return how many are still to read
    int preload_sounds(const std::vector<std::string>& champions);
    int preload_sounds_step(double ms);
    [[nodiscard]] static std::string champion_id(int champ);
    [[nodiscard]] static std::string skin_label(std::string_view id, int champion = -1);
    [[nodiscard]] bool matches_champion(int champ, std::string_view folded_query) const;
    [[nodiscard]] std::string pack() const;  // the whole search order as one key (sprite cache)
    // Expire cached paths, including misses, even on a quick rematch with
    // the same search order. search_dirs rebuilds the indexes on next use.
    void refresh_match_paths() { found_dirs_.clear(); }
    // [U-636] at most this many pictures are read from the disk until the next call (−1 = no limit): a screen full of new icons
    // (the champion grid: ~80 at once, 260 ms) fills in over a few frames, the not-yet-read ones are nullptr meanwhile
    void load_budget(int n) { budget_ = n; }
    // [U-721] while on, a new picture is decoded on a worker thread: nullptr until it is ready (the loading screen's splash arts: ten at
    // once held its first frame ~400 ms), then made a texture on a later call (load_budget of them a frame)
    void load_async(bool on) { async_ = on; }

private:
    [[nodiscard]] const std::string& find(const std::string& relative) const;  // pack first, then default
    [[nodiscard]] const std::string& find_image(std::string_view relative) const;  // .png or .bmp
    SDL_Texture* load_texture(const std::string& path);
    const Sound* pack_sound(const std::string& stem);
    static std::unique_ptr<Sound> load_vorbis(const std::string& path);
    struct ChampionBank;
    std::shared_ptr<ChampionBank> bank_;
    static std::unique_ptr<Sound> decode_sound(const std::string& path);
    const Sound* load_sound(const std::string& path);
    SDL_Renderer* r_ = nullptr;
    std::vector<std::string> imported_;  // local skin caches for this game
    std::vector<std::string> order_;  // [U-478] the chosen packs, first = strongest
    std::vector<std::string> lobby_;  // [U-698]
    std::string lobby_text_;
    [[nodiscard]] const std::vector<std::string>& search_dirs() const;  // full paths, in order
    // [U-636] where each asked file was found ("" = nowhere) for this search order: the champion select asked the disk ~400
    // times a frame. Forgotten when the order changes (pack, version, map) and every few seconds (a file added meanwhile).
    // [U-778] Keep separate keys for file paths, image stems and champion ids.
    struct PathHash {
        using is_transparent = void;
        std::size_t operator()(std::string_view path) const noexcept { return std::hash<std::string_view>{}(path); }
    };
    mutable std::unordered_map<std::string, std::string> found_;
    mutable std::unordered_map<std::string, std::string, PathHash, std::equal_to<>> images_;
    mutable std::unordered_map<std::string, std::vector<std::string>> skins_;
    mutable std::unordered_map<std::string, std::string> aliases_;
    mutable bool aliases_loaded_ = false;
    mutable std::string pack_key_;
    mutable std::vector<std::string> installed_;
    mutable std::uint64_t refresh_packs_ = 0;
    mutable std::vector<std::string> found_dirs_;
    mutable std::uint64_t found_ms_ = 0;
    mutable unsigned found_gen_ = 0;  // [U-698] (rules_gen: the variant keys)
    [[nodiscard]] static bool in_pack(const std::string& dir, const std::string& relative);       // [U-698] (its manifest, else the disk)
    [[nodiscard]] static std::vector<std::string> variant_names(const std::string& relative);   // [U-698]
    int budget_ = -1;
    bool async_ = false;                                            // [U-721]
    std::map<std::string, std::future<SDL_Surface*>> decoding_;     // [U-721] (by path)
    std::map<std::string, SDL_Texture*> textures_;
    struct NetworkImage {
        std::vector<std::uint8_t> bytes;
        std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)> texture{nullptr, &SDL_DestroyTexture};
    };
    std::unordered_map<std::uint32_t, NetworkImage> network_images_;
    std::map<std::string, std::unique_ptr<Sound>> sounds_;
    mutable std::unordered_map<std::string, const Sound*> resolved_sounds_;  // [U-784] stems for the current search order
    std::vector<std::string> to_preload_;  // [U-721] relative stems
};

}  // namespace em
