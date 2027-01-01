"""Instance 0, the Mythic+ control: the authored layout.

One source of truth for the floor plan (tools/maps/plan_instance.py renders
it for review) and, once approved, for the map generator. Everything is in
metres, in the game's world plane (x right, y down the screen); a metre is
55 world px (Config::World::METRE). Design notes: docs/design/INSTANCE_0.md
and docs/design/INSTANCE_0_PLAN.md.

The shape follows the reference dungeon's measured proportions (pull count,
forces, boss gates, pack sizes and spacing); the rooms, mobs and bosses are
our own.
"""

METRE_PX = 55.0
AGGRO_M = 18.0            # about 20 yards (a human, 2026-12-07)
FORCES_REQUIRED = 820     # the reference needs 81% of what its map holds

# ---------------------------------------------------------------------------
# Mobs. forces: what a kill adds to the bar (reference weights: fodder 1,
# mid 5-7, anchor 25-30). body: the checked-in model it uses; tint: a colour
# variant where a body is shared (a Clarity cost, flagged in the plan).
# mechanics: (name, what it does, the answer it asks for).
# ---------------------------------------------------------------------------
MOBS = {
    # Segment 1: the Approach (the gang's yard and the den steps)
    "thug": dict(
        ref="Venom Leech (heals on melee, death circle)",
        name="Gutter Thug", seg=1, tier="fodder", forces=1,
        body="VenoxaridGrunt", tint=None, cc_immune=False,
        mechanics=[
            ("Leech Bite", "its hits heal it for half the damage dealt", "kill it early, cleave"),
            ("Acid Splash", "on death leaves a small acid puddle for 4 s", "step out"),
        ]),
    "enforcer": dict(
        ref="Ravenous Descendant (stacking enrage, soothe/CC)",
        name="Enforcer", seg=1, tier="mid", forces=5,
        body="VenoxaridElite", tint=None, cc_immune=False,
        mechanics=[
            ("Frenzy", "each swing stacks +8% attack speed, to 10 stacks", "any crowd control resets it"),
        ]),
    "hexer": dict(
        ref="Primal Serpent (must-kick cast, random-target spit)",
        name="Hexer", seg=1, tier="mid", forces=7,
        body="VenoxaridChanneler", tint=None, cc_immune=False,
        mechanics=[
            ("Venom Volley", "2.5 s hard cast: damage and Poison on every hero in range (built)", "interrupt every cast"),
            ("Spit", "a bolt at a random hero", "healer load"),
        ]),
    "hulk": dict(
        ref="Twinfang Harrower (CC-immune, frontal, dispellable root, heavy melee)",
        name="Yard Hulk", seg=1, tier="anchor", forces=25,
        body="VenoxaridBehemoth", tint=None, cc_immune=True,
        mechanics=[
            ("Crushing Blow", "every 4th swing: 1.4 s red wind-up, 2.5x damage (built)", "tank defensive"),
            ("Sweeping Breath", "a frontal cone that sweeps 90 degrees", "tank faces it away; others dodge"),
            ("Binding Spit", "roots 2 random heroes for 6 s", "dispel"),
        ]),
    "ringleader": dict(
        ref="Ritual Chieftain (CC-immune, group hit + heal absorb, tank-buster)",
        name="Ringleader", seg=1, tier="anchor", forces=25,
        body="VenoxaridElite", tint="gold, drawn larger", cc_immune=True,
        mechanics=[
            ("Blood Toll", "hits every hero and puts a healing absorb on them", "healer cooldown"),
            ("Gut Hook", "a heavy hit on the tank", "tank defensive"),
        ]),
    "pylon": dict(
        ref="Caustic Mist Totem (gate, pulsing damage)",
        name="Hex Pylon", seg=1, tier="gate", forces=0,
        body="VenoxaridHexTotem", tint=None, cc_immune=True,
        mechanics=[
            ("Unstable Pulse", "pulses damage on every hero within 12 m", "kill its guards first, then break it quickly"),
            ("Gate", "while any pylon stands, the den door stays sealed", "break all four"),
        ]),
    # Segment 2: the Brood Pens
    "brood_hexer": dict(
        ref="High Evolutionist (kick, poison dispel, CC-stoppable Evolve)",
        name="Brood Hexer", seg=2, tier="mid", forces=7,
        body="VenoxaridChanneler", tint="sickly green", cc_immune=False,
        mechanics=[
            ("Venom Bolt", "a cast at a random hero: damage and a Poison", "interrupt; dispel the Poison"),
            ("Evolve", "a channel; if it finishes, its next bolt hits every hero", "crowd control stops it"),
        ]),
    "chain_warden": dict(
        ref="Rattling Writhe (CC-immune, tank-buster, channelled group damage)",
        name="Chain Warden", seg=2, tier="anchor", forces=25,
        body="VenoxaridWarden", tint=None, cc_immune=True,
        mechanics=[
            ("Corrosive Bite", "a heavy hit on the tank", "tank defensive"),
            ("Rattle Chains", "a 4 s channel that hits every hero each second", "healer cooldown"),
        ]),
    "bleeder": dict(
        ref="Bloodletter (puddles on melee)",
        name="Bleeder", seg=2, tier="mid", forces=5,
        body="VenoxaridGrunt", tint="blood red", cc_immune=False,
        mechanics=[
            ("Bloodletting", "its hits leave a blood puddle under its target for 8 s", "the tank keeps the pack moving out of puddles"),
        ]),
    "sapper": dict(
        ref="Demolitionist (rushes a hero; the suicide detonation is a follow-up)",
        name="Venoxarid Sapper", seg=1, tier="mid", forces=2,
        body="VenoxaridSapper", tint=None, cc_immune=False,
        mechanics=[
            ("Rush", "a quick, fragile melee body that charges the nearest hero (detonation not built yet)", "kill it before it reaches the healer"),
        ]),
    "hatchling": dict(
        ref="Hatchling (eggs, fixate, CC and slows)",
        name="Hatchling", seg=2, tier="add", forces=0,
        body="VenoxaridDiver", tint=None, cc_immune=False,
        mechanics=[
            ("Hatch", "eggs hatch when stepped on, or when the pack beside them is pulled", "walk around the eggs"),
            ("Nascent Hunger", "fixates a random hero", "crowd control and slows; kill them"),
        ]),
    # Segment 3: the Altar approach
    "cutter": dict(
        ref="Blade of the Altar (random-target extra damage)",
        name="Cutter", seg=3, tier="mid", forces=5,
        body="VenoxaridCutter", tint=None, cc_immune=False,
        mechanics=[
            ("Laced Edge", "every few seconds cuts a random hero: a short bleed", "healer load"),
        ]),
    "chosen": dict(
        ref="Ula'tek's Chosen (must-kick group cast, line-attack channel)",
        name="Altar Chosen", seg=3, tier="anchor", forces=25,
        body="VenoxaridChosen", tint="drawn larger", cc_immune=False,
        mechanics=[
            ("Mass Envenom", "a cast that hits every hero", "interrupt every cast"),
            ("Toxic Surge", "a 5 s channel: line attacks sweep out from it, and every hero takes pulsing damage", "dodge the lines; healer cooldown"),
        ]),
    "venomling": dict(
        ref="Living Venom (bursts on death, stagger kills)",
        name="Venomling", seg=3, tier="fodder", forces=1,
        body="VenoxaridPrisoner", tint="green glow", cc_immune=False,
        mechanics=[
            ("Venom Burst", "bursts on death, hitting every hero", "stagger the kills so the healer can top up between bursts"),
        ]),
    "colossus": dict(
        ref="Ascendant Serpent (mini-boss: spread, adds, tornadoes, frontal + pushback)",
        name="Slag Colossus (mini-boss)", seg=3, tier="miniboss", forces=30,
        body="MagnarokBurner", tint=None, cc_immune=True,
        mechanics=[
            ("Bound", "held by four conduit pylons; break them to free it", "clear the room, break the conduits"),
            ("Slag Spray", "spits on 3 random heroes: a cleave around each", "spread loosely"),
            ("Brood", "each Slag Spray hatches small adds where it lands", "group up for cleave"),
            ("Slag Whirls", "three slow fire tornadoes wander the room", "dodge"),
            ("Searing Breath", "a frontal cone with pushback", "tank faces it away and uses a defensive"),
            ("Quench (built)", "kite it into the coolant pool: the fire goes out and it turns Brittle", "an optional, rewarded play"),
        ]),
    "conduit": dict(
        ref="Infusion Totem (frees the mini-boss)",
        name="Conduit Pylon", seg=3, tier="gate", forces=0,
        body="VenoxaridHexTotem", tint="orange", cc_immune=True,
        mechanics=[
            ("Binding", "while any conduit stands, the Colossus cannot be hit", "break all four"),
        ]),
    "coil_spawn": dict(
        ref="Uncoiled Writhe (boss add: fixate, mirror damage, kickable casts)",
        name="Coil Spawn (boss 2 add)", seg=2, tier="add", forces=0,
        body="VenoxaridGrunt", tint="violet", cc_immune=False,
        mechanics=[
            ("Mirror", "damage dealt to it is also dealt to the Brood Overlord", "stack them and use damage cooldowns"),
            ("Toxic Atrophy", "three of the five cast it", "interrupt or crowd control"),
        ]),
}

# ---------------------------------------------------------------------------
# Geometry: rooms are discs (x, y, radius), corridors are polylines with a
# width. Everything else is solid wall.
# ---------------------------------------------------------------------------
ROOMS = {
    "crash":   (0, 0, 25),
    # The Approach: an irregular yard built from overlapping discs.
    "yard_w":  (70, -5, 32),
    "yard_c":  (108, 5, 34),
    "yard_e":  (142, -6, 28),
    "yard_n":  (98, -48, 22),
    "yard_s":  (112, 46, 20),
    "yard_sw": (50, 30, 16),
    "yard_nw": (52, -38, 16),
    "boss1":   (208, -5, 26),
    # The Brood Pens: a long corridor with egg rooms off it.
    "pen_ne":  (205, 122, 14),
    "pen_s":   (168, 184, 15),
    "pen_nw":  (134, 118, 16),
    "boss2":   (88, 155, 28),
    # The Altar approach.
    "gate":    (122, 330, 30),
    "court":   (272, 320, 22),
    "boss3":   (324, 318, 28),
}

CORRIDORS = {
    "entry":    ([(20, 0), (45, 0)], 12),
    "den":      ([(166, -5), (184, -5)], 10),
    "walk1":    ([(232, -5), (265, -5), (280, 45), (275, 120), (240, 150)], 10),
    "pens":     ([(240, 150), (112, 150)], 12),
    "pen_ne":   ([(205, 150), (205, 128)], 8),
    "pen_s":    ([(168, 150), (168, 172)], 8),
    "pen_nw":   ([(134, 150), (134, 128)], 8),
    "walk2":    ([(62, 158), (30, 172), (20, 240), (50, 300), (96, 324)], 10),
    "gate_exit": ([(150, 333), (168, 333)], 10),
    "fork_n":   ([(168, 333), (190, 298), (250, 302), (266, 312)], 10),
    "fork_s":   ([(168, 333), (180, 378), (228, 390), (260, 358), (268, 336)], 11),
    "altar":    ([(290, 318), (300, 318)], 10),
}

# Pillars: solid stone (x, y, radius). They block movement and line of sight:
# casters need sight of a hero to cast, so a tank can break sight behind one
# and drag the casters in to the pack (the M+ line-of-sight pull). Kept
# 5 m or more clear of every pack, so no pack spawns inside one.
PILLARS = [
    (63, 10, 2.5),     # between the opening chain's packs
    (86, -12, 3.0),    # the yard's west-centre: breaks 1-05 from the crash
    (98, 18, 2.5),     # in front of 1-09's hexer
    (116, -10, 3.0),   # yard centre, 1-07 / 1-10
    (134, 0, 2.5),     # before 1-10
    (74, -46, 2.0),    # the north-west nook: 1-04 to 1-05
    (112, -38, 2.5),   # the north nook: 1-06 / 1-08
    (154, -18, 2.0),   # by the den steps
]

# The coolant pool in the gate room (water: the Colossus can be quenched).
POOLS = [(112, 352, 5)]

# Doors: sealed until every enemy of its gate group is dead.
DOORS = [
    dict(name="Den door", x=172, y=-5, opens_on="pylons", note="four Hex Pylons broken"),
    dict(name="Boss 1 exit", x=234, y=-5, opens_on="boss1", note="Iron Juggernaut dead"),
    dict(name="Boss 2 exit", x=60, y=158, opens_on="boss2", note="Brood Overlord dead"),
    dict(name="Gate room exit", x=153, y=333, opens_on="colossus", note="Slag Colossus dead"),
]

# Named points the game looks for (not collision, not spawns). boss1_reveal is
# 5 m past the Den door, in the corridor to the Iron Juggernaut: the first
# living hero to stand beyond it, with the door open, starts the reveal (the
# camera moment "boss1_reveal", assets/camera_moments.csv). It is 35 m from the
# Juggernaut, outside its 18 m aggro, so the camera swings before anyone is in
# range. The Den door's own box is a marker too ("Den door").
#
# boss3_reveal is the Altar Fiend's: just inside his room (the "altar" corridor
# runs x 290..300; his room is x 296..352), 21 m from him and 3 m outside his
# 18 m aggro. There is no door before him: the first living hero past it, out
# of a fight, starts the reveal and his roar (the camera moment "altar_roar");
# when it ends he is awake and pulled. It is close on purpose: his fight (the
# Altar Rite's beams, the Cleavers) is built around his own room, so he must
# be pulled from where the crew would have pulled him, not from the corridor. "segment" is the
# segment the point belongs to: it is written only when that segment is built.
MARKERS = [
    dict(name="boss1_reveal", x=177, y=-5, segment=1,
         note="past the Den door, 35 m from Boss 1"),
    dict(name="boss3_reveal", x=309, y=318, segment=3,
         note="inside the Altar Fiend's room, 21 m from him"),
]

BOSSES = [
    dict(key="boss1", name="Iron Juggernaut", x=212, y=-5, body="VenoxaridJuggernaut / Breached"),
    dict(key="boss2", name="Brood Overlord", x=86, y=155, body="VenoxaridOverlord"),
    dict(key="boss3", name="The Altar Fiend", x=330, y=318, body="AltarFiend"),
]

# ---------------------------------------------------------------------------
# Packs. mobs: {mob: count}. pull: the planned route's pull number (None =
# skippable). gate: the gate group a pack's pylon belongs to. The route is a
# plan, not a rule: players choose their own.
# ---------------------------------------------------------------------------
PACKS = [
    # ---- Segment 1: the Approach (the yard) -----------------------------
    # Pull 1, the opening chain: the Ringleader's crew dragged into the
    # Hulk and the hexers by the west pylon.
    dict(id="1-01", x=50, y=-8, mobs={"ringleader": 1, "enforcer": 3, "thug": 1}, pull=1),
    dict(id="1-02", x=54, y=24, mobs={"hulk": 1, "hexer": 2, "thug": 1}, pull=1, pylon=(42, 34)),
    dict(id="1-03", x=74, y=6, mobs={"enforcer": 6, "hexer": 1, "thug": 1}, pull=1),
    dict(id="1-04", x=62, y=-36, mobs={"ringleader": 1, "hexer": 1, "thug": 1}, pull=2, pylon=(50, -46)),
    dict(id="1-05", x=86, y=-28, mobs={"enforcer": 3, "hexer": 1, "thug": 2}, pull=2),
    dict(id="1-06", x=100, y=-54, mobs={"ringleader": 1, "thug": 2}, pull=3),
    dict(id="1-07", x=108, y=-24, mobs={"enforcer": 2, "thug": 2}, pull=3),
    dict(id="1-08", x=124, y=-40, mobs={"hexer": 2, "enforcer": 2}, pull=3, pylon=(132, -50)),
    dict(id="1-09", x=124, y=30, mobs={"hulk": 2, "hexer": 1}, pull=4, pylon=(134, 44)),
    dict(id="1-10", x=144, y=8, mobs={"ringleader": 1, "hexer": 1, "enforcer": 2}, pull=4),
    dict(id="1-11", x=160, y=-10, mobs={"hulk": 1, "hexer": 1, "enforcer": 2, "thug": 3}, pull=5),
    dict(id="1-12", x=84, y=40, mobs={"hexer": 2, "enforcer": 1}, pull=None),
    dict(id="1-13", x=112, y=58, mobs={"hulk": 1, "thug": 1}, pull=None),
    dict(id="1-14", x=96, y=56, mobs={"thug": 3, "enforcer": 1}, pull=None),
    dict(id="1-15", x=150, y=-26, mobs={"enforcer": 2}, pull=None),
    # Optional sappers off the pull-2 route (forces 6): skip or spend the time.
    dict(id="1-16", x=40, y=-32, mobs={"sapper": 3}, pull=None),
    # ---- Segment 2: the Brood Pens --------------------------------------
    dict(id="2-01", x=230, y=150, mobs={"bleeder": 2, "brood_hexer": 1}, pull=6),
    dict(id="2-02", x=205, y=120, mobs={"chain_warden": 1, "bleeder": 1}, pull=6, eggs=4),
    dict(id="2-03", x=208, y=152, mobs={"bleeder": 2, "brood_hexer": 1}, pull=6),
    dict(id="2-04", x=186, y=148, mobs={"bleeder": 2, "brood_hexer": 1}, pull=6),
    dict(id="2-05", x=168, y=186, mobs={"chain_warden": 1, "bleeder": 3, "brood_hexer": 2}, pull=7, eggs=4),
    dict(id="2-06", x=122, y=152, mobs={"bleeder": 2}, pull=8),
    dict(id="2-07", x=128, y=114, mobs={"chain_warden": 1, "brood_hexer": 2}, pull=None, eggs=6),
    dict(id="2-08", x=140, y=114, mobs={"bleeder": 2, "brood_hexer": 1}, pull=None),
    # ---- Segment 3: the gate room, the fork, the court ------------------
    dict(id="3-01", x=100, y=312, mobs={"cutter": 2, "brood_hexer": 1}, pull=9),
    dict(id="3-02", x=98, y=344, mobs={"cutter": 1, "brood_hexer": 1}, pull=9),
    dict(id="3-03", x=118, y=306, mobs={"cutter": 2, "venomling": 4}, pull=9),
    dict(id="3-04", x=128, y=334, mobs={"colossus": 1}, pull=10, conduits=4),
    dict(id="3-05", x=138, y=318, mobs={"cutter": 2}, pull=10),
    # South fork: longer and richer (the planned route).
    dict(id="3-06", x=176, y=372, mobs={"chosen": 1, "cutter": 2}, pull=11),
    dict(id="3-07", x=192, y=386, mobs={"venomling": 6}, pull=11),
    dict(id="3-08", x=216, y=390, mobs={"chosen": 1, "cutter": 1}, pull=12),
    dict(id="3-09", x=234, y=382, mobs={"venomling": 6, "cutter": 1}, pull=12),
    dict(id="3-10", x=254, y=362, mobs={"hulk": 1, "cutter": 2}, pull=13),
    dict(id="3-11", x=264, y=344, mobs={"cutter": 3, "brood_hexer": 2}, pull=13),
    # The court before the altar.
    dict(id="3-12", x=278, y=322, mobs={"ringleader": 2, "cutter": 2, "chosen": 1}, pull=14),
    dict(id="3-13", x=306, y=318, mobs={"cutter": 2}, pull=15),
    # North fork: shorter, fewer forces (skippable).
    dict(id="3-14", x=180, y=302, mobs={"chosen": 1, "cutter": 1}, pull=None),
    dict(id="3-15", x=212, y=298, mobs={"venomling": 4, "cutter": 2}, pull=None),
    dict(id="3-16", x=240, y=302, mobs={"hulk": 1, "brood_hexer": 1}, pull=None),
    dict(id="3-17", x=276, y=300, mobs={"cutter": 2, "brood_hexer": 1}, pull=None),
]

# Boss pulls of the planned route, in order with the trash pulls.
BOSS_PULLS = {5: "boss1", 8: "boss2", 15: "boss3"}


def mob_spots(pack):
    """Where each of a pack's mobs stands, in metres: [(mob, x, y)], the
    heaviest first, on a ring around the pack's centre (one mob: at it).
    The plan renderer and the map generator both place mobs with this."""
    import math
    mobs = []
    for m, n in sorted(pack["mobs"].items(), key=lambda kv: -MOBS[kv[0]]["forces"]):
        mobs += [m] * n
    ring = max(3.0, 1.2 + 0.55 * len(mobs)) * 0.55
    out = []
    for i, m in enumerate(mobs):
        ang = 2 * math.pi * i / len(mobs)
        rr = 0.0 if len(mobs) == 1 else ring
        out.append((m, pack["x"] + math.cos(ang) * rr, pack["y"] + math.sin(ang) * rr))
    return out
