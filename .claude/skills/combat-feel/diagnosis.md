# Diagnostic tests by action

Use these probes in a development build or captured replay. Examples illustrate possible fixes. Verify actual timings and rules in code. Reference IDs resolve in [research.md](research.md).

## Find the first disagreement

Instrument timestamps on one monotonic clock, or retain the original domains and explicitly map them. Order receipt, simulation tick, pose submission, audio queueing and physical output are different observations. For visible or audible sync, review captured frames and waveform together. Queuing a sound does not prove that it played. Inspect normal speed before slow motion.

| Stage | Trace | Compare |
|---|---|---|
| Order | Raw click/key, UI capture, picked unit or ground, projected goal, order ID | Preview vs accepted target, replacement and rejection reason |
| Cast | Queue time, start, legal cancel boundary, launch, next legal action by type | Bar, pose, cost, clip and spell release |
| Delivery | Projectile or ground wave, travel, confirmed target and tick | Visual position vs actual first intersection |
| Contact | Point, normal, result flags, resources and effective amount | First contact pose, material sound, recipient response, health delta |
| Follow-up | Next input, acceptance, execution, lock reason, frame times | Was the gap deliberate, input-driven or engine-driven? |

Use parent and child IDs for chains and repeated ticks. Record which viewer received each cue. Keep only cues that can be attributed reliably to their event. One hit can have several kinds of feedback. One sound can cover several simultaneous targets.

## A · Click-to-move and floor contact

**Discriminator.** Click a close point, reverse immediately, then issue a move on each side of a cast boundary. Repeat along a diagonal, near a corner and inside a pack. First draw requested goal, reachable goal, path, root velocity, foot or shadow and current camera target. Watch the same clip with camera follow disabled.

* The root stops on the correct tick while the foot drifts. Compare foot travel in world space during stance with the planted phase. Check locomotion playback rate against distance traveled. For sprites, inspect anchor placement, shadow and frame changes. Try retiming one stance phase or correcting one pivot.
* The root obeys the order but the world coasts. Test a shorter camera settle with a stable mouse-to-ground transform. Freeze follow only as a diagnostic.
* The root keeps following the previous goal. Inspect stale asynchronous paths, avoidance priority, order substitution and movement locks. Compare single actor with crowd. This is a navigation or order issue.
* Arrival is mechanically correct but looks erratic. Compare reachable goal to the displayed marker, especially at walls. Preserve the difference between a valid destination and a clamped one.

Check stop, re-click, animation blending, stationary attacks and all facing directions. Avoid increasing mechanical inertia to fake mass. Character accessories can carry through a precise stop. [R6, R12]

## B · Cast, charge and channel

**Discriminator.** Test a completed cast, a cancel on the last legal tick, movement immediately after release, interruption and modified cast speed. Trace cast ID through bar, effect, pose, sound and projectile. Look for fixed clip durations and animation transitions that ignore haste.

* Acknowledge acceptance in the hands, weapon, reticle or cast bar. A queued action has a different state from an executing one. A canceled cast must not play its success accent.
* Work backward from the confirmed release. Align a decisive pose with it, using normalized cast progress for anticipation. Preserve the recovery and cancel boundaries. A deliberate projectile gets a separate arrival cue at contact.
* A channel needs an unmistakable start, a restrained sustain, a distinct ending and a readable interruption. If gameplay ticks are dense, show continuous flow and highlight exceptional ticks. Stop the loop promptly on cancel, despawn and target loss.
* Check fast recasts for a return to an unrelated idle pose, audio gaps, clipped launches and lost projectiles. For online prediction, allow provisional startup and reconcile authoritative outcomes once by ID.

Measure signed bar-end minus release time, visual against real projectile birth, false success cues after cancel, and legal follow-up vs actual execution. Mark intentional offsets before tuning. [R1, R4, R8]

## C · Melee, projectiles and resistant bosses

**Discriminator.** Remove floating numbers temporarily. Compare miss, damage without displacement, blocked hit and actual stagger. Watch the first active tick and the first target overlap separately. A sweeping blade can contact different enemies at different times.

* A visual blade passes through before damage. Overlay sampled weapon arc and actual damage region. If timing is intentionally simultaneous, tighten the visible sweep or use a short area accent at resolution. A change from simultaneous damage to a moving volume affects gameplay and needs its own balancing test.
* A hit registers but nothing resists. Put a compact impact at the actual point, aligned to the incoming direction. Try an attacker wrist check, a local material response or a shield ripple one at a time. Bosses can register force without moving their root or losing their cast pose. Never imply a stun that did not happen.
* Every target produces a full sound. Keep target reactions. Test one salient local accent per authored strike group with lighter material layers for secondary contacts. Preserve meaningful staggered impacts, immunities and breaks. Use fresh grouping for a returning projectile or later strike.
* If trying a local pose hold, start at confirmed contact and preserve actionable timing. Test zero hold as baseline. Drop the hold if it detaches the visible weapon, hides a dodge, changes hit rate or cuts into the next legal action. Keep the world and input running. [R2, R3, R5, R9]

## D · Healing, shields, interrupts and utility

**Discriminator.** Compare actual benefit, capped benefit and no benefit. Match the responsible actor, recipient and outcome to the feedback seen by each viewer.

* A heal can arrive at full health. Acknowledge the cast but reserve the recipient health fill for actual restoration. Show shield application and absorption as separate outcomes. Check a simultaneous second healer.
* For an interrupt, distinguish attempting, succeeding, arriving after another player's stop, and immunity. Use the authoritative reason and the enemy bar transition. Avoid awarding a second success when a teammate already interrupted.
* For a pull, distinguish missing, latching, resisting and relocation. The instant slack vanishes can carry the force. An anchored boss can recoil through the chain on the player side. Keep the boss telegraph intact.
* For a support buff or proc, cue the next available decision and its consumption, including refresh at cap. If the player must stare at counters, test one small cue near the normal focus of that role. [R4, R7, R10]

## E · Rotation and repeated casts

**Discriminator.** Compare the same action alone and inside a sequence of builders, spenders and movement cancels. Run at baseline and highest supported speed. Ask the player to identify the payoff with the meter temporarily hidden, then validate with the normal HUD.

Low contrast can come from equal cue sizes, long audio tails, uniform timing, repeated pose resets, or a rotation that yields almost identical mechanical outcomes. Solo one layer at a time. If a short, distinct release is masked by the previous ability, shorten that tail before increasing volume. If the perk makes no meaningful difference by design, document that constraint. A misleading jackpot cue will teach the wrong rule. [R3, R4, R11]
