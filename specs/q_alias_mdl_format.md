# Quake 1 MDL (IDPO, version 6) — file format & engine behavior

The classic **Alias MDL (IDPO, version 6)** format from Quake (1996), plus how the engines actually load, animate, recolor and draw it. Verified against id Software's GPL sources ([modelgen.h][modelgen], [model.c][modelc], [r_alias.c][ralias], [gl_model.c][glmodel], [gl_rmain.c][glrmain]), the [Unofficial Quake Spec][spec], and Ironwail 0.8.2 sources ([Ironwail][ironwail]). Key points:

- Everything is **little-endian**: `int32` and `float32`, 4 bytes each.
- **No offset table, no alignment** — sections are strictly sequential; their sizes are computed from the header, so a reader must walk them in order ([spec][spec]).
- Animation is **not skeletal** — it's per-frame vertex morphing; vertices are packed into 3 bytes + a normal index ([Valve Wiki][valve]).
- Skins are **8-bit palette indices**; the palette and colormap live in the game data, not in the file.
- Behavior differs between **WinQuake** (software), **GLQuake**, and **Ironwail** — differences are noted throughout. "id engines" below means WinQuake + GLQuake; Ironwail facts refer to 0.8.2.

## File map

```
0x00 ┌─────────────────────────────────────────────────────────────┐
     │ HEADER (mdl_t) — 84 bytes (0x54)                            │
     │  "IDPO" | version=6 | scale[3] | origin[3] | radius         │
     │  eyeposition[3] | numskins | skinwidth | skinheight         │
     │  numverts | numtris | numframes | synctype | flags | size   │
0x54 ├─────────────────────────────────────────────────────────────┤
     │ SKINS × numskins       (textures, 8-bit palette indices)    │
     │  each: int type                                             │
     │    type=0 → W·H bytes                                       │
     │    type=1 → int n + float dt[n] + n·(W·H) bytes             │
     ├─────────────────────────────────────────────────────────────┤
     │ TEXCOORDS: stvert_t × numverts       (12 bytes each)        │
     │  int onseam | int s | int t                                 │
     ├─────────────────────────────────────────────────────────────┤
     │ TRIANGLES: dtriangle_t × numtris     (16 bytes each)        │
     │  int facesfront | int v0 | int v1 | int v2                  │
     ├─────────────────────────────────────────────────────────────┤
     │ FRAMES × numframes     (single frames and groups)           │
     │  vertex positions per pose, 4 bytes per vertex              │
     └─────────────────────────────────────────────────────────────┘ EOF

offsets:  uv     = 0x54 + Σ(skin block sizes)
          tris   = uv     + 12·numverts
          frames = tris   + 16·numtris
```

## 1. Header — 84 bytes

| offset | type | field | meaning |
|---|---|---|---|
| 0x00 | int | `ident` | `0x4F504449` = bytes `49 44 50 4F` = "IDPO" |
| 0x04 | int | `version` | must be **6**; any other value is a fatal load error |
| 0x08 | float[3] | `scale` | per-axis multiplier for unpacking vertex positions |
| 0x14 | float[3] | `scale_origin` | per-axis translation added after scaling |
| 0x20 | float | `boundingradius` | stored, but **not used** by the id engines or Ironwail (Ironwail computes real bounds from all frames) |
| 0x24 | float[3] | `eyeposition` | stored, but **not used** by the id engines or Ironwail |
| 0x30 | int | `numskins` | skin **entries**, ≥ 1 (a group = 1 entry!) |
| 0x34 | int | `skinwidth` | skin width W (WinQuake requires a multiple of 4 — see [Limits](#10-limits)) |
| 0x38 | int | `skinheight` | skin height H (id engines reject H > 480) |
| 0x3C | int | `numverts` | vertices, ≥ 1 (same in every frame) |
| 0x40 | int | `numtris` | triangles, ≥ 1 |
| 0x44 | int | `numframes` | frame **entries**, ≥ 1 (a group = 1 entry!) |
| 0x48 | int | `synctype` | 0 = ST_SYNC, 1 = ST_RAND — see [§6](#6-sync-type). All id1 models use 1 |
| 0x4C | int | `flags` | EF_ROCKET=1, EF_GRENADE=2, EF_GIB=4, EF_ROTATE=8, EF_TRACER=16, EF_ZOMGIB=32, EF_TRACER2=64, EF_TRACER3=128 — see [§8](#8-model-flags-vs-effects) |
| 0x50 | float | `size` | rough estimate of average triangle size. The software renderer multiplies it by **1/11** (`ALIAS_BASE_SIZE_RATIO`) and uses it to decide at what distance to switch to the faster, coarser triangle path. GLQuake and Ironwail ignore it |

The 0x54 size is confirmed by the [spec][spec]. Structs live in [modelgen.h][modelgen].

## 2. Skins and skin groups

A skin is an **8-bit image**: each pixel is an index into Quake's global palette (`gfx/palette.lmp`, 256×RGB = 768 bytes, 16 rows × 16; not stored in the file). Lighting is applied through `gfx/colormap.lmp` — see [§7](#7-palette-and-colors).

A model can have several skins, **all the same size and layout**, because one set of texture coordinates wraps them all onto the mesh. QuakeC picks one via `.skin`. `armor.mdl` has three skins, one per armor type.

A **skin group** is an animated skin. It counts as **one** skin, so `.skin` selects the whole group and the engine cycles its images itself.

```
single skin:                  group (animated skin):
┌────────┬───────────────┐      ┌────────┬───────┬───────────┬─────────────────┐
│ int 0  │ W·H bytes     │      │ int 1  │ int n │ float[n]  │ n × (W·H bytes) │
│ (type) │ indices       │      │ (type) │       │ intervals │ images          │
└────────┴───────────────┘      └────────┴───────┴───────────┴─────────────────┘
```

Pixels are stored row by row. `type` is 0 for a single skin; any non-zero value means group (writers should emit 1, `ALIAS_SKIN_GROUP`).

**Intervals are cumulative end times**, not per-image durations: a group of three images with intervals 0.1, 0.2, 0.3 shows each image for 0.1 s and repeats every 0.3 s.

| Engine | Skin group behavior |
|---|---|
| WinQuake | Reads intervals exactly as cumulative end times; **rejects any interval ≤ 0** (`interval<=0` fatal error). If all intervals are equal, only the **first** image is ever shown (the selection loop always lands on index 0) |
| GLQuake, Ironwail | **Ignore intervals.** Keep **4 slots per skin**, cycle them at a fixed **10 images/s**, and fill free slots by repeating the group from the start. In a group of more than 4 images, the extras are lost |

No id1 model uses skin groups.

By convention the skin is split into two halves: the left one for "front" triangles, the right one for "back" triangles (shifted by W/2, mirrored) ([spec][spec]):

```
┌─────────────┬─────────────┐
│  front (s)  │ back (s+W/2)│   W×H
└─────────────┴─────────────┘
```

## 3. UV vertices — `stvert_t × numverts`

```c
typedef struct { int onseam;  // 0, or 0x20 (ALIAS_ONSEAM) if the vertex is on the seam
                 int s, t; }  // pixel coordinates on the skin
```

Seam rule: if the triangle is a back face (`facesfront==0`) **and** the vertex is `onseam`, then `s += skinwidth/2`, so the back half of the skin is used ([spec][spec]). Normalization: `u=(s+0.5)/W`, `v=(t+0.5)/H`. UVs are shared across all frames — animation never changes them.

There is **one texture coordinate per vertex**, so a vertex cannot have two UVs except through this seam rule. (The Blender import/export addon does not use `onseam`; it stores a separate vertex copy per UV instead.)

## 4. Triangles — `dtriangle_t × numtris`

```c
typedef struct { int facesfront;   // 1 = front, 0 = back (which skin half to use)
                 int vertindex[3]; } // vertex indices
```

The same index addresses both the UV vertex and the vertex in **every** frame. Topology is shared by the whole animation. `facesfront` matters **only for seam vertices** — it has nothing to do with backface culling.

## 5. Frames and frame groups

A frame is one pose of the mesh. QuakeC selects it via `.frame`, counting from 0 in file order. Monsters animate by changing `.frame` every 0.1 s. A **frame group** is a self-playing animation: it counts as **one** frame, so a single `.frame` value plays the whole group on loop. Each image in a group is a pose.

### Packed vertices

A pose vertex is `trivertx_t`, 4 bytes:

```
byte:     [0]   [1]   [2]   [3]
           x     y     z     lightnormalindex
position: pos[i] = v[i]·scale[i] + scale_origin[i]   (from the header)
normal:   index 0..161 into a table of 162 precomputed normals (anorms.h)
```

The 162-normal table lives in the engine, not in the file; it is used for shading ([Valve Wiki][valve]). `scale`/`scale_origin` are **shared by all frames**: each axis has only 256 steps across the box that encloses *every* frame. A model 64 units tall moves in 0.25-unit steps; large models visibly shimmer — the signature vertex "wobble" (vertex swimming) from 8-bit quantization ([Valve Wiki][valve]).

### Entry layouts

Each entry starts with an `int type`, followed by a **different** layout (verified against `Mod_LoadAliasFrame/Group` in [model.c][modelc] and [gl_model.c][glmodel]):

```
SINGLE FRAME  (28 + 4·V bytes):
┌──────────┬─────────┬─────────┬─────────────┬──────────────────┐
│ int 0    │ bboxmin │ bboxmax │ char[16]    │ trivertx_t[V]    │
│ type     │ 4 B     │ 4 B     │ name        │ 4·V bytes        │
└──────────┴─────────┴─────────┴─────────────┴──────────────────┘

GROUP  (16 + 4·n + n·(24 + 4·V) bytes):
┌──────────┬───────────┬─────────┬─────────┬────────────┐
│ int 1    │ int n     │ bboxmin │ bboxmax │ float dt[n]│   ← the group
│ type (≠0)│ numframes │ 4 B     │ 4 B     │ intervals  │     has NO name
└──────────┴───────────┴─────────┴─────────┴────────────┘
 then n subframes, each WITHOUT a type field:
┌─────────┬─────────┬─────────────┬──────────────────┐
│ bboxmin │ bboxmax │ char[16]    │ trivertx_t[V]    │
│ 4 B     │ 4 B     │ name        │ 4·V bytes        │
└─────────┴─────────┴─────────────┴──────────────────┘
```

- `type`: 0 = single; the loader treats **any non-zero** value as a group (`ALIAS_GROUP` = 1 in practice). The pose count is a **separate** int.
- `bboxmin/bboxmax`: packed min/max of the pose (same 4-byte format; the normal index is unused). **Only WinQuake uses them**, for culling; GLQuake and Ironwail ignore them.
- `name[16]`: frame name from the model tool (`run1`, `death2`, `attack5`…). **No engine uses it** — QuakeC frame names come from `$frame` lines (see [§13](#13-modelgen-scripts-history)).
- `dt[n]`: **cumulative end times**, exactly like skin groups.

### Playback

| Engine | Frame group behavior |
|---|---|
| WinQuake | Uses **every** interval (cumulative end times); rejects intervals ≤ 0. As with skins, all-equal intervals leave it stuck on the first pose |
| GLQuake, Ironwail | Read **only the first interval** and spread all poses evenly across it (`pose = firstpose + (int)(cl.time / interval) % numposes`) |

The client plays frame groups itself, so they keep animating even on **static entities**. The id engines draw exactly the pose selected by time — **no blending between poses** (see [§9](#9-how-engines-draw-mdl)); Ironwail interpolates.

`.frame` out of range shows frame 0; with `developer 1` the client prints "no such frame". In protocol 15 `.frame` is transmitted as a byte (0–255); protocols 666/999 allow 0–65535.

Three id1 models use frame groups, all with a 0.1 s step:

| Model | Entries | Groups |
|---|---|---|
| `progs/flame.mdl` | 1 | Frame 0: 6 poses (torch flame) |
| `progs/flame2.mdl` | 2 | Frame 0: 6 poses (small flame); frame 1: 11 poses (large flame) |
| `progs/w_spike.mdl` | 1 | Frame 0: 4 poses (Scrag spit) |

## 6. Sync type

`synctype` decides whether copies of one model animate in lockstep:

- **ST_SYNC (0)**: every copy starts frame-group and skin-group cycles at the same time.
- **ST_RAND (1)**: when the model is assigned, the client gives each entity a random time offset (`syncbase`), so a row of torches flickers out of phase.

**Only WinQuake honors this.** GLQuake and Ironwail clock all frame groups and skin groups from the client time with no offset, so all copies animate in lockstep. All id1 models are ST_RAND.

## 7. Palette and colors

### Palette and fullbright colors

Skin pixels are palette indices. The palette is `gfx/palette.lmp`, 256 RGB colors in 16 rows of 16. Lighting is applied via `gfx/colormap.lmp`, which maps every color to a darker/brighter one for each of **64 light levels**.

In the id1 colormap, colors **224–255** (the last two rows) are identical at every light level. These are the **fullbright** colors: they glow in the dark. id skins use them for eyes, flames, lamps and muzzle flashes.

| Engine | Fullbright pixels on models |
|---|---|
| WinQuake | **Yes** — lighting goes through the colormap, so 224–255 never darken |
| GLQuake | **No** — every pixel is lit like the rest. As a workaround, `progs/flame.mdl` and `progs/flame2.mdl` are always drawn at full brightness |
| Ironwail | **Yes**, with `gl_fullbrights 1` (default) |

Ironwail finds fullbright colors by reading the colormap at startup: a color is fullbright if it is non-black and the colormap never changes it. With the id1 colormap that yields 224–255. Those pixels are drawn unlit, the rest lit; with `gl_fullbrights 0` everything is lit.

**Index 255:** on models, the id engines draw color 255 like any other. Ironwail makes it transparent **only** on models with the `MF_HOLEY` flag (0x4000, a QuakeSpasm/Ironwail extension — see [§8](#8-model-flags-vs-effects)).

### Player colors

Players pick shirt and pants colors with the `color` command. The engine remaps two palette rows in the player's skin:

| Skin pixels | Palette row | Remapped to |
|---|---|---|
| 16–31 | 1 | shirt (top) color |
| 96–111 | 6 | pants (bottom) color |

`color 4 12` sets shirt 4, pants 12; `color 4` sets both. Values run 0–13; larger values are clamped to 13, so the fullbright rows 14–15 cannot be selected. Color value *n* means palette row *n*, indices *n*×16 … *n*×16+15. Rows 0–7 run dark→light; rows 8–13 run light→dark, so the engine copies those rows **backwards** to keep shading in the right direction.

Colors are stored in the cvar `_cl_color` as top×16 + bottom. The server also sets the player's `.team` to bottom + 1. `topcolor`/`bottomcolor` are **QuakeWorld** commands; Quake and Ironwail only have `color`. `gl_nocolors 1` disables remapping in GLQuake and Ironwail.

| Color | Row | Sample (index n×16+8) |
|---|---|---|
| 0 | 0 | RGB 123 123 123 |
| 1 | 1 | RGB 83 59 27 |
| 2 | 2 | RGB 79 79 115 |
| 3 | 3 | RGB 55 55 7 |
| 4 | 4 | RGB 71 0 0 |
| 5 | 5 | RGB 95 71 7 |
| 6 | 6 | RGB 143 67 51 |
| 7 | 7 | RGB 127 83 63 |
| 8 | 8 | RGB 87 55 67 |
| 9 | 9 | RGB 95 51 63 |
| 10 | 10 | RGB 107 87 71 |
| 11 | 11 | RGB 47 67 55 |
| 12 | 12 | RGB 123 99 7 |
| 13 | 13 | RGB 47 47 127 |

### `.colormap`

Which entities get remapped is decided by `.colormap`:

- **0** — no remapping.
- **1 … maxplayers** — that player slot's colors.
- Larger values crash every client with "i >= cl.maxclients".

The engine sets each player's `.colormap` to their own entity number when they join; original QuakeC never sets it for players. Engines differ in what they remap:

| Engine | Remaps |
|---|---|
| WinQuake | Any entity with non-zero `.colormap`, in that slot's colors |
| GLQuake, Ironwail | Only player entities themselves (entities 1 … maxplayers), always in their own colors — `.colormap` merely switches remapping on/off |

`CopyToBodyQue` in `world.qc` leaves a corpse when a player respawns and copies `colormap`, so in WinQuake the corpse keeps the player's colors:

```c
void(entity ent) CopyToBodyQue =
{
  bodyque_head.angles = ent.angles;
  bodyque_head.model = ent.model;
  bodyque_head.modelindex = ent.modelindex;
  bodyque_head.frame = ent.frame;
  bodyque_head.colormap = ent.colormap;
  ...
```

In GLQuake and Ironwail the corpse is not a player entity, so it shows the skin's original colors.

## 8. Model flags vs `.effects`

Trails and rotation for rockets, gibs and items come **from the flags in the model file** (`EF_ROCKET`, `EF_GRENADE`, `EF_GIB`, `EF_ROTATE`, `EF_TRACER`, `EF_ZOMGIB`, `EF_TRACER2`, `EF_TRACER3` — values in the header table), set in the model tool. QuakeC can neither read nor change them: to give an entity a trail, give it a model that has one.

`.effects` is a **separate** per-entity field that QuakeC sets for lights and particle fields. Some names look similar, but the two sets are never mixed. Static entities never receive model-flag effects (no trails, no rotation).

Ironwail additionally honors `MF_HOLEY` (0x4000): palette index 255 becomes a transparent hole, for fence-like models.

## 9. How engines draw MDL

### id engines (WinQuake / GLQuake)

- The client draws **exactly the pose** matching the entity's current `.frame` — **no blending between frames**. Monsters animate at 10 fps because their frame functions run every 0.1 s, and the steps are visible.
- In multiplayer the client smooths each entity's **movement** between the last two server messages. Entities with `MOVETYPE_STEP` (walking monsters) are sent with a "don't interpolate" bit, so they jump from step to step. In a local game there is no smoothing at all.
- Models are lit by **one light level** sampled from the floor under the origin, plus dynamic lights. Each vertex is shaded by its normal against a fixed direction. Players never go totally black, and the weapon in hand always gets at least some light.
- WinQuake culls using the per-frame `bboxmin/bboxmax`; GLQuake culls against a **fixed box 32 units wide** around the origin, so a large model can vanish once its origin leaves the screen.
- GLQuake **doubles the size of `progs/eyes.mdl`** (invisibility eyes) because they are hard to see. The controlling cvar is spelled **`gl_doubleeys`** in the source (the C variable is `gl_doubleeyes`, the registered name is misspelled) and defaults to 1.

### Ironwail

Ironwail interpolates both animation and movement.

| Cvar | Default | Effect |
|---|---|---|
| `r_lerpmodels` | 1 | 0: no pose blending. 1: blend poses, except models in `r_nolerp_list` and right after a muzzle flash. 2: blend everything |
| `r_lerpmove` | 1 | Smooth movement of `MOVETYPE_STEP` entities |
| `r_nolerp_list` | see below | Models never blended at `r_lerpmodels 1` |

- When `.frame` changes, Ironwail blends the old pose into the new over **0.1 s**; inside a frame group it blends over the group interval.
- In protocols 666 and 999 the server also sends the entity's time until next think when it differs from 0.1 s; the client then blends over that time. This happens for `MOVETYPE_STEP` and `MOVETYPE_WALK` entities and for any entity whose frame changed.
- Blending resets on model change, on entity-slot reuse, and when an entity misses updates for more than 0.2 s.
- `EF_MUZZLEFLASH` stops blending for two frames so muzzle-flash frames don't smear; `r_lerpmodels 2` blends them anyway.
- `r_lerpmove` moves stepping monsters smoothly between positions over 0.1 s or the server-sent think time. It skips teleports (jumps over 100 units) and the weapon in hand.
- When `host_maxfps` is above 72 or 0, Ironwail runs its local server at 72 updates/s and smooths all movement between updates, including single-player.
- `r_nolerp_list` defaults to the lights and torches whose frame groups would look wrong blended: `progs/flame.mdl`, `progs/flame2.mdl`, `progs/braztall.mdl`, `progs/brazshrt.mdl`, `progs/longtrch.mdl`, `progs/flame_pyre.mdl`, `progs/v_saw.mdl`, `progs/v_xfist.mdl`, `progs/h2stuff/newfire.mdl`.
- There is **no `.effects` bit** to disable blending for a single entity.

Other differences:

- Bounds come from the real vertices of **all frames**, so culling of large models works correctly.
- Lighting is colored if the map has a `.lit` file.
- No eye-doubling cvar; `progs/eyes.mdl` is drawn at real size.
- Models cast no shadows.
- **Fullbright pixels**: colors 224–255 glow, as in WinQuake ([§7](#7-palette-and-colors)).
- **Transparent pixels**: `MF_HOLEY` makes color 255 a hole ([§8](#8-model-flags-vs-effects)).
- **No external skins for `.mdl`**: Ironwail 0.8.2 always uses the skins inside the `.mdl`. It does not look for replacement images or `_glow`/`_luma` maps for `.mdl` skins — external textures and glow maps only work with MD3/MD5 replacement models.
- **MD3/MD5 replacements**: with `r_enhancedmodels 1` (default) Ironwail can draw an MD3 or MD5 model instead of the `.mdl`.
- Higher limits — see below.

## 10. Limits

| Limit | WinQuake | GLQuake | Ironwail 0.8.2 |
|---|---|---|---|
| Vertices | 2000 | 1024 | 32767 (warning above 2000) |
| Triangles | no fixed limit | 2048, **unchecked** | no fixed limit (warning above 4096) |
| Poses (all frames + group poses) | no fixed limit | 256, **unchecked** | 1024 |
| Frame numbers sent to clients | 0–255 | 0–255 | 0–255 in protocol 15; 0–65535 in 666/999 |
| Skins | no fixed limit | 32 | 32 |
| Images per skin group | no fixed limit | 4 used | 4 used |
| Skin height | 480 | 480 | warning above 480 |
| Skin width | multiple of 4 | width × height multiple of 4 | no rule |
| Precached models | 256 | 256 | 4096 (only 256 in protocol 15) |
| Static entities | 128 | 128 | 4096 |

"Unchecked" means GLQuake has a fixed-size array but never validates the count — a bigger model writes past memory.

GLQuake also copies every skin into a **640×480** pixel buffer without checking, so keep skins below that. It scales each skin to a power of two, and the result may not exceed **1024×512**.

The precache counter includes the map itself and one slot per brush model in it (`*1`, `*2`, …); slot 0 is always empty. Ironwail warns about vertex/triangle counts only with `developer 1` or `map_checks 1`. Its default protocol is 999, which lifts the 256-model and 256-frame limits.

## 11. In QuakeC

### `precache_model`

```c
string(string s) precache_model = #20;
```

Adds a model to the server's list and loads it. Every model must be precached before `setmodel` can use it. This works **only during map load** — in `worldspawn` and map-entity spawn functions; anywhere else the server stops with "Precache can only be done in spawn functions". So models that can appear later (dropped backpacks, gibs) must be precached at load: `worldspawn` in `world.qc` precaches common models, including `progs/backpack.mdl`, the gibs and `progs/zom_gib.mdl`. Precaching the same name twice is harmless. The engine needs `progs/player.mdl` for every client, so it must always be precached (done by `worldspawn`). Too many models gives "PF_precache_model: overflow" (see [Limits](#10-limits)).

`precache_model2` (#75) does the same; it marks models needed only in the registered version.

### `setmodel` and `setsize`

```c
void(entity e, string m) setmodel = #3;
void(entity e, vector min, vector max) setsize = #4;
```

`setmodel` puts a precached model on the entity: sets `.model` to the name and `.modelindex` to the model's precache slot. A name that was not precached stops the server with "no precache".

`setmodel` also sets the entity's size, but for `.mdl` it is useless: the id engines give **every** `.mdl` the same box, `'-16 -16 -16'` to `'16 16 16'` — the model loader never computes real bounds. Ironwail uses the model's real bounds across all frames. So **always call `setsize` after `setmodel`** on `.mdl` entities. `monster_ogre` in `ogre.qc`:

```c
precache_model ("progs/ogre.mdl");
precache_model ("progs/h_ogre.mdl");
precache_model ("progs/grenade.mdl");
...
self.solid = SOLID_SLIDEBOX;
self.movetype = MOVETYPE_STEP;
setmodel (self, "progs/ogre.mdl");
setsize (self, VEC_HULL2_MIN, VEC_HULL2_MAX);
```

The ogre precaches its model, its head gib, and the grenade it throws; `setsize` fits it to the large collision hull. Projectiles get a point size — `Wiz_FastFire` in `wizard.qc`:

```c
setmodel (newmis, "progs/w_spike.mdl");
setsize (newmis, VEC_ORIGIN, VEC_ORIGIN);
```

### `.modelindex`

`.modelindex` is what the server sends to clients. QuakeC can set it directly to switch between precached models without calling `setmodel`. `PutClientInServer` in `client.qc` remembers two indices:

```c
// oh, this is a hack!
  setmodel (self, "progs/eyes.mdl");
  modelindex_eyes = self.modelindex;
  setmodel (self, "progs/player.mdl");
  modelindex_player = self.modelindex;
```

Then `CheckPowerups` shows only the eyes while the player is invisible:

```c
  // use the eyes
    self.frame = 0;
    self.modelindex = modelindex_eyes;
  }
  else
    self.modelindex = modelindex_player;  // don't use eyes
```

The server only sends entities with non-zero `.modelindex` and non-empty `.model`.

### `.frame`

The frame entry to show, 0-based in file order; transmitted as a byte in protocol 15. Out of range shows frame 0 ("no such frame" with `developer 1`). Frame functions set `.frame` and the next think every 0.1 s; `$frame` lines at the top of a monster's `.qc` give names to frame numbers. Frame groups animate themselves — QuakeC only selects the group. `light_flame_large_yellow` in `misc.qc` selects the second group of `flame2.mdl` (large flame); small lights leave `.frame` at 0:

```c
void() light_flame_large_yellow =
{
  precache_model ("progs/flame2.mdl");
  setmodel (self, "progs/flame2.mdl");
  self.frame = 1;
  FireAmbient ();
  makestatic (self);
};
```

### `.skin`

Selects the skin, 0-based; a skin group counts as one skin and animates itself. Out of range shows skin 0. `armor.mdl` has three skins; `item_armor2` in `items.qc` picks the yellow one:

```c
void() item_armor2 =
{
  self.touch = armor_touch;
  precache_model ("progs/armor.mdl");
  setmodel (self, "progs/armor.mdl");
  self.skin = 1;
  setsize (self, '-16 -16 0', '16 16 56');
  StartItem ();
};
```

### `.colormap`

See [§7](#7-palette-and-colors).

### `makestatic`

```c
void(entity e) makestatic = #69;
```

Sends the entity's model, frame, skin, origin and angles to clients once, as part of the level's signon data, then removes the entity from the server. Clients keep drawing it for the rest of the level. `light_torch_small_walltorch` in `misc.qc`:

```c
void() light_torch_small_walltorch =
{
  precache_model ("progs/flame.mdl");
  setmodel (self, "progs/flame.mdl");
  FireAmbient ();
  makestatic (self);
};
```

Frame groups and skin groups keep animating, so the torch flickers. A static entity can never change — it no longer exists in QuakeC. Statics are never remapped to player colors and never get model-flag effects (no trails, no rotation); `.effects` are not preserved. The id engines allow 128 static entities, Ironwail 4096; more gives "Too many static entities".

## 12. Gotchas

1. `numframes`/`numskins` in the header count **entries**, and a group is one entry; the real number of poses/images = sum over entries.
2. In a frame group, `type` is just a flag (≠0; write 1); the count is a **separate** int, and subframes have no `type` of their own. Some third-party specs (e.g. [Kaitai][kaitai]) describe this part inaccurately — the reference is `modelgen.h` plus the engine loaders.
3. Group intervals are **cumulative end times**, not per-pose durations. WinQuake uses every interval; GLQuake/Ironwail read only the first and spread poses evenly. Writing equal intervals makes WinQuake show only the first pose/image.
4. There is no palette in the file. Skin index 255 is **not** transparent on alias models in the id engines (the fence-transparency rule belongs to BSP textures); Ironwail makes it a hole only with `MF_HOLEY`. `lightnormalindex` = 255 is out of range (0–161) — a bug in old modelers ([spec][spec]).
5. The id engines do **not** blend frames — the software renderer picks discrete poses just like GLQuake; only ports such as Ironwail interpolate.
6. id engines give every `.mdl` a fixed ±16 collision box — always `setsize` after `setmodel`.
7. `boundingradius`, `eyeposition`, frame names and (in GLQuake/Ironwail) the per-frame bboxes are effectively decorative; don't rely on them.
8. Don't confuse this with MD2 (Quake 2: per-frame scale/origin, external PCX skins) or with Half-Life/Source MDL — those use skeletal animation ([Valve Wiki][valve]).

## 13. modelgen scripts (history)

id built its models with the `modelgen` tool, driven by `$` lines in a script. Nobody works this way anymore. In QuakeC v1.01 the scripts still live in `models.qc`; the qcc readme says only modelgen reads this file and it is not in `progs.src`. The scripts show how id configured each model — this is how modelgen built `flame2.mdl` with its two frame groups:

```
$modelname flame2    // standing flame, no torch
$cd /raid/quake/id1/models/flame2
$origin 0 0 12
$base base
$skin skin
$framegroupstart
$frame flame1  0.1
$frame flame2  0.1
$frame flame3  0.1
$frame flame4  0.1
$frame flame5  0.1
$frame flame6  0.1
$framegroupend
$framegroupstart
$frame flameb1
$frame flameb2
...
$frame flameb11
$framegroupend
```

Monster `.qc` files start with the same kind of lines: qcc uses their `$frame` lines to number frames and skips `$cd`, `$origin`, `$base` and `$skin`.

## Sources

- [Unofficial Quake Spec §5 — Entity Alias Models][spec]
- id Software GPL engine sources ([Quake][quake]): `modelgen.h`, `model.c`, `r_alias.c`, `gl_model.c`, `gl_mesh.c`, `gl_rmain.c`, `gl_rmisc.c`, `gl_draw.c`, `cl_main.c`, `cl_parse.c`, `sv_main.c`, `pr_cmds.c`, `host_cmd.c`
- id Software GPL QuakeC v1.01 + qcc ([Quake-Tools][qtools])
- [Ironwail 0.8.2 sources][ironwail]: `gl_model.c`, `gl_mesh.c`, `r_alias.c`, `gl_texmgr.c`, `gl_rmain.c`, `gl_rmisc.c`, `gl_shaders.h`, `cl_main.c`, `cl_parse.c`, `sv_main.c`, `sv_phys.c`, `pr_cmds.c`, `host.c`
- Model, frame-group and palette headers read from `PAK0.PAK`/`PAK1.PAK` in id1
- [Valve Developer Community: MDL (Quake)][valve]; [Kaitai Struct: quake_mdl][kaitai]; [Quake Wiki: palette / colormap][pal]
- qME help: "Introduction", "Concepts", "Main Window" (File menu, skin and frame-tree panels, frame groups), "Model Property Editor", "Tutorial – Your First Model"
- Blender "Quake and Hexen II MDL import/export" addon, commit `8e791e9`: `__init__.py`, `export_mdl.py`, `import_mdl.py`, `mdl.py`, `constants.py`, `README.md`

[spec]: https://www.gamers.org/dEngine/quake/spec/quake-spec34/qkspec_5.htm
[modelgen]: https://github.com/id-Software/Quake/blob/master/WinQuake/modelgen.h
[modelc]: https://github.com/id-Software/Quake/blob/master/WinQuake/model.c
[ralias]: https://github.com/id-Software/Quake/blob/master/WinQuake/r_alias.c
[glmodel]: https://github.com/id-Software/Quake/blob/master/WinQuake/gl_model.c
[glrmain]: https://github.com/id-Software/Quake/blob/master/WinQuake/gl_rmain.c
[quake]: https://github.com/id-Software/Quake
[qtools]: https://github.com/id-Software/Quake-Tools
[ironwail]: https://github.com/andrei-drexler/ironwail
[valve]: https://developer.valvesoftware.com/wiki/MDL_(Quake)
[kaitai]: https://formats.kaitai.io/quake_mdl/
[pal]: https://quakewiki.org/wiki/Quake_palette