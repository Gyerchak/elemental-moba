// [U-637] See mesh3d.hpp. The glTF-binary reader: only what the game's models use (triangles, float positions / texture coordinates,
// 8/16/32-bit indices, node turns / moves / sizes, a base colour or one embedded PNG picture per material).
#include "client/mesh3d.hpp"

#include <array>
#include <charconv>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>

#include "client/sprites.hpp"

namespace em {

namespace {
// ---- a small JSON reader (the glTF part of a .glb)
struct Json {
    enum Kind : std::uint8_t { Null, Bool, Num, Str, Arr, Obj } kind = Null;
    double num = 0;
    std::string str;
    std::vector<std::string> keys;  // an object's keys, in the order of `items`
    std::vector<Json> items;
    [[nodiscard]] const Json& operator[](std::string_view k) const {
        for (std::size_t i = 0; i < keys.size(); ++i)
            if (keys[i] == k) return items[i];
        return none();
    }
    [[nodiscard]] const Json& operator[](std::size_t i) const { return kind == Arr && i < items.size() ? items[i] : none(); }
    [[nodiscard]] std::size_t size() const { return kind == Arr ? items.size() : 0; }
    [[nodiscard]] double n(double fallback) const { return kind == Num ? num : fallback; }
    [[nodiscard]] int i(int fallback) const { return kind == Num ? int(num) : fallback; }
    static const Json& none() {
        static const Json j;
        return j;
    }
};

struct JsonReader {
    std::string_view s;
    std::size_t p = 0;
    void space() {
        while (p < s.size() && (s[p] == ' ' || s[p] == '\n' || s[p] == '\r' || s[p] == '\t')) ++p;
    }
    bool eat(char c) {
        space();
        if (p < s.size() && s[p] == c) return ++p, true;
        return false;
    }
    Json value(int depth) {
        space();
        Json j;
        if (p >= s.size() || depth > 64) return j;
        const char c = s[p];
        if (c == '{' || c == '[') {
            ++p;
            j.kind = c == '{' ? Json::Obj : Json::Arr;
            if (eat(c == '{' ? '}' : ']')) return j;
            while (p < s.size()) {
                if (j.kind == Json::Obj) {
                    j.keys.push_back(value(depth + 1).str);
                    eat(':');
                }
                j.items.push_back(value(depth + 1));
                if (eat(',')) continue;
                eat(c == '{' ? '}' : ']');
                break;
            }
            return j;
        }
        if (c == '"') {
            j.kind = Json::Str;
            for (++p; p < s.size() && s[p] != '"'; ++p) {
                if (s[p] == '\\' && p + 1 < s.size()) {
                    ++p;
                    if (s[p] == 'u') p += 4, j.str += '?';  // (names only: no need for the real letter)
                    else j.str += s[p] == 'n' ? '\n' : s[p] == 't' ? '\t' : s[p];
                    continue;
                }
                j.str += s[p];
            }
            ++p;
            return j;
        }
        if (c == 't' || c == 'f' || c == 'n') {
            j.kind = c == 'n' ? Json::Null : Json::Bool, j.num = c == 't' ? 1 : 0;
            while (p < s.size() && s[p] >= 'a' && s[p] <= 'z') ++p;
            return j;
        }
        j.kind = Json::Num;
        const auto [end, ec] = std::from_chars(s.data() + p, s.data() + s.size(), j.num);
        p = ec == std::errc{} ? std::size_t(end - s.data()) : p + 1;
        return j;
    }
};

using M4 = std::array<float, 16>;  // column-major, like glTF
M4 mul(const M4& a, const M4& b) {
    M4 r{};
    for (int c = 0; c < 4; ++c)
        for (int row = 0; row < 4; ++row)
            for (int k = 0; k < 4; ++k) r[std::size_t(c * 4 + row)] += a[std::size_t(k * 4 + row)] * b[std::size_t(c * 4 + k)];
    return r;
}
M4 node_matrix(const Json& n) {
    M4 m{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    if (const Json& mm = n["matrix"]; mm.size() == 16) {
        for (std::size_t k = 0; k < 16; ++k) m[k] = float(mm[k].n(m[k]));
        return m;
    }
    const Json &t = n["translation"], &q = n["rotation"], &s = n["scale"];
    const float x = float(q[0].n(0)), y = float(q[1].n(0)), z = float(q[2].n(0)), w = float(q[3].n(1));
    const float sx = float(s[0].n(1)), sy = float(s[1].n(1)), sz = float(s[2].n(1));
    // rotation × scale (columns), then the move
    m = {(1 - 2 * (y * y + z * z)) * sx, 2 * (x * y + z * w) * sx, 2 * (x * z - y * w) * sx, 0,
         2 * (x * y - z * w) * sy, (1 - 2 * (x * x + z * z)) * sy, 2 * (y * z + x * w) * sy, 0,
         2 * (x * z + y * w) * sz, 2 * (y * z - x * w) * sz, (1 - 2 * (x * x + y * y)) * sz, 0,
         float(t[0].n(0)), float(t[1].n(0)), float(t[2].n(0)), 1};
    return m;
}

std::uint8_t to_srgb(double lin) {  // a material's colour is linear; the sheets were rendered to sRGB
    lin = std::clamp(lin, 0.0, 1.0);
    const double s = lin <= 0.0031308 ? lin * 12.92 : 1.055 * std::pow(lin, 1 / 2.4) - 0.055;
    return std::uint8_t(std::lround(s * 255));
}

struct Glb {
    Json doc;
    std::string bin;
    // the bytes of accessor `a`: (data, element count, byte stride, component type, components per element)
    struct View { const unsigned char* p = nullptr; std::size_t count = 0, stride = 0; int type = 0, comps = 0; };
    [[nodiscard]] View view(int a) const {
        const Json& acc = doc["accessors"][std::size_t(a)];
        const Json& bv = doc["bufferViews"][std::size_t(acc["bufferView"].i(-1))];
        if (bv.kind != Json::Obj) return {};
        const std::string& tp = acc["type"].str;
        const int comps = tp == "SCALAR" ? 1 : tp == "VEC2" ? 2 : tp == "VEC3" ? 3 : tp == "VEC4" ? 4 : 0;
        const int ct = acc["componentType"].i(0), csz = ct == 5126 || ct == 5125 ? 4 : ct == 5123 ? 2 : 1;
        const std::size_t off = std::size_t(bv["byteOffset"].i(0)) + std::size_t(acc["byteOffset"].i(0));
        const std::size_t count = std::size_t(acc["count"].i(0)), stride = bv["byteStride"].i(0) > 0 ? std::size_t(bv["byteStride"].i(0)) : std::size_t(comps * csz);
        if (comps == 0 || count == 0 || off + (count - 1) * stride + std::size_t(comps * csz) > bin.size()) return {};
        return {reinterpret_cast<const unsigned char*>(bin.data()) + off, count, stride, ct, comps};
    }
    [[nodiscard]] float f(const View& v, std::size_t i, int c) const {
        float x;
        std::memcpy(&x, v.p + i * v.stride + std::size_t(c) * 4, 4);
        return x;
    }
    [[nodiscard]] std::uint32_t index(const View& v, std::size_t i) const {
        const unsigned char* q = v.p + i * v.stride;
        if (v.type == 5125) { std::uint32_t x; std::memcpy(&x, q, 4); return x; }
        if (v.type == 5123) { std::uint16_t x; std::memcpy(&x, q, 2); return x; }
        return *q;
    }
};

// the first picture any material uses → a texture with two white rows under it (the colour-only materials read those)
SDL_Texture* load_picture(const Glb& g, SDL_Renderer* r, int& image, float& v_scale, float& white_v) {
    image = -1;
    for (const Json& m : g.doc["materials"].items)
        if (const int ti = m["pbrMetallicRoughness"]["baseColorTexture"]["index"].i(-1); ti >= 0) {
            image = g.doc["textures"][std::size_t(ti)]["source"].i(-1);
            break;
        }
    const Json& im = g.doc["images"][std::size_t(std::max(0, image))];
    const Json& bv = g.doc["bufferViews"][std::size_t(im["bufferView"].i(-1))];
    if (image < 0 || bv.kind != Json::Obj) return image = -1, nullptr;
    const std::size_t off = std::size_t(bv["byteOffset"].i(0)), len = std::size_t(bv["byteLength"].i(0));
    if (off + len > g.bin.size()) return image = -1, nullptr;
    SDL_Surface* pic = SDL_LoadPNG_IO(SDL_IOFromConstMem(g.bin.data() + off, len), true);
    SDL_Surface* all = pic ? SDL_CreateSurface(pic->w, pic->h + 2, SDL_PIXELFORMAT_RGBA32) : nullptr;
    SDL_Texture* tex = nullptr;
    if (all) {
        SDL_FillSurfaceRect(all, nullptr, SDL_MapSurfaceRGBA(all, 255, 255, 255, 255));
        SDL_SetSurfaceBlendMode(pic, SDL_BLENDMODE_NONE);
        SDL_BlitSurface(pic, nullptr, all, nullptr);
        v_scale = float(pic->h) / float(pic->h + 2), white_v = (float(pic->h) + 1.f) / float(pic->h + 2);
        if ((tex = SDL_CreateTextureFromSurface(r, all))) SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_LINEAR);
    }
    SDL_DestroySurface(all);
    SDL_DestroySurface(pic);
    if (!tex) image = -1;
    return tex;
}

std::unique_ptr<Mesh3D> load_glb(const std::string& path, SDL_Renderer* r) {
    std::ifstream in(path, std::ios::binary);
    const std::string file((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    auto u32 = [&](std::size_t at) { std::uint32_t x = 0; if (at + 4 <= file.size()) std::memcpy(&x, file.data() + at, 4); return x; };
    if (u32(0) != 0x46546C67u || u32(16) != 0x4E4F534Au) return nullptr;  // "glTF", then the "JSON" chunk
    const std::size_t jlen = u32(12);
    if (20 + jlen > file.size()) return nullptr;
    Glb g;
    JsonReader jr{std::string_view(file).substr(20, jlen)};
    g.doc = jr.value(0);
    if (const std::size_t at = 20 + jlen; at + 8 <= file.size() && u32(at + 4) == 0x004E4942u)  // "BIN"
        g.bin = file.substr(at + 8, std::min<std::size_t>(u32(at), file.size() - at - 8));
    auto m = std::make_unique<Mesh3D>();
    int image = -1;
    float v_scale = 1, white_v = 0;
    m->tex = load_picture(g, r, image, v_scale, white_v);
    // every mesh of the scene's node tree, in world space; glTF is y-up: the game's (x, y, h) = (x, z, y) × units per metre
    auto add_mesh = [&](const Json& mesh, const M4& w) {
        for (const Json& pr : mesh["primitives"].items) {
            if (pr["mode"].i(4) != 4) continue;
            const Glb::View pos = g.view(pr["attributes"]["POSITION"].i(-1));
            if (!pos.p || pos.type != 5126 || pos.comps != 3) continue;
            const Json& mat = g.doc["materials"][std::size_t(pr["material"].i(-1))];
            const Json& pbr = mat["pbrMetallicRoughness"];
            const Json& f = pbr["baseColorFactor"];
            const gfx::Rgba col{to_srgb(f[0].n(1)), to_srgb(f[1].n(1)), to_srgb(f[2].n(1)), std::uint8_t(std::lround(std::clamp(f[3].n(1), 0.0, 1.0) * 255))};
            const int ti = pbr["baseColorTexture"]["index"].i(-1);
            const bool pictured = m->tex && ti >= 0 && g.doc["textures"][std::size_t(ti)]["source"].i(-1) == image;
            const Glb::View uv = g.view(pr["attributes"]["TEXCOORD_0"].i(-1));
            const int first = int(m->v.size());
            for (std::size_t i = 0; i < pos.count; ++i) {
                const float x = g.f(pos, i, 0), y = g.f(pos, i, 1), z = g.f(pos, i, 2);
                const float wx = w[0] * x + w[4] * y + w[8] * z + w[12], wy = w[1] * x + w[5] * y + w[9] * z + w[13], wz = w[2] * x + w[6] * y + w[10] * z + w[14];
                Mesh3D::Vtx v{wx * kUnitsPerMetre, wz * kUnitsPerMetre, wy * kUnitsPerMetre, 0.5f, white_v};
                if (pictured && uv.p && uv.type == 5126 && i < uv.count) v.u = g.f(uv, i, 0), v.v = g.f(uv, i, 1) * v_scale;
                m->v.push_back(v);
            }
            const Glb::View ix = g.view(pr["indices"].i(-1));
            const std::size_t n = ix.p ? ix.count : pos.count;
            for (std::size_t i = 0; i + 2 < n; i += 3) {
                const auto at = [&](std::size_t k) { return first + int(ix.p ? g.index(ix, k) : k); };
                const int a = at(i), b = at(i + 1), c = at(i + 2);
                if (std::max({a, b, c}) < int(m->v.size())) m->t.push_back({a, b, c, col});
            }
        }
    };
    const Json& scene = g.doc["scenes"][std::size_t(g.doc["scene"].i(0))];
    std::vector<std::pair<int, M4>> stack;
    for (const Json& n : scene["nodes"].items) stack.push_back({n.i(-1), M4{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}});
    for (int guard = 0; !stack.empty() && guard < 4096; ++guard) {
        const auto [ni, parent] = stack.back();
        stack.pop_back();
        const Json& node = g.doc["nodes"][std::size_t(ni)];
        if (node.kind != Json::Obj) continue;
        const M4 w = mul(parent, node_matrix(node));
        if (const int mi = node["mesh"].i(-1); mi >= 0) add_mesh(g.doc["meshes"][std::size_t(mi)], w);
        for (const Json& c : node["children"].items) stack.push_back({c.i(-1), w});
    }
    if (m->t.empty()) return nullptr;
    m->measure();
    return m;
}
}  // namespace

Mesh3D::~Mesh3D() {
    if (tex) SDL_DestroyTexture(tex);
}

void build_lump(Mesh3D& m, std::uint32_t hash, float radius, float height, float spike, gfx::Rgba col, gfx::Rgba top) {
    m.clear();
    const auto rnd = [&](int k) { return float((hash >> (k % 10 * 3)) & 7) / 7.f; };  // 0…1 from the hash
    constexpr int n = 7;
    constexpr float step = 6.2831853f / n;
    const float turn = rnd(9) * step;
    // three rings of corners (each between the corners of the one under it) and a point: the foot, the shoulders, the crown
    const float hf[3] = {0.f, 0.5f + 0.1f * rnd(0), 0.82f + 0.08f * rnd(1)}, rf[3] = {1.f, 0.88f, 0.5f};
    int ring[3];
    for (int r = 0; r < 3; ++r) {
        ring[r] = int(m.v.size());
        for (int k = 0; k < n; ++k) {
            const float a = turn + step * (float(k) + 0.5f * float(r)), d = radius * rf[r] * (0.86f + 0.24f * rnd(k + r * 3));
            m.add(std::cos(a) * d, std::sin(a) * d, height * hf[r] * (r ? 0.9f + 0.2f * rnd(k + 5) : 0.f));
        }
    }
    for (int r = 0; r < 2; ++r)
        for (int k = 0; k < n; ++k) {
            const int a0 = ring[r] + k, a1 = ring[r] + (k + 1) % n, b0 = ring[r + 1] + k, b1 = ring[r + 1] + (k + 1) % n;
            m.add_tri(a0, a1, b0, col), m.add_tri(a1, b1, b0, col);
        }
    const int apex = m.add(radius * (rnd(2) - 0.5f) * 0.3f, radius * (rnd(3) - 0.5f) * 0.3f, height * (1 + spike));
    for (int k = 0; k < n; ++k) m.add_tri(ring[2] + k, ring[2] + (k + 1) % n, apex, top);
    m.measure();
}

void build_block(Mesh3D& m, float hl, float ht, float h, gfx::Rgba side, gfx::Rgba top) {
    m.clear();
    const float xs[4] = {-hl, hl, hl, -hl}, ys[4] = {-ht, -ht, ht, ht};
    for (float z : {0.f, h})
        for (int k = 0; k < 4; ++k) m.add(xs[k], ys[k], z);
    for (int k = 0; k < 4; ++k) m.add_quad(k, (k + 1) % 4, 4 + (k + 1) % 4, 4 + k, side);
    m.add_quad(4, 5, 6, 7, top);
    m.measure();
}

void build_shop(Mesh3D& m, gfx::Rgba banner) {
    m.clear();
    const auto box = [&](float x0, float x1, float y0, float y1, float h0, float h1, gfx::Rgba c) {
        const float xs[4] = {x0, x1, x1, x0}, ys[4] = {y0, y0, y1, y1};
        const int b = int(m.v.size());
        for (float z : {h0, h1})
            for (int k = 0; k < 4; ++k) m.add(xs[k], ys[k], z);
        for (int k = 0; k < 4; ++k) m.add_quad(b + k, b + (k + 1) % 4, b + 4 + (k + 1) % 4, b + 4 + k, c);
        m.add_quad(b + 4, b + 5, b + 6, b + 7, c);
    };
    const auto pt = [&](float x, float y, float h) { return m.add(x, y, h); };
    const auto both = [&](int a, int b, int c, int d, gfx::Rgba col, float over) { m.add_quad(a, b, c, d, col, over), m.add_quad(a, d, c, b, col, over); };
    const gfx::Rgba wall{196, 160, 110, 255}, roof{150, 72, 58, 255};
    box(-92, 92, -32, 32, 0, 14, {128, 100, 68, 255});  // the stone foot
    box(-90, 90, -30, 30, 14, 70, wall);                 // the walls
    m.add_quad(pt(-34, 30, 0), pt(-34, 30, 46), pt(34, 30, 46), pt(34, 30, 0), {58, 38, 28, 255}, 3);  // the counter opening
    for (int i = 0; i < 6; ++i) {  // the awning: stripes from the wall out over the counter
        const float x0 = -66.f + float(i) * 22.f;
        both(pt(x0, 48, 46), pt(x0 + 22, 48, 46), pt(x0 + 26, 30, 64), pt(x0 - 4, 30, 64), i % 2 ? gfx::Rgba{240, 225, 190, 255} : gfx::Rgba{200, 70, 55, 255}, 0);
    }
    for (float y : {30.f, -30.f}) {  // the gables (front and back), the two slopes (under them too: the eaves stick out)
        const int l = pt(-108, y, 70), r = pt(108, y, 70), top = pt(0, y, 136);
        if (y > 0) m.add_tri(r, l, top, roof);
        else m.add_tri(l, r, top, roof);
    }
    both(pt(-108, -30, 70), pt(-108, 30, 70), pt(0, 30, 136), pt(0, -30, 136), roof, 0);
    both(pt(108, 30, 70), pt(108, -30, 70), pt(0, -30, 136), pt(0, 30, 136), roof, 0);
    const auto disc = [&](float h, float r, gfx::Rgba c, float over) {  // on the front gable
        const int mid = pt(0, 30, h);
        for (int k = 0; k < 14; ++k) {
            const float a0 = 6.2831853f * float(k) / 14, a1 = 6.2831853f * float(k + 1) / 14;
            m.add_tri(mid, pt(std::cos(a1) * r, 30, h + std::sin(a1) * r), pt(std::cos(a0) * r, 30, h + std::sin(a0) * r), c, over);
        }
    };
    disc(98, 17, {140, 100, 20, 255}, 2), disc(98, 15, {255, 205, 70, 255}, 4);  // the coin sign
    box(98, 102, 30, 34, 0, 130, {90, 70, 50, 255});  // the banner: a pole and a flag in the team colour
    both(pt(102, 32, 130), pt(136, 32, 120), pt(136, 32, 100), pt(102, 32, 108), banner, 0);
    m.measure();
}

void Mesh3D::measure() {
    reach = top = 0;
    for (const Vtx& q : v) reach = std::max(reach, std::hypot(q.x, q.y)), top = std::max(top, q.h);
    for (Tri& f : t) {  // outward: (C − A) × (B − A) (a glb's turn: glTF is y-up, the game h-up)
        const Vtx &A = v[std::size_t(f.a)], &B = v[std::size_t(f.b)], &C = v[std::size_t(f.c)];
        const float ux = C.x - A.x, uy = C.y - A.y, uh = C.h - A.h, vx = B.x - A.x, vy = B.y - A.y, vh = B.h - A.h;
        const float nx = uy * vh - uh * vy, ny = uh * vx - ux * vh, nh = ux * vy - uy * vx, l = std::sqrt(nx * nx + ny * ny + nh * nh);
        if (l > 0) f.nx = nx / l, f.ny = ny / l, f.nh = nh / l;
    }
}

const Mesh3D* Meshes::get(const std::string& id) {
    if (!res_) return nullptr;
    const std::string key = res_->pack() + "|" + id;
    if (auto it = cache_.find(key); it != cache_.end()) return it->second.get();
    std::string sheet = res_->file("models_hd/" + id + "/sheet.txt");
    if (sheet.empty()) sheet = res_->file("models/" + id + "/sheet.txt");
    std::unique_ptr<Mesh3D> m;
    if (const std::string glb = sheet.empty() ? std::string() : sheet.substr(0, sheet.size() - 9) + "model.glb"; !glb.empty() && std::filesystem::exists(glb))
        m = load_glb(glb, res_->renderer());
    return (cache_[key] = std::move(m)).get();
}

}  // namespace em
