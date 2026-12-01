// F6 (#119): which enemy questions join raids and stray packs.
#undef NDEBUG
#include <cassert>
#include <iostream>
#include <map>
#include <random>

#include "QuestionMix.h"

using Arena::Archetype;
using Arena::EnemyKind;

namespace {

constexpr EnemyKind NONE = EnemyKind::Count;

void test_CountScalesWithRoundAndCapsLive() {
  using namespace Arena::Tuning;
  // Raids always bring one; the second follows the round's chance.
  assert(Arena::questionCount(1, true, 0.0f, 0) ==
         1 + (QUESTION_SECOND_CHANCE[0] > 0.0f));
  assert(Arena::questionCount(1, true, 0.999f, 0) == 1);
  assert(Arena::questionCount(3, true, 0.0f, 0) == 2);
  // Strays sometimes bring one, never two.
  assert(Arena::questionCount(2, false, 0.0f, 0) == 1);
  assert(Arena::questionCount(2, false, 0.999f, 0) == 0);
  // Never past the live cap, even for a raid.
  assert(Arena::questionCount(3, true, 0.0f, QUESTION_MAX_LIVE - 1) == 1);
  assert(Arena::questionCount(3, true, 0.0f, QUESTION_MAX_LIVE) == 0);
  assert(Arena::questionCount(3, true, 0.0f, QUESTION_MAX_LIVE + 2) == 0);
  // The boss fight counts as the last round.
  assert(Arena::questionCount(4, true, 0.0f, 0) == 2);
}

void test_RoundAndRaidGates() {
  std::mt19937 rng(1);
  int strayBehemoths = 0;
  for (int i = 0; i < 500; i++) {
    // The Behemoth and the Diver: not before round 2, raid or stray.
    EnemyKind r1 = Arena::pickQuestion(1, true, NONE, NONE, rng);
    assert(r1 != EnemyKind::VenoxaridBehemoth);
    assert(r1 != EnemyKind::VenoxaridDiver);
    EnemyKind r1Stray = Arena::pickQuestion(1, false, NONE, NONE, rng);
    assert(r1Stray != EnemyKind::VenoxaridBehemoth);
    assert(r1Stray != EnemyKind::VenoxaridDiver);
    // From round 2 the Behemoth joins stray packs too, so the Defender's
    // question is not raid-only.
    EnemyKind stray = Arena::pickQuestion(3, false, NONE, NONE, rng);
    assert(Arena::questionFor(stray) != nullptr);
    if (stray == EnemyKind::VenoxaridBehemoth) strayBehemoths++;
  }
  // Four archetypes fit a round-3 stray: the Defender's is about a quarter.
  assert(strayBehemoths > 500 / 4 - 50 && strayBehemoths < 500 / 4 + 50);
  // The boss fight's packs never bring a Behemoth: the ship cannot be
  // attacked there, so it would only stand still.
  for (int i = 0; i < 500; i++) {
    EnemyKind boss =
        Arena::pickQuestion(Arena::Tuning::ROUND_COUNT + 1, false, NONE, NONE,
                            rng);
    assert(boss != EnemyKind::VenoxaridBehemoth);
    assert(Arena::questionFor(boss) != nullptr);
  }
  // Every question can come with a stray pack from its first round on.
  for (const Arena::QuestionDef& q : Arena::QUESTIONS) {
    assert(Arena::questionFits(q, q.firstRound, false));
    assert(!Arena::questionFits(q, q.firstRound - 1, false));
  }
}

void test_NoRepeatsBackToBackOrInOnePack() {
  std::mt19937 rng(2);
  EnemyKind last = NONE;
  for (int i = 0; i < 2000; i++) {
    EnemyKind first = Arena::pickQuestion(3, true, last, NONE, rng);
    assert(first != last);
    EnemyKind second = Arena::pickQuestion(3, true, first, first, rng);
    assert(second != first);
    // Two questions in one pack ask two different heroes.
    assert(Arena::questionFor(second)->answeredBy !=
           Arena::questionFor(first)->answeredBy);
    last = second;
  }
}

void test_ExclusionsLeaveTheOneThatFits() {
  // Round 1 strays: Channeler, Juggernaut, Warden fit. With two of them
  // excluded (picked + last) the third is the only answer. (The fallback
  // to repeating the last question needs a table of two; with five
  // questions it cannot trigger, but it stays as a guard.)
  std::mt19937 rng(3);
  for (int i = 0; i < 50; i++) {
    EnemyKind k = Arena::pickQuestion(1, false, EnemyKind::VenoxaridChanneler,
                                      EnemyKind::VenoxaridJuggernaut, rng);
    assert(k == EnemyKind::VenoxaridWarden);
  }
}

void test_EveryArchetypeIsAskedEvenly() {
  // Archetype first: the Playmaker has two questions but is not asked
  // twice as often. Round 3 raids: all four archetypes fit.
  std::mt19937 rng(4);
  std::map<Archetype, int> asked;
  std::map<EnemyKind, int> kinds;
  EnemyKind last = NONE;
  const int N = 40000;
  for (int i = 0; i < N; i++) {
    EnemyKind k = Arena::pickQuestion(3, true, last, NONE, rng);
    // The spotlight rotates: never the same archetype twice running.
    if (last != NONE) {
      assert(Arena::questionFor(k)->answeredBy !=
             Arena::questionFor(last)->answeredBy);
    }
    asked[Arena::questionFor(k)->answeredBy]++;
    kinds[k]++;
    last = k;
  }
  assert(asked.size() == 4);
  for (const auto& [role, n] : asked) {
    // About a quarter each.
    assert(n > N * 0.23 && n < N * 0.27);
  }
  // Both Playmaker questions come up.
  assert(kinds[EnemyKind::VenoxaridChanneler] > N / 20);
  assert(kinds[EnemyKind::VenoxaridDiver] > N / 20);
}

}  // namespace

int main() {
  test_CountScalesWithRoundAndCapsLive();
  test_RoundAndRaidGates();
  test_NoRepeatsBackToBackOrInOnePack();
  test_ExclusionsLeaveTheOneThatFits();
  test_EveryArchetypeIsAskedEvenly();
  std::cout << "Question mix tests passed" << std::endl;
  return 0;
}
