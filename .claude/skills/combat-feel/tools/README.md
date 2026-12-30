# Optional replay comparison

Requires Python 3.9+ and the standard library. Run from the extracted combat-feel directory.

    python3 tools/compare.py fixtures/base.json fixtures/cue-only.json
    python3 tools/compare.py fixtures/base.json fixtures/late.json

The first pair changes cue timestamps only. The second keeps the damage rate while a hit moves past an enemy deadline. Its nonzero exit is expected. All three fixtures are synthetic. No game integration is assumed.

For real input, prefer the project's existing capture and compare harness. Otherwise ask the agent to export equivalent replay events using the example format. Never use these fixtures as evidence of an actual issue.

* One JSON object per file. Use a stable scenario identifier covering seed, stats, inputs and simulation configuration, plus actor, positive duration_ms and the ordered events array. Exclude variant labels from the identifier. Capture the same interval in both runs.
* Each event needs a stable unique string id, actor, action, target, kind and t_ms. Include a stable ordering for ties. The clock starts at zero and excludes the endpoint. Give damage and effective_heal rows nonnegative amounts. Include actual healing only after health caps. Track overheal in another field. Use the game's ownership attribution consistently.
* Include other authoritative fields directly in each event as needed, such as tick, order, cast_id, health, cooldown, position, resource, interrupt_result or next_legal_tick. Represent a new state transition as an additional row. Comparison is strict, including order, field presence and numeric representation. Normalize comparable fields in your exporter. Do not silently discard mechanical differences.
* Only optional top-level event fields visual_ms and audio_ms are excluded from equality. Each represents one associated presentation onset on the same clock. Omit unmeasured onsets. The script reports coverage in groups with observations, plus signed median and worst absolute offset from that event. Check raw rows when cues disappear. A negative offset can be intentional anticipation. Separate release and impact into distinct events. Software submission times estimate pipeline behavior only.
* Output rates cover the selected actor for the full window. Missing rate rows are labeled. All actors' events are compared. Exit 0 means identical exported mechanics, 1 means a difference, and 2 means invalid or unmatched inputs. A match cannot prove a complete capture, equivalent human performance or better feel. Use fixed inputs here and evaluate live sessions separately.
