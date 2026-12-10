# Wii U hardware engine (milestone M5, 0.6.0)

Goal: let the Wii U's own chips do the work they were built for. The
**Latte GPU** draws the picture (a real 3D engine for the camera views,
shaders for the 2D picture's scaling, filters and colours) and the
**audio DSP** plays the music and sound effects. Each has a choice in
Enhanced Options: **Hardware** or **CPU (exact, as today)**. The CPU
paths stay as they are and remain the fallback: if anything the hardware
path needs is missing, the game says so in the log and carries on with
the CPU.

## Constraints that shape the design

- **One core.** The game's translated code lives in the codegen area,
  which only the app's own core may run code from (a thread on another
  core crashed). So the CPU cannot be split across cores; handing work to
  the GPU and the DSP is the way to free it. Measured in 0.5.10 on a Wii U
  in third person: game and its 2D picture ~11 ms, the CPU 3D view
  6.4 ms, presenting 6.6 ms (including waiting), 24.5 ms a frame.
- **Launcher 3 symbols.** The engine may only import what every launcher
  since 3 provides (cmake/launcher3_syms.txt). GX2 and AX functions are
  found at run time with `OSDynLoad_Acquire("gx2.rpl")` /
  `"sndcore2.rpl"` and `OSDynLoad_FindExport`, like the rumble motors.
  No plugin, nothing extra to install.
- **SDL owns the screen.** SDL's Wii U renderer (in the launcher) draws
  with GX2 and restores its own GX2 context state each time it runs its
  command queue. The engine uses **its own GX2ContextState**, so the two
  never disturb each other's registers.

## Picture

- **Where it draws.** The 3D view renders, with its own colour buffer and
  depth buffer, into the memory of an SDL streaming texture (SDL makes
  those linear-aligned, which GX2 can render to). The frontend then shows
  that texture with `SDL_RenderCopy` as it shows the 2D picture today, so
  presenting, the GamePad and the menus do not change.
- **Shaders** are written in Latte assembly (`wiiu/shaders/*.vsh,*.psh`)
  and assembled to GFD files at build time with decaf-emu's
  `latte-assembler` (the tool SDL's own Wii U shaders are built with),
  then embedded in the engine. A small GFD reader (from wut's libgfd,
  zlib licence) loads them.
  - *world*: position (x, y, z), texture coordinate, colour; one matrix;
    texture times colour, mixed with the fog colour by distance.
  - *sprite*: as *world*, with alpha test, for characters.
  - *post*: the 2D picture's pixel filters, colour grades and day/night
    tint, done on the GPU instead of the CPU.
- **The world on the GPU.**
  - Map tiles are decoded (8x8, with the palette) into a **tile atlas**
    texture with mipmaps; a tile is re-uploaded only when its graphics or
    palette change (the same "generation" tracking the CPU view uses).
  - Ground and walls are built from the collision map into vertex
    buffers per **chunk** of the world (e.g. 16x16 tiles), rebuilt only
    when the map or tile set changes. Each frame only the camera matrix,
    the characters and their shadows change. Chunks at the edge of the
    loaded window (beyond the haze) are rebuilt a few a frame as the
    window follows Ness, once it has moved 2 tiles across them (6 at the
    latest), not all of them at every tile; a chunk with nothing in it
    counts as built.
  - Depth buffer and mipmapped, perspective-correct textures remove the
    distance "blinds" and shimmer; buildings can be drawn as far as the
    map is loaded.
  - Characters: the turned pictures (as today) go into a per-frame
    sprite atlas and are drawn as billboards with depth, so they hide
    behind walls exactly.
- **2D stays exact.** The game's own 2D picture is still drawn by the
  CPU renderer (pixel-exact); the GPU only scales, filters and tints it.

## Sound

- The game's SPC700 music driver keeps running as translated code. Its
  writes to the S-DSP registers drive **AX voices** (sndcore2) instead of
  the CPU mixer:
  - **Samples**: BRR blocks decoded to 16-bit PCM when a voice keys on,
    cached by address and contents; loop points carried over.
  - **Pitch**: the SNES pitch register becomes the voice's
    sample-rate ratio.
  - **Volume and envelopes**: ADSR and GAIN run on the CPU at the
    S-DSP's own rate (as do key-on, key-off and where each sample has got
    to, so the music driver reads the same registers); once a frame each
    voice's volume ramps from where the envelope was to where it is.
  - **Timing**: every decoded sample starts with 2048 silent samples, so
    a key-on part-way through a frame starts that far into the next one.
  - **Echo**: each voice with echo on gets three more AX voices that
    replay it EDL x 16 ms apart, quieter by the feedback and the FIR
    filter's gain. (AX's auxiliary-bus callback would run on another core,
    where the engine's code cannot run.)
- Not carried over, so Sound chip sounds slightly different: the SNES's
  Gaussian sample smoothing (AX resamples itself: a little brighter), the
  echo filter's tone, and pitch modulation (rare). CPU stays the default.
- Checked on a PC with a software model of the AX voices
  (native/test/ax_model.c, jittest EB_WAV / EB_SNDHW): over replayed
  sessions its loudness follows the CPU mix (envelope correlation 0.95,
  level within 7%, same stereo balance).

## Steps

1. GPU core: dynamic GX2 loading, context state, colour and depth
   buffers in an SDL texture, GFD loading, one shader drawing a test
   quad. Log every step; fall back to the CPU on any failure.
2. The 2D picture's filters and colours as a GPU shader.
3. The 3D view on the GPU: tile atlas, world chunks, fog, characters.
4. Sound on the DSP: voices, samples, pitch, envelopes, then echo.
5. Enhanced Options: Picture and Sound each Hardware / CPU; testing
   on the console (frame times in the log's perf line).
