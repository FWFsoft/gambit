// The Settings host address: what is accepted (IPv4, host names such as a
// Tailscale MagicDNS name, an optional :port) and what is turned away. No
// network: parsing never looks a name up.
#undef NDEBUG
#include <cassert>
#include <iostream>
#include <string>

#include "HostAddress.h"

using HostAddress::parse;

namespace {

void accepts(const std::string& text, const std::string& host,
             uint16_t port = HostAddress::DEFAULT_PORT) {
  const auto p = parse(text);
  if (!p.ok || p.host != host || p.port != port) {
    std::cerr << "should accept \"" << text << "\" as " << host << ":" << port
              << "\n";
    assert(false);
  }
}

void rejects(const std::string& text) {
  const auto p = parse(text);
  if (p.ok) {
    std::cerr << "should reject \"" << text << "\"\n";
    assert(false);
  }
  assert(!p.empty);
}

void testAccepted() {
  accepts("100.64.0.10", "100.64.0.10");
  accepts("192.168.1.20", "192.168.1.20");
  accepts("0.0.0.0", "0.0.0.0");
  accepts("255.255.255.255", "255.255.255.255");
  accepts("my-host", "my-host");
  accepts("My-Host", "My-Host");
  accepts("my-host.example-tailnet.ts.net", "my-host.example-tailnet.ts.net");
  accepts("my-host.example-tailnet.ts.net.", "my-host.example-tailnet.ts.net");
  accepts("host2", "host2");
  accepts("2fast", "2fast");
}

void testPort() {
  accepts("100.64.0.10:1235", "100.64.0.10", 1235);
  accepts("my-host:1", "my-host", 1);
  accepts("my-host:65535", "my-host", 65535);
  rejects("my-host:0");
  rejects("my-host:65536");
  rejects("my-host:");
  rejects("my-host:abc");
  rejects("my-host:12x");
  rejects("my-host:-1");
  rejects("my-host:123456");
  rejects(":1234");
}

void testSpacesTrimmed() {
  accepts("  100.64.0.10  ", "100.64.0.10");
  accepts("\tmy-host\n", "my-host");
  accepts(" my-host:1235 ", "my-host", 1235);
  rejects("my host");
  rejects("100.64.0.10 1234");
  rejects("my-host :1234");
}

void testEmptyIsNotAnError() {
  for (const char* blank : {"", "   ", "\t\n"}) {
    const auto p = parse(blank);
    assert(!p.ok && p.empty);
  }
}

void testJunk() {
  rejects("http://my-host");
  rejects("my-host/path");
  rejects("udp://100.64.0.10:1234");
  rejects("user@my-host");
  rejects("my_host");           // underscore is not a host name character
  rejects("-host");
  rejects("host-");
  rejects("my..host");
  rejects(".host");
  rejects("host,name");
  rejects("::1");               // IPv6 is not supported
  rejects("fe80::1");
  rejects("[::1]:1234");
  rejects("256.1.1.1");
  rejects("1.2.3");             // looks like an address, is not one
  rejects("1.2.3.4.5");
  rejects("1.2.3.04567");
  rejects("1..2.3");
  rejects("a\xC3\xA9");         // non-ASCII
  rejects(std::string("my-host\0x", 9));
  rejects(std::string(64, 'a'));                       // label too long
  rejects(std::string(300, 'a') + ".com");             // name too long
  rejects(std::string(HostAddress::MAX_LENGTH + 1, 'a'));
}

void testDisplay() {
  assert(HostAddress::display(parse("my-host")) == "my-host");
  assert(HostAddress::display(parse("my-host:1234")) == "my-host");
  assert(HostAddress::display(parse("my-host:1235")) == "my-host:1235");
  assert(HostAddress::trim("  x \n") == "x");
  assert(HostAddress::trim("   ") == "");
}

}  // namespace

int main() {
  testAccepted();
  testPort();
  testSpacesTrimmed();
  testEmptyIsNotAnError();
  testJunk();
  testDisplay();
  std::cout << "test_host_address: all passed\n";
  return 0;
}
