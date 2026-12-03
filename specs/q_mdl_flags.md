# Quake 1 model flags (MDL `flags`) — EF_* bits & engine behavior

Every `.mdl` file header has a `flags` field. Each bit tells the client to do something extra every time it draws an entity with that model: leave a particle trail, add a light, or spin it. **Flags belong to the model file, not the entity** — every entity using the model gets them. Verified against id Software's GPL sources ([model.h][modelh], [gl_model.h][glmodelh], [cl_main.c][clmain], [cl_parse.c][clparse], [r_part.c][rpart]) and Ironwail 0.8.2 sources ([Ironwail][ironwail]). Key points:

- One little-endian `int32` at **offset 76 (0x4C)** of the 84-byte MDL header.
- Purely **client-side**: the server never sends flags; each client reads them from its own copy of the model, so all players see the same trail.
- **QuakeC cannot read, set or clear them** — and they are not the entity's `.effects` field.
- The id engines use bits 0–7. Ironwail also honors **bit 14** (`MF_HOLEY`) and uses bits 8–10 for internal purposes.
- Only `.mdl` files have this field — not sprites, not brush models.

## 1. The flags

| Flag | Value | Effect | id1 models with this flag |
|---|---|---|---|
| `EF_ROCKET` | 1 | Fire-and-smoke trail plus a dynamic light | `missile.mdl`, `lavaball.mdl` |
| `EF_GRENADE` | 2 | Gray smoke trail | `grenade.mdl` |
| `EF_GIB` | 4 | Falling blood trail | `gib1.mdl`, `gib2.mdl`, `gib3.mdl` and all heads: `h_demon`, `h_dog`, `h_guard`, `h_hellkn`, `h_knight`, `h_mega`, `h_ogre`, `h_player`, `h_shal`, `h_shams`, `h_wizard`, `h_zombie` |
| `EF_ROTATE` | 8 | Spins around the vertical axis | `armor`, `backpack`, the six keys (`w_`/`m_`/`b_` × `g_key`/`s_key`), the four runes (`end1`–`end4`), pickup weapons (`g_shot`, `g_nail`, `g_nail2`, `g_rock`, `g_rock2`, `g_light`), `quaddama`, `invisibl`, `invulner`, `suit` |
| `EF_TRACER` | 16 | Green-yellow split trail | `w_spike.mdl` (Scrag) |
| `EF_ZOMGIB` | 32 | Thinner blood trail | `zom_gib.mdl` |
| `EF_TRACER2` | 64 | Orange split trail | `k_spike.mdl` (Death Knight) |
| `EF_TRACER3` | 128 | Purple trail | `v_spike.mdl` (Vore) |

Names and values come from `model.h` and `gl_model.h` in the id engine; Ironwail uses the same. The model list was obtained by reading the headers of every `.mdl` in id1's `PAK0.PAK` and `PAK1.PAK`. **All other id1 models have flags = 0.** All files live in `progs/`.

Health kits and ammo boxes are **brush models** (`maps/b_*.bsp`), not `.mdl` files. They have no flags and do not rotate.

## 2. Set in the model tool, not in QuakeC

Flags are part of the `.mdl` file. You set them in the program that saves the model, and they travel with it.

- **qME (Quake Model Editor).** Open the Model Properties Editor; the "Flags" section has a checkbox per flag, e.g. "Rocket Smoke Trail" for `EF_ROCKET`. qME's own tutorial gives the rocket its trail exactly this way.
- **Blender.** Two addons, both forks of QuakeForge's MDL addon, put the flags in the object properties:
  - **[MDL import/export by robrohan][robrohan].** The "MDL Properties" panel has a *Rotate* checkbox (`EF_ROTATE`) and an *Effects* list with a single trail: None, Rocket, Grenade, Gib, Tracer, Zombie Gib, Tracer 2 or Tracer 3 — the engine draws only one trail anyway. The exporter writes them into the header and the importer reads them back, so you can open an id1 model and inspect its flags.
  - **[Quake and Hexen II MDL import/export by victorfeitosa][victorfeitosa].** The "Quake MDL" panel has a checkbox for each flag from `EF_ROCKET` to `EF_TRACER3`, plus a "Hexen II effects" group where `EF_HOLEY` = 16384 — the same bit Ironwail reads as `MF_HOLEY` (see [§6](#6-ironwail-extensions)). The importer fills the checkboxes. **But in the current version (commit `8e791e9`), exporting with any flag checked fails with a Python error**: the exporter looks the flags up under the wrong name (`parse_effects`). Until that is fixed, export with the flags unchecked and set them in another program.
- **Any other program or script.** The flags are a single int at byte 76 of the header.

id's own model tool, **modelgen**, took flags from a `$flags` line in its script. In QuakeC v1.01 these scripts still live in `models.qc`, e.g. `$flags 1 // EF_ROCKET` for the rocket. qcc skips these lines, and `models.qc` is not in `progs.src`. Nobody builds models this way anymore, but the scripts show which flags id gave each model.

### What this means for QuakeC

- QuakeC **cannot read, set or clear** model flags. To give an entity a trail, give it a model that has the flag; to remove the trail, change its model.
- The server never sends flags. Every client reads them from its own copy of the model, so all players see the same trail.
- Two copies of a model with different flags require **two files**, e.g. `missile.mdl` and `missile_notrail.mdl`.

## 3. This is not `.effects`

`.effects` is an **entity field** set by QuakeC; model flags live in the **model file**. They are different bitfields, but several bits share the same values:

| Value | Model flag | `.effects` bit |
|---|---|---|
| 1 | `EF_ROCKET` | `EF_BRIGHTFIELD` |
| 2 | `EF_GRENADE` | `EF_MUZZLEFLASH` |
| 4 | `EF_GIB` | `EF_BRIGHTLIGHT` |
| 8 | `EF_ROTATE` | `EF_DIMLIGHT` |

In the engine sources both sets use the `EF_` prefix; `models.qc` uses the model-flag names in comments, e.g. `// EF_ROCKET`.

`defs.qc` defines only the `.effects` names: `self.effects = EF_ROCKET` does not compile with the original `defs.qc`, and `self.effects = 1` gives a particle field, not a rocket trail.

An entity can have both at once: the Enforcer's laser uses `laser.mdl` (no flags) and gets its glow from `.effects = EF_DIMLIGHT`.

## 4. What the client does

Every client frame, before drawing, the client walks all dynamic entities and checks their model's flags (`CL_RelinkEntities`).

### Rotation — `EF_ROTATE`

- Sets the entity's yaw to `anglemod(100 * cl.time)` — **100° per second of client time**. The yaw from the server is discarded; pitch and roll are kept.
- The angle is computed once per frame, so **all rotating entities share it** — every item on the map faces the same way.
- Works together with any trail flag.
- The header comment for `EF_TRACER2` says "orange split trail + rotate". **The code does not rotate it.**

### Trails

Each trail is a line of particles from where the entity was last frame to where it is now. **Only one trail is drawn.** If a model has several trail bits, the client takes the first match in this order:

`EF_GIB` → `EF_ZOMGIB` → `EF_TRACER` → `EF_TRACER2` → `EF_ROCKET` → `EF_GRENADE` → `EF_TRACER3`

| Flag | Particles | Colors (palette indices) | Lifetime | Motion |
|---|---|---|---|---|
| `EF_ROCKET` | 1 per 3 units of path, up to 3 units off the path | 109, 107 (yellow, orange), then grays 6, 5, 4, 3 | up to ~1.2 s | drifts upward |
| `EF_GRENADE` | 1 per 3 units, up to 3 units off the path | grays 6, 5, 4, 3 | up to ~0.8 s | drifts upward |
| `EF_GIB` | 1 per 3 units, up to 3 units off the path | 67–70 (dark red) | 2 s | falls |
| `EF_ZOMGIB` | 1 per 6 units, up to 3 units off the path | 67–70 (dark red) | 2 s | falls |
| `EF_TRACER` | 1 per 3 units, on the path | 52 and 60 (green-yellow), alternating every 4 particles | 0.5 s | sideways up to 30 units/s, alternating left/right |
| `EF_TRACER2` | 1 per 3 units, on the path | 230 and 238 (orange), alternating every 4 particles | 0.5 s | sideways up to 30 units/s, alternating left/right |
| `EF_TRACER3` | 1 per 3 units, up to 8 units off the path | 152–155 (dark purple) | 0.3 s | stays in place |

Details (all from `R_RocketTrail` / `R_DrawParticles` in `r_part.c`):

- Particles are placed **1 unit apart starting at the old position**, but the length counter drops by 3 (6 for `EF_ZOMGIB`) per particle — so each frame's particles cover only the **first third** of the distance traveled (the first sixth for `EF_ZOMGIB`). At normal framerates no gaps are visible.
- Rocket and grenade trails use the **same particle type**: each particle walks a color ramp toward dark gray at **5 steps per second** and vanishes at the end. The rocket starts at a random step 0–3, the grenade at 2–5 — so the grenade trail is smoke only.
- Rising and falling particles accelerate at `sv_gravity × 0.05` — 40 units/s² at the default gravity of 800.
- Tracer particles move sideways, perpendicular to the path, so the trail spreads into two lines — hence "split trail".
- The tracer color counter is a single static shared by **all** tracers, so the color bands depend on every tracer in view.
- `EF_ROCKET` also adds a **white dynamic light of radius 200** at the entity origin, refreshed every frame. No other flag adds light.

## 5. Where flags don't apply

- **Static entities.** Entities created with `makestatic` are drawn but never pass through this check. A rotating item made static stops rotating; a model with a trail flag leaves no trail.
- **The weapon in hand.** The viewweapon model is drawn separately and never gets trails or rotation.
- **Sprites and brush models.** The field exists only in `.mdl` files.

## 6. Ironwail extensions

Ironwail 0.8.2 keeps **bits 0–7 and bit 14** of the file's `flags`; all other bits are cleared when the model loads.

### `MF_HOLEY` — 16384 (bit 14)

Makes palette color 255 in skins transparent — the same thing `{` textures do for walls. In the sources the flag is credited to MarkV and QuakeSpasm-Spiked.

- Pixels of color 255 get alpha 0; the shader discards pixels with alpha below roughly two thirds, so the holes are cut crisply. There is no partial transparency.
- A skin with no color-255 pixels at all loads as an ordinary opaque skin.
- Holey models are drawn in a separate alpha-test batch.
- Fullbright pixels on holey skins still glow.
- The id engines **ignore bit 14**: they draw color 255 as an ordinary solid color (RGB 159 91 83).

### Internal bits 8–10

Ironwail also uses bits 8–10 internally. They are never taken from the file — the loader clears them:

| Internal flag | Value | When set |
|---|---|---|
| `MOD_NOLERP` | 256 | The model is in the `r_nolerp_list` cvar. Its frames are not blended at `r_lerpmodels 1` |
| `MOD_NOSHADOW` | 512 | The model is in the `r_noshadow_list` cvar. Ironwail 0.8.2 draws no model shadows, so this has no effect |
| `MOD_FBRIGHTHACK` | 1024 | The model is `progs/flame.mdl`, `progs/flame2.mdl` or `progs/boss.mdl`. With `gl_overbright_models 0` and `gl_fullbrights 1` it is drawn at full brightness |

### Trails in Ironwail

Ironwail trails use the same particles, colors and order as the id engines, with two changes:

- A trail is emitted at most **72 times per second per entity**, so it looks the same at any framerate.
- When an entity teleports or spawns, its trail **restarts from the new position** instead of drawing a line across the whole map.

## 7. Gotchas

1. Flags are **per-file, not per-entity**; QuakeC can't touch them. Two flag variants of one model = two files.
2. They are **not `.effects`** — different fields with overlapping values. `EF_ROCKET` is undefined in `defs.qc`, and `self.effects = 1` is a particle field, not a rocket trail.
3. Only **one** trail is drawn; priority order: GIB, ZOMGIB, TRACER, TRACER2, ROCKET, GRENADE, TRACER3.
4. `EF_TRACER2`'s "orange split trail + rotate" comment is wrong — the code never rotates it.
5. `EF_ROTATE` overrides the server's yaw with a **shared global angle** (100°/s of client time); pitch and roll survive.
6. Static entities and the viewweapon are exempt from all flag effects.
7. Only `EF_ROCKET` adds light (white, radius 200).
8. Bit 14 (`MF_HOLEY`) works only in Ironwail and the QSS family; id engines draw color 255 opaque (RGB 159 91 83).
9. The victorfeitosa Blender exporter crashes on export with any flag checked (commit `8e791e9`) — export unchecked and set flags elsewhere.
10. Trail quirks: particles cover only the first third of each frame's path (first sixth for zomgib); tracer color bands are global state shared by all tracers in view.

## Sources

- id Software GPL engine sources ([Quake][quake]): `modelgen.h`, `model.h`, `gl_model.h`, `cl_main.c`, `cl_parse.c`, `r_part.c`, `gl_draw.c`
- id Software GPL QuakeC v1.01 (`models.qc`, `defs.qc`, `enforcer.qc`) and qcc in [Quake-Tools][qtools]
- [Ironwail 0.8.2 sources][ironwail]: `gl_model.h`, `gl_model.c`, `r_alias.c`, `gl_texmgr.c`, `gl_shaders.h`, `gl_rmain.c`, `cl_main.c`, `r_part.c`
- Model headers read from `PAK0.PAK` and `PAK1.PAK` in id1
- qME help: "Tutorial – Your First Model" (Model Properties Editor and its Flags checkboxes)
- Blender addons: [MDL import/export by robrohan][robrohan] at commit `a0417f7` (`__init__.py`: "MDL Properties" panel; `export_mdl.py`, `mdl.py`: how flags are written) and [Quake and Hexen II MDL import/export by victorfeitosa][victorfeitosa] at commit `8e791e9` (`__init__.py`: "Quake MDL" panel; `constants.py`: flag values; `export_mdl.py`: `parse_effects`)

[modelh]: https://github.com/id-Software/Quake/blob/master/WinQuake/model.h
[glmodelh]: https://github.com/id-Software/Quake/blob/master/WinQuake/gl_model.h
[clmain]: https://github.com/id-Software/Quake/blob/master/WinQuake/cl_main.c
[clparse]: https://github.com/id-Software/Quake/blob/master/WinQuake/cl_parse.c
[rpart]: https://github.com/id-Software/Quake/blob/master/WinQuake/r_part.c
[quake]: https://github.com/id-Software/Quake
[qtools]: https://github.com/id-Software/Quake-Tools
[ironwail]: https://github.com/andrei-drexler/ironwail
[robrohan]: https://github.com/robrohan/blender_ie_quake_mdl
[victorfeitosa]: https://github.com/victorfeitosa/quake-hexen2-mdl-export-import
