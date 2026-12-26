#include "TerminalClient.h"

#include <cassert>

#include "MilesTerminal.h"

using namespace MilesTerm;

namespace {
// A key with no answer in this long is lost with its connection.
constexpr auto LOST_AFTER = std::chrono::seconds(3);

uint8_t slotKeyWithShift(char letter) {
  switch (letter) {
    case 'q':
      return SLOT_KEY + 5;
    case 'w':
      return SLOT_KEY + 6;
    case 'e':
      return SLOT_KEY + 7;
    case 'r':
      return SLOT_KEY + 12;
    case 'd':
      return SLOT_KEY + 13;
    case 'f':
      return SLOT_KEY + 14;
    default:
      return 0;
  }
}
}  // namespace

TerminalClient::TerminalClient(Send send, std::function<bool()> ready)
    : send(std::move(send)), ready(std::move(ready)) {
  assert(this->send && this->ready);
}

bool TerminalClient::answered(const Sent& s) const {
  // Sequences only go up; the difference copes with wrapping.
  return server && static_cast<int32_t>(server->ackSequence - s.sequence) >= 0;
}

void TerminalClient::update() {
  const auto now = std::chrono::steady_clock::now();
  while (!sent.empty() &&
         (answered(sent.front()) || now - sent.front().at > LOST_AFTER)) {
    sent.pop_front();
  }
}

void TerminalClient::sendKey(uint8_t key) {
  assert(validKey(key));
  // Stay past whatever the server last answered (a rejoined hero, or one a
  // pilot typed for meanwhile).
  if (server && static_cast<int32_t>(server->ackSequence - sequence) > 0) {
    sequence = server->ackSequence;
  }
  TerminalKeyPacket packet;
  packet.key = key;
  packet.walkKeys = modern ? 1 : 0;
  packet.sequence = ++sequence;
  packet.hoverAllyId = hoverAllyId;
  sent.push_back({packet.sequence, key, std::chrono::steady_clock::now()});
  send(serialize(packet));
}

bool TerminalClient::typing() const {
  if (!ready()) return false;
  bool open = server && server->open != 0;
  const bool searching = open && server->searching != 0;
  for (const Sent& s : sent) {
    if (answered(s)) continue;
    if (s.key == KEY_ESCAPE && !searching) {
      open = false;
    } else if (s.key >= SLOT_KEY && letterForSlotKey(s.key) != 0) {
      open = true;
    }
  }
  return open;
}

TerminalClient::View TerminalClient::view() const {
  View out;
  bool open = server && server->open != 0;
  if (open) out.body = server->body;
  if (open && server->searching != 0) return out;
  for (const Sent& s : sent) {
    if (answered(s)) continue;
    if (s.key == KEY_ENTER || s.key == KEY_UP || s.key == KEY_SEARCH ||
        s.key == KEY_TAB) {
      break;  // only the server knows what the line is after this
    }
    if (s.key == KEY_ESCAPE) {
      out = View{};
    } else if (s.key == KEY_BACKSPACE) {
      if (!out.body.empty()) out.body.pop_back();
      if (out.pending > 0) out.pending--;
    } else if (s.key < SLOT_KEY && out.body.size() < MAX_BODY) {
      out.body += static_cast<char>(s.key);
      out.pending++;
    }
  }
  return out;
}

bool TerminalClient::onRightClick() {
  if (typing()) {
    if (rightClickCancels) sendKey(KEY_ESCAPE);
    return true;
  }
  if (modern && ready()) {
    sendKey(SLOT_KEY + 2);  // modern controls: the W ability is on RMB
    return true;
  }
  return false;
}

bool TerminalClient::onKey(SDL_Keycode key, uint16_t mod, bool repeat) {
  if (!ready()) return false;
  const bool shift = (mod & KMOD_SHIFT) != 0;
  const bool command = (mod & (KMOD_CTRL | KMOD_GUI | KMOD_ALT)) != 0;
  const char letter =
      key >= SDLK_a && key <= SDLK_z ? static_cast<char>(key) : '\0';

  if (!typing()) {
    if (command || repeat || letter == 0) return false;
    if (modern && (letter == 'w' || letter == 'd')) return false;
    const uint8_t code =
        shift ? slotKeyWithShift(letter) : slotKeyForLetter(letter);
    if (code == 0) return false;
    sendKey(code);
    return true;
  }

  // Function keys and the modifiers themselves still do what they do.
  if ((key >= SDLK_F1 && key <= SDLK_F12) || key == SDLK_LSHIFT ||
      key == SDLK_RSHIFT || key == SDLK_LCTRL || key == SDLK_RCTRL ||
      key == SDLK_LALT || key == SDLK_RALT || key == SDLK_LGUI ||
      key == SDLK_RGUI) {
    return false;
  }
  if (command) {
    if (letter == 'r' && (mod & KMOD_CTRL) != 0 && !repeat) sendKey(KEY_SEARCH);
    return true;
  }
  // A held key counts once; only deleting repeats.
  if (repeat && key != SDLK_BACKSPACE) return true;
  uint8_t code = 0;
  if (letter != 0) {
    code = shift ? slotKeyWithShift(letter) : 0;
    if (code == 0) code = static_cast<uint8_t>(letter);
  } else if (key >= SDLK_0 && key <= SDLK_9 && !shift) {
    code = static_cast<uint8_t>(key);
  } else {
    switch (key) {
      case SDLK_SPACE:
        code = ' ';
        break;
      case SDLK_MINUS:
      case SDLK_KP_MINUS:
        code = '-';
        break;
      case SDLK_BACKSLASH:
        code = '|';
        break;
      case SDLK_SLASH:
        code = KEY_SEARCH;
        break;
      case SDLK_RETURN:
      case SDLK_KP_ENTER:
        code = KEY_ENTER;
        break;
      case SDLK_BACKSPACE:
        code = KEY_BACKSPACE;
        break;
      case SDLK_TAB:
        code = KEY_TAB;
        break;
      case SDLK_ESCAPE:
        code = KEY_ESCAPE;
        break;
      case SDLK_UP:
        code = KEY_UP;
        break;
      default:
        break;
    }
  }
  if (code != 0) sendKey(code);
  return true;  // nothing typed at a terminal is a shortcut
}
