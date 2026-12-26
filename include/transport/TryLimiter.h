#pragma once

// Slows down repeated wrong passwords from one address. The first FREE_TRIES
// misses cost nothing (a typo); after that the address is refused outright
// for 1 s, then 2 s, 4 s ... up to 60 s. A right answer clears it. Time is
// passed in, so a test never sleeps. Addresses are ENet's 32-bit hosts.

#include <algorithm>
#include <cstdint>
#include <unordered_map>

class TryLimiter {
 public:
  static constexpr int FREE_TRIES = 3;
  static constexpr int64_t FIRST_BLOCK_MS = 1000;
  static constexpr int64_t MAX_BLOCK_MS = 60000;
  static constexpr int64_t FORGET_MS = 10 * 60 * 1000;

  bool blocked(uint32_t address, int64_t nowMs) const {
    const auto it = entries_.find(address);
    return it != entries_.end() && nowMs < it->second.blockedUntil;
  }

  void failed(uint32_t address, int64_t nowMs) {
    // Old entries go, so the table cannot grow without end.
    for (auto it = entries_.begin(); it != entries_.end();) {
      if (nowMs - it->second.lastAt > FORGET_MS) {
        it = entries_.erase(it);
      } else {
        ++it;
      }
    }
    Entry& e = entries_[address];
    e.fails++;
    e.lastAt = nowMs;
    if (e.fails >= FREE_TRIES) {
      const int shift = std::min(e.fails - FREE_TRIES, 16);
      e.blockedUntil =
          nowMs + std::min(FIRST_BLOCK_MS << shift, MAX_BLOCK_MS);
    }
  }

  void succeeded(uint32_t address) { entries_.erase(address); }

 private:
  struct Entry {
    int fails = 0;
    int64_t blockedUntil = 0;
    int64_t lastAt = 0;
  };
  std::unordered_map<uint32_t, Entry> entries_;
};
