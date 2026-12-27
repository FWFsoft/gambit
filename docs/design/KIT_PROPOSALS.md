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
| [MILES](DECISIONS.md#2026-11-29-proposed-kit-miles-i1-issue-114) | Winger | *Replaced by [miles-kit.md](miles-kit.md).* Pings enemies to bank Mend, then uploads into an ally anywhere to deliver it, doubled | Channeler (backup); Warden only if Mend frees prisoners | L | Is a global jump acceptable for a Winger, given the mobility limits? |

## Answers from a human (2026-11-29)

1. **Mobility:** it is fine for now that one character (Fagan, the
   Playmaker) is slower than the mobile Wingers. The Winger mobility stays
   as proposed.
2. **Wingers:** "we should have more Wingers." Stitches as a crew's only
   Winger heals one ally at a time, well under Isaac; more Winger choices
   (Lilith, Eliana, MILES) are wanted, so their build waves may move up.
   Stitches also gets more healing: the leap heal goes from 25 to 60
   every 8 s to 40 to 90 every 6 s, and Let Me See That heals 10 per Wound
   stack it moves (at least 20).
3. **Valthor's Judgment:** his domain or his screen, not map-wide, unless
   something enhances it.
4. **Shields:** Dominion Pulse shields the crew, and Mordryn's rage counts
   any shield.
5. **Fagan's Box knife:** keep it (capped at +3 s of the crew's Wound per
   target per pull), framed like Kade's Expose: he amplifies the crew's
   damage without dealing any himself.
6. **Namora:** Exhale gets a minor taunt (1.5 s).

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
   should decide which rule wins. Stitches' Bloody Blur (+100% speed for
   3 s) and Lilith's Veil are also Playmaker-sized, while Fagan, the one
   new Playmaker, has only a 180 px hop.

## Rules every kit follows (from the pillar review)

The pillar review on PR #147 found the same few accidents in several
kits, all from how effects stack in `EffectManager` today. The entries
now follow these rules; I2 should too.

1. **Stacking effects refresh all their time** when a stack is added
   (`StackBehavior::Stacks`: Mend, Wound, Vulnerable, Fortified, Slow,
   Haste and so on). So "+1 X per hit" or "+1 X a second" means
   permanent uptime at its cap while the source keeps going. The cap is
   the real limit, so every such source has one.
2. **Extending effects add their time** on every application
   (`StackBehavior::Extends`: Stealth, Cursed, Blessed, Snared, Confused,
   Inspired, Marked). A repeated source of one of these says "for N s,
   set rather than added", or uses something up (the rivet Snare uses up
   Slow, the topple uses up Confused).
3. **"At most N stacks from X"** means X adds stacks only while the
   target has fewer than N in total. No per-source bookkeeping is needed,
   and other sources can still go above N.
4. **Proc depth is 1** (`specs/infusion-builds.md`): echoed heals (The
   Lovers), reflected damage (Aegis) and resolved damage over time
   (Instant Gratification) fire no on-hit infusions and never echo again.
5. **Shields:** `grantShield` keeps the larger of two shields today. A
   shield that adds up (Dominion Pulse) is small engine work and is
   capped.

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
