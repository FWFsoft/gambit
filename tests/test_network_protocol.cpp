#include <string>

#include "Logger.h"
#include "NetworkProtocol.h"
#include "test_utils.h"

TEST(ClientInputSerialization) {
  ClientInputPacket original;
  original.inputSequence = 42;
  original.moveLeft = true;
  original.moveRight = false;
  original.moveUp = true;
  original.moveDown = false;
  original.buttons = InputButtons::Primary | InputButtons::Mobility;
  original.aimX = -123.5f;
  original.aimY = 456.25f;
  original.moveX = -127;
  original.moveY = 64;
  original.attackTargetId = 0xDEADBEEF;
  original.controlFlags = ControlFlags::Modern;
  original.hoverAllyId = 0x01020304;
  original.selectedEnemyId = 0x0A0B0C0D;

  auto serialized = serialize(original);
  assert(serialized.size() == CLIENT_INPUT_BYTES);

  auto deserialized =
      deserializeClientInput(serialized.data(), serialized.size());
  assert(deserialized.inputSequence == 42);
  assert(deserialized.moveLeft == true);
  assert(deserialized.moveRight == false);
  assert(deserialized.moveUp == true);
  assert(deserialized.moveDown == false);
  assert(deserialized.buttons ==
         (InputButtons::Primary | InputButtons::Mobility));
  assert(deserialized.aimX == -123.5f);
  assert(deserialized.aimY == 456.25f);
  assert(deserialized.moveX == -127 && deserialized.moveY == 64);
  assert(deserialized.attackTargetId == 0xDEADBEEF);
  assert(deserialized.controlFlags == ControlFlags::Modern);
  assert(deserialized.hoverAllyId == 0x01020304);
  assert(deserialized.selectedEnemyId == 0x0A0B0C0D);
}

TEST(ArenaPlayerStateRoundTrip) {
  StateUpdatePacket original;
  original.serverTick = 9;
  PlayerState p;
  p.playerId = 3;
  p.x = 10.0f;
  p.y = -20.0f;
  p.vx = p.vy = 0.0f;
  p.health = 120.0f;
  p.r = p.g = p.b = 255;
  p.lastInputSequence = 77;
  p.maxHealth = 320.0f;
  p.shield = 45.5f;
  p.characterId = 16;
  p.flags = PlayerFlags::Charging | PlayerFlags::Rooted;
  p.speedMult = 0.55f;
  p.aimX = 400.0f;
  p.aimY = -300.0f;
  p.charge = 200;
  p.chargeSlot = 1;
  p.cooldowns[0] = 5;
  p.cooldowns[4] = 1200;
  p.resource = 128;
  p.kitX = 512.5f;
  p.kitY = -64.0f;
  p.propX = 30.0f;
  p.propY = 40.0f;
  p.kitMode = 0x43;
  p.kitMeter = 77;
  p.linkId = 900001;
  p.hellbrand = 7;
  p.hellbrandSecs = 13;
  p.kitDetail = 0x2A51;
  original.players.push_back(p);

  auto serialized = serialize(original);
  assert(serialized.size() == 7 + PLAYER_STATE_BYTES);
  auto out = deserializeStateUpdate(serialized.data(), serialized.size());
  assert(out.players.size() == 1);
  const PlayerState& q = out.players[0];
  assert(q.maxHealth == 320.0f && q.shield == 45.5f);
  assert(q.characterId == 16);
  assert(q.flags == (PlayerFlags::Charging | PlayerFlags::Rooted));
  assert(q.speedMult == 0.55f);
  assert(q.aimX == 400.0f && q.aimY == -300.0f);
  assert(q.charge == 200 && q.chargeSlot == 1);
  assert(q.cooldowns[0] == 5 && q.cooldowns[4] == 1200);
  assert(q.resource == 128);
  assert(q.kitX == 512.5f && q.kitY == -64.0f);
  assert(q.propX == 30.0f && q.propY == 40.0f);
  assert(q.kitMode == 0x43);
  assert(q.kitMeter == 77);
  assert(q.linkId == 900001);
  assert(q.hellbrand == 7 && q.hellbrandSecs == 13);
  assert(q.kitDetail == 0x2A51);
}

TEST(MapInfoRoundTrip) {
  // The map a server hosts reaches the joining client whole.
  MapInfoPacket info;
  info.mode = MapMode::Instance;
  info.path = "assets/maps/instance0.tmx";
  auto bytes = serialize(info);
  assert(bytes.size() == 3 + info.path.size());
  assert(bytes[0] == static_cast<uint8_t>(PacketType::MapInfo));
  MapInfoPacket out = deserializeMapInfo(bytes.data(), bytes.size());
  assert(out.mode == MapMode::Instance);
  assert(out.path == "assets/maps/instance0.tmx");
}

TEST(LobbyCursorRoundTrip) {
  // What a player hovers and holds in a co-op hero select reaches the crew.
  LobbyCursorPacket cursor;
  cursor.playerId = 3;
  cursor.hoverId = 7;
  cursor.pickId = 12;
  auto bytes = serialize(cursor);
  assert(bytes.size() == LOBBY_CURSOR_SIZE);
  assert(bytes[0] == static_cast<uint8_t>(PacketType::LobbyCursor));
  LobbyCursorPacket out = deserializeLobbyCursor(bytes.data(), bytes.size());
  assert(out.playerId == 3);
  assert(out.hoverId == 7);
  assert(out.pickId == 12);
}

TEST(MeterLedgerRoundTrip) {
  // Only the buttons that did something go on the wire, and come back
  // where they were.
  MeterLedgerPacket ledger;
  ledger.heroId = 0x40000002u;
  ledger.run = 3;
  ledger.damage[0] = 1200;
  ledger.threat[0] = 2400;
  ledger.healing[4] = 75000;
  ledger.interrupts[METER_SOURCE_BREAK] = 2;
  auto bytes = serialize(ledger);
  assert(bytes.size() == METER_LEDGER_HEAD + 3 * METER_LEDGER_ENTRY);
  MeterLedgerPacket out = deserializeMeterLedger(bytes.data(), bytes.size());
  assert(out.heroId == 0x40000002u && out.run == 3);
  assert(out.damage[0] == 1200 && out.threat[0] == 2400);
  assert(out.healing[4] == 75000 && out.damage[4] == 0);
  assert(out.interrupts[METER_SOURCE_BREAK] == 2);
  assert(out.damage[1] == 0 && out.healing[0] == 0);
  MeterLedgerPacket empty;
  bytes = serialize(empty);
  assert(bytes.size() == METER_LEDGER_HEAD);
}

TEST(RejoinPacketsRoundTrip) {
  // The rejoin handshake keeps all 64 bits of a token.
  HelloPacket hello;
  hello.token = 0xfedcba9876543210ull;
  auto bytes = serialize(hello);
  assert(bytes.size() == HELLO_SIZE);
  assert(deserializeHello(bytes.data(), bytes.size()).token == hello.token);
  WelcomePacket welcome;
  welcome.token = 0x0123456789abcdefull;
  bytes = serialize(welcome);
  assert(deserializeWelcome(bytes.data(), bytes.size()).token == welcome.token);
  RejoinedPacket back;
  back.playerId = 5;
  back.characterId = 3;
  back.token = 0x8000000000000001ull;
  bytes = serialize(back);
  assert(bytes.size() == REJOINED_SIZE);
  RejoinedPacket out = deserializeRejoined(bytes.data(), bytes.size());
  assert(out.playerId == 5 && out.characterId == 3 && out.token == back.token);
}

TEST(CombatLogRoundTrip) {
  CombatLogPacket log;
  log.kind = CombatLogKind::Dot;
  log.heroId = 7;
  log.sourceId = 900123;
  log.amount = 98.5f;
  log.healthAfter = 0.0f;
  setCombatLogName(log.who, "Iron Juggernaut");
  // Longer than the field: cut to fit, still terminated.
  setCombatLogName(log.what, "A mechanic with a very long name indeed");
  auto bytes = serialize(log);
  assert(bytes.size() == COMBAT_LOG_BYTES);
  assert(bytes[0] == static_cast<uint8_t>(PacketType::CombatLog));
  CombatLogPacket out = deserializeCombatLog(bytes.data(), bytes.size());
  assert(out.kind == CombatLogKind::Dot && out.heroId == 7);
  assert(out.sourceId == 900123 && out.amount == 98.5f);
  assert(out.healthAfter == 0.0f);
  assert(std::string(out.who) == "Iron Juggernaut");
  assert(std::string(out.what) == "A mechanic with a very ");
  setCombatLogName(log.what, nullptr);
  assert(log.what[0] == 0);
}

TEST(HelpPingRoundTrip) {
  HelpPingPacket ping;
  ping.playerId = 42;
  ping.x = -310.5f;
  ping.y = 77.25f;
  auto bytes = serialize(ping);
  assert(bytes.size() == HELP_PING_BYTES);
  assert(bytes[0] == static_cast<uint8_t>(PacketType::HelpPing));
  HelpPingPacket out = deserializeHelpPing(bytes.data(), bytes.size());
  assert(out.playerId == 42 && out.x == -310.5f && out.y == 77.25f);
  // The client sends it bare: the server fills in who and where.
  HelpPingPacket bare = deserializeHelpPing(serialize(HelpPingPacket()).data(),
                                            HELP_PING_BYTES);
  assert(bare.playerId == 0);
}

TEST(TerminalPacketsRoundTrip) {
  TerminalKeyPacket key;
  key.key = 0x8b;
  key.walkKeys = 1;
  key.sequence = 70001;
  key.hoverAllyId = 42;
  auto bytes = serialize(key);
  assert(bytes.size() == TERMINAL_KEY_BYTES);
  const TerminalKeyPacket k =
      deserializeTerminalKey(bytes.data(), bytes.size());
  assert(k.key == 0x8b && k.walkKeys == 1 && k.sequence == 70001 &&
         k.hoverAllyId == 42);

  TerminalStatePacket state;
  state.playerId = 7;
  state.ackSequence = 70001;
  state.open = 1;
  state.channel = 11;
  state.flags = 0x21;
  state.validLength = 3;
  state.streak = 512;
  state.target = "hulk2";
  state.body = "bre";
  state.ghost = "ach";
  state.goesTo = "mina";
  state.message = "Permission denied: ready in 4s";
  state.query = "sa";
  state.firewalls = {7, 9};
  bytes = serialize(state);
  TerminalStatePacket s;
  assert(deserialize(bytes.data(), bytes.size(), s));
  assert(serialize(s) == bytes);
  assert(s.target == "hulk2" && s.streak == 512 && s.firewalls.size() == 2);
  // Cut short anywhere, it is refused rather than read past its end.
  for (size_t n = 0; n < bytes.size(); n++) {
    TerminalStatePacket cut;
    assert(!deserialize(bytes.data(), n, cut));
  }

  TerminalNamesPacket names;
  names.names = {{7, 0, "miles"}, {900, 1, "hulk"}};
  bytes = serialize(names);
  TerminalNamesPacket n;
  assert(deserialize(bytes.data(), bytes.size(), n));
  assert(n.names.size() == 2 && n.names[1].enemy == 1 &&
         n.names[1].name == "hulk");
  for (size_t len = 0; len < bytes.size(); len++) {
    TerminalNamesPacket cut;
    assert(!deserialize(bytes.data(), len, cut));
  }
}

TEST(ArenaPacketsRoundTrip) {
  {
    GameEventPacket e;
    e.kind = GameEventKind::ProjectileSpawn;
    e.sourceId = 12;
    e.sourceIsEnemy = true;
    e.x = 1.5f;
    e.y = -2.5f;
    e.x2 = 300.0f;
    e.y2 = -40.0f;
    e.value = 11.0f;
    e.value2 = 1500.0f;
    e.param = 3;
    e.param2 = static_cast<uint8_t>(VfxTheme::Fire);
    e.extraId = 99;
    auto bytes = serialize(e);
    assert(bytes.size() == 37);
    auto out = deserializeGameEvent(bytes.data(), bytes.size());
    assert(out.kind == GameEventKind::ProjectileSpawn);
    assert(out.sourceId == 12 && out.sourceIsEnemy);
    assert(out.x == 1.5f && out.y == -2.5f && out.x2 == 300.0f);
    assert(out.value == 11.0f && out.value2 == 1500.0f);
    assert(out.param == 3 && out.extraId == 99);
    assert(out.param2 == static_cast<uint8_t>(VfxTheme::Fire));
  }
  {
    MatchStatePacket m;
    m.phase = 2;
    m.round = 3;
    m.roundCount = 3;
    m.timeRemaining = 12.5f;
    m.shipHealth = 900.0f;
    m.shipMaxHealth = 1500.0f;
    m.shipX = 5.0f;
    m.shipY = -6.0f;
    m.zoneRadius = 777.0f;
    m.scrapBanked = 4;
    m.shipTier = 2;
    m.bossId = 31;
    m.roofTurrets = 2;
    m.roofAim[0] = 17;
    m.roofAim[1] = 250;
    m.roofRecoil[1] = 128;
    MatchPlayerState a;
    a.playerId = 1;
    a.characterId = 20;
    a.score = -150;
    a.kills = 300;
    a.deaths = 2;
    a.ready = 1;
    a.coreGenus = 4;
    a.corePart = 2;
    a.coreGrade = 3;
    a.nodeGenus[0] = 3;
    a.nodePart[0] = 1;
    a.nodeGrade[0] = 2;
    a.nodeGenus[Arena::MAX_SUIT_NODES - 1] = 1;
    a.nodePart[Arena::MAX_SUIT_NODES - 1] = 3;
    a.nodeGrade[Arena::MAX_SUIT_NODES - 1] = 3;
    a.inventory[0][2][0] = 7;
    a.inventory[1][1][1] = 5;
    a.inventory[3][3][2] = 99;
    a.scrapCarried = 37;
    a.reviveProgress = 0.5f;
    a.setupScore = 1234;
    a.plays = 7;
    a.preventedScore = 567;
    a.saves = 3;
    a.rating = 137;
    m.players.push_back(a);
    m.players.push_back(MatchPlayerState());
    auto bytes = serialize(m);
    auto out = deserializeMatchState(bytes.data(), bytes.size());
    assert(out.phase == 2 && out.round == 3 && out.roundCount == 3);
    assert(out.timeRemaining == 12.5f && out.zoneRadius == 777.0f);
    assert(out.shipHealth == 900.0f && out.shipMaxHealth == 1500.0f);
    assert(out.scrapBanked == 4 && out.shipTier == 2 && out.bossId == 31);
    assert(out.roofTurrets == 2 && out.roofAim[0] == 17 &&
           out.roofAim[1] == 250 && out.roofRecoil[0] == 0 &&
           out.roofRecoil[1] == 128);
    assert(out.players.size() == 2);
    assert(out.players[0].score == -150 && out.players[0].kills == 300);
    assert(out.players[0].coreGenus == 4 && out.players[0].corePart == 2);
    assert(out.players[0].coreGrade == 3);
    assert(out.players[0].nodeGrade[0] == 2);
    assert(out.players[0].nodeGrade[Arena::MAX_SUIT_NODES - 1] == 3);
    assert(out.players[0].nodeGenus[0] == 3 && out.players[0].nodePart[0] == 1);
    assert(out.players[0].nodeGenus[Arena::MAX_SUIT_NODES - 1] == 1);
    assert(out.players[0].nodePart[Arena::MAX_SUIT_NODES - 1] == 3);
    for (int i = 1; i < Arena::MAX_SUIT_NODES - 1; i++) {
      assert(out.players[0].nodeGenus[i] == 0);
    }
    assert(out.players[0].inventory[0][2][0] == 7);
    assert(out.players[0].inventory[1][1][1] == 5);
    assert(out.players[0].inventory[0][2][1] == 0);
    assert(out.players[0].inventory[3][3][2] == 99);
    assert(out.players[1].coreGenus == 0 && out.players[1].nodeGenus[0] == 0);
    assert(out.players[0].scrapCarried == 37);
    assert(out.players[0].reviveProgress == 0.5f);
    assert(out.players[0].setupScore == 1234);
    assert(out.players[0].plays == 7);
    assert(out.players[0].preventedScore == 567);
    assert(out.players[0].saves == 3);
    assert(out.players[0].rating == 137);
  }
  {
    InfusionSlotPacket slot;
    slot.genus = 2;
    slot.part = 3;
    slot.node = Arena::CORE_NODE;
    slot.grade = 2;
    auto bytes = serialize(slot);
    auto out = deserializeInfusionSlot(bytes.data(), bytes.size());
    assert(out.genus == 2 && out.part == 3 && out.node == Arena::CORE_NODE);
    assert(out.grade == 2);

    InfusionCombinePacket combine;
    combine.genus = 4;
    combine.grade = 2;
    combine.targetPart = 1;
    combine.otherPart = 3;
    auto combineBytes = serialize(combine);
    assert(combineBytes.size() == 5);
    auto combined =
        deserializeInfusionCombine(combineBytes.data(), combineBytes.size());
    assert(combined.genus == 4 && combined.grade == 2 &&
           combined.targetPart == 1 && combined.otherPart == 3);

    PlayerReadyPacket ready;
    ready.ready = 1;
    auto readyBytes = serialize(ready);
    assert(deserializePlayerReady(readyBytes.data(), readyBytes.size()).ready ==
           1);

    ShipUpgradePacket upgrade;
    auto upgradeBytes = serialize(upgrade);
    assert(upgradeBytes.size() == 1);
    assert(
        deserializeShipUpgrade(upgradeBytes.data(), upgradeBytes.size()).type ==
        PacketType::ShipUpgrade);

    BuildFieldStationPacket build;
    auto buildBytes = serialize(build);
    assert(buildBytes.size() == 1);
    assert(deserializeBuildFieldStation(buildBytes.data(), buildBytes.size())
               .type == PacketType::BuildFieldStation);

    MatchStatePacket withStations;
    withStations.players.push_back(MatchPlayerState{});
    FieldStationState station;
    station.x = -1234.5f;
    station.y = 678.0f;
    station.builderId = 7;
    withStations.stations.push_back(station);
    auto stationBytes = serialize(withStations);
    MatchStatePacket stationsOut =
        deserializeMatchState(stationBytes.data(), stationBytes.size());
    assert(stationsOut.stations.size() == 1);
    assert(stationsOut.stations[0].x == -1234.5f &&
           stationsOut.stations[0].y == 678.0f &&
           stationsOut.stations[0].builderId == 7);
    assert(stationsOut.players.size() == 1);

    // The instance block (INSTANCE_0.md) round-trips.
    MatchStatePacket run;
    run.instance = 1;
    run.forces = 412;
    run.forcesRequired = 820;
    run.runClock = 431.5f;
    run.doorsOpen = 0x5;
    run.deaths = 3;
    run.finished = 2;
    run.restartIn = 17;
    run.hostId = 3;
    run.exitStage = 2;
    run.exitCountdown = 6;
    run.exitHere = 1;
    run.exitCounted = 3;
    run.exitX = 7947.5f;
    run.exitY = 8690.0f;
    auto runBytes = serialize(run);
    MatchStatePacket runOut =
        deserializeMatchState(runBytes.data(), runBytes.size());
    assert(runOut.instance == 1 && runOut.forces == 412 &&
           runOut.forcesRequired == 820 && runOut.runClock == 431.5f &&
           runOut.doorsOpen == 0x5 && runOut.deaths == 3 &&
           runOut.finished == 2 && runOut.restartIn == 17 &&
           runOut.hostId == 3);
    // The dungeon exit's block (RunExit.h) round-trips.
    assert(runOut.exitStage == 2 && runOut.exitCountdown == 6 &&
           runOut.exitHere == 1 && runOut.exitCounted == 3 &&
           runOut.exitX == 7947.5f && runOut.exitY == 8690.0f);

    AbandonMatchPacket abandon;
    auto abandonBytes = serialize(abandon);
    assert(abandonBytes.size() == 1);
    assert(deserializeAbandonMatch(abandonBytes.data(), abandonBytes.size())
               .type == PacketType::AbandonMatch);

    auto restartBytes = serialize(RestartRunPacket());
    assert(restartBytes.size() == 1);
    assert(deserializeRestartRun(restartBytes.data(), restartBytes.size())
               .type == PacketType::RestartRun);

    CameraMomentPacket moment;
    moment.index = 3;
    moment.elapsed = 2.75f;
    auto momentBytes = serialize(moment);
    assert(momentBytes.size() == CAMERA_MOMENT_BYTES);
    assert(momentBytes[0] == static_cast<uint8_t>(PacketType::CameraMoment));
    auto momentOut =
        deserializeCameraMoment(momentBytes.data(), momentBytes.size());
    assert(momentOut.index == 3 && momentOut.elapsed == 2.75f);

    DebugCommandPacket debug;
    debug.command = static_cast<uint8_t>(DebugCommandKind::SpawnWave);
    debug.arg = 9;
    auto debugBytes = serialize(debug);
    auto debugOut =
        deserializeDebugCommand(debugBytes.data(), debugBytes.size());
    assert(debugOut.command == 3 && debugOut.arg == 9);
  }
}

TEST(StateUpdateSerialization) {
  StateUpdatePacket original;
  original.serverTick = 100;

  PlayerState player1;
  player1.playerId = 1;
  player1.x = 100.5f;
  player1.y = 200.5f;
  player1.vx = 10.0f;
  player1.vy = 20.0f;
  player1.health = 100.0f;
  player1.r = 255;
  player1.g = 0;
  player1.b = 0;
  player1.lastInputSequence = 5;

  PlayerState player2;
  player2.playerId = 2;
  player2.x = 300.5f;
  player2.y = 400.5f;
  player2.vx = -10.0f;
  player2.vy = -20.0f;
  player2.health = 75.0f;
  player2.r = 0;
  player2.g = 255;
  player2.b = 0;
  player2.lastInputSequence = 3;

  original.players.push_back(player1);
  original.players.push_back(player2);

  auto serialized = serialize(original);
  assert(serialized.size() == 7 + (2 * PLAYER_STATE_BYTES));

  auto deserialized =
      deserializeStateUpdate(serialized.data(), serialized.size());
  assert(deserialized.serverTick == 100);
  assert(deserialized.players.size() == 2);

  assert(deserialized.players[0].playerId == 1);
  assert(deserialized.players[0].x == 100.5f);
  assert(deserialized.players[0].y == 200.5f);
  assert(deserialized.players[0].health == 100.0f);
  assert(deserialized.players[0].r == 255);

  assert(deserialized.players[1].playerId == 2);
  assert(deserialized.players[1].x == 300.5f);
  assert(deserialized.players[1].health == 75.0f);
  assert(deserialized.players[1].g == 255);
}

TEST(PlayerJoinedSerialization) {
  PlayerJoinedPacket original;
  original.playerId = 123;
  original.r = 255;
  original.g = 128;
  original.b = 64;

  auto serialized = serialize(original);
  assert(serialized.size() == 8);

  auto deserialized =
      deserializePlayerJoined(serialized.data(), serialized.size());
  assert(deserialized.playerId == 123);
  assert(deserialized.r == 255);
  assert(deserialized.g == 128);
  assert(deserialized.b == 64);
}

TEST(PlayerLeftSerialization) {
  PlayerLeftPacket original;
  original.playerId = 456;

  auto serialized = serialize(original);
  assert(serialized.size() == 5);

  auto deserialized =
      deserializePlayerLeft(serialized.data(), serialized.size());
  assert(deserialized.playerId == 456);
}

TEST(NetworkProtocol_StateUpdate_ZeroPlayers) {
  StateUpdatePacket original;
  original.serverTick = 100;

  auto serialized = serialize(original);
  assert(serialized.size() == 7);

  auto deserialized =
      deserializeStateUpdate(serialized.data(), serialized.size());
  assert(deserialized.serverTick == 100);
  assert(deserialized.players.size() == 0);
}

TEST(NetworkProtocol_StateUpdate_OnePlayer) {
  StateUpdatePacket original;
  original.serverTick = 200;

  PlayerState player;
  player.playerId = 1;
  player.x = 50.0f;
  player.y = 100.0f;
  player.vx = 5.0f;
  player.vy = 10.0f;
  player.health = 100.0f;
  player.r = 255;
  player.g = 0;
  player.b = 0;
  player.lastInputSequence = 10;
  original.players.push_back(player);

  auto serialized = serialize(original);
  auto deserialized =
      deserializeStateUpdate(serialized.data(), serialized.size());
  assert(deserialized.serverTick == 200);
  assert(deserialized.players.size() == 1);
  assert(deserialized.players[0].playerId == 1);
}

TEST(NetworkProtocol_StateUpdate_100Players) {
  StateUpdatePacket original;
  original.serverTick = 500;

  for (int i = 0; i < 100; i++) {
    PlayerState player;
    player.playerId = i;
    player.x = i * 10.0f;
    player.y = i * 20.0f;
    player.vx = 0.0f;
    player.vy = 0.0f;
    player.health = 100.0f;
    player.r = 255;
    player.g = 0;
    player.b = 0;
    player.lastInputSequence = 0;
    original.players.push_back(player);
  }

  auto serialized = serialize(original);
  auto deserialized =
      deserializeStateUpdate(serialized.data(), serialized.size());
  assert(deserialized.serverTick == 500);
  assert(deserialized.players.size() == 100);
}

TEST(NetworkProtocol_StateUpdate_1000Players) {
  StateUpdatePacket original;
  original.serverTick = 1000;

  for (int i = 0; i < 1000; i++) {
    PlayerState player;
    player.playerId = i;
    player.x = i * 1.0f;
    player.y = i * 2.0f;
    player.vx = 0.0f;
    player.vy = 0.0f;
    player.health = 100.0f;
    player.r = 100;
    player.g = 150;
    player.b = 200;
    player.lastInputSequence = 0;
    original.players.push_back(player);
  }

  auto serialized = serialize(original);
  auto deserialized =
      deserializeStateUpdate(serialized.data(), serialized.size());
  assert(deserialized.serverTick == 1000);
  assert(deserialized.players.size() == 1000);
}

// Note: Malformed packet tests removed - Tiger Style approach asserts on
// invalid data The deserializers assert on malformed input rather than handling
// gracefully

TEST(NetworkProtocol_AllPacketTypes_RoundTrip) {
  // Data-driven test for all packet types
  struct PacketTest {
    const char* name;
    void (*testFunc)();
  };

  auto testAttackEnemy = []() {
    AttackEnemyPacket original;
    original.enemyId = 42;
    original.damage = 25.5f;

    auto serialized = serialize(original);
    assert(serialized.size() == 9);  // 1 + 4 + 4
    assert(serialized[0] == static_cast<uint8_t>(PacketType::AttackEnemy));

    auto deserialized =
        deserializeAttackEnemy(serialized.data(), serialized.size());
    assert(deserialized.enemyId == 42);
    assert(floatEqual(deserialized.damage, 25.5f));
  };

  auto testUseItem = []() {
    UseItemPacket original;
    original.slotIndex = 5;

    auto serialized = serialize(original);
    assert(serialized.size() == 2);
    assert(serialized[0] == static_cast<uint8_t>(PacketType::UseItem));

    auto deserialized =
        deserializeUseItem(serialized.data(), serialized.size());
    assert(deserialized.slotIndex == 5);
  };

  auto testEquipItem = []() {
    EquipItemPacket original;
    original.inventorySlot = 3;
    original.equipmentSlot = 1;

    auto serialized = serialize(original);
    assert(serialized.size() == 3);

    auto deserialized =
        deserializeEquipItem(serialized.data(), serialized.size());
    assert(deserialized.inventorySlot == 3);
    assert(deserialized.equipmentSlot == 1);
  };

  auto testItemSpawned = []() {
    ItemSpawnedPacket original;
    original.worldItemId = 100;
    original.itemId = 42;
    original.x = 123.45f;
    original.y = 678.90f;

    auto serialized = serialize(original);
    assert(serialized.size() == 17);

    auto deserialized =
        deserializeItemSpawned(serialized.data(), serialized.size());
    assert(deserialized.worldItemId == 100);
    assert(deserialized.itemId == 42);
    assert(floatEqual(deserialized.x, 123.45f));
    assert(floatEqual(deserialized.y, 678.90f));
  };

  auto testItemPickupRequest = []() {
    ItemPickupRequestPacket original;
    original.worldItemId = 55;

    auto serialized = serialize(original);
    assert(serialized.size() == 5);

    auto deserialized =
        deserializeItemPickupRequest(serialized.data(), serialized.size());
    assert(deserialized.worldItemId == 55);
  };

  auto testItemPickedUp = []() {
    ItemPickedUpPacket original;
    original.worldItemId = 33;
    original.playerId = 77;

    auto serialized = serialize(original);
    assert(serialized.size() == 9);

    auto deserialized =
        deserializeItemPickedUp(serialized.data(), serialized.size());
    assert(deserialized.worldItemId == 33);
    assert(deserialized.playerId == 77);
  };

  auto testInventoryUpdate = []() {
    InventoryUpdatePacket original;
    original.playerId = 123;

    // Add some inventory items
    for (int i = 0; i < 5; i++) {
      original.inventory[i] =
          NetworkItemStack{static_cast<uint32_t>(i + 1), i * 2};
    }

    // Add equipment
    original.equipment[0] = NetworkItemStack{10, 1};
    original.equipment[1] = NetworkItemStack{20, 1};

    auto serialized = serialize(original);
    auto deserialized =
        deserializeInventoryUpdate(serialized.data(), serialized.size());

    assert(deserialized.playerId == 123);
    assert(deserialized.inventory[0].itemId == 1);
    assert(deserialized.inventory[0].quantity == 0);
    assert(deserialized.equipment[0].itemId == 10);
  };

  auto testPlayerDied = []() {
    PlayerDiedPacket original;
    original.playerId = 42;

    auto serialized = serialize(original);
    assert(serialized.size() == 5);  // 1 + 4

    auto deserialized =
        deserializePlayerDied(serialized.data(), serialized.size());
    assert(deserialized.playerId == 42);
  };

  auto testPlayerRespawned = []() {
    PlayerRespawnedPacket original;
    original.playerId = 7;
    original.x = 100.5f;
    original.y = 200.5f;

    auto serialized = serialize(original);
    assert(serialized.size() == 13);  // 1 + 4 + 4 + 4

    auto deserialized =
        deserializePlayerRespawned(serialized.data(), serialized.size());
    assert(deserialized.playerId == 7);
    assert(floatEqual(deserialized.x, 100.5f));
    assert(floatEqual(deserialized.y, 200.5f));
  };

  auto testEnemyStateUpdate = []() {
    EnemyStateUpdatePacket original;

    // Add some enemies
    for (int i = 0; i < 3; i++) {
      NetworkEnemyState enemy;
      enemy.id = i;
      enemy.type = static_cast<uint8_t>(i % 2);  // Alternate types
      enemy.state = static_cast<uint8_t>(i);
      enemy.x = i * 10.0f;
      enemy.y = i * 20.0f;
      enemy.vx = 1.0f;
      enemy.vy = 2.0f;
      enemy.health = 50.0f;
      enemy.maxHealth = 100.0f;
      // Aggro: enemy i is on hero 7 with i threat entries.
      enemy.targetId = 7;
      enemy.mob = static_cast<uint8_t>(i + 1);  // instance mob kind
      enemy.worn = static_cast<uint8_t>(0x48 + i);
      enemy.threatCount = static_cast<uint8_t>(i);
      for (int t = 0; t < i; t++) {
        enemy.threatPlayer[t] = 7 + t;
        enemy.threat[t] = static_cast<uint16_t>(300 - t * 100);
      }
      original.enemies.push_back(enemy);
    }

    auto serialized = serialize(original);
    assert(serialized.size() ==
           3 + 3 * ENEMY_STATE_BYTES + 3 * ENEMY_THREAT_BYTES);
    auto deserialized =
        deserializeEnemyStateUpdate(serialized.data(), serialized.size());

    assert(deserialized.enemies.size() == 3);
    assert(deserialized.enemies[0].id == 0);
    assert(floatEqual(deserialized.enemies[1].x, 10.0f));
    assert(floatEqual(deserialized.enemies[2].health, 50.0f));
    assert(deserialized.enemies[0].threatCount == 0);
    assert(deserialized.enemies[2].targetId == 7);
    assert(deserialized.enemies[1].worn == 0x49);
    assert(deserialized.enemies[2].threatCount == 2);
    assert(deserialized.enemies[2].threatPlayer[1] == 8);
    assert(deserialized.enemies[2].threat[1] == 200);
    assert(deserialized.enemies[2].threatOf(7) == 300.0f);
    assert(deserialized.enemies[0].mob == 1 && deserialized.enemies[2].mob == 3);
  };

  auto testEnemyDied = []() {
    EnemyDiedPacket original;
    original.enemyId = 99;
    original.killerId = 5;

    auto serialized = serialize(original);
    assert(serialized.size() == 9);  // 1 + 4 + 4

    auto deserialized =
        deserializeEnemyDied(serialized.data(), serialized.size());
    assert(deserialized.enemyId == 99);
    assert(deserialized.killerId == 5);
  };

  PacketTest tests[] = {
      {"AttackEnemy", testAttackEnemy},
      {"UseItem", testUseItem},
      {"EquipItem", testEquipItem},
      {"ItemSpawned", testItemSpawned},
      {"ItemPickupRequest", testItemPickupRequest},
      {"ItemPickedUp", testItemPickedUp},
      {"InventoryUpdate", testInventoryUpdate},
      {"PlayerDied", testPlayerDied},
      {"PlayerRespawned", testPlayerRespawned},
      {"EnemyStateUpdate", testEnemyStateUpdate},
      {"EnemyDied", testEnemyDied},
  };

  for (const auto& test : tests) {
    test.testFunc();
  }
}

TEST(NetworkProtocol_BoundaryValues) {
  // Test with maximum/minimum values
  struct BoundaryTest {
    const char* name;
    void (*testFunc)();
  };

  auto testMaxUint32 = []() {
    PlayerJoinedPacket original;
    original.playerId = UINT32_MAX;
    original.r = 255;
    original.g = 255;
    original.b = 255;

    auto serialized = serialize(original);
    auto deserialized =
        deserializePlayerJoined(serialized.data(), serialized.size());
    assert(deserialized.playerId == UINT32_MAX);
  };

  auto testMaxFloat = []() {
    StateUpdatePacket original;
    original.serverTick = 0;

    PlayerState player;
    player.playerId = 1;
    player.x = 99999.99f;
    player.y = -99999.99f;
    player.vx = 1000.0f;
    player.vy = -1000.0f;
    player.health = 10000.0f;
    player.r = 255;
    player.g = 255;
    player.b = 255;
    player.lastInputSequence = UINT32_MAX;
    original.players.push_back(player);

    auto serialized = serialize(original);
    auto deserialized =
        deserializeStateUpdate(serialized.data(), serialized.size());
    assert(deserialized.players[0].x == 99999.99f);
    assert(deserialized.players[0].y == -99999.99f);
  };

  auto testZeroValues = []() {
    StateUpdatePacket original;
    original.serverTick = 0;

    PlayerState player;
    player.playerId = 0;
    player.x = 0.0f;
    player.y = 0.0f;
    player.vx = 0.0f;
    player.vy = 0.0f;
    player.health = 0.0f;
    player.r = 0;
    player.g = 0;
    player.b = 0;
    player.lastInputSequence = 0;
    original.players.push_back(player);

    auto serialized = serialize(original);
    auto deserialized =
        deserializeStateUpdate(serialized.data(), serialized.size());
    assert(deserialized.players[0].playerId == 0);
    assert(deserialized.players[0].x == 0.0f);
    assert(deserialized.players[0].health == 0.0f);
  };

  BoundaryTest tests[] = {
      {"MaxUint32", testMaxUint32},
      {"MaxFloat", testMaxFloat},
      {"ZeroValues", testZeroValues},
  };

  for (const auto& test : tests) {
    test.testFunc();
  }
}

// The run recap: every field survives, the biggest one is the size the
// protocol says, and an empty one is the header alone.
void test_RunRecapRoundTrip() {
  RunRecapPacket p;
  p.run = 513;
  p.epoch = 0xDEADBEEFu;
  p.clock = 1234.5f;
  p.deaths = 11;
  p.crewDamage = 0xFFFFFFF0u;
  p.crewHealing = 0xFFFFFFF1u;
  p.more = 200;
  for (int i = 0; i < RUN_RECAP_MAX_ROWS; i++) {
    RunRecapRow r;
    r.playerId = 1000u + i;
    r.characterId = static_cast<uint8_t>(i + 1);
    r.cpu = i % 2;
    r.deaths = static_cast<uint8_t>(i);
    r.damage = 4000000000u + i;  // the biggest numbers a count can be
    r.healing = 0xFFFFFFFFu - i;
    p.rows.push_back(r);
  }
  for (int i = 0; i < RUN_RECAP_MAX_MOMENTS; i++) {
    RunRecapMoment m;
    m.kind = static_cast<uint8_t>(i + 1);
    m.heroId = 1000u + i;
    m.count = static_cast<uint16_t>(65535 - i);
    m.value = static_cast<uint16_t>(40000 + i);
    m.tenths = static_cast<uint16_t>(123 + i);
    p.moments.push_back(m);
  }
  const std::vector<uint8_t> bytes = serialize(p);
  assert(bytes.size() == RUN_RECAP_MAX_BYTES);
  assert(RUN_RECAP_MAX_BYTES == 188);  // bounded: one packet, never fragmented
  const RunRecapPacket q = deserializeRunRecap(bytes.data(), bytes.size());
  assert(q.run == 513 && q.clock == 1234.5f && q.deaths == 11);
  assert(q.epoch == 0xDEADBEEFu && q.more == 200);
  assert(q.crewDamage == 0xFFFFFFF0u && q.crewHealing == 0xFFFFFFF1u);
  assert(q.rows.size() == p.rows.size() && q.moments.size() == p.moments.size());
  for (size_t i = 0; i < p.rows.size(); i++) {
    assert(q.rows[i].playerId == p.rows[i].playerId);
    assert(q.rows[i].characterId == p.rows[i].characterId);
    assert(q.rows[i].cpu == p.rows[i].cpu);
    assert(q.rows[i].deaths == p.rows[i].deaths);
    assert(q.rows[i].damage == p.rows[i].damage);
    assert(q.rows[i].healing == p.rows[i].healing);
  }
  for (size_t i = 0; i < p.moments.size(); i++) {
    assert(q.moments[i].kind == p.moments[i].kind);
    assert(q.moments[i].heroId == p.moments[i].heroId);
    assert(q.moments[i].count == p.moments[i].count);
    assert(q.moments[i].value == p.moments[i].value);
    assert(q.moments[i].tenths == p.moments[i].tenths);
  }
  RunRecapPacket empty;
  const std::vector<uint8_t> small = serialize(empty);
  assert(small.size() == RUN_RECAP_HEAD);
  const RunRecapPacket e = deserializeRunRecap(small.data(), small.size());
  assert(e.rows.empty() && e.moments.empty() && e.clock == 0.0f);
}

int main() {
  Logger::init();
  test_RunRecapRoundTrip();

  test_ClientInputSerialization();
  test_ArenaPlayerStateRoundTrip();
  test_HelpPingRoundTrip();
  test_TerminalPacketsRoundTrip();
  test_MapInfoRoundTrip();
  test_LobbyCursorRoundTrip();
  test_MeterLedgerRoundTrip();
  test_RejoinPacketsRoundTrip();
  test_CombatLogRoundTrip();
  test_ArenaPacketsRoundTrip();
  test_StateUpdateSerialization();
  test_PlayerJoinedSerialization();
  test_PlayerLeftSerialization();
  test_NetworkProtocol_StateUpdate_ZeroPlayers();
  test_NetworkProtocol_StateUpdate_OnePlayer();
  test_NetworkProtocol_StateUpdate_100Players();
  test_NetworkProtocol_StateUpdate_1000Players();
  test_NetworkProtocol_AllPacketTypes_RoundTrip();
  test_NetworkProtocol_BoundaryValues();

  return 0;
}
