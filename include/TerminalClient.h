#pragma once

#include <SDL2/SDL.h>

#include <chrono>
#include <cstdint>
#include <deque>
#include <functional>
#include <string>

#include "NetworkProtocol.h"

// The keyboard side of MILES' terminal (docs/design/miles-kit.md). The
// server runs the terminal; this turns presses into its key codes, sends
// them, and shows letters the server has not answered yet, so typing never
// waits for the network. No graphics: ArenaCrewHud draws view().
class TerminalClient {
 public:
  using Send = std::function<void(const std::vector<uint8_t>&)>;
  // `ready`: the local player is a living MILES in the game with no panel
  // or text field in the way.
  TerminalClient(Send send, std::function<bool()> ready);

  // KeyCapture's hooks.
  bool onKey(SDL_Keycode key, uint16_t mod, bool repeat);
  bool onRightClick();

  // The local MILES' terminal, as the server last sent it (null: none yet).
  void setServerState(const TerminalStatePacket* state) { server = state; }
  // Forget keys that got no answer (a lost connection). Every frame.
  void update();

  void setModern(bool value) { modern = value; }
  void setRightClickCancels(bool value) { rightClickCancels = value; }
  // Who is under the cursor, sent with each key.
  void setHoverAlly(uint32_t id) { hoverAllyId = id; }

  // Keys go to the terminal: it is open, or a press that opens it is on its
  // way.
  bool typing() const;
  struct View {
    std::string body;    // what he has typed, unanswered letters included
    size_t pending = 0;  // how many at the end the server has not seen
  };
  View view() const;

 private:
  struct Sent {
    uint32_t sequence;
    uint8_t key;
    std::chrono::steady_clock::time_point at;
  };
  void sendKey(uint8_t key);
  bool answered(const Sent& sent) const;

  Send send;
  std::function<bool()> ready;
  const TerminalStatePacket* server = nullptr;
  std::deque<Sent> sent;
  uint32_t sequence = 0;
  uint32_t hoverAllyId = 0;
  bool modern = false;
  bool rightClickCancels = false;
};
