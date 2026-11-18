#pragma once
// [U-103] Registered nicknames on a server (ServerConfig::registration), saved per server in server_data/accounts_<port>.txt.
// The password never travels and is never stored: the login works like SCRAM-SHA-256 (RFC 5802 / 7677):
//   salted  = PBKDF2-HMAC-SHA256(password, salt, iterations)   (slow: done by the client)
//   client  = HMAC(salted, "Client Key"),  stored = SHA-256(client)   (the server keeps only salt, iterations, stored)
//   log in: the server sends salt, iterations and a fresh nonce; the client answers proof = client XOR HMAC(stored, auth),
//           the server checks SHA-256(proof XOR HMAC(stored, auth)) == stored. auth = name, both nonces and the salt,
//           so a proof seen on the network is worthless for the next login.
// The client may remember `client` (never the password) to log in again without typing it.
// A registered name belongs to its account: the account's player secret (ranking.hpp) counts on every computer it logs in from.
#include <array>
#include <cstdint>
#include <map>
#include <span>
#include <string>
#include <string_view>

namespace em::net {

using Key32 = std::array<std::uint8_t, 32>;
using Bytes16 = std::array<std::uint8_t, 16>;

inline constexpr std::uint32_t kAccountIterations = 120'000;  // PBKDF2 rounds of a new account (old accounts keep theirs)

[[nodiscard]] Key32 sha256(std::span<const std::uint8_t> data);
[[nodiscard]] Key32 hmac_sha256(std::span<const std::uint8_t> key, std::span<const std::uint8_t> msg);
[[nodiscard]] Key32 pbkdf2_sha256(std::string_view password, std::span<const std::uint8_t> salt, std::uint32_t iterations);
// SCRAM pieces (see above)
[[nodiscard]] Key32 scram_client_key(std::string_view password, std::span<const std::uint8_t> salt, std::uint32_t iterations);
[[nodiscard]] Key32 scram_stored_key(const Key32& client_key);
[[nodiscard]] std::string scram_auth(std::string_view name, const Bytes16& cnonce, const Bytes16& snonce, const Bytes16& salt);
[[nodiscard]] Key32 scram_proof(const Key32& client_key, std::string_view auth);
[[nodiscard]] bool scram_check(const Key32& stored_key, std::string_view auth, const Key32& proof);  // constant time
[[nodiscard]] Bytes16 random16();  // salts and nonces (std::random_device)
[[nodiscard]] std::string to_hex(std::span<const std::uint8_t> b);
bool from_hex(std::string_view h, std::span<std::uint8_t> out);  // false: not exactly that many hex bytes

struct Account {
    Bytes16 salt{};
    std::uint32_t iterations = kAccountIterations;
    Key32 stored{};
    std::uint64_t secret = 0;  // the player secret of the computer that registered it: the account's identity for the ranking
};

class Accounts {
public:
    void load(const std::string& path);
    void save() const;
    [[nodiscard]] const Account* find(const std::string& name) const;
    bool add(const std::string& name, const Account& a);  // false: the name is taken
    [[nodiscard]] std::size_t size() const { return a_.size(); }

private:
    std::string path_;
    std::map<std::string, Account> a_;
};

}  // namespace em::net
