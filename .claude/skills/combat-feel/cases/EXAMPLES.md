# Worked routes from short comments

These are fictional investigations. They demonstrate the reasoning path without claiming any game-specific bug or result.

## Volgore · Reaver’s Cleave · “This goes right through them”

Assume the goal is resistance on a landed hit even when a boss keeps casting. Compare a miss, a normal hit and the same strike during an enemy cast. Trace hit region, visible edge, impact point, hit audio, damage tick and interruption result.

* A. The arc and damage disagree. A consistent offset in isolated footage supports this. A clean alignment on each target weakens it.
* B. Damage is well timed but the boss is visually inert. The grunt reads clearly under identical timing while the boss only loses HP. If a short local reaction already reads well alone, investigate masking instead.
* First patch if B holds. Add one directional material response at actual contact on the boss, leaving the boss's cast and root untouched. Reuse an existing material cue if possible. Keep the telegraph visible. Avoid camera shake.
* Verify damage by target and tick, interrupt result, follow-up click and ability to name the next enemy threat. Ask “Did the blade bite, and did the boss keep casting?” [R2, R5]

## Prismatic Advantage · beam · “The laser sort of leaks out”

The intended contrast is pressure, release and sustained force. Compare the release frame with pose, visor axis, beam origin and first legal damage event. Test normal speed, a canceled start if supported and a second cast after movement.

* A. VFX launches before the head lines up. Scrub muzzle origin and angle against the visor. If aligned, reject A.
* B. The onset is buried by a steady loop. Listen to a launch alone and in the preceding rotation. If the onset survives both, examine the reaction at the first victim.
* First patch if A holds. Drive only the pose landmark from normalized cast progress so the face is aligned at authoritative release. Keep beam targeting and tick rate unchanged. If B holds instead, shorten the competing tail or separate the onset from sustain in one experiment.
* Verify beam path, mirror contacts, hits per target, total damage and cancel behavior. Ask “When did the beam start doing damage?” [R1, R3, R8]

## MILES · save · “My HPS is good but I feel like I do nothing”

First read the current command and healing rules. The intended moment may be a correct key, a streak milestone, or Enter. Trace recipient selection, accepted keys, actual effective healing, overheal and final result.

* A. Every key receives the same cue even if no health was restored. Compare an injured ally with a full one. If the difference is already clear, reject A.
* B. The local keyboard is readable but the player is watching party frames. Compare the same command while monitoring party health and an enemy cast.
* First patch if B holds. Add a small recipient-local health delta using existing frame art. Leave key acceptance and final confirmation separate. Keep per-key audio local and restrained.
* Verify target, healing and overheal per event, Flow State, errors, command completion, effective HPS and missed warnings. Ask “Which ally benefited most before Enter?” [R4, R7, R10]

## Mina · movement between returns · “The ball is weird when I kite”

Check the actual return mechanics. Mark original button time, arrival, buffered execution, assigned grade and displayed landing point. Compare stationary play, a reversal during approach and a teammate spell covering the bounce. A timing offset even when stationary suggests cue timing. An accurate world marker slipping only while moving suggests camera projection. Failure only in a pack suggests visibility. Change the supported cue alone. Preserve the original grading rule. Ask “Could you predict the landing while steering?” [R8, R10, R12]
