#pragma once

// The host address a player types into Settings: an IPv4 address (a
// Tailscale one looks like 100.64.0.10) or a host name (a Tailscale MagicDNS
// name such as my-host), with an optional :port. Pure text work, no network:
// checking that the text is well formed never touches DNS.

#include <cstdint>
#include <string>

namespace HostAddress {

constexpr uint16_t DEFAULT_PORT = 1234;  // Config::Network::PORT
constexpr size_t MAX_LENGTH = 253 + 6;   // longest host name, ":65535"

struct Parsed {
  bool ok = false;
  std::string host;  // trimmed, no port
  uint16_t port = DEFAULT_PORT;
  bool empty = false;  // nothing typed: not an error, there is no host
};

inline std::string trim(const std::string& text) {
  const char* space = " \t\r\n";
  const size_t a = text.find_first_not_of(space);
  if (a == std::string::npos) return "";
  const size_t b = text.find_last_not_of(space);
  return text.substr(a, b - a + 1);
}

namespace detail {

inline bool allDigits(const std::string& s) {
  return !s.empty() && s.find_first_not_of("0123456789") == std::string::npos;
}

// Four dot-separated numbers, each 0..255.
inline bool isIPv4(const std::string& s) {
  int parts = 0;
  size_t start = 0;
  while (true) {
    const size_t dot = s.find('.', start);
    const std::string part = s.substr(
        start, dot == std::string::npos ? std::string::npos : dot - start);
    if (!allDigits(part) || part.size() > 3 || std::stoi(part) > 255) {
      return false;
    }
    parts++;
    if (dot == std::string::npos) break;
    start = dot + 1;
  }
  return parts == 4;
}

// Labels of letters, digits and hyphens, 1..63 long, not starting or ending
// with a hyphen; 253 in all.
inline bool isHostName(const std::string& s) {
  if (s.empty() || s.size() > 253) return false;
  size_t start = 0;
  while (true) {
    const size_t dot = s.find('.', start);
    const size_t end = dot == std::string::npos ? s.size() : dot;
    const size_t len = end - start;
    if (len == 0 || len > 63) return false;
    if (s[start] == '-' || s[end - 1] == '-') return false;
    for (size_t i = start; i < end; i++) {
      const char c = s[i];
      const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                      (c >= '0' && c <= '9') || c == '-';
      if (!ok) return false;
    }
    if (dot == std::string::npos) break;
    start = dot + 1;
  }
  return true;
}

}  // namespace detail

// Reads what a player typed. Spaces around it are dropped. Empty is "no
// host" (ok = false, empty = true). Anything that is not an IPv4 address or
// a host name, with an optional :port in 1..65535, is rejected: URLs, IPv6,
// spaces inside, a port that is not a number.
inline Parsed parse(const std::string& typed) {
  Parsed out;
  const std::string text = trim(typed);
  if (text.empty()) {
    out.empty = true;
    return out;
  }
  if (text.size() > MAX_LENGTH) return out;

  std::string host = text;
  const size_t colon = text.find(':');
  if (colon != std::string::npos) {
    if (text.find(':', colon + 1) != std::string::npos) return out;  // IPv6
    host = text.substr(0, colon);
    const std::string port = text.substr(colon + 1);
    if (!detail::allDigits(port) || port.size() > 5) return out;
    const int p = std::stoi(port);
    if (p < 1 || p > 65535) return out;
    out.port = static_cast<uint16_t>(p);
  }
  // One trailing dot is a fully qualified name.
  if (host.size() > 1 && host.back() == '.') host.pop_back();

  // Digits and dots only: it must be a real IPv4 address (1.2.3 is not a
  // host name anybody means).
  const bool numeric = host.find_first_not_of("0123456789.") == std::string::npos;
  if (numeric ? !detail::isIPv4(host) : !detail::isHostName(host)) return out;

  out.host = host;
  out.ok = true;
  return out;
}

// The text for a message: "host" or "host:port" when the port is not the
// default.
inline std::string display(const Parsed& p) {
  return p.port == DEFAULT_PORT ? p.host : p.host + ":" + std::to_string(p.port);
}

}  // namespace HostAddress
