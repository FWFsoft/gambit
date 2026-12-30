#include "HeroTutorial.h"

#include <algorithm>
#include <cassert>
#include <cmath>

#include "AbilitySystem.h"
#include "AimedCast.h"
#include "EffectManager.h"
#include "EnemySystem.h"
#include "Ground.h"
#include "Logger.h"
#include "NetworkProtocol.h"
#include "PadState.h"

namespace HeroTutorial {

namespace {

constexpr uint32_t FRIEND_ID = 900021;  // far above real client ids
constexpr float GOOD_MS = 1100.0f;
constexpr float AGAIN_MS = 1400.0f;
// Practice gives this many times the guided time: nobody is holding the
// clock for you.
constexpr float PRACTICE_TIME = 2.5f;

using detail::shown;
Command asked = Command::None;

bool slotFree(const Player& self, int slot) {
  const Arena::KitInfo* kit = Arena::kitInfo(self.characterId);
  assert(kit);
  const Arena::AbilityInfo* info = Arena::slotAbility(*kit, slot);
  assert(info && "a lesson for a button the hero does not have");
  if (slot == 0) return self.castSlot < 0;
  return self.cooldownMs[slot] <= 0.0f && self.forcedMs <= 0.0f &&
         self.actionLockMs <= 0.0f && self.castSlot < 0 &&
         (!info->onGcd || self.gcdMs <= 0.0f);
}

Goal usedGoal(int slot) {
  Goal g;
  g.slot = slot;
  return g;
}

}  // namespace

void request(Command command) { asked = command; }

Director::Director(const World& w) : world(w) {
  assert(world.players && world.enemies && world.abilities);
  shown = View{};
  asked = Command::None;
}

Director::~Director() { shown = View{}; }

Player* Director::hero() const {
  auto it = world.players->find(heroId);
  return it == world.players->end() ? nullptr : &it->second;
}

const Lesson* Director::lesson() const {
  const std::vector<Lesson>& all = lessons(characterId);
  if (lessonIndex < 0 || lessonIndex >= static_cast<int>(all.size())) {
    return nullptr;
  }
  return &all[static_cast<size_t>(lessonIndex)];
}

const Scene* Director::current() const {
  const Lesson* l = lesson();
  if (!l) return nullptr;
  assert(sceneIndex >= 0 && sceneIndex < static_cast<int>(l->scenes.size()));
  return &l->scenes[static_cast<size_t>(sceneIndex)];
}

const Step& Director::step() const {
  const Scene* scene = current();
  assert(scene && stepIndex < static_cast<int>(scene->steps.size()));
  return scene->steps[static_cast<size_t>(stepIndex)];
}

uint32_t Director::friendId(int index) const {
  return FRIEND_ID + static_cast<uint32_t>(index);
}

void Director::start(int lesson, bool inPractice, int scene) {
  lessonIndex = lesson;
  sceneIndex = scene;
  practice = inPractice;
  cleanOnes = 0;
  if (!current()) {
    enter(Phase::Finished);
    return;
  }
  build();
}

// The scene from the top: the hero, the enemies and the crew just as the
// lesson says, every time.
void Director::build() {
  const Scene* scene = current();
  Player* self = hero();
  assert(scene && self);
  // Practice alternates sides, so it is the moment that is learned and not
  // where the cursor goes.
  mirrored = practice && cleanOnes % 2 == 1;
  const float side = mirrored ? -1.0f : 1.0f;

  world.enemies->despawnAll(true);
  world.abilities->clearTransient();
  EffectManager& effects = world.abilities->effects();
  effects.clearEntity(self->id, false);
  self->x = world.x;
  self->y = world.y;
  self->vx = self->vy = 0.0f;
  self->deathTime = 0.0f;
  self->deathSeen = false;
  self->maxHealth = Arena::kitInfo(characterId)->maxHealth;
  self->health = self->maxHealth * scene->hp;
  world.abilities->resetPlayerForRound(*self);

  for (int i = 0; i < 4; i++) {
    const uint32_t id = friendId(i);
    if (i >= static_cast<int>(scene->friends.size())) {
      if (world.players->count(id)) world.removeAlly(id);
      continue;
    }
    const Friend& f = scene->friends[static_cast<size_t>(i)];
    auto it = world.players->find(id);
    if (it != world.players->end() && it->second.characterId != f.hero) {
      world.removeAlly(id);
      it = world.players->end();
    }
    if (it == world.players->end()) {
      world.addAlly(id, f.hero, world.x + side * f.x, world.y + f.y);
    }
    Player& ally = world.players->at(id);
    effects.clearEntity(id, false);
    ally.x = world.x + side * f.x;
    ally.y = world.y + f.y;
    ally.vx = ally.vy = 0.0f;
    ally.deathTime = 0.0f;
    ally.deathSeen = false;
    ally.soulSpent = false;
    world.abilities->resetPlayerForRound(ally);
    ally.health = f.down ? 0.0f : ally.maxHealth * f.hp;
    if (f.down) ally.deathSeen = true;
    if (f.stacks > 0) {
      world.abilities->applyToPlayer(ally, f.debuff, f.stacks, 0, 60000.0f);
    }
  }

  foeIds.clear();
  for (const Foe& f : scene->foes) {
    EnemySystem::SpawnOptions options;
    options.elite = f.elite;
    options.healthScale = f.health;
    options.damageScale = f.damage;
    const uint32_t id = world.enemies->spawn(f.kind, world.x + side * f.x,
                                             world.y + f.y, options);
    Enemy* e = world.enemies->find(id);
    assert(e);
    if (f.hexer) {
      e->packRole = Arena::PackRole::Hexer;
      e->maxHealth = Arena::Tuning::HEXER_HEALTH * f.health *
                     Arena::Tuning::ENEMY_HEALTH_SCALE;
    }
    e->health = e->maxHealth * f.hp;
    e->poise = e->poiseMax() * f.poise;
    e->script.on = true;
    e->script.act = f.act;
    e->script.targetId = f.on < 0 ? self->id : friendId(f.on);
    e->script.timerMs = f.firstMs;
    e->script.everyMs = f.everyMs;
    e->script.chase = f.chase;
    e->targetPlayerId = e->script.targetId;
    e->cooldownMs = 0.0f;
    foeIds.push_back(id);
  }

  Kit* kit = world.abilities->kitFor(*self);
  assert(kit);
  for (const Var& var : scene->vars) {
    if (var.what == "cooling") { // this button was just used
      self->cooldownMs[static_cast<int>(var.value)] = 6000.0f;
      continue;
    }
    uint32_t about = 0;
    if (var.about.who == Who::Foe) about = foeId(var.about.index);
    if (var.about.who == Who::Ally) about = friendId(var.about.index);
    if (var.about.who == Who::Self) about = self->id;
    kit->tutorialSet(*world.abilities, *self, var.what, var.value, about);
  }

  dripMs = 0.0f;
  stepIndex = 0;
  skipTalk();
  wake();
  armGoals();
  enter(Phase::Play);
}

// Practice is for playing: the talk was the first time round.
void Director::skipTalk() {
  const int count = static_cast<int>(current()->steps.size());
  while (practice && stepIndex < count &&
         current()->steps[static_cast<size_t>(stepIndex)].talk) {
    stepIndex++;
  }
}

// Enemies wait for the step that pulls them.
void Director::wake() {
  const Scene *scene = current();
  for (size_t i = 0; i < scene->foes.size(); i++) {
    const Foe &f = scene->foes[i];
    if (f.wakes == 0)
      continue;
    Enemy *e = world.enemies->find(foeId(static_cast<int>(i)));
    if (!e)
      continue;
    const bool up = stepIndex >= f.wakes;
    if (up && e->script.act == f.act)
      continue;
    e->script.act = up ? f.act : Act::Stand;
    e->script.chase = up && f.chase;
  }
}

void Director::enter(Phase phase) {
  if (phase == Phase::Hold)
    padHeld = true;
  shown.phase = phase;
  clockMs = 0.0f;
}

float Director::reading(const Goal& goal) const {
  const AbilitySystem& sys = *world.abilities;
  const auto ledger = sys.ledgers().find(heroId);
  const AbilitySystem::Ledger* l =
      ledger == sys.ledgers().end() ? nullptr : &ledger->second;
  switch (goal.kind) {
    case Goal::Kind::Used: {
      auto it = sys.slotUses.find(heroId);
      return it == sys.slotUses.end()
                 ? 0.0f
                 : static_cast<float>(
                       it->second[static_cast<size_t>(goal.slot)]);
    }
    case Goal::Kind::Noted: {
      if (!l) return 0.0f;
      auto it = l->kit.find(goal.note);
      return it == l->kit.end() ? 0.0f : it->second;
    }
    case Goal::Kind::Stopped: {
      int stopped = 0;
      for (int i = 0; l && i < AbilitySystem::Ledger::N; i++) {
        stopped += l->kicksHard[i] + l->kicksSoft[i];
      }
      return static_cast<float>(stopped);
    }
    case Goal::Kind::Broke: {
      int broke = 0;
      for (int i = 0; l && i < AbilitySystem::Ledger::N; i++) {
        broke += l->breaks[i];
      }
      return static_cast<float>(broke);
    }
    default:
      return 0.0f;
  }
}

void Director::armGoals() {
  const Step& s = step();
  goalMet.assign(s.goals.size(), false);
  goalBase.clear();
  for (const Goal& goal : s.goals) goalBase.push_back(reading(goal));
  wrongBase.clear();
  for (int slot : s.wrong) wrongBase.push_back(reading(usedGoal(slot)));
}

// Practice: they spent what this situation says to keep.
bool Director::mistaken() const {
  const Step& s = step();
  for (size_t i = 0; i < s.wrong.size(); i++) {
    if (reading(usedGoal(s.wrong[i])) > wrongBase[i]) return true;
  }
  return false;
}

bool Director::goalsMet() {
  const Step& s = step();
  const Player* self = hero();
  assert(self && !s.goals.empty());
  bool all = true;
  for (size_t i = 0; i < s.goals.size(); i++) {
    const Goal& goal = s.goals[i];
    bool met = goalMet[i];
    if (!met) {
      if (goal.kind == Goal::Kind::Killed || goal.kind == Goal::Kind::Near) {
        const Enemy* e = world.enemies->find(foeId(goal.index));
        const bool dead = !e || e->state == EnemyState::Dead;
        met = goal.kind == Goal::Kind::Killed
                  ? dead
                  : !dead && std::hypot(e->x - self->x, e->y - self->y) <=
                                 goal.value;
      } else if (goal.kind == Goal::Kind::Casting) {
        met = self->castSlot == goal.slot;
      } else if (goal.kind == Goal::Kind::Healed) {
        auto ally = world.players->find(friendId(goal.index));
        met = ally != world.players->end() && ally->second.isAlive() &&
              ally->second.health >= ally->second.maxHealth * goal.value;
      } else {
        met = reading(goal) > goalBase[i];
      }
      goalMet[i] = met;
    }
    all = all && met;
  }
  return all;
}

bool Director::momentCame(const Player& self) const {
  const Step& s = step();
  if (clockMs < s.afterMs) return false;
  if (s.walk) return true;
  if (s.talk) return !s.when || s.when(self);
  if (s.tellFoe >= 0) {
    const Enemy* e = world.enemies->find(foeId(s.tellFoe));
    if (!e || e->state != EnemyState::Attack || e->windupMs > s.tellMs) {
      return false;
    }
  }
  if (s.when) return s.when(self) && self.cooldownMs[s.slot] <= 0.0f;
  if (s.recast) return self.actionLockMs <= 0.0f && self.castSlot < 0;
  return slotFree(self, s.slot);
}

// Nothing left to learn from in this scene: the hero is down, or everyone
// the lesson is about is.
bool Director::sceneLost(const Player& self) const {
  if (self.isDead()) return true;
  const Scene* scene = current();
  for (size_t i = 0; i < scene->friends.size(); i++) {
    if (scene->friends[i].down) continue;
    auto it = world.players->find(friendId(static_cast<int>(i)));
    if (it == world.players->end() || it->second.isDead()) return true;
  }
  return false;
}

void Director::stepDone() {
  const Scene* scene = current();
  const bool talked = step().talk;
  stepIndex++;
  skipTalk();
  if (stepIndex < static_cast<int>(scene->steps.size())) {
    wake();
    armGoals();
    // One card after another: the fight does not flicker on in between.
    // Unless the next one waits for something to happen.
    enter(talked && step().talk && !step().when ? Phase::Hold : Phase::Play);
    return;
  }
  // The last one stays on the panel through the beat.
  stepIndex = static_cast<int>(scene->steps.size()) - 1;
  if (practice) cleanOnes++;
  enter(Phase::Good);
}

void Director::obey(Command command) {
  if (command == Command::Continue && shown.phase == Phase::Hold &&
      step().talk) {
    stepDone();
  }
}

bool Director::tick(float dtMs) {
  // Whoever joined is the one learning.
  if (heroId == 0) {
    for (const auto& [id, player] : *world.players) {
      if (player.characterId == 0 || player.trainingDummy) continue;
      if (!available(player.characterId)) continue;
      heroId = id;
      characterId = player.characterId;
      Logger::info(
          "Hero tutorial: " + std::string(Arena::kitInfo(characterId)->name) +
          ", " + std::to_string(lessons(characterId).size()) + " lessons");
      start(std::clamp(firstLesson, 0,
                       static_cast<int>(lessons(characterId).size()) - 1),
            false);
      break;
    }
    if (heroId == 0) return false;
  }
  Player* self = hero();
  if (!self || self->characterId != characterId) {
    // They left: the next to pick a hero starts from the first lesson.
    shown = View{};
    heroId = 0;
    return false;
  }
  if (asked != Command::None) {
    const Command command = asked;
    asked = Command::None;
    obey(command);
  }
  clockMs += dtMs;

  switch (shown.phase) {
    case Phase::Off:
    case Phase::Finished:
      break;
    case Phase::Hold:
      // MILES types with the fight frozen: done when the line has run.
      if (step().terminal) {
        Kit* kit = world.abilities->kitFor(*self);
        kit->tutorialSet(*world.abilities, *self, "keys", 0.0f, 0);
        if (goalsMet()) stepDone();
      }
      break;
    case Phase::Play:
      if (practice && goalsMet()) {
        stepDone();
      } else if (sceneLost(*self) || mistaken()) {
        enter(Phase::Again);
      } else if (momentCame(*self)) {
        enter(practice || step().walk ? Phase::Do : Phase::Hold);
      } else if (clockMs > 12000.0f) {
        enter(Phase::Again);  // the moment passed by
      }
      break;
    case Phase::Do:
      if (goalsMet()) {
        stepDone();
      } else if (sceneLost(*self) || mistaken() ||
                 clockMs > step().limitMs * (practice ? PRACTICE_TIME : 1.0f)) {
        enter(Phase::Again);
      }
      break;
    case Phase::Again:
      if (clockMs >= AGAIN_MS) build();
      break;
    case Phase::Good:
      if (clockMs < GOOD_MS) break;
      if (!practice) {
        const int scenes = static_cast<int>(lesson()->scenes.size());
        if (sceneIndex + 1 < scenes) {
          start(lessonIndex, false, sceneIndex + 1);
        } else {
          start(lessonIndex, true, scenes - 1);
        }
      } else if (cleanOnes >= lesson()->reps()) {
        start(lessonIndex + 1, false);
      } else {
        // Back to front, so the next one is never the one just learned.
        const int scenes = static_cast<int>(lesson()->scenes.size());
        sceneIndex = scenes - 1 - cleanOnes % scenes;
        build();
      }
      break;
  }

  // The crew hold their places, and lose what the scene says they lose.
  if (const Scene* scene = current();
      scene && (shown.phase == Phase::Play || shown.phase == Phase::Do)) {
    dripMs += dtMs;
    const bool pulse = dripMs >= 500.0f;
    if (pulse) dripMs -= 500.0f;
    for (size_t i = 0; i < scene->friends.size(); i++) {
      const Friend& f = scene->friends[i];
      auto it = world.players->find(friendId(static_cast<int>(i)));
      if (it == world.players->end() || it->second.isDead()) continue;
      Player& ally = it->second;
      ally.x = world.x + (mirrored ? -1.0f : 1.0f) * f.x;
      ally.y = world.y + f.y;
      if (pulse && f.drip > 0.0f) {
        world.abilities->damagePlayer(ally, ally.maxHealth * f.drip * 0.5f, 0);
      }
    }
  }
  show();
  return shown.phase == Phase::Hold;
}

bool Director::takesKeys() const {
  if (shown.phase == Phase::Off || shown.phase == Phase::Finished) return true;
  if (practice) return true;
  return shown.phase == Phase::Hold && step().terminal;
}

void Director::filterInput(Player& self, ClientInputPacket& input) {
  if (self.id != heroId || !guided())
    return;
  const Arena::KitInfo* kit = Arena::kitInfo(characterId);
  assert(kit);
  if (standing()) {
    input.moveLeft = input.moveRight = input.moveUp = input.moveDown = false;
    input.moveX = input.moveY = 0;
    input.attackTargetId = 0;
  }
  if (step().talk || step().walk) {
    // On a controller any ability button reads on; a mouse has the panel.
    const bool pad = PadState::active && input.buttons != 0;
    if (shown.phase == Phase::Hold && pad && !padHeld)
      request(Command::Continue);
    padHeld = pad;
    input.buttons = 0;
    return;
  }
  // Auto-attacks are theirs in a free lesson, but nothing else is until the
  // step asks for it.
  const uint32_t swingAt = shown.free ? input.attackTargetId : 0;
  const bool attacks =
      input.attackTargetId != 0 || (input.buttons & InputButtons::Primary) != 0;
  const uint16_t want = static_cast<uint16_t>(1u << step().slot);
  const uint16_t down = Arena::slotsFromButtons(*kit, input.buttons);
  bool right = (down & want) != 0;
  if (step().slot == 0) right = attacks;
  // Chain Drag is aimed by the player: a click whose cone misses someone the
  // step needs is not taken, and they aim again.
  const bool aimed = characterId == Arena::CharacterId::Volgore &&
                     step().slot == AimedCast::SLOT;
  if (aimed && right) {
    // A near miss (a click on their bodies, not their feet) is steered onto
    // the pack: a click that seems to do nothing teaches nothing.
    float x = 0.0f, y = 0.0f;
    if (!dragCovers(self, input.aimX, input.aimY) &&
        targetPoint(step().at, x, y) &&
        Ground::inCone(
            self.x, self.y, input.aimX - self.x, input.aimY - self.y,
            Arena::volgoreDragRange(0) * 4.0f,
            Arena::Tuning::VOLGORE_DRAG_HALF_ANGLE * Ground::PI / 180.0f, x, y,
            0.0f, 0.0f)) {
      input.aimX = x;
      input.aimY = y;
    }
    right = dragCovers(self, input.aimX, input.aimY);
  }
  if (shown.phase == Phase::Hold && !step().terminal && right) {
    enter(Phase::Do);
    show();
  }
  if (shown.phase != Phase::Do) {
    input.buttons = 0;
    input.attackTargetId = swingAt;
    return;
  }
  input.attackTargetId = swingAt;
  if (!right) {
    input.buttons = 0;
    if (shown.free)
      return; // their own aim, between presses
  }
  if (aimed) return;
  // Aimed for them this once, at what is lit up.
  float x = 0.0f, y = 0.0f;
  const Target& at = step().at;
  if (!targetPoint(at, x, y)) return;
  input.aimX = x;
  input.aimY = y;
  input.hoverAllyId = at.who == Who::Ally ? friendId(at.index) : 0;
  input.selectedEnemyId = at.who == Who::Foe ? foeId(at.index) : 0;
  if (step().slot == 0 && at.who == Who::Foe) {
    input.attackTargetId = foeId(at.index);
    input.controlFlags &= ControlFlags::Modern;
  }
}

bool Director::dragCovers(const Player& self, float aimX, float aimY) const {
  auto covers = [&](int index) {
    const Enemy* e = world.enemies->find(foeId(index));
    if (!e || e->state == EnemyState::Dead) return true;
    return Ground::inCone(
        self.x, self.y, aimX - self.x, aimY - self.y,
        Arena::volgoreDragRange(self.resource),
        Arena::Tuning::VOLGORE_DRAG_HALF_ANGLE * Ground::PI / 180.0f, e->x,
        e->y, e->radius, 14.0f);
  };
  const Step& s = step();
  if (s.at.who == Who::Foe && !covers(s.at.index)) return false;
  for (const Goal& goal : s.goals) {
    if (goal.kind == Goal::Kind::Near && !covers(goal.index)) return false;
  }
  return true;
}

bool Director::targetPoint(const Target& target, float& x, float& y) const {
  switch (target.who) {
    case Who::None:
      return false;
    case Who::Self: {
      const Player* self = hero();
      if (!self) return false;
      x = self->x;
      y = self->y;
      return true;
    }
    case Who::Foe: {
      const Enemy* e = world.enemies->find(foeId(target.index));
      if (!e || e->state == EnemyState::Dead) return false;
      x = e->x;
      y = e->y;
      return true;
    }
    case Who::Ally: {
      auto it = world.players->find(friendId(target.index));
      if (it == world.players->end()) return false;
      x = it->second.x;
      y = it->second.y;
      return true;
    }
    case Who::Point:
      x = world.x + (mirrored ? -1.0f : 1.0f) * target.x;
      y = world.y + target.y;
      return true;
  }
  return false;
}

void Director::show() {
  const Scene* scene = current();
  shown.practice = practice;
  shown.lessonCount = static_cast<int>(lessons(characterId).size());
  shown.lesson = std::min(lessonIndex, shown.lessonCount - 1);
  shown.target = false;
  shown.slot = -1;
  if (!scene) {
    shown.titleKey.clear();
    shown.planKey.clear();
    shown.textKey.clear();
    return;
  }
  const Step& s = step();
  shown.step = stepIndex;
  shown.stepCount = static_cast<int>(scene->steps.size());
  shown.done = cleanOnes;
  const Lesson& about = *this->lesson();
  shown.scene = sceneIndex;
  shown.sceneCount = static_cast<int>(about.scenes.size());
  shown.reps = about.reps();
  shown.titleKey = about.titleKey();
  shown.planKey = about.planKey();
  shown.textKey = about.stepKey(sceneIndex, stepIndex);
  shown.type = s.type;
  shown.talk = s.talk;
  shown.walk = s.walk;
  shown.free = about.free;
  shown.terminal = s.terminal;
  if (shown.phase == Phase::Good || shown.phase == Phase::Again) return;
  shown.slot = s.slot;
  shown.target = targetPoint(s.at, shown.x, shown.y);
  shown.radius = 74.0f;
  if (s.at.who == Who::Foe && shown.target) {
    shown.radius =
        std::max(74.0f, world.enemies->find(foeId(s.at.index))->radius * 3.8f);
  }
}

}  // namespace HeroTutorial
