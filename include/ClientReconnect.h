#pragma once

#include <chrono>
#include <cstdint>
#include <functional>
#include <string>

#include "NetworkClient.h"

inline int64_t steadyMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

// When to try again after a lost connection, and when to stop. Pure: time is
// passed in, so a test never sleeps.
//
// The first try comes FIRST_DELAY_MS after the loss; each failed try doubles
// the wait up to MAX_DELAY_MS; after MAX_ATTEMPTS failed tries it gives up
// and waits for the player (retry() starts it again).
class ReconnectPolicy {
 public:
  static constexpr int MAX_ATTEMPTS = 8;
  static constexpr int64_t FIRST_DELAY_MS = 1000;
  static constexpr int64_t MAX_DELAY_MS = 8000;

  enum class State { Connected, Waiting, GaveUp };

  // The connection dropped at nowMs.
  void onLost(int64_t nowMs) {
    state_ = State::Waiting;
    attempts_ = 0;
    lostAt_ = nowMs;
    nextAt_ = nowMs + FIRST_DELAY_MS;
  }
  // Waiting, and the wait is over: make a try now.
  bool shouldTry(int64_t nowMs) const {
    return state_ == State::Waiting && nowMs >= nextAt_;
  }
  // A try failed at nowMs: wait longer, or give up.
  void onAttemptFailed(int64_t nowMs) {
    if (state_ != State::Waiting) return;
    attempts_++;
    if (attempts_ >= MAX_ATTEMPTS) {
      state_ = State::GaveUp;
      return;
    }
    int64_t delay = FIRST_DELAY_MS;
    for (int i = 0; i < attempts_ && delay < MAX_DELAY_MS; ++i) delay *= 2;
    nextAt_ = nowMs + (delay < MAX_DELAY_MS ? delay : MAX_DELAY_MS);
  }
  void onConnected() {
    state_ = State::Connected;
    attempts_ = 0;
  }
  // The player asked to try again after it gave up: a fresh run of tries,
  // the first at once. The time of the loss is kept.
  void retry(int64_t nowMs) {
    state_ = State::Waiting;
    attempts_ = 0;
    nextAt_ = nowMs;
  }

  State state() const { return state_; }
  int attempts() const { return attempts_; }  // tries that failed so far
  int64_t lostAt() const { return lostAt_; }
  int64_t msUntilNext(int64_t nowMs) const {
    return nextAt_ > nowMs ? nextAt_ - nowMs : 0;
  }

 private:
  State state_ = State::Connected;
  int attempts_ = 0;
  int64_t lostAt_ = 0;
  int64_t nextAt_ = 0;
};

// Keeps a running network client connected. When the connection drops it
// says so (phase()), tries again by itself on the ReconnectPolicy's
// schedule, and on success replays the rejoin handshake: the player lands on
// their own hero if the server still holds it (ServerGameState holds it for
// five minutes while a CPU plays it). Stale client state is cleared through
// onReset before the new session's packets are published.
class ClientReconnect {
 public:
  enum class Phase { Online, Retrying, GaveUp };

  struct Settings {
    std::string host;
    uint16_t port = 0;
    // Each wait inside one try (connect, map, answer). Short, so the window
    // does not hang for long on a dead server.
    int waitMs = 1500;
    // A server may not have noticed the old connection is gone for this
    // long after the loss (the transport's own timeout). Until then, a
    // fresh welcome (not a rejoin) from a client that was in a run is not
    // believed: the try is dropped and made again later, so the player is
    // not given a second hero while the first is still tied to the dead
    // connection.
    int64_t patienceMs = 35000;
  };

  // `token` is the one this session was dealt (the launch handshake). It is
  // kept in memory and written out through saveToken, never read back from
  // the file: a file shared by two clients on one machine must not let one
  // take the other's hero.
  ClientReconnect(NetworkClient& client, Settings settings, uint64_t token,
                  std::function<void(uint64_t)> saveToken);

  // Whether the player was in a run when the connection dropped (so a
  // rejoin is expected). Without it, any answer is accepted.
  std::function<bool()> expectRejoin;
  // Clear everything the old session left on the client (prediction,
  // interpolation, remote players, effects, UI).
  std::function<void()> onReset;
  // Connected again, after onReset. rejoined: back on hero heroId.
  std::function<void(bool rejoined, uint32_t heroId, uint8_t characterId)> onBack;

  // Call every update with a steady clock in ms.
  void tick(int64_t nowMs);
  // After GaveUp: try again.
  void retry(int64_t nowMs) {
    if (phase_ != Phase::GaveUp) return;
    policy_.retry(nowMs);
    phase_ = Phase::Retrying;
  }

  Phase phase() const { return phase_; }
  // A try is out, waiting for the server to answer.
  bool trying() const { return connecting_; }
  int attempt() const { return policy_.attempts() + 1; }  // the try to come
  int maxAttempts() const { return ReconnectPolicy::MAX_ATTEMPTS; }
  int64_t msUntilNext(int64_t nowMs) const {
    return policy_.msUntilNext(nowMs);
  }

 private:
  NetworkClient& client_;
  Settings settings_;
  uint64_t token_ = 0;
  std::function<void(uint64_t)> saveToken_;
  ReconnectPolicy policy_;
  Phase phase_ = Phase::Online;
  bool connecting_ = false;  // a try waits for the server to answer
  void failed(int64_t nowMs);
};
