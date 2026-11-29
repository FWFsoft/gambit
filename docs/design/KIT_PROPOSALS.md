# Kit proposals for the eight characters without a kit (I1, issue #114)

**Status: Proposed.** A human approves each kit before I2 builds it. The
full proposals are in `docs/design/DECISIONS.md`, one entry each. Each entry
covers the kit with numbers, where it departs from the concept, the
archetype check, the enemy question it answers, combos, engine work and
open questions. The source is `docs/design/CHARACTER_CONCEPTS.md`.

| Character | Archetype | Identity in one line | Question it answers | Build | Biggest open question |
| --- | --- | --- | --- | --- | --- |
| [Valthor](DECISIONS.md#2026-11-29-proposed-kit-valthor-i1-issue-114) | Defender | Claims ground; attackers there turn Vulnerable; Judgment cashes the crew's Vulnerable in as a map-wide stun | Behemoth (and the future Bruiser) | M | Should Judgment consume Vulnerable and stay global? |
| [Namora](DECISIONS.md#2026-11-29-proposed-kit-namora-i1-issue-114) | Defender | Two stances switched by her breath: pull in (taunt) or blow away; banks Guard and hands it to an ally | Behemoth; backup for Channeler and Diver | M | One RMB that alternates with her stance, or explicit Inhale and Exhale? |
| [Mordryn](DECISIONS.md#2026-11-29-proposed-kit-mordryn-i1-issue-114) | Striker | The Guardian builds rage; the Demon is a damage window that lasts as long as he keeps hitting | Juggernaut; the Swarm | M | Cap the Demon form at 16 s, or no cap while he keeps hitting? |
| [Fagan](DECISIONS.md#2026-11-29-proposed-kit-fagan-i1-issue-114) | Playmaker | A con-man with a harmless knife and pocket sand who pulls out a relic for 6 s, then cashes it in | Diver; Channeler | L | Keep the Box of Living Metal as a no-damage setup relic, or cut to two relics? |
| [Eliana](DECISIONS.md#2026-11-29-proposed-kit-eliana-i1-issue-114) | Winger | Weakens the pack so the crew's hits heal her; a totem she gives away, then follows | Warden (the totem's heal pulse) | M | Is a teleport of up to 1400 px to the totem too much mobility for a Winger? |
| [Stitches](DECISIONS.md#2026-11-29-proposed-kit-stitches-i1-issue-114) | Winger | A field medic who takes the crew's Wound on himself as fuel | Warden (heals on every hit); the future Bruiser | S | Is putting Wound on allies acceptable when every heal is a net gain? |
| [Lilith](DECISIONS.md#2026-11-29-proposed-kit-lilith-i1-issue-114) | Winger | Allies heal by hurting debuffed enemies; healed enemies are Cursed; snapping her bond Corrupts a pack | Warden; backup for Channeler | M | Is dropping Wound on enemies (a Winger may deal no damage) acceptable? |
| [MILES](DECISIONS.md#2026-11-29-proposed-kit-miles-i1-issue-114) | Winger | Pings enemies to bank Mend, then uploads into an ally anywhere to deliver it, doubled | Channeler (backup); Warden only if Mend frees prisoners | L | Is a global jump acceptable for a Winger, given the mobility limits? |

## Questions that cut across kits

1. **Do Mend ticks free Warden prisoners?** Today only direct heals
   (`healPlayer`) do. MILES heals almost only through Mend, and Lilith
   partly does.
2. **Vulnerable on enemies from a Winger** (Eliana, Lilith) counts as a
   DMG trait in `specs/infusion-builds.md`. It is proposed here as a setup
   for others, like Kade's Expose.
3. **"Overclock"** is both MILES' passive and the Striker signature
   talent. One of them needs a new name.
4. **Winger mobility versus Playmaker mobility:** two Winger proposals
   (MILES' global jump, Eliana's totem teleport) cross the map faster than
   any Playmaker. `ARCHETYPES.md` says Playmakers are the fastest, and
   `specs/enemy-roles.md` says Wingers should be hyper-mobile. A human
   should decide which rule wins.

## Build order: one per archetype at a time

Among the eight are 4 Wingers, 2 Defenders, 1 Striker and 1 Playmaker.
The roster already has 5 Strikers, 4 Playmakers and 2 Defenders, but only
**one Winger (Isaac)**, so every crew's Winger is Isaac today.

| Wave | Winger | Defender | Striker | Playmaker |
| --- | --- | --- | --- | --- |
| 1 | Stitches (S) | Namora (M) | Mordryn (M) | Fagan: base kit and one relic (L, split) |
| 2 | Lilith (M) | Valthor (M) | | Fagan: the other two relics |
| 3 | Eliana (M) | | | |
| 4 | MILES (L) | | | |

Each wave adds at most one kit per archetype, so each archetype gets a
new choice and can be tuned against the others in one ArenaSim pass. The
Wingers trail into waves 3 and 4 because there are four of them. If the
Winger shortage matters more than the one-per-archetype rhythm, build
Lilith in wave 1 alongside Stitches. MILES goes last: he is the largest
build, and his Warden answer depends on the Mend question above.
