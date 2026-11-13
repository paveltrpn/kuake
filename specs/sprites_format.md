# Quake 1 SPR (IDSP, version 1) — file format & engine behavior

The **sprite (IDSP, version 1)** format from Quake (1996): a flat picture drawn in the 3D world. Depending on its type it either always faces the camera, turns toward the camera while staying vertical, or is fixed in the world like a sign. Sprites are good for things that look the same from every side: explosions, bubbles, glows, sparks. Verified against id Software's GPL sources ([spritegn.h][spritegn], [model.c][modelc], [r_sprite.c][rsprite], [gl_model.c][glmodel], [gl_rmain.c][glrmain], [gl_draw.c][gldraw]) and Ironwail 0.8.2 sources ([Ironwail][ironwail]). Key points:

- Everything is **little-endian**: `int32` and `float32` (IEEE), 4 bytes each.
- **No offset table, no alignment** — the header is followed by `numframes` entries, walked strictly in order.
- A sprite is a **flipbook**: QuakeC picks a frame, or the sprite animates itself.
- Images are **8-bit palette indices** (`gfx/palette.lmp`, not stored in the file). **Index 255 is transparent**; there is no partial alpha.
- **One pixel = one world unit.** No polygons, no skins, no lighting.
- Behavior differs between **WinQuake** (software), **GLQuake**, and **Ironwail** — noted throughout. "id engines" means WinQuake + GLQuake; Ironwail facts refer to 0.8.2.

## The three id1 sprites

Quake 1 ships with only three sprites, all in `pak0.pak` — the comment at the top of `sprites.qc` v1.01 says it: "these are the only sprites still in the game…".

| File | Type | Frame size | Frames | Used by |
|---|---|---|---|---|
| `progs/s_explod.spr` | SPR_VP_PARALLEL (2) | 56 × 56 | 6 | `BecomeExplosion`, ogre and thief grenade explosions |
| `progs/s_bubble.spr` | SPR_VP_PARALLEL (2) | 16 × 16 | 2 | `air_bubbles` and drowning bubbles |
| `progs/s_light.spr` | SPR_VP_PARALLEL (2) | 32 × 32 | 1 | `light_globe` |

All three use single frames (no groups), and every frame is centered on the entity origin. All three have `synctype = 0` and `beamlength = 0`.

## File map

```
0x00 ┌─────────────────────────────────────────────────────────────┐
     │ HEADER (dsprite_t) — 36 bytes (0x24)                        │
     │  "IDSP" | version=1 | type | boundingradius                 │
     │  width | height | numframes | beamlength | synctype         │
0x24 ├─────────────────────────────────────────────────────────────┤
     │ FRAMES × numframes     (single frames and groups)           │
     │  each: int type                                             │
     │    type=0 → frame header (16 B) + W·H bytes                 │
     │    type=1 → int n + float dt[n]                             │
     │             + n·(frame header (16 B) + W·H bytes)           │
     └─────────────────────────────────────────────────────────────┘ EOF
```

Ironwail also accepts frame type 2 (angled group) — see [§5](#5-how-sprites-are-drawn).

## 1. Header — 36 bytes

| offset | type | field | meaning |
|---|---|---|---|
| 0x00 | int | `ident` | bytes `49 44 53 50` = "IDSP"; the engine checks this to recognize a sprite |
| 0x04 | int | `version` | must be **1**; any other value is a fatal load error |
| 0x08 | int | `type` | orientation type, 0–4 — see [§3](#3-orientation-types) |
| 0x0C | float | `boundingradius` | **not read by the engine.** In id1 it is the distance from the center to a frame corner |
| 0x10 | int | `width` | largest frame width in pixels; used for the model bounding box |
| 0x14 | int | `height` | largest frame height in pixels; used for the model bounding box |
| 0x18 | int | `numframes` | frame **entries**, ≥ 1 (a group = 1 entry!) |
| 0x1C | float | `beamlength` | software renderer only — see below |
| 0x20 | int | `synctype` | 0 = ST_SYNC, 1 = ST_RAND; matters only for groups — see [§4](#4-sync-type) |

**Bounding box.** The engine builds the sprite's box from `width` and `height`: −width/2 … width/2 on X and Y, −height/2 … height/2 on Z. The division is integer.

**beamlength.** WinQuake shifts the drawn image `beamlength` units backward along the direction the sprite faces (`origin -= vpn * beamlength`); for view-facing types that is toward the viewer. GLQuake and Ironwail ignore this field.

## 2. Frames and frame groups

A sprite contains a list of frames numbered from 0. Each entry is either a **single image** or a **group**. A group stores several images under one frame number; the engine cycles them itself, on the client. No id1 sprite uses groups.

```
SINGLE FRAME  (4 + 16 + W·H bytes):
┌──────────┬───────────────────────┬─────────────────┐
│ int 0    │ dspriteframe_t (16 B) │ W·H bytes       │
│ type     │ origin[2], width,     │ palette indices │
│          │ height                │                 │
└──────────┴───────────────────────┴─────────────────┘

GROUP  (8 + 4·n + n·(16 + W·H) bytes):
┌──────────┬───────────┬────────────┐
│ int 1    │ int n     │ float dt[n]│   ← no bbox, no name
│ type     │ numframes │ intervals  │
└──────────┴───────────┴────────────┘
 then n images, each WITHOUT a type field:
┌───────────────────────┬─────────────────┐
│ dspriteframe_t (16 B) │ W·H bytes       │
└───────────────────────┴─────────────────┘
```

### Frame header — `dspriteframe_t`, 16 bytes

| field | type | meaning |
|---|---|---|
| `origin[0]` | int | horizontal position of the frame's **left edge**, relative to the entity origin |
| `origin[1]` | int | vertical position of the frame's **top edge**, relative to the entity origin |
| `width` | int | frame width in pixels |
| `height` | int | frame height in pixels |

Pixels are `width × height` bytes, one palette index each, row by row from the top. **One pixel = one world unit**, so a 56×56 image is 56 units wide. The frame spans `origin[0] … origin[0]+width` horizontally and `origin[1]−height … origin[1]` vertically. To center a 56×56 frame like `s_explod.spr`, use origin (−28, 28). Frames in one file may have **different sizes and origins**. Index 255 is transparent.

### Intervals

Group intervals are **cumulative end times**: each is the time in seconds when that image ends; the last one is the length of the whole cycle. An interval of 0 or less is a **fatal load error**.

### Frame selection

`.frame` selects the entry. Out of range shows frame 0; the id engines print "R_DrawSprite: no such frame" to the console, Ironwail only with `developer` on. A single image is drawn as-is. For a group, the engine takes the client time plus the entity's sync offset, wraps it by the cycle length, and draws the first image whose end time has not yet passed. Group animation runs on its own: it does **not** restart when `.frame` switches to the group, and QuakeC cannot control its speed.

## 3. Orientation types

The type is set when the sprite is created and decides how the picture is turned. WinQuake implements all five.

| Type | Value | Orientation | Uses entity angles | Typical use |
|---|---|---|---|---|
| `SPR_VP_PARALLEL_UPRIGHT` | 0 | Parallel to the view plane, always vertical | No | Vertical objects: flames, trees, standing items |
| `SPR_FACING_UPRIGHT` | 1 | Turns toward the viewer's position, always vertical | No | Vertical objects, without skew at screen edges |
| `SPR_VP_PARALLEL` | 2 | Parallel to the view plane, always flat on screen | No | Explosions, bubbles, glows. All id1 sprites |
| `SPR_ORIENTED` | 3 | Fixed in the world, set by entity angles | Yes: pitch, yaw, roll | Wall decals, flat signs |
| `SPR_VP_PARALLEL_ORIENTED` | 4 | Parallel to the view plane, rotated on screen by roll | roll only (`angles_z`) | Spinning effects |

Details below match WinQuake; GLQuake differs (see below).

- **Type 0** — the image's top is world up; its right side is horizontal and perpendicular to the view direction. Looking up or down tilts the view, not the sprite, so from above it looks shorter and narrower; at the screen edge it stays a flat rectangle parallel to the screen. **Not drawn** when the view direction is within 1° of straight up or down (cos 1° ≈ 0.999848 check).
- **Type 1** — like type 0 while orbiting, but the right side is perpendicular to the **eye→sprite line**, so it turns toward the eye rather than the view plane and looks the same anywhere on screen (type 0 looks skewed at the edges, type 1 turns to face you). **Not drawn** when the viewer is within 1° of the point directly above or below the sprite.
- **Type 2** — uses the view's own right and up axes; always a full, flat, upright rectangle on screen, even when the camera looks down at it. This is what all id1 sprites use.
- **Type 3** — right and up come from the entity's `.angles`, exactly as `makevectors` gives `v_right`/`v_up`. The sprite does not rotate with the view at all: a flat card in the world, edge-on from the side, invisible from behind (see below).
- **Type 4** — like type 2, but rotated in the view plane by `angles_z` (roll), in degrees. Positive roll rotates it **counterclockwise** on screen; changing `angles_z` every frame spins it.
- **Any other value** — fatal error ("Bad sprite type").

### Oriented sprites are one-sided

An `SPR_ORIENTED` sprite is visible from one side only. It faces **backward along its forward vector**: you see it when you are behind the forward vector, looking the same way it points; from the other side it is culled. This holds in WinQuake, in GLQuake (with `gl_cull 1`, the default) and in Ironwail. So for a wall decal, the entity's forward vector must point **into the wall**, away from the player.

Mind the **pitch sign**: the engine treats positive pitch as pointing **down**, while `vectoangles` returns positive pitch for a vector pointing up. For a horizontal forward vector (a decal on a vertical wall) this doesn't matter; for anything tilted, negate the pitch that `vectoangles` gives you.

### GLQuake

GLQuake knows only two cases:

- `SPR_ORIENTED`: uses entity angles, like WinQuake.
- **Everything else, including unknown values**: drawn as `SPR_VP_PARALLEL`. The upright types are not kept vertical, and the roll of `SPR_VP_PARALLEL_ORIENTED` is ignored.

### Ironwail

Ironwail 0.8.2 draws all five types like WinQuake, with small differences:

- No 1-degree check for the upright types.
- An unknown type is **skipped**, not a fatal error.
- `SPR_ORIENTED` sprites get a depth offset (polygon offset) so a sprite lying flat on a wall doesn't z-fight with it.

## 4. Sync type

`synctype` matters only for frame groups. The client assigns the entity's sync offset when its model changes; `synctype` decides how:

- **ST_SYNC (0)**: offset 0 — every entity with this sprite shows the same image at the same time. All three id1 sprites use this.
- **ST_RAND (1)**: a random offset from 0 to 1 second, so copies don't animate in lockstep.
- **ST_FRAMETIME (2)** (Ironwail extension): the offset resets on every model or `.frame` change, so a group always starts at its first image when you switch to it.

## 5. How sprites are drawn

**Transparency.** Palette index 255 is transparent; every other index is fully opaque — there is no partial transparency. WinQuake skips pixels of color 255 while drawing. GLQuake gives color 255 alpha 0 and draws sprites with alpha test (alpha > 0.666). Ironwail does the same in its sprite shader: color 255 gets alpha 0, pixels with alpha below 0.666 are discarded.

**No lighting.** Sprites are always fullbright. WinQuake copies the palette color straight to the screen; GLQuake draws the pure texture color; Ironwail's sprite shader reads the texture and applies only fog. Light levels, light styles and dynamic lights do not affect a sprite.

**No model flags.** The sprite loader never sets model flags, so sprites have no trails and don't rotate.

**Order.** GLQuake draws sprites after all brush and alias models.

### Ironwail extras

Ironwail 0.8.2 adds a few things on top of id behavior:

- **Scale.** The QuakeC `scale` field scales the sprite. It is transmitted in protocols 666 and 999, but not in protocol 15; the value is sent as a byte in steps of 1/16.
- **No alpha.** Sprites are always drawn in the opaque pass; the entity's `alpha` field has no effect on them.
- **No frame blending.** Ironwail interpolates alias-model frames, but sprite frames switch instantly.
- **No texture replacements.** Sprite frames always come from the `.spr` file.
- **Angled frames.** A third frame type, `SPR_ANGLED` (2), is a group of **exactly 8 images**, stored like a frame group. Ironwail picks one of the eight by the angle between the view direction and the direction the entity faces (its `.angles`), so a sprite can show an object from the front, side or back. The code comment says this is backported from FTEQW. Any other image count is a fatal load error.

## 6. Limits

| Limit | id engines | Ironwail 0.8.2 |
|---|---|---|
| `version` | must be 1 | must be 1 |
| Frames per sprite | ≥ 1, no upper limit in the loader | same |
| Valid `.frame` values | 0–255 (sent as a byte) | 0–65535 in protocols 666/999; 0–255 in protocol 15 |
| Precached models (incl. sprites) | 256 | 4096 |
| GL textures, one per image | 1024 in GLQuake | 4096 |
| Group intervals | must be > 0 | same |
| Images in an angled frame | not supported | exactly 8 |

GLQuake also converts every image through a fixed **640 × 480** pixel buffer; a larger image overflows it.

## 7. In QuakeC

### Precache and setmodel

A sprite is a model like any other: precache it in a spawn function, then give it to the entity with `setmodel`. `light_globe` in `misc.qc`:

```c
void() light_globe =
{
  precache_model ("progs/s_light.spr");
  setmodel (self, "progs/s_light.spr");
  makestatic (self);
};
```

`world.qc` precaches the explosion and drowning bubbles in `worldspawn`, because they appear later during the game:

```c
  precache_model ("progs/s_bubble.spr");  // drowning bubbles
  precache_model ("progs/s_explod.spr");  // sprite explosion
```

Unlike `.mdl`, `setmodel` sets a **useful size** for a sprite: the bounding box from the header's width/height. For `s_bubble.spr` that is `'-8 -8 -8'` to `'8 8 8'`; for `s_explod.spr`, `'-28 -28 -28'` to `'28 28 28'`. The bubble code in `misc.qc` still calls `setsize (bubble, '-8 -8 -8', '8 8 8')`, which gives the same box. The box determines which leafs the entity is linked into, and therefore whether the server sends it to a player.

### Frame selection

`.frame` picks the frame. `make_bubbles` in `misc.qc` starts a bubble at frame 0; `bubble_split` gives both the new and the old bubble frame 1, the second image:

```c
  bubble.frame = 1;
  bubble.cnt = 10;
  setsize (bubble, '-8 -8 -8', '8 8 8');
  self.frame = 1;
  self.cnt = 10;
```

### Animation with frame functions

To play frames in order, use frame functions: each sets `.frame`, sets `nextthink` to `time + 0.1` and `think` to the next function. The rocket explosion in `weapons.qc`:

```c
void()  s_explode1  =  [0,    s_explode2] {};
void()  s_explode2  =  [1,    s_explode3] {};
void()  s_explode3  =  [2,    s_explode4] {};
void()  s_explode4  =  [3,    s_explode5] {};
void()  s_explode5  =  [4,    s_explode6] {};
void()  s_explode6  =  [5,    SUB_Remove] {};

void() BecomeExplosion =
{
  self.movetype = MOVETYPE_NONE;
  self.velocity = '0 0 0';
  self.touch = SUB_Null;
  setmodel (self, "progs/s_explod.spr");
  self.solid = SOLID_NOT;
  s_explode1 ();
};
```

`BecomeExplosion` turns the rocket itself into the explosion: it stops it, swaps its model to the sprite and makes it non-solid. The six frames play at 10 fps, so the explosion lasts 0.6 s; the last frame function calls `SUB_Remove`, which removes the entity. The `$frame` macros of alias models are not used here — frame numbers are written directly. `OgreGrenadeTouch` in `ogre.qc` and the thief's projectile in `shalrath.qc` do the same with their own code before calling `s_explode1`.

Frame functions and frame groups are **two different ways to animate**: frame functions run on the server and change `.frame` 10 times a second; a frame group animates on the client at the speed stored in the file, with `.frame` unchanged.

### Angles

`.angles` matters only for `SPR_ORIENTED` (all three angles) and `SPR_VP_PARALLEL_ORIENTED` (roll only); the other types ignore it. All id1 sprites are `SPR_VP_PARALLEL`, so original QuakeC never sets a sprite's angles.

### Effects

`.effects` works on a sprite entity like on any other: e.g. `EF_DIMLIGHT` adds a dynamic light at its origin. That light does not light the sprite itself — sprites are unlit. `.skin` and `.colormap` have no effect on sprites.

## 8. Making sprites

Draw each frame as an image, then convert the images to `.spr` with a sprite tool. The tool matches colors to the Quake palette, turns transparent pixels into color 255, and writes the orientation type.

- **[gif2spr][gif2spr]** — converts an animated GIF. Has a command line and a small GUI; you can pick any of the five types and the origin position on the image. GIF transparency becomes color 255. For Quake it puts **all GIF frames into one frame group**, timed by the GIF frame delays — so the whole animation is frame 0 and plays itself; QuakeC cannot select individual images from it.
- **image2spr** from [quake-cli-tools][qcli] (Python, `pip install quake-cli-tools`) — takes one or more images, or an animated GIF, and makes **one frame per image**. Pixels with alpha 128 or less become color 255; every frame is centered on the origin. The type is set with `-t`, default 0 (`SPR_VP_PARALLEL_UPRIGHT`) — for a normal camera-facing sprite pass `-t 2`. It does not make groups; animate the frames from QuakeC. The same package has **spr2image**, which converts a `.spr` back into a GIF.

Half-Life sprite tools such as SpriteMaker write **version 2** sprites with their own palette. The id engines and Ironwail stop with a fatal error on any version other than 1.

## 9. Gotchas

1. `version` must be **1** — Half-Life sprites (v2, embedded palette) are fatal in Quake engines.
2. `numframes` counts **entries**; a group is one entry. Intervals are **cumulative end times**, each > 0, the last one being the full cycle length.
3. gif2spr produces one self-playing group (frame 0) — QuakeC can't pick its images; image2spr produces single frames you animate yourself. Pick the tool to match how you want to drive the animation.
4. Index 255 **is** transparent on sprites — unlike alias MDL skins, where the id engines draw 255 as an ordinary color.
5. GLQuake collapses types 0, 1 and 4 (and any unknown value) to type 2; WinQuake errors on unknown types; Ironwail skips them. Don't rely on upright/roll behavior if GLQuake compatibility matters.
6. `SPR_ORIENTED` is one-sided and faces backward along its forward vector; for wall decals point forward into the wall, and negate `vectoangles` pitch for tilted surfaces.
7. The 1° dead zone above/below upright sprites exists only in WinQuake.
8. Sprites are unlit, flagless, and ignore `.skin`/`.colormap`; entity `alpha` and `scale` work only in Ironwail (`scale` only in protocols 666/999).
9. `beamlength` is a software-only offset; `boundingradius` is never read.
10. One pixel = one world unit; frames may differ in size and origin; the model bbox uses integer division of the header's max width/height.

## 10. sprgen (history)

id built its sprites with `sprgen`, a console program that reads a script; its source lives in `qutils/SPRGEN` in [Quake-Tools][qtools]. Nobody makes sprites this way today. `sprites.qc` v1.01 still contains the script for the three id1 sprites:

```
$spritename s_explod
$type vp_parallel
$load /raid/quake/id1/gfx/sprites/explod03.lbm
$frame  24  24  56  56
$frame  120  24  56  56
$frame  216  24  56  56
$frame  24  88  56  56
$frame  120  88  56  56
$frame  216  88  56  56


$spritename s_bubble
$type vp_parallel
$load /raid/quake/id1/gfx/sprites/bubble.lbm
$frame  16  16  16  16
$frame  40  16  16  16


$spritename s_light
$type vp_parallel
$load /raid/quake/id1/gfx/sprites/light.lbm
$frame  104  32  32  32
```

`$spritename` sets the output name, `$type` the orientation type, `$load` loads an `.lbm` image. `$frame` cuts one frame out of that image: left and top of the rectangle, then its width and height. sprgen centers the frame on the origin unless told otherwise. sprgen also has `$groupstart`, `$groupend`, `$sync` and `$beamlength`; this script uses none of them.

## Sources

- id Software GPL engine sources ([Quake][quake]): `spritegn.h`, `model.c`, `gl_model.c`, `r_sprite.c`, `d_sprite.c`, `gl_rmain.c`, `gl_draw.c`, `cl_parse.c`, `cl_main.c`, `pr_cmds.c`, `sv_main.c`, `mathlib.c`
- id Software GPL QuakeC v1.01 (`sprites.qc`, `weapons.qc`, `misc.qc`, `world.qc`, `ogre.qc`, `shalrath.qc`, `player.qc`) and sprgen source (`qutils/SPRGEN/SPRGEN.C`) in [Quake-Tools][qtools]
- [Ironwail 0.8.2 sources][ironwail]: `spritegn.h`, `modelgen.h`, `gl_model.c`, `r_sprite.c`, `gl_rmain.c`, `gl_shaders.h`, `gl_texmgr.c`, `cl_parse.c`, `sv_main.c`, `pr_cmds.c`
- Sprite headers from id1's `pak0.pak`, read directly. There are no sprites in `pak1.pak`
- [gif2spr][gif2spr]: `README.md`, `main.c`, `sprite.c`, `gif2spr-gui.tcl`
- [quake-cli-tools][qcli]: `qcli/image2spr/cli.py`, `qcli/spr2image/cli.py`
- WadMaker / SpriteMaker: `Shared/Sprites/Sprite.cs`, which writes version 2 sprites

[spritegn]: https://github.com/id-Software/Quake/blob/master/WinQuake/spritegn.h
[modelc]: https://github.com/id-Software/Quake/blob/master/WinQuake/model.c
[rsprite]: https://github.com/id-Software/Quake/blob/master/WinQuake/r_sprite.c
[glmodel]: https://github.com/id-Software/Quake/blob/master/WinQuake/gl_model.c
[glrmain]: https://github.com/id-Software/Quake/blob/master/WinQuake/gl_rmain.c
[gldraw]: https://github.com/id-Software/Quake/blob/master/WinQuake/gl_draw.c
[quake]: https://github.com/id-Software/Quake
[qtools]: https://github.com/id-Software/Quake-Tools
[ironwail]: https://github.com/andrei-drexler/ironwail
[gif2spr]: https://github.com/4LT/gif2spr
[qcli]: https://github.com/joshuaskelly/quake-cli-tools
