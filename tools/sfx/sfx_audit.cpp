// Replays a game-event log from the instance sim (ArenaSim --sfx-log) through
// the game's pure sound rules (HitSounds, AbilitySounds) and writes the
// sounds that would play: one CSV row each. No audio device. See
// docs/design/SFX.md, "Decluttering", and tools/sfx/sfx_audit.py.
//
//   SfxAudit --log events.txt --durations durations.txt --out timeline.csv
//            [--tints on|mine|off] [--blip on|off] [--cap N]
//
// durations.txt: "<bank> <variant> <seconds>" per clip, bank = hit, crit,
// hurt, shape_<name>, tint_<name> (tools/sfx/sfx_audit.py writes it).
// SfxSystem::play is mirrored: a minimum gap per bank, a voice cap per bank,
// a random variant that is never the same twice in a row.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <random>
#include <sstream>
#include <string>
#include <vector>

#include "AbilitySounds.h"
#include "HitSounds.h"

namespace {

constexpr float TICK_MS = 1000.0f / 60.0f;
constexpr float MASTER_VOLUME = 0.7f;  // SfxSystem::MASTER_VOLUME

struct Bank {
  std::vector<float> seconds;  // per variant
  float lastPlayMs = -1e9f;
  int lastVariant = -1;
  std::vector<float> endsMs;  // voices still sounding
};

struct Stats {
  int mixDropped = 0, capDropped = 0, gapDropped = 0, voiceDropped = 0;
};

}  // namespace

int main(int argc, char** argv) {
  std::string logPath, durPath, outPath;
  AbilitySounds::Mix mix;
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
    if (a == "--log")
      logPath = next();
    else if (a == "--durations")
      durPath = next();
    else if (a == "--out")
      outPath = next();
    else if (a == "--tints") {
      std::string v = next();
      mix.tints = v == "off"    ? AbilitySounds::Tints::Off
                  : v == "mine" ? AbilitySounds::Tints::Mine
                                : AbilitySounds::Tints::All;
    } else if (a == "--blip")
      mix.genericBlip = next() == "on";
    else if (a == "--cap")
      mix.castCap = std::atoi(next().c_str());
    else {
      std::fprintf(stderr, "unknown argument %s\n", a.c_str());
      return 2;
    }
  }
  if (logPath.empty() || durPath.empty() || outPath.empty()) return 2;

  std::map<std::string, Bank> banks;
  {
    std::ifstream in(durPath);
    std::string bank;
    int variant;
    float sec;
    while (in >> bank >> variant >> sec) banks[bank].seconds.push_back(sec);
  }

  struct Line {
    uint32_t tick;
    GameEventPacket e;
  };
  std::vector<Line> events;
  std::map<uint32_t, std::pair<float, float>> listenerAt;
  uint32_t listenerId = 0;
  uint32_t lastTick = 0;
  {
    std::ifstream in(logPath);
    std::string row;
    while (std::getline(in, row)) {
      std::istringstream s(row);
      char kind;
      unsigned long long tick;
      s >> kind >> tick;
      if (kind == 'L') {
        float x, y;
        s >> listenerId >> x >> y;
        listenerAt[static_cast<uint32_t>(tick)] = {x, y};
        lastTick = static_cast<uint32_t>(tick);
      } else if (kind == 'E') {
        int k, enemy;
        unsigned param, param2, extra;
        Line l;
        l.tick = static_cast<uint32_t>(tick);
        s >> k >> l.e.sourceId >> enemy >> l.e.x >> l.e.y >> l.e.x2 >> l.e.y2 >>
            l.e.value >> l.e.value2 >> param >> param2 >> extra;
        l.e.kind = static_cast<GameEventKind>(k);
        l.e.sourceIsEnemy = enemy != 0;
        l.e.param = static_cast<uint8_t>(param);
        l.e.param2 = static_cast<uint8_t>(param2);
        l.e.extraId = extra;
        events.push_back(l);
      }
    }
  }
  if (listenerId == 0) {
    std::fprintf(stderr, "no listener rows in the log\n");
    return 1;
  }

  std::mt19937 rng(1);
  Stats stats;
  FILE* out = std::fopen(outPath.c_str(), "w");
  if (!out) return 1;
  std::fprintf(out, "t_ms,bank,kind,variant,gain,pan,local\n");

  // SfxSystem::play, without the mixer.
  auto play = [&](const std::string& name, const char* kind, float gapMs,
                  int maxVoices, float volume, float pan, bool local,
                  float nowMs) {
    float gain = volume * MASTER_VOLUME;
    Bank& b = banks[name];
    if (b.seconds.empty() || gain <= 0.0f) return;
    if (nowMs - b.lastPlayMs < gapMs) {
      stats.gapDropped++;
      return;
    }
    b.endsMs.erase(std::remove_if(b.endsMs.begin(), b.endsMs.end(),
                                  [&](float e) { return e <= nowMs; }),
                   b.endsMs.end());
    if (static_cast<int>(b.endsMs.size()) >= maxVoices) {
      stats.voiceDropped++;
      return;
    }
    int count = static_cast<int>(b.seconds.size());
    int pick = std::uniform_int_distribution<int>(0, count - 1)(rng);
    if (count > 1 && pick == b.lastVariant) pick = (pick + 1) % count;
    b.lastVariant = pick;
    b.lastPlayMs = nowMs;
    b.endsMs.push_back(nowMs + b.seconds[pick] * 1000.0f);
    std::fprintf(out, "%.1f,%s,%s,%d,%.4f,%.4f,%d\n", nowMs, name.c_str(), kind,
                 pick + 1, gain, pan, local ? 1 : 0);
  };

  AbilitySounds::CastGrouper grouper;
  AbilitySounds::CastLimiter limiter;
  auto playCast = [&](AbilitySounds::Cue cue, float nowMs) {
    if (!AbilitySounds::applyMix(cue, mix)) {
      stats.mixDropped++;
      return;
    }
    if (!limiter.admit(cue, nowMs, mix.castCap)) {
      stats.capDropped++;
      return;
    }
    AbilitySounds::Limits l = AbilitySounds::limitsFor(cue.shape);
    const char* kind =
        cue.shape == AbilitySounds::Shape::Generic ? "blip" : "shape";
    play(std::string("shape_") + AbilitySounds::shapeName(cue.shape), kind,
         l.minGapMs, l.maxVoices, cue.volume, cue.pan, cue.local, nowMs);
    if (AbilitySounds::hasTint(cue.theme)) {
      AbilitySounds::Limits t = AbilitySounds::tintLimits();
      play(std::string("tint_") + AbilitySounds::tintName(cue.theme), "tint",
           t.minGapMs, t.maxVoices, cue.volume * AbilitySounds::TINT_VOLUME,
           cue.pan, cue.local, nowMs);
    }
  };

  size_t next = 0;
  float lx = 0, ly = 0;
  for (uint32_t tick = 0; tick <= lastTick; tick++) {
    float now = tick * TICK_MS;
    auto it = listenerAt.find(tick);
    if (it != listenerAt.end()) {
      lx = it->second.first;
      ly = it->second.second;
    }
    for (; next < events.size() && events[next].tick == tick; next++) {
      const GameEventPacket& e = events[next].e;
      for (const AbilitySounds::Cue& c :
           grouper.onEvent(e, now, listenerId, lx, ly)) {
        playCast(c, now);
      }
      HitSounds::Cue hit = HitSounds::choose(e, listenerId, lx, ly);
      if (hit.sound != HitSounds::Sound::None) {
        HitSounds::Limits l = HitSounds::limitsFor(hit.sound);
        const char* name = hit.sound == HitSounds::Sound::EnemyHit    ? "hit"
                           : hit.sound == HitSounds::Sound::EnemyCrit ? "crit"
                                                                      : "hurt";
        play(name, name, l.minGapMs, l.maxVoices, hit.volume, hit.pan, false,
             now);
      }
    }
    for (const AbilitySounds::Cue& c :
         grouper.onTick(now, listenerId, lx, ly)) {
      playCast(c, now);
    }
  }
  std::fclose(out);
  std::fprintf(stderr,
               "dropped before play: mix %d, cap %d; at play: gap %d, voices "
               "%d\n",
               stats.mixDropped, stats.capDropped, stats.gapDropped,
               stats.voiceDropped);
  return 0;
}
