#pragma once

// Direct: finding out whether the host saved in Settings answers, without
// freezing the window. Looking up a name and waiting for a host that is not
// there both block (enet_address_set_host, enet_host_service), so the whole
// attempt runs on its own thread; the window only asks poll() each frame.
//
// This only asks. It connects as a probe (transport/ProbeHello.h: the server
// does not count it as a player), hears the host answer, and leaves. Then
// the lobby starts a new client with --direct (LobbyScreen::directArguments):
// that client joins for real, with its map, rejoin token and hero select.
// Not built for the browser.

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>

class DirectJoin {
 public:
  enum class State {
    Idle,         // nothing started
    Trying,       // looking up the name, or waiting for the host to answer
    Reached,      // the host answered
    NotFound,     // the name did not resolve
    NoAnswer,     // the name resolved, nobody answered in time
  };

  // How long to wait for an answer once the name is resolved.
  static constexpr int ANSWER_TIMEOUT_MS = 4000;

  DirectJoin() = default;
  ~DirectJoin() { cancel(); }
  DirectJoin(const DirectJoin&) = delete;
  DirectJoin& operator=(const DirectJoin&) = delete;

  // Begin an attempt (an earlier one still running is dropped: its answer is
  // ignored). Returns at once.
  void start(const std::string& host, uint16_t port,
             int timeoutMs = ANSWER_TIMEOUT_MS);
  // Stop caring about the attempt in flight. The thread finishes by itself.
  void cancel();

  State state() const;
  bool trying() const { return state() == State::Trying; }

 private:
  struct Shared {
    std::atomic<int> state{static_cast<int>(State::Idle)};
  };
  std::shared_ptr<Shared> shared_;
};
