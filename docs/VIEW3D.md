# 3D view (milestone M4)

Enhanced Options > **Camera** shows the same game from another angle. The
game itself does not change: it still draws its normal picture every frame
(fades, menus and the GamePad option use it), and the 3D picture is built
from that frame and the game's own data.

| Setting | Values |
|---|---|
| View | Original, Third person, First person |
| Smooth distance, Shadows | On, Off |
| GamePad screen (Wii U) | Same as TV, Original 2D, Town map |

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
  part here. They are drawn far to near. Each stands where its feet are in
  the 2D picture (the bottom of its sprites) and stands up from there: the
  entity's own position is higher up the sprite (8 pixels for most people),
  and standing on it sank everyone into the floor (vehicles keep it: they
  are boxes).
- **Walls (first and third person).** The collision map is built the way the
  game's `LOAD_COLLISION_ROW` does: each map block's 16 tile bytes come
  from `MAP_DATA_TILE_COLLISION_ARRANGEMENT_TABLE` (D8:0000) at the
  offset kept per block in `TILE_COLLISION_BUFFER` (7F:F800). A tile
  with bit 0x80 cannot be walked on. Each north-going run of such tiles
  (plus the walk-behind tiles above it, bits 0x03, like a tree's crown)
  is a box over exactly those tiles, as tall as the run (at most 96
  pixels). A single row of walk-behind art that the game marks as hiding
  only the lower body (bit 0x01 alone: a shop or hotel counter's top, a low
  fence) does not stand up when the run under it is one or two tiles: the
  box is only the solid part, with that art on top, so whoever stands
  behind shows from the waist up, as in the original. Every screen column casts a ray over the tile grid near to
  far; a face shows the art above the run's south edge standing up (side
  faces show a slice of it, darker), the top of a box lower than the eye
  shows the art behind, and a per-pixel distance hides billboards behind
  walls. Art in the most common colour of the ground in front of the run
  is left out, so a tree is not a green slab. A run at least 4 tiles deep
  (a building, a cliff, a row of trees, a room's wall) is one the third
  person camera keeps out of; smaller ones (a sign, a post, a lone tree)
  it passes, and those that would cover Ness on the screen (nearer than
  him, in the line from the camera to him, and tall enough there to reach
  above his feet) are left out so he is never hidden. Beside that line,
  and below it (a low fence or hedge), they stay, whichever way the camera
  is turned. Buildings are never cut: they look solid from every side.
- **On top.** Text and windows (BG3) and sprites with no entity stay where
  they are in 2D. A sprite that was a character's within the last half
  second but has none this frame (a door, a load) is left out instead.
- **Indoors.** Rooms sit next to each other on the map with darkness in
  between: only tiles reachable from the camera's tile without crossing a
  blank tile are drawn, and only the people standing on them.
- **Water** (collision bit 0x08) is ground: never a wall, and never stood up
  as walk-behind art. Water you can't cross is marked plain solid by the
  game; outdoors, a solid tile seen 48 times or more around the camera
  whose picture is one blue or purple colour (56 of its 64 pixels) is
  taken as water, and so are solid tiles at least half in that colour (the
  ripples along a bank). They lie flat. Looked at again every 64 frames.
- **Doors.** A new map's world texture is filled 16 rows a frame from the
  camera's row outwards, and its wall chunks near the camera at once, the
  others 10 a frame; a chunk not built for the new map yet is not drawn.
  For a second after a new map, its palette coming in and its rooms being
  found are spread the same way.
- **Smooth distance.** Where a screen pixel covers more than about one map
  pixel (far away), the ground is sampled four times a pixel (a half pixel
  across and a half row down) and averaged, so it does not shimmer.
- **Shadows.** Each character gets a soft dark ellipse on the ground under
  its feet: a ground circle about half the sprite's width, projected (its
  height on screen is the width times F·H/z²), hidden where a wall is
  nearer.
- **Haze and sky.** The ground fades by distance ahead of the camera into a
  pale haze (black in dark places), so it meets the sky in a straight line.
- **2D frames.** Screens using window or colour-maths effects (the battle
  swirl, some flashes) are shown in 2D for those frames, and so are frames
  where every colour is the same (the red, blue and green flash of a win
  with no battle, a black moment): the picture is that one colour either
  way, and nothing of the 3D view is made from it.
- **Fades.** A fade done with the colours themselves (at doors, after a
  win with no battle) changes the whole map's texture at once, indoors and
  outdoors, so it darkens evenly. Colours that only change in a row or two
  (water, lights), or keep changing all over for more than about two thirds
  of a second, are updated an eighth of the map each frame.

## Cameras and controls

Third person (a low camera behind Ness) and first person both start level,
at a right angle (north, east, south or west) with room for the camera:
after a door, a battle, a load or a change of view. Ness's own way first
(for a diagonal, the nearer of the two right angles beside it), then a
quarter turn either side, then the other way round; if none has room, the
roomiest. Leaving a building, the camera is never inside it. A push held
through a door keeps Ness walking the way he went until it is let go,
pushed another way or the view is turned (frontend/walk3d.c). Both views
look around freely: the right stick turns the view
at any angle and tilts it up and down (first person: about 15 degrees up,
45 down; third person a little less); `,` `.` and PgUp PgDn on a keyboard.
Walking follows the view: the left stick or the D-pad pushes relative to
where you look (frontend/walk3d.c). The game itself only walks in eight
directions, so the push is taken to the nearest of eight ways around the
view; near the edge between two it keeps the one it had until the push is
clearly past (about 9 degrees), so a wobbling thumb can't make Ness weave.
Only the right stick moves the camera: while it turns, the view is free;
let go and it eases to the nearest of the eight headings (at most 22.5
degrees), so straight ahead is always a way the game can walk. The left
stick and the D-pad never change the view. In
first person the eye is at Ness's eye height (22 pixels; grown-ups are
taller, children about the same) at the back of his head, 10 pixels behind
where he stands, so whoever he faces to talk to is in view from the head
down; it keeps 12 pixels from a wall in front and never goes into a wall
behind. Ness and the party members following him are not drawn, nor
anyone within 8 pixels of the eye. In third person the camera comes in front of a building or
cliff behind Ness (at once; it goes back out gently), along the same line,
so Ness stays where he is on the screen; it comes no nearer than 64 pixels,
and with less room than that everything between it and Ness is left out,
as before, and the building's own walls that would cover him (Ness with
his back right against it, the camera turned into it) are left out like
small things. Small things and people between the camera and Ness are left
out only where they would cover him: nearer than where he is drawn (his
feet, which are not where the camera aims once it is turned), as wide as
he is that frame (covers_ness in view3d.c) and, for walls, tall enough to
reach the line from the camera to his feet (reaches_up); not everything
nearer than him across the whole view. The CPU picture tests each tile's
middle as the GPU does.

**Turned characters.** The game draws each character facing its direction
on the map (up is north). When the camera looks another way, characters
show the side they turn to the camera: walking away from the camera, Ness
shows his back. The picture comes from the ROM the way the game picks one
(`UPDATE_ENTITY_SPRITE_FRAME_CURRENT`: the entity's frame pointers, 8
directions x 2 steps, rows of tiles laid out in VRAM as
`UPDATE_SPRITE_TILE_ROW` does, placed by the entity's spritemap). Each
frame, a character is first drawn this way facing its real direction and
compared with what the game drew; only if every visible pixel matches is
it turned, so a character the game poses (a script frame, water, tall
grass, a palette effect) is always shown as the game drew it. Sprites with
only four directions show their side view for the diagonals.

On Wii U the GamePad always has its own picture: the same as the TV, or
with **GamePad screen: Original 2D**, the flat original while the TV shows
3D. The setting takes effect at once.

## Limits

EarthBound's world is painted at an angle with no height information. In
first and third person the collision map gives walls their footprint, and the art
gives their height, so a building is a block with its front art on every
side, not a modelled house. Places with invisible walls become see-through
blocks where their art is plain ground.

## Testing

`native/test/jittest` takes `EB_V3=n` (dumps then show the 3D picture),
`EB_YAW=degrees` (first-person heading), `EB_COLLDUMP=frame` (collision
bytes and wall heights around the screen) and
`EB_WORLDCHK=1` (checks the ROM map lookup against the game's own map
cache). `tools/headless` runs the real frontend with `view3d = n` in its
settings; its `<` and `>` keys turn the first-person view.

## Solid walls and rooms (0.9.1)
- Wall art keys out the colour of the ground in front of it, so the space
  around a tree's crown or between a fence's boards shows what is behind.
  Building fronts often use that same colour in their art (brick mortar,
  window frames), which made them see-through in places. Now a tile's art
  is drawn solid when it is part of the body of a wall at least
  OPAQUE_RUN (3) tiles deep, below its top row (whose outline meets the
  sky), or when fewer than OPAQUE_FEW (12) of its 64 pixels have the ground
  colour. Fences and crowns, mostly ground colour, stay keyed.
- Indoors, a tile outside the room (not reached by the room's flood fill)
  stops the camera like a wall, so the third-person camera stays in the
  room and the first-person eye never backs out of it.

## Dark places stay dark (0.9.2)
- A place is dark (black haze and sky) when it has the indoor flag, or
  when a quarter of the 2D picture is black (a house without the flag, such
  as the Twoson department store; night). Once dark, the same map stays
  dark while at least a twentieth of the picture is black, so walking up
  to a counter, where less darkness is on screen, no longer turns it into
  daylight. A door (another map) starts afresh.
