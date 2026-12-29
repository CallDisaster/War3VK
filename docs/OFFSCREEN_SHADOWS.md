# Shadows from outside the view

Issue: a unit that walks out of the picture takes its shadow with it at once, though the shadow still lies in the
picture.

## Why

Our shadow maps are drawn from the draws the game makes in the frame. The game (1.27a) draws a unit only if

1. it stands on the rectangle of ground under the view (`world+0x1D4`, used by the gathering `Game.dll+368E90`), and
2. the sphere of its model touches the view volume (`Game.dll+0D2060`, asked by `184F00` for the visitor `0CB4A0`).

Neither knows about shadows. The host never sees the unit, so nothing there can bring it back.

## What we do (`src/d3d9/war3/game/war3_offscreen_shadows.cpp`)

* While the game gathers, the rectangle is grown toward the sun (for casters 600 high, or as high as the highest one met
  in this world; at most 2560 further), by what the largest one reaches from its place, and to the point lights that
  throw shadows into the view. It is put back before the game goes on.
* For a sprite whose sphere is outside the view, the shadow of that sphere is laid on the ground in view
  (`war3_shadow_sweep.h`): an ellipse, between the lowest and the highest ground of the sectors it crosses and 150
  above for what stands there. If it touches the view the sprite is updated and listed like a visible one. If it does
  not and the sprite came in only because of the larger rectangle, it is passed over without being updated. One that has
  parts which may move it while it is visited (`sprite+0x1C`) is never passed over.
* Only the root of a sprite tree is judged so. What hangs on it (auras, buffs, `AddSpecialEffectTarget`) keeps its place
  on its owner, not on the map, and goes the way of its root.
* The answer "this unit is visible" stays no, so health bars, highlights and the like do not change.

Units, buildings, items, effects and destructibles (trees) all take this way.

### Size

The game asks for the sphere of the model at its plain size. `SetUnitScale` and the size from the object data are kept
apart from the matrix (`sprite+0xE8`, or `+0x94` in the small kind) and only enter it when the model is posed
(`182502`, `182270`), after that test. So a building drawn three times as large vanishes, shadow and all, while a good
part of it is still in the picture. We ask with the size that is drawn: such a thing stays, and so does its shadow.

### Decorations

Decorations (doodads) have a list of their own (`Game.dll+75DDF0`), made right after the units for the same view. Behind
it (`76EFDA`) we add those that stand outside and whose shadow reaches the view:

* The squares of 512 in which the game registers them are walked on the rectangle of the view, grown as above.
* A decoration counts as the upright box of its true geometry (`war3_doodad_box.h`, shared with the occlusion culling),
  or the size its record states while its model is not loaded. The shadow of a box is its rectangle drawn out along the
  light's way (`ShadowReaches` for boxes).
* One that is in the view and not in the list was left out on purpose, by the game or by the occlusion culling, and stays
  out; unless only its stated size is outside, then it is listed: that is a model that says it is smaller than it is.
* The mark "in view" of its record (`+0x84`, 1) stays off, so nothing outside the view can be picked by the mouse.

### Not covered

The ground itself, cliffs and hills, is listed in sectors (`721B70`), only those in the view. The shadow of a cliff outside
still leaves with its sector.

The sun is the one the shadow pass resolved last (`PublishShadowLight`). Without shadows, or a second without a shadow
pass, the game's own choice stands. Nothing of this reaches the synchronised state of the game: the list belongs to
this computer's camera, as it always did. What fog of war hides stays hidden, shadow included.

A kept unit outside the game's own rectangle gets its animation time every frame, and one frame's time more every
eighth frame from the game (`370D50`): it moves an eighth faster while nobody sees it.

## Measured (12-29, Echo Isles, sandbox, switching within one run)

| scene | off | on |
|---|---|---|
| 800 footmen around the view | 2.5 / 2.7 ms | 2.8 / 3.3 ms |
| 1,500 units, tightly packed, camera at 1650 | 13.1 ms | 15.7 ms |
| enemies in the fog of war at the edge | 0 pixels differ | |
| the four start places of Lost Temple, trees all around, 64-bit | 2.3-3.7 ms | +0.2 ms (median of 27 pairs) |
| the same, single process | 3.2-5.6 ms | +1.4 ms (median of 14 pairs) |

In the single process a kept tree costs what a tree in the picture costs: about 20 microseconds of the game's thread, nearly
half of it system calls that ask whether an address may be read (`IsReadableRangeFast`, `SafeCopy`; the widget's magic, its
type, the matrix, the mesh). They are older than this option and paid for every draw.

A first version swept the sphere down to the lowest valley in view; it kept far more and cost 8.8 ms in the army scene.

## The fault of 1.31.04: spell effects that stop half way

Players reported effects missing or incomplete. 1.31.04 judged attached effects by their own position as well. That
position is on the owner, near (0, 0, 0), so to the check they all stood in the middle of the map. With the camera
anywhere else they were "outside, no shadow in the view" and were passed over without their update, and the update is
what picks the animation and moves it on. They stayed in the first moments of their birth animation: a mana shield never
closed, auras stood still, others were not to be seen at all. Near the middle of the map everything looked right.

Seen with 24 stock effects on units at a start place of Lost Temple, in both rendering modes; all of them are right with
the fix. On a map with heroes, auras and creeps 173,978 sprites were passed over in 7,200 frames before the fix, 328
after it: nearly all had been attached effects. The gathering takes 0.80 instead of 0.73 ms there.

## The gaps of 1.31.04: decorations, and buildings drawn larger

A player's pictures showed a cathedral whose shadow vanished while a tower beside it kept its own. Two causes, both
reproduced on Echo Isles with the sun low in the west: a cathedral placed as a decoration had no shadow at all as soon as
it stood outside (the list of decorations was not covered), and a castle of three times its size lost its shadow in one
step while it still covered a quarter of the picture's width (the scale, see "Size"). With the fix both shadows stay
and slide out with the camera, in both rendering modes. Which of the two the player's map has is not known.

The start places of Lost Temple, the whole option switched every 300 frames within one run: +0.35 ms per frame in 64-bit (median of 5
pairs), +1.0 ms in the single process (median of 3 pairs, 0.2 to 2.3 by place). 477 decorations a frame are asked, 7 of
them kept, in 0.12 ms.

## Switches

* `Shadows.FromOutsideView` in `settings.ini`, "保留画面外单位的影子" in the panel (default on)
* `WARVK_OFFSCREEN_SHADOWS`: 0 off, 1 on, n > 1 switches every n frames and logs the frame times (comparisons)
