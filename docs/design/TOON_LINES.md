# Toon lines: the Arc System Works playbook

Our reference for drawing character lines on live 3D models. It digests Junya
Motomura's "Guilty Gear Toon Line Control Techniques" (ASW Academy, English
version, 2025-11-28, 79 slides):
https://docswell.com/s/ASW_Academy/5LVY67-GG-Toonline-Eng. The slide text is
paraphrased; numbers are the deck's. ASW has used this method in every
flagship fighting game since Guilty Gear Xrd.

House rules on top of it (from the art direction, see Wade's splash art):
solid black only on the character's outer contour; lines and shadows inside
the figure are darker shades of the material's own colour.

## Why outlines (slides 7-12)

- They separate the character from the background, even white on white.
- They emphasise and exaggerate, like a double outline in an advert.
- In a fast game they make reading the scene quicker.

## The two methods (13-17)

| | Post-process outline | Inverse hull |
|---|---|---|
| How | Compare neighbouring pixels' depth and normals against a threshold | Draw an inflated, back-faces-only copy of the mesh behind it |
| Good | Even cost; constant width; draws lines where meshes intersect | Lines exactly where wanted; width and colour per area or vertex |
| Bad | Hard to vary per part; hard to preview; hard to add or omit a line | More vertex work; width needs care; no line at intersections |

ASW chose inverse hull because artists control width, colour and on/off per
vertex, and can preview it in their 3D tools.

## Inverse hull basics (18-25)

- First shipped by SEGA in Jet Set Radio (2000).
- Draw the mesh with front faces only. Then draw it again, expanded and back
  faces only. The part of the back copy that sticks out past the front copy
  is the line.
- Expand by moving each vertex along its vertex normal.
- Don't duplicate the mesh: that doubles the polygon count and invites
  mistakes. Do it in a shader.

## Multi-pass (26-34)

- The vertex shader pushes the vertices out along the normal. Set the second
  pass to back faces only.
- Draw one mesh twice: pass 1 is the body, pass 2 is the hull. Bone
  deformation is computed once.
- Unreal 4 needed engine changes for this. In our own engine it is a second
  draw call of the same skinned buffers.

## ASW's implementation tips (35-63)

1. **Preview shader (38).** Artists see the final game look inside the 3D
   tool. For us: the bench and the mock-up page.
2. **Width versus camera (40-47).**
   - A fixed width looks too thick close up and too thin far away.
   - Make the displacement proportional to the camera-to-vertex distance.
   - Zooming by narrowing the field of view also thickens lines, so use
     **width = distance × tan(FOV/2)**. tan(FOV/2) can be read as
     1 / Proj[0][0].
   - Example widths in the deck: 1-3 mm for a face close-up, 7-10 mm for a
     long shot.
   - Orthographic camera: the half-height of the view plays the role of
     distance × tan(FOV/2).
3. **Width per vertex (49-51).**
   - Vertex colour alpha scales the push: 0.5 is standard, 0.0 is no line,
     1.0 is double width.
   - Hair, feathers and small details are thin. Muscles and big volumes are
     thick, as in illustration and manga.
   - Use 0 to hide lines on eyelids and lashes.
4. **Hide inner lines, keep the rim (53-55, 68).** Vertex colour B pushes the
   hull away from the camera, so only the outermost contour stays. This is
   different from width 0, which also removes the outer contour.
5. **A second normal set for the hull (57-62).**
   - Hard edges, and normals edited for lighting (for example spherized
     hair), break the hull into pieces.
   - Keep two sets: lighting normals and smooth hull normals.
   - ASW stores the hull normals in the tangent slot, because tangents follow
     the bones and vertex colours don't.

## Special techniques (64-79)

- **Remove unwanted lines (67).** Lines that appear at certain expressions,
  angles or distances, especially on the face: adjust those vertices'
  colours.
- **Twisted fabric (69).** The inner surface pokes through as black. Push the
  inner mesh's hull away.
- **Floating lines in valleys (71-74).** In wrinkles and between muscles the
  hull leaves a gap, so the line floats. Close it with vertex colour 0, or
  0.1 at the bottom of a fabric valley.
- **Openings (75).** At the rims of sleeves and gloves, set vertex colour 0
  near the opening.
- **Shallow angles (76).** Close the gap at the nose bridge so a line shows
  when it is seen nearly edge-on.
- **Summary (77, 79).** Inverse hull isn't automatic. The concept is simple
  and the implementation is hard: modelers, technical artists and
  programmers all need the principles.

## Problem → cause → fix (use this to diagnose)

1. Width wrong at some distances → fixed width → push ∝ camera distance (43).
2. Lines thicken on zoom → width ignores FOV → distance × tan(FOV/2) (45-46).
3. Line breaks at hard edges → normals split → second, smooth normal set (57-61).
4. Line breaks with edited lighting normals → hull follows those normals →
   second normal set (58-59).
5. Unwanted face lines → push too large there → vertex alpha down to 0 (49, 67).
6. Lines too heavy on hair or small parts → one width everywhere → per-part
   vertex alpha (51).
7. Only the outer rim should show → inner hull visible → push hull away,
   vertex B (54-55).
8. Remove a line but keep the contour → width 0 kills both → push away
   instead (68).
9. Black through twisted fabric → inner back faces poke out → push the inner
   mesh's hull away (69).
10. Floating lines in wrinkles and muscle valleys → expansion gap → vertex
    colour 0 or 0.1 (71-74).
11. Bad lines at sleeve and glove openings → rim gap → vertex colour 0 near
    the opening (75).
12. No line at a shallow angle (nose bridge) → gap → close it (76).
13. No line where meshes intersect → inherent to inverse hull (16). Use a
    depth-based line there if it matters.
14. Preview differs from the game → different shaders → one final-equivalent
    preview (38).

## For our Meshy models

- Meshy meshes have no vertex colours we control. Per-vertex width and push
  are a painted map: a texture or a vertex attribute painted on the bench.
- Until that exists, derive defaults from the bones: thin on hands, head and
  hair; thick on torso and limbs.
- The hull normals are the mesh's normals smoothed across seams. The
  lighting normals can be edited separately.
