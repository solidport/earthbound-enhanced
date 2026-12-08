# 3D view (milestone M4)

Enhanced Options > **3D view** shows the same game from another angle. The
game itself does not change: it still draws its normal picture every frame
(fades, menus and the GamePad option use it), and the 3D picture is built
from that frame and the game's own data.

| Setting | Values |
|---|---|
| Walking around | Original, Tilted, Third person, First person |
| Battles | Original, Tilted |
| GamePad screen (Wii U) | Same as TV, Original 2D (from the next start) |

## How it is drawn (`native/runtime/view3d.c`)

- **Ground.** EarthBound keeps the map blocks around the camera in WRAM (the
  widescreen sides use the same cache). Each map tile (BG1 and BG2 together,
  in mode 1 order) is decoded once and kept until its graphics change in
  VRAM (`g_vram_gen`). The ground is drawn row by row like Mode 7: a ray
  for each screen row hits the ground at one distance, so a row is a
  straight line across the map, stepped in fixed point.
- **Characters.** Every sprite goes through `RENDER_SPRITE_TO_OAM`, which
  starts from the entity's screen position. The translator's sprite hook
  (now at the high-byte check's `BEQ`, so it runs for every tile) notes
  that position for each OAM entry. Entities become billboards standing at
  that spot, made of the finished 2D pixels where their sprites are, so
  whatever hides part of a sprite in 2D (a tree top, a roof) hides the same
  part here. They are drawn far to near.
- **On top.** Text and windows (BG3) and sprites with no entity stay where
  they are in 2D.
- **Indoors.** Rooms sit next to each other on the map with darkness in
  between: only tiles reachable from the camera's tile without crossing a
  blank tile are drawn.
- **Haze.** The map cache reaches about 32 tiles from the camera, so the
  ground fades into a haze (black in dark places) before that.
- **Battles.** The battle background, as drawn, becomes a floor: its band of
  rows is laid out into the distance (mirrored) and the enemies, text and
  windows stay where they are.
- **2D frames.** Screens using window or colour-maths effects (the battle
  swirl, some flashes) are shown in 2D for those frames.

## Controls (third and first person)

The right stick (or `,` and `.` on a keyboard) turns the camera an eighth
of a turn; while walking, the D-pad turns with it, so Up always walks away
from the camera. The camera starts behind Ness, facing his way, whenever
the map comes back (loading, doors, after battles).

## Limits

EarthBound's world is painted at an angle with no height information, so
buildings, cliffs and trees lie flat on the ground. Tilted looks closest to
the original; first person is the most unusual.
