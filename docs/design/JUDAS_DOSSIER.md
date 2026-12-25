# Judas: dossier

Noah's design handoff for Judas, as pasted on 2026-12-24 (tables came through
as plain lines). DECIDED, PROPOSED and OPEN mean what the status line says.

## Decided since (Noah, 2026-12-24)

These replace the "candidate" rows in 4 and 4.2. Noah's words, lightly trimmed:

- **Shift+Q, Parting Heaven:** a sweeping sword slash that destroys hostile
  projectiles, allowing Judas to protect himself and allies.
- **Shift+W, Eight Directions:** a 360-degree sword strike around Judas. A
  close-range AoE wound cash-in when fully channeled.
- **Shift+E, Inherit:** marks an enemy so that its outstanding wounds transfer
  to nearby enemies upon death.
- **Shift+R, Unmoved:** a powerful defensive counterattack that rewards
  standing his ground against incoming attacks.
- **Shift+D, Drift:** subtle, off-GCD wing-assisted repositioning without
  interrupting preparation or sheathing recovery.
- **Shift+F, Still Water:** parry an incoming attack, automatically executing
  his currently prepared technique as a Perfect Draw and granting Mastery.
- **Auto:** he strikes with the hilt or the sheathed sword. Built as one strike
  every 1.2 s between techniques, taking turns, with no Mastery and no global
  cooldown.

- **The draw (Noah, 2026-12-25):** the blade is never seen, only a flash; it is
  drawn and sheathed again before anyone can follow it. His stance carries the
  power: low, wide and loaded. This replaces "no stance poses" in section 1.
  Only R shows a blade for longer than a flash.

The numbers in `include/config/JudasConfig.h` are placeholders, not Noah's.


Judas — The Fallen Ronin
Dossier v0.1 | Engineering prototype handoff | 2026-12-14
Status: The fantasy and central input/damage system are well established; individual technique details, numbers, key mapping and several interaction rules remain prototype proposals. This is sufficient to build a core sandbox, not a release-ready twelve-button specification. DECIDED = directly established in design discussion; PROPOSED = suggested implementation/default to enable testing; OPEN = needs designer approval; REJECTED = superseded. Where a proposal is necessary to implement a test, implement it as data/configuration and flag it for review.
1. Character brief
Name: Judas (possibly an Assembly-imposed moniker; actual name unresolved).
Role: Striker. Mid-range martial caster with a predictable, timing-driven rotation, direct and delayed damage, and cross-character DoT resolution.
Primary fantasy: The masterless Ronin, living in the aftermath of his legend. A master swordsman whose composure, economy of motion and lethal precision make violence look effortless.
Player promise: Prepare a strike with calm confidence, draw at exactly the right moment, pass through enemies with seemingly impossible speed, and sheathe the blade before the consequences of the cut arrive.
Character statement: “He is not a man struggling to control a monster. He is a master swordsman wielding a weapon that perhaps no man should possess.”
Emotional identity: Composure, mastery, mystery, finality. His legend is behind him; the extraordinary is routine. No reluctance to use the Dark Blade, no emotional escalation, no demonic possession or transformation. He uses the appropriate blade without hesitation.
Lore and appearance
The Talon Assembly is a space-policing organization. Judas was once an Owl, one of its elite units with exclusive Blue Zone access. His CO ordered his elimination; he was shot down, destroying one wing and half of his suit. Blue Zones conceal immense prosperity from the masses beneath a public pretext of high-risk territories. Why Judas was excommunicated, how he acquired his cursed weapon, his true name and his present allegiances are unresolved; do not invent canon for them.
Approved visual direction from the concept iteration: Ghost Ronin. Wide, flat-brimmed straw hat shadows his exposed face (a high collar may partly obscure it, no mandatory face mask); damaged pristine white space armor visible beneath ordinary streetwear, long cloaks and hakama-like lower garments. Bulk and occasional white feathers beneath his cloak hint at the remaining folded wing. Two prominent sheathed swords on the same side: futuristic Owl/space-marine officer blade and ancient dark katana. An armored hand rests on a hilt. The swords normally appear only as flashes; the wing is implied by movement or a brief glimpse as it folds away. R gives a rare prolonged view of the Dark Blade. Use the selected splash illustration judas_the_owlblade_ronin.png and the latest Ghost Ronin concept a_highly_detailed_comic_style_concept_art_design_s.png as appearance references (source conversation assets; not embedded in this Markdown).
Art style: hand-drawn arcade fighting-game character illustration, gritty sci-fi street brawler, bold silhouette and readable cuts. Motion is controlled and economical. No frantic casting, stance poses, sustained dual-wield display or demon-form uptime.
2. Design pillars in this kit
Pillar
Application
Strategic Crunch
Timed release versus full commitment; planned wound cash-ins; target geometry; safe recovery; anticipate Poise breaks and R readiness.
Comradery in Competition
Resolve teammates' DoTs without stealing credit or resource value; celebrate accelerated damage and coordinated bursts.
Creative Builds & Dynamic Play
Mastery uptime, Rot extension, full-channel bursts, Passing Cut chains, and team wound synergy offer distinct upgrade hooks.
Clarity
Universal Q release, consistent golden window, separate light/dark/charged-recovery cues, projected wound damage on enemy health bars, unmistakable sheathing click.
3. Core systems: implementation contract
3.1 The Art of the Draw — DECIDED core
Prepared sword techniques use a common cast bar. Press the technique key once to begin preparation. Q is the universal release input (not a second press of the original technique key). Damage per technique increases with elapsed preparation. Golden window is an interval in the cast, not a maximum-damage condition. The choice of blade is derived from timing, not stance.
Release event
Blade
Damage delivery
Mastery
Recovery
Q without active prep
Owl
Instant line attack
None
Normal GCD
Q immediately / before window
Owl
Direct, lower coefficient
None
Normal action lock
Q in golden window
Owl
Direct, higher coefficient
Gain/refresh stack
Normal action lock
Q after window, before cast ends
Dark
Persistent Rot DoT
None
Normal action lock
Cast reaches full without Q
Dark
Maximum Rot application
None
Mandatory extended sheathe; all outstanding eligible DoTs on struck enemies resolve at completion
R is an explicit exception: begins immediately on R press, no golden timing or preparatory bar. Utilities may also be exceptions, explicitly documented. No four stance states; blades return to their sheaths visually. Standalone Q is intended for weaving between completed full casts, not for cancelling recovery.
3.2 Prototype state machine — PROPOSED
IDLE --technique press--> PREPARING
IDLE --Q--> STANDALONE_OWL_Q --> IDLE (GCD still applies)
PREPARING --Q before end--> MANUAL_RELEASE --> IDLE
PREPARING --timer reaches end--> FULL_DARK_RELEASE --> SHEATHING
SHEATHING --timer ends--> RESOLVE_WOUNDS --> IDLE
IDLE --R--> ULTIMATE_ACTIVE --> ULTIMATE_SHEATHE --> RESOLVE_WOUNDS --> IDLE
PREPARING --valid hard interrupt/cancel--> IDLE (no strike)
ANY --death--> DEAD (no pending cash-in)
Implementation defaults to test:
Only one active preparation/recovery or R at a time. New technique input during prep does not replace it; Q releases; explicit cancel is separate. During sheathe, Q and other sword actions unavailable. A clearly defined off-GCD utility may be allowed. R starts on press when free to act, with no preparation; behavior when already preparing/recovering is OPEN (default reject until idle). R never silently spends or releases an unrelated prepared technique.
Preparation and GCD start together; release incurs no second GCD. Another technique cannot start until both current action lock and GCD have completed. Standalone Q starts its own GCD. Proposed cooldowns/charges commit on successful strike release, not on prep start; reserve a charge while preparing, return reservation if cancelled. Global action-locking and resource reservation must be authoritative server-side.
Define t = authoritative elapsed preparation time, T = full cast time, golden interval [g_start, g_end) with 0 < g_start < g_end < T. Q at t < g_start = early; at g_start <= t < g_end = perfect; at g_end <= t < T = late. At t >= T auto-release wins. Same-tick ordering must be deterministic; no double strike or double Mastery. Client timing display must use same timing basis. Haste and input-latency forgiveness are OPEN; start with no haste scaling and a configurable window.
PROPOSED linear charge multiplier m(t) = 0.4 + 1.6 * clamp(t/T,0,1) (40% to 200% of technique base coefficient). This is an illustrative tuning curve only; not an established ratio. Direct vs Rot delivery changes at golden-window end, not the multiplier. Mastery modifies Judas's own authored damage, not his allies' stored damage. Every technique can have its own base coefficient, cast length and effect payload.
PROPOSED baseline GCD 0.8 s, full-channel sheathe 0.6 s. Manual release has no additional extended sheathe. Permit calm walking during prep/recovery and R for the first prototype (movement speed configurable; exact reduction OPEN). No invulnerability from ordinary prep or sheathe. Hard CC cancels a preparation; sheathe is not player-cancellable. Prototype hard CC after a successful full strike leaves the cash-in scheduled if Judas survives (OPEN); death cancels it. The applied DoT persists normally if cash-in is cancelled. No exploit to skip recovery.
Lock a unit target or aim direction at preparation start, validate at release. Initial prototype: directions remain locked, geometry originates at current location; unit target must be alive and valid/in range at release. Invalid targeted release fizzles without damage or Mastery; charge/cooldown policy OPEN (default refund, GCD already spent). Test retargeting/aim adjustment later.
3.3 Mastery — current working direction (PROPOSED pending explicit final sign-off)
Perfectly timed Owl techniques grant a stack of Mastery and refresh duration. No separate spender. Keep Mastery up; spend the wounds. Dark techniques do not consume Mastery; standalone Q does not generate it. A Perfect Draw that hits multiple enemies grants one stack, not one per enemy. Proposed grant on successful technique execution (requires at least one valid enemy hit; projectile impact may be delayed). At cap, another perfect hit refreshes duration. No penalty for intentionally releasing early/late.
Prototype defaults: cap 5, +6% Judas-authored sword damage per stack, 10 s decay timer, lose one stack at each expiry and restart timer until zero. These numbers are adjustable. Apply current stacks to damage at strike/application, then grant new stack (OPEN whether grant precedes damage; default after). Rot snapshots Judas's damage multiplier at application. R does not generate/consume stacks; each pulse snapshots current stacks in prototype. A pause between fights may let Mastery decay. Do not make maintaining it require a fixed mandatory sequence or refresh chore; test duration against long recovery and R. Reduced recovery and faster preparation are upgrade ideas, not baseline requirements.
3.4 Rot, Wounds and Finality — DECIDED concept
Owl damage is immediate; Dark damage is Rot. Late manual release applies a persistent DoT. Full release applies Rot, then on the sheathing click all outstanding eligible DoTs on enemies struck resolve immediately, including those belonging to allies. R builds and extends wounds before resolving them. Wounds represent remaining damage, not an additional count-based damage resource unless later explicitly designed. Expose wound count and pending damage separately if UI needs both.
Suggested generic DoT API (PROPOSED; shared combat infrastructure)
DoTInstance { id, targetId, sourceActorId, sourceAbilityId,
              damageType, remainingDamage, remainingDuration,
              tickInterval, nextTickAt, accelerationEligible,
              extensionEligible, expiryPolicy, procPolicy }
applyDot(payload)
extendDot(instance, extraDuration, extraDamage, sourceOfExtension)
queryPendingDamage(targetId, eligibleFilter)
resolveDots(targetIds, eligibilityFilter, acceleratorActorId, resolutionId)
Keep independent instances/stacks as needed. Every tick deducts the amount paid from remainingDamage; no full original-value replay. Use unmitigated/snapshotted source damage in a consistent ledger, then apply target-side mitigation/amplification once at delivery. For prototype, Poise vulnerability is evaluated at cash-in, as with any damage event; do not bake it into pending values then multiply it again. UI pending health estimate may differ due to changing vulnerability, shields, mitigation or invulnerability.
A full-charge slash registers a unique set of targets hit, applies the new Rot, schedules resolution for the end of recovery. At that time consume all eligible outstanding DoTs on the registered living targets, including effects added by allies during recovery. For travelling projectiles, prototype register targets at actual impact and hold the resolution until both projectile hit resolution and sheathe completion (or define a travel cap); OPEN whether to restrict full casts to instant hit registration instead. Do not cash in unstruck targets. A target that dies before resolution is skipped; no automatic transfer unless a specific ability says so.
Atomic resolution: snapshot eligible instances and remaining budgets, remove/zero them before dispatching damage events, then deliver each remaining budget once using original damage type/source/ability. Resolve legitimate expiry hooks once. Damage credited to original owner; Judas gets distinct damageAccelerated attribution, not duplicate team DPS. Keep extension-generated additional damage attribution explicit (OPEN: default preserve original source, record extension contribution separately).
Prevent recursive cash-in, refresh, transfer or double expiration via transaction/resolution IDs and explicit proc policies. Effects applied by a cash-in's own callbacks are not re-consumed by the same resolution. Define on-tick vs expiry effects independently: do not automatically fire dozens of per-tick procs from one accelerated damage event. Preserve essential teammate gameplay value through an acceleration-specific hook, e.g. Volgore's Fury from future bleed ticks. Exact compensation is OPEN and must be authored per effect; do not just remove the effect and its benefit.
Extension must add actual future damage, not merely delay existing damage. PROPOSED extension = add extraDuration * authoredTickRate with caps on extension per instance and total pending damage. Preserve tick cadence and owner. Do not multiply existing extended damage recursively. Eligibility defaults to ordinary damaging debuffs; map hazard effects, encounter timers, non-damaging debuffs and infinite/uncapped effects are excluded unless designed otherwise. Define protection for effects whose presence is required for other mechanics. Extension/expiry of nonstandard effects needs explicit integration.
Pending damage is not guaranteed death; do not label an enemy as certainly dead if immunity, shields or mitigation can change. Use projected pending health and a distinct confirmed resolution event.
4. Ability overview — twelve active inputs + auto/passive
Core Q, Passing Cut behavior, and R fantasy are directly established. The mapping and remaining technique implementations are proposed from our latest draft. Names are working names. All sword techniques use section 3 unless explicitly exempt. No finalized numerical damage coefficients or world-unit distances yet.
Key
Working name
Behavior / purpose
Prototype cast / CD
Status
Passive
Art of the Draw / Mastery / Finality
Universal timing, upkeep buff, full-cast resolution
See §3
Timing/Finality DECIDED; Mastery upkeep proposed working direction
Auto
TBD
Auto-attack or no-auto design needs explicit choice; do not introduce stance or disrupt prep
TBD
OPEN
Q
Draw
Idle: instant Owl line stab/slash, GCD. Preparing: releases current technique instead
Instant; GCD 0.8 s proposed
Core DECIDED
W
Crescent Moon
Directional ranged crescent; reliable repeatable filler, Mastery or Rot
1.6 s / GCD only
PROPOSED
E
Crosscut
Single target, extends existing eligible DoTs and strikes
1.8 s / 6 s CD
PROPOSED
F
Sever
Heavy directional priority-target cut, weaker cleave behind
2.0 s / 8 s CD
PROPOSED
D
Passing Cut
Unit-targeted fixed-distance dash through enemy, line damage, charges, full timing
1.6 s / 3 charges, 8 s recharge
Core DECIDED; values/key/path damage PROPOSED
R
Moment of Silence
Immediate Dark Blade ultimate, repeated AoE cuts and extension, sheathe mass cash-in
4 s total target duration / 80–96 s candidate CD
Core DECIDED; values/details PROPOSED
Shift+Q
Parting Heaven
Sweeping projectile-cutting technique; protect allies without lockout interrupt
TBD
PROPOSED
Shift+W
Eight Directions
Self-centered circular sword cut, localized cash-in
TBD
PROPOSED
Shift+E
Inherit
Mark target to transfer remaining DoTs when it dies
TBD
PROPOSED
Shift+R
Unmoved
Major defensive/counter technique; differentiate from Still Water
TBD
OPEN concept
Shift+D
Drift
Subtle wing reposition while preparing/recovering, off GCD
TBD
PROPOSED
Shift+F
Still Water
Parry/counter that interacts with active preparation
TBD
OPEN concept
4.1 Core ability details for the first playable prototype
Q — Draw (judas.draw)
Tooltip: Slash in a line with the Owl Blade. While preparing a technique, release it instead.
If idle and GCD ready: immediate directional line damage, starts GCD. No cast, no Rot, no Mastery stack. Range shorter than prepared techniques (proposal). If prepping: release that technique using its original targeting and current timing; no separate Q damage or GCD. If recovery/R active: no attack. Distinct UI for release-ready vs standalone attack.
Icon: thin white-blue line of steel; short dry sword sound. Full sheath followed by Q is a natural rotational beat, not yet a mandatory empowered proc.
W — Crescent Moon (judas.crescent)
Tooltip: Prepare a sweeping crescent that cuts enemies in its path. Press Q to draw early.
Directional travelling or near-instant wave, broad enough for normal pack play. No cooldown beyond GCD. Early/perfect direct damage; late persistent Rot; full Rot plus resolution. Prototype use instant hit-registration line/width or fast projectile with explicit tracking as in §3.4. Exact range/width/speed OPEN.
Icon: pale crescent slash. Timing changes color/texture and impact behavior, not the direction/shape.
E — Crosscut (judas.crosscut)
Tooltip: Cut through a target's existing wounds, extending their damage. Press Q to draw early.
Unit-targeted mid-range strike. On successful release, extend eligible existing DoTs by configured amount before applying its own hit/Rot. Extension is present at any release timing, making Perfect E a useful upkeep beat. Full E extends then resolves on sheathe. PROPOSED extension independent of charge initially (later test scaling by charge). If no DoTs, still deals normal technique damage. Extension cap, coefficients and radius OPEN.
Icon: crossing cut lines. Visible wound deepening before its own damage.
F — Sever (judas.sever)
Tooltip: Prepare a heavy cut that deals increased damage to the first enemy struck.
Directional long narrow area; highest ordinary base coefficient (proposal), first hit full damage, later hits reduced (tune). Full release uses the shared Finality behavior; no unique cash-in needed. Do not require F for resolving wounds. Short cooldown supplies a predictable anchor for small bursts; may be released late to bank wounds for R. Exact target sorting and falloff OPEN; initial sort by projection along cut path with stable ID tie-break.
Icon: tall narrow slash / split steel. Heavier sound and small camera feedback, not large visual noise.
D — Passing Cut (judas.passing_cut)
Tooltip: Prepare a cut and pass through a targeted enemy, travelling a fixed distance. Press Q to draw early. Has charges.
Unit-targeted dash. Aim from release position through target's validated release position. Fixed distance L, independent of charge or target distance. Require target within a range strictly shorter than L (account for collision radius) so Judas can pass through it in unobstructed space. Proposed damage to each eligible enemy intersecting the swept corridor once, including target. Collision/cliff rules: obey navmesh, no crossing forbidden terrain; stop at first blocked point; this may shorten distance, an explicit exception. Not a blink through impassable map boundaries. Default no invulnerability. Open: whether dash should be blocked by certain enemies; recharge policy.
3 charges, 8 s recharge per charge proposed; sequential recharge default. No per-target lockout unless playtest requires. Full release begins recovery at destination, making positioning a real commitment. Immediate Q release makes it an emergency movement option, not a separate mobility button.
Icon: flash through target with a single feather. The wing is briefly implied, never held open. Preview fixed endpoint and hazard status before release.
R — Moment of Silence (judas.moment_of_silence)
Tooltip: Draw and clean the Dark Blade. Nearby enemies accumulate cuts and their wounds deepen. Sheathing the blade resolves their outstanding damage.
Starts on a single R press (no preparation, Q release, Mastery spend or transformation). On activation Judas unsheathes the Dark Blade; as he wipes blood from it against his armored inner sleeve, enemies around him begin receiving cuts. This is blade cleaning, not injury to himself. Keep the blade clearly visible for the first prolonged moment in normal combat. He walks calmly if allowed. No scream or dramatic transformation.
PROPOSED implementation: self-centered moving radius; immediate pulse at t=0, then periodic pulses (e.g. 1 s intervals), each adds Rot and extends eligible existing wounds. Track unique targets affected at any pulse. At end of blade-cleaning and sheathing, resolve eligible DoTs on tracked living targets (OPEN whether they must remain in range; default track hits). R cooldown starts at activation. Target duration 4 s including sheathe, configurable; e.g. pulses t=0,1,2,3, sheath during final 0.6 s, resolution t=4.0. Do not duplicate a pulse at t=4. R may not be cancelled via Q; prototype block regular attacks throughout. Hard CC/death behavior OPEN; default hard interruption stops future pulses and prevents final cash-in, already applied Rot stays; death likewise. No invulnerability by default. Allow explicitly whitelisted off-GCD utilities only after testing.
R naturally changes preceding rotation: preserve existing wounds with late releases, extend them, maintain Mastery, then let R accumulate more and cash in. Its own pulses make it useful even without extensive pre-existing DoTs. Coordinate final click with Playmaker vulnerability. CD candidates 80 or 96 s for short-cycle alignment (earlier 90 s was illustrative). Prototype use 80 s, not fixed design.
Icon: unsheathed black katana with restrained red edge. During: accumulating thin cuts and pending wound display on enemies; on finish: distinctive scabbard click and synchronized wound impact. Avoid a screen-obscuring explosion; the dramatic outcome contrasts with his tiny motion.
4.2 Situational abilities — exploration, not ready for full production
Ability
Candidate behavior
Decision needed
Parting Heaven
Timed arc cuts eligible hostile projectiles; early release for emergency protection
Which projectiles, whether reflection on perfect, duration/arc. Never grant baseline lockout.
Eight Directions
Timed 360° cut centered on Judas; close-range payoff after Passing Cut
Range/CD and distinction from R; use universal timing.
Inherit
Mark a target so unspent eligible DoTs transfer on death
Mark timing, whether a sword technique, target selection, ownership, transfer budget, caps. Avoid double spend, copying and recursive transfers.
Unmoved
Major counter/defensive moment: withstand a telegraphed attack without panicking
Defense magnitude, eligible attacks, damage effect, cooldown; differentiate from Still Water and preserve Defender role.
Drift
Off-GCD brief wing-assisted movement that doesn't interrupt prep/recovery
Free target vs cursor direction, range/CD, movement during R, navmesh and collision; no recovery cancel.
Still Water
Brief parry while preparing; a successful parry may trigger Perfect Draw of current technique
Which attacks are eligible, timing window, how parry-triggered damage is computed, target changes, no free Mastery loop. Avoid incentivizing aggro theft or avoidable damage.
Auto is deliberately undecided. Prototype option: short-range periodic low-damage Owl flick only when idle, no Mastery, no GCD interaction, suppress while preparing/recovering/R. Alternative no traditional auto, use standalone Q. Do not ship either without a design decision.
5. Rotation and timing prototype
Desired rhythm: A predictable sequence for wound accumulation, Mastery upkeep and small cash-ins; adapt to incoming mechanics and team windows. Not a priority queue of random procs. R is the major cash-in, not the only enjoyable moment. Q weaves after full casts. Any full technique can resolve wounds, so F is a natural anchor rather than an exclusive spender.
Prototype data: GCD 0.8 s; W/D 1.6 s, E 1.8 s, F 2.0 s; perfect start 0.4*T, width 0.2 s; recovery 0.6 s; E CD 6 s, F CD 8 s, cooldown starts on release. Rot 12 s base (proposed) with independent tick budget. These values are placeholders. The previous conversation called the rotation ~8 seconds; with release-start cooldowns and Q GCD, the illustrative cycle below is 8.0 s only if F is started ~8 s apart and the sequence is paced appropriately. Verify actual availability rather than assuming a nominal cycle.
Time from start
Input/phase
Result
0.00
W
Begin prep
0.74
Q
Perfect Owl W; +Mastery
0.80
W
Start after GCD
2.10
Q
Late W: persistent Rot
2.10
E
Begin wound extension
2.92
Q
Perfect E: extend, direct hit, +Mastery
3.00
W
Begin prep
4.30
Q
Late W: more persistent Rot
4.30
F
Begin full channel
6.30
Auto-release F
Maximum Rot, CD begins
6.90
Sheathe completes
Resolve all eligible DoTs on F targets
6.90
Q
Standalone immediate slash
7.70
Free
Reposition/next cycle; nominal repeat at 8.00
Next cycle shifted by 8.0 s: E release at 10.92 (8 s after last, CD ready); F start at 12.30, while CD from 6.30 lasts until 14.30. This exposes a cooldown alignment issue: if cooldown is required at prep start, the planned F start is 2 s too early. Do not permit a technique on cooldown. Recommended engineering prototype choice: set F cooldown to 6 s from release (or 8 s from preparation start) to make a fixed 8 s cycle possible; E's 6 s from release is already compatible with this timeline. Keep the original 8 s release-start F as a comparison option with an extended/variable filler cycle. Use a small idle/movement allowance in the rhythm rather than hiding impossible inputs. All times ignore network and projectile travel; test the actual event scheduler.
R cycle: Build/refresh Mastery, use late W to apply Rot, Perfect E to extend, use late F rather than a full release when R is near readiness, then R immediately in a free action state. Let R add/extend wounds before the cash-in. Align last click with Poise break if possible. Adapt by using early Q, D, or deferring a cash-in when enemy survival or safety demands it.
Tuning goal: Early = urgent direct damage, perfect = sustained Mastery, late = persistent wounds, full = strongest per-cast damage and immediate party cash-in but longest lock. Compare time-normalized damage, not just individual hit size; full charge should not dominate all choices, and perfect upkeep should not be so demanding that no time remains for Dark cuts.
6. UI, animation and feedback acceptance criteria
Golden interval visually bounded and redundant audio cue; Owl and Dark stages differentiate through shape/texture as well as color. At least an optional accessibility width setting/prototype latency tolerance for testing. Do not tie UI to client-only timer.
During prep, Q indicator says release; idle says Draw; recovery indicates unavailable. Show current target/line/endpoint and charge availability. Do not obscure hostile telegraphs.
Mastery stacks and next expiry clearly visible. Perfect Draw success cue is distinct from normal direct damage. A late release is a legitimate choice, not a miss or error.
Enemy health bar shows estimated outstanding eligible wound damage (hatched segment) and optional count. Distinguish existing from newly added wounds when feasible; display estimate based on current mitigation only. Resolve event unmistakable to party.
Sword normally visible only for a flash; neutral hat/collar posture, cloak settling after movement, white feather hint. Full cast: slash → Rot begins → deliberate recovery → click → simultaneous damage. R: prolonged blade-cleaning without emotional change. Animation timing must be synced to authoritative impact/recovery events.
End-of-encounter metrics: Perfect Draw accuracy, Mastery uptime, damage dealt (owner), damage accelerated (Judas, separately), wound overkill, projectiles intercepted, group burst during Poise breaks. Never double-count accelerated damage in team totals.
7. Progression (candidate upgrade hooks, not required for MVP)
Build
Upgrade examples
Guardrail
Owl precision
Larger golden window, stack benefits, empowered standalone Q after full cast
Do not remove player timing agency or make mandatory uptime impossible.
Dark woundcraft
Longer Rot budget, Crosscut extension, transfer on death
Add bounded future damage; prevent infinite extensions/recursive transfers.
Finality burst
Reduced recovery, improved full-cast coefficient, extended cash-in reach
Preserve meaningful commitment unless an earned late-game upgrade intentionally changes it.
Passing Cut
More charges, bounded kill refund, broader corridor
No infinite traversal through walls or endless reset chains.
Party wound synergy
Improve ally DoT extension/cash-in, recognize accelerated damage
Preserve ownership and critical effect hooks; avoid replacing the Playmaker's role.
Horizontal
Conditional off-role interrupt or splash healing as a run upgrade, environmental rot resistance
Not baseline role overlap; team death compensation should not guarantee a final boss win.
8. Engineering work breakdown and acceptance tests
P0 — Build the playable core now
Data-driven preparation/release state machine with Q override, timing bar and shared GCD; Q idle attack.
Generic eligible DoT ledger, tick/extend/resolve events, source attribution, transaction IDs and acceleration hooks; temporary test allies with simple DoTs.
W, E, F and D prototype; charge accounting, validated targeted dash, fixed endpoint, collision; R pulse scheduler and sheathe resolver.
Mastery upkeep prototype, damage coefficients, HUD and basic audiovisual feedback. Make all time/range/coefficients/eligibility values data-driven.
Training room encounter: moving pack, durable boss, enemy telegraphs, target death, scripted ally bleeds and Poise window. Capture combat logs.
P1 — Design iteration and integration
Review actual timing/rotation, align F cooldown, tune Mastery and Rot, define movement/cancel/target behavior, decide auto and Shift abilities, integrate source-specific DoT compensation (especially Volgore Fury), implement final animation/feedback and accessibility. Complete numerical and asset specs before production lock.
Minimum acceptance cases
Test
Expected result
Q idle vs preparing
Idle one immediate Owl hit + GCD; preparing one release, no independent Q hit or second GCD.
Timing boundaries
Early, exact golden start, exact golden end, just before full and exact full deterministically map to specified outcomes; one release only.
Perfect multi-hit
One Mastery stack per successful technique, not per target; at cap refresh; late/full don't spend or grant.
Full release and recovery
Rot applied, ticks during recovery; no new sword action during recovery; click consumes remaining budget only.
Allied DoT
Ally effect resolves once with original damage owner; Judas acceleration telemetry separate; compensation hook once.
Extension
Added damage is finite and genuine, original owner preserved, capped; no recursive extension or on-expire loop.
Poise window
Target vulnerability evaluated once at delivery; no double amplification.
Invalid / dying target
No damage on invalid target; valid death before click skipped; no accidental damage transfer.
Damage application during recovery
New eligible DoT on struck target included at cash-in; unstruck targets untouched.
Passing Cut near vs far
Same unobstructed dash distance; target in swept corridor, each enemy hit once; collision shortens only when necessary; charges/recharge correct.
Interrupt / death
Cancel rules as configured; no ghost strike, duplicated resource or scheduled cash-in after death.
R
Immediate pulse, repeated configured pulses, no Q interaction, one final mass resolution; no Mastery spend.
R vs pending full cast
Default reject if busy, no overlapping prep/recovery or double cash-in.
Rotation across several cycles
All actions obey GCD/CD/charge rules; instrument any idle gaps; compare 6 s and 8 s F CD variants.
High-scaling team
Several allied DoTs, extension, transfer candidate, multi-target cash-in; no runaway recursion, lost source resources or duplicate credit.
Readability and latency
Golden timing feels consistent under simulated latency; non-color feedback legible; pending damage distinguishable from actual HP.
9. Decision log / open items
DECIDED: Ronin after the war, composure not reluctance; both swords normally sheathed, wing glimpsed, no stance switching; mid-range martial caster; charge increases damage; Q universal release and idle direct line attack; golden timing always Owl and grants Mastery; late manual Dark = Rot; full auto Dark = extended sheathe and all eligible DoT cash-in including allies; Passing Cut fixed-distance targeted dash with timing and charges concept; R starts on press, reveals Dark Blade during cleaning, builds/extends nearby wounds and resolves at sheathe; desired more rotational than priority-driven kit.
PROPOSED: Mastery as upkeep, wounds as sole cash-in (latest recommended working direction, needs explicit confirmation); all numbers; W/E/F mapping and effects, D/R mapping as above, cooldown alignment, specific UI/telemetry and DoT implementation defaults. Names are provisional.
OPEN before full production: Auto and six Shift buttons; actual range/shape/target caps/damage coefficients, cooldown start and charge behavior; haste/latency tolerance; cast movement speed, cancellation/CC and retargeting; projectile cash-in semantics; exact Rot duration, tick rates, extension caps and source ownership; ally effect compensation; R pulse cadence/radius/target eligibility/movement/CC; Mastery buff amount/decay and whether upkeep is finalized; lore specifics, actual name, source of cursed weapon; final role power budget and playtests.
REJECTED / superseded: Literal owl predator first, demon form or corruption uptime, four weapon stances, emotional escalation to draw Dark Blade, perfect mixed/double-sword damage, original-key re-press as universal release (now Q), mandatory separate Mastery spender as current direction, standalone ultimate whose only special property is generic wound cash-in.
Next design milestone: Test the Q/W/E/F/D/R core with ally DoTs and a real timeline. Confirm Mastery upkeep and CD cadence, then design Shift buttons to fulfill remaining iconic fantasies (standoff, parry, cutting projectiles, one against many) without overloading the regular rotation. Balance second, after the fantasy feels right.

