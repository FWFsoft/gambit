// Crew personal space (playtest: heroes bunched into one blob).
#undef NDEBUG
#include <cassert>
#include <cmath>
#include <iostream>
#include <unordered_map>

#include "CrewSpacing.h"

namespace {

constexpr float TICK_MS = 1000.0f / 60.0f;

Player hero(uint32_t id, float x, float y) {
  Player p;
  p.id = id;
  p.characterId = 1;
  p.health = 100.0f;
  p.x = x;
  p.y = y;
  return p;
}

float gap(std::unordered_map<uint32_t, Player>& players, uint32_t a,
          uint32_t b) {
  return std::hypot(players[a].x - players[b].x, players[a].y - players[b].y);
}

void run(std::unordered_map<uint32_t, Player>& players, float ms,
         uint32_t cpuFrom = 100, uint32_t frozen = 0) {
  for (float t = 0.0f; t < ms; t += TICK_MS) {
    spaceCrew(
        players, TICK_MS, [&](uint32_t id) { return id >= cpuFrom; },
        [&](const Player& p) { return p.id != frozen; },
        [](float&, float& y) { return y < 1000.0f; });
  }
}

void test_StackedHeroesSpreadToTheSpacing() {
  std::unordered_map<uint32_t, Player> players{
      {1, hero(1, 0, 0)}, {2, hero(2, 0, 0)}, {3, hero(3, 5, 0)}};
  run(players, 2000.0f);
  const float want = Arena::Tuning::CREW_SPACING_PX - 1.0f;
  assert(gap(players, 1, 2) >= want);
  assert(gap(players, 1, 3) >= want);
  assert(gap(players, 2, 3) >= want);
}

void test_PushIsGentle() {
  std::unordered_map<uint32_t, Player> players{{1, hero(1, 0, 0)},
                                               {2, hero(2, 1, 0)}};
  run(players, TICK_MS);
  const float maxStep =
      Arena::Tuning::CREW_SPACING_PUSH_PX_S * TICK_MS / 1000.0f + 0.01f;
  assert(std::abs(players[1].x) <= maxStep);
  assert(std::abs(players[2].x - 1.0f) <= maxStep);
}

void test_CpuGivesWayToAHuman() {
  std::unordered_map<uint32_t, Player> players{{1, hero(1, 0, 0)},
                                               {100, hero(100, 10, 0)}};
  run(players, 1000.0f);
  assert(players[1].x == 0.0f && players[1].y == 0.0f);
  assert(gap(players, 1, 100) >= Arena::Tuning::CREW_SPACING_PX - 1.0f);
}

void test_FarApartDeadFrozenAndWallsHold() {
  std::unordered_map<uint32_t, Player> players{
      {1, hero(1, 0, 0)}, {2, hero(2, 200, 0)}, {3, hero(3, 200, 10)}};
  players[3].health = 0.0f;  // dead: no push either way
  run(players, 500.0f);
  assert(players[1].x == 0.0f && players[2].x == 200.0f);
  assert(players[3].y == 10.0f);

  // A stunned hero holds; the other still steps away.
  std::unordered_map<uint32_t, Player> pair{{1, hero(1, 0, 0)},
                                            {2, hero(2, 10, 0)}};
  run(pair, 1000.0f, 100, 1);
  assert(pair[1].x == 0.0f && pair[2].x > 10.0f);

  // Never into a wall (placeOk refuses y >= 1000).
  std::unordered_map<uint32_t, Player> wall{{1, hero(1, 0, 990)},
                                            {2, hero(2, 0, 980)}};
  run(wall, 1000.0f);
  assert(wall[1].y < 1000.0f);
}

}  // namespace

int main() {
  test_StackedHeroesSpreadToTheSpacing();
  test_PushIsGentle();
  test_CpuGivesWayToAHuman();
  test_FarApartDeadFrozenAndWallsHold();
  std::cout << "Crew spacing tests passed" << std::endl;
  return 0;
}
