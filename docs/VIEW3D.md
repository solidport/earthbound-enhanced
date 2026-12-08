# 3D view (milestone M4)

Enhanced Options > **3D view** shows the same game from another angle. The
game itself does not change: it still draws its normal picture every frame
(fades, menus and the GamePad option use it), and the 3D picture is built
from that frame and the game's own data.

| Setting | Values |
|---|---|
| View | Original, Tilted, Third person, First person |
| GamePad screen (Wii U) | Same as TV, Original 2D (from the next start) |

The 3D view is only used while walking around. Battles, menus and story
scenes stay exactly as they are.

## How it is drawn (`native/runtime/view3d.c`)

- **Ground.** The world map is read from the ROM the way the game's own
  `LOAD_MAP_BLOCK` does (256 x 320 blocks of 4x4 tiles), with the tile
  arrangements the game has in WRAM, so the view reaches 512 pixels each
  way instead of the few blocks the game keeps loaded. Only sectors drawn
  with the tile set now in VRAM can be shown; others become plain land
  colour in the distance. The camera's world position is BG1's scroll with
  the high bits from `BG1_X_POS` / `BG1_Y_POS`. Each map tile (BG1 and BG2 together,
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
- **Haze and sky.** The ground fades by distance ahead of the camera into a
  pale haze (black in dark places), so it meets the sky in a straight line.
- **2D frames.** Screens using window or colour-maths effects (the battle
  swirl, some flashes) are shown in 2D for those frames.

## Cameras and controls

The game's sprites show characters facing the world's directions (up is
north). So the tilted and third-person cameras always look north, and the
D-pad works exactly as in the original. First person looks the way Ness
faces and turns smoothly when he does; he is not drawn, so no sprite looks
the wrong way.

## Limits

EarthBound's world is painted at an angle with no height information, so
buildings, cliffs and trees lie flat on the ground. Tilted looks closest to
the original; first person is the most unusual.

## Testing

`native/test/jittest` takes `EB_V3=n` (dumps then show the 3D picture) and
`EB_WORLDCHK=1` (checks the ROM map lookup against the game's own map
cache). `tools/headless` runs the real frontend with `view3d = n` in its
settings.
