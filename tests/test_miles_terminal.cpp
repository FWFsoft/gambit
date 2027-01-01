// MILES' command line without the combat (include/MilesTerminal.h), and the
// client's side of the keyboard (include/TerminalClient.h).
#undef NDEBUG  // the asserts run the code under test; keep them in Release

#include <SDL2/SDL.h>

#include <cassert>
#include <iostream>
#include <string>
#include <vector>

#include "Logger.h"
#include "MilesTerminal.h"
#include "TerminalClient.h"

using namespace MilesTerm;

namespace {

const std::vector<Host> HOSTS = {{1, false, false, "miles"},
                                 {2, false, false, "mina"},
                                 {3, false, true, "volgore"},
                                 {9, true, false, "hulk"},
                                 {10, true, false, "hulk2"}};

constexpr uint8_t key(int slot) {
  return static_cast<uint8_t>(SLOT_KEY + slot);
}

struct Typist {
  Terminal term;
  Cmd ghost = Cmd::Save;
  bool history = false;
  int correct = 0, typos = 0, off = 0;
  Typist() { term.open(1, "mina"); }
  KeyResult press(uint8_t k) {
    const KeyResult r = term.press(k, HOSTS, ghost, history);
    correct += r.correct;
    typos += r.typo;
    off += r.wentOff;
    return r;
  }
  KeyResult type(const std::string& s) {
    KeyResult last;
    for (char c : s) last = press(static_cast<uint8_t>(c));
    return last;
  }
};

void test_NoCommandStartsAnother() {
  for (int a = 1; a < static_cast<int>(Cmd::Count); a++) {
    for (int b = 1; b < static_cast<int>(Cmd::Count); b++) {
      const std::string x = cmdName(static_cast<Cmd>(a));
      const std::string y = cmdName(static_cast<Cmd>(b));
      assert(a == b || y.compare(0, x.size(), x) != 0);
    }
  }
}

void test_GhostText() {
  Typist t;
  assert(t.term.line(HOSTS, Cmd::Save).rest == "save");
  t.type("sa");
  assert(t.term.line(HOSTS, Cmd::Save).rest == "ve");
  assert(!t.term.line(HOSTS, Cmd::Save).complete);
  t.type("ve");
  assert(t.correct == 4 && t.typos == 0 && t.off == 0);
  assert(t.press(KEY_ENTER).submit);
}

void test_AnyCommandIsCorrect() {
  Typist t;  // Q open, breach typed
  t.type("breach");
  assert(t.correct == 6 && t.typos == 0);
  assert(t.off == 1);  // told once
  assert(t.press(KEY_ENTER).submit);
}

void test_SharedFirstLetterIsNotOff() {
  Typist t;  // save suggested; s could still be save
  t.type("s");
  assert(t.off == 0);
  t.type("s");
  assert(t.off == 1);
  t.type("h");
  assert(t.correct == 3);
}

void test_TypoStopsTheKeysNotTheLine() {
  Typist t;
  t.type("sz");
  assert(t.typos == 1 && t.correct == 1 && t.term.fizzled());
  assert(t.term.line(HOSTS, Cmd::Save).validLen == 1);
  t.press(KEY_ENTER);
  assert(t.term.message() == "command not found");
  t.press(KEY_BACKSPACE);
  t.type("ave");
  assert(t.correct == 1);  // no more keystroke effects this line
  assert(t.press(KEY_ENTER).submit);
}

void test_RetypingPaysNothing() {
  Typist t;
  t.type("save");
  for (int i = 0; i < 10; i++) {
    t.press(KEY_BACKSPACE);
    t.type("e");
  }
  assert(t.correct == 4);
}

void test_NewTarget() {
  Typist t;
  t.press(KEY_BACKSPACE);
  assert(t.term.target().empty());
  t.type("volg");
  assert(t.correct == 0 && t.typos == 0);
  const KeyResult r = t.press(KEY_TAB);
  assert(r.named && t.term.target() == "volgore" && t.term.body().empty());
  t.type("save");
  assert(t.correct == 4);

  Typist u;  // without deleting the old one
  u.type("hulk2 ");
  assert(u.term.target() == "hulk2" && u.correct == 0 && u.typos == 0);
}

void test_FlagsAndPipe() {
  Typist t;
  t.press(key(5));
  t.type("save-r|kill -l");
  Line line = t.term.line(HOSTS, Cmd::Save);
  assert(line.complete && line.segments.size() == 2);
  assert(line.segments[0].cmd == Cmd::Save &&
         line.segments[1].cmd == Cmd::Kill);
  assert(line.flags == (FLAG_RECURSIVE | FLAG_LOOP | FLAG_PIPE));
  assert(t.term.flags() == FLAG_FORCE);
  assert(t.off == 0);  // what follows the first command is free
  assert(t.correct == 13);

  Typist u;
  u.type("save");
  u.press(key(14));
  u.type("mina patch");
  line = u.term.line(HOSTS, Cmd::Save);
  assert(line.complete && line.segments[1].name == "mina");
  assert(u.correct == 9);  // the name pays nothing, the Shift key neither

  Typist v;  // a pipe with nothing before it
  v.press(key(14));
  assert(v.term.body().empty() && !v.term.message().empty());
  v.type("sudo save");
  assert(v.term.line(HOSTS, Cmd::Save).flags == FLAG_SUDO && v.off == 0);
}

void test_HistoryAndSearch() {
  Typist t;
  t.type("save");
  t.term.ran("mina", false);
  t.term.open(3, "hulk");
  t.press(key(5));
  t.type("breach | ddos");
  t.term.ran("hulk", false);
  assert(t.term.historySize() == 2);

  t.term.open(1, "mina");
  t.press(KEY_UP);
  assert(t.term.body().empty());  // only in Lock In
  t.history = true;
  t.press(KEY_UP);
  assert(t.term.body() == "breach | ddos" && t.term.target() == "hulk");
  assert(t.term.flags() == FLAG_FORCE);
  assert(t.press(KEY_ENTER).submit);
  t.press(KEY_UP);
  assert(t.term.body() == "save" && t.term.target() == "mina");
  t.press(KEY_UP);
  assert(t.term.body() == "save");  // the oldest

  t.press(KEY_SEARCH);
  t.type("ddo");
  assert(t.term.searching() && t.term.body() == "breach | ddos");
  assert(t.press(KEY_ENTER).submit);
}

void test_FinishedLetterIsKnown() {
  Typist t;
  assert(!t.type("sav").finished);
  assert(t.type("e").finished);
}

void test_AbilityKeysAreLetters() {
  Typist t;
  t.ghost = Cmd::Ddos;
  t.press(key(10));  // D pressed before the client knew it was open
  t.press(key(10));
  t.type("os");
  assert(t.term.body() == "ddos" && t.correct == 4);
}

// ---- the client -----------------------------------------------------------

struct Client {
  std::vector<TerminalKeyPacket> sent;
  bool ready = true;
  TerminalStatePacket state;
  TerminalClient term{
      [this](const std::vector<uint8_t>& b) {
        sent.push_back(deserializeTerminalKey(b.data(), b.size()));
      },
      [this] { return ready; }};
  bool tap(SDL_Keycode k, uint16_t mod = 0, bool repeat = false) {
    return term.onKey(k, mod, repeat);
  }
  void answer(const std::string& body, bool open) {
    state.open = open;
    state.body = body;
    state.ackSequence = sent.back().sequence;
    term.setServerState(&state);
    term.update();
  }
};

void test_ClientEchoesBeforeTheServerAnswers() {
  Client c;
  assert(!c.term.typing());
  assert(!c.tap(SDLK_a) && !c.tap(SDLK_SPACE));  // not his keys
  assert(c.tap(SDLK_q));
  assert(c.sent.size() == 1 && c.sent[0].key == key(1));
  assert(c.term.typing());
  c.tap(SDLK_s);
  c.tap(SDLK_a);
  assert(c.term.view().body == "sa" && c.term.view().pending == 2);
  c.answer("sa", true);
  assert(c.term.view().body == "sa" && c.term.view().pending == 0);
  c.tap(SDLK_BACKSPACE);
  assert(c.term.view().body == "s");
  c.tap(SDLK_ESCAPE);
  assert(!c.term.typing());
}

void test_ClientKeys() {
  Client c;
  c.tap(SDLK_d);
  assert(c.sent.back().key == key(10));
  c.tap(SDLK_q, KMOD_LSHIFT);
  assert(c.sent.back().key == key(5));
  c.tap(SDLK_BACKSLASH, KMOD_LSHIFT);
  assert(c.sent.back().key == '|');
  c.tap(SDLK_SLASH);
  assert(c.sent.back().key == KEY_SEARCH);
  c.tap(SDLK_r, KMOD_LCTRL);
  assert(c.sent.back().key == KEY_SEARCH);
  const size_t n = c.sent.size();
  assert(c.tap(SDLK_s, 0, true) && c.sent.size() == n);  // held: once
  assert(c.tap(SDLK_BACKSPACE, 0, true) && c.sent.size() == n + 1);
  assert(c.tap(SDLK_g) && c.sent.size() == n + 2);  // no shortcut fires
  assert(!c.tap(SDLK_F1));
}

void test_ClientLeavesOtherHeroesAlone() {
  Client c;
  c.ready = false;
  assert(!c.tap(SDLK_q) && !c.term.onRightClick() && c.sent.empty());
}

void test_ClientModernControlsWalk() {
  Client c;
  c.term.setModern(true);
  assert(!c.tap(SDLK_w) && !c.tap(SDLK_d));
  assert(c.term.onRightClick());  // patch
  assert(c.sent.back().key == key(2) && c.sent.back().walkKeys == 1);
}

void test_RightClickSetting() {
  Client c;
  assert(!c.term.onRightClick());  // closed: a ping
  c.tap(SDLK_q);
  const size_t n = c.sent.size();
  assert(c.term.onRightClick() && c.sent.size() == n && c.term.typing());
  c.term.setRightClickCancels(true);
  assert(c.term.onRightClick() && !c.term.typing());
}

}  // namespace

int main() {
  Logger::init();
  test_NoCommandStartsAnother();
  test_GhostText();
  test_AnyCommandIsCorrect();
  test_SharedFirstLetterIsNotOff();
  test_TypoStopsTheKeysNotTheLine();
  test_RetypingPaysNothing();
  test_NewTarget();
  test_FlagsAndPipe();
  test_HistoryAndSearch();
  test_FinishedLetterIsKnown();
  test_AbilityKeysAreLetters();
  test_ClientEchoesBeforeTheServerAnswers();
  test_ClientKeys();
  test_ClientLeavesOtherHeroesAlone();
  test_ClientModernControlsWalk();
  test_RightClickSetting();
  std::cout << "All MILES terminal tests passed\n";
  return 0;
}
