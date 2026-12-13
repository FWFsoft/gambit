#pragma once

#include <algorithm>
#include <random>

#include "ArenaData.h"

// F6 (#119): which enemy questions join a pack. Pure functions so the
// rules are testable without a match; MatchDirector::addQuestions places
// and announces what these pick.
namespace Arena {

// How many questions join a pack: every raid brings one, and a second with
// QUESTION_SECOND_CHANCE; a stray pack brings one with QUESTION_STRAY_CHANCE.
// Never more than QUESTION_MAX_LIVE alive. `roll` is uniform in [0, 1).
inline int questionCount(int round, bool raid, float roll, int live) {
  round = std::clamp(round, 1, Tuning::ROUND_COUNT);
  int count = raid ? 1 + (roll < Tuning::QUESTION_SECOND_CHANCE[round - 1])
                   : (roll < Tuning::QUESTION_STRAY_CHANCE[round - 1] ? 1 : 0);
  return std::max(0, std::min(count, Tuning::QUESTION_MAX_LIVE - live));
}

// Whether a question may come with this pack at all. Past the last round
// is the boss fight: nothing marches on the ship there.
inline bool questionFits(const QuestionDef& q, int round, bool raid) {
  if (q.marchesOnShip && round > Tuning::ROUND_COUNT) return false;
  return (raid || q.inStrays) && round >= q.firstRound;
}

// Picks a question for a pack, or EnemyKind::Count if none fits.
// - Never `pickedThisPack` (no pack asks the same question twice).
// - Rotate the spotlight: prefer an archetype other than the one the last
//   question (and this pack's first) asked; failing that, any question but
//   the last; failing that, the last one again rather than none.
// - Archetype first, then a question of theirs: each archetype with a
//   fitting question is equally likely, so the Playmaker (two questions)
//   is not asked twice as often as the others.
// - Never `excluded` either: a question this spot cannot answer (a Magnarok
//   Burner with no water within reach, #126).
template <typename Rng>
EnemyKind pickQuestion(int round, bool raid, EnemyKind last,
                       EnemyKind pickedThisPack, Rng& rng,
                       EnemyKind excluded = EnemyKind::Count) {
  auto roleOf = [](EnemyKind k, Archetype& out) {
    const QuestionDef* q = questionFor(k);
    if (q) out = q->answeredBy;
    return q != nullptr;
  };
  Archetype lastRole{}, packRole{};
  bool hasLastRole = roleOf(last, lastRole);
  bool hasPackRole = roleOf(pickedThisPack, packRole);
  // strictness 2: new archetype; 1: new question; 0: anything but the pack's.
  auto candidates = [&](int strictness, EnemyKind* out) {
    int n = 0;
    for (const QuestionDef& q : QUESTIONS) {
      if (!questionFits(q, round, raid)) continue;
      if (q.kind == pickedThisPack || q.kind == excluded) continue;
      if (strictness >= 1 && q.kind == last) continue;
      if (strictness >= 2 && ((hasLastRole && q.answeredBy == lastRole) ||
                              (hasPackRole && q.answeredBy == packRole))) {
        continue;
      }
      out[n++] = q.kind;
    }
    return n;
  };
  EnemyKind fits[QUESTION_COUNT];
  int n = 0;
  for (int strictness = 2; strictness >= 0 && n == 0; strictness--) {
    n = candidates(strictness, fits);
  }
  if (n == 0) return EnemyKind::Count;

  // Archetypes among the candidates, in table order.
  Archetype roles[QUESTION_COUNT];
  int roleCount = 0;
  for (int i = 0; i < n; i++) {
    Archetype a = questionFor(fits[i])->answeredBy;
    if (std::find(roles, roles + roleCount, a) == roles + roleCount) {
      roles[roleCount++] = a;
    }
  }
  Archetype role =
      roles[std::uniform_int_distribution<int>(0, roleCount - 1)(rng)];
  EnemyKind ofRole[QUESTION_COUNT];
  int m = 0;
  for (int i = 0; i < n; i++) {
    if (questionFor(fits[i])->answeredBy == role) ofRole[m++] = fits[i];
  }
  return ofRole[std::uniform_int_distribution<int>(0, m - 1)(rng)];
}

}  // namespace Arena
