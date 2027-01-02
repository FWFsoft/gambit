#pragma once

#include <SDL_mixer.h>

#include <array>
#include <random>
#include <string>
#include <vector>

#include "AbilitySounds.h"
#include "HitSounds.h"

class ClientPrediction;
struct NetworkPacketReceivedEvent;
struct UpdateEvent;

// Plays sound effects on SDL_mixer channels beside the music: hit feedback
// (HitSounds) and ability casts (AbilitySounds). Construct after
// MusicSystem, which opens the audio device. docs/design/SFX.md.
class SfxSystem {
 public:
  static constexpr int CHANNEL_COUNT = 32;
  static constexpr float MASTER_VOLUME = 0.7f;
  static constexpr int SDL_MIXER_MAX_VOLUME = 128;
  static constexpr int MAX_VARIANTS = 16;  // Wade's jabs have 12

  explicit SfxSystem(const ClientPrediction* prediction);
  ~SfxSystem();

 private:
  struct SoundBank {
    std::vector<Mix_Chunk*> variants;  // picked at random, never twice running
    int lastVariant = -1;
    float lastPlayMs = -1e9f;
    std::vector<int> channels;  // channels it may still be playing on
  };

  const ClientPrediction* clientPrediction;
  std::array<SoundBank, static_cast<size_t>(HitSounds::Sound::Count)> hits;
  std::array<SoundBank, static_cast<size_t>(AbilitySounds::Shape::Count)>
      shapes;
  std::array<SoundBank, 256> tints;  // by VfxTheme
  SoundBank helpPing;  // a crewmate called for help (HelpPingPacket)
  // Wade's punches as mixed in the Wade punch sound lab, baked by
  // tools/sfx/bake_wade_punches.py: whoosh, hit layers and Noah's voice in
  // one file that starts at the press, the hit at the punch's contact time.
  // By punch: jab, cross, hook, body jab, body cross, liver, power.
  std::array<SoundBank, 7> wadePunches;
  // Plays the punch's sound and says so; false for Wade's other moves.
  bool playWadePunch(const GameEventPacket& cast);
  // Mina's ball (tools/sfx/make_mina_ball.sh): a Kick, a Perfect Kick, and
  // the heads it lands on, each a step higher than the last.
  static constexpr int MINA_HEAD_NOTES = 5;
  std::array<SoundBank, 2> minaKicks;
  std::array<SoundBank, MINA_HEAD_NOTES> minaHeads;
  std::array<SoundBank, 3> minaBlasts;  // Detonate, the Big One's fuse, it
  int minaHeadsHit = 0;                 // since her last Kick
  // Plays the event's ball sound and says so; false when it has none.
  bool playMinaBall(const GameEventPacket& event);
  // The Altar Fiend's roar (the camera moment's "roar" cue, CameraMoment.h),
  // heard once as the beat lands, centred and at full volume on every screen.
  // A placeholder: tools/sfx/make_roar.sh.
  SoundBank roar;
  float lastRoarAge = -1.0f;
  // The Iron Juggernaut's fists landing in his reveal (the cue "slam").
  // A placeholder: tools/sfx/make_slam.sh.
  SoundBank slam;
  float lastSlamAge = -1.0f;
  AbilitySounds::CastGrouper grouper;
  float timeMs = 0.0f;
  // The player's master x sound effects setting (AudioSettingsChangedEvent).
  float settingsGain = 1.0f;
  AbilitySounds::Mix castMix;  // Settings > Audio: tints, blip, cap
  AbilitySounds::CastLimiter castLimiter;
  bool ready = false;
  std::mt19937 rng{std::random_device{}()};

  // Loads <stem>_1.ogg, <stem>_2.ogg ... until one is missing.
  void load(SoundBank& bank, const std::string& stem);
  void onPacket(const NetworkPacketReceivedEvent& e);
  void onGameEvent(const GameEventPacket& event);
  void onMatchState(const MatchStatePacket& match);
  void onHelpPing(const HelpPingPacket& ping);

  // The crash intro's soundtrack (assets/cutscene/intro.ogg): one track on
  // a reserved channel, started with MatchPhase::Intro, cut if skipped.
  static constexpr int INTRO_CHANNEL = 0;
  Mix_Chunk* introTrack = nullptr;
  float introElapsed = -1.0f;  // last seen; -1 outside the intro
  void onUpdate(const UpdateEvent& e);
  void playCast(AbilitySounds::Cue cue);
  void play(SoundBank& bank, float minGapMs, int maxVoices, float volume,
            float pan);
};
