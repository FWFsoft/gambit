// The meters' book (MeterBook.h): fights, segments and sources.
#include <cassert>
#include <string>

#include "Logger.h"
#include "MeterBook.h"
#include "test_utils.h"

using Meters::Book;
using Meters::Segment;
using Meters::Stat;

namespace {
MeterLedgerPacket ledger(uint32_t hero, uint16_t run) {
  MeterLedgerPacket p;
  p.heroId = hero;
  p.run = run;
  return p;
}
}  // namespace

TEST(MeterBookFightsAndOverall) {
  Book book;
  // The run starts: everyone at zero, no fight yet.
  book.setLedger(ledger(1, 1), 0.0f);
  book.setLedger(ledger(2, 1), 0.0f);
  assert(!book.any());
  assert(book.rows(Stat::Damage, Segment::Current, 0.0f).empty());

  // Fight one: hero 1 hits for 300 with slot 0 and 100 with slot 2.
  MeterLedgerPacket a = ledger(1, 1);
  a.damage[0] = 300;
  a.damage[2] = 100;
  a.threat[0] = 600;
  book.setLedger(a, 10.0f);
  MeterLedgerPacket b = ledger(2, 1);
  b.healing[1] = 50;
  book.setLedger(b, 12.0f);
  book.addTaken(2, "Brood Overlord: Slam", 80.0f, 13.0f);
  assert(book.live(14.0f));
  auto rows = book.rows(Stat::Damage, Segment::Current, 14.0f);
  assert(rows.size() == 1 && rows[0].heroId == 1 && rows[0].value == 400.0f);
  // DPS over the fight so far: 4 s.
  assert(floatEqual(book.value(1, Stat::Dps, Segment::Current, 14.0f), 100.0f));
  auto src = book.sources(1, Stat::Damage, Segment::Current, 14.0f);
  assert(src.size() == 2 && src[0].slot == 0 && src[0].value == 300.0f);
  assert(src[1].slot == 2);
  auto taken = book.sources(2, Stat::Taken, Segment::Current, 14.0f);
  assert(taken.size() == 1 && taken[0].slot == -1 &&
         taken[0].name == "Brood Overlord: Slam" && taken[0].value == 80.0f);
  assert(book.value(1, Stat::Threat, Segment::Current, 14.0f) == 600.0f);

  // Quiet: the fight froze at 13 s (3 s long) and stays up.
  assert(!book.live(30.0f));
  assert(floatEqual(book.seconds(Segment::Current, 30.0f), 3.0f));
  assert(book.value(1, Stat::Damage, Segment::Current, 30.0f) == 400.0f);

  // Fight two: only what is new counts for Current; Overall has both.
  a.damage[0] = 500;
  a.interrupts[3] = 1;
  book.setLedger(a, 40.0f);
  book.addTaken(2, "Brood Overlord: Slam", 20.0f, 42.0f);
  assert(book.value(1, Stat::Damage, Segment::Current, 42.0f) == 200.0f);
  assert(book.value(1, Stat::Damage, Segment::Overall, 42.0f) == 600.0f);
  assert(book.value(1, Stat::Interrupts, Segment::Current, 42.0f) == 1.0f);
  assert(book.value(2, Stat::Taken, Segment::Current, 42.0f) == 20.0f);
  assert(book.value(2, Stat::Taken, Segment::Overall, 42.0f) == 100.0f);
  assert(book.rows(Stat::Healing, Segment::Current, 42.0f).empty());
  assert(book.rows(Stat::Healing, Segment::Overall, 42.0f).size() == 1);
  // Overall time is the fights added up, not the gap between them.
  assert(floatEqual(book.seconds(Segment::Overall, 42.0f), 5.0f));
  assert(floatEqual(book.value(1, Stat::Dps, Segment::Overall, 42.0f),
                    120.0f));
}

TEST(MeterBookNewRunStartsOver) {
  Book book;
  MeterLedgerPacket a = ledger(1, 4);
  book.setLedger(a, 0.0f);
  a.damage[0] = 900;
  book.setLedger(a, 1.0f);
  book.addTaken(1, "Hexer", 30.0f, 1.5f);
  assert(book.value(1, Stat::Damage, Segment::Overall, 2.0f) == 900.0f);
  book.setLedger(ledger(1, 5), 3.0f);
  assert(!book.any());
  assert(book.value(1, Stat::Damage, Segment::Overall, 3.0f) == 0.0f);
  assert(book.value(1, Stat::Taken, Segment::Overall, 3.0f) == 0.0f);
}

TEST(MeterBookJoiningMidRunIsNotAFight) {
  // A client that joins late hears big totals first: that is where the
  // heroes stand, not a fight.
  Book book;
  MeterLedgerPacket a = ledger(1, 2);
  a.damage[0] = 5000;
  book.setLedger(a, 0.0f);
  assert(!book.any());
  assert(book.value(1, Stat::Damage, Segment::Overall, 0.0f) == 5000.0f);
  a.damage[0] = 5100;
  book.setLedger(a, 1.0f);
  assert(book.value(1, Stat::Damage, Segment::Current, 1.0f) == 100.0f);
}

int main() {
  Logger::init();
  test_MeterBookFightsAndOverall();
  test_MeterBookNewRunStartsOver();
  test_MeterBookJoiningMidRunIsNotAFight();
  return 0;
}
