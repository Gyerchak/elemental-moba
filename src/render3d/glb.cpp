// [U-667] The .glb reader (see model.hpp): a small JSON parser, the accessors, meshes → one vertex list, the skin, the animations.
// No outside library: the file is the glTF 2.0 binary container (a JSON chunk + a BIN chunk).
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <sstream>
#include <map>
#include <span>
#include <string_view>
#include <variant>
#include <type_traits>
#include <utility>

#include "core/json.hpp"
#include "render3d/model.hpp"
#include "render3d/sample_order.hpp"
#include "render3d/model_detail.hpp"
#include "render3d/paint_uv.hpp"
#include "render3d/motion_library.hpp"
#include "render3d/motion_slots.hpp"

namespace em::r3d {

bool matching_lod(const ModelData& detailed, const ModelData& reduced) {
    if ((detailed.form_image >= 0) != (reduced.form_image >= 0)) return false;
    if (!std::ranges::equal(detailed.joints, reduced.joints, [](const Joint& a, const Joint& b) {
            return a.name == b.name && a.parent == b.parent;
        })) return false;
    for (const Clip& clip : detailed.clips) {
        const int index = reduced.clip(clip.name);
        if (index < 0 || !(std::abs(reduced.clips[std::size_t(index)].duration - clip.duration) <= 0.001f)) return false;
    }
    return true;
}

namespace {

// ---- JSON: core/json.hpp ([U-698] shared with the resource packs' manifests)
using em::Json;
using em::JsonPtr;
using em::num;
using Parser = em::JsonParser;

// ---- the file's data
struct Doc {
    JsonPtr root;
    std::span<const std::uint8_t> bin;
    [[nodiscard]] const Json* list(std::string_view k) const { return root->get(k); }
    // a buffer view's bytes and stride
    [[nodiscard]] std::span<const std::uint8_t> view(int i, std::size_t* stride = nullptr) const {
        const Json* bv = list("bufferViews") ? list("bufferViews")->at(std::size_t(i)) : nullptr;
        if (!bv) return {};
        const std::size_t off = std::size_t(num(bv, "byteOffset")), len = std::size_t(num(bv, "byteLength"));
        if (stride) *stride = std::size_t(num(bv, "byteStride"));
        if (off + len > bin.size()) return {};
        return bin.subspan(off, len);
    }
    // an accessor as floats (normalised integers become 0 … 1 / -1 … 1); `comps` = numbers per element
    [[nodiscard]] std::vector<float> floats(int i, int* comps = nullptr) const { return read<float>(i, comps); }
    [[nodiscard]] std::vector<std::uint32_t> uints(int i, int* comps = nullptr) const { return read<std::uint32_t>(i, comps); }

private:
    template <class T>
    std::vector<T> read(int i, int* comps_out) const {
        std::vector<T> out;
        const Json* a = list("accessors") ? list("accessors")->at(std::size_t(i)) : nullptr;
        if (!a || !a->get("bufferView")) return out;
        const std::string_view type = a->get("type") ? a->get("type")->str() : "";
        const int comps = type == "SCALAR" ? 1 : type == "VEC2" ? 2 : type == "VEC3" ? 3 : type == "VEC4" ? 4 : type == "MAT4" ? 16 : 0;
        const int ct = int(num(a, "componentType"));
        const int csize = ct == 5126 || ct == 5125 ? 4 : ct == 5123 || ct == 5122 ? 2 : 1;
        const bool norm = a->get("normalized") && a->get("normalized")->boolean();
        const std::size_t count = std::size_t(num(a, "count"));
        std::size_t stride = 0;
        const std::span<const std::uint8_t> v = view(int(a->get("bufferView")->num()), &stride);
        const std::size_t off = std::size_t(num(a, "byteOffset"));
        if (!stride) stride = std::size_t(comps * csize);
        if (comps == 0 || count == 0 || off + (count - 1) * stride + std::size_t(comps * csize) > v.size()) return out;
        if (comps_out) *comps_out = comps;
        out.resize(count * std::size_t(comps));
        // [U-778] The Blender exports store contiguous floats in almost every
        // animation channel. Interleaved and normalised attributes still convert below.
        if (stride == sizeof(T) * std::size_t(comps) &&
            ((ct == 5126 && std::is_same_v<T, float>) || (ct == 5125 && std::is_same_v<T, std::uint32_t>))) {
            std::memcpy(out.data(), v.data() + off, out.size() * sizeof(T));
            return out;
        }
        for (std::size_t e = 0; e < count; ++e)
            for (int c = 0; c < comps; ++c) {
                const std::uint8_t* p = v.data() + off + e * stride + std::size_t(c * csize);
                double x = 0;
                switch (ct) {
                    case 5126: { float f; std::memcpy(&f, p, 4); x = f; break; }
                    case 5125: { std::uint32_t u; std::memcpy(&u, p, 4); x = u; break; }
                    case 5123: { std::uint16_t u; std::memcpy(&u, p, 2); x = norm ? u / 65535.0 : u; break; }
                    case 5122: { std::int16_t s; std::memcpy(&s, p, 2); x = norm ? std::max(s / 32767.0, -1.0) : s; break; }
                    case 5121: x = norm ? *p / 255.0 : *p; break;
                    case 5120: { const auto s = std::int8_t(*p); x = norm ? std::max(s / 127.0, -1.0) : s; break; }
                    default: break;
                }
                out[e * std::size_t(comps) + std::size_t(c)] = T(x);
            }
        return out;
    }
};

Mat4 node_local(const Json* n, Vec3* t = nullptr, Quat* r = nullptr, Vec3* s = nullptr) {
    Vec3 tt;
    Quat rr;
    Vec3 ss{1, 1, 1};
    if (const Json* m = n->get("matrix"); m && m->size() == 16) {  // (a matrix node: kept as it is, its parts unused)
        Mat4 out;
        for (std::size_t i = 0; i < 16; ++i) out.m[i] = float(m->at(i)->num());
        return out;
    }
    if (const Json* a = n->get("translation"); a && a->size() == 3) tt = {float(a->at(0)->num()), float(a->at(1)->num()), float(a->at(2)->num())};
    if (const Json* a = n->get("rotation"); a && a->size() == 4)
        rr = {float(a->at(0)->num()), float(a->at(1)->num()), float(a->at(2)->num()), float(a->at(3)->num(1))};
    if (const Json* a = n->get("scale"); a && a->size() == 3) ss = {float(a->at(0)->num(1)), float(a->at(1)->num(1)), float(a->at(2)->num(1))};
    if (t) *t = tt;
    if (r) *r = rr;
    if (s) *s = ss;
    return trs(tt, rr, ss);
}

std::uint8_t to_u8(float v) { return std::uint8_t(std::clamp(v, 0.f, 1.f) * 255.f + 0.5f); }
std::int8_t to_s8(float v) { return std::int8_t(std::clamp(v, -1.f, 1.f) * 127.f); }

bool fail(std::string* err, std::string why) {
    if (err) *err = std::move(why);
    return false;
}

}  // namespace

// Costume geometry keeps the original motion-library path. Only its fitted
// material and chart follow the alternate mesh, including during selection.
static std::unique_ptr<ModelData> read_rig(const std::string& path, const std::string& geometry, std::string* err, bool refine) {
    // [U-778] Size once and read the complete container without growing a
    // vector byte by byte for each multi-megabyte atlas.
    std::ifstream f(geometry, std::ios::binary | std::ios::ate);
    if (!f) return fail(err, "cannot open " + path), nullptr;
    const std::streamoff bytes = f.tellg();
    if (bytes < 20 || !std::in_range<std::size_t>(bytes) || !std::in_range<std::streamsize>(bytes))
        return fail(err, path + ": not a glTF 2 binary"), nullptr;
    auto storage = std::make_unique_for_overwrite<std::uint8_t[]>(std::size_t(bytes));
    if (!f.seekg(0).read(reinterpret_cast<char*>(storage.get()), std::streamsize(bytes)))
        return fail(err, "cannot read " + path), nullptr;
    const std::span<const std::uint8_t> file(storage.get(), std::size_t(bytes));
    const auto u32 = [&](std::size_t at) {
        std::uint32_t v = 0;
        if (at + 4 <= file.size()) std::memcpy(&v, file.data() + at, 4);
        return v;
    };
    if (u32(0) != 0x46546C67u || u32(4) != 2) return fail(err, path + ": not a glTF 2 binary"), nullptr;
    Doc d;
    std::string_view json;
    for (std::size_t at = 12; at + 8 <= file.size();) {
        const std::uint32_t len = u32(at), kind = u32(at + 4);
        if (at + 8 + len > file.size()) break;
        if (kind == 0x4E4F534Au) json = {reinterpret_cast<const char*>(file.data() + at + 8), len};
        else if (kind == 0x004E4942u) d.bin = {file.data() + at + 8, len};
        at += 8 + (len + 3) / 4 * 4;
    }
    d.root = Parser(json).parse();
    if (!d.root) return fail(err, path + ": broken JSON"), nullptr;
    auto m = std::make_unique<ModelData>();
    m->name = path;
    const Json* nodes = d.list("nodes");
    const std::size_t n_nodes = nodes ? nodes->size() : 0;

    // ---- the node tree: parents and rest matrices
    std::vector<int> parent(n_nodes, -1);
    for (std::size_t i = 0; i < n_nodes; ++i)
        if (const Json* ch = nodes->at(i)->get("children"))
            for (std::size_t k = 0; k < ch->size(); ++k)
                if (const auto c = std::size_t(ch->at(k)->num()); c < n_nodes) parent[c] = int(i);
    std::vector<Mat4> global(n_nodes);
    std::vector<char> done(n_nodes, 0);
    const auto global_of = [&](auto&& self, int i) -> Mat4 {
        if (!done[std::size_t(i)]) {
            const Mat4 local = node_local(nodes->at(std::size_t(i)));
            global[std::size_t(i)] = parent[std::size_t(i)] >= 0 ? self(self, parent[std::size_t(i)]) * local : local;
            done[std::size_t(i)] = 1;
        }
        return global[std::size_t(i)];
    };

    // ---- the skin (the first one): its joints in parent-first order
    std::vector<int> joint_of_node(n_nodes, -1);
    if (const Json* skins = d.list("skins"); skins && skins->size() > 0) {
        const Json* skin = skins->at(0);
        const Json* js = skin->get("joints");
        std::vector<int> jn;
        for (std::size_t k = 0; js && k < js->size(); ++k) jn.push_back(int(js->at(k)->num()));
        if (jn.size() > 1024) return fail(err, path + ": more than 1024 joints"), nullptr;
        std::vector<float> ibm;
        if (const Json* a = skin->get("inverseBindMatrices")) ibm = d.floats(int(a->num()));
        // parent-first: a joint goes in after its nearest joint ancestor
        std::vector<int> order;
        std::vector<char> placed(jn.size(), 0);
        const auto in_skin = [&](int node) { return std::ranges::find(jn, node) != jn.end() ? int(std::ranges::find(jn, node) - jn.begin()) : -1; };
        const auto joint_parent = [&](int node) {
            for (int p = parent[std::size_t(node)]; p >= 0; p = parent[std::size_t(p)])
                if (const int k = in_skin(p); k >= 0) return k;
            return -1;
        };
        while (order.size() < jn.size()) {
            const std::size_t before = order.size();
            for (std::size_t k = 0; k < jn.size(); ++k)
                if (!placed[k] && (joint_parent(jn[k]) < 0 || placed[std::size_t(joint_parent(jn[k]))])) placed[k] = 1, order.push_back(int(k));
            if (order.size() == before) return fail(err, path + ": joint loop"), nullptr;
        }
        std::vector<int> new_index(jn.size());
        for (std::size_t o = 0; o < order.size(); ++o) new_index[std::size_t(order[o])] = int(o);
        int top = -1;  // the node above the first joints (the armature object): its rest matrix stays the skeleton's base
        for (const int k : order) {
            const int node = jn[std::size_t(k)];
            Joint j;
            const Json* n = nodes->at(std::size_t(node));
            j.name = n->get("name") ? std::string(n->get("name")->str()) : std::string();
            node_local(n, &j.t, &j.r, &j.s);
            const int jp = joint_parent(node);
            j.parent = jp >= 0 ? new_index[std::size_t(jp)] : -1;
            if (jp < 0 && parent[std::size_t(node)] >= 0) top = parent[std::size_t(node)];
            if (ibm.size() >= std::size_t(k + 1) * 16) std::memcpy(j.inverse_bind.m, ibm.data() + std::size_t(k) * 16, 64);
            joint_of_node[std::size_t(node)] = int(m->joints.size());
            m->joints.push_back(std::move(j));
        }
        if (top >= 0) m->skeleton_root = global_of(global_of, top);
    }

    // ---- materials: base colour, its texture, two sides, cut-out
    struct Mat { float base[4] = {1, 1, 1, 1}; int image = -1; bool two = false; float cut = 0; float glow = 0; };
    std::vector<Mat> mats;
    if (const Json* ms = d.list("materials"))
        for (std::size_t i = 0; i < ms->size(); ++i) {
            const Json* mj = ms->at(i);
            Mat mt;
            if (const Json* pbr = mj->get("pbrMetallicRoughness")) {
                if (const Json* bc = pbr->get("baseColorFactor"); bc && bc->size() == 4)
                    for (std::size_t c = 0; c < 4; ++c) mt.base[c] = float(bc->at(c)->num(1));
                if (const Json* t = pbr->get("baseColorTexture"))
                    if (const Json* tex = d.list("textures") ? d.list("textures")->at(std::size_t(num(t, "index"))) : nullptr)
                        mt.image = int(num(tex, "source", -1));
            }
            if (const Json* e = mj->get("emissiveFactor"); e && e->size() == 3) mt.glow = float(std::max({e->at(0)->num(), e->at(1)->num(), e->at(2)->num()}));
            mt.two = mj->get("doubleSided") && mj->get("doubleSided")->boolean();
            if (const Json* am = mj->get("alphaMode"); am && am->str() != "OPAQUE") mt.cut = float(num(mj, "alphaCutoff", 0.5));
            mats.push_back(mt);
        }
    // A complete painted base colour replaces the vertex RGB. A detail
    // atlas only modulates it. Never bake the old body tint into a new skin.
    bool albedo = false;
    // A fitted atlas can separate formerly stacked materials on a second UV set.
    // A player's .override.png always wins and uses the original UVs.
    std::vector<float> packed_uv;
    const auto painted_coordinates = [&](const std::string& filename) -> paint::Chart {
        const auto* ms = d.list("meshes");
        const auto* ps = ms && ms->size() == 1 && ms->at(0) ? ms->at(0)->get("primitives") : nullptr;
        const auto* attr = ps && ps->size() == 1 && ps->at(0) ? ps->at(0)->get("attributes") : nullptr;
        if (!attr || !attr->get("POSITION")) return {};
        std::ifstream in(filename, std::ios::binary | std::ios::ate);
        const auto len = in.tellg();
        if (!in || len < 20 || len > 16 * 1024 * 1024) return {};
        std::string body(std::size_t(len), '\0');
        if (!in.seekg(0).read(body.data(),len)) return {};
        int components{};
        auto pos = d.floats(int(num(attr,"POSITION")), &components);
        if (components != 3) return {};
        return paint::parse(body,pos);
    };
    const auto packed_coordinates = [&]() -> std::vector<float> {
        const auto* ms = d.list("meshes");
        const auto* ps = ms && ms->size() == 1 && ms->at(0) ? ms->at(0)->get("primitives") : nullptr;
        const auto* at = ps && ps->size() == 1 && ps->at(0) ? ps->at(0)->get("attributes") : nullptr;
        if (!at || !at->get("POSITION") || !at->get("TEXCOORD_1")) return {};
        const auto* accs = d.list("accessors");
        const auto* pos = accs ? accs->at(std::size_t(num(at, "POSITION"))) : nullptr;
        int components = 0;
        auto uv = d.floats(int(num(at, "TEXCOORD_1")), &components);
        if (!pos || components != 2 || uv.size() / 2 != std::size_t(num(pos, "count")) ||
            !std::ranges::all_of(uv, [](float x) { return x >= 0.f && x <= 1.f; })) return {};
        return uv;
    };
    const auto rgba = [](SDL_Surface* raw) -> SDL_Surface* {
        if (!raw || (raw->format == SDL_PIXELFORMAT_RGBA32 && SDL_GetSurfaceColorspace(raw) == SDL_COLORSPACE_SRGB))
            return raw;
        SDL_Surface* converted = SDL_ConvertSurface(raw, SDL_PIXELFORMAT_RGBA32);
        SDL_DestroySurface(raw);
        return converted;
    };
    // ---- images (PNG inside the file)
    if (const Json* imgs = d.list("images"))
        for (std::size_t i = 0; i < imgs->size(); ++i) {
            // Optional sibling atlases for single-image models. Retain the embedded fallback.
            SDL_Surface* s = nullptr;
            if (imgs->size() == 1 && path.ends_with(".glb")) {
                const auto stem = geometry.substr(0, geometry.size() - 4);
                paint::Chart chart;
                bool checked_chart = false;
                for (const std::string_view suffix : {".override.png", ".surface.png", ".paint.png", ".albedo.png", ".packed.png", ".detail.png"}) {
                    if (geometry != path && suffix != ".surface.png") continue;
                    const auto sibling = std::string(stem).append(suffix);
                    if (!SDL_GetPathInfo(sibling.c_str(), nullptr)) continue;
                    const bool high_resolution = suffix == ".surface.png";
                    const bool fitted = high_resolution || suffix == ".paint.png";
                    if (fitted) {
                        if (!checked_chart) {
                            chart = painted_coordinates(stem + ".paint.uv");
                            checked_chart = true;
                        }
                        if (chart.uv.empty()) continue;
                    }
                    if (suffix == ".packed.png") {
                        packed_uv = packed_coordinates();
                        if (packed_uv.empty()) continue;
                    }
                    s = rgba(SDL_LoadPNG(sibling.c_str()));
                    if (s && fitted) {
                        if (!chart.accepts(s->w, s->h, high_resolution)) {
                            SDL_DestroySurface(s);
                            s = nullptr;
                            SDL_SetError("paint atlas and UV dimensions differ");
                        } else packed_uv = std::move(chart.uv);
                    }
                    if (s) {
                        albedo = suffix != ".detail.png";
                        break;
                    }
                    packed_uv.clear();
                    SDL_Log("render3d: %s: %s (trying next image)", sibling.c_str(), SDL_GetError());
                }
            }
            if (geometry != path && !s) return fail(err, "missing or incompatible fitted surface"), nullptr;
            if (const Json* bv = imgs->at(i)->get("bufferView"); !s && bv) {
                const std::span<const std::uint8_t> bytes = d.view(int(bv->num()));
                s = rgba(SDL_LoadPNG_IO(SDL_IOFromConstMem(bytes.data(), bytes.size()), true));
            }
            if (!s) SDL_Log("render3d: %s: image %zu is not a PNG inside the file (white instead)", path.c_str(), i);
            m->images.emplace_back(s, &SDL_DestroySurface);
        }

    if (geometry != path && (packed_uv.empty() || !albedo || m->joints.empty()))
        return fail(err, "costume requires one fitted animated primitive"), nullptr;
    // ---- the meshes of every node: still ones baked into the model's space, skinned ones in their bind space,
    // a still part hanging under a joint (a weapon in a hand) moves with that joint
    struct Key { int image; bool two; float cut; auto operator<=>(const Key&) const = default; };
    std::map<Key, std::vector<std::uint32_t>> runs;  // indices per texture / sides / cut-out
    const Json* meshes = d.list("meshes");
    for (std::size_t ni = 0; ni < n_nodes; ++ni) {
        const Json* n = nodes->at(ni);
        const Json* mesh_i = n->get("mesh");
        if (!mesh_i || !meshes) continue;
        const Json* mesh = meshes->at(std::size_t(mesh_i->num()));
        if (!mesh || !mesh->get("primitives")) continue;
        const bool skinned = n->get("skin") != nullptr && !m->joints.empty();
        int holder = -1;  // the nearest joint above a still mesh
        for (int p = parent[ni]; p >= 0 && holder < 0; p = parent[std::size_t(p)]) holder = joint_of_node[std::size_t(p)];
        const Mat4 g = global_of(global_of, int(ni));
        const Mat4 place_m = skinned ? Mat4{} : (holder >= 0 ? g : inverse(m->skeleton_root) * g);
        // (skin joints of this node's skin → our joint order)
        std::vector<int> skin_map;
        if (skinned) {
            const Json* js = d.list("skins")->at(std::size_t(n->get("skin")->num()))->get("joints");
            for (std::size_t k = 0; js && k < js->size(); ++k) skin_map.push_back(joint_of_node[std::size_t(js->at(k)->num())]);
        }
        const Json* prims = mesh->get("primitives");
        for (std::size_t pi = 0; pi < prims->size(); ++pi) {
            const Json* pr = prims->at(pi);
            if (num(pr, "mode", 4) != 4) continue;  // triangles only
            const Json* at = pr->get("attributes");
            if (!at || !at->get("POSITION")) continue;
            const auto acc = [&](std::string_view k) { return at->get(k) ? int(at->get(k)->num()) : -1; };
            int cc = 0;
            const std::vector<float> pos = d.floats(acc("POSITION"));
            const std::vector<float> nrm = acc("NORMAL") >= 0 ? d.floats(acc("NORMAL")) : std::vector<float>{};
            const auto original_uv = packed_uv.empty() && acc("TEXCOORD_0") >= 0 ? d.floats(acc("TEXCOORD_0")) : std::vector<float>{};
            const auto& uv = packed_uv.empty() ? original_uv : packed_uv;
            const std::vector<float> col = acc("COLOR_0") >= 0 ? d.floats(acc("COLOR_0"), &cc) : std::vector<float>{};
            const std::vector<float> team = acc("_TEAM") >= 0 ? d.floats(acc("_TEAM")) : std::vector<float>{};
            const std::vector<float> glow = acc("_GLOW") >= 0 ? d.floats(acc("_GLOW")) : std::vector<float>{};
            const std::vector<std::uint32_t> jnt = skinned && acc("JOINTS_0") >= 0 ? d.uints(acc("JOINTS_0")) : std::vector<std::uint32_t>{};
            const std::vector<float> wgt = skinned && acc("WEIGHTS_0") >= 0 ? d.floats(acc("WEIGHTS_0")) : std::vector<float>{};
            const std::size_t count = pos.size() / 3;
            const Mat mt = pr->get("material") && std::size_t(pr->get("material")->num()) < mats.size() ? mats[std::size_t(pr->get("material")->num())] : Mat{};
            const auto base = std::uint32_t(m->vertices.size());
            if (!base) m->vertices.reserve(count);
            // [U-778] With no vertex colours the sRGB conversion is constant per primitive.
            const auto colour = [&](int c, float value) {
                if (albedo && mt.image == 0 && c < 3) return std::uint8_t(255);
                const float lin = value * mt.base[c];
                return to_u8(c < 3 ? std::pow(std::clamp(lin, 0.f, 1.f), 1.f / 2.2f) : lin);
            };
            std::uint8_t plain[4];
            for (int c = 0; c < 4; ++c) plain[c] = colour(c, 1.f);
            for (std::size_t v = 0; v < count; ++v) {
                Vertex x{};
                const Vec3 p = transform_point(place_m, {pos[v * 3], pos[v * 3 + 1], pos[v * 3 + 2]});
                x.pos[0] = p.x, x.pos[1] = p.y, x.pos[2] = p.z;
                const Vec3 nn = nrm.size() >= (v + 1) * 3 ? normalize(transform_dir(place_m, {nrm[v * 3], nrm[v * 3 + 1], nrm[v * 3 + 2]})) : Vec3{0, 1, 0};
                x.nrm[0] = to_s8(nn.x), x.nrm[1] = to_s8(nn.y), x.nrm[2] = to_s8(nn.z);
                if (uv.size() >= (v + 1) * 2) x.uv[0] = uv[v * 2], x.uv[1] = uv[v * 2 + 1];
                std::memcpy(x.col, plain, sizeof(plain));
                if (cc >= 3 && col.size() >= (v + 1) * std::size_t(cc))
                    for (int c = 0; c < std::min(cc, 4); ++c) x.col[c] = colour(c, col[v * std::size_t(cc) + std::size_t(c)]);
                x.extra[0] = to_u8(team.size() > v ? team[v] : 0);
                x.extra[1] = to_u8(glow.size() > v ? glow[v] : mt.glow);
                if (skinned && jnt.size() >= (v + 1) * 4 && wgt.size() >= (v + 1) * 4) {
                    float sum = 0;
                    for (int k = 0; k < 4; ++k) sum += wgt[v * 4 + std::size_t(k)];
                    int left = 255;
                    for (int k = 0; k < 4; ++k) {
                        const std::uint32_t sj = jnt[v * 4 + std::size_t(k)];
                        x.joints[k] = std::uint16_t(sj < skin_map.size() ? std::max(0, skin_map[sj]) : 0);
                        const int w = k == 3 ? left : int(std::lround(wgt[v * 4 + std::size_t(k)] / std::max(sum, 1e-6f) * 255.f));
                        x.weights[k] = std::uint8_t(std::clamp(w, 0, left));
                        left -= x.weights[k];
                    }
                } else if (holder >= 0) {
                    x.joints[0] = std::uint16_t(holder), x.weights[0] = 255;
                }
                m->vertices.push_back(x);
            }
            std::vector<std::uint32_t>& run = runs[{mt.image, mt.two, mt.cut}];
            if (const Json* ix = pr->get("indices")) {
                const auto indices = d.uints(int(ix->num()));
                if (run.empty()) run.reserve(indices.size());
                for (const std::uint32_t i : indices)
                    if (i < count) run.push_back(base + i);
            } else {
                for (std::uint32_t i = 0; i < std::uint32_t(count); ++i) run.push_back(base + i);
            }
        }
    }
    for (auto& [k, idx] : runs) {
        m->parts.push_back({std::uint32_t(m->indices.size()), std::uint32_t(idx.size()), k.image < int(m->images.size()) ? k.image : -1, k.two, k.cut});
        if (runs.size() == 1) m->indices = std::move(idx);
        else m->indices.insert(m->indices.end(), idx.begin(), idx.end());
    }
    if (m->vertices.empty()) return fail(err, path + ": no triangles"), nullptr;
    m->lo = m->hi = {m->vertices[0].pos[0], m->vertices[0].pos[1], m->vertices[0].pos[2]};
    for (const Vertex& v : m->vertices) {
        m->lo = {std::min(m->lo.x, v.pos[0]), std::min(m->lo.y, v.pos[1]), std::min(m->lo.z, v.pos[2])};
        m->hi = {std::max(m->hi.x, v.pos[0]), std::max(m->hi.y, v.pos[1]), std::max(m->hi.z, v.pos[2])};
    }

    // ---- animations: channels on joints (others ignored)
    if (const Json* anims = d.list("animations"))
        for (std::size_t ai = 0; ai < anims->size(); ++ai) {
            const Json* a = anims->at(ai);
            Clip c;
            c.name = a->get("name") ? std::string(a->get("name")->str()) : "anim" + std::to_string(ai);
            if (const auto* extras = a->get("extras")) {
                if (const auto* bounds = extras->get("previewBounds"); bounds && bounds->size() == 6) {
                    const auto component = [&](std::size_t k) { return float(bounds->at(k)->num()); };
                    const Vec3 lo{component(0), component(1), component(2)}, hi{component(3), component(4), component(5)};
                    if (lo.x < hi.x && lo.y < hi.y && lo.z < hi.z && length(lo) < 100 && length(hi) < 100)
                        c.preview_lo = lo, c.preview_hi = hi;
                }
            }
            const Json* samplers = a->get("samplers");
            const Json* chans = a->get("channels");
            for (std::size_t ci = 0; chans && samplers && ci < chans->size(); ++ci) {
                const Json* ch = chans->at(ci);
                const Json* tg = ch->get("target");
                const Json* sm = samplers->at(std::size_t(num(ch, "sampler")));
                if (!tg || !sm || !tg->get("node")) continue;
                const auto node = std::size_t(tg->get("node")->num());
                if (node >= n_nodes || joint_of_node[node] < 0) continue;
                const std::string_view p = tg->get("path") ? tg->get("path")->str() : "";
                Channel x;
                x.joint = joint_of_node[node];
                x.path = p == "translation" ? Channel::Path::T : p == "rotation" ? Channel::Path::R : p == "scale" ? Channel::Path::S : Channel::Path(255);
                if (x.path == Channel::Path(255)) continue;
                const std::string_view interp = sm->get("interpolation") ? sm->get("interpolation")->str() : "LINEAR";
                x.step = interp == "STEP";
                x.times = d.floats(int(num(sm, "input")));
                int comps = 0;
                std::vector<float> vals = d.floats(int(num(sm, "output")), &comps);
                if (comps <= 0) continue;
                if (interp == "CUBICSPLINE") {  // (in-tangent, value, out-tangent per key: keep the values)
                    std::vector<float> only;
                    for (std::size_t k = 0; k + 3 * std::size_t(comps) <= vals.size(); k += 3 * std::size_t(comps))
                        only.insert(only.end(), vals.begin() + std::ptrdiff_t(k + std::size_t(comps)), vals.begin() + std::ptrdiff_t(k + 2 * std::size_t(comps)));
                    vals = std::move(only);
                }
                const std::size_t want = x.path == Channel::Path::R ? 4 : 3;
                if (x.times.empty() || std::size_t(comps) != want || vals.size() < x.times.size() * want) continue;
                x.values = std::move(vals);
                if (!order_samples(x, want)) continue;
                c.duration = std::max(c.duration, x.times.back());
                c.channels.push_back(std::move(x));
            }
            if (!c.channels.empty()) m->clips.push_back(std::move(c));
        }
    bool authored_mesh = false;
    // A pack may replace locomotion slots without duplicating a mesh. Load
    // named takes here on the model worker, never in the frame loop.
    if (m->skinned() && path.ends_with(".glb")) {
        const auto stem = path.substr(0, path.size() - 4);
        // The form is per instance. Keep the ordinary atlas available for
        // other units and for a missing or failed alternate texture upload.
        if (m->images.size() == 1 && m->clip("form_idle") >= 0) {
            const auto atlas = stem + ".form.albedo.png";
            if (SDL_GetPathInfo(atlas.c_str(), nullptr)) {
                if (auto* image = rgba(SDL_LoadPNG(atlas.c_str()))) {
                    m->form_image = int(m->images.size());
                    m->images.emplace_back(image, &SDL_DestroySurface);
                } else SDL_Log("render3d: %s: %s (keeping base atlas)", atlas.c_str(), SDL_GetError());
            }
        }
        std::ifstream settings(stem + ".gait.txt");
        MotionLibrary library;
        std::string line;
        for (int n = 0; n < 16 && std::getline(settings, line); ++n) {
            if (line.size() > 320) continue;
            std::istringstream row(line);
            std::string slot, source;
            float value{};
            if (!(row >> slot >> value) || !std::isfinite(value)) continue;
            if (slot == "channel_blend_ms" && value >= 50 && value <= 400) {
                m->channel_blend = value * .001f;
                continue;
            }
            if (slot == "cast_window") {
                float end = 0;
                std::string action;
                if (!(row >> end >> action) || !action.starts_with("cast_") || value<0 ||
                    !std::isfinite(end) || end-value < .01f) continue;
                const int ix=m->clip(action);
                if (ix<0) continue;
                auto& pose=m->clips[std::size_t(ix)];
                if (end > pose.duration + .001f) continue;
                pose.windup_from=value;
                pose.windup_to=std::min(end,pose.duration);
                continue;
            }
            if (slot == "prop_window") {
                float end = 0;
                std::string action, joint;
                if (!(row >> end >> action >> joint) || !std::isfinite(end) || value <= 0 || value >= end) continue;
                const int index = m->clip(action);
                const auto it = std::ranges::find(m->joints, joint, &Joint::name);
                if (index < 0 || it == m->joints.end() || it->parent < 0) continue;
                auto& pose = m->clips[std::size_t(index)];
                if (end > pose.duration + .001f) continue;
                pose.prop_joint = int(it - m->joints.begin());
                pose.hide_at = value;
                pose.return_at = end;
                continue;
            }
            if (slot == "keep_motion" && value == 1.f) {
                std::getline(row >> std::ws, source);
                if (source.ends_with('\r')) source.pop_back();
                if (source.size() == 6 && source.starts_with("cast_")) {
                    const auto i = std::string_view("qwer").find(source[5]);
                    if (i != std::string_view::npos) m->keep_motion |= std::uint8_t(2u << i);
                }
                continue;
            }
            if (slot == "forward_z") {
                // A -Z rig needs a half turn about up in both the lobby and the world.
                if (value == -1.f)
                    m->skeleton_root = trs({}, {0, 1, 0, 0}, {1, 1, 1}) * m->skeleton_root;
                continue;
            }
            if (slot == "authored_mesh") {
                authored_mesh = value == 1.f;
                continue;
            }
            if (slot == "rig_fit") {
                RigFit fit{value};
                if (row >> fit.radius >> fit.top >> fit.head_y && fit.valid() && !(row >> source))
                    m->rig_fit = fit;
                continue;
            }
            if (slot == "ground" && std::abs(value) <= 2.f) {
                m->floor_offset = value;
                continue;
            }
            if ((slot != "walk" && slot != "run" && slot != "form_walk" && slot != "form_run") ||
                value < 0.f || value > 250.f) continue;
            const int index = m->clip(slot);
            std::getline(row >> std::ws, source);
            if (source.ends_with('\r')) source.pop_back();
            if (source.empty() || source == slot) {
                if (index >= 0) m->clips[std::size_t(index)].travel_m = value;
                continue;
            }
            Clip replacement;
            if (const int other = m->clip(source); other >= 0) replacement = m->clips[std::size_t(other)];
            else if (!library.load_take(*m, source, replacement) || replacement.duration < .05f) {
                SDL_Log("render3d: %s: missing or invalid gait %s, keeping embedded clip", path.c_str(), source.c_str());
                continue;
            }
            replacement.name = slot;
            replacement.travel_m = value;
            if (index >= 0) m->clips[std::size_t(index)] = std::move(replacement);
            else m->clips.push_back(std::move(replacement));
        }
        // A ruleset can change the action for a skill while keeping the same
        // walking rig. The library checks every joint name before binding.
        const std::size_t native_clips = m->clips.size();
        // Keep only donors displaced by a previous declaration. An exchange
        // such as W <-> R must read both original tracks, in either order.
        std::map<int,Clip> displaced;
        const auto install = [&](Clip replacement) {
            const int index=m->clip(replacement.name);
            if (index<0) {
                m->clips.push_back(std::move(replacement));
                return;
            }
            auto& target=m->clips[std::size_t(index)];
            replacement.travel_m=target.travel_m;
            if (std::size_t(index)<native_clips) displaced.try_emplace(index,std::move(target));
            target=std::move(replacement);
        };
        std::ifstream motions(stem + ".clips.txt");
        for (int n = 0; n < 128 && std::getline(motions, line); ++n) {
            if (line.empty() || line[0] == '#' || line.size() > 320) continue;
            std::istringstream row(line);
            std::string slot, source;
            if (!(row >> slot) || slot.size() > 32) continue;
            const auto key = std::string_view(slot).substr(slot.starts_with("form_") ? 5 : 0);
            if (slot != "form_enter" && slot != "form_exit" && !motion_slot(key)) continue;
            std::getline(row >> std::ws, source);
            if (source.ends_with('\r')) source.pop_back();
            // An authored clip may already be on this exact skeleton under
            // another name. Avoid a conversion through the motion library.
            if (source.starts_with("embedded ")) {
                const int donor = m->clip(std::string_view(source).substr(9));
                if (donor < 0 || std::size_t(donor) >= native_clips) continue;
                const auto old=displaced.find(donor);
                Clip alias = old==displaced.end() ? m->clips[std::size_t(donor)] : old->second;
                if (alias.duration<.01f || alias.duration>30.f) continue;
                alias.name = slot;
                install(std::move(alias));
                if (stance_slot(key)) m->stance_clips = true;
                continue;
            }
            Clip replacement;
            if (!library.load_take(*m, source, replacement) || replacement.duration < .05f || replacement.duration > 30.f) {
                SDL_Log("render3d: %s: invalid motion %s for %s, keeping embedded clip", path.c_str(), source.c_str(), slot.c_str());
                continue;
            }
            if (stance_slot(key)) m->stance_clips = true;
            replacement.name = slot;
            install(std::move(replacement));
        }
    }
    // [U-772] A model with artist-baked occlusion or deliberately angular surfaces can opt out.
    const Json* asset = d.list("asset");
    const Json* extras = asset ? asset->get("extras") : nullptr;
    if (!authored_mesh && (!extras || !extras->get("surfaceDetail") || extras->get("surfaceDetail")->boolean())) detail::finish_surface(*m, refine);
    // [U-773] Anchor vegetation at ground level. Only the known scenery slots
    // receive sway weights; arbitrary imported actors stay untouched.
    const std::string_view leaf = std::string_view(path).substr(path.find_last_of("/\\") + 1);
    const bool canopy = leaf == "tree.glb" || leaf == "tree_lod.glb" || leaf == "tree_1.glb" || leaf == "tree_1_lod.glb" ||
                        leaf == "tree_2.glb" || leaf == "tree_2_lod.glb" || leaf.starts_with("swamp_tree_");
    if (!m->skinned() && (canopy || leaf.starts_with("shrub_") || leaf == "bush.glb")) {
        const float h = m->hi.y-m->lo.y;
        if (h > 0.001f && h < 100.f)
            for (Vertex& v : m->vertices) {
                const float weight = std::clamp((v.pos[1] - m->lo.y) / h, 0.f, 1.f);
                v.extra[3] = to_u8(weight * weight * (canopy ? 1.f : 0.58f));
            }
    }
    return m;
}

std::unique_ptr<ModelData> load_glb(const std::string& path, std::string* err, bool refine) {
    if (path.ends_with(".glb") && !path.ends_with(".era.glb")) {
        const auto stem = path.substr(0, path.size() - 4);
        const auto costume = stem + ".era.glb";
        if (SDL_GetPathInfo(costume.c_str(), nullptr) && !SDL_GetPathInfo((stem + ".override.png").c_str(), nullptr)) {
            std::string reason;
            if (auto alt = read_rig(path, costume, &reason, refine)) return alt;
            SDL_Log("render3d: %s: %s (keeping original model)", costume.c_str(), reason.c_str());
        }
    }
    return read_rig(path, path, err, refine);
}

}  // namespace em::r3d
