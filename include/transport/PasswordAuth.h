#pragma once

// The host password (card "Optional password for a hosted server").
//
// What goes over the wire, before the server accepts a connection (all of it
// on ENet channel 0, first byte below PacketType's range so nothing else can
// be mistaken for it):
//
//   server -> peer  CHALLENGE  [0xA1][salt 16][nonce 32]   (locked server)
//   server -> probe OPEN       [0xA0]                      (open server, probes only)
//   peer -> server  RESPONSE   [0xA2][mac 32]
//   server -> peer  OK         [0xA3]
//   server -> peer  REFUSED    [0xA4][reason 1]
//
// The salt is chosen once when the server starts; the nonce is fresh per
// connection and used for one answer only. Both sides derive
//   key = Argon2id(password, salt)        (crypto_pwhash, interactive limits)
// and the answer is
//   mac = crypto_auth(CONTEXT || salt || nonce, key)
// The password never travels; an answer recorded on one connection fails on
// the next, because the nonce differs.
//
// Known limits (docs/design/DECISIONS.md): someone who records an exchange
// can still guess passwords offline (Argon2 makes each guess slow); the
// server does not prove itself to the client; the game traffic after this is
// not encrypted. Tailscale stays the recommended way to host.
//
// Argon2 takes a noticeable time (about 0.1 to 0.5 s and 64 MB): the server
// derives its key once at start, the client does it on a worker thread.
// Not built for the browser.

#include <cstdint>
#include <string>
#include <vector>

namespace PasswordAuth {

constexpr uint8_t OPEN = 0xA0;
constexpr uint8_t CHALLENGE = 0xA1;
constexpr uint8_t RESPONSE = 0xA2;
constexpr uint8_t OK = 0xA3;
constexpr uint8_t REFUSED = 0xA4;

constexpr size_t SALT_SIZE = 16;
constexpr size_t NONCE_SIZE = 32;
constexpr size_t KEY_SIZE = 32;
constexpr size_t MAC_SIZE = 32;
constexpr size_t CHALLENGE_SIZE = 1 + SALT_SIZE + NONCE_SIZE;
constexpr size_t RESPONSE_SIZE = 1 + MAC_SIZE;
constexpr size_t REFUSED_SIZE = 2;
// The most a server reads from a peer it has not accepted.
constexpr size_t MAX_BEFORE_ACCEPT = 64;

// Why a connection was refused (REFUSED's second byte).
enum class Refusal : uint8_t { WrongPassword = 1, TooManyTries = 2 };

// What a client learned about the server's password.
enum class Problem { None, NeedsPassword, WrongPassword, TooManyTries };

// The longest password the host or a player may use, in bytes.
constexpr size_t MAX_PASSWORD = 128;

struct Challenge {
  uint8_t salt[SALT_SIZE];
  uint8_t nonce[NONCE_SIZE];
};

// Starts libsodium. False if it cannot (then nothing here works).
bool init();

// Argon2id of the password and salt. Slow: not on a frame loop.
bool deriveKey(const std::string& password, const uint8_t* salt,
               uint8_t* keyOut);
// The MAC a peer answers with, and the server's check of it.
void answer(const uint8_t* key, const Challenge& c, uint8_t* macOut);
bool verify(const uint8_t* key, const Challenge& c, const uint8_t* mac);

// Fills salt and nonce from the system's random source.
void randomBytes(uint8_t* out, size_t n);
// Overwrites memory the compiler must not skip (for passwords and keys).
void wipe(void* p, size_t n);
void wipe(std::string& s);

std::vector<uint8_t> makeChallenge(const Challenge& c);
bool parseChallenge(const uint8_t* data, size_t len, Challenge& out);
std::vector<uint8_t> makeResponse(const uint8_t* mac);
std::vector<uint8_t> makeRefused(Refusal why);

// The whole client side of one challenge: derive, answer. Blocks while
// deriving. `cachedSalt`/`cachedKey` (KEY_SIZE) may hold the last key: when
// the salt matches it is reused, so a reconnect to the same server is
// instant. False if the password is empty or sodium fails.
bool respond(const std::string& password, const Challenge& c,
             uint8_t* cachedSalt, bool& haveCache, uint8_t* cachedKey,
             std::vector<uint8_t>& responseOut);

// The server's password from the environment (GAMBIT_SERVER_PASSWORD) or a
// file (--password-file), never from a command-line value. `file` is empty
// when not given. With neither: ok, `locked` false. A set-but-empty value,
// both set, an unreadable file or a password over MAX_PASSWORD is not ok,
// and `error` says why (without the password).
struct HostPassword {
  bool ok = true;
  bool locked = false;
  std::string password;
  std::string error;
};
HostPassword readHostPassword(const std::string& file);

// The password a joining client was handed by the lobby that started it, in
// GAMBIT_JOIN_PASSWORD. Read once and removed from the environment.
std::string takeJoinPassword();

}  // namespace PasswordAuth
