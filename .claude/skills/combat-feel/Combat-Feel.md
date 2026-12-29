# Combat feel • agent playbook

For a four-player, isometric dungeon crawler with keyboard abilities and mouse orders for one hero. Players move between casts, watch output, and respond to dangerous enemies over long pulls. Keep the cursor precise and the next decision readable. Assume keyboard and mouse only.

**A request as short as “Volgore Q feels floaty” is enough.** A selection, clip or ability name can identify the subject. Look up the current binding and mechanics in the project. Treat examples below as hypotheses. The project decides what is true.

## Give this to your coding agent

Put this document in the project, or unpack the full folder at the project root. Append this short instruction to the project rules your agent already reads. Preserve all other instructions. Adjust the path if you used the single file.

> For loose gameplay feedback or a selected hero, ability, animation or combat system, read combat-feel/Combat-Feel.md. Infer the intended experience from the selection and project. Diagnose competing causes, implement the smallest justified change when requested, and verify it. Record what remains subjective. Use prior cases before asking me for tuning parameters.

Existing project files and source code outrank examples. No special agent, engine or trace library is required. The extended files below are optional.

## 1 · Identify the decision the player is making

Capture their words verbatim. Locate the active hero, action, variant and viewer from the current selection, clip, recent change or request. Follow aliases, data definitions and event subscriptions to the runtime path. Check adjacent actions using the same path. Ask one short question only if the remaining ambiguity would change what you edit. If the complaint covers the whole game, compare one frequent action, one spender and one movement order across two heroes before touching shared code.

Write a one-sentence prediction. Example — “When my charged slash hits a boss, I should feel the blade meet resistance and know I can move, even while watching the next enemy cast.” Identify the part you inferred. Preserve deliberate windup, rhythm and skill expression.

## 2 · Locate where the feeling breaks

| Scale | Question | Smallest useful comparison |
|---|---|---|
| Order | Did the game accept the target, position or key I meant? | Stand still vs issue a click during recovery |
| Cast | Can I tell when I commit, release or safely move? | Finish, cancel just before release, move just after |
| Contact | Can I tell what connected and what resisted? | Miss, normal target and anchored boss |
| Rotation | Can I feel the payoff I built toward? | Repeat a normal sequence, then spend at full strength |
| Pull | Can I still read that decision with three allies and a meter? | Same sequence solo, then under a real threat early and late |

Trace only the events relevant to that decision. Connect order, cast, projectile, target contact and displayed result with stable IDs. Keep **input → acknowledgment**, **release → impact**, and **impact → feedback** separate. A long cast and flight time can be intentional. A delayed cue after a confirmed hit needs its own explanation.

## 3 · Turn loose language into competing explanations

| Feedback | Check first | Competing explanation | First reversible probe |
|---|---|---|---|
| “Floaty when I move” | Do feet slide against the floor after the root stops? | Late path update or camera settling | Lock camera for a replay, compare root and planted foot |
| “Hits feel soft” | Does contact agree with the weapon and target? | Several tails bury the onset | Compare one clean hit to the same hit with allied effects |
| “Spells drift out” | Do bar completion, release pose and projectile birth agree? | Travel is clear but arrival lacks a response | Align one release cue to the actual launch |
| “It eats my keys” | Was the press queued, rejected, replaced or canceled? | The action fired without a readable cue | Log the transition and compare to the first visible response |
| “I’m doing DPS but feel weak” | Does the high-value event sound and look like filler? | Meter smooths burst, or party effects dominate | Compare builder and spender with equal output rules |
| “Healing feels empty” | Can I see which ally actually gained health? | Overheal and effective healing look identical | Mark the effective delta at the recipient |
| “I lose the beat” | Does the next legal order match the recovery cue? | Haste, frame spikes, overlapping loops | Repeat at two supported speeds and inspect the first divergence |
| “Fine solo, messy in a pull” | Are allied effects masking local hits or hostile casts? | Busy frames delay all cues | Suppress ally decoration in replay and inspect frame times |

Treat these as routes into investigation. Pick two plausible causes and state what would rule each out. Use evidence to choose. If the evidence is missing, add the smallest useful observation or debug toggle. Avoid a speculative global polish pass.

## 4 · Make one change and protect combat

Prefer per-ability data, presentation timing and local mix changes first. Make shared changes only when a second case shows the same underlying defect. For an improvement request, follow project conventions, implement the best-supported reversible change and run applicable tests. For an analysis request, return the diagnosis and experiment.

For a presentation change, replay the same inputs with the same seed, stats, target state, time window and party actions. Compare per-target outcome order, amounts, ticks, resources, positions, legal movement, queue decisions, cooldowns, cast completion and interrupts. Check any relevant DPS, effective HPS or other rate with the same denominator. Equal totals can hide a changed interrupt or delayed kill. Never silently trade throughput, accuracy or control for spectacle. If evidence points to a gameplay rule, identify that tradeoff and keep it separate.

Use a normal camera and the actual HUD. Judge one action, repeated use and a dense pull. Preserve threat boundaries, targeting, cursor mapping and team openings. Avoid global pauses on routine hits. Give ongoing ticks quiet confirmation. Reserve the strongest cue for the event that changes the player's next choice.

## 5 · Return an answer the player can use

Report the observed failure, competing explanation, exact change and code location, checks run, what stayed fixed, remaining uncertainty and one short A/B question. Include a reproduction or clip when available. Separate “verified by trace” from “preferred by players.” If playback is unavailable, report the untested condition. If the test fails, keep the baseline and record the failed hypothesis.

Keep one short case per investigation with the hero, ability, phase, symptom and build in its heading. Link evidence to the result so later agents can retrieve prior work. Save project-specific facts separately from published research.

**Full folder index** — Read only what the case needs. `diagnosis.md` gives detailed action tests. `pulls.md` covers sustained play and rates. `research.md` distinguishes experiments, production practice and proposals. `cases/` holds examples and a blank record. `tools/README.md` describes the optional replay comparison.
