# Quake 1 MDL (IDPO, version 6) — file layout

The classic **Alias MDL (IDPO, version 6)** format from Quake (1996). Everything
verified against id Software's source ([modelgen.h][modelgen], [gl_model.c][glmodel])
and the [Unofficial Quake Spec][spec]. Key points:

- Everything is **little-endian**: `int32` and `float32`.
- **No offset table** — sections are strictly sequential; their sizes are computed
  from the header ([spec][spec]).
- Animation is **not skeletal** — it's per-frame vertex morphing; vertices are packed
  into 3 bytes + a normal index ([Valve Wiki][valve]).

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
| 0x04 | int | `version` | always **6** |
| 0x08 | float[3] | `scale` | scale factors for vertex unpacking |
| 0x14 | float[3] | `scale_origin` | translation (origin) for unpacking |
| 0x20 | float | `boundingradius` | bounding-sphere radius (culling) |
| 0x24 | float[3] | `eyeposition` | eye position (player camera) |
| 0x30 | int | `numskins` | number of skins (a group = 1 entry!) |
| 0x34 | int | `skinwidth` | skin width W (usually a multiple of 8) |
| 0x38 | int | `skinheight` | skin height H |
| 0x3C | int | `numverts` | vertices (same in every frame) |
| 0x40 | int | `numtris` | triangles |
| 0x44 | int | `numframes` | frame **entries** (a group = 1 entry!) |
| 0x48 | int | `synctype` | 0 = ST_SYNC, 1 = ST_RAND (random animation phase) |
| 0x4C | int | `flags` | EF_ROCKET=1, EF_GRENADE=2, EF_GIB=4, EF_ROTATE=8, EF_TRACER=16, EF_ZOMGIB=32, EF_TRACER2=64, EF_TRACER3=128 |
| 0x50 | float | `size` | rough size estimate (for the engine cache) |

The 0x54 size is confirmed by the [spec][spec]. Structs live in [modelgen.h][modelgen].

## 2. Skins (textures)

These are **not RGB** — they're arrays of indices into Quake's global palette
(`gfx/palette.lmp`, 256×RGB = 768 bytes; not stored in the file). The last 32 colors
(224–255) are fullbright (unaffected by lighting); rows 0–15 and 144–159 are remapped
by the engine to the player's shirt/pants colors ([Quake Wiki][pal]).

```
single skin:                  group (animated skin):
┌────────┬───────────────┐      ┌────────┬───────┬───────────┬─────────────────┐
│ int 0  │ W·H bytes     │      │ int 1  │ int n │ float[n]  │ n × (W·H bytes) │
│ (type) │ indices       │      │ (type) │       │ intervals │ images          │
└────────┴───────────────┘      └────────┴───────┴───────────┴─────────────────┘
```

By convention the skin is split into two halves: the left one for "front" triangles,
the right one for "back" triangles (shifted by W/2, mirrored) ([spec][spec]):

```
┌─────────────┬─────────────┐
│  front (s)  │ back (s+W/2)│   W×H
└─────────────┴─────────────┘
```

## 3. UV vertices — `stvert_t × numverts`

```c
typedef struct { int onseam;  // 0 or 0x20 (vertex on the seam)
                 int s, t; }  // pixel coordinates on the skin
```

Seam rule: if the triangle is a back face (`facesfront==0`) **and** the vertex is
`onseam`, then `s += skinwidth/2` ([spec][spec]). Normalization: `u=(s+0.5)/W`,
`v=(t+0.5)/H`. UVs are shared across all frames — animation never changes them.

## 4. Triangles — `dtriangle_t × numtris`

```c
typedef struct { int facesfront;   // 1 = front, 0 = back (for UVs)
                 int vertindex[3]; } // vertex indices
```

The same index addresses both the UV vertex and the vertex in **every** frame.
Topology is shared by the whole animation.

## 5. Frames (geometry + animation)

A pose vertex is `trivertx_t`, 4 bytes:

```
byte:     [0]   [1]   [2]   [3]
           x     y     z     lightnormalindex
position: pos[i] = v[i]·scale[i] + origin[i]   (from the header)
normal:   index 0..161 into a table of 162 precomputed normals (anorms.h)
```

The 162-normal table lives in the engine, not in the file ([Valve Wiki][valve]).
8-bit quantization produces the signature vertex "wobble" (vertex swimming)
([Valve Wiki][valve]).

Each entry starts with an `int type`, followed by a **different** layout (this is the
trickiest part, verified against `Mod_LoadAliasFrame/Group` in [gl_model.c][glmodel]):

```
SINGLE FRAME  (28 + 4·V bytes):
┌──────────┬─────────┬─────────┬─────────────┬──────────────────┐
│ int 0    │ bboxmin │ bboxmax │ char[16]    │ trivertx_t[V]    │
│ type     │ 4 B     │ 4 B     │ name        │ 4·V bytes        │
└──────────┴─────────┴─────────┴─────────────┴──────────────────┘

GROUP  (16 + 4·n + n·(24 + 4·V) bytes):
┌──────────┬───────────┬─────────┬─────────┬────────────┐
│ int ≠0   │ int n     │ bboxmin │ bboxmax │ float dt[n]│   ← the group
│ type     │ numframes │ 4 B     │ 4 B     │ intervals  │     has NO name
└──────────┴───────────┴─────────┴─────────┴────────────┘
 then n subframes, each WITHOUT a type field:
┌─────────┬─────────┬─────────────┬──────────────────┐
│ bboxmin │ bboxmax │ char[16]    │ trivertx_t[V]    │
│ 4 B     │ 4 B     │ name        │ 4·V bytes        │
└─────────┴─────────┴─────────────┴──────────────────┘
```

`bboxmin/bboxmax` are the packed min/max of the pose (same 4-byte format; the normal
index is unused). Frame names follow QuakeC: `run1`, `death2`, `attack5`…

**How it plays:** the engine picks a pose by time (`time / interval`, usually
interval=0.1 → 10 fps) and morphs vertices between neighboring poses — the software
renderer and modern ports interpolate, original GLQuake switched discretely.
No bones, only vertex positions ([spec][spec]).

## Gotchas

1. `numframes`/`numskins` in the header count **entries**, and a group is one entry;
   the real number of poses = sum over entries.
2. In a frame group, `type` is just a flag (≠0); the count is a **separate** int;
   subframes have no `type` of their own. Some third-party specs (e.g.
   [Kaitai][kaitai]) describe this part inaccurately — the reference is `modelgen.h`
   plus the engine loader.
3. The original engine reads only the **first** interval of a group and applies it
   to all subframes.
4. There's no palette in the file; skin index 255 is treated as transparent (for
   fence textures), and 255 in `lightnormalindex` is a bug in old modelers ([spec][spec]).
5. Don't confuse it with MD2 (Quake 2: per-frame scale/origin, external PCX skins) or
   with Half-Life/Source MDL — those use skeletal animation ([Valve Wiki][valve]).

## Sources

- [Unofficial Quake Spec §5 — Entity Alias Models][spec]
- [id Software: modelgen.h][modelgen], [gl_model.c][glmodel]
- [Valve Developer Community: MDL (Quake)][valve]
- [Kaitai Struct: quake_mdl][kaitai]
- [Quake Wiki: palette / colormap][pal]

[spec]: https://www.gamers.org/dEngine/quake/spec/quake-spec34/qkspec_5.htm
[modelgen]: https://github.com/id-Software/Quake/blob/master/WinQuake/modelgen.h
[glmodel]: https://github.com/id-Software/Quake/blob/master/WinQuake/gl_model.c
[valve]: https://developer.valvesoftware.com/wiki/MDL_(Quake)
[kaitai]: https://formats.kaitai.io/quake_mdl/
[pal]: https://quakewiki.org/wiki/Quake_palette
