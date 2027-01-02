// [U-667] See renderer.hpp. The GPU side: shaders (SPIR-V; MSL on macOS when the CI made it), a pipeline cache, uploads, the pass.
#include "render3d/renderer.hpp"
#include "render3d/cliffs.hpp"

#include <algorithm>
#include <future>
#include <fstream>
#include <sstream>
#include <bit>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <unordered_set>

#include "render3d/shaders/shaders_spv.hpp"
#if __has_include("render3d/shaders/shaders_msl.hpp")  // [U-667] made by the macOS CI from the SPIR-V (docs/RENDER3D.md "Shaders")
#include "render3d/shaders/shaders_msl.hpp"
#define EM_R3D_MSL 1
#endif

namespace em::r3d {

namespace {

struct ShaderDef {
    const std::uint32_t* spv;
    std::size_t bytes;
    const char* msl;  // nullptr = none
    SDL_GPUShaderStage stage;
    Uint32 samplers, storage, uniforms;
};
#ifdef EM_R3D_MSL
#define EM_SH(name, stage, smp, sto, ubo) {shaders::k_##name, sizeof(shaders::k_##name), shaders::k_##name##_msl, stage, smp, sto, ubo}
#else
#define EM_SH(name, stage, smp, sto, ubo) {shaders::k_##name, sizeof(shaders::k_##name), nullptr, stage, smp, sto, ubo}
#endif
constexpr auto kV = SDL_GPU_SHADERSTAGE_VERTEX;
constexpr auto kF = SDL_GPU_SHADERSTAGE_FRAGMENT;
const ShaderDef kShaders[8] = {EM_SH(sky_vert, kV, 0, 0, 0),     EM_SH(sky_frag, kF, 0, 0, 1),  EM_SH(terrain_vert, kV, 0, 0, 1),
                               EM_SH(terrain_frag, kF, 6, 0, 1), EM_SH(mesh_vert, kV, 0, 0, 1), EM_SH(skin_vert, kV, 0, 1, 1),
                               EM_SH(mesh_frag, kF, 3, 0, 2), EM_SH(shadow_frag, kF, 1, 0, 1)};
#undef EM_SH

// the uniform block every 3D shader shares (common.glsl Frame, std140)
struct FrameU {
    float view_proj[16];
    float eye[4], sun_dir[4], sun_col[4], sky_col[4], ground_col[4], haze_col[4], map[4];
    float overlay[4];  // [U-667] the ground layer: uv = world.xz * xy + zw
    float shadow[4], landscape[4];
    float mappic[4];   // [U-326] x = how much of the map's one picture covers the ground (0 … 1)
};
struct SkyU {
    float inv_view_proj[16];
    float zenith[4], horizon[4];
    float arc[4], night[4];  // [U-645] sky.frag: the sun's and the moon's angles, the planets, the eclipse; the dark, the moon, time, the comet
};

Vec3 mixv(Vec3 a, Vec3 b, float t) { return lerp(a, b, std::clamp(t, 0.f, 1.f)); }

// [U-670] (a test: EM_R3D_FAIL_ALLOC=N makes N % of the GPU allocations fail, as with the graphics card full)
bool test_fail(const char* what) {
    static const int pct = [] {
        const char* e = SDL_getenv("EM_R3D_FAIL_ALLOC");
        return e ? std::clamp(std::atoi(e), 0, 100) : 0;
    }();
    if (pct == 0) return false;
    static std::uint32_t n = 0;
    std::uint32_t h = ++n * 2'654'435'761u;
    h ^= h >> 15, h *= 2'246'822'519u, h ^= h >> 13;
    if (h % 100 >= std::uint32_t(pct)) return false;
    SDL_SetError("EM_R3D_FAIL_ALLOC: %s failed on purpose", what);
    return true;
}
// [U-670] said once per kind: what could not be made, and why
template <class T>
T* checked(T* p, const char* what) {
    static std::unordered_set<const char*> said;
    if (!p && said.insert(what).second) SDL_Log("render3d: %s could not be made (%s): drawn without it, tried again later", what, SDL_GetError());
    return p;
}

}  // namespace

namespace gpu {
SDL_GPUTexture* texture(SDL_GPUDevice* d, const SDL_GPUTextureCreateInfo& i) {
    return checked(test_fail("a texture") ? nullptr : SDL_CreateGPUTexture(d, &i), "a texture");
}
SDL_GPUBuffer* buffer(SDL_GPUDevice* d, const SDL_GPUBufferCreateInfo& i) { return checked(test_fail("a buffer") ? nullptr : SDL_CreateGPUBuffer(d, &i), "a buffer"); }
SDL_GPUTransferBuffer* transfer(SDL_GPUDevice* d, const SDL_GPUTransferBufferCreateInfo& i) {
    return checked(test_fail("a transfer buffer") ? nullptr : SDL_CreateGPUTransferBuffer(d, &i), "a transfer buffer");
}
void* map(SDL_GPUDevice* d, SDL_GPUTransferBuffer* t, bool cycle) {
    return t ? checked(test_fail("a mapped buffer") ? nullptr : SDL_MapGPUTransferBuffer(d, t, cycle), "a mapped buffer") : nullptr;
}
SDL_GPUCommandBuffer* commands(SDL_GPUDevice* d) { return checked(test_fail("a command buffer") ? nullptr : SDL_AcquireGPUCommandBuffer(d), "a command buffer"); }
SDL_GPUGraphicsPipeline* pipeline(SDL_GPUDevice* d, const SDL_GPUGraphicsPipelineCreateInfo& i) {
    return checked(test_fail("a pipeline") ? nullptr : SDL_CreateGPUGraphicsPipeline(d, &i), "a pipeline");
}
SDL_GPUSampler* sampler(SDL_GPUDevice* d, const SDL_GPUSamplerCreateInfo& i) { return checked(test_fail("a sampler") ? nullptr : SDL_CreateGPUSampler(d, &i), "a sampler"); }
}  // namespace gpu

Light sky_light(const SkyState& s) {
    Light l;
    float day = float(sunlight1000(s.second_of_day)) / 1000.f;
    const float a = (float(s.second_of_day) / 86'400.f - 0.25f) * 6.2832f;  // 06:00 = the sun rises in the east, noon = high
    // [U-645] the moon: the sun's angle minus its age (new: beside the sun, full: opposite); in an eclipse it slides over the sun (from 2.2
    // sun radii before noon to as far after it, darkest at noon) and the day darkens
    l.sun_arc = a, l.moon_arc = a - float(s.moon_age_days) / float(WorldClock::kMoonCycleDays) * 6.2832f;
    if (s.solar_eclipse) {
        const float k = float(s.real_ms - eclipse_noon_ms(s.game_day)) / 30'000.f;
        l.eclipse = std::abs(k) < 1.5f, l.moon_arc = a + 0.07f * k;
        day *= std::clamp(std::abs(k), 0.f, 1.f);
    }
    l.planets = s.planetary_alignment, l.stars = 1 - day, l.moon_light = float(s.moon_light_pct) / 100.f;
    l.haze = (1.f + 0.50f * (1.f - day)) / 25000.f;  // [U-773] aerial perspective
    const float moon = float(s.moon_light_pct) / 100.f;
    const Vec3 sun = normalize(Vec3{std::cos(a), std::sin(a), 0.45f});
    const float low = std::clamp(1 - sun.y * 3, 0.f, 1.f);  // near the horizon: orange
    if (day > 0.02f) {
        l.sun_dir = {sun.x, std::max(sun.y, 0.08f), sun.z};
        l.sun_dir = normalize(l.sun_dir);
        l.sun_col = mixv({1.0f, 0.95f, 0.86f}, {1.0f, 0.55f, 0.3f}, low) * day;
        l.sun_up = 1;
    } else {  // the moon across the sky from the sun, as bright as its phase
        l.sun_dir = normalize(Vec3{-sun.x, std::max(-sun.y, 0.25f), 0.3f});
        l.sun_col = Vec3{0.32f, 0.4f, 0.62f} * (0.15f + 0.6f * moon);
        l.sun_up = 1;
    }
    const float amb = 0.18f + 0.82f * day;
    l.sky_col = mixv({0.06f, 0.08f, 0.14f}, {0.4f, 0.45f, 0.54f}, amb) * (day > 0.02f ? 1.f : 0.7f + 0.6f * moon);
    l.ground_col = l.sky_col * Vec3{0.5f, 0.42f, 0.34f};
    l.zenith = mixv({0.01f, 0.015f, 0.04f}, {0.16f, 0.34f, 0.78f}, day);
    l.horizon = mixv(mixv({0.03f, 0.04f, 0.08f}, {0.62f, 0.74f, 0.88f}, day), {0.95f, 0.5f, 0.25f}, low * day * 0.8f);
    return l;
}

Renderer::~Renderer() {
    // Stop taking new jobs, then let in-flight decodes publish their results.
    // Join without read_mu_: a finishing worker needs it for read_. GPU-owned
    // partial uploads in making_ and waiting_ are reclaimed below.
    for (auto& reader : readers_) reader.request_stop();
    readers_.clear();
    if (uploads_.enabled && uploads_.frames) {
        constexpr double mb = 1.0 / (1024 * 1024);
        constexpr double full = kGridSize * kGridSize * 4 * mb;
        SDL_Log("EM_R3D_UPLOAD_STATS %s: %llu frames, light %.3f/%.3f MiB, terrain %.3f/%.3f MiB (actual/full), %llu texture copies, instances+joints %.3f MiB",
                stage_ ? "stage" : "world", static_cast<unsigned long long>(uploads_.frames),
                uploads_.light_bytes * mb, uploads_.light_updates * full, uploads_.terrain_bytes * mb, uploads_.terrain_updates * full,
                static_cast<unsigned long long>(uploads_.copies), uploads_.geometry_bytes * mb);
    }
    if (out_) SDL_DestroyTexture(out_);
    if (!dev_) return;
    fx_.release();
    for (auto& [k, p] : pipes_)
        if (p) SDL_ReleaseGPUGraphicsPipeline(dev_, p);
    for (SDL_GPUShader* s : sh_)
        if (s) SDL_ReleaseGPUShader(dev_, s);
    for (SDL_GPUSampler* s : {s_repeat_, s_nearest_, s_clamp_})
        if (s) SDL_ReleaseGPUSampler(dev_, s);
    for (SDL_GPUTexture* t : {white_, ground_, cells_, lightmap_, map_pic_, shadow_, shadow_depth_, msaa_, depth_, zbuf_, zres_})
        if (t) SDL_ReleaseGPUTexture(dev_, t);
    for (SDL_GPUBuffer* b : {terrain_vb_, terrain_ib_, inst_buf_, joint_buf_})
        if (b) SDL_ReleaseGPUBuffer(dev_, b);
    if (frame_tb_) SDL_ReleaseGPUTransferBuffer(dev_, frame_tb_);
    for (std::deque<Making>* q : {&making_, &waiting_})
        for (Making& m : *q) models_[std::size_t(m.id)] = std::move(m.g);  // (what was made of them so far)
    for (GpuModel& m : models_) {
        if (m.vb) SDL_ReleaseGPUBuffer(dev_, m.vb);
        if (m.ib) SDL_ReleaseGPUBuffer(dev_, m.ib);
        for (SDL_GPUTexture* t : m.tex)
            if (t) SDL_ReleaseGPUTexture(dev_, t);
    }
}

bool Renderer::init(SDL_Renderer* r, bool stage) {
    ren_ = r, stage_ = stage;
    SDL_GPUDevice* dev = SDL_GetGPURendererDevice(r);
    if (!dev) return SDL_SetError("the renderer has no GPU device (not SDL's gpu renderer)");
    const SDL_GPUShaderFormat fmts = SDL_GetGPUShaderFormats(dev);
    const bool spirv = fmts & SDL_GPU_SHADERFORMAT_SPIRV, msl = (fmts & SDL_GPU_SHADERFORMAT_MSL) && kShaders[0].msl;
    if (!spirv && !msl) return SDL_SetError("3D: no shaders in a format this GPU driver reads (SPIR-V, or MSL on macOS)");
    // Keep ownership even on partial shader failure, so the retry releases
    // every shader we did create. A model preview needs only mesh and skin.
    dev_ = dev;
    for (int i = 0; i < int(std::size(kShaders)); ++i) {
        if (stage_ && (i < 4 || i == 7)) continue;
        const ShaderDef& d = kShaders[i];
        SDL_GPUShaderCreateInfo info{};
        if (spirv) {
            info.code = reinterpret_cast<const Uint8*>(d.spv), info.code_size = d.bytes, info.format = SDL_GPU_SHADERFORMAT_SPIRV, info.entrypoint = "main";
        } else {
            info.code = reinterpret_cast<const Uint8*>(d.msl), info.code_size = std::strlen(d.msl), info.format = SDL_GPU_SHADERFORMAT_MSL, info.entrypoint = "main0";
        }
        info.stage = d.stage, info.num_samplers = d.samplers, info.num_storage_buffers = d.storage, info.num_uniform_buffers = d.uniforms;
        sh_[i] = SDL_CreateGPUShader(dev, &info);
        if (!sh_[i] && i != 7) return false;  // [U-773] the shadow pass is optional
    }
    color_fmt_ = SDL_GetGPUTextureFormatFromPixelFormat(SDL_PIXELFORMAT_RGBA32);  // (what the renderer's RGBA32 target textures are)
    SDL_GPUSamplerCreateInfo si{};
    si.min_filter = si.mag_filter = SDL_GPU_FILTER_LINEAR, si.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_LINEAR;
    si.address_mode_u = si.address_mode_v = si.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
    si.max_lod = 16;
    si.address_mode_u = si.address_mode_v = si.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    s_clamp_ = gpu::sampler(dev_, si);
    si.min_filter = si.mag_filter = SDL_GPU_FILTER_NEAREST, si.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST, si.max_lod = 0;
    s_nearest_ = gpu::sampler(dev_, si);
    SDL_Surface* w = SDL_CreateSurface(1, 1, SDL_PIXELFORMAT_RGBA32);
    if (!w) return false;
    SDL_FillSurfaceRect(w, nullptr, 0xffffffffu);
    white_ = texture(w, true, false);
    SDL_DestroySurface(w);
    // the light map: kGridSize² RGBA, all clear until the game sets one
    SDL_GPUTextureCreateInfo ti{};
    ti.type = SDL_GPU_TEXTURETYPE_2D, ti.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, ti.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
    ti.width = ti.height = kGridSize, ti.layer_count_or_depth = 1, ti.num_levels = 1;
    lightmap_ = gpu::texture(dev_, ti);
    light_px_.assign(std::size_t(kGridSize) * kGridSize, 0);
    light_dirty_.full();
    uploads_.enabled = SDL_getenv("EM_R3D_UPLOAD_STATS") != nullptr;
    // Both the lobby and the creator render only models over transparent
    // black. The mesh shader still samples the clear light map.
    if (stage_) {
        set_quality(2);
        return s_repeat_ && s_clamp_ && s_nearest_ && white_ && lightmap_;
    }
    cells_ = gpu::texture(dev_, ti);
    // one chunk's triangles; every chunk uses them with its own first vertex
    std::vector<std::uint16_t> idx;
    for (int j = 0; j < kChunkCells; ++j)
        for (int i = 0; i < kChunkCells; ++i) {
            const auto a = std::uint16_t(j * (kChunkCells + 1) + i), b = std::uint16_t(a + 1), c = std::uint16_t(a + kChunkCells + 1), d = std::uint16_t(c + 1);
            idx.insert(idx.end(), {a, c, b, b, c, d});
        }
    SDL_GPUBufferCreateInfo bi{SDL_GPU_BUFFERUSAGE_INDEX, std::uint32_t(idx.size() * 2), 0};
    terrain_ib_ = gpu::buffer(dev_, bi);
    bi = {SDL_GPU_BUFFERUSAGE_VERTEX, std::uint32_t(kChunks * kChunks * kChunkVerts * sizeof(TerrainVertex)), 0};
    terrain_vb_ = gpu::buffer(dev_, bi);
    const bool idx_up = upload({{terrain_ib_, idx.data(), std::uint32_t(idx.size() * 2)}});
    fx_ok_ = fx_.init(dev_, color_fmt_);  // [U-667] (without them: no skill effects, the world still draws)
    if (!fx_ok_) SDL_Log("render3d: no effects (%s)", SDL_GetError());
    set_quality(2);
    return s_repeat_ && s_clamp_ && s_nearest_ && white_ && lightmap_ && cells_ && terrain_ib_ && terrain_vb_ && idx_up;  // ([U-670] else: tried again later)
}

void Renderer::set_quality(int q) {
    static constexpr SDL_GPUSampleCount kCounts[4] = {SDL_GPU_SAMPLECOUNT_1, SDL_GPU_SAMPLECOUNT_2, SDL_GPU_SAMPLECOUNT_4, SDL_GPU_SAMPLECOUNT_8};
    quality_ = std::clamp(q, 0, 3);
    int k = quality_;
    while (k > 0 && !(SDL_GPUTextureSupportsSampleCount(dev_, color_fmt_, kCounts[k]) && SDL_GPUTextureSupportsSampleCount(dev_, SDL_GPU_TEXTUREFORMAT_D32_FLOAT, kCounts[k]) &&
                      SDL_GPUTextureSupportsSampleCount(dev_, SDL_GPU_TEXTUREFORMAT_R32_FLOAT, kCounts[k]))) --k;
    samples_ = 1 << k;
    fx_.set_quality(q);  // [U-667] particles, flames, soft particles
    // the textures' sampler: anisotropic from quality 2 (the ground seen flat in the low cameras stays sharp)
    SDL_GPUSamplerCreateInfo si{};
    si.min_filter = si.mag_filter = SDL_GPU_FILTER_LINEAR, si.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_LINEAR;
    si.address_mode_u = si.address_mode_v = si.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
    si.max_lod = 16, si.enable_anisotropy = q >= 2, si.max_anisotropy = q >= 2 ? 8.f : 1.f;
    if (SDL_GPUSampler* sm = gpu::sampler(dev_, si)) {  // ([U-670] none: the old one stays)
        if (s_repeat_) SDL_ReleaseGPUSampler(dev_, s_repeat_);
        s_repeat_ = sm;
    }
}

// a texture from a picture: sRGB colours for what the eye sees, with mip levels (generated on the GPU)
SDL_GPUTexture* Renderer::texture(const SDL_Surface* s, bool srgb, bool mips) {
    if (!s) return nullptr;
    SDL_GPUTextureCreateInfo ti{};
    ti.type = SDL_GPU_TEXTURETYPE_2D;
    ti.format = srgb ? SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB : SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    ti.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | (mips ? SDL_GPU_TEXTUREUSAGE_COLOR_TARGET : 0);
    ti.width = Uint32(s->w), ti.height = Uint32(s->h), ti.layer_count_or_depth = 1;
    ti.num_levels = mips ? Uint32(std::bit_width(Uint32(std::max(s->w, s->h)))) : 1;
    SDL_GPUTexture* t = gpu::texture(dev_, ti);
    if (!t) return nullptr;
    const auto bytes = Uint32(s->w * s->h * 4);
    SDL_GPUTransferBufferCreateInfo tbi{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, bytes, 0};
    SDL_GPUTransferBuffer* tb = gpu::transfer(dev_, tbi);
    auto* dst = static_cast<std::uint8_t*>(gpu::map(dev_, tb, false));
    SDL_GPUCommandBuffer* cmd = dst ? gpu::commands(dev_) : nullptr;
    SDL_GPUCopyPass* cp = cmd ? SDL_BeginGPUCopyPass(cmd) : nullptr;
    if (!cp) {  // [U-670] no memory for its upload: no texture (the caller draws white and tries again later)
        if (dst) SDL_UnmapGPUTransferBuffer(dev_, tb);
        if (cmd) SDL_CancelGPUCommandBuffer(cmd);
        if (tb) SDL_ReleaseGPUTransferBuffer(dev_, tb);
        SDL_ReleaseGPUTexture(dev_, t);
        return nullptr;
    }
    if (s->pitch == s->w * 4) std::memcpy(dst, s->pixels, bytes);
    else for (int y = 0; y < s->h; ++y)
        std::memcpy(dst + std::size_t(y * s->w * 4), static_cast<const std::uint8_t*>(s->pixels) + std::size_t(y * s->pitch), std::size_t(s->w * 4));
    SDL_UnmapGPUTransferBuffer(dev_, tb);
    const SDL_GPUTextureTransferInfo src{tb, 0, 0, 0};
    SDL_GPUTextureRegion reg{};
    reg.texture = t, reg.w = Uint32(s->w), reg.h = Uint32(s->h), reg.d = 1;
    SDL_UploadToGPUTexture(cp, &src, &reg, false);
    SDL_EndGPUCopyPass(cp);
    if (mips && ti.num_levels > 1) SDL_GenerateMipmapsForGPUTexture(cmd, t);
    SDL_SubmitGPUCommandBuffer(cmd);
    SDL_ReleaseGPUTransferBuffer(dev_, tb);
    vram_ += std::int64_t(bytes) * (mips ? 4 : 3) / 3;
    return t;
}

// [U-778] One staging allocation and submission for a model's two buffers.
bool Renderer::upload(std::initializer_list<BufferData> parts) {
    std::uint32_t total = 0;
    for (const auto& part : parts) {
        if (!part.dst || !part.bytes || part.bytes > UINT32_MAX - total) return false;
        total += part.bytes;
    }
    SDL_GPUTransferBufferCreateInfo tbi{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, total, 0};
    SDL_GPUTransferBuffer* tb = gpu::transfer(dev_, tbi);
    void* mem = gpu::map(dev_, tb, false);
    SDL_GPUCommandBuffer* cmd = mem ? gpu::commands(dev_) : nullptr;
    SDL_GPUCopyPass* cp = cmd ? SDL_BeginGPUCopyPass(cmd) : nullptr;
    if (!cp) {  // [U-670]
        if (mem) SDL_UnmapGPUTransferBuffer(dev_, tb);
        if (cmd) SDL_CancelGPUCommandBuffer(cmd);
        if (tb) SDL_ReleaseGPUTransferBuffer(dev_, tb);
        return false;
    }
    std::uint32_t offset = 0;
    for (const auto& part : parts) {
        std::memcpy(static_cast<std::uint8_t*>(mem) + offset, part.data, part.bytes);
        offset += part.bytes;
    }
    SDL_UnmapGPUTransferBuffer(dev_, tb);
    offset = 0;
    for (const auto& part : parts) {
        const SDL_GPUTransferBufferLocation src{tb, offset};
        const SDL_GPUBufferRegion reg{part.dst, 0, part.bytes};
        SDL_UploadToGPUBuffer(cp, &src, &reg, false);
        offset += part.bytes;
    }
    SDL_EndGPUCopyPass(cp);
    const bool submitted = SDL_SubmitGPUCommandBuffer(cmd);
    SDL_ReleaseGPUTransferBuffer(dev_, tb);
    return submitted;
}

int Renderer::fx_picture(const SDL_Surface* s) {
    if (!dev_ || !s) return -1;
    SDL_Surface* rgba = SDL_ConvertSurface(const_cast<SDL_Surface*>(s), SDL_PIXELFORMAT_RGBA32);
    // Effect colours and the swapchain are both in display space.
    const int id = fx_.picture(texture(rgba, false, false));
    SDL_DestroySurface(rgba);
    return id;
}

int Renderer::load_model(const std::string& path) {
    if (!dev_) return -1;
    std::string err;
    std::unique_ptr<ModelData> d = load_glb(path, &err);
    if (!d) return SDL_SetError("%s", err.c_str()), -1;
    return add_model(std::move(d));
}

int Renderer::add_model(std::unique_ptr<ModelData> d) {
    if (!dev_ || !d || d->vertices.empty() || d->indices.empty()) return -1;
    GpuModel g;
    if (!make_buffers(g, *d)) return -1;
    for (std::size_t i = 0; i < d->images.size(); ++i) g.tex.push_back(model_texture(*d, i));
    models_.emplace_back();
    finish(int(models_.size()) - 1, std::move(g), std::move(d));
    return int(models_.size()) - 1;
}

void Renderer::update_cliff(int chunk, const Grid& grid) {
    auto& handle = cliff_handles_[std::size_t(chunk)];
    auto mesh = cliff_mesh(grid, chunk, cliff_wear_);
    if (!handle) {
        if (mesh) handle = 1 + add_model(std::move(mesh));
        return;
    }
    // Keep the handle and batch slot stable when terrain breaks or regrows.
    auto& old = models_[std::size_t(handle - 1)];
    GpuModel replacement;
    if (mesh && !make_buffers(replacement, *mesh)) return;
    replacement.batch[0] = old.batch[0];
    if (old.vb) SDL_ReleaseGPUBuffer(dev_, old.vb);
    if (old.ib) SDL_ReleaseGPUBuffer(dev_, old.ib);
    if (old.data) vram_ -= std::int64_t(old.data->vertices.size() * sizeof(Vertex) + old.data->indices.size() * 4);
    if (mesh) finish(handle - 1, std::move(replacement), std::move(mesh));
    else old = std::move(replacement);
}

void Renderer::draw_cliff(int chunk) {
    const int handle = cliff_handles_[std::size_t(chunk)];
    if (handle) draw(handle - 1, {});
}

bool Renderer::make_buffers(GpuModel& g, const ModelData& d) {
    const auto vbytes = std::uint32_t(d.vertices.size() * sizeof(Vertex)), ibytes = std::uint32_t(d.indices.size() * 4);
    SDL_GPUBufferCreateInfo bi{SDL_GPU_BUFFERUSAGE_VERTEX, vbytes, 0};
    g.vb = gpu::buffer(dev_, bi);
    bi = {SDL_GPU_BUFFERUSAGE_INDEX, ibytes, 0};
    g.ib = g.vb ? gpu::buffer(dev_, bi) : nullptr;
    if (!upload({{g.vb, d.vertices.data(), vbytes}, {g.ib, d.indices.data(), ibytes}})) {  // [U-670] (nothing half made is kept)
        for (SDL_GPUBuffer** b : {&g.vb, &g.ib})
            if (*b) SDL_ReleaseGPUBuffer(dev_, *b), *b = nullptr;
        return false;
    }
    vram_ += vbytes + ibytes;
    return true;
}

SDL_GPUTexture* Renderer::model_texture(ModelData& d, std::size_t i) {
    SDL_GPUTexture* t = texture(d.images[i].get(), true, true);
    if (t) d.images[i].reset();  // [U-669] (on the GPU now: its pixels are not kept; [U-670] kept when it failed, for retry_textures)
    return t;
}

void Renderer::finish(int id, GpuModel g, std::unique_ptr<ModelData> d) {
    g.centre = (d->lo + d->hi) * 0.5f;
    g.radius = length(d->hi - d->lo) * 0.5f * (d->skinned() ? 1.6f : 1.f);  // (a skinned body reaches out of its rest box)
    g.tris = std::int64_t(d->indices.size() / 3);
    g.data = std::move(d);
    models_[std::size_t(id)] = std::move(g);
}

void Renderer::retry_textures() {
    for (GpuModel& g : models_) {
        bool tried = false;
        for (std::size_t i = 0; g.data && i < g.tex.size(); ++i)
            if (!g.tex[i] && i < g.data->images.size() && g.data->images[i]) g.tex[i] = model_texture(*g.data, i), tried = true;
        if (tried) return;  // (one model at a time)
    }
}

int Renderer::load_model_async(const std::string& path, int max_tex) {
    if (!dev_ || path.empty()) return -1;
    if (readers_.empty())  // three readers: the game keeps the other processors
        for (int i = 0; i < 3; ++i)
            readers_.emplace_back([this](std::stop_token st) {
                for (;;) {
                    Making m;
                    {
                        std::unique_lock lock(read_mu_);
                        if (!read_cv_.wait(lock, st, [&] { return !to_read_.empty(); }) || st.stop_requested()) return;
                        m = std::move(to_read_.front());
                        to_read_.pop_front();
                    }
                    m.data = load_glb(m.path, &m.err, m.max_tex == 0);
                    for (std::size_t k = 0; m.data && m.max_tex > 0 && k < m.data->images.size(); ++k)  // (smaller pictures: less GPU memory)
                        if (SDL_Surface* im = m.data->images[k].get(); im && std::max(im->w, im->h) > m.max_tex) {
                            const float f = float(m.max_tex) / float(std::max(im->w, im->h));
                            if (SDL_Surface* sc = SDL_ScaleSurface(im, std::max(1, int(float(im->w) * f)), std::max(1, int(float(im->h) * f)), SDL_SCALEMODE_LINEAR))
                                m.data->images[k].reset(sc);
                        }
                    const std::scoped_lock lock(read_mu_);
                    read_.push_back(std::move(m));
                }
            });
    models_.emplace_back();
    Making m;
    m.id = int(models_.size()) - 1, m.path = path, m.max_tex = max_tex;
    {
        const std::scoped_lock lock(read_mu_);
        to_read_.push_back(std::move(m));
    }
    read_cv_.notify_one();
    ++on_way_;
    return int(models_.size()) - 1;
}

int Renderer::pump(double ms) {
    if (!dev_) return 0;
    const Uint64 t0 = SDL_GetTicksNS();
    {
        const std::scoped_lock lock(read_mu_);
        while (!read_.empty()) making_.push_back(std::move(read_.front())), read_.pop_front();
    }
    const double now = double(t0) / 1e9;
    while (!waiting_.empty() && now >= waiting_.front().retry_at) making_.push_back(std::move(waiting_.front())), waiting_.pop_front();  // [U-670]
    while (!making_.empty() && double(SDL_GetTicksNS() - t0) / 1e6 < ms) {  // one slice at a time: a model's buffers, or one texture
        Making& m = making_.front();
        const bool counted = m.retry_at == 0;  // (one that waited is not on the way any more: the loading ended without it)
        if (!m.data || m.data->vertices.empty() || m.data->indices.empty()) {
            SDL_Log("3D model %s: %s", m.path.c_str(), m.err.empty() ? "empty" : m.err.c_str());
            on_way_ -= counted ? 1 : 0;
            making_.pop_front();
        } else if (!m.buffers) {
            if ((m.buffers = make_buffers(m.g, *m.data))) continue;
            m.retry_at = now + 2.0, on_way_ -= counted ? 1 : 0;  // [U-670] no GPU memory: again in 2 s, the placeholder meanwhile
            waiting_.push_back(std::move(m));
            making_.pop_front();
        } else if (m.g.tex.size() < m.data->images.size()) {
            m.g.tex.push_back(model_texture(*m.data, m.g.tex.size()));
        } else {
            finish(m.id, std::move(m.g), std::move(m.data));
            on_way_ -= counted ? 1 : 0;
            making_.pop_front();
        }
    }
    return on_way_;
}

bool Renderer::set_ground(const std::function<std::string(std::string_view layer)>& file_of) {
    if (!dev_) return false;
    const std::span<const char* const> names = ground_layers();
    constexpr int kSide = 512;
    SDL_GPUTextureCreateInfo ti{};
    ti.type = SDL_GPU_TEXTURETYPE_2D_ARRAY, ti.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB;
    ti.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
    ti.width = ti.height = kSide, ti.layer_count_or_depth = Uint32(names.size()), ti.num_levels = Uint32(std::bit_width(Uint32(kSide)));
    if (ground_) SDL_ReleaseGPUTexture(dev_, ground_);
    ground_ = gpu::texture(dev_, ti);
    const Uint32 layer_bytes = kSide * kSide * 4;
    SDL_GPUTransferBufferCreateInfo tbi{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, layer_bytes * Uint32(names.size()), 0};
    SDL_GPUTransferBuffer* tb = ground_ ? gpu::transfer(dev_, tbi) : nullptr;
    auto* dst = static_cast<std::uint8_t*>(gpu::map(dev_, tb, false));
    SDL_GPUCommandBuffer* cmd = dst ? gpu::commands(dev_) : nullptr;
    SDL_GPUCopyPass* cp = cmd ? SDL_BeginGPUCopyPass(cmd) : nullptr;
    if (!cp) {  // [U-670] no memory: no ground (the caller tries again later)
        if (dst) SDL_UnmapGPUTransferBuffer(dev_, tb);
        if (cmd) SDL_CancelGPUCommandBuffer(cmd);
        if (tb) SDL_ReleaseGPUTransferBuffer(dev_, tb);
        if (ground_) SDL_ReleaseGPUTexture(dev_, ground_), ground_ = nullptr;
        return false;
    }
    ground_mean_.assign(names.size(), FxColor{0, 0, 0, 0});
    const auto layer = [&](std::size_t i, const std::string& file) {  // each picture at 512², a missing one = mid grey
        std::uint8_t* px = dst + i * layer_bytes;
        std::memset(px, 128, layer_bytes);
        SDL_Surface* s = file.empty() ? nullptr : SDL_LoadPNG(file.c_str());
        if (!s) {
            SDL_Log("render3d: no ground texture %s (%s)", names[i], file.c_str());
            return;
        }
        SDL_Surface* sc = SDL_ScaleSurface(s, kSide, kSide, SDL_SCALEMODE_LINEAR);
        SDL_Surface* rgba = sc ? SDL_ConvertSurface(sc, SDL_PIXELFORMAT_RGBA32) : nullptr;
        if (rgba) {
            for (int y = 0; y < kSide; ++y) std::memcpy(px + y * kSide * 4, static_cast<std::uint8_t*>(rgba->pixels) + y * rgba->pitch, kSide * 4);
            std::uint64_t sum[3] = {};  // [U-669] its mean colour (the minimap)
            for (Uint32 k = 0; k < layer_bytes; k += 4) sum[0] += px[k], sum[1] += px[k + 1], sum[2] += px[k + 2];
            const std::uint64_t n = layer_bytes / 4;
            ground_mean_[i] = {std::uint8_t(sum[0] / n), std::uint8_t(sum[1] / n), std::uint8_t(sum[2] / n), 255};
        }
        SDL_DestroySurface(rgba), SDL_DestroySurface(sc), SDL_DestroySurface(s);
    };
    {  // [U-721] the layers decoded side by side (one after another they held the loading screen's first frame ~100 ms)
        std::vector<std::future<void>> work;
        for (std::size_t i = 0; i < names.size(); ++i) work.push_back(std::async(std::launch::async, layer, i, file_of(names[i])));
    }
    SDL_UnmapGPUTransferBuffer(dev_, tb);
    for (std::size_t i = 0; i < names.size(); ++i) {  // (the uploads)
        const SDL_GPUTextureTransferInfo src{tb, Uint32(i * layer_bytes), 0, 0};
        SDL_GPUTextureRegion reg{};
        reg.texture = ground_, reg.layer = Uint32(i), reg.w = reg.h = kSide, reg.d = 1;
        SDL_UploadToGPUTexture(cp, &src, &reg, false);
    }
    SDL_EndGPUCopyPass(cp);
    SDL_GenerateMipmapsForGPUTexture(cmd, ground_);
    SDL_SubmitGPUCommandBuffer(cmd);
    SDL_ReleaseGPUTransferBuffer(dev_, tb);
    vram_ += std::int64_t(layer_bytes) * std::int64_t(names.size()) * 4 / 3;
    return true;
}

bool Renderer::set_map_picture(const std::string& png, int pct, std::vector<FxColor>* minimap) {
    if (minimap) minimap->clear();
    if (map_pic_) SDL_ReleaseGPUTexture(dev_, map_pic_), map_pic_ = nullptr;
    map_pic_pct_ = float(std::clamp(pct, 0, 100)) / 100.f;
    if (png.empty() || pct <= 0) return true;
    SDL_Surface* s = SDL_LoadPNG(png.c_str());
    SDL_Surface* rgba = s ? SDL_ConvertSurface(s, SDL_PIXELFORMAT_RGBA32) : nullptr;
    if (rgba && std::max(rgba->w, rgba->h) > 4096) {  // (a very big picture: the longest side 4096)
        const float k = 4096.f / float(std::max(rgba->w, rgba->h));
        if (SDL_Surface* sc = SDL_ScaleSurface(rgba, std::max(1, int(float(rgba->w) * k)), std::max(1, int(float(rgba->h) * k)), SDL_SCALEMODE_LINEAR))
            SDL_DestroySurface(rgba), rgba = sc;
    }
    if (rgba) map_pic_ = texture(rgba, true, true);
    // Downsample the already decoded pack image once. Do not retain another
    // full-resolution texture. A failed scale falls back to the cell palette.
    if (map_pic_ && minimap) {
        if (auto* small = SDL_ScaleSurface(rgba, kGridSize, kGridSize, SDL_SCALEMODE_LINEAR)) {
            if (SDL_LockSurface(small)) {
                minimap->resize(std::size_t(kGridSize) * kGridSize);
                for (int y = 0; y < kGridSize; ++y) {
                    const auto* row = static_cast<const std::uint8_t*>(small->pixels) + std::size_t(y)*std::size_t(small->pitch);
                    for (int x = 0; x < kGridSize; ++x) {
                        const auto* c = row + 4*x;
                        (*minimap)[std::size_t(y)*kGridSize + std::size_t(x)] = {c[0], c[1], c[2], c[3]};
                    }
                }
                SDL_UnlockSurface(small);
            }
            SDL_DestroySurface(small);
        }
    }
    SDL_DestroySurface(rgba), SDL_DestroySurface(s);
    return map_pic_ != nullptr;
}

void Renderer::set_ground_overlay(SDL_Texture* t, float su, float sv, float ou, float ov) {
    overlay_ = t ? static_cast<SDL_GPUTexture*>(SDL_GetPointerProperty(SDL_GetTextureProperties(t), SDL_PROP_TEXTURE_GPU_TEXTURE_POINTER, nullptr)) : nullptr;
    overlay_map_[0] = su, overlay_map_[1] = sv, overlay_map_[2] = ou, overlay_map_[3] = ov;
    if (!overlay_) overlay_map_[0] = overlay_map_[1] = 0, overlay_map_[2] = overlay_map_[3] = -1;  // (no layer: every uv outside)
}

// [U-778] Submit the whole first vertex buffer while loading. In case of
// allocation or submission failure leave every chunk dirty for end() to retry.
void Renderer::adopt_terrain(Terrain&& built, std::span<const TerrainVertex> vertices) {
    if (stage_) return;
    terrain_ = std::move(built);
    ++uploads_.terrain_updates;
    if (vertices.size() == kChunks * kChunks * kChunkVerts &&
        upload({{terrain_vb_, vertices.data(), std::uint32_t(vertices.size_bytes())}}))
        terrain_.dirty.fill(false);
}

void Renderer::set_terrain(const Grid& g) {
    if (stage_) return;
    if (terrain_.update(g)) ++uploads_.terrain_updates;
}

void Renderer::set_light_map(std::span<const std::uint32_t> px) {
    ++uploads_.light_updates;
    if (px.size() == light_px_.size()) std::ranges::copy(px, light_px_.begin());
    else std::ranges::fill(light_px_, 0u);
    light_dirty_.full();
}

void Renderer::update_light_map(std::span<const std::uint32_t> px, std::span<const std::uint32_t> changed) {
    // [U-778] When the whole map changes at dusk, one contiguous copy wins.
    if (px.size() != light_px_.size()) return set_light_map(px);
    ++uploads_.light_updates;
    if (changed.size() > light_px_.size() / 8) {
        if (!std::ranges::equal(px, light_px_)) {
            std::ranges::copy(px, light_px_.begin());
            light_dirty_.full();
        }
    } else light_dirty_.update(light_px_, px, changed);
}

SDL_GPUGraphicsPipeline* Renderer::pipeline(Pipe p, bool cull, bool shadow) {
    const int key = int(p) | (cull ? 16 : 0) | (shadow ? 32 : samples_ << 8);
    if (auto it = pipes_.find(key); it != pipes_.end() && (it->second || time_ < pipe_retry_[key])) return it->second;  // ([U-670] a failed one: again after 1 s)
    SDL_GPUGraphicsPipelineCreateInfo pi{};
    SDL_GPUVertexBufferDescription bufs[2]{};
    SDL_GPUVertexAttribute at[13]{};
    Uint32 nat = 0;
    const auto attr = [&](Uint32 loc, Uint32 buf, SDL_GPUVertexElementFormat f, Uint32 off) { at[nat++] = {loc, buf, f, off}; };
    switch (p) {
        case Pipe::Sky: pi.vertex_shader = sh_[0], pi.fragment_shader = sh_[1]; break;
        case Pipe::Terrain:
            pi.vertex_shader = sh_[2], pi.fragment_shader = sh_[3];
            bufs[0] = {0, sizeof(TerrainVertex), SDL_GPU_VERTEXINPUTRATE_VERTEX, 0};
            pi.vertex_input_state.num_vertex_buffers = 1;
            attr(0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, 0), attr(1, 0, SDL_GPU_VERTEXELEMENTFORMAT_BYTE4_NORM, 12);
            break;
        case Pipe::Mesh: case Pipe::Skin:
            pi.vertex_shader = sh_[p == Pipe::Mesh ? 4 : 5], pi.fragment_shader = sh_[shadow ? 7 : 6];
            bufs[0] = {0, sizeof(Vertex), SDL_GPU_VERTEXINPUTRATE_VERTEX, 0};
            bufs[1] = {1, sizeof(GpuInstance), SDL_GPU_VERTEXINPUTRATE_INSTANCE, 0};
            pi.vertex_input_state.num_vertex_buffers = 2;
            attr(0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, offsetof(Vertex, pos)), attr(1, 0, SDL_GPU_VERTEXELEMENTFORMAT_BYTE4_NORM, offsetof(Vertex, nrm));
            attr(2, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, offsetof(Vertex, uv)), attr(3, 0, SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM, offsetof(Vertex, col));
            attr(4, 0, SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM, offsetof(Vertex, extra));
            for (Uint32 r = 0; r < 3; ++r) attr(5 + r, 1, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, r * 16);
            attr(8, 1, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, offsetof(GpuInstance, tint)), attr(9, 1, SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM, offsetof(GpuInstance, team));
            if (p == Pipe::Skin) {
                attr(10, 1, SDL_GPU_VERTEXELEMENTFORMAT_UINT2, offsetof(GpuInstance, joint_base));
                attr(11, 0, SDL_GPU_VERTEXELEMENTFORMAT_USHORT4, offsetof(Vertex, joints)), attr(12, 0, SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM, offsetof(Vertex, weights));
            }
            break;
    }
    pi.vertex_input_state.vertex_buffer_descriptions = bufs;
    pi.vertex_input_state.vertex_attributes = at;
    pi.vertex_input_state.num_vertex_attributes = nat;
    pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    pi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    pi.rasterizer_state.cull_mode = cull ? SDL_GPU_CULLMODE_BACK : SDL_GPU_CULLMODE_NONE;
    pi.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
    pi.rasterizer_state.enable_depth_clip = true;
    pi.multisample_state.sample_count = shadow ? SDL_GPU_SAMPLECOUNT_1 : SDL_GPUSampleCount(std::countr_zero(unsigned(samples_)));
    pi.depth_stencil_state.enable_depth_test = p != Pipe::Sky;
    pi.depth_stencil_state.enable_depth_write = p != Pipe::Sky;
    pi.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_GREATER_OR_EQUAL;  // reversed depth: nearer = bigger
    SDL_GPUColorTargetDescription ct[2]{};
    ct[0].format = shadow ? SDL_GPU_TEXTUREFORMAT_R32_FLOAT : color_fmt_;
    ct[1].format = SDL_GPU_TEXTUREFORMAT_R32_FLOAT;  // [U-667] the depth value again, for the effects
    if (!shadow && (p == Pipe::Mesh || p == Pipe::Skin)) {  // [U-644][U-667] a see-through model: its alpha = covered samples; the picture keeps alpha 1
        pi.multisample_state.enable_alpha_to_coverage = samples_ > 1;
        ct[0].blend_state.enable_color_write_mask = !stage_;  // ([U-647] a stage keeps the models' alpha over its clear background)
        ct[0].blend_state.color_write_mask = SDL_GPU_COLORCOMPONENT_R | SDL_GPU_COLORCOMPONENT_G | SDL_GPU_COLORCOMPONENT_B;
    }
    pi.target_info.color_target_descriptions = ct;
    pi.target_info.num_color_targets = shadow ? 1 : 2;
    pi.target_info.depth_stencil_format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
    pi.target_info.has_depth_stencil_target = true;
    SDL_GPUGraphicsPipeline* gp = gpu::pipeline(dev_, pi);
    if (!gp) pipe_retry_[key] = time_ + 1.0;
    pipes_[key] = gp;
    return gp;
}

bool Renderer::targets(int w, int h) {
    const auto made = [&] { return out_ && depth_ && zbuf_ && (samples_ == 1 || (msaa_ && zres_)); };
    if (w == w_ && h == h_ && target_samples_ == samples_ && made()) return true;
    if (out_) SDL_DestroyTexture(out_), out_ = nullptr;
    for (SDL_GPUTexture** t : {&msaa_, &depth_, &zbuf_, &zres_})
        if (*t) SDL_ReleaseGPUTexture(dev_, *t), *t = nullptr;
    w_ = w, h_ = h, target_samples_ = samples_;
    out_ = test_fail("the picture") ? nullptr : SDL_CreateTexture(ren_, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, w, h);
    if (!checked(out_, "the picture")) return false;
    SDL_SetTextureBlendMode(out_, SDL_BLENDMODE_NONE);
    SDL_GPUTextureCreateInfo ti{};
    ti.type = SDL_GPU_TEXTURETYPE_2D, ti.width = Uint32(w), ti.height = Uint32(h), ti.layer_count_or_depth = 1, ti.num_levels = 1;
    ti.sample_count = SDL_GPUSampleCount(std::countr_zero(unsigned(samples_)));
    if (samples_ > 1) {
        ti.format = color_fmt_, ti.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
        msaa_ = gpu::texture(dev_, ti);
    }
    ti.format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT, ti.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET;
    depth_ = gpu::texture(dev_, ti);
    // [U-667] the depth values as colour: multisampled like the picture, resolved into one the effects read
    ti.format = SDL_GPU_TEXTUREFORMAT_R32_FLOAT, ti.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | (samples_ > 1 ? 0 : SDL_GPU_TEXTUREUSAGE_SAMPLER);
    zbuf_ = gpu::texture(dev_, ti);
    if (samples_ > 1) {
        ti.sample_count = SDL_GPU_SAMPLECOUNT_1, ti.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
        zres_ = gpu::texture(dev_, ti);
    }
    if (!made() && samples_ > 1) {  // [U-670] no memory for the multisampled targets: half the samples (the next frame tries those)
        samples_ /= 2;
        return false;
    }
    return made();
}

void Renderer::begin(const Camera& cam, const Light& light, double time) {
    cam_ = cam, light_ = light, time_ = time;
    if (time - retry_tex_at_ > 0.5) retry_tex_at_ = time, retry_textures();  // [U-670]
    frustum_ = frustum_of(cam.view_proj);
    for (Batch& b : batches_) b.inst.clear();
    joints_.clear();
    stats_ = {};
    fx_.begin(cam, time, &terrain_);  // [U-667]
}

void Renderer::add(int model, const Instance& in, std::uint32_t joint_base, bool skinned) {
    const GpuModel& g = models_[std::size_t(model)];
    GpuInstance gi{};
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 4; ++c) gi.m[r][c] = in.world.at(r, c);
    gi.tint[0] = in.tint.x, gi.tint[1] = in.tint.y, gi.tint[2] = in.tint.z, gi.tint[3] = in.tint.w;
    std::memcpy(gi.team, in.team, 4);
    gi.joint_base = joint_base;
    // [U-778] The batch list persists and only grows. Keep the first-seen
    // order, but do not search every earlier batch for every visible instance.
    const bool form = skinned && in.form && g.data->form_image >= 0;
    int& index = models_[std::size_t(model)].batch[form ? 2 : int(skinned)];
    if (index < 0) {
        index = int(batches_.size());
        batches_.push_back({model, skinned, form, {}});
    }
    batches_[std::size_t(index)].inst.push_back(gi);
    ++stats_.instances;
    stats_.triangles += g.tris;
}

void Renderer::draw(int model, const Instance& in) {
    if (models_hidden_ || !model_ok(model)) return;
    const GpuModel& g = models_[std::size_t(model)];
    const float scale = length(transform_dir(in.world, {1, 0, 0}));
    if (!frustum_.sphere(transform_point(in.world, g.centre), g.radius * scale)) return void(++stats_.culled);
    add(model, in, 0, false);
}

void Renderer::draw_skinned(int model, const Instance& in, std::span<const JointRows> joints) {
    if (models_hidden_ || !model_ok(model) || joints.size() < models_[std::size_t(model)].data->joints.size()) return;
    const GpuModel& g = models_[std::size_t(model)];
    const float scale = length(transform_dir(in.world, {1, 0, 0}));
    if (!frustum_.sphere(transform_point(in.world, g.centre), g.radius * scale)) return void(++stats_.culled);
    static_assert(sizeof(JointRows) == 12 * sizeof(float));
    const auto base = std::uint32_t(joints_.size());
    joints_.insert(joints_.end(), joints.begin(), joints.end());
    add(model, in, base, true);
}

// [U-773] A pack may override one artistic control without replacing the other textures.
void Renderer::set_landscape(const std::string& path) {
    std::ranges::fill(landscape_, 1.f);
    map_relief_ = cliff_wear_ = 0.f;
    if (path.empty()) return;
    std::ifstream in(path);
    for (std::string line; std::getline(in, line);) {
        const auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        line[eq] = ' ';
        std::istringstream row(line);
        std::string name;
        int value = 0;
        if (!(row >> name >> value)) continue;
        if (name == "map_relief") map_relief_ = float(std::clamp(value,0,100)) * .01f;
        if (name == "cliff_wear") cliff_wear_ = float(std::clamp(value,0,100)) * .01f;
        for (std::size_t k = 0; k < std::size(landscape_keys); ++k)
            if (name == landscape_keys[k]) landscape_[k] = float(std::clamp(value, 0, 100)) / 100.f;
    }
}

void Renderer::set_landscape_values(const Landscape& values) {
    for (std::size_t i = 0; i < values.size(); ++i) landscape_[i] = std::clamp(values[i], 0, 100) * .01f;
}

Renderer::Landscape Renderer::landscape_values() const {
    Landscape result{};
    for (std::size_t i = 0; i < result.size(); ++i) result[i] = int(std::lround(landscape_[i] * 100.f));
    return result;
}

bool Renderer::shadow_targets(int side) {
    if (shadow_side_ == side && shadow_ && shadow_depth_) return true;
    if (time_ < shadow_retry_at_) return false;
    for (auto** t : {&shadow_, &shadow_depth_})
        if (*t) SDL_ReleaseGPUTexture(dev_, *t), *t = nullptr;
    SDL_GPUTextureCreateInfo ti{};
    ti.type = SDL_GPU_TEXTURETYPE_2D, ti.width = ti.height = Uint32(side), ti.layer_count_or_depth = ti.num_levels = 1;
    ti.sample_count = SDL_GPU_SAMPLECOUNT_1;
    ti.format = SDL_GPU_TEXTUREFORMAT_R32_FLOAT, ti.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    shadow_ = gpu::texture(dev_, ti);
    ti.format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT, ti.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET;
    shadow_depth_ = shadow_ ? gpu::texture(dev_, ti) : nullptr;
    if (!shadow_depth_) {
        if (shadow_) SDL_ReleaseGPUTexture(dev_, shadow_), shadow_ = nullptr;
        shadow_retry_at_ = time_ + 3;
        return false;
    }
    shadow_side_ = side;
    return true;
}

void Renderer::draw_batches(SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* rp, bool shadow) {
    SDL_GPUGraphicsPipeline* bound = nullptr;
    for (const bool skinned : {false, true}) {
        if (skinned) SDL_BindGPUVertexStorageBuffers(rp, 0, &joint_buf_, 1);
        std::uint32_t at = 0;
        for (const Batch& b : batches_) {
            const auto n = std::uint32_t(b.inst.size());
            if (b.skinned != skinned || n == 0) {
                at += n;
                continue;
            }
            const GpuModel& g = models_[std::size_t(b.model)];
            const SDL_GPUBufferBinding vbs[2] = {{g.vb, 0}, {inst_buf_, at * std::uint32_t(sizeof(GpuInstance))}};
            const SDL_GPUBufferBinding ib{g.ib, 0};
            for (const Part& part : g.data->parts) {
                SDL_GPUGraphicsPipeline* p = pipeline(skinned ? Pipe::Skin : Pipe::Mesh, !shadow && !part.double_sided, shadow);
                if (!p) continue;
                if (p != bound) SDL_BindGPUGraphicsPipeline(rp, p), bound = p;
                SDL_BindGPUVertexBuffers(rp, 0, vbs, 2);
                SDL_BindGPUIndexBuffer(rp, &ib, SDL_GPU_INDEXELEMENTSIZE_32BIT);
                int atlas = part.texture;
                if (b.form && atlas == 0) {
                    const auto alternate = std::size_t(g.data->form_image);
                    if (alternate < g.tex.size() && g.tex[alternate]) atlas = g.data->form_image;
                }
                SDL_GPUTexture* t = atlas >= 0 && g.tex[std::size_t(atlas)] ? g.tex[std::size_t(atlas)] : white_;
                const SDL_GPUTextureSamplerBinding tsb[3] = {{t, s_repeat_}, {lightmap_, s_clamp_}, {shadow_ ? shadow_ : white_, s_nearest_}};
                SDL_BindGPUFragmentSamplers(rp, 0, tsb, shadow ? 1 : 3);
                // [U-777] Stage models and animated figures use character lighting.
                const float pu[4] = {part.alpha_cut, samples_ > 1 ? 0.f : 1.f, (stage_ || skinned) ? 1.f : 0.f, stage_ ? 1.f : 0.f};
                SDL_PushGPUFragmentUniformData(cmd, shadow ? 0 : 1, pu, sizeof(pu));
                SDL_DrawGPUIndexedPrimitives(rp, part.count, n, part.first, 0, 0);
                ++stats_.draws;
            }
            at += n;
        }
    }
}

SDL_Texture* Renderer::end() {
    if (!dev_) return nullptr;
    if (!targets(std::max(1, int(cam_.w)), std::max(1, int(cam_.h)))) return nullptr;  // ([U-670] no picture this frame)
    auto* out_gpu = static_cast<SDL_GPUTexture*>(SDL_GetPointerProperty(SDL_GetTextureProperties(out_), SDL_PROP_TEXTURE_GPU_TEXTURE_POINTER, nullptr));
    if (!out_gpu) return nullptr;
    SDL_FlushRenderer(ren_);  // what the 2D renderer recorded so far runs first
    if (fx_ok_) fx_.prepare(light_);  // [U-667] the effects sorted and in their transfer buffer
    const bool fx_solid = fx_ok_ && fx_.has_solid(), fx_blend = fx_ok_ && fx_.has_blended();

    // [U-778] Instances, poses and dirty chunks go first. Both RGBA grids
    // use 512-byte-aligned offsets and 256-byte-aligned row pitches.
    std::array<int, kChunks * kChunks> chunk_ids;
    int count = 0;
    for (int c = 0; c < kChunks * kChunks; ++c)
        if (terrain_.dirty[std::size_t(c)]) chunk_ids[count++] = c;
    const std::span<const int> chunks(chunk_ids.data(), std::size_t(count));
    const std::uint32_t inst_bytes = std::uint32_t(stats_.instances * sizeof(GpuInstance));
    const std::uint32_t joint_bytes = std::uint32_t(joints_.size() * sizeof(JointRows));
    constexpr std::uint32_t chunk_bytes = kChunkVerts * sizeof(TerrainVertex);
    const std::uint32_t buffers = inst_bytes + joint_bytes + std::uint32_t(count) * chunk_bytes;
    const auto cell_bytes = terrain_.cells_dirty.bytes(), light_bytes = light_dirty_.bytes();
    const auto image_at = (buffers + 511u) & ~511u;
    const auto frame_bytes = (cell_bytes || light_bytes) ? image_at + cell_bytes + light_bytes : buffers;
    const auto grow = [&](SDL_GPUBuffer*& b, std::uint32_t& cap, std::uint32_t need, SDL_GPUBufferUsageFlags use) {
        if (need <= cap && b) return;
        if (b) SDL_ReleaseGPUBuffer(dev_, b);
        cap = std::max(need, cap * 2);
        const SDL_GPUBufferCreateInfo bi{use, cap, 0};
        if (!(b = gpu::buffer(dev_, bi))) cap = 0;  // [U-670] (made again next frame)
    };
    grow(inst_buf_, inst_cap_, std::max(inst_bytes, 80u * 64), SDL_GPU_BUFFERUSAGE_VERTEX);
    grow(joint_buf_, joint_cap_, std::max(joint_bytes, 48u * 64), SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ);
    if (frame_bytes > frame_tb_cap_ || !frame_tb_) {
        if (frame_tb_) SDL_ReleaseGPUTransferBuffer(dev_, frame_tb_);
        frame_tb_cap_ = std::max({frame_bytes, frame_tb_cap_ * 2, 4096u});
        const SDL_GPUTransferBufferCreateInfo tbi{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, frame_tb_cap_, 0};
        if (!(frame_tb_ = gpu::transfer(dev_, tbi))) frame_tb_cap_ = 0;
    }
    // [U-670] anything of this frame that could not be made: no picture this frame (the 2D layers still draw), all tried again next frame
    if (!frame_tb_ || !inst_buf_ || !joint_buf_) return nullptr;
    auto* dst = frame_bytes > 0 ? static_cast<std::uint8_t*>(gpu::map(dev_, frame_tb_, true)) : nullptr;  // (cycled: the GPU may still read last frame's)
    if (frame_bytes > 0 && !dst) return nullptr;
    SDL_GPUCommandBuffer* cmd = gpu::commands(dev_);
    if (!cmd) {
        if (dst) SDL_UnmapGPUTransferBuffer(dev_, frame_tb_);
        return nullptr;
    }
    if (frame_bytes > 0 || fx_solid || fx_blend) {
        std::uint32_t at = 0;
        if (frame_bytes > 0) {
            for (const Batch& b : batches_)
                if (!b.inst.empty()) {
                    const auto n = std::uint32_t(b.inst.size() * sizeof(GpuInstance));
                    std::memcpy(dst + at, b.inst.data(), n);
                    at += n;
                }
            if (joint_bytes) std::memcpy(dst + at, joints_.data(), joint_bytes);
            at += joint_bytes;
            for (const int c : chunks) {
                terrain_.chunk_vertices(c, chunk_vertices_);
                std::memcpy(dst + at, chunk_vertices_.data(), chunk_bytes);
                at += chunk_bytes;
            }
            if (cell_bytes) terrain_.cells_dirty.pack(dst + image_at, terrain_.cell_pixels().data());
            if (light_bytes) light_dirty_.pack(dst + image_at + cell_bytes, light_px_.data());
            SDL_UnmapGPUTransferBuffer(dev_, frame_tb_);
        }
        SDL_GPUCopyPass* cp = SDL_BeginGPUCopyPass(cmd);
        if (!cp) return SDL_CancelGPUCommandBuffer(cmd), nullptr;
        at = 0;
        const auto buf = [&](SDL_GPUBuffer* b, std::uint32_t off, std::uint32_t n, bool cycle) {
            if (!n) return;
            const SDL_GPUTransferBufferLocation src{frame_tb_, at};
            const SDL_GPUBufferRegion reg{b, off, n};
            SDL_UploadToGPUBuffer(cp, &src, &reg, cycle);
            at += n;
        };
        buf(inst_buf_, 0, inst_bytes, true);
        buf(joint_buf_, 0, joint_bytes, true);
        for (const int c : chunks) buf(terrain_vb_, std::uint32_t(c) * chunk_bytes, chunk_bytes, false);
        at = image_at;
        const auto tex = [&](SDL_GPUTexture* t, const GridUpload& changes) {
            changes.regions([&](int x, int y, int w, int h) {
                const SDL_GPUTextureTransferInfo src{frame_tb_, at, Uint32(w), Uint32(h)};
                SDL_GPUTextureRegion reg{};
                reg.texture = t, reg.x = Uint32(x), reg.y = Uint32(y), reg.w = Uint32(w), reg.h = Uint32(h), reg.d = 1;
                // Keep untouched texels on the same backing texture.
                SDL_UploadToGPUTexture(cp, &src, &reg, false);
                at += Uint32(w * h * 4);
                ++uploads_.copies;
            });
        };
        if (cell_bytes) tex(cells_, terrain_.cells_dirty);
        if (light_bytes) tex(lightmap_, light_dirty_);
        if (fx_solid || fx_blend) fx_.upload(cp);
        SDL_EndGPUCopyPass(cp);
    }

    // ---- the pass: sky, ground, still models, skinned models, solid effect meshes; [U-667] then (when there are any) the blended
    // effects in a second pass over the same picture and depth: the first keeps them (multisampled), the second resolves
    SDL_GPUColorTargetInfo ct[2]{};
    ct[0].clear_color = {0, 0, 0, stage_ ? 0.f : 1.f};  // ([U-647] a stage: a clear background)
    ct[0].load_op = SDL_GPU_LOADOP_CLEAR;
    if (samples_ > 1 && !fx_blend) ct[0].texture = msaa_, ct[0].store_op = SDL_GPU_STOREOP_RESOLVE, ct[0].resolve_texture = out_gpu, ct[0].cycle = true;
    else if (samples_ > 1) ct[0].texture = msaa_, ct[0].store_op = SDL_GPU_STOREOP_STORE, ct[0].cycle = true;
    else ct[0].texture = out_gpu, ct[0].store_op = SDL_GPU_STOREOP_STORE;
    ct[1].texture = zbuf_, ct[1].clear_color = {0, 0, 0, 0}, ct[1].load_op = SDL_GPU_LOADOP_CLEAR, ct[1].cycle = true;
    ct[1].store_op = !fx_blend ? SDL_GPU_STOREOP_DONT_CARE : samples_ > 1 ? SDL_GPU_STOREOP_RESOLVE : SDL_GPU_STOREOP_STORE;
    if (samples_ > 1) ct[1].resolve_texture = zres_, ct[1].cycle_resolve_texture = true;
    SDL_GPUDepthStencilTargetInfo dt{};
    dt.texture = depth_, dt.clear_depth = 0, dt.load_op = SDL_GPU_LOADOP_CLEAR, dt.store_op = fx_blend ? SDL_GPU_STOREOP_STORE : SDL_GPU_STOREOP_DONT_CARE;
    dt.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE, dt.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE, dt.cycle = true;
    FrameU fu{};
    std::memcpy(fu.view_proj, cam_.view_proj.m, 64);
    const Light& l = light_;
    const auto put = [](float* d, Vec3 v, float w) { d[0] = v.x, d[1] = v.y, d[2] = v.z, d[3] = w; };
    put(fu.eye, cam_.eye, float(std::fmod(time_, 3600.0)));
    put(fu.sun_dir, normalize(l.sun_dir), l.sun_up), put(fu.sun_col, l.sun_col, l.bloom ? 1.f : 0.f), put(fu.sky_col, l.sky_col, 0), put(fu.ground_col, l.ground_col, 0);
    put(fu.haze_col, l.horizon, cam_.ortho ? 0.f : l.haze);
    fu.map[0] = 1.f / float(kMapUnits), fu.map[1] = float(kCellUnits), fu.map[2] = float(kGridSize), fu.map[3] = 32.f * float(kCellUnits);  // ([U-667] one repeat = 32 cells, as the 2D ground painted them [U-257])
    std::memcpy(fu.overlay, overlay_map_, sizeof(fu.overlay));
    fu.mappic[0] = map_pic_ ? map_pic_pct_ : 0.f;  // [U-326]
    std::memcpy(fu.landscape, landscape_, sizeof(fu.landscape));
    fu.mappic[2] = float(quality_);
    fu.mappic[3] = stage_ ? 0.f : map_relief_;  // opt-in relief, no extra uniform or texture
    // [U-773] Only submitted models cast. Reuse the exact instance stream, poses and
    // cutouts. Project onto world XZ along the light and keep the highest surface.
    if (!stage_ && scene_shadows_ && !models_hidden_ && quality_ >= 2 && landscape_[3] > 0 && sh_[7] && stats_.instances &&
        shadow_targets(quality_ == 3 ? 2048 : 1536)) {
        const Ray ray = cam_.ray(cam_.w * 0.5f, cam_.h * 0.5f);
        const Vec3 focus = ray.o + ray.d * std::clamp(ray.o.y / std::max(-ray.d.y, 0.15f), 0.f, cam_.ortho ? 16000.f : 2800.f);
        const float span = cam_.ortho ? std::clamp(2.6f / std::abs(cam_.proj.at(0, 0)), 1152.f, 5400.f) : 3200.f;
        const float pitch = span / float(shadow_side_);
        fu.shadow[0] = std::round(focus.x / pitch) * pitch;
        fu.shadow[1] = std::round(focus.z / pitch) * pitch;
        fu.shadow[2] = 1.f / span;
        fu.shadow[3] = pitch;
        SDL_GPUColorTargetInfo sc{};
        sc.texture = shadow_, sc.load_op = SDL_GPU_LOADOP_CLEAR, sc.store_op = SDL_GPU_STOREOP_STORE, sc.cycle = true;
        SDL_GPUDepthStencilTargetInfo sd = dt;
        sd.texture = shadow_depth_, sd.store_op = SDL_GPU_STOREOP_DONT_CARE;
        if (SDL_GPURenderPass* shadow = SDL_BeginGPURenderPass(cmd, &sc, 1, &sd)) {
            fu.mappic[1] = -1.f;
            SDL_PushGPUVertexUniformData(cmd, 0, &fu, sizeof(fu));
            draw_batches(cmd, shadow, true);
            SDL_EndGPURenderPass(shadow);
            fu.mappic[1] = 1.f / float(shadow_side_);
        }
    }
    SDL_GPURenderPass* rp = SDL_BeginGPURenderPass(cmd, ct, 2, &dt);
    if (!rp) return SDL_SubmitGPUCommandBuffer(cmd), nullptr;  // [U-670] (the uploads above still go)
    if (SDL_GPUGraphicsPipeline* p = stage_ ? nullptr : pipeline(Pipe::Sky, false)) {
        SkyU su{};
        std::memcpy(su.inv_view_proj, cam_.inv_view_proj.m, 64);
        put(su.zenith, l.zenith, 1), put(su.horizon, l.horizon, l.bloom ? 1.f : 0.f);
        su.arc[0] = l.sun_arc, su.arc[1] = l.moon_arc, su.arc[2] = l.planets ? 1.f : 0.f, su.arc[3] = l.eclipse ? 1.f : 0.f;
        su.night[0] = l.stars, su.night[1] = l.moon_light, su.night[2] = float(std::fmod(time_, 600.0)), su.night[3] = l.comet;
        SDL_BindGPUGraphicsPipeline(rp, p);
        SDL_PushGPUFragmentUniformData(cmd, 0, &su, sizeof(su));
        SDL_DrawGPUPrimitives(rp, 3, 1, 0, 0);
        ++stats_.draws;
    }
    SDL_PushGPUVertexUniformData(cmd, 0, &fu, sizeof(fu));
    SDL_PushGPUFragmentUniformData(cmd, 0, &fu, sizeof(fu));
    if (SDL_GPUGraphicsPipeline* p = ground_ && !stage_ ? pipeline(Pipe::Terrain, true) : nullptr) {
        SDL_BindGPUGraphicsPipeline(rp, p);
        const SDL_GPUBufferBinding vb{terrain_vb_, 0}, ib{terrain_ib_, 0};
        SDL_BindGPUVertexBuffers(rp, 0, &vb, 1);
        SDL_BindGPUIndexBuffer(rp, &ib, SDL_GPU_INDEXELEMENTSIZE_16BIT);
        const SDL_GPUTextureSamplerBinding tsb[6] = {{ground_, s_repeat_}, {cells_, s_nearest_}, {lightmap_, s_clamp_}, {overlay_ ? overlay_ : white_, s_clamp_}, {map_pic_ ? map_pic_ : white_, s_clamp_}, {shadow_ ? shadow_ : white_, s_nearest_}};
        SDL_BindGPUFragmentSamplers(rp, 0, tsb, 6);
        for (int c = 0; c < kChunks * kChunks; ++c)
            if (frustum_.box(terrain_.chunk_lo(c), terrain_.chunk_hi(c))) {
                SDL_DrawGPUIndexedPrimitives(rp, kChunkCells * kChunkCells * 6, 1, 0, c * kChunkVerts, 0);
                ++stats_.chunks, ++stats_.draws, stats_.triangles += kChunkCells * kChunkCells * 2;
            }
    }
    draw_batches(cmd, rp, false);
    const Effects::Targets ft{samples_ > 1 ? zres_ : zbuf_, lightmap_, white_, s_clamp_, s_nearest_, samples_};
    if (fx_solid) fx_.draw_solid(cmd, rp, ft);  // [U-667] rocks, ice: they hide and are hidden like any model
    SDL_EndGPURenderPass(rp);
    if (fx_blend) {  // [U-667] the blended effects: the picture and the depth kept, the depth tested and not written
        SDL_GPUColorTargetInfo c2{};
        c2.texture = samples_ > 1 ? msaa_ : out_gpu, c2.load_op = SDL_GPU_LOADOP_LOAD;
        if (samples_ > 1) c2.store_op = SDL_GPU_STOREOP_RESOLVE, c2.resolve_texture = out_gpu;
        else c2.store_op = SDL_GPU_STOREOP_STORE;
        SDL_GPUDepthStencilTargetInfo d2{};
        d2.texture = depth_, d2.load_op = SDL_GPU_LOADOP_LOAD, d2.store_op = SDL_GPU_STOREOP_DONT_CARE;
        d2.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE, d2.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
        if (SDL_GPURenderPass* rp2 = SDL_BeginGPURenderPass(cmd, &c2, 1, &d2)) {
            fx_.draw_blended(cmd, rp2, ft);
            SDL_EndGPURenderPass(rp2);
        }
    }
    if (!SDL_SubmitGPUCommandBuffer(cmd)) return nullptr;
    // [U-778] A failed frame retains all pending regions for a retry.
    for (int c : chunks) terrain_.dirty[std::size_t(c)] = false;
    terrain_.cells_dirty.clear();
    light_dirty_.clear();
    ++uploads_.frames;
    uploads_.light_bytes += light_bytes;
    uploads_.terrain_bytes += cell_bytes;
    uploads_.geometry_bytes += inst_bytes + joint_bytes;
    return out_;
}

}  // namespace em::r3d
