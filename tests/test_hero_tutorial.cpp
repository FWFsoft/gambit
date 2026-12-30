// The hero tutorials (HeroTutorial.h) on the real server.
//
//   test_hero_tutorial             data checks, then every lesson played by a
//                                  pair of perfect hands, start to finish
//   test_hero_tutorial --hero Wade [--lesson N] [--trace]
//   test_hero_tutorial --sheet     writes docs/design/HERO_TUTORIALS.md: puts
//                                  each hero's own pilot in the scenes and
//                                  says whether it makes the play the lesson
//                                  teaches (never fails: a finding is for a
//                                  human)
//
// Run from the repository root (it loads assets/).

#include <spdlog/spdlog.h>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <memory>
#include <random>
#include <regex>
#include <set>
#include <sstream>
#include <string>

#include "AbilitySystem.h"
#include "ArenaData.h"
#include "CollisionSystem.h"
#include "CrewBrain.h"
#include "CrewPilot.h"
#include "EnemySystem.h"
#include "EventBus.h"
#include "HeroTutorial.h"
#include "Logger.h"
#include "MatchDirector.h"
#include "MilesTerminal.h"
#include "NetworkServer.h"
#include "ServerGameState.h"
#include "Text.h"
#include "TiledMap.h"
#include "WorldConfig.h"
#include "config/TimingConfig.h"
#include "transport/InMemoryServerTransport.h"

using namespace HeroTutorial;

namespace {

int failures = 0;
bool trace = false;
void fail(const std::string& what) {
  failures++;
  std::printf("FAIL %s\n", what.c_str());
}

void sendPacket(const std::vector<uint8_t>& data) {
  EventBus::instance().publish(
      NetworkPacketReceivedEvent{1, data.data(), data.size()});
}

uint8_t buttonsFor(const Arena::KitInfo& kit, int slot) {
  for (int b = 0; b < 256; b++) {
    if (Arena::slotsFromButtons(kit, static_cast<uint8_t>(b)) == (1u << slot)) {
      return static_cast<uint8_t>(b);
    }
  }
  assert(false && "no such button");
  return 0;
}

class Room {
 public:
  explicit Room(uint32_t characterId) : hero(characterId), rng(7) {
    EventBus::instance().clear();
    MatchDirector::trainingMode = MatchDirector::tutorialMode = true;
    channel = createInMemoryChannel();
    server = std::make_unique<NetworkServer>(
        std::make_unique<InMemoryServerTransport>(channel));
    server->initialize("tutorial", 0);
    const bool loaded = map.load("assets/maps/training.tmx");
    assert(loaded && "run from the repository root");
    (void)loaded;
    collision = std::make_unique<CollisionSystem>(map.getCollisionShapes(),
                                                  &map.terrain());
    WorldConfig world(map.getWorldWidth(), map.getWorldHeight(),
                      collision.get(), &map);
    state = std::make_unique<ServerGameState>(server.get(), world, false, 7);
    EventBus::instance().publish(ClientConnectedEvent{1});
    CharacterSelectedPacket select;
    select.characterId = characterId;
    sendPacket(serialize(select));
    PlayerReadyPacket ready;
    sendPacket(serialize(ready));
    for (int i = 0; i < 1800 && !director(); i++) tick();
    assert(director() && "the tutorial never started");
  }
  ~Room() {
    state.reset();
    EventBus::instance().clear();
    MatchDirector::trainingMode = MatchDirector::tutorialMode = false;
  }

  Director* director() { return state->getHeroTutorial(); }
  Player& me() { return state->getPlayers().at(1); }

  void tick() {
    EventBus::instance().publish(
        UpdateEvent{Config::Timing::TARGET_DELTA_MS, ticks++});
    while (channel->hasServerToClient()) channel->popServerToClient();
  }

  ClientInputPacket blank() {
    ClientInputPacket input{};
    input.inputSequence = static_cast<uint32_t>(ticks + 1);
    input.aimX = me().x + 100.0f;
    input.aimY = me().y;
    return input;
  }

  // Perfect hands: the button that is lit, at what is lit, when it is lit.
  void playTick() {
    const View& v = view();
    ClientInputPacket input = blank();
    if (v.talk && v.phase == Phase::Hold)
      request(Command::Continue);
    if (v.walk && v.phase == Phase::Do) {
      input.moveRight = v.x > me().x + 4.0f;
      input.moveLeft = v.x < me().x - 4.0f;
      input.moveDown = v.y > me().y + 4.0f;
      input.moveUp = v.y < me().y - 4.0f;
    }
    const bool act =
        !v.talk && !v.walk && (v.phase == Phase::Hold || v.phase == Phase::Do);
    const Scene* lesson = director()->current();
    if (act && lesson && v.terminal) {
      typeTick(v);
    } else {
      typed = 0;
    }
    if (act && lesson && !v.terminal) {
      const Step& s = lesson->steps[static_cast<size_t>(v.step)];
      const Target& at = s.at;
      if (v.target) {
        input.aimX = v.x;
        input.aimY = v.y;
      }
      if (at.who == Who::Ally) {
        input.hoverAllyId = director()->friendId(at.index);
      }
      if (at.who == Who::Foe) {
        input.selectedEnemyId = director()->foeId(at.index);
      }
      if (v.slot == 0) {
        if (at.who == Who::Foe)
          input.attackTargetId = input.selectedEnemyId;
        else
          input.buttons = InputButtons::Primary;
      } else if (s.hold || ticks % 4 != 0) {
        input.buttons = buttonsFor(*Arena::kitInfo(hero), v.slot);
      }
    }
    sendPacket(serialize(input));
    tick();
  }

  void typeTick(const View& v) {
    if (ticks % 6 != 0) return;
    const Step& s = director()->current()->steps[static_cast<size_t>(v.step)];
    // Lock In leaves the prompt open.
    const bool lockIn = (me().kitMode & Arena::MilesMode::LockInBit) != 0;
    std::string line;
    if (!lockIn) line += static_cast<char>(MilesTerm::SLOT_KEY + s.slot);
    for (int f : s.flags) {
      line += static_cast<char>(MilesTerm::SLOT_KEY + f);
    }
    line += v.type;
    if (!v.type.empty() && !lockIn) line += "\r";
    if (typed >= line.size() + 40) typed = 0;
    if (typed >= line.size()) {
      typed++;
      return;
    }
    const char c = line[typed++];
    TerminalKeyPacket key;
    key.key = c == '\r' ? 13 : static_cast<uint8_t>(c);
    key.sequence = static_cast<uint32_t>(ticks);
    if (s.at.who == Who::Ally) {
      key.hoverAllyId = director()->friendId(s.at.index);
    }
    sendPacket(serialize(key));
  }

  std::string where() {
    const View& v = view();
    std::ostringstream out;
    out << "phase " << static_cast<int>(v.phase) << " step " << v.step + 1
        << "/" << v.stepCount << " practice " << v.practice << " done "
        << v.done << "  hp " << me().health << " cd "
        << me().cooldownMs[std::max(0, v.slot)] << " gcd " << me().gcdMs
        << " lock " << me().actionLockMs << " cast "
        << static_cast<int>(me().castSlot);
    for (const EffectInstance& e :
         state->getEffectManager()->getPlayerEffects(1).effects) {
      out << " fx" << static_cast<int>(e.type) << "x"
          << static_cast<int>(e.stacks);
    }
    if (const Scene* l = director()->current()) {
      for (size_t i = 0; i < l->foes.size(); i++) {
        const Enemy* e = state->getEnemySystem()->find(
            director()->foeId(static_cast<int>(i)));
        if (!e) {
          out << " | gone";
          continue;
        }
        out << " | " << static_cast<int>(e->x - me().x) << ","
            << static_cast<int>(e->y - me().y) << " hp "
            << static_cast<int>(e->health) << " st "
            << static_cast<int>(e->state) << " wind "
            << static_cast<int>(e->windupMs);
      }
    }
    return out.str();
  }

  uint32_t hero;
  std::mt19937 rng;
  TiledMap map;
  std::shared_ptr<InMemoryChannel> channel;
  std::unique_ptr<NetworkServer> server;
  std::unique_ptr<CollisionSystem> collision;
  std::unique_ptr<ServerGameState> state;
  uint64_t ticks = 0;
  size_t typed = 0;
};

void playLessons(uint32_t hero, int only) {
  Room room(hero);
  const std::vector<Lesson>& all = lessons(hero);
  for (int i = 0; i < static_cast<int>(all.size()); i++) {
    if (only >= 0 && i != only) continue;
    const Lesson& lesson = all[static_cast<size_t>(i)];
    room.director()->start(i, false);
    int again = 0;
    Phase last = Phase::Off;
    int lastStep = -1;
    bool finished = false;
    const int limit = 60 * 90;
    std::string stuck;
    for (int t = 0; t < limit && !finished; t++) {
      room.playTick();
      const View& v = view();
      if (v.phase == Phase::Again && last != Phase::Again) {
        again++;
        if (stuck.empty()) stuck = room.where();
      }
      if (trace && (v.phase != last || v.step != lastStep || t % 60 == 0)) {
        std::printf("   t=%5d %s\n", t, room.where().c_str());
      }
      last = v.phase;
      lastStep = v.step;
      finished = v.lesson != i || v.phase == Phase::Finished;
      if (again >= 3) break;
    }
    std::printf("%-4s %-28s again %d\n", finished && again == 0 ? "ok" : "BAD",
                lesson.id.c_str(), again);
    if (!finished || again > 0) {
      fail(lesson.id + " cannot be done cleanly: " + stuck);
    }
  }
}

// ---- the rules, read from where the heroes are played -----------------------

std::string slurp(const std::string& path) {
  std::ifstream in(path);
  assert(in && "run from the repository root");
  std::stringstream out;
  out << in.rdbuf();
  return out.str();
}

struct Rule {
  std::string name;
  std::string when;  // the tree's condition; empty for the C++ pilots
};

std::vector<Rule> rulesOf(uint32_t hero) {
  namespace C = Arena::CharacterId;
  std::vector<Rule> out;
  auto add = [&](std::string name, std::string when) {
    while (!name.empty() && name.back() == ' ') name.pop_back();
    for (const Rule& r : out) {
      if (r.name == name) return;
    }
    out.push_back({name, when});
  };
  auto scan = [&](const std::string& text, const std::string& pattern) {
    const std::regex re(pattern);
    for (std::sregex_iterator it(text.begin(), text.end(), re), end; it != end;
         ++it) {
      add((*it)[1], "");
    }
  };
  if (hero == C::Volgore || hero == C::Isaac || hero == C::Mina) {
    std::string xml = slurp("assets/ai/crew/" +
                            std::string(Arena::kitInfo(hero)->name) + ".xml");
    xml = std::regex_replace(xml, std::regex("<!--[^]*?-->"), "");
    const std::regex re("name=\"([^\"]+)\"[^>]*?_while=\"([^\"]*)\"");
    for (std::sregex_iterator it(xml.begin(), xml.end(), re), end; it != end;
         ++it) {
      add((*it)[1], std::regex_replace(std::string((*it)[2]),
                                       std::regex("&amp;&amp;"), "and"));
    }
  } else if (hero == C::Judas) {
    scan(slurp("src/JudasPilot.cpp"), "\"([a-z][a-z ]*: [^\"]+)\"");
  } else if (hero == C::Wade) {
    const std::string code = slurp("src/WadePilot.cpp");
    // The novice's odd punches are a handicap, not how he is played.
    scan(code, "\"((?!novice)[a-z][a-z ]*: [^\"]*)\"");
    scan(code, "\" (\\((?:the call|no call yet)\\))\"");
  } else {
    std::string code =
        slurp(hero == C::Zephyr ? "src/CrewPilot.cpp" : "src/MilesPilot.cpp");
    if (hero == C::Zephyr) {
      const size_t from = code.find("void zephyrInput(");
      const size_t to = code.find("void minaInput(");
      assert(from != std::string::npos && to > from);
      code = code.substr(from, to - from);
      // Every press in it is named.
      std::istringstream lines(code);
      for (std::string line, more; std::getline(lines, line);) {
        // clang-format may wrap one over two lines.
        while (line.find(" press(") != std::string::npos &&
               line.find(';') == std::string::npos &&
               std::getline(lines, more)) {
          line += more;
        }
        if (line.find(" press(") != std::string::npos &&
            line.find("// rule: ") == std::string::npos) {
          fail("zephyrInput: a press with no rule tag:" + line);
        }
      }
    }
    scan(code, "// rule: ([^\\n]+)");
  }
  assert(out.size() > 8 && "the rules moved: fix rulesOf");
  return out;
}

void checkData() {
  const std::string text = slurp("assets/text/en.txt");
  std::set<std::string> ids;
  for (uint32_t hero : heroes()) {
    const Arena::KitInfo& kit = *Arena::kitInfo(hero);
    const std::string name = kit.name;
    std::set<std::string> known, taught;
    for (const Rule& r : rulesOf(hero)) known.insert(r.name);
    std::set<int> slots;
    for (const Lesson& lesson : lessons(hero)) {
      if (!ids.insert(lesson.id).second)
        fail("two lessons called " + lesson.id);
      for (const Scene& scene : lesson.scenes) {
        if (scene.steps.empty()) fail(lesson.id + " has an empty scene");
        for (const std::string& rule : scene.rules) {
          taught.insert(rule);
          if (!known.count(rule)) {
            fail(lesson.id + " teaches \"" + rule + "\", which is no rule of " +
                 name + "'s");
          }
        }
        for (const Step& s : scene.steps) {
          if (s.slot == 0) fail(lesson.id + " teaches the basic attack");
          if (s.slot < 0) {
            assert((s.talk || s.walk) && "a step with nothing to do");
            continue;
          }
          slots.insert(s.slot);
          slots.insert(s.flags.begin(), s.flags.end());
          if (s.type.find('|') != std::string::npos) slots.insert(14);
        }
      }
    }
    for (const std::string& rule : known) {
      if (!taught.count(rule)) fail(name + ": no lesson for \"" + rule + "\"");
    }
    for (int slot = 1; slot < Arena::SLOT_COUNT; slot++) {
      if (Arena::slotAbility(kit, slot) && !slots.count(slot)) {
        fail(name + ": no lesson uses button " + std::to_string(slot));
      }
    }
  }
  // Nothing the player reads says who else plays this way.
  const std::regex banned(
      "\\b(cpu|cpus|ai|bot|bots|pilot|pilots|sim|sims|"
      "behaviou?r tree)\\b",
      std::regex::icase);
  std::istringstream lines(text);
  for (std::string line; std::getline(lines, line);) {
    if (line.rfind("tut.", 0) != 0) continue;
    if (std::regex_search(line.substr(line.find('=') + 1), banned)) {
      fail("tutorial text says too much: " + line);
    }
  }
  for (const std::string& key : textKeys()) {
    if (text.find("\n" + key + " = ") == std::string::npos) {
      fail("no text for " + key);
    }
  }
}

// ---- the audit --------------------------------------------------------------

struct Verdict {
  std::vector<int> missing;  // buttons the lesson teaches that it never used
  std::string pressed;       // what it did use, in order
};

// The hero's own pilot, dropped into the lesson's scene for a while.
Verdict audit(uint32_t hero, int index, int sceneIndex) {
  constexpr int TICKS = 60 * 12;
  Room room(hero);
  room.director()->start(index, true, sceneIndex);
  const Scene& lesson = lessons(hero)[static_cast<size_t>(index)]
                            .scenes[static_cast<size_t>(sceneIndex)];
  CrewBrain brain(room.collision.get(),
                  static_cast<float>(room.map.getWorldWidth()),
                  static_cast<float>(room.map.getWorldHeight()));
  CrewPilot pilot;
  pilot.setBrain(&brain);
  pilot.setCpuCheck([](uint32_t) { return true; });
  brain.setCpuCheck([](uint32_t) { return true; });
  auto uses = [&] { return room.state->getAbilitySystem()->slotUses[1]; };
  auto before = uses();
  auto last = before;
  Verdict v;
  for (int t = 0; t < TICKS; t++) {
    brain.setObjectives(room.state->getObjectiveSystem());
    brain.setEffects(room.state->getEffectManager());
    brain.setCombat(room.state->getAbilitySystem());
    const MatchStatePacket match = room.state->getMatchDirector()->buildState();
    const auto& foes = room.state->getEnemySystem()->getEnemies();
    brain.update(room.state->getPlayers(), foes, match,
                 Config::Timing::TARGET_DELTA_MS);
    ClientInputPacket input = pilot.drive(
        room.me(), room.state->getPlayers(), foes, match, room.collision.get(),
        room.rng, Config::Timing::TARGET_DELTA_MS, room.ticks);
    sendPacket(serialize(input));
    for (const TerminalKeyPacket& key : pilot.terminalKeys()) {
      sendPacket(serialize(key));
    }
    room.tick();
    const auto now = uses();
    for (int slot = 0; slot < Arena::SLOT_COUNT; slot++) {
      if (now[slot] > last[slot]) v.pressed += " " + std::to_string(slot);
    }
    last = now;
    // The scene is over once it is done, or once it is being set up again.
    if (view().phase == Phase::Good || view().phase == Phase::Again) {
      v.pressed += view().phase == Phase::Good ? " (done" : " (lost";
      v.pressed += " at " + std::to_string(t / 60) + " s)";
      break;
    }
  }
  std::set<int> missing;
  for (const Step& s : lesson.steps) {
    if (s.slot < 0)
      continue; // the story, not a play
    std::vector<int> want = s.flags;
    want.push_back(s.slot);
    if (s.type.find('|') != std::string::npos) want.push_back(14);
    for (int slot : want) {
      if (last[slot] == before[slot]) missing.insert(slot);
    }
  }
  v.missing.assign(missing.begin(), missing.end());
  return v;
}

std::string abilityName(uint32_t hero, int slot) {
  return Arena::slotAbility(*Arena::kitInfo(hero), slot)->name;
}

// docs/design/HERO_TUTORIALS.md: rule by rule, what teaches it, and whether
// the hero's own pilot makes that play in the same scene.
void writeSheet(const std::string& path, const std::string& only) {
  std::ofstream out(path);
  assert(out);
  out << "# Hero tutorials: rule by rule\n\n"
         "Written by `./build/test_hero_tutorial --sheet`. Do not edit by "
         "hand.\n\n"
         "Each hero's tutorial teaches every rule the balance sims play that "
         "hero by, so reading this sheet (or playing the lesson) is a check on "
         "the sims. The hero's own sim pilot was also dropped into each "
         "situation for up to 12 seconds:\n\n"
         "- **Yes**: it pressed every button the situation teaches.\n"
         "- **No**: it never pressed the ones listed, or it first spent "
         "something the lesson says to hold. That can be a gap in the pilot, "
         "or a scene that does not set off its rule (one staged fight is not "
         "a dungeon pull). Each needs a human's eye.\n";
  for (uint32_t hero : heroes()) {
    const std::string name = Arena::kitInfo(hero)->name;
    if (!only.empty() && name != only) continue;
    const std::vector<Rule> rules = rulesOf(hero);
    out << "\n## " << name << "\n\n"
        << "| Lesson | Situation, and the play | Rules it teaches | Sim pilot "
           "makes the play |\n"
        << "|---|---|---|---|\n";
    int yes = 0, total = 0;
    const std::vector<Lesson>& all = lessons(hero);
    for (int i = 0; i < static_cast<int>(all.size()); i++) {
      const Lesson& lesson = all[static_cast<size_t>(i)];
      for (int k = 0; k < static_cast<int>(lesson.scenes.size()); k++) {
        const Scene& scene = lesson.scenes[static_cast<size_t>(k)];
        const Verdict v = audit(hero, i, k);
        auto cell = [](const std::string& text) {
          return std::regex_replace(text, std::regex("\\|"), "\\|");
        };
        std::string rules;
        for (const std::string& r : scene.rules) {
          rules += (rules.empty() ? "" : "; ") + cell(r);
        }
        if (rules.empty()) rules = "*none of its own*";
        std::string play;
        for (const Step& s : scene.steps) {
          if (s.slot < 0)
            continue;
          play += (play.empty() ? "" : ", ") +
                  cell(s.type.empty() ? abilityName(hero, s.slot) : s.type);
          for (int f : s.flags) play += " " + cell(abilityName(hero, f));
        }
        std::string verdict = "Yes";
        if (!v.missing.empty()) {
          verdict = "**No**: ";
          for (size_t m = 0; m < v.missing.size(); m++) {
            verdict += (m ? ", " : "") + cell(abilityName(hero, v.missing[m]));
          }
        }
        total++;
        yes += v.missing.empty();
        out << "| " << (k == 0 ? Text::raw(lesson.titleKey()) : "") << " | "
            << cell(Text::raw(lesson.stepKey(k, 0))) << " *(" << play << ")* | "
            << rules << " | " << verdict << " |\n";
        std::printf("%-20s %d %-4s pressed:%s\n", lesson.id.c_str(), k + 1,
                    v.missing.empty() ? "yes" : "NO", v.pressed.c_str());
      }
    }
    std::printf("== %s: %d of %d\n", name.c_str(), yes, total);
    bool heading = false;
    for (const Rule& r : rules) {
      if (r.when.empty()) continue;
      if (!heading) out << "\nWhen each rule fires, highest first:\n\n";
      heading = true;
      out << "- " << r.name << ": `" << r.when << "`\n";
    }
  }
}

// The sheet names every lesson and rule there is now.
void checkSheet() {
  const std::string sheet = slurp("docs/design/HERO_TUTORIALS.md");
  for (uint32_t hero : heroes()) {
    for (const Rule& r : rulesOf(hero)) {
      const std::string name =
          std::regex_replace(r.name, std::regex("\\|"), "\\|");
      if (sheet.find(name) == std::string::npos ||
          (!r.when.empty() && sheet.find(r.when) == std::string::npos)) {
        fail("docs/design/HERO_TUTORIALS.md is out of date (" + r.name +
             "): run ./build/test_hero_tutorial --sheet");
        return;
      }
    }
  }
}

}  // namespace

int main(int argc, char** argv) {
  std::string only;
  bool sheet = false;
  int lesson = -1;
  for (int i = 1; i < argc; i++) {
    if (!std::strcmp(argv[i], "--hero") && i + 1 < argc)
      only = argv[++i];
    else if (!std::strcmp(argv[i], "--lesson") && i + 1 < argc)
      lesson = std::atoi(argv[++i]);
    else if (!std::strcmp(argv[i], "--trace"))
      trace = true;
    else if (!std::strcmp(argv[i], "--sheet"))
      sheet = true;
  }
  Logger::init();
  spdlog::set_level(spdlog::level::err);
  if (sheet) {
    // One hero only is a look, not the sheet.
    writeSheet(only.empty() ? "docs/design/HERO_TUTORIALS.md" : "/dev/null",
               only);
    return 0;
  }
  if (only.empty()) {
    checkData();
    checkSheet();
  }
  for (uint32_t hero : heroes()) {
    const std::string name = Arena::kitInfo(hero)->name;
    if (!only.empty() && name != only) continue;
    std::printf("== %s\n", name.c_str());
    playLessons(hero, lesson);
  }
  std::printf("%d failure(s)\n", failures);
  return failures ? 1 : 0;
}
