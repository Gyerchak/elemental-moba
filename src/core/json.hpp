#pragma once
// [U-698] A small JSON reader (no outside library), shared by the .glb reader (render3d/glb.cpp) and the resource packs' manifests
// (game/packs.cpp). Values are shared nodes; objects keep their keys in a map. \u escapes become '?' (names and paths only).
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace em {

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
inline double num(const Json* j, std::string_view k, double def = 0) {
    const Json* m = j ? j->get(k) : nullptr;
    return m ? m->num(def) : def;
}

class JsonParser {
public:
    explicit JsonParser(std::string_view s) : s_(s) {}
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

// a member's text ("" when missing)
inline std::string_view str(const Json* j, std::string_view k) {
    const Json* m = j ? j->get(k) : nullptr;
    return m ? m->str() : std::string_view{};
}
[[nodiscard]] inline JsonPtr parse_json(std::string_view text) { return JsonParser(text).parse(); }

}  // namespace em
