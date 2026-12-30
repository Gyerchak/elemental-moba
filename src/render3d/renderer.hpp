#pragma once
// [U-667] THE 3D renderer: one system for everything that stands on the map (docs/RENDER3D.md). It runs on the SDL renderer's own
// GPU device (SDL_gpu, Vulkan): its pass draws into a texture of that renderer (with a depth buffer, MSAA by quality), and the 2D
// code then draws that texture and the HUD over it. Per frame:
//   begin(camera, light, time) → draw(...) / draw_skinned(...) for every model, effects().add(...) for the skill effects → end() = the
//   picture (an SDL_Texture to draw)
// Still models are drawn instanced (one draw per model part for all its copies); skinned ones bring their joints' matrices
// (anim.hpp evaluate, sampled at render time) and are skinned on the GPU.
#include <SDL3/SDL.h>

#include <array>
#include <condition_variable>
#include <deque>
#include <initializer_list>
#include <map>
#include <memory>
#include <mutex>
#include <span>
#include <functional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "core/world_clock.hpp"
#include "render3d/anim.hpp"
#include "render3d/camera.hpp"
#include "render3d/effects.hpp"
#include "render3d/model.hpp"
#include "render3d/terrain.hpp"

namespace em::r3d {

// [U-670] Every GPU allocation, map and command buffer of the 3D renderer goes through these: a failure (no memory left: another program —
// ComfyUI — holds the graphics card) is logged once per kind and gives nullptr; the callers fall back (a white texture, a frame or a
// draw skipped, a retry later) and never write into what was not made. EM_R3D_FAIL_ALLOC=<0 … 100>: that many percent fail (a test).
namespace gpu {
[[nodiscard]] SDL_GPUTexture* texture(SDL_GPUDevice* d, const SDL_GPUTextureCreateInfo& i);
[[nodiscard]] SDL_GPUBuffer* buffer(SDL_GPUDevice* d, const SDL_GPUBufferCreateInfo& i);
[[nodiscard]] SDL_GPUTransferBuffer* transfer(SDL_GPUDevice* d, const SDL_GPUTransferBufferCreateInfo& i);
[[nodiscard]] void* map(SDL_GPUDevice* d, SDL_GPUTransferBuffer* t, bool cycle);
[[nodiscard]] SDL_GPUCommandBuffer* commands(SDL_GPUDevice* d);
[[nodiscard]] SDL_GPUGraphicsPipeline* pipeline(SDL_GPUDevice* d, const SDL_GPUGraphicsPipelineCreateInfo& i);
[[nodiscard]] SDL_GPUSampler* sampler(SDL_GPUDevice* d, const SDL_GPUSamplerCreateInfo& i);
}  // namespace gpu

// the light of one moment (linear colours)
struct Light {
    Vec3 sun_dir{0.4f, 0.8f, 0.3f};  // towards the sun (or the moon at night)
    float sun_up = 1;                // 0 … 1: how much of it reaches the ground
    Vec3 sun_col{1.0f, 0.95f, 0.86f};
    Vec3 sky_col{0.4f, 0.45f, 0.54f}, ground_col{0.2f, 0.17f, 0.14f};
    Vec3 zenith{0.18f, 0.36f, 0.8f}, horizon{0.62f, 0.74f, 0.88f};
    float haze = 1.f / 60'000.f;     // per unit of distance (perspective cameras only)
    // [U-645] the sky's own things (sky.frag): the sun's and the moon's angles on their arc (0 = rising in the east), the planets in a row,
    // the moon over the sun (an eclipse), how dark it is (the stars), the moon's light, [U-565] the comet (0 … 1: set by the game)
    float sun_arc = 0, moon_arc = 0, stars = 0, moon_light = 0, comet = 0;
    bool planets = false, eclipse = false;
    bool bloom = false;  // [U-777] reserve headroom for the client's additive bloom pass
};
// [U-645] the sky clock's light: the sun by day (orange when low), the moon at night (as bright as its phase)
[[nodiscard]] Light sky_light(const SkyState& s);

struct Instance {
    Mat4 world;                      // model metres → units (math3d.hpp place)
    Vec4 tint{1, 1, 1, 1};           // multiplies the lit colour (a selected unit: brighter)
    std::uint8_t team[4] = {0, 0, 0, 0};  // rgb = the team colour, a = how much the marked parts take it
    bool form = false;           // CPU batch selection only, not part of the GPU layout
};

class Renderer {
public:
    Renderer() = default;
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;
    ~Renderer();
    bool init(SDL_Renderer* r, bool stage = false);  // false = no 3D here (no GPU device or shaders); SDL_GetError says why
                                     // [U-647] stage: models alone (no sky, a clear background, the models' alpha kept: premultiplied)
    [[nodiscard]] bool ready() const { return dev_ != nullptr; }
    void set_models_hidden(bool hidden) { models_hidden_ = hidden; }  // [U-685] draw() / draw_skinned() draw nothing (the developer view)
    using Landscape = std::array<int, 4>;
    static constexpr const char* landscape_keys[] = {"paint", "foliage", "waves", "shadows"};
    void set_landscape_values(const Landscape& values);
    [[nodiscard]] Landscape landscape_values() const;
    void set_scene_shadows(bool on) { scene_shadows_ = on; }
    void set_landscape(const std::string& path);  // [U-773] optional resource pack art settings
    void set_quality(int q);         // 0 … 3 → MSAA 1 / 2 / 4 / 8 (as far as the GPU allows), anisotropic filtering from 2
    [[nodiscard]] int samples() const { return samples_; }
    int load_model(const std::string& path);  // the model's id, read now (the tools; -1 = it could not be read; SDL_GetError says why)
    int add_model(std::unique_ptr<ModelData> d);  // [U-667] a model made in memory (the game's placeholders); its id, -1 = empty
    void update_cliff(int chunk, const Grid& g);
    void draw_cliff(int chunk);
    // [U-669] a model read on a worker thread (the .glb and its pictures decoded there; pictures bigger than max_tex px scaled down to it,
    // 0 = as they are) and made on the GPU in small slices by pump(): its id at once; model(id) is nullptr until it is ready (and stays so
    // when the file cannot be read)
    int load_model_async(const std::string& path, int max_tex = 0);
    // [U-669] makes what the workers have read on the GPU (a model's buffers, then its textures one at a time) for about `ms` milliseconds
    // (0: none); returns how many models are still on the way
    int pump(double ms);
    [[nodiscard]] const ModelData* model(int id) const { return model_ok(id) ? models_[std::size_t(id)].data.get() : nullptr; }
    [[nodiscard]] std::int64_t vram() const { return vram_; }  // [U-669] bytes of the models' buffers and textures on the GPU
    // the surfaces' textures: file_of(layer) = the .png of each layer of ground_layers() ([U-698] each one from the first pack that has it,
    // its variant included; "" = mid grey)
    bool set_ground(const std::function<std::string(std::string_view layer)>& file_of);
    // [U-669] a ground layer's mean colour (sRGB; a = 0: not known — no texture), for the minimap
    [[nodiscard]] FxColor ground_mean(int layer) const { return layer >= 0 && std::size_t(layer) < ground_mean_.size() ? ground_mean_[std::size_t(layer)] : FxColor{0, 0, 0, 0}; }
    // [U-326] one picture for the whole map (stretched over the 512 × 512 cells), `pct` % of the ground's colour (100 = instead of the
    // surfaces' textures); "" or pct 0 = none. False: it could not be read / made.
    bool set_map_picture(const std::string& png, int pct, std::vector<FxColor>* minimap = nullptr);
    void set_terrain(const Grid& g);                   // the first time: all of it; then only what changed
    void adopt_terrain(Terrain&& built, std::span<const TerrainVertex> vertices);
    void set_places(std::vector<std::uint8_t> places) { terrain_.set_places(std::move(places)); }  // [U-667] (Terrain::set_places)
    [[nodiscard]] const Terrain& terrain() const { return terrain_; }
    // [U-637] the fog of war and the night per cell (kGridSize² RGBA as packed by the 2D view: rgb = the layer's tint, a = how much);
    // empty = everything seen
    void set_light_map(std::span<const std::uint32_t> px);
    // [U-778] After set_light_map, only these cells can have changed in the current fog fade.
    void update_light_map(std::span<const std::uint32_t> px, std::span<const std::uint32_t> changed);
    // [U-667] the ground layer: a target texture of the SDL renderer the 2D code drew on (skill shapes, rings, the aim …; over a clear
    // picture, so premultiplied), laid on the terrain where uv = (x * su + ou, z * sv + ov) is inside 0 … 1; nullptr = none
    void set_ground_overlay(SDL_Texture* t, float su, float sv, float ou, float ov);

    void begin(const Camera& cam, const Light& light, double time);
    void draw(int model, const Instance& inst);
    void draw_skinned(int model, const Instance& inst, std::span<const JointRows> joints);
    SDL_Texture* end();              // the 3D picture (cam.w × cam.h), nullptr when not ready
    // [U-667] phase C: the skill effects of this frame (effects.hpp); a skill's own picture as a texture for them (its id)
    [[nodiscard]] Effects& effects() { return fx_; }
    int fx_picture(const SDL_Surface* s);

    struct Stats {
        int draws = 0, instances = 0, culled = 0, chunks = 0;
        std::int64_t triangles = 0;
    };
    [[nodiscard]] const Stats& stats() const { return stats_; }

private:
    bool models_hidden_ = false;  // [U-685]
    struct GpuInstance {             // 80 bytes, the instance stream of mesh.vert / skin.vert
        float m[3][4];
        float tint[4];
        std::uint8_t team[4];
        std::uint32_t joint_base, flags, pad;
    };
    struct GpuModel {
        std::unique_ptr<ModelData> data;  // (nullptr: still on the way)
        SDL_GPUBuffer* vb = nullptr, *ib = nullptr;
        std::vector<SDL_GPUTexture*> tex;  // [U-670] nullptr: not made (no GPU memory then): drawn white, made again later (retry_textures)
        Vec3 centre;
        int batch[3] = {-1, -1, -1};  // still, skinned, skinned with alternate atlas
        float radius = 0;
        std::int64_t tris = 0;
    };
    enum class Pipe : int { Sky, Terrain, Mesh, Skin };
    SDL_GPUGraphicsPipeline* pipeline(Pipe p, bool cull, bool shadow = false);
    bool shadow_targets(int side);
    void draw_batches(SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* rp, bool shadow);
    SDL_GPUTexture* shadow_ = nullptr, *shadow_depth_ = nullptr;
    int shadow_side_ = 0, quality_ = 2;
    bool scene_shadows_ = true;
    double shadow_retry_at_ = 0;
    float landscape_[4] = {1, 1, 1, 1};  // paint, foliage, waves, shadow opacity
    SDL_GPUTexture* texture(const SDL_Surface* s, bool srgb, bool mips);
    struct BufferData { SDL_GPUBuffer* dst; const void* data; std::uint32_t bytes; };
    bool upload(std::initializer_list<BufferData> parts);
    bool targets(int w, int h);  // [U-670] false: they could not be made (no picture this frame)
    void add(int model, const Instance& inst, std::uint32_t joint_base, bool skinned);
    [[nodiscard]] bool model_ok(int id) const { return id >= 0 && std::size_t(id) < models_.size() && models_[std::size_t(id)].data && models_[std::size_t(id)].ib; }
    bool make_buffers(GpuModel& g, const ModelData& d);  // [U-670] false: no GPU memory (nothing kept)
    SDL_GPUTexture* model_texture(ModelData& d, std::size_t i);  // [U-669] picture i of a model on the GPU (its pixels freed then)
    void finish(int id, GpuModel g, std::unique_ptr<ModelData> d);
    void retry_textures();  // [U-670] the textures that could not be made: again, one model at a time, every 0.5 s
    // [U-669] reading models in the background
    struct Making {
        int id = -1;
        std::unique_ptr<ModelData> data;  // nullptr: it could not be read (err)
        std::string path, err;
        int max_tex = 0;
        GpuModel g;
        bool buffers = false;
        double retry_at = 0;
    };
    std::mutex read_mu_;
    std::condition_variable_any read_cv_;
    std::deque<Making> to_read_, read_;  // waiting for a worker; read by one (both under read_mu_)
    std::deque<Making> making_, waiting_;  // being made on the GPU; [U-670] their buffers could not be made: again every 2 s
    std::vector<std::jthread> readers_;
    int on_way_ = 0;
    std::int64_t vram_ = 0;
    std::vector<FxColor> ground_mean_;
    double retry_tex_at_ = 0;

    SDL_Renderer* ren_ = nullptr;
    SDL_GPUDevice* dev_ = nullptr;
    bool stage_ = false;             // [U-647]
    SDL_GPUShader* sh_[8] = {};      // sky v/f, terrain v/f, mesh v, skin v, mesh f
    std::map<int, SDL_GPUGraphicsPipeline*> pipes_;
    std::map<int, double> pipe_retry_;  // [U-670] a pipeline that could not be made: when to try again
    SDL_GPUSampler* s_repeat_ = nullptr, *s_nearest_ = nullptr, *s_clamp_ = nullptr;
    SDL_GPUTexture* white_ = nullptr, *ground_ = nullptr, *cells_ = nullptr, *lightmap_ = nullptr, *map_pic_ = nullptr;
    SDL_GPUTexture* overlay_ = nullptr;  // [U-667] (the SDL renderer's: not ours to release)
    float overlay_map_[4] = {0, 0, -1, -1};
    float map_relief_ = 0;     // Optional painted detail, disabled for legacy maps and preview stages.
    float cliff_wear_ = 0;
    float map_pic_pct_ = 0;  // [U-326]
    SDL_GPUBuffer* terrain_vb_ = nullptr, *terrain_ib_ = nullptr;
    SDL_GPUBuffer* inst_buf_ = nullptr, *joint_buf_ = nullptr;
    std::uint32_t inst_cap_ = 0, joint_cap_ = 0, frame_tb_cap_ = 0;
    SDL_GPUTransferBuffer* frame_tb_ = nullptr;
    SDL_GPUTextureFormat color_fmt_ = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    SDL_Texture* out_ = nullptr;     // the picture (a target texture of the SDL renderer)
    SDL_GPUTexture* msaa_ = nullptr, *depth_ = nullptr;
    // [U-667] the opaque pass's second target: every pixel's depth value again (R32F; resolved to zres_ with MSAA), read by the effects
    SDL_GPUTexture* zbuf_ = nullptr, *zres_ = nullptr;
    Effects fx_;
    bool fx_ok_ = false;
    int w_ = 0, h_ = 0, samples_ = 1, target_samples_ = 0;
    std::vector<GpuModel> models_;
    std::array<int, kChunks * kChunks> cliff_handles_{};  // 0 or model ID + 1
    Terrain terrain_;
    std::vector<TerrainVertex> chunk_vertices_;
    std::vector<std::uint32_t> light_px_;
    GridUpload light_dirty_;
    struct UploadStats {  // [U-778] EM_R3D_UPLOAD_STATS, one summary at shutdown
        std::uint64_t frames = 0, light_updates = 0, terrain_updates = 0;
        std::uint64_t light_bytes = 0, terrain_bytes = 0, geometry_bytes = 0, copies = 0;
        bool enabled = false;
    } uploads_;
    // this frame
    Camera cam_;
    Light light_;
    Frustum frustum_;
    double time_ = 0;
    struct Batch { int model; bool skinned, form; std::vector<GpuInstance> inst; };
    std::vector<Batch> batches_;     // per model and kind, reused frame to frame
    std::vector<JointRows> joints_;  // 12 floats per joint
    Stats stats_;
};

}  // namespace em::r3d
