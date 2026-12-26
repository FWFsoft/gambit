#include "transport/PasswordAuth.h"

#include <sodium.h>

#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace PasswordAuth {

namespace {
// Fixed, so an answer for another purpose or version is not an answer here.
constexpr char CONTEXT[] = "gambit-host-password-v1";
}  // namespace

bool init() { return sodium_init() >= 0; }

bool deriveKey(const std::string& password, const uint8_t* salt,
               uint8_t* keyOut) {
  if (!init() || password.empty()) return false;
  return crypto_pwhash(keyOut, KEY_SIZE, password.data(), password.size(),
                       salt, crypto_pwhash_OPSLIMIT_INTERACTIVE,
                       crypto_pwhash_MEMLIMIT_INTERACTIVE,
                       crypto_pwhash_ALG_ARGON2ID13) == 0;
}

static std::vector<uint8_t> signedBytes(const Challenge& c) {
  std::vector<uint8_t> m(CONTEXT, CONTEXT + sizeof(CONTEXT) - 1);
  m.insert(m.end(), c.salt, c.salt + SALT_SIZE);
  m.insert(m.end(), c.nonce, c.nonce + NONCE_SIZE);
  return m;
}

void answer(const uint8_t* key, const Challenge& c, uint8_t* macOut) {
  const std::vector<uint8_t> m = signedBytes(c);
  crypto_auth(macOut, m.data(), m.size(), key);
}

bool verify(const uint8_t* key, const Challenge& c, const uint8_t* mac) {
  const std::vector<uint8_t> m = signedBytes(c);
  return crypto_auth_verify(mac, m.data(), m.size(), key) == 0;
}

void randomBytes(uint8_t* out, size_t n) {
  init();
  randombytes_buf(out, n);
}

void wipe(void* p, size_t n) { sodium_memzero(p, n); }
void wipe(std::string& s) {
  if (!s.empty()) sodium_memzero(&s[0], s.size());
  s.clear();
}

std::vector<uint8_t> makeChallenge(const Challenge& c) {
  std::vector<uint8_t> out;
  out.push_back(CHALLENGE);
  out.insert(out.end(), c.salt, c.salt + SALT_SIZE);
  out.insert(out.end(), c.nonce, c.nonce + NONCE_SIZE);
  return out;
}

bool parseChallenge(const uint8_t* data, size_t len, Challenge& out) {
  if (len != CHALLENGE_SIZE || data[0] != CHALLENGE) return false;
  std::memcpy(out.salt, data + 1, SALT_SIZE);
  std::memcpy(out.nonce, data + 1 + SALT_SIZE, NONCE_SIZE);
  return true;
}

std::vector<uint8_t> makeResponse(const uint8_t* mac) {
  std::vector<uint8_t> out;
  out.push_back(RESPONSE);
  out.insert(out.end(), mac, mac + MAC_SIZE);
  return out;
}

std::vector<uint8_t> makeRefused(Refusal why) {
  return {REFUSED, static_cast<uint8_t>(why)};
}

bool respond(const std::string& password, const Challenge& c,
             uint8_t* cachedSalt, bool& haveCache, uint8_t* cachedKey,
             std::vector<uint8_t>& responseOut) {
  if (password.empty() || !init()) return false;
  if (!haveCache || std::memcmp(cachedSalt, c.salt, SALT_SIZE) != 0) {
    if (!deriveKey(password, c.salt, cachedKey)) return false;
    std::memcpy(cachedSalt, c.salt, SALT_SIZE);
    haveCache = true;
  }
  uint8_t mac[MAC_SIZE];
  answer(cachedKey, c, mac);
  responseOut = makeResponse(mac);
  return true;
}

HostPassword readHostPassword(const std::string& file) {
  HostPassword out;
  const char* env = std::getenv("GAMBIT_SERVER_PASSWORD");
  const bool haveEnv = env != nullptr;
  const bool haveFile = !file.empty();
  if (haveEnv && haveFile) {
    out.ok = false;
    out.error =
        "GAMBIT_SERVER_PASSWORD and --password-file are both set: use one";
    return out;
  }
  if (haveEnv) {
    out.password = env;
#ifndef _WIN32
    unsetenv("GAMBIT_SERVER_PASSWORD");
#else
    SetEnvironmentVariableA("GAMBIT_SERVER_PASSWORD", nullptr);
#endif
    if (out.password.empty()) {
      out.ok = false;
      out.error = "GAMBIT_SERVER_PASSWORD is set but empty";
      return out;
    }
  } else if (haveFile) {
    std::ifstream in(file, std::ios::binary);
    if (!in) {
      out.ok = false;
      out.error = "cannot read the password file " + file;
      return out;
    }
    out.password.assign(std::istreambuf_iterator<char>(in),
                        std::istreambuf_iterator<char>());
    // One line: the newline an editor adds is not part of the password.
    if (!out.password.empty() && out.password.back() == '\n')
      out.password.pop_back();
    if (!out.password.empty() && out.password.back() == '\r')
      out.password.pop_back();
    if (out.password.empty()) {
      out.ok = false;
      out.error = "the password file " + file + " is empty";
      return out;
    }
  } else {
    return out;  // no password: an open server, as before
  }
  if (out.password.size() > MAX_PASSWORD) {
    wipe(out.password);
    out.ok = false;
    out.error = "the password is longer than " +
                std::to_string(MAX_PASSWORD) + " bytes";
    return out;
  }
  out.locked = true;
  return out;
}

std::string takeJoinPassword() {
  std::string out;
#ifdef _WIN32
  wchar_t buf[512];
  const DWORD n = GetEnvironmentVariableW(L"GAMBIT_JOIN_PASSWORD", buf, 512);
  if (n > 0 && n < 512) {
    const int bytes = WideCharToMultiByte(CP_UTF8, 0, buf, -1, nullptr, 0,
                                          nullptr, nullptr);
    if (bytes > 1) {
      out.resize(static_cast<size_t>(bytes));
      WideCharToMultiByte(CP_UTF8, 0, buf, -1, out.data(), bytes, nullptr,
                          nullptr);
      out.resize(static_cast<size_t>(bytes) - 1);
    }
  }
  SetEnvironmentVariableW(L"GAMBIT_JOIN_PASSWORD", nullptr);
#else
  if (const char* env = std::getenv("GAMBIT_JOIN_PASSWORD")) out = env;
  unsetenv("GAMBIT_JOIN_PASSWORD");
#endif
  if (out.size() > MAX_PASSWORD) wipe(out);
  return out;
}

}  // namespace PasswordAuth
