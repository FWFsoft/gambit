# Hero art fixes: the human's list (2026-12-28/29)

Every item the human has asked for in the new-bodies pass. Work it top to
bottom; tick only what has been checked by eye in a render.

## Models
- [x] Mina: new body from the redone turnaround (in, on the bench)
- [x] Valthor: arms not in an A-pose (one forward, one back), like Isaac was.
      Regenerate from front + back only (as Isaac). Resets his saved rig.
- [x] MILES: a new keyboard model from his new character art (replace the old
      keyboard prop)

## Rigging / skinning
- [ ] Judas: hat is dragged down with the shoulders. The hat must stay rigid
      and level on the head, never pulled by other bones.
- [ ] Judas: the wing down the right side of his back is its own limb: give it
      bones and let it move on its own, not morph with his side.
- [ ] Volgore: back polygons get pulled by the arms in sweeps and lashes,
      stretching his back. Arms must be clearly separate from the torso.
- [ ] Clenched fists look bad (Volgore, Wade). The human offered to rig full
      hand bones per character if that helps: ask for that if code can't do it.
- [ ] Feet fan outward in every character's animations: feet must point
      where the body faces (squared with the body), runs especially.

## Animations: Mixamo for everything that is hand-keyed and bad
The human will sign in to Mixamo in the browser pane and approve downloads.
- [x] Volgore: hand-made clips deleted, Mixamo kit only
- [x] Volgore: run looks bad / he squats with feet out in every clip
- [x] Wade: needs a real Mixamo run. Fists always closed.
- [ ] Valthor: no good animations at all: full Mixamo kit (idle, run, hit,
      death, attacks)
- [ ] Nolan: all animations go: full Mixamo kit; run was meant as a
      Naruto run (nearest Mixamo equivalent)
- [x] MILES: keyboard only out while typing (flip it out, type, put it
      away); otherwise a normal Mixamo run/idle
- [x] Zephyr: run as a float/glide: head leads, body trails, light limbs;
      rethink his clips for the tall lanky body
- [ ] Judas: check his clips once the hat and wing are fixed
- [ ] Mina: check her clips on the new body; centre line checked (fine)

## Then
- [ ] Write the human's saved rigs into <Name>.fit.json (scale by height)
- [ ] Rebake every hero, look at the sprites against the splashes
- [ ] Log decisions in docs/design/DECISIONS.md, run /design-review

## All heroes: hands (2026-12-29)
- [x] Finger joints (hands=True) on every hero: Isaac, Judas, MILES, Mina, Nolan, Valthor, Volgore, Wade, Zephyr
- [x] mixamo.py retargets Mixamo's middle finger onto our fingers/tips joints (fists in punches, open hands in casts)
- [x] Thumb joint (thumb_L/R, guessed from the mesh, mirrored), retargeted from Mixamo's thumb
- [ ] Check every hero's hand weights and curl by eye (no paddle hands, no stiff hands)
- [x] Rig bench shows finger and thumb joints so the human can place them (not yet republished)

## Built, waiting on a by-eye check (2026-12-29)
Takes downloaded and retargeted (art/models/mocap/): Volgore mutant_run;
Valthor 13 takes; Nolan 8; MILES 6; Zephyr float + float_forward; Wade run
with fingers. Actors wired: valthor.py, nolan.py, miles.py (keyboard hidden
except "secondary"), zephyr.py (float idle, hand-built glide), volgore.py
(Mutant Run). Shared helpers: actors/_mixamo_kit.py.
- [ ] Re-retarget the older kits (Isaac, Judas, Mina, Volgore, Zephyr magic
      pack, Wade boxing) so their fingers follow the takes too
- [ ] Valthor's jab reads as a raised guard, not a thrust: try another
      take or window
- [ ] Zephyr: "rethink his clips for the tall body" still open beyond the
      idle and glide

## Hands, properly (the human, 2026-12-29)
- [x] BUG: finger/thumb joints can't be dragged on the rig bench (saved rigs had no entry for them; new joints now start from the guess)
- [x] Five fingers on every hero, Mixamo's layout: thumb, index, middle,
      ring, pinky, three joints each plus a tip, so every Mixamo finger bone
      has a joint to drive
- [x] Left and right hands rigged separately (hands aren't symmetric or
      square to the arm): no mirroring for hands
- [x] A hand view on the bench for each hand: 3D, centred on the hand.
      Middle-drag pans (as now); middle held + left-drag orbits (pitch and
      yaw) around the pivot; drag the finger joints in it
- [ ] Retarget all 15 finger bones per hand from Mixamo
- [ ] Offer: any other Mixamo bones our rig lacks (collarbones, extra spine,
      toes), so the human can place them once and the takes look right
      forever. The human prefers a full proper rig over fussing per clip.

## Feedback round (the human, 2026-12-29, after the Zephyr glide)
- Nolan: good, keep (the human likes his animations)
- Volgore: back polygons fixed, good
- [ ] Valthor: everything looks bad. Redo his kit (other takes, check each by eye)
- [ ] Isaac: everything he does looks bad. Redo his kit with Mixamo takes
- [x] MILES: better, but one clip still shows the OLD keyboard. (Done
      2026-12-29: MILESKeyboard.glb from his splash; only `secondary` shows it.) Make the new
      keyboard asset from his new art (Meshy approved this session) and
      check no clip carries the old one
- [x] Feet: yes, Mixamo bends the foot at the toe (LeftToeBase). Adding a
      ball joint
- [x] Our rig = Mixamo's skeleton bone for bone (spine1, collars, 15 finger
      joints a hand, ball of the foot); the human lays the bones on the bench
- [x] Every bench view is 3D and orbits (middle+left, right-drag, Alt+left),
      with Front / Side snap buttons and Reset cameras (the human, for the
      ball of the foot)
- [ ] After the human places the bones: write saved rigs to fit.json,
      re-retarget every take (bash $TMPDIR/retarget.sh), re-export the bench
- [ ] Older kits (Isaac, Judas, Mina, Volgore, Zephyr magic, Wade boxing):
      re-export their takes from Mixamo so fingers, collars and toes move

## Bench round 3 (2026-12-29)

- [x] Wade's left hand (placed on the localhost bench) saved to art/models/Wade.fit.json
- [x] The localhost bench saves: rig_bench_serve.py writes art/models/<Name>.fit.json
      (launch.json "rig-bench"); unsaved edits are kept as a browser draft
- [x] Wrists and fingers never mirror: each hand placed on its own
- [x] Box select (left-drag on empty space, Shift/Ctrl adds) and group drag / arrow nudge
- [ ] Rigs saved on claude.ai go to the db: copy them to fit.json before re-retargeting

## Bench round 4 (2026-12-29)

- [x] Wade's hands mangled in every clip: the bench played finger angles worked out for the old guessed hand. Fixed by re-exporting after the rig changed (4 s: `mixamo.py` then `rig_editor.py wade`).
- [x] Wade's thumbs sticking straight out: a code fist was stamped on every frame, and the thumb bent toward the palm like a finger. All 15 Wade takes downloaded again from Mixamo with finger bones and converted against the human's rig; the code fist now only goes on hit and death (not from Mixamo); the thumb folds about the hand's long axis (`skin.hand_axes`).
- [x] Spine guide text contradicted itself (chest and spine1 both "bottom of the ribs"). Rewritten to Mixamo's Spine / Spine1 / Spine2, plus a line on depth (joints sit where the part pivots, inside the body).
- [ ] Other heroes: same treatment. Download every take again with fingers and drop code hand poses that override Mixamo's hands.
- [ ] Re-export bench rigs automatically when the bench saves a rig (today it's a manual 4 s step).

## Bench round 5 (2026-12-29)
- [x] Head squash: Mixamo's Head pivot is the top of the neck (jaw-angle level), not the ear. Test: face distortion 5-10 mm on Mixamo's layout vs 47-68 mm with the head at the ears.
- [x] Bench draws Mixamo's rest skeleton as blue rings + "Snap to Mixamo" button (art/models/mocap/mixamo_rest.json).
- [x] Spine/neck/head/hips/ball/toe hints rewritten to Mixamo's layout; ball and toe on the foot's centre line.
- [ ] After the human saves Wade: run $TMPDIR/recentre_wade.sh (6 mm centre fix, re-retarget all takes, re-export bench).
- [ ] Head ring scales by hips-to-crown; check it on big-headed heroes (MILES, Zephyr).
- [ ] Run take has Mixamo's open hands; offer a fist-run take if wanted.
- [ ] Update the claude.ai bench artifact with the rings and new hints.

## Every hero onto Mixamo the clean way (README "Heroes on Mixamo: the procedure")
Done for Wade, except hit and death. Per hero: rig on the rings, re-download takes with fingers into art/models/mocap/fbx/, swap windowed/resampled clips for _mixamo_kit.take, drop code hand poses, find Mixamo hit/death.
- [ ] Wade: Mixamo hit + death (replace the hand-made ones)
- [ ] Volgore  - [ ] MILES  - [ ] Mina  - [ ] Valthor  - [ ] Isaac  - [ ] Judas  - [ ] Nolan  - [ ] Zephyr
- [ ] El Presidente: Mixamo where it exists, hand-made only for the rest

## Wade: right-arm skin weights (found in the look lab, 2026-12-29)

- [ ] A U-shaped divot in Wade's right arm: some of the mesh is weighted to the wrong bone. Seen in the live 3D look lab (inverse hull view makes it obvious). Fix the weights on the bench after the look work is settled.
