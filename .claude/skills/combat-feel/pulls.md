# Designing for the fiftieth cast

Players need to notice what matters while moving, spending resources, tracking output and reading hostile casts. Test whether a cue still helps after repetition. The following is a project test design, not a published benchmark.

## Give each event a job

| Event | Owner | Party | Keep quiet |
|---|---|---|---|
| Repeated builder | Tight release, compact contact and resource change | Source and affected unit where useful | Long trails and duplicate sounds |
| Tick or cleave | Continuous state or grouped impacts | Only actionable changes | A second full mix for every target |
| Threshold crossed | Ready signal near existing focus | Only if allies can exploit it | Re-announcing a capped resource |
| Spender or perfect action | Decisive release and unmistakable consequence | Direction, footprint and opening | Repeating the payout on every tick |
| Dangerous enemy cast | Source, deadline, interrupt status and safe space | Same information to all who must act | Decorative player effects across the warning |
| Interrupt or rescue | Acknowledge the actor and actual result | Clear the danger or reveal remaining danger | Competing success cues from late attempts |

Choose placement by role. The striker may be watching a target's feet. The support may be watching party frames. Validate both. Pair sound and a visible state change for critical information. Preserve meaning at zero camera shake and with sound muted. Keep cursor, cast bars and aiming coordinates stable. If one view is shared, protect the most urgent common decision. Avoid full-screen feedback for personal routine actions.

## Make rates explainable

**Live cues** answer “What just happened and can I act?” **A rolling meter** answers “Am I sustaining output?” **A pull review** answers “Why did that sequence differ?” Use one authoritative event stream with consistent ownership. Avoid playing a sound per meter update. Distinguish cast time, impact time and the UI refresh time.

For any rate, name the numerator, owner, attribution rules, denominator and window. Reuse the game's existing definitions. For a test window [start, end), divide the sum of included outcomes by elapsed seconds. Never compare active-time DPS with whole-pull DPS. When comparing rolling series, align the same window length and endpoints. Treat partial opening windows explicitly.

| Question | Useful measurement | Common false conclusion |
|---|---|---|
| Did my spender matter? | Per-cast contribution and targets actually reached alongside rolling DPS | Flat average means the attack was weak |
| Did the heal save someone? | Effective health restored, overheal separately, target state and time before next damage | High raw HPS proves safety |
| Did I lose rotation time? | Next legal action to actual action when a valid order was pending, classified by lock reason | Every gap is input latency |
| Did mitigation work? | Absorbed amount and source per hit if supported | An applied shield equals damage prevented |
| Did I interrupt in time? | Successful stops per assigned, eligible opportunity plus margin to deadline | Attempts equal successful stops |

**Worked arithmetic.** A 600-damage hit can contribute 120 DPS over a fixed five-second window. If an earlier 600-damage event leaves a rolling window at the same moment, the displayed rate can stay flat. Confirm the new strike at its victim. Keep the meter mathematically honest. Compare a boss-only view to all targets if a cleave inflates the total.

## Run three comparisons

1. **Single decision.** Use the normal camera and a stable target. Compare success with the closest failure. Capture the input and result. If neither player nor observer can locate release, start there.
2. **Rotation.** Repeat the same sequence with movement between casts. Include a reset, a haste change and a cancel when supported. Count missing or duplicated effects. Listen for sounds spilling into the next decision and look for motion returning to idle between casts.
3. **Sustained pull.** Use a representative dungeon pull from the actual game. Include a dangerous cast overlapping the player's best damage window and a forced move during high output. Sample matched early and late sequences. Use the normal HUD and meter. If possible replay the same scene with allied decoration suppressed, then meter hidden, changing only one thing at a time. Compare to the baseline after each probe. A probe identifies a cause and need not become the shipped setting.

If no full encounter exists, use a clearly labeled proxy with scripted allies or recorded effects. Scale duration to the real encounter. Use both quiet and high-density sections. Compare the same mechanics at similar density to distinguish repetition from a harder final phase.

## Decide with two different kinds of evidence

**Fixed replay for mechanics.** Use the same inputs, seed, stats, starting resources, network mode, camera, simulation step and encounter script. Compare the event sequence and target state. If deterministic replay is unavailable, say so and compare repeated matched runs. Quantify ordinary run-to-run variation first. Inspect worst frames at contact and during hostile warnings, not only average frame rate.

**Live play for perception.** Hide build labels. Alternate order across players. Gather brief answers after each block so the question itself does not take attention during combat. Ask “Which attack paid off?”, “When could you safely move?” and “What enemy cast was next?” Record correct calls, missed interrupts per opportunity, avoidable hits, output and a separate comfort/impact rating. Let players explain spontaneous differences. A different live DPS result can reflect changed decisions, even if fixed replay is identical.

Keep a candidate when the intended cue gets easier to recognize or feels better repeatedly, equivalent-input mechanics hold, and the other players can still make their decisions. If output, comfort or comprehension conflict, report the tradeoff. Don't collapse these into one feel score.
