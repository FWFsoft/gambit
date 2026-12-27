// One-time prompts (include/Prompts.h): the data and its checks, once per
// player, the queue, holds, the seen file and the control labels.
#undef NDEBUG
#include <cassert>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

#include "Logger.h"
#include "Prompts.h"
#include "Text.h"

using namespace Prompts;

namespace {

const char* GOOD =
    "# comment\n"
    "id,trigger,text,seconds,priority,ends_on\n"
    "pull,first_pull,prompt.first_pull,8,60,\n"
    "tele,first_telegraph,prompt.first_telegraph,9,70,\n"
    "gear,first_gear,prompt.first_gear,10,40,first_suit_slot\n"
    "slot,first_suit_slot,prompt.first_suit_slot,8,30,\n";

Table goodTable() {
  Table t;
  std::string error;
  assert(parse(GOOD, "test", t, error));
  return t;
}

bool failsWith(const std::string& csv, const std::string& needle) {
  Table t;
  std::string error;
  if (parse(csv, "test", t, error)) return false;
  if (error.find(needle) == std::string::npos) {
    std::cerr << "error was: " << error << "\n";
    return false;
  }
  return true;
}

// Run `seconds` of game time in 1/60 steps.
void run(Director& d, float seconds, bool held = false) {
  Context ctx;
  ctx.held = held;
  for (float t = 0.0f; t < seconds; t += 1.0f / 60.0f)
    d.update(1.0f / 60.0f, ctx);
}

const std::string tmpFile(const char* name) {
  return (std::filesystem::temp_directory_path() / name).string();
}

void test_Parsing() {
  Table t = goodTable();
  assert(t.prompts.size() == 4);
  assert(t.byId("gear")->hasEnd &&
         t.byId("gear")->endsOn == Trigger::FirstSuitSlot);
  assert(!t.byId("pull")->hasEnd);
  assert(t.byId("tele")->priority == 70 && t.byId("tele")->seconds == 9.0f);

  // Bad data stops with a message that names the line.
  assert(failsWith("a,nonsense,prompt.first_pull,8,50,\n", "unknown trigger"));
  assert(failsWith("a,nonsense,prompt.first_pull,8,50,\n", "test line 1"));
  assert(failsWith("a,first_pull,k,8,50,\na,first_gear,k,8,50,\n",
                   "duplicate id"));
  assert(failsWith("a,first_pull,,8,50,\n", "no text key"));
  assert(failsWith("a,first_pull,k,0,50,\n", "seconds"));
  assert(failsWith("a,first_pull,k,99,50,\n", "seconds"));
  assert(failsWith("a,first_pull,k,8,200,\n", "priority"));
  assert(failsWith("a,first_pull,k,8,50,nope\n", "ends_on"));
  assert(failsWith("a,first_pull,k,8,50\n", "6 columns"));
  assert(failsWith("A B,first_pull,k,8,50,\n", "lowercase"));
  assert(failsWith("# nothing\n", "no prompts"));
  std::cout << "  parsing and bad data: ok\n";
}

void test_TextChecks() {
  // The shipped file loads and its text exists and fills for every scheme.
  Table shipped;
  std::string error;
  assert(loadFile("assets/prompts.csv", shipped, error));
  assert(checkText(shipped, error));
  assert(shipped.prompts.size() >= 4);

  // A missing text key is an error that names the prompt.
  Table t;
  assert(parse("zzz,first_pull,prompt.no_such_key,8,50,\n", "test", t, error));
  assert(!checkText(t, error));
  assert(error.find("zzz") != std::string::npos);
  assert(error.find("prompt.no_such_key") != std::string::npos);

  // Every trigger the code lists can be named in the data.
  for (int i = 0; i < static_cast<int>(Trigger::Count); i++) {
    Trigger back;
    assert(triggerByName(triggerName(static_cast<Trigger>(i)), back));
    assert(back == static_cast<Trigger>(i));
  }
  std::cout << "  shipped data and text checks: ok\n";
}

void test_OncePerPlayer() {
  Table t = goodTable();
  Seen seen;
  Director d(&t, &seen);
  d.setEnabled(true);

  d.raise(Trigger::FirstPull);
  d.raise(Trigger::FirstPull);  // twice in a row: still one prompt
  assert(d.waiting() == 1 && !d.active());
  run(d, 0.1f);
  assert(d.active() && d.active()->def->id == "pull");
  assert(d.waiting() == 0);
  // Not seen at once: it has to be on screen for a moment.
  assert(!seen.has("pull"));
  run(d, Director::SEEN_AFTER + 0.2f);
  assert(seen.has("pull") && d.dirty());
  // It runs out by itself.
  run(d, 10.0f);
  assert(!d.active());
  // And never again, for this player.
  d.raise(Trigger::FirstPull);
  assert(d.waiting() == 0);
  run(d, 1.0f);
  assert(!d.active());

  // A new run with the saved file: still seen.
  const std::string path = tmpFile("gambit_prompts_test_seen");
  std::remove(path.c_str());
  {
    std::ofstream out(path, std::ios::trunc);
    for (const std::string& id : seen.all()) out << id << "\n";
  }
  Seen again;
  assert(again.load(path));
  Director d2(&t, &again);
  d2.setEnabled(true);
  d2.raise(Trigger::FirstPull);
  assert(d2.waiting() == 0);
  d2.raise(Trigger::FirstTelegraph);
  assert(d2.waiting() == 1);
  std::remove(path.c_str());
  std::cout << "  once per player, and across runs: ok\n";
}

void test_Off() {
  Table t = goodTable();
  Seen seen;
  Director d(&t, &seen);  // off by default
  d.raise(Trigger::FirstPull);
  run(d, 3.0f);
  assert(!d.enabled() && !d.active() && d.waiting() == 0 && seen.size() == 0);
  std::cout << "  off by default: ok\n";
}

void test_QueueOrder() {
  Table t = goodTable();
  Seen seen;
  Director d(&t, &seen);
  d.setEnabled(true);
  // Three wait at once; the highest priority is first, one at a time.
  d.raise(Trigger::FirstGear);       // 40
  d.raise(Trigger::FirstPull);       // 60
  d.raise(Trigger::FirstTelegraph);  // 70
  assert(d.waiting() == 3);
  run(d, 0.1f);
  assert(d.active()->def->id == "tele");
  assert(d.waiting() == 2);
  d.dismiss();  // closes it, and counts as seen
  assert(seen.has("tele") && !d.active());
  run(d, Director::GAP + 0.2f);
  assert(d.active()->def->id == "pull");
  d.dismiss();
  run(d, Director::GAP + 0.2f);
  assert(d.active()->def->id == "gear");

  // Equal priority: first come, first shown.
  Table eq;
  std::string error;
  assert(parse("a,first_pull,k,5,50,\nb,first_pull,k,5,50,\n", "t", eq, error));
  Seen s2;
  Director d2(&eq, &s2);
  d2.setEnabled(true);
  d2.raise(Trigger::FirstPull);
  run(d2, 0.1f);
  assert(d2.active()->def->id == "a");
  std::cout << "  queue order, one at a time: ok\n";
}

void test_StaleDropped() {
  Table t;
  std::string error;
  assert(parse("long,first_telegraph,k,30,90,\nlate,first_pull,k,5,10,\n", "t",
               t, error));
  Seen seen;
  Director d(&t, &seen);
  d.setEnabled(true);
  d.raise(Trigger::FirstTelegraph);  // shows, and stays 30 s
  run(d, 0.1f);
  d.raise(Trigger::FirstPull);  // waits behind it
  run(d, Director::MAX_WAIT - 1.0f);
  assert(d.waiting() == 1);  // not yet stale
  run(d, 2.0f);
  assert(d.waiting() == 0);   // its moment has passed
  assert(!seen.has("late"));  // dropped, not seen: it may come again
  d.raise(Trigger::FirstPull);
  assert(d.waiting() == 1);
  std::cout << "  stale prompts are dropped, not marked seen: ok\n";
}

void test_Held() {
  Table t = goodTable();
  Seen seen;
  Director d(&t, &seen);
  d.setEnabled(true);
  d.raise(Trigger::FirstPull);
  // A camera moment (or pause, death, reconnect) holds: nothing starts and
  // nothing ages out, however long.
  run(d, 60.0f, true);
  assert(!d.active() && d.waiting() == 1);
  run(d, 0.1f);
  assert(d.active());
  // Held while showing: the clock stops, and it is not seen early.
  const float before = d.active()->shownFor;
  run(d, 60.0f, true);
  assert(d.active() && d.active()->shownFor == before);
  assert(!seen.has("pull"));
  run(d, 12.0f);
  assert(!d.active() && seen.has("pull"));
  std::cout << "  held while the screen is not the player's: ok\n";
}

void test_EndsOn() {
  Table t = goodTable();
  Seen seen;
  Director d(&t, &seen);
  d.setEnabled(true);
  d.raise(Trigger::FirstGear);
  run(d, 0.1f);
  assert(d.active()->def->id == "gear");
  d.raise(Trigger::FirstSuitSlot);  // doing it closes the prompt...
  assert(!d.active() && seen.has("gear"));
  // ...and its own lesson is next.
  run(d, Director::GAP + 0.2f);
  assert(d.active() && d.active()->def->id == "slot");

  // A waiting one whose lesson was done first is moot, not seen.
  Seen s2;
  Director d2(&t, &s2);
  d2.setEnabled(true);
  d2.raise(Trigger::FirstTelegraph);
  run(d2, 0.1f);
  d2.raise(Trigger::FirstGear);
  d2.raise(Trigger::FirstSuitSlot);
  assert(d2.waiting() == 1);  // only "slot" waits
  std::cout << "  doing the thing closes the prompt: ok\n";
}

void test_Fade() {
  Table t = goodTable();
  Seen seen;
  Director d(&t, &seen);
  d.setEnabled(true);
  d.raise(Trigger::FirstPull);
  run(d, 0.05f);
  assert(d.active()->alpha < 1.0f);
  run(d, 1.0f);
  assert(d.active()->alpha == 1.0f);
  run(d, 7.8f);
  assert(!d.active() || d.active()->alpha < 1.0f);
  std::cout << "  fades in and out: ok\n";
}

void test_SeenFile() {
  const std::string path = tmpFile("gambit_prompts_test_file");
  std::remove(path.c_str());

  Seen missing;
  missing.add("old");
  assert(!missing.load(path) && missing.size() == 0);  // missing: nothing seen

  {
    std::ofstream out(path, std::ios::trunc);
    out << "# the old file\nfirst_pull\nfirst_boss\n";
  }
  Seen b;
  assert(b.load(path) && b.has("first_pull") && b.has("first_boss") &&
         b.size() == 2);

  // Damaged: binary junk, a line that is not an id, a half-written line.
  {
    std::ofstream out(path, std::ios::trunc);
    out << "first_pull\n\x01\x02 garbage \xff\n";
  }
  Seen c;
  assert(!c.load(path) && c.size() == 0);  // none of it is trusted
  {
    std::ofstream out(path, std::ios::trunc);
  }
  Seen e;
  assert(e.load(path) && e.size() == 0);  // empty is fine
  assert(!Seen().parse("Not An Id\n"));

  // The profile hands its ids in and out.
  Seen g;
  g.assign({"a", "b"});
  assert(g.size() == 2 && g.all().count("a") == 1);
  std::remove(path.c_str());
  std::cout << "  old seen file: load, missing, damaged, assign: ok\n";
}

void test_Keys() {
  Scheme kb;  // classic keyboard
  Scheme modern;
  modern.modern = true;
  Scheme pad;
  pad.pad = true;
  Scheme pad12;
  pad12.pad = true;
  pad12.twelveSlot = true;

  assert(keyLabel("interact", kb) == "F");
  assert(keyLabel("interact", modern) == "F");
  assert(keyLabel("interact", pad) == "X");
  assert(keyLabel("interact", pad12) == "D-PAD DOWN");
  assert(keyLabel("suit", kb) == "B" && keyLabel("suit", pad) == "BACK");
  assert(keyLabel("attack", kb) == "RIGHT CLICK");
  assert(keyLabel("attack", modern) == "LEFT CLICK");
  assert(keyLabel("attack", pad) == "RT");
  assert(keyLabel("dismiss", kb) == "H");
  assert(keyLabel("dismiss", pad) == "L-STICK");
  assert(keyLabel("nonsense", kb).empty() && !knownAction("nonsense"));

  bool ok = false;
  assert(expand("Press {key:interact} or {key:suit}.", kb, &ok) ==
             "Press F or B." &&
         ok);
  assert(expand("Press {key:interact}.", pad, &ok) == "Press X." && ok);
  assert(expand("no keys here", kb, &ok) == "no keys here" && ok);
  assert(expand("{key:interact}{key:interact}", kb, &ok) == "FF" && ok);
  expand("Press {key:bogus}.", kb, &ok);
  assert(!ok);
  assert(expand("Press {key:bogus}.", kb, &ok) == "Press {key:bogus}.");
  expand("Press {key:interact", kb, &ok);
  assert(!ok);

  // The shipped hint names the dismiss key.
  assert(expand(Text::raw(HINT_KEY), kb, nullptr) == "H to close");
  assert(expand(Text::raw(HINT_KEY), pad, nullptr) == "L-STICK to close");
  std::cout << "  control labels follow the scheme: ok\n";
}

}  // namespace

int main() {
  Logger::init();
  std::cout << "One-time prompts\n";
  test_Parsing();
  test_TextChecks();
  test_OncePerPlayer();
  test_Off();
  test_QueueOrder();
  test_StaleDropped();
  test_Held();
  test_EndsOn();
  test_Fade();
  test_SeenFile();
  test_Keys();
  std::cout << "All prompt tests passed\n";
  return 0;
}
