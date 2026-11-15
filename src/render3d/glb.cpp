// [U-667] The .glb reader (see model.hpp): a small JSON parser, the accessors, meshes → one vertex list, the skin, the animations.
// No outside library: the file is the glTF 2.0 binary container (a JSON chunk + a BIN chunk).
#include <cstring>
#include <fstream>
#include <map>
#include <span>
#include <string_view>
#include <variant>

#include "render3d/model.hpp"

namespace em::r3d {

namespace {

// ---- JSON: values are shared nodes; objects keep their keys in a map
struct Json;
using JsonPtr = std::shared_ptr<Json>;
struct Json {
    std::variant<std::nullptr_t, bool, double, std::string, std::vector<JsonPtr>, std::map<std::string, JsonPtr, std::less<>>> v;
    [[nodiscard]] const Json* get(std::string_view k) const {
        if (const auto* o = std::get_if<std::map<std::string, JsonPtr, std::less<>>>(&v))
            if (auto it = o->find(k); it != o->end()) return it->second.get();
        return nullptr;
    }
    [[nodiscard]] const Json* at(std::size_t i) const {
        if (const auto* a = std::get_if<std::vector<JsonPtr>>(&v)) return i < a->size() ? (*a)[i].get() : nullptr;
        return nullptr;
    }
    [[nodiscard]] std::size_t size() const {
        if (const auto* a = std::get_if<std::vector<JsonPtr>>(&v)) return a->size();
        return 0;
    }
    [[nodiscard]] double num(double def = 0) const { return std::holds_alternative<double>(v) ? std::get<double>(v) : def; }
    [[nodiscard]] std::string_view str() const { return std::holds_alternative<std::string>(v) ? std::string_view(std::get<std::string>(v)) : ""; }
    [[nodiscard]] bool boolean() const { return std::holds_alternative<bool>(v) && std::get<bool>(v); }
};
// a member's number (def when missing)
double num(const Json* j, std::string_view k, double def = 0) {
    const Json* m = j ? j->get(k) : nullptr;
    return m ? m->num(def) : def;
}

class Parser {
public:
    explicit Parser(std::string_view s) : s_(s) {}
    JsonPtr parse() {
        JsonPtr j = value();
        return ok_ ? j : nullptr;
    }

private:
    void ws() {
        while (i_ < s_.size() && (s_[i_] == ' ' || s_[i_] == '\n' || s_[i_] == '\r' || s_[i_] == '\t')) ++i_;
    }
    JsonPtr value() {
        ws();
        auto j = std::make_shared<Json>();
        if (i_ >= s_.size()) return ok_ = false, j;
        const char c = s_[i_];
        if (c == '{') {
            ++i_;
            std::map<std::string, JsonPtr, std::less<>> o;
            ws();
            if (i_ < s_.size() && s_[i_] == '}') return ++i_, j->v = std::move(o), j;
            while (ok_) {
                ws();
                std::string k = string();
                ws();
                if (i_ >= s_.size() || s_[i_] != ':') return ok_ = false, j;
                ++i_;
                o[std::move(k)] = value();
                ws();
                if (i_ < s_.size() && s_[i_] == ',') ++i_;
                else if (i_ < s_.size() && s_[i_] == '}') { ++i_; break; }
                else ok_ = false;
            }
            j->v = std::move(o);
        } else if (c == '[') {
            ++i_;
            std::vector<JsonPtr> a;
            ws();
            if (i_ < s_.size() && s_[i_] == ']') return ++i_, j->v = std::move(a), j;
            while (ok_) {
                a.push_back(value());
                ws();
                if (i_ < s_.size() && s_[i_] == ',') ++i_;
                else if (i_ < s_.size() && s_[i_] == ']') { ++i_; break; }
                else ok_ = false;
            }
            j->v = std::move(a);
        } else if (c == '"') {
            j->v = string();
        } else if (s_.substr(i_, 4) == "true") {
            i_ += 4, j->v = true;
        } else if (s_.substr(i_, 5) == "false") {
            i_ += 5, j->v = false;
        } else if (s_.substr(i_, 4) == "null") {
            i_ += 4;
        } else {
            const std::size_t b = i_;
            while (i_ < s_.size() && (std::strchr("+-.eE", s_[i_]) || (s_[i_] >= '0' && s_[i_] <= '9'))) ++i_;
            if (b == i_) return ok_ = false, j;
            j->v = std::strtod(std::string(s_.substr(b, i_ - b)).c_str(), nullptr);
        }
        return j;
    }
    std::string string() {
        std::string out;
        if (i_ >= s_.size() || s_[i_] != '"') return ok_ = false, out;
        for (++i_; i_ < s_.size() && s_[i_] != '"'; ++i_) {
            if (s_[i_] != '\\') { out += s_[i_]; continue; }
            if (++i_ >= s_.size()) break;
            switch (s_[i_]) {
                case 'n': out += '\n'; break;
                case 't': out += '\t'; break;
                case 'u': i_ += 4, out += '?'; break;  // (names only: an escaped letter is not needed exactly)
                default: out += s_[i_];
            }
        }
        ++i_;
        return out;
    }
    std::string_view s_;
    std::size_t i_ = 0;
    bool ok_ = true;
};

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

std::unique_ptr<ModelData> load_glb(const std::string& path, std::string* err) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return fail(err, "cannot open " + path), nullptr;
    const std::vector<std::uint8_t> file((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    const auto u32 = [&](std::size_t at) {
        std::uint32_t v = 0;
        if (at + 4 <= file.size()) std::memcpy(&v, file.data() + at, 4);
        return v;
    };
    if (file.size() < 20 || u32(0) != 0x46546C67u || u32(4) != 2) return fail(err, path + ": not a glTF 2 binary"), nullptr;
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
        if (jn.size() > 256) return fail(err, path + ": more than 256 joints"), nullptr;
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
    // ---- images (PNG inside the file)
    if (const Json* imgs = d.list("images"))
        for (std::size_t i = 0; i < imgs->size(); ++i) {
            SDL_Surface* s = nullptr;
            if (const Json* bv = imgs->at(i)->get("bufferView")) {
                const std::span<const std::uint8_t> bytes = d.view(int(bv->num()));
                if (SDL_Surface* raw = SDL_LoadPNG_IO(SDL_IOFromConstMem(bytes.data(), bytes.size()), true)) {
                    s = SDL_ConvertSurface(raw, SDL_PIXELFORMAT_RGBA32);
                    SDL_DestroySurface(raw);
                }
            }
            if (!s) SDL_Log("render3d: %s: image %zu is not a PNG inside the file (white instead)", path.c_str(), i);
            m->images.emplace_back(s, &SDL_DestroySurface);
        }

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
            const std::vector<float> uv = acc("TEXCOORD_0") >= 0 ? d.floats(acc("TEXCOORD_0")) : std::vector<float>{};
            const std::vector<float> col = acc("COLOR_0") >= 0 ? d.floats(acc("COLOR_0"), &cc) : std::vector<float>{};
            const std::vector<float> team = acc("_TEAM") >= 0 ? d.floats(acc("_TEAM")) : std::vector<float>{};
            const std::vector<float> glow = acc("_GLOW") >= 0 ? d.floats(acc("_GLOW")) : std::vector<float>{};
            const std::vector<std::uint32_t> jnt = skinned && acc("JOINTS_0") >= 0 ? d.uints(acc("JOINTS_0")) : std::vector<std::uint32_t>{};
            const std::vector<float> wgt = skinned && acc("WEIGHTS_0") >= 0 ? d.floats(acc("WEIGHTS_0")) : std::vector<float>{};
            const std::size_t count = pos.size() / 3;
            const Mat mt = pr->get("material") && std::size_t(pr->get("material")->num()) < mats.size() ? mats[std::size_t(pr->get("material")->num())] : Mat{};
            const auto base = std::uint32_t(m->vertices.size());
            for (std::size_t v = 0; v < count; ++v) {
                Vertex x{};
                const Vec3 p = transform_point(place_m, {pos[v * 3], pos[v * 3 + 1], pos[v * 3 + 2]});
                x.pos[0] = p.x, x.pos[1] = p.y, x.pos[2] = p.z;
                const Vec3 nn = nrm.size() >= (v + 1) * 3 ? normalize(transform_dir(place_m, {nrm[v * 3], nrm[v * 3 + 1], nrm[v * 3 + 2]})) : Vec3{0, 1, 0};
                x.nrm[0] = to_s8(nn.x), x.nrm[1] = to_s8(nn.y), x.nrm[2] = to_s8(nn.z);
                if (uv.size() >= (v + 1) * 2) x.uv[0] = uv[v * 2], x.uv[1] = uv[v * 2 + 1];
                for (int c = 0; c < 4; ++c) {
                    const float vc = cc >= 3 && col.size() >= (v + 1) * std::size_t(cc) ? (c < cc ? col[v * std::size_t(cc) + std::size_t(c)] : 1.f) : 1.f;
                    // (the vertex colour is linear in glTF; the texture is sRGB: the shader works in linear light, so the colour goes up to sRGB here)
                    const float lin = vc * mt.base[c];
                    x.col[c] = to_u8(c < 3 ? std::pow(std::clamp(lin, 0.f, 1.f), 1.f / 2.2f) : lin);
                }
                x.extra[0] = to_u8(team.size() > v ? team[v] : 0);
                x.extra[1] = to_u8(glow.size() > v ? glow[v] : mt.glow);
                if (skinned && jnt.size() >= (v + 1) * 4 && wgt.size() >= (v + 1) * 4) {
                    float sum = 0;
                    for (int k = 0; k < 4; ++k) sum += wgt[v * 4 + std::size_t(k)];
                    int left = 255;
                    for (int k = 0; k < 4; ++k) {
                        const std::uint32_t sj = jnt[v * 4 + std::size_t(k)];
                        x.joints[k] = std::uint8_t(sj < skin_map.size() ? std::max(0, skin_map[sj]) : 0);
                        const int w = k == 3 ? left : int(std::lround(wgt[v * 4 + std::size_t(k)] / std::max(sum, 1e-6f) * 255.f));
                        x.weights[k] = std::uint8_t(std::clamp(w, 0, left));
                        left -= x.weights[k];
                    }
                } else if (holder >= 0) {
                    x.joints[0] = std::uint8_t(holder), x.weights[0] = 255;
                }
                m->vertices.push_back(x);
            }
            std::vector<std::uint32_t>& run = runs[{mt.image, mt.two, mt.cut}];
            if (const Json* ix = pr->get("indices")) {
                for (const std::uint32_t i : d.uints(int(ix->num())))
                    if (i < count) run.push_back(base + i);
            } else {
                for (std::uint32_t i = 0; i < std::uint32_t(count); ++i) run.push_back(base + i);
            }
        }
    }
    for (auto& [k, idx] : runs) {
        m->parts.push_back({std::uint32_t(m->indices.size()), std::uint32_t(idx.size()), k.image < int(m->images.size()) ? k.image : -1, k.two, k.cut});
        m->indices.insert(m->indices.end(), idx.begin(), idx.end());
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
                if (interp == "CUBICSPLINE") {  // (in-tangent, value, out-tangent per key: keep the values)
                    std::vector<float> only;
                    for (std::size_t k = 0; k + 3 * std::size_t(comps) <= vals.size(); k += 3 * std::size_t(comps))
                        only.insert(only.end(), vals.begin() + std::ptrdiff_t(k + std::size_t(comps)), vals.begin() + std::ptrdiff_t(k + 2 * std::size_t(comps)));
                    vals = std::move(only);
                }
                const std::size_t want = x.path == Channel::Path::R ? 4 : 3;
                if (x.times.empty() || std::size_t(comps) != want || vals.size() < x.times.size() * want) continue;
                x.values = std::move(vals);
                c.duration = std::max(c.duration, x.times.back());
                c.channels.push_back(std::move(x));
            }
            if (!c.channels.empty()) m->clips.push_back(std::move(c));
        }
    return m;
}

}  // namespace em::r3d
