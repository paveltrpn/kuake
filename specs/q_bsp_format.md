# Quake 1 BSP (version 29) — quick layout

Quake's map/brush-model format (1996), aka **BSP29**. Unlike MDL, there **is an offset
table**: the file = a header directory + 15 "lumps" stored in any order. All
little-endian. Reference: [bspfile.h][bspfile] and the loader [gl_model.c][glmodel].

- **No magic**: the first number in the file is `version = 29` (0x1D).
  (Quake 2 already uses "IBSP", v38.)
- Geometry is not triangles but **convex polygons (faces)** + a BSP tree for
  sorting/culling, PVS for visibility, and clipnodes for collision.

## Header — 124 bytes

```
0x00 ┌───────────────────────────────────────────────┐
     │ int version = 29                              │
     │ lump_t lumps[15]   (8 bytes each)             │
     │   each: int fileofs | int filelen             │
0x7C ├───────────────────────────────────────────────┤
     │ ... lump data (in any order) ...              │
     └───────────────────────────────────────────────┘
```

## The 15 lumps

| # | name | record | contents |
|---|---|---|---|
| 0 | ENTITIES | text | ASCII blocks `{ "classname" "worldspawn" ... }` |
| 1 | PLANES | 20 B | `normal[3], dist, type` — splitting planes |
| 2 | TEXTURES | miptex | textures: name, W×H, 4 mip levels (8-bit palette indices) |
| 3 | VERTEXES | 12 B | `float point[3]` |
| 4 | VISIBILITY | RLE | PVS — per-leaf visibility bitmasks |
| 5 | NODES | 24 B | BSP tree nodes (render + hull 0) |
| 6 | TEXINFO | 40 B | `vecs[2][4], miptex, flags` — UV projection |
| 7 | FACES | 20 B | polygons: plane, edges, texinfo, lightmap |
| 8 | LIGHTING | bytes | 8-bit lightmap samples (1 luxel per 16 units) |
| 9 | CLIPNODES | 8 B | collision hull nodes |
| 10 | LEAFS | 28 B | leaves: contents, visofs, bbox, ambient |
| 11 | MARKSURFACES | 2 B | `ushort` — face indices for a leaf |
| 12 | EDGES | 4 B | `ushort v[2]` — vertex pairs |
| 13 | SURFEDGES | 4 B | `int` — edge indices (sign = winding direction) |
| 14 | MODELS | 64 B | submodels (`*1..*N`): doors, platforms, triggers |

## Key structures

```c
dnode_t  { int planenum; short children[2]; short mins[3],maxs[3];
           ushort firstface, numfaces; }              // 24 B
dleaf_t  { int contents, visofs; short mins[3],maxs[3];
           ushort firstmarksurface, nummarksurfaces;
           byte ambient_level[4]; }                   // 28 B
dface_t  { short planenum, side; int firstedge; short numedges, texinfo;
           byte styles[4]; int lightofs; }            // 20 B
dmodel_t { float mins[3],maxs[3],origin[3];
           int headnode[4]; int visleafs, firstface, numfaces; } // 64 B
```

- **children[2]**: `>=0` → node index; `<0` → leaf number `-(child+1)`.
  Leaf 0 is the shared "solid" leaf. In clipnodes a negative child is the contents directly.
- **contents**: EMPTY=-1, SOLID=-2, WATER=-3, SLIME=-4, LAVA=-5, SKY=-6, …
- **headnode[4]**: [0] = render tree, [1..3] = three collision hulls
  (point / player 32×32×56 / shambler 64×64×88). `MAX_MAP_HULLS = 4`.

## How it works

```
camera → BSP tree leaf → PVS (visibility) → marksurfaces → faces
face → surfedges → edges → vertexes   (polygon)
UV   → texinfo.vecs                    (s = dot(pos,vec)+offset)
light → lighting[lightofs] + styles    (animated lighting)
collision → clipnodes of the proper hull
```

- **PVS**: for each leaf — a bitset of "which leaves are potentially visible",
  RLE-compressed (a 0 byte + a count of zeros). `visofs = -1` → no data.
- **Textures**: name prefixes define behavior — `sky*` (sky, 2 layers),
  `*` prefix (water/turb, warp), `+0..+9`/`+a..` (animated). `TEX_SPECIAL` flag.
- **Models**: `models[0]` = worldspawn; `*1..*N` — moving brush objects referenced
  from the text entities lump (`"model" "*3"`).

## Notes and limits

- Indices are mostly 16-bit → limits: 32767 planes/nodes/clipnodes, 65535 verts/faces,
  8192 leaves, 256 models. The **BSP2 / 2PSB** extensions raise the limits (32-bit
  indices) for large maps.
- Q1 lightmaps are 8-bit grayscale; Q2 uses RGB, a different lump set, and "IBSP" magic.
- Don't confuse it with Quake 2/3, GoldSrc/Source BSP — all have different versions
  and layouts.

## Sources

- [id Software: bspfile.h][bspfile] (structs, lump indices, limits)
- [id Software: gl_model.c][glmodel] (Mod_LoadBrushModel loading)

[bspfile]: https://github.com/id-Software/Quake/blob/master/WinQuake/bspfile.h
[glmodel]: https://github.com/id-Software/Quake/blob/master/WinQuake/gl_model.c
