// [U-103] See accounts.hpp. SHA-256 (FIPS 180-4), HMAC (RFC 2104) and PBKDF2 (RFC 8018) written out here: the build links
// no crypto library.
#include "net/accounts.hpp"

#include <bit>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>
#include <vector>

namespace em::net {

namespace {
constexpr std::uint32_t kK[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be,
    0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa,
    0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967, 0x27b70a85,
    0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3,
    0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f,
    0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
constexpr std::array<std::uint32_t, 8> kH0 = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};

void compress(std::array<std::uint32_t, 8>& h, const std::uint8_t* blk) {
    std::uint32_t w[64];
    for (int i = 0; i < 16; ++i)
        w[i] = std::uint32_t(blk[i * 4]) << 24 | std::uint32_t(blk[i * 4 + 1]) << 16 | std::uint32_t(blk[i * 4 + 2]) << 8 | blk[i * 4 + 3];
    for (int i = 16; i < 64; ++i) {
        const std::uint32_t s0 = std::rotr(w[i - 15], 7) ^ std::rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
        const std::uint32_t s1 = std::rotr(w[i - 2], 17) ^ std::rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    std::uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], k = h[7];
    for (int i = 0; i < 64; ++i) {
        const std::uint32_t t1 = k + (std::rotr(e, 6) ^ std::rotr(e, 11) ^ std::rotr(e, 25)) + ((e & f) ^ (~e & g)) + kK[i] + w[i];
        const std::uint32_t t2 = (std::rotr(a, 2) ^ std::rotr(a, 13) ^ std::rotr(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
        k = g, g = f, f = e, e = d + t1, d = c, c = b, b = a, a = t1 + t2;
    }
    h[0] += a, h[1] += b, h[2] += c, h[3] += d, h[4] += e, h[5] += f, h[6] += g, h[7] += k;
}

// SHA-256 of (a prefix already compressed into `h` over `done` bytes) + data
Key32 finish(std::array<std::uint32_t, 8> h, std::uint64_t done, std::span<const std::uint8_t> data) {
    std::size_t i = 0;
    for (; i + 64 <= data.size(); i += 64) compress(h, data.data() + i);
    std::uint8_t tail[128] = {};
    const std::size_t rest = data.size() - i;
    if (rest) std::memcpy(tail, data.data() + i, rest);
    tail[rest] = 0x80;
    const std::size_t blocks = rest + 9 > 64 ? 2 : 1;
    const std::uint64_t bits = (done + data.size()) * 8;
    for (int b = 0; b < 8; ++b) tail[blocks * 64 - 1 - std::size_t(b)] = std::uint8_t(bits >> (8 * b));
    for (std::size_t b = 0; b < blocks; ++b) compress(h, tail + b * 64);
    Key32 out{};
    for (int j = 0; j < 8; ++j)
        for (int b = 0; b < 4; ++b) out[std::size_t(j * 4 + b)] = std::uint8_t(h[std::size_t(j)] >> (24 - 8 * b));
    return out;
}

// HMAC with its key's inner / outer pad states made once (PBKDF2 runs it many times with the same key)
struct Hmac {
    std::array<std::uint32_t, 8> in = kH0, out = kH0;
    explicit Hmac(std::span<const std::uint8_t> key) {
        std::uint8_t k[64] = {};
        if (key.size() > 64) {
            const Key32 d = sha256(key);
            std::memcpy(k, d.data(), d.size());
        } else if (!key.empty()) {
            std::memcpy(k, key.data(), key.size());
        }
        std::uint8_t ip[64], op[64];
        for (int i = 0; i < 64; ++i) ip[i] = k[i] ^ 0x36, op[i] = k[i] ^ 0x5c;
        compress(in, ip), compress(out, op);
    }
    [[nodiscard]] Key32 mac(std::span<const std::uint8_t> msg) const {
        const Key32 inner = finish(in, 64, msg);
        return finish(out, 64, inner);
    }
};

std::span<const std::uint8_t> bytes(std::string_view s) { return {reinterpret_cast<const std::uint8_t*>(s.data()), s.size()}; }
}  // namespace

Key32 sha256(std::span<const std::uint8_t> data) { return finish(kH0, 0, data); }
Key32 hmac_sha256(std::span<const std::uint8_t> key, std::span<const std::uint8_t> msg) { return Hmac(key).mac(msg); }

Key32 pbkdf2_sha256(std::string_view password, std::span<const std::uint8_t> salt, std::uint32_t iterations) {
    const Hmac h(bytes(password));
    std::vector<std::uint8_t> s1(salt.begin(), salt.end());
    for (std::uint8_t b : {0, 0, 0, 1}) s1.push_back(b);  // block 1 (one 32-byte block is the whole key)
    Key32 u = h.mac(s1), t = u;
    for (std::uint32_t i = 1; i < iterations; ++i) {
        u = h.mac(u);
        for (std::size_t j = 0; j < t.size(); ++j) t[j] ^= u[j];
    }
    return t;
}

Key32 scram_client_key(std::string_view password, std::span<const std::uint8_t> salt, std::uint32_t iterations) {
    const Key32 salted = pbkdf2_sha256(password, salt, iterations);
    return hmac_sha256(salted, bytes("Client Key"));
}
Key32 scram_stored_key(const Key32& client_key) { return sha256(client_key); }

std::string scram_auth(std::string_view name, const Bytes16& cnonce, const Bytes16& snonce, const Bytes16& salt) {
    return std::string(name) + ',' + to_hex(cnonce) + ',' + to_hex(snonce) + ',' + to_hex(salt);
}

Key32 scram_proof(const Key32& client_key, std::string_view auth) {
    const Key32 sig = hmac_sha256(scram_stored_key(client_key), bytes(auth));
    Key32 p{};
    for (std::size_t i = 0; i < p.size(); ++i) p[i] = client_key[i] ^ sig[i];
    return p;
}

bool scram_check(const Key32& stored_key, std::string_view auth, const Key32& proof) {
    const Key32 sig = hmac_sha256(stored_key, bytes(auth));
    Key32 ck{};
    for (std::size_t i = 0; i < ck.size(); ++i) ck[i] = proof[i] ^ sig[i];
    const Key32 again = sha256(ck);
    std::uint8_t diff = 0;
    for (std::size_t i = 0; i < again.size(); ++i) diff |= std::uint8_t(again[i] ^ stored_key[i]);
    return diff == 0;
}

Bytes16 random16() {
    std::random_device rd;
    Bytes16 b{};
    for (std::size_t i = 0; i < b.size(); i += 4) {
        const std::uint32_t v = rd();
        for (std::size_t k = 0; k < 4; ++k) b[i + k] = std::uint8_t(v >> (8 * k));
    }
    return b;
}

std::string to_hex(std::span<const std::uint8_t> b) {
    static constexpr char kD[] = "0123456789abcdef";
    std::string s;
    for (std::uint8_t x : b) s += kD[x >> 4], s += kD[x & 15];
    return s;
}

bool from_hex(std::string_view h, std::span<std::uint8_t> out) {
    if (h.size() != out.size() * 2) return false;
    auto nib = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; };
    for (std::size_t i = 0; i < out.size(); ++i) {
        const int a = nib(h[i * 2]), b = nib(h[i * 2 + 1]);
        if (a < 0 || b < 0) return false;
        out[i] = std::uint8_t(a << 4 | b);
    }
    return true;
}

// ---------------------------------------------------------------- the file: name|salt|iterations|stored key|secret
void Accounts::load(const std::string& path) {
    path_ = path;
    a_.clear();
    std::ifstream in(path);
    std::string line;
    while (std::getline(in, line)) {
        std::vector<std::string> f;
        std::stringstream ss(line);
        for (std::string x; std::getline(ss, x, '|');) f.push_back(x);
        if (f.size() != 5 || f[0].empty() || f[0][0] == '#') continue;
        Account a;
        a.iterations = std::uint32_t(std::strtoul(f[2].c_str(), nullptr, 10));
        a.secret = std::strtoull(f[4].c_str(), nullptr, 10);
        if (from_hex(f[1], a.salt) && from_hex(f[3], a.stored) && a.iterations > 0) a_[f[0]] = a;
    }
}

void Accounts::save() const {
    if (path_.empty()) return;
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(path_).parent_path(), ec);
    {
        std::ofstream out(path_ + ".tmp");  // (temp file + rename, like the ranking: a crash never loses the accounts)
        out << "# [U-103] name|salt|PBKDF2 rounds|SHA-256(HMAC(PBKDF2(password), \"Client Key\"))|player secret — never a password\n";
        for (const auto& [n, a] : a_) out << n << '|' << to_hex(a.salt) << '|' << a.iterations << '|' << to_hex(a.stored) << '|' << a.secret << '\n';
    }
    std::filesystem::permissions(path_ + ".tmp", std::filesystem::perms::owner_read | std::filesystem::perms::owner_write, ec);  // (only the server's user reads it)
    std::filesystem::rename(path_ + ".tmp", path_, ec);
}

const Account* Accounts::find(const std::string& name) const {
    const auto it = a_.find(name);
    return it == a_.end() ? nullptr : &it->second;
}

bool Accounts::add(const std::string& name, const Account& a) {
    if (!a_.try_emplace(name, a).second) return false;
    save();
    return true;
}

}  // namespace em::net
