"""Writes docs/copy/REVIEW.md from assets/text/en.txt: every string, where it
shows, and a flag column for the human copy pass (#85)."""
import os
import re

W = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..") + "/"

WHERE = [
    ("genus.", "Genus names: suit, tooltips, scoreboard"),
    ("tree.", "Suit tree names"),
    ("grade.", "Infusion grade names"),
    ("archetype.", "Role names: character select, HUD"),
    ("status.", "Crown tooltip (status names)"),
    ("crown.", "Crown item tooltip"),
    ("part.", "Infusion part names and effects (pack tooltips)"),
    ("enemy.", "Enemy name on the target plate / boss bar"),
    ("kit.", "Character select sheet, action bar tooltips"),
    ("ability.flash", "Action bar tooltip (Flash, D)"),
    ("core.", "Core ability (E): suit, action bar"),
    ("infusion.", "Genus effects: suit tooltips, scoreboard"),
    ("talent.", "Suit slot (talent) names and tooltips"),
    ("hud.connecting", "HUD before the match state arrives"),
    ("hud.target", "Target plate"),
    ("hud.aggro", "Target plate: who the enemy is on"),
    ("hud.threat", "Target plate: threat bar"),
    ("hud.bar", "Action bar and own health bar"),
    ("hud.tooltip", "Action bar tooltips"),
    ("hud.top", "Top bar: round, ship, scrap"),
    ("hud.camera", "Camera hint, bottom left"),
    ("hud.compact", "Compact HUD"),
    ("hud.cast", "Enemy cast bar"),
    ("banner.", "Centre-screen banner (title 34 px, subtitle 15 px)"),
    ("float.", "Floating text over the world"),
    ("score.", "Scoreboard (O) and end screen"),
    ("suit.summary", "Suit screen: right-hand summary"),
    ("suit.node", "Suit screen: slot tooltips"),
    ("suit.", "Suit screen (B)"),
    ("ascend.", "Ascension confirm popup"),
    ("pack.", "Pack quick view (I)"),
    ("lobby.", "Lobby panel before landing"),
    ("end.", "Victory / defeat screen"),
    ("down.", "Downed overlay"),
    ("prompt.", "Prompt line above the action bar (objectives)"),
    ("camp.", "Night camp panel (camped away from the ship)"),
    ("ready.", "Ready button (suit screen, camp)"),
    ("menu.title", "Title screen"),
    ("menu.charsel", "Character select"),
    ("menu.main", "Main menu"),
    ("menu.away", "Main menu while your match runs on"),
    ("menu.settings", "Settings window"),
    ("menu.pause", "Pause menu"),
    ("crew.", "Crew cards (left) and help pings"),
    ("intro.", "Landing intro"),
    ("world.", "Labels in the world"),
]

FLAGS = {
    "banner.daybreak.sub": "Unclear (the example in #85): it means that wherever you are at nightfall is where you camp.",
    "banner.zone_closing.title": "Never shown: nothing sends ZoneShrinking any more.",
    "banner.zone_closing.sub": "Never shown (see the title).",
    "banner.ship_upgraded.sub": "Inconsistent name: 'safe zone'; the HUD calls it 'the ring around the ship'. Turrets: only the roof turrets, once repaired.",
    "banner.diver.sub": "Incomplete: a knock-up also catches it.",
    "banner.juggernaut.sub": "Jargon: 'Stagger' means stun, grab or knock-up. 'armour' (UK) where items say 'armor'.",
    "banner.roof_turret.sub": "Unclear: its kills go to whoever hit the foe last.",
    "banner.night.sub": "Vague: says nothing of what camping gives (a partial heal, more with crew near).",
    "banner.boss.sub": "Unclear: 'it' is the Matriarch, unnamed; 'the ship is lost' (it just cannot be attacked in the finale).",
    "banner.play_made.sub": "Long: may run past the banner band with a long hero name.",
    "hud.top.scrap_maxed": "Jargon: 'FORT' for a fully upgraded ship.",
    "hud.top.outside_zone": "Inconsistent name: 'Blue Zone' here, 'Shield edge' on the line above.",
    "hud.top.ship_and_shield": "Inconsistent name: 'Shield edge' vs 'Blue Zone' warning.",
    "menu.main.window_title": "Name: 'Blue Zone' (the title art's name) vs 'Alien Arena' in the design docs. Decide the game's name.",
    "camp.alone": "Vague: 'Rest is thin'; the line below gives the number.",
    "camp.allies_one": "Vague: 'a better night's rest' (a bigger heal).",
    "camp.allies_many": "Vague: 'a better night's rest' (a bigger heal).",
    "camp.ambush_warning": "Vague: 'Something' is a dawn ambush pack.",
    "camp.dawn_in": "Jargon: '(hard limit)'.",
    "suit.ready_count": "Jargon: 'hard limit'. Long for its line.",
    "camp.ready_count": "Wording differs from suit.ready_count for the same thing.",
    "suit.how_to": "Too long for its box: runs off the right edge of the suit window at 1280 px. 'dots' is jargon for the grade pips (Refined, Exalted).",
    "suit.not_built": "Placeholder shown to players.",
    "suit.summary.graded_soon": "Placeholder '(soon)' shown to players.",
    "score.effect_graded_soon": "Placeholder '(soon)' shown to players.",
    "suit.combine_button": "'->' arrow: fine in the default font; check in a translation.",
    "hud.bar.legs": "Unclear: lower-case 'legs' on Jeff's slot (it stands him up).",
    "hud.bar.no_core": "Lower case, unlike the other slot labels.",
    "hud.top.round": "Spacing done with runs of spaces; a translation must keep them.",
    "hud.top.night": "Spacing done with runs of spaces; a translation must keep them.",
    "part.scaled": "Jargon: 'x1.25' role multiplier.",
    "talent.share_the_load.desc": "Number in words ('a quarter'), not filled from the code (TalentTuning SHARE_THE_LOAD_SHARE).",
    "talent.tailwind.desc": "'2 s' is fixed text; the code uses Haste's default duration.",
    "talent.escape_artist.desc": "'twice' (2 Haste stacks) in words, not from the code.",
    "talent.last_stand.desc": "'1 health' fixed in text.",
    "talent.affliction.desc": "The status list is fixed text; check it against hasAffliction().",
    "menu.charsel.pick_hint": "Dev wording: 'prototype'.",
    "talent.hybrid_vigor.desc": "Long for a slot tooltip after the G5 rework; '{pct}%' appears twice.",
    "talent.purifier.desc": "'once a second' in words, not from the code (PURIFIER_GATE_MS).",
    "talent.arrival.desc": "'x2' Haste is fixed text, not from the code.",
    "talent.lightning_rod.desc": "'x2' Fortified is fixed text; 'attack you' is a taunt (jargon elsewhere).",
    "talent.conduit.desc": "'1 stack' fixed text; it also never gives more than you hold (not said).",
    "talent.gather.desc": "Incomplete: it gathers for 0.6 s of flight, and Doomed debuffs are copied, not taken.",
    "talent.bastion.desc": "'1 Guard' and 'by 1' fixed text.",
    "talent.overkill.desc": "Long: two rules in one tooltip (stacks give crit damage and chance; chance past 100% turns into damage). Wording rewritten by an agent for the G5 Overkill fix; needs a human pass.",
    "talent.overclock.desc": "'each fight' means an enemy within 400 after 5 s with none (not said); Fortified holds the Vulnerable off (not said).",
    "talent.momentum.desc": "'1% per 1%' ratio is fixed text.",
    "suit.node.signature": "Gold ring has no words; this line is the only label for it.",
    "menu.charsel.concept_body": "Dev wording: 'prototype'.",
    "menu.charsel.in_development_row": "Dev wording.",
    "kit.no_guys_passive": "",
    "crown.listen": "Long: the tooltip runs to three or four lines with Share and Throne.",
    "infusion.venoxarid.offense.desc": "Fixed in this PR: said 'gain Wound'; the code applies Poison.",
    "part.crown.desc": "Fixed in this PR: said '(up to 5)'; wrong for Sharpened (cap 1).",
    "world.objective.frogs": "Short label vs the prompt's wording ('Save the frogs').",
    "suit.field_station": "Two spaces before '(until dawn)': house style or slip?",
    "end.victory_line": "'off-world' vs 'off world'.",
    "menu.settings.classic_tip": "Long tooltip; check it fits.",
    "menu.settings.modern_tip": "Long tooltip; check it fits.",
}

CURLY = re.compile(r"[\u2018\u2019\u201c\u201d]")


def where(key):
    for prefix, text in WHERE:
        if key.startswith(prefix):
            return text
    return "?"


def auto_flags(key, text):
    out = []
    if CURLY.search(text):
        out.append("Curly quote: the default font draws it as '?'.")
    body = re.sub(r"\{[a-z0-9_]+\}", "", text)
    if key.startswith(("kit.", "core.", "infusion.", "ability.")) and re.search(r"\d", body):
        out.append("Number in the text, not filled from the code.")
    if key.startswith("banner.") and key.endswith(".sub") and len(text) > 50:
        out.append(f"Long for a banner ({len(text)} chars; the dark band is sized to the title).")
    if key.endswith(".desc") and len(text) > 220:
        out.append(f"Long tooltip ({len(text)} chars).")
    return out


lines = open(W + "assets/text/en.txt").read().split("\n")
rows = []
for line in lines:
    m = re.match(r"^([a-z0-9_.]+) = (.*)$", line)
    if not m:
        continue
    key, text = m.group(1), m.group(2)
    if text.startswith('"') and text.endswith('"'):
        text = text[1:-1].replace('\\"', '"')
    flags = []
    if FLAGS.get(key):
        flags.append(FLAGS[key])
    flags += auto_flags(key, text)
    rows.append((key, where(key), text, flags))

flagged = sum(1 for r in rows if r[3])
out = []
out.append("# Copy review sheet (#85)\n")
out.append("Every player-facing string the game reads from `assets/text/en.txt`,")
out.append("with where it shows and a flag where it may need a human's pen. The")
out.append("flags are suggestions; nothing here has been reworded. To change a")
out.append("string, edit `assets/text/en.txt` (keep every `{placeholder}`), then")
out.append("run `ctest -R Text`. Regenerate this sheet with")
out.append("`python3 tools/text/review_sheet.py`.\n")
out.append(f"**{len(rows)} strings, {flagged} flagged.**\n")
out.append("| Key | Where it shows | Text | Flag |")
out.append("|---|---|---|---|")


def cell(s):
    return s.replace("|", "\\|").replace("\n", "<br>")


for key, w, text, flags in rows:
    out.append(f"| `{key}` | {cell(w)} | {cell(text)} | {cell(' '.join(flags))} |")

os.makedirs(W + "docs/copy", exist_ok=True)
open(W + "docs/copy/REVIEW.md", "w").write("\n".join(out) + "\n")
print(len(rows), "strings,", flagged, "flagged")
