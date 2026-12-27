// The designer's music rules (MusicDirector): which playlist plays for the
// match phase, the party's state and where the local hero stands.

#include <cassert>
#include <iostream>
#include <set>
#include <string>

#include "MusicDirector.h"

using Arena::MatchPhase;

namespace {

// The playlists that exist today: four scored biomes (Tidal has no boss
// track), the landing zone and the lobby. Plains and the rest have none.
const std::set<std::string> PLAYLISTS = {"lobby",
                                         "first_contact",
                                         "landing.confident",
                                         "landing.weakened",
                                         "landing.alone",
                                         "pnw.confident",
                                         "pnw.weakened",
                                         "pnw.alone",
                                         "pnw.boss",
                                         "desert.confident",
                                         "desert.weakened",
                                         "desert.alone",
                                         "desert.boss",
                                         "city.confident",
                                         "city.weakened",
                                         "city.alone",
                                         "city.boss",
                                         "tidal.confident",
                                         "tidal.weakened",
                                         "tidal.alone",
                                         "boss"};
// The dungeon's (Instance 0): two segments' trash and two bosses scored.
const std::set<std::string> DUNGEON = {"yard.trash", "brood_pens.trash",
                                       "juggernaut.boss", "overlord.boss"};

MusicDirector director() {
  return MusicDirector([](const std::string& key) {
    return PLAYLISTS.count(key) > 0 || DUNGEON.count(key) > 0;
  });
}

MusicDirector::Inputs round1(int party = 4, int alive = 4,
                             float distToShip = 0.0f,
                             const std::string& biome = "pnw") {
  MusicDirector::Inputs in;
  in.hasMatch = true;
  in.phase = MatchPhase::Round;
  in.round = 1;
  in.partySize = party;
  in.alive = alive;
  in.distToShip = distToShip;
  in.biome = biome;
  in.shipBiome = "desert";
  return in;
}

// Run `seconds` of frames at 60 FPS; returns the last answer.
std::string run(MusicDirector& d, MusicDirector::Inputs in, float seconds) {
  std::string out;
  int frames = static_cast<int>(seconds * 60.0f + 0.5f);
  for (int i = 0; i < frames; i++) {
    out = d.update(in, 1.0f / 60.0f);
    in.trackEnded = false;
  }
  return out;
}

// Skip First Contact: start the round, then report its track ending.
void pastFirstContact(MusicDirector& d, MusicDirector::Inputs in) {
  assert(d.update(in, 0.016f) == "first_contact");
  in.trackEnded = true;
  d.update(in, 0.016f);
}

void testMoods() {
  // The designer's table.
  assert(moodFor(1, 1) == MusicMood::Confident);  // solo: always
  assert(moodFor(1, 0) == MusicMood::Confident);
  assert(moodFor(2, 2) == MusicMood::Confident);
  assert(moodFor(2, 1) == MusicMood::Alone);
  assert(moodFor(3, 3) == MusicMood::Confident);
  assert(moodFor(3, 2) == MusicMood::Weakened);
  assert(moodFor(3, 1) == MusicMood::Alone);
  assert(moodFor(4, 4) == MusicMood::Confident);
  assert(moodFor(4, 3) == MusicMood::Weakened);  // decided 2026-11-18
  assert(moodFor(4, 2) == MusicMood::Weakened);
  assert(moodFor(4, 1) == MusicMood::Alone);
}

void testLobbyAndIntermission() {
  MusicDirector d = director();
  MusicDirector::Inputs in;
  in.characterSelect = true;
  assert(d.update(in, 0.016f) == "lobby");
  in = round1();
  in.phase = MatchPhase::Lobby;
  assert(d.update(in, 0.016f) == "lobby");
  in.phase = MatchPhase::Intermission;
  assert(d.update(in, 0.016f) == "lobby");
}

void testFirstContact() {
  MusicDirector d = director();
  MusicDirector::Inputs in = round1();
  // It plays from landing, wherever the crew goes, until it ends.
  assert(run(d, in, 30.0f) == "first_contact");
  in.distToShip = 6000.0f;
  assert(run(d, in, 30.0f) == "first_contact");
  in.trackEnded = true;
  // Then the place they are in: out in the PNW by now.
  assert(d.update(in, 0.016f) == "pnw.confident");

  // Cut short by the intermission: not replayed in round 2.
  MusicDirector e = director();
  MusicDirector::Inputs r = round1();
  assert(e.update(r, 0.016f) == "first_contact");
  r.phase = MatchPhase::Intermission;
  assert(e.update(r, 0.016f) == "lobby");
  r.phase = MatchPhase::Round;
  r.round = 2;
  assert(e.update(r, 0.016f) == "landing.confident");

  // It starts with the crash intro and carries on into round 1 unbroken.
  MusicDirector f = director();
  MusicDirector::Inputs intro = round1();
  intro.phase = MatchPhase::Intro;
  intro.round = 0;
  assert(run(f, intro, 12.0f) == "first_contact");
  assert(run(f, round1(), 30.0f) == "first_contact");

  // A new match lands with First Contact again.
  r.phase = MatchPhase::Lobby;
  e.update(r, 0.016f);
  r.phase = MatchPhase::Round;
  r.round = 1;
  assert(e.update(r, 0.016f) == "first_contact");
}

void testPlaces() {
  MusicDirector d = director();
  MusicDirector::Inputs in = round1();
  pastFirstContact(d, in);
  assert(d.update(in, 0.016f) == "landing.confident");
  // Out of the home ring into the forest: only after ZONE_HOLD_S.
  in.distToShip = 3000.0f;
  assert(run(d, in, MusicDirector::ZONE_HOLD_S - 0.5f) == "landing.confident");
  assert(run(d, in, 1.0f) == "pnw.confident");
  // A quick trip home (hauling scrap) does not flip it back.
  in.distToShip = 500.0f;
  assert(run(d, in, 3.0f) == "pnw.confident");
  in.distToShip = 3000.0f;
  assert(run(d, in, 3.0f) == "pnw.confident");
  // Into the desert, and then the plains, which have no music yet: the
  // desert's keeps playing.
  in.biome = "desert";
  assert(run(d, in, MusicDirector::ZONE_HOLD_S + 0.5f) == "desert.confident");
  in.biome = "plains";
  assert(run(d, in, 20.0f) == "desert.confident");
}

void testRadio() {
  // Place playlists are channels; the lobby, First Contact and boss are not.
  assert(isRadioPlaylist("pnw.confident") && isRadioPlaylist("landing.alone"));
  assert(!isRadioPlaylist("lobby") && !isRadioPlaylist("first_contact"));
  assert(!isRadioPlaylist("desert.boss"));
  // A channel tuned back into picks up where it would be now.
  RadioTune t = radioTune(10.0, 70.0, 200.0);
  assert(t.onAir && t.position == 60.0);
  // A track that ended while away: the next one.
  assert(!radioTune(10.0, 300.0, 200.0).onAir);
  assert(!radioTune(10.0, 208.0, 200.0).onAir);  // too near the end
  // Unknown length: from the top.
  t = radioTune(10.0, 70.0, 0.0);
  assert(t.onAir && t.position == 0.0);
}

void testCrashSiteEdge() {
  MusicDirector d = director();
  MusicDirector::Inputs in = round1();
  pastFirstContact(d, in);
  assert(d.update(in, 0.016f) == "landing.confident");
  // Wandering just past the crash site's edge keeps its music...
  in.distToShip = MusicDirector::LANDING_RADIUS + 200.0f;
  assert(run(d, in, MusicDirector::ZONE_HOLD_S + 2.0f) == "landing.confident");
  // ... until well clear of it.
  in.distToShip = MusicDirector::LANDING_EXIT_RADIUS + 100.0f;
  assert(run(d, in, MusicDirector::ZONE_HOLD_S + 0.5f) == "pnw.confident");
  // Coming back, the edge band is not enough: inside the site it is.
  in.distToShip = MusicDirector::LANDING_RADIUS + 200.0f;
  assert(run(d, in, MusicDirector::ZONE_HOLD_S + 2.0f) == "pnw.confident");
  in.distToShip = MusicDirector::LANDING_RADIUS - 100.0f;
  assert(run(d, in, MusicDirector::ZONE_HOLD_S + 0.5f) == "landing.confident");
}

void testDeaths() {
  MusicDirector d = director();
  MusicDirector::Inputs in = round1(4, 4, 3000.0f, "city");
  pastFirstContact(d, in);
  assert(d.update(in, 0.016f) == "city.confident");
  // One goes down and is revived at once: no change.
  in.alive = 3;
  assert(run(d, in, 1.0f) == "city.confident");
  in.alive = 4;
  assert(run(d, in, 1.0f) == "city.confident");
  // Down for good: Weakened soon after, Alone soon after the next.
  in.alive = 3;
  assert(run(d, in, MusicDirector::WORSEN_HOLD_S + 0.2f) == "city.weakened");
  in.alive = 1;
  assert(run(d, in, MusicDirector::WORSEN_HOLD_S + 0.2f) == "city.alone");
  // Revived: back up slowly.
  in.alive = 4;
  assert(run(d, in, MusicDirector::IMPROVE_HOLD_S - 0.5f) == "city.alone");
  assert(run(d, in, 1.0f) == "city.confident");
  // At home, Weakened and Alone share the landing zone's second song.
  in.distToShip = 100.0f;
  in.alive = 1;
  assert(run(d, in, 10.0f) == "landing.alone");
  in.alive = 2;
  assert(run(d, in, 10.0f) == "landing.weakened");
}

void testSolo() {
  MusicDirector d = director();
  MusicDirector::Inputs in = round1(1, 1, 3000.0f, "tidal");
  pastFirstContact(d, in);
  in.alive = 0;  // down: still Confident in single player
  assert(run(d, in, 10.0f) == "tidal.confident");
}

void testBoss() {
  MusicDirector d = director();
  MusicDirector::Inputs in = round1();
  in.phase = MatchPhase::BossFight;
  in.shipBiome = "desert";
  assert(d.update(in, 0.016f) == "desert.boss");
  in.shipBiome = "tidal";  // no boss track of its own yet
  assert(d.update(in, 0.016f) == "boss");
  in.phase = MatchPhase::Victory;
  assert(in.runEnded());
  assert(d.update(in, 0.016f).empty());  // fade to silence
}

// The dungeon: First Contact, then each segment's trash music, and a boss
// cuts in (over First Contact too) while it fights.
void testInstance() {
  MusicDirector d = director();
  MusicDirector::Inputs in = round1(4, 4, 3000.0f, "city");
  in.instance = true;
  in.segment = 1;
  pastFirstContact(d, in);
  assert(d.update(in, 0.016f) == "yard.trash");
  in.segment = 2;
  assert(d.update(in, 0.016f) == "brood_pens.trash");
  in.bossFight = "overlord";
  assert(d.update(in, 0.016f) == "overlord.boss");
  // A boss that steps out of the fight (a phase change) keeps its music
  // for a while, then the segment's trash music comes back.
  in.bossFight.clear();
  assert(run(d, in, MusicDirector::BOSS_LINGER_S - 1.0f) == "overlord.boss");
  in.bossFight = "overlord";
  assert(d.update(in, 0.016f) == "overlord.boss");
  in.bossFight.clear();
  assert(run(d, in, MusicDirector::BOSS_LINGER_S + 0.5f) == "brood_pens.trash");
  in.bossFight = "colossus";  // no track of its own: the shared boss list
  assert(d.update(in, 0.016f) == "boss");
  in.bossFight.clear();
  run(d, in, MusicDirector::BOSS_LINGER_S + 0.5f);
  in.segment = 3;  // no altar.trash: back to the place rules
  assert(d.update(in, 0.016f) == "city.confident");

  // A boss pulled before First Contact ends still cuts in.
  MusicDirector d2 = director();
  MusicDirector::Inputs in2 = round1();
  in2.instance = true;
  in2.segment = 1;
  assert(d2.update(in2, 0.016f) == "first_contact");
  in2.bossFight = "juggernaut";
  assert(d2.update(in2, 0.016f) == "juggernaut.boss");
  in2.bossFight.clear();
  run(d2, in2, MusicDirector::BOSS_LINGER_S + 0.5f);
  assert(d2.update(in2, 0.016f) == "yard.trash");

  // Outside the dungeon the keys are ignored.
  MusicDirector d3 = director();
  MusicDirector::Inputs in3 = round1(4, 4, 3000.0f, "city");
  in3.segment = 1;
  in3.bossFight = "juggernaut";
  pastFirstContact(d3, in3);
  assert(d3.update(in3, 0.016f) == "city.confident");
}

void testRunEndAndRestart() {
  for (MatchPhase end : {MatchPhase::Defeat, MatchPhase::Victory}) {
    for (bool firstContactFinished : {false, true}) {
      auto d = director();
      auto in = round1(4, 4, 3000.0f, "city");
      assert(!in.runEnded());
      assert(d.update(in, 0.016f) == "first_contact");
      if (firstContactFinished) {
        in.trackEnded = true;
        assert(d.update(in, 0.016f) == "city.confident");
      }
      in.phase = end;
      assert(in.runEnded());
      // A natural track end during the game-over fade must not advance it.
      in.trackEnded = true;
      assert(run(d, in, 10.0f).empty());
      assert(d.place().empty());
      // Even a direct restart, without a lobby snapshot, gets First Contact.
      in = round1();
      in.phase = MatchPhase::Intro;
      assert(d.update(in, 0.016f) == "first_contact");
      in.phase = MatchPhase::Round;
      assert(d.update(in, 0.016f) == "first_contact");
      in.trackEnded = true;
      assert(d.update(in, 0.016f) == "landing.confident");
      d.reset();
      in.trackEnded = false;
      assert(d.update(in, 0.016f) == "first_contact");
      // Returning to selection must win over the previous run's packet.
      in.phase = end;
      in.characterSelect = true;
      assert(!in.runEnded());
      assert(d.update(in, 0.016f) == "lobby");
    }
  }
}

// Issue #52: leaving a running match for the main menu and rejoining it is
// the same run. First Contact does not start again; a new run still gets it.
void testLeaveAndRejoin() {
  MusicDirector d = director();
  MusicDirector::Inputs in = round1(4, 4, 0.0f);
  assert(d.update(in, 0.016f) == "first_contact");
  d.leaveMatch();  // Leave to Main Menu, still in round 1
  std::string back = run(d, in, 2.0f);
  assert(back != "first_contact");
  assert(back == "landing.confident");
  // Abandon, then a new match: character select, then its intro.
  MusicDirector::Inputs pick;
  pick.characterSelect = true;
  assert(d.update(pick, 0.016f) == "lobby");
  MusicDirector::Inputs intro = round1();
  intro.phase = MatchPhase::Intro;
  assert(d.update(intro, 0.016f) == "first_contact");
}

// The menus before a match: the title (and the recap) play First Contact; the
// home screen, however reached, plays the lobby song, which carries on into
// the lobby and character select without a restart.
void testMenus() {
  using Menu = MusicDirector::Menu;
  MusicDirector d = director();
  assert(d.menu(Menu::Title, "") == "first_contact");
  assert(d.menu(Menu::Title, "first_contact") == "first_contact");
  assert(d.menu(Menu::Title, "desert.confident") == "first_contact");
  // Pressed through the title: crossfade to the lobby song.
  assert(d.menu(Menu::Home, "first_contact") == "lobby");
  // Home after a match, after the ending (the recap's First Contact is
  // playing), or with nothing playing: the lobby song.
  assert(d.menu(Menu::Home, "") == "lobby");
  assert(d.menu(Menu::Home, "desert.confident") == "lobby");
  assert(d.menu(Menu::Home, "lobby") == "lobby");
  // No such playlists in a build without the music: silence.
  MusicDirector none([](const std::string&) { return false; });
  assert(none.menu(Menu::Title, "") == "");
  assert(none.menu(Menu::Home, "first_contact") == "");
  // Menu music does not use up the crash's First Contact.
  MusicDirector::Inputs intro = round1();
  intro.phase = MatchPhase::Intro;
  assert(d.update(intro, 0.016f) == "first_contact");
}

// Home, then the lobby and character select, and back: one song, never
// restarted; a run starting moves on (MusicSystem fades the loop out).
void testHomeToLobbyCarriesOn() {
  using Menu = MusicDirector::Menu;
  MusicDirector d = director();
  std::string playing = d.menu(Menu::Title, "");
  assert(playing == "first_contact");
  playing = d.menu(Menu::Home, playing);
  assert(playing == "lobby");
  // Character select: the director wants the lobby song, which is already on.
  MusicDirector::Inputs pick;
  pick.characterSelect = true;
  std::string want = d.update(pick, 0.016f);
  assert(want == "lobby");
  assert(MusicDirector::carriesMenuSong(playing, want));
  // The server's lobby (a match not started) is the same song.
  MusicDirector::Inputs lobby;
  lobby.hasMatch = true;
  lobby.phase = MatchPhase::Lobby;
  want = d.update(lobby, 0.016f);
  assert(want == "lobby" && MusicDirector::carriesMenuSong(playing, want));
  // Esc back home: still the lobby song.
  assert(d.menu(Menu::Home, playing) == "lobby");
  // The run starts: the crash intro wants First Contact, not the carried
  // song, so the loop fades out and the new music follows.
  MusicDirector::Inputs intro = round1();
  intro.phase = MatchPhase::Intro;
  want = d.update(intro, 0.016f);
  assert(want == "first_contact");
  assert(!MusicDirector::carriesMenuSong(playing, want));
  // Not the lobby song playing: nothing to carry.
  assert(!MusicDirector::carriesMenuSong("first_contact", "lobby"));
  assert(!MusicDirector::carriesMenuSong("", "lobby"));
}

// First boot: the title's First Contact plays on through the crash and into
// the run without being asked to start again, then the dungeon's music.
void testTitleIntoCrash() {
  MusicDirector d = director();
  const std::string playing = d.menu(MusicDirector::Menu::Title, "");
  assert(playing == "first_contact");
  d.leaveMatch();  // MusicSystem does this on every menu frame
  d.carryFirstContact();
  MusicDirector::Inputs in = round1();
  in.instance = true;
  in.segment = 1;
  in.phase = MatchPhase::Intro;
  std::string want = run(d, in, 16.8f);
  assert(want == "first_contact" &&
         MusicDirector::carriesMenuSong(playing, want));
  in.phase = MatchPhase::Round;
  want = run(d, in, 60.0f);
  assert(MusicDirector::carriesMenuSong(playing, want));
  in.trackEnded = true;
  assert(d.update(in, 0.016f) == "yard.trash");
}

// After a won run: the ending's title and the recap keep First Contact (the
// title's moment), then home plays the lobby song. A lost or left run goes
// straight home, silent no longer.
void testHomeAfterRun() {
  using Menu = MusicDirector::Menu;
  MusicDirector d = director();
  // A match's song is on when the ending's title comes up.
  assert(d.menu(Menu::Title, "landing.confident") == "first_contact");
  assert(d.menu(Menu::Title, "first_contact") == "first_contact");
  assert(d.menu(Menu::Home, "first_contact") == "lobby");
  // Leaving a match for home (and a later rejoin) still gets the song.
  d.leaveMatch();
  assert(d.menu(Menu::Home, "desert.confident") == "lobby");
  // Settings, the Heroes page, the connection panels and the pause menu are
  // panels over the same screen, not screens: asking again while the song
  // plays gives the same song, so nothing restarts or stops.
  for (int frame = 0; frame < 3; ++frame) {
    assert(d.menu(Menu::Home, "lobby") == "lobby");
  }
}

}  // namespace

int main() {
  testMoods();
  testLobbyAndIntermission();
  testFirstContact();
  testPlaces();
  testCrashSiteEdge();
  testRadio();
  testDeaths();
  testSolo();
  testBoss();
  testInstance();
  testRunEndAndRestart();
  testLeaveAndRejoin();
  testMenus();
  testHomeToLobbyCarriesOn();
  testTitleIntoCrash();
  testHomeAfterRun();
  std::cout << "MusicDirector: all rules hold\n";
  return 0;
}
