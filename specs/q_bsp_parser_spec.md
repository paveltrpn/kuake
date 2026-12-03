# Quake 1 BSP Parser — Design Specification

**Module:** `quake.bsp` (single named module, C++20)
**Format:** Quake BSP version 29 ("BSP29"), little-endian
**Status:** Draft 2 — refined from Draft 1
**Audience:** Implementers of the parser, and consumers (renderers, collision
servers, map tooling) who need to understand what the API guarantees.

> **How to read this document.** Sections 1–3 are prose: what the format is,
> what we are building, and why it is shaped this way. Sections 4–6 are the
> normative API: the code shown defines the public surface; function bodies
> marked *illustrative* show the required behavior, not the only permitted
> implementation. Sections 7–13 cover usage, errors, testing, performance, and
> future work. If you only want to *use* the library, read §1, §6.1, and §7.

---

## Table of contents

1. [Overview, goals, non-goals](#1-overview-goals-non-goals)
2. [The BSP29 format — a human-readable primer](#2-the-bsp29-format--a-human-readable-primer)
3. [Architecture — one module, four units](#3-architecture--one-module-four-units)
4. [Types partition — `quake.bsp:types`](#4-types-partition--quakebsptypes)
5. [Parsing & validation — `quake.bsp:parse` and `quake.bsp:detail`](#5-parsing--validation--quakebspparse-and-quakebspdetail)
6. [The `Bsp` class — primary module interface](#6-the-bsp-class--primary-module-interface)
7. [Usage examples](#7-usage-examples)
8. [Error catalog](#8-error-catalog)
9. [Testing & conformance plan](#9-testing--conformance-plan)
10. [Performance notes](#10-performance-notes)
11. [Portability notes](#11-portability-notes)
12. [Future extensions](#12-future-extensions)
13. [Design FAQ](#13-design-faq)
- [Appendix A: Glossary](#appendix-a-glossary)
- [Appendix B: Changes from Draft 1](#appendix-b-changes-from-draft-1)
- [References](#references)

---

## 1. Overview, goals, non-goals

### 1.1 What this library is

A small, dependency-free C++20 library that takes a Quake 1 `.bsp` file as a
blob of bytes and hands back **typed, bounds-checked, zero-copy views** of its
contents. It is the "blob in, typed views out" boundary that a renderer, a
dedicated server, a map inspector, or a conversion tool can build on. It does
not render, simulate, or modify anything.

Quake's BSP format is unusually friendly to this approach: every geometry lump
is a flat array of fixed-size, trivially-copyable records, and all
cross-references are integer indices. That means we can validate the whole file
once, up front, and then expose `std::span` views that are as cheap to pass
around as a pointer and a length — no per-record copying, no per-lump
allocation.

### 1.2 Goals

1. **One module.** The entire library is the single named module `quake.bsp`,
   internally divided into *module partitions*. Consumers write exactly one
   import: `import quake.bsp;`. There are no submodules, no second named
   module, no header files to install.
2. **Zero-copy where possible.** `Bsp` owns the byte blob; lumps are spans over
   it. Parsing performs no heap allocation on the success path (error messages
   excepted).
3. **Safe by default.** Every lump is bounds-checked structurally, and by
   default every cross-reference (face → surfedge → edge → vertex, node → leaf,
   etc.) is validated semantically before any view escapes. A malformed file
   produces one `ParseError` with a precise message — never undefined behavior,
   never a half-parsed object.
4. **Index-preserving.** Quake's indices are kept exactly as stored, because
   consumers (PVS walkers, collision code, editors) need them. Convenience
   helpers are layered on top, never replacing the raw data.
5. **Honest portability.** No `#pragma pack`, no unaligned reads, no silent
   endianness assumptions. Layout is guaranteed by `static_assert`; the
   little-endian requirement is checked and reported, not assumed.

### 1.3 Non-goals (v1)

- Rendering, lightmap atlas building, entity/game logic.
- Writing BSP files (read-only parser).
- BSP2 / 2PSB extended-limits formats, Half-Life (v30), Quake 2 (v38). These are
  detected and rejected with a clear message; see §12.
- Big-endian host support (detected and rejected in v1; a decode path is
  planned, §11).

---

## 2. The BSP29 format — a human-readable primer

This section explains the format itself, independent of our API. It is here so
that the validation rules in §5 and the helper semantics in §6 are
*understandable*, not just implementable. The authoritative source is id
Software's `bspfile.h` ([ref][ref-bspfile]); the classic "Unofficial Quake
Specs" provide the narrative descriptions ([ref][ref-qspec]).

### 2.1 What a BSP file is

BSP stands for *Binary Space Partitioning*. Quake's map compiler (`qbsp`)
recursively slices the world with planes until every remaining region is a
convex cell. The result is a tree: internal **nodes** are splitting planes,
**leaves** are the convex cells you can actually stand in. Two more tools then
annotate the tree: `vis` computes, for each leaf, which other leaves could
possibly be seen from it (the *Potentially Visible Set*, PVS), and `light`
bakes static lighting into *lightmaps* ([ref][ref-quakewiki]).

The file stores all of this as a **header** followed by 15 independent data
blocks called **lumps**. The header is a fixed-size directory telling you where
each lump lives and how big it is. Lumps may appear in any order in the file,
may be empty, and are referenced only through the directory — which is exactly
why a parser can be a thin, checked layer over the raw bytes.

### 2.2 File anatomy

```
┌──────────────────────────────┐ offset 0
│ version : int32 (= 29)       │ 4 bytes
├──────────────────────────────┤ offset 4
│ lump directory: 15 entries   │ 15 × 8 = 120 bytes
│   each = { offset:int32,     │
│            length:int32 }    │
├──────────────────────────────┤ offset 124
│ lump data, any order,        │
│ possibly padded/aligned      │
└──────────────────────────────┘
```

The header is exactly **124 bytes**. All offsets are absolute from the start of
the file; lengths are in bytes. A length of 0 means "lump not present"
(perfectly legal — e.g., a map compiled without `vis` has an empty visibility
lump). Offsets and lengths must never be negative.

### 2.3 The 15 lumps

| # | Lump | Element | Elem. size | What it holds |
|---|------|---------|-----------|---------------|
| 0 | Entities | char | — | ASCII text: entity key/value blocks (§2.11) |
| 1 | Planes | `Plane` | 20 B | Splitting/support planes: normal, distance, axis hint |
| 2 | Textures | miptex directory | var. | Embedded paletted textures with 4 mip levels (§2.8) |
| 3 | Vertices | `Vec3` | 12 B | World-space positions (floats, usually integral values) |
| 4 | Visibility | RLE bytes | — | Compressed PVS bitsets, one per leaf (§2.10) |
| 5 | Nodes | `Node` | 24 B | Render BSP tree: plane + two children + face range |
| 6 | TexInfo | `TexInfo` | 40 B | Texture projection: S/T vectors + shifts, miptex index |
| 7 | Faces | `Face` | 20 B | Convex polygons: plane, edge range, texinfo, lighting |
| 8 | Lightmaps | bytes | 1 B/sample | Baked brightness samples (§2.9) |
| 9 | ClipNodes | `ClipNode` | 8 B | Collision hull trees: plane + two children |
| 10 | Leaves | `Leaf` | 28 B | Convex cells: contents, PVS offset, marksurface range |
| 11 | MarkSurfaces | `uint16` | 2 B | Face indices, listed per leaf |
| 12 | Edges | `Edge` | 4 B | Vertex-index pairs (shared between faces) |
| 13 | SurfEdges | `int32` | 4 B | Signed edge indices, listed per face |
| 14 | Models | `Model` | 64 B | World + brush models: hull roots, face ranges (§2.6) |

### 2.4 Coordinates and planes

Quake is **Z-up**; one unit is roughly an inch (the player is 32×32×56 units).
A plane is stored as a unit normal `n`, a distance `d`, and a small integer
`type`. The plane equation is:

```
side(p) = dot(n, p) − d      →  positive = front, negative = back
```

`type` is a precomputed hint for fast dot products: 0/1/2 mean the normal is
exactly axial (X/Y/Z), 3/4/5 mean "mostly X/Y/Z". Because node/leaf bounding
boxes are stored as 16-bit shorts (rounded outward to multiples of 16), world
coordinates must stay within roughly ±32700 units ([ref][ref-qspec]).

### 2.5 The BSP tree: nodes, leaves, and the child-encoding trick

A `Node` stores a plane index and two children. **`children[0]` is the front
(positive) side, `children[1]` the back.** Children are 16-bit signed, and the
sign is a tag:

- `child >= 0` → index into the **nodes** array (keep descending).
- `child < 0` → the child is a **leaf**, at index `-(child + 1)` (equivalently
  `~child`). So `-1` means leaf 0.

**Leaf 0 is a dummy**: it is always solid, contains no faces, and exists so
that "the void behind the world" has somewhere to point. Real leaves start at
index 1. Each leaf carries a `contents` value describing what it's like to be
inside it:

| Value | Meaning | Value | Meaning |
|---|---|---|---|
| −1 | Empty (walkable) | −8 | Clip (invisible wall) |
| −2 | Solid | −9…−12 | Water current, direction 0°/90°/180°/270° |
| −3 | Water | −13 | Current up |
| −4 | Slime | −14 | Current down |
| −5 | Lava | −7 | Origin (removed at compile time) |
| −6 | Sky | | |

`ClipNode`s (the collision trees) use the same sign trick but with a different
meaning: a negative child **is the contents value itself** (−1 outside, −2
solid), not a leaf index. Mixing these two conventions up is the single most
common BSP-parser bug, which is why our API exposes distinct decode helpers
(§4).

### 2.6 Models and hulls

`models[0]` is the whole world ("worldspawn"). Every other model is a *brush
model* — a door, platform, or button that moves as a unit. Entities reference
them by writing `"model" "*N"` in the entity text.

Each `Model` has **four head-node slots**:

- `headnode[0]` — root of the **render** tree (indexes into `nodes`).
- `headnode[1]` — collision hull expanded for a 16×16×16 box.
- `headnode[2]` — collision hull expanded for the 32×32×56 player box. Both
  index into `clipnodes`.
- `headnode[3]` — reserved; vanilla `qbsp` leaves it unused.

The hulls are the same shape "inflated" by the moving object's size, so
collision reduces to a point query against the right tree.

Two fields deserve emphasis because Draft 1 got them wrong:

- **`visleafs` is a count, not an offset** — the number of non-solid leaves in
  this model, used to size decompressed PVS buffers. It is *not* a pointer into
  the visibility lump (id's comment: "not including the solid leaf 0").
- The face range is stored **`firstface` then `numfaces`**, in that order, and
  the faces of a model are contiguous.

### 2.7 The geometry chain: faces → surfedges → edges → vertices

Faces are convex polygons, but they don't store vertices directly. The
indirection exists because adjacent faces *share* edges, and each edge must be
walkable in both directions:

```
Face.first_edge / num_edges
        │  index into
        ▼
   SurfEdges[i] : int32          sign = direction
        │  |value| indexes
        ▼
   Edges[e].v[2] : uint16        two vertex indices
        │
        ▼
   Vertices[v] : Vec3            world position
```

For each surfedge `se` of a face: if `se >= 0`, walk edge `se` from `v[0]` to
`v[1]`; if `se < 0`, walk edge `-se` from `v[1]` to `v[0]`. Taking the *start*
vertex of each directed edge yields the polygon in winding order. (Edge 0 is
never used, precisely so that 0 and −0 can't collide.)

A face's `plane` + `side` give its support plane; `side == 1` means the stored
normal is flipped for this face (used for lighting and backface culling — it
does not change vertex order). `texinfo` selects the texture projection (§2.8).

**MarkSurfaces** are a parallel, leaf-oriented path to the same faces: each
leaf lists a range of `uint16` face indices ("faces you might see from this
cell"). Nodes reference faces directly by range; leaves go through
marksurfaces because a leaf's faces are *not* contiguous.

### 2.8 Textures: TexInfo and the miptex lump

**TexInfo** defines how a texture is projected onto a face. The on-disk layout
is `float vecs[2][4]` — two four-float rows, where each row is *(x, y, z,
shift)*. The shift is interleaved with its vector, **not** grouped after both
vectors (Draft 1 had this wrong). Texture coordinates for a world point `p`:

```
s = dot(p, vecs[0].xyz) + vecs[0][3]
t = dot(p, vecs[1].xyz) + vecs[1][3]
```

`miptex` indexes the texture directory; `flags` bit 0 (`TEX_SPECIAL`) marks
sky/slime surfaces that get no lightmap and no 16-unit subdivision.

The **textures lump** is a mini-file of its own:

```
int32  nummiptex
int32  dataofs[nummiptex]     ← offsets relative to LUMP START; −1 = slot empty
  each present slot:
    char     name[16]         ← NOT guaranteed NUL-terminated
    uint32   width, height
    uint32   offsets[4]       ← relative to THIS TEXTURE's start; 0 = mip absent
    byte     mip0[w*h]        ← palette indices
    byte     mip1[w*h/4]
    byte     mip2[w*h/16]
    byte     mip3[w*h/64]
    uint16   palette_count    ← 256
    byte     palette[256*3]   ← RGB
```

Texture *names* carry engine semantics: `*water` warps like liquid, `sky…`
scrolls as sky, `+0…+9` are animation frames of the following name (with `a…j`
alternate sequences toggled by triggers in practice); many engines also treat
`{…` as masked/alpha-tested. The parser preserves names verbatim; interpreting
them is the renderer's job.

### 2.9 Lightmaps

Lightmaps are grids of single-byte brightness samples (0 = dark, 255 = bright),
one sample per **16×16 world-unit "luxel"**. A face's lightmap dimensions come
from its texture-space bounding box (computed with the TexInfo formulas above),
snapped to the 16-unit grid — exact rounding differs slightly between engines,
so the parser only needs the offset, not the dimensions.

- `Face.light_offset` is a **byte offset** into the lightmaps lump; **−1 means
  no lightmap** (sky, water, specials).
- `Face.styles[4]` lists up to four lightstyle indices (flicker/pulse
  patterns), terminated by 255. Each active style contributes one `w × h`
  block, stored **consecutively** starting at `light_offset`. A renderer sums
  `sample × style_intensity(time)` across styles.

### 2.10 Visibility (PVS)

Each leaf's `vis_offset` points into the visibility lump (**−1 = no info →
treat everything as visible**, which is also the correct fallback when the
whole lump is empty). The data is a run-length-encoded bitset. The decompressed
size is `rows = (numleaves + 7) / 8` bytes, and **bit *i* corresponds to leaf
*i + 1*** — leaf 0 is never visible, so it gets no bit ([ref][ref-qspec]).

The RLE scheme is byte-oriented:

- A **nonzero** byte is copied literally (8 visibility bits).
- A **zero** byte is followed by a count byte: emit that many **zero bytes**
  (i.e., skip `8 × count` leaves).

**Worked example.** 17 leaves → `rows = 3`. Suppose leaves {1, 3, 17} are
visible. Bits 0, 2, 16 are set → decompressed bytes `05 00 01`. Encoded:
`05 00 01 01` (literal `05`; zero-run of 1 byte; literal `01`). A decoder must
bounds-check both the input stream and the run length against `rows` — a
corrupt count can otherwise write past the output buffer.

### 2.11 Entities

The entities lump is plain ASCII (usually NUL-padded at the end):
brace-delimited blocks of quoted key/value pairs. Entity 0 is always
`worldspawn`. Brush entities point at models with `"model" "*N"`:

```
{ "classname" "worldspawn" "wad" "quake.wad" "message" "Introduction" }
{ "classname" "func_door" "model" "*1" "speed" "100" }
{ "classname" "info_player_start" "origin" "480 256 24" "angle" "90" }
```

v1 exposes this as a `string_view` (trailing NULs stripped). A key/value
tokenizer is a planned extension (§12).

### 2.12 Cross-reference map (what validation must cover)

```
entities ──"model" "*N"──► models[N]
models ──headnode[0]────► nodes ──children──► nodes / leaves
models ──headnode[1..3]─► clipnodes ──children──► clipnodes / contents
models ──first/numfaces─► faces
nodes  ──first/numfaces─► faces          leaves ──marksurfaces──► faces
faces  ──plane──────────► planes         nodes/clipnodes ──plane──► planes
faces  ──texinfo────────► texinfo ──miptex──► textures directory
faces  ──surfedge range─► surfedges ──► edges ──► vertices
faces  ──light_offset───► lightmaps      leaves ──vis_offset──► visibility
```

Every arrow is an index that a corrupt or hostile file can point out of bounds.
§5.4 turns this diagram into a checklist.

### 2.13 Format limits (from id's `bspfile.h`)

These are the *compiler's* limits; the parser accepts anything the integer
types can encode, but the table explains why the types were chosen and is
useful for sanity warnings.

| Resource | Limit | Why |
|---|---|---|
| Planes / nodes / clipnodes | 32767 | negative `int16` children are tags |
| Leaves | 8192 | engine PVS buffers |
| Vertices / faces / marksurfaces | 65535 | `uint16` indices |
| TexInfo | 4096 | tool limit |
| Edges / surfedges | 256000 / 512000 | tool limits (`int32` surfedges) |
| Textures | 512 | tool limit |
| Miptex / lighting / visibility lumps | 2 MiB / 1 MiB / 1 MiB | tool buffers |
| Models / entity text | 256 / 64 KiB | tool limits |

---

## 3. Architecture — one module, four units

### 3.1 The module and its partitions

There is **exactly one module name in this project: `quake.bsp`**. Everything
else is a *partition* of that module, written with a colon:

```
quake.bsp            ← primary module interface unit   (quake.bsp.cppm)
├── quake.bsp:types  ← interface partition             (quake.bsp-types.cppm)
├── quake.bsp:parse  ← interface partition             (quake.bsp-parse.cppm)
└── quake.bsp:detail ← implementation partition        (quake.bsp-detail.cpp)
```

It is worth being precise about what a partition is, because the distinction
drives the whole layout:

- A partition is **part of** `quake.bsp`, not a module of its own.
  `import :types;` is legal *only inside another unit of `quake.bsp`*. From
  outside, `import quake.bsp:types;` is ill-formed.
- **`quake.bsp.types` does not exist.** We deliberately never declare
  `export module quake.bsp.types;` — that would create a second,
  separately-importable named module (a "submodule" in the colloquial sense),
  with its own BMI, its own export surface, and its own versioning concerns.
  Draft 1's layout diagram used dotted names and blurred this line; this draft
  removes them entirely.
- Consumers see **one import**: `import quake.bsp;`. The primary interface
  re-exports the public partitions with `export import :types;` and
  `export import :parse;`, which is what makes their exported names *visible*
  (not merely reachable) to importers.
- `:detail` is an **implementation partition** (`module quake.bsp:detail;` — no
  `export`). Its names have module linkage: usable by any unit of `quake.bsp`
  that imports it, invisible to the outside world. Heavy, non-template code
  lives there, so editing it does not change the module's public BMI and does
  not trigger downstream rebuilds. Inline interface code may call these
  helpers; the linker resolves them from the partition's object file.

Dependency direction is strictly one-way: `:types` ← `:detail` ← `:parse` ←
primary. No cycles, and the build system compiles partitions before the primary
interface automatically from the `import :…` declarations.

### 3.2 Why this shape

- **Compile times.** `:types` changes rarely (it mirrors a 1996 file format).
  Parsing internals churn in `:detail`, behind the BMI firewall. The primary
  interface is mostly thin inline accessors.
- **One ownership boundary.** All exported names live in one module, so there
  is exactly one place to reason about ODR, naming, and API versioning.
- **Teachability.** A newcomer reads four files in dependency order and has
  seen the entire library.

### 3.3 Standard library strategy

C++20 *header units* (`import <vector>;`) are legal but unevenly supported
across toolchains, so Draft 1's imports are replaced with the portable pattern:
a **global module fragment** with ordinary `#include`s, followed by the module
declaration. Standard-library entities then attach to the global module, which
is exactly what we want. When the project later moves to C++23, the fragments
collapse into a single `import std;` (§12).

### 3.4 Build

CMake ≥ 3.28 models modules natively; it scans partition dependencies and
orders the BMI graph for you:

```cmake
cmake_minimum_required(VERSION 3.28)
project(quake_bsp LANGUAGES CXX)

add_library(quake_bsp)
target_sources(quake_bsp PUBLIC FILE_SET cxx_modules TYPE CXX_MODULES FILES
    src/quake.bsp.cppm          # primary interface
    src/quake.bsp-types.cppm    # interface partition :types
    src/quake.bsp-parse.cppm    # interface partition :parse
    src/quake.bsp-detail.cpp)   # implementation partition :detail
target_compile_features(quake_bsp PUBLIC cxx_std_20)
```

Use a modules-capable toolchain (MSVC 19.35+, Clang 16+, or GCC 14+) with
Ninja ≥ 1.11 or the Visual Studio generator. `.cppm` is our convention; MSVC
shops may prefer `.ixx` — the extension is irrelevant to the compiler, the
`export module` declaration is what counts.

### 3.5 Data flow

```
vector<byte> ──► read_header (memcpy, version check)
            ──► view_lump<T> × 15 (bounds / size / alignment)
            ──► ParsedLumps (spans, still borrowed from the caller's blob)
            ──► validate_references (optional, default ON)
            ──► Bsp commits: takes blob ownership, stores spans
```

Nothing is copied except the blob itself (and only when the caller hands us a
borrowed span). Nothing is allocated on the success path. If any step throws,
no `Bsp` state has changed (§6.2).

---

## 4. Types partition — `quake.bsp:types`

This partition is the vocabulary of the library: format constants, on-disk
records, the error type, and the view aggregate. It has no logic beyond tiny
`constexpr` decoders, and it never allocates.

### 4.1 Layout policy (no `#pragma pack`)

Draft 1 packed the structs. That is unnecessary and harmful: **every BSP29
record is already naturally aligned** — the format was designed for 1996
compilers with 4-byte alignment. Instead of a non-standard pragma, we declare
plain structs and *prove* the layout with `static_assert`s on size,
standard-layout, trivial copyability, and alignment. If a compiler ever pads
differently, the build fails loudly instead of silently misreading every face.

| Record | Size | Align | Record | Size | Align |
|---|---|---|---|---|---|
| `Header` | 124 | 4 | `TexInfo` | 40 | 4 |
| `LumpDir` | 8 | 4 | `Face` | 20 | 4 |
| `Vec3` / `Vertex` | 12 | 4 | `Leaf` | 28 | 4 |
| `Plane` | 20 | 4 | `Model` | 64 | 4 |
| `Node` | 24 | 4 | `Edge` | 4 | 2 |
| `ClipNode` | 8 | 4 | | | |

### 4.2 Code

```cpp
module;
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

export module quake.bsp:types;

export namespace quake::bsp {

// ---------------------------------------------------------------- constants
inline constexpr std::int32_t BSP_VERSION = 29;
inline constexpr std::size_t  NUM_LUMPS   = 15;
inline constexpr std::size_t  NUM_HULLS   = 4;

enum class Lump : std::size_t {
    Entities = 0, Planes = 1, Textures = 2, Vertices = 3, Visibility = 4,
    Nodes = 5, TexInfo = 6, Faces = 7, Lightmaps = 8, ClipNodes = 9,
    Leaves = 10, MarkSurfaces = 11, Edges = 12, SurfEdges = 13, Models = 14,
};
constexpr std::size_t idx(Lump l) noexcept { return static_cast<std::size_t>(l); }

// ------------------------------------------------------- on-disk records (§2)
// Plain standard-layout structs; layout is PROVEN below, never packed.
struct Vec3    { float x, y, z; };
struct LumpDir { std::int32_t offset; std::int32_t length; };
struct Header  { std::int32_t version; LumpDir lumps[NUM_LUMPS]; };

struct Plane   { Vec3 normal; float dist; std::int32_t type; };   // §2.4
using  Vertex  = Vec3;                                            // 3 floats, no wrapper
struct Edge    { std::uint16_t v[2]; };

struct Node {                                                     // §2.5
    std::int32_t  plane;
    std::int16_t  children[2];      // < 0  →  leaf index ~child
    std::int16_t  mins[3], maxs[3];
    std::uint16_t first_face, num_faces;
};
struct ClipNode {                                                 // §2.5
    std::int32_t plane;
    std::int16_t children[2];       // < 0  →  the value IS a Contents
};
struct TexInfo {                                                  // §2.8 — vecs[2][4]!
    float         vecs[2][4];       // [s/t][x,y,z,shift] — shift interleaved
    std::int32_t  miptex;
    std::int32_t  flags;            // bit 0 = TEX_SPECIAL (sky/slime)
};
struct Face {                                                     // §2.7, §2.9
    std::int16_t plane;
    std::int16_t side;              // 0 = normal as stored, 1 = flipped
    std::int32_t first_edge;        // index into surfedges
    std::int16_t num_edges;
    std::int16_t texinfo;
    std::uint8_t styles[4];         // 255-terminated lightstyle list
    std::int32_t light_offset;      // byte offset into lightmaps; -1 = none
};
struct Leaf {                                                     // §2.5, §2.10
    std::int32_t  contents;
    std::int32_t  vis_offset;       // byte offset into visibility; -1 = none
    std::int16_t  mins[3], maxs[3];
    std::uint16_t first_mark_surface, num_mark_surfaces;
    std::uint8_t  ambient_level[4]; // water, sky, slime, lava
};
struct Model {                                                    // §2.6 — field order!
    Vec3         mins, maxs, origin;
    std::int32_t headnode[NUM_HULLS]; // [0] render, [1..2] clip hulls, [3] unused
    std::int32_t visleafs;            // COUNT of non-solid leaves (not an offset)
    std::int32_t first_face;
    std::int32_t num_faces;
};

// ------------------------------------------------------- layout guarantees
template <class T, std::size_t N>
inline constexpr bool disk_record =
    std::is_trivially_copyable_v<T> && std::is_standard_layout_v<T> &&
    sizeof(T) == N && alignof(T) <= 4;

static_assert(disk_record<Header, 124> && disk_record<LumpDir, 8>);
static_assert(disk_record<Vec3, 12>   && disk_record<Plane, 20>);
static_assert(disk_record<Edge, 4>    && disk_record<Node, 24>);
static_assert(disk_record<ClipNode, 8> && disk_record<TexInfo, 40>);
static_assert(disk_record<Face, 20>   && disk_record<Leaf, 28>);
static_assert(disk_record<Model, 64>);
static_assert(std::numeric_limits<float>::is_iec559, "BSP requires IEEE-754 float");

// ------------------------------------------------------------- semantics
enum class Contents : std::int32_t {
    Empty = -1, Solid = -2, Water = -3, Slime = -4, Lava = -5, Sky = -6,
    Origin = -7, Clip = -8,
    Current0 = -9, Current90 = -10, Current180 = -11, Current270 = -12,
    CurrentUp = -13, CurrentDown = -14,
};

// Decoded BSP-tree child (§2.5). For clipnodes, a negative child is a
// Contents value instead — do NOT use this helper on clipnode children.
struct ChildRef { bool is_leaf; std::int32_t index; };
constexpr ChildRef node_child(std::int16_t c) noexcept {
    return c >= 0 ? ChildRef{false, c}
                  : ChildRef{true, ~static_cast<std::int32_t>(c)};
}

// ------------------------------------------------------------- error model
enum class ErrorKind {
    Io, Truncated, BadVersion, BadBounds, BadElementSize,
    Misaligned, BadReference, BadTexture, UnsupportedEndian,
};

class ParseError : public std::runtime_error {
public:
    ParseError(ErrorKind k, const std::string& msg)
        : std::runtime_error(msg), kind(k) {}
    ErrorKind kind;
};

struct ParseOptions {
    // Semantic cross-reference validation (§5.4). Structural checks (§5.2)
    // are ALWAYS performed regardless of this flag.
    bool validate_references = true;
};

// ------------------------------------------------------------- parsed views
// All spans borrow from the blob owned by Bsp. Never store beyond its life.
struct ParsedLumps {
    std::string_view               entities;      // trailing NULs stripped
    std::span<const Plane>         planes;
    std::span<const Vertex>        vertices;
    std::span<const std::uint8_t>  visibility;    // RLE, decode via leaf_pvs()
    std::span<const Node>          nodes;
    std::span<const TexInfo>       texinfo;
    std::span<const Face>          faces;
    std::span<const std::uint8_t>  lightmaps;
    std::span<const ClipNode>      clipnodes;
    std::span<const Leaf>          leaves;
    std::span<const std::uint16_t> mark_surfaces;
    std::span<const Edge>          edges;
    std::span<const std::int32_t>  surfedges;
    std::span<const Model>         models;
    std::span<const std::uint8_t>  textures_raw;  // walk via textures()
};

// One decoded miptex entry (§2.8). Spans borrow from the textures lump.
struct TextureView {
    std::string_view name;                          // ≤ 16 chars, may lack NUL on disk
    std::uint32_t    width = 0, height = 0;
    std::array<std::span<const std::uint8_t>, 4> mips; // sizes wh, wh/4, wh/16, wh/64
    std::span<const std::uint8_t> palette;          // 256 × 3 bytes, RGB
};

} // namespace quake::bsp
```

---

## 5. Parsing & validation — `quake.bsp:parse` and `quake.bsp:detail`

### 5.1 Error model

One exception type, `ParseError`, carrying an `ErrorKind` and a human-readable
message that always names the offending lump (and index, where relevant).
Parsing is all-or-nothing: the first failure throws, and no partially-parsed
state ever escapes. Exceptions-free projects can wrap the API in
`std::expected` at their boundary; a native `expected` interface is a planned
option (§12).

### 5.2 Structural checks (always on)

For the header: blob ≥ 124 bytes; version == 29 (BSP2/2PSB magic values are
recognized and reported specifically, since "unsupported version 844124994" is
a terrible error message for what is actually a well-known format variant
([ref][ref-quakewiki])).

For every lump, in this order:

1. **Non-negative** offset and length.
2. **In bounds**, using the overflow-safe idiom `off > size || len > size − off`
   (never `off + len > size`, which can wrap on 32-bit hosts).
3. **Element divisibility**: `len % sizeof(T) == 0` for typed lumps.
4. **Alignment**: `(uintptr_t)(blob.data() + off) % alignof(T) == 0`.
   Well-formed compilers 4-align every lump; a misaligned lump is rejected
   rather than read unaligned.

Empty lumps (length 0) are always accepted and yield empty spans — this is
normal for unvissed/unlit maps.

**Why the zero-copy cast is legal.** Since C++20 (P0593), reading
trivially-copyable, implicit-lifetime objects from a `std::byte` buffer
implicitly creates the objects, so `reinterpret_cast<const T*>` over file bytes
is defined behavior *given* the layout, alignment, and endianness guarantees we
enforce. That is the entire justification for the span-based design, and it is
why §4.1's `static_assert`s and §5.2's alignment check are load-bearing, not
decoration.

### 5.3 The `:parse` interface partition

```cpp
module;
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <string>
#include <type_traits>

export module quake.bsp:parse;
import :types;
import :detail;   // module-linkage helpers (§5.6)

export namespace quake::bsp {

// Checked, zero-copy view of one typed lump. Throws ParseError (§5.2).
template <class T>
std::span<const T> view_lump(std::span<const std::byte> blob,
                             LumpDir dir, const char* name)
{
    static_assert(std::is_trivially_copyable_v<T> && std::is_standard_layout_v<T>);
    if (dir.offset < 0 || dir.length < 0)
        detail::fail(ErrorKind::BadBounds,
                     std::string("negative bounds in lump '") + name + "'");
    const auto off = static_cast<std::size_t>(dir.offset);
    const auto len = static_cast<std::size_t>(dir.length);
    if (off > blob.size() || len > blob.size() - off)
        detail::fail(ErrorKind::BadBounds,
                     std::string("lump '") + name + "' exceeds blob");
    if (len % sizeof(T) != 0)
        detail::fail(ErrorKind::BadElementSize,
                     std::string("lump '") + name + "' size not a multiple of element");
    const std::byte* p = blob.data() + off;
    if (reinterpret_cast<std::uintptr_t>(p) % alignof(T) != 0)
        detail::fail(ErrorKind::Misaligned,
                     std::string("lump '") + name + "' misaligned");
    return { reinterpret_cast<const T*>(p), len / sizeof(T) };
}

// Raw-byte lumps: bounds only (no divisibility/alignment requirements).
std::span<const std::uint8_t> view_bytes(std::span<const std::byte> blob,
                                         LumpDir dir, const char* name);

// memcpy the 124-byte header (alignment-independent), check version.
Header read_header(std::span<const std::byte> blob);

// Full parse: header + 15 lumps + optional semantic validation.
// Allocation-free on success. Throws ParseError on any failure.
ParsedLumps parse(std::span<const std::byte> blob,
                  const ParseOptions& opts = {});

} // namespace quake::bsp
```

`read_header` and `parse`, illustrative bodies:

```cpp
inline Header read_header(std::span<const std::byte> blob) {
    if (blob.size() < sizeof(Header))
        detail::fail(ErrorKind::Truncated, "blob smaller than 124-byte BSP header");
    Header h;
    std::memcpy(&h, blob.data(), sizeof h);
    if (h.version != BSP_VERSION) {
        if (h.version == 0x32505342 /* 'BSP2' */ || h.version == 0x42535032 /* '2PSB' */)
            detail::fail(ErrorKind::BadVersion,
                         "extended-limits BSP2/2PSB file; only BSP29 is supported");
        detail::fail(ErrorKind::BadVersion,
                     "unsupported BSP version " + std::to_string(h.version) + " (expected 29)");
    }
    return h;
}

inline ParsedLumps parse(std::span<const std::byte> blob, const ParseOptions& opts) {
    if constexpr (std::endian::native != std::endian::little)
        detail::fail(ErrorKind::UnsupportedEndian,
                     "BSP29 is little-endian; big-endian decode path not yet implemented");

    const Header h = read_header(blob);
    const auto&  L = h.lumps;
    ParsedLumps  v{};

    const auto ents = view_bytes(blob, L[idx(Lump::Entities)], "entities"); // once!
    v.entities = std::string_view{reinterpret_cast<const char*>(ents.data()), ents.size()};
    while (!v.entities.empty() && v.entities.back() == '\0')
        v.entities.remove_suffix(1);

    v.planes        = view_lump<Plane>        (blob, L[idx(Lump::Planes)],       "planes");
    v.textures_raw  = view_bytes              (blob, L[idx(Lump::Textures)],     "textures");
    v.vertices      = view_lump<Vertex>       (blob, L[idx(Lump::Vertices)],     "vertices");
    v.visibility    = view_bytes              (blob, L[idx(Lump::Visibility)],   "visibility");
    v.nodes         = view_lump<Node>         (blob, L[idx(Lump::Nodes)],        "nodes");
    v.texinfo       = view_lump<TexInfo>      (blob, L[idx(Lump::TexInfo)],      "texinfo");
    v.faces         = view_lump<Face>         (blob, L[idx(Lump::Faces)],        "faces");
    v.lightmaps     = view_bytes              (blob, L[idx(Lump::Lightmaps)],    "lightmaps");
    v.clipnodes     = view_lump<ClipNode>     (blob, L[idx(Lump::ClipNodes)],    "clipnodes");
    v.leaves        = view_lump<Leaf>         (blob, L[idx(Lump::Leaves)],       "leaves");
    v.mark_surfaces = view_lump<std::uint16_t>(blob, L[idx(Lump::MarkSurfaces)], "marksurfaces");
    v.edges         = view_lump<Edge>         (blob, L[idx(Lump::Edges)],        "edges");
    v.surfedges     = view_lump<std::int32_t> (blob, L[idx(Lump::SurfEdges)],    "surfedges");
    v.models        = view_lump<Model>        (blob, L[idx(Lump::Models)],       "models");

    if (opts.validate_references)
        detail::validate_references(v);
    return v;
}
```

### 5.4 Semantic validation checklist (`validate_references`)

Structural checks prove each lump is *individually* readable; semantic checks
prove the lumps are *mutually consistent* — that every arrow in §2.12 lands
inside its target. This is cheap (one linear pass per lump) and catches corrupt
or hostile maps that would otherwise crash a renderer three frames in. It is
**on by default**; `ParseOptions{ .validate_references = false }` exists for
trusted data in hot loops.

| Source | Check |
|---|---|
| every `Face` | `0 ≤ plane < planes`; `side ∈ {0,1}`; `0 ≤ texinfo < texinfo`; `first_edge ≥ 0`, `num_edges ≥ 0`, range ⊆ surfedges; `light_offset == −1` or `< lightmaps.size()` |
| every surfedge | `|se| < edges.size()` |
| every `Edge` | `v[0], v[1] < vertices.size()` |
| every `TexInfo` | `0 ≤ miptex < texture directory count` (when the textures lump is non-empty) |
| every `Node` | `plane < planes`; each child: `≥ 0 → < nodes`, `< 0 → ~child < leaves`; face range ⊆ faces |
| every `ClipNode` | `plane < planes`; each child `≥ 0 → < clipnodes` (negative = contents, accepted) |
| every `Leaf` | `vis_offset == −1` or `< visibility.size()`; marksurface range ⊆ marksurfaces |
| every marksurface | value `< faces.size()` |
| every `Model` | `headnode[0] == −1` or `< nodes`; `headnode[1..3] == −1` or `< clipnodes`; face range ⊆ faces; `visleafs ≤ leaves.size()` |
| texture directory | count ≥ 0; directory fits in lump; each slot `−1` or a valid miptex block (§5.7) |

Representative loop (the rest follow the same pattern; all index math uses the
overflow-safe idiom):

```cpp
for (std::size_t i = 0; i < v.faces.size(); ++i) {
    const Face& f = v.faces[i];
    const auto fe = static_cast<std::size_t>(f.first_edge);
    const auto n  = static_cast<std::size_t>(f.num_edges);
    if (f.first_edge < 0 || f.num_edges < 0 ||
        n > v.surfedges.size() || fe > v.surfedges.size() - n)
        fail(ErrorKind::BadReference,
             "face " + std::to_string(i) + ": surfedge range out of bounds");
    // ... plane / side / texinfo / light_offset checks likewise
}
```

### 5.5 Endianness policy

BSP29 is little-endian. v1 **requires** a little-endian host (x86, ARM in its
normal mode — effectively everything this library will run on) and fails with
`UnsupportedEndian` otherwise, rather than silently byte-swapping nothing. The
future portable path (§11) keeps the same API but materializes decoded records
instead of spans; callers that need it opt into a copying parse, so the
zero-copy contract is never quietly broken.

### 5.6 The `:detail` implementation partition

Non-exported internals: error construction, checked indexing, reference
validation, PVS decoding, and the texture-directory walk. Because this unit is
an implementation partition, changing it recompiles one object file — no BMI
churn for consumers.

```cpp
module;
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <string>
#include <vector>

module quake.bsp:detail;   // implementation partition — NOT exported
import :types;

namespace quake::bsp::detail {

[[noreturn]] void fail(ErrorKind k, std::string msg) {
    throw ParseError(k, std::move(msg));
}

// Checked index for helper code paths (relaxed-mode safety net).
template <class T>
const T& at(std::span<const T> s, std::int32_t i, const char* what) {
    if (i < 0 || static_cast<std::size_t>(i) >= s.size())
        fail(ErrorKind::BadReference, std::string(what) + ": index out of range");
    return s[static_cast<std::size_t>(i)];
}

void validate_references(const ParsedLumps& v);          // checklist §5.4

// RLE → bitset (§2.10). Writes exactly `rows` bytes to out; bounds-checked
// on BOTH the input stream and the run length. Illustrative:
std::size_t decode_pvs(std::span<const std::uint8_t> vis, std::size_t ofs,
                       std::size_t rows, std::uint8_t* out)
{
    std::size_t o = 0, i = ofs;
    while (o < rows) {
        if (i >= vis.size())
            fail(ErrorKind::BadReference, "PVS stream truncated in visibility lump");
        const std::uint8_t c = vis[i++];
        if (c != 0) { out[o++] = c; continue; }
        if (i >= vis.size())
            fail(ErrorKind::BadReference, "PVS zero-run missing count byte");
        const std::size_t run = vis[i++];
        if (run > rows - o)
            fail(ErrorKind::BadReference, "PVS zero-run overshoots leaf count");
        for (std::size_t k = 0; k < run; ++k) out[o++] = 0;
    }
    return o;
}

std::vector<TextureView> walk_textures(std::span<const std::uint8_t> lump); // §5.7

} // namespace quake::bsp::detail
```

### 5.7 Texture-directory walk (`walk_textures`)

The textures lump is the one place with *nested* variable-length structure, so
it gets its own checked walker. For each directory slot it verifies, in order:
the offset is −1 (skip, empty `TextureView`) or lands inside the lump with room
for the 40-byte miptex header; `width, height > 0` and ≤ 4096 (sanity cap);
each nonzero mip offset plus its `w·h / 4^level` bytes fits in the lump; the
palette count fits and equals 256 for standard files (other counts are rejected
in v1). Names are read with a bounded scan of at most 16 bytes — never `strlen`
on disk data. Every produced span borrows from the lump; nothing is copied
except the small `TextureView` vector itself.

---

## 6. The `Bsp` class — primary module interface

### 6.1 Ownership and lifetime contract

These are the rules consumers must be able to rely on:

1. **`Bsp` owns the blob.** Every span, `string_view`, and `TextureView`
   returned by any accessor borrows from that blob.
2. **Views are valid until the owning `Bsp` is destroyed, moved-from, or
   `Load`ed again.** There is no other way to invalidate them.
3. **Moving a `Bsp` preserves the buffer address** (`std::vector` move steals
   the allocation), so *existing spans remain valid* — they are now owned by
   the destination object. The moved-from object reports empty views.
4. **Copying is deleted.** A shallow copy would double-own nothing and dangle
   everything; a deep copy must re-parse. `clone()` does exactly that,
   explicitly.
5. **A default-constructed `Bsp` is empty but usable:** all accessors return
   empty spans; nothing throws.
6. **Const accessors are thread-safe** (the object is immutable after `Load`).
   `Load`, moves, and assignment are not. PVS scratch buffers are caller-owned,
   so concurrent `leaf_pvs` calls on one `Bsp` are fine.

### 6.2 Exception safety

`Load` parses *before* committing: the incoming blob is parsed into a temporary
`ParsedLumps`; only on success is the blob moved in and the views replaced. If
parsing throws, `*this` is completely unchanged (**strong guarantee**). The
subsequent vector move cannot throw and preserves the buffer address, so the
temporary views remain correct after the commit.

### 6.3 Code

```cpp
module;
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ios>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

export module quake.bsp;
export import :types;   // public vocabulary
export import :parse;   // parse(), view_lump(), ParseOptions
import :detail;         // internal helpers used by inline members

export namespace quake::bsp {

class Bsp {
public:
    Bsp() = default;

    // Take ownership of a blob and parse it. Strong guarantee (§6.2).
    explicit Bsp(std::vector<std::byte> blob, ParseOptions opts = {}) {
        Load(std::move(blob), opts);
    }
    // Borrowed bytes: copied into internal storage so views stay valid.
    explicit Bsp(std::span<const std::byte> bytes, ParseOptions opts = {})
        : Bsp(std::vector<std::byte>(bytes.begin(), bytes.end()), opts) {}

    // Convenience loader. Throws ParseError(ErrorKind::Io) on I/O failure.
    static Bsp from_file(const std::filesystem::path& p, ParseOptions opts = {}) {
        std::ifstream f(p, std::ios::binary | std::ios::ate);
        if (!f) throw ParseError(ErrorKind::Io, "cannot open '" + p.string() + "'");
        const auto end = f.tellg();
        if (end < 0) throw ParseError(ErrorKind::Io, "cannot size '" + p.string() + "'");
        std::vector<std::byte> blob(static_cast<std::size_t>(end));
        f.seekg(0);
        if (!blob.empty() &&
            !f.read(reinterpret_cast<char*>(blob.data()),
                    static_cast<std::streamsize>(blob.size())))
            throw ParseError(ErrorKind::Io, "short read on '" + p.string() + "'");
        return Bsp(std::move(blob), opts);
    }

    Bsp(const Bsp&)            = delete;
    Bsp& operator=(const Bsp&) = delete;
    Bsp(Bsp&& o) noexcept
        : blob_(std::move(o.blob_)), views_(std::exchange(o.views_, {})) {}
    Bsp& operator=(Bsp&& o) noexcept {
        if (this != &o) {
            blob_  = std::move(o.blob_);
            views_ = std::exchange(o.views_, {});
        }
        return *this;
    }
    Bsp clone() const { return Bsp(std::span<const std::byte>{blob_}); }

    void Load(std::vector<std::byte> blob, ParseOptions opts = {}) {
        auto v = parse(std::span<const std::byte>{blob}, opts); // may throw; *this untouched
        blob_  = std::move(blob);                               // address preserved
        views_ = v;
    }

    bool empty() const noexcept { return blob_.empty(); }

    // ---- zero-copy accessors (valid per §6.1) ----
    std::string_view               entities()      const { return views_.entities; }
    std::span<const Plane>         planes()        const { return views_.planes; }
    std::span<const Vertex>        vertices()      const { return views_.vertices; }
    std::span<const std::uint8_t>  visibility()    const { return views_.visibility; }
    std::span<const Node>          nodes()         const { return views_.nodes; }
    std::span<const TexInfo>       texinfo()       const { return views_.texinfo; }
    std::span<const Face>          faces()         const { return views_.faces; }
    std::span<const std::uint8_t>  lightmaps()     const { return views_.lightmaps; }
    std::span<const ClipNode>      clipnodes()     const { return views_.clipnodes; }
    std::span<const Leaf>          leaves()        const { return views_.leaves; }
    std::span<const std::uint16_t> mark_surfaces() const { return views_.mark_surfaces; }
    std::span<const Edge>          edges()         const { return views_.edges; }
    std::span<const std::int32_t>  surfedges()     const { return views_.surfedges; }
    std::span<const Model>         models()        const { return views_.models; }
    std::span<const std::uint8_t>  textures_raw()  const { return views_.textures_raw; }
    const std::vector<std::byte>&  raw_blob()      const { return blob_; }

    // ---- convenience helpers (§6.4–§6.7) ----
    void face_vertex_indices(const Face& f, std::vector<std::uint16_t>& out) const;
    std::span<const std::uint8_t> leaf_pvs(std::size_t leaf,
                                           std::vector<std::uint8_t>& scratch) const;
    static bool leaf_visible(std::span<const std::uint8_t> pvs, std::size_t leaf) noexcept;
    std::vector<TextureView> textures() const;
    Contents point_contents(const Model& m, Vec3 p, int hull = 0) const;

private:
    std::vector<std::byte> blob_{};   // owns the data
    ParsedLumps            views_{};  // spans into blob_
};

} // namespace quake::bsp
```

### 6.4 `face_vertex_indices` — polygon reconstruction

Implements the surfedge walk of §2.7: for each of the face's surfedges, take
the *start* vertex of the directed edge (`v[0]` for positive, `v[1]` for
negative). Output is in winding order, ready for fan triangulation. Every index
is checked even in relaxed mode — the helper is a safety net, not a trap:

```cpp
inline void Bsp::face_vertex_indices(const Face& f,
                                     std::vector<std::uint16_t>& out) const {
    const auto fe = static_cast<std::size_t>(f.first_edge);
    const auto n  = static_cast<std::size_t>(f.num_edges);
    if (f.first_edge < 0 || f.num_edges < 0 ||
        n > views_.surfedges.size() || fe > views_.surfedges.size() - n)
        throw ParseError(ErrorKind::BadReference, "face surfedge range out of bounds");
    out.clear();
    out.reserve(n);
    for (std::size_t i = 0; i < n; ++i) {
        const std::int32_t se = views_.surfedges[fe + i];
        const Edge& e = detail::at(views_.edges, se < 0 ? -se : se, "surfedge");
        out.push_back(e.v[se < 0 ? 1 : 0]);
    }
}
```

### 6.5 `leaf_pvs` / `leaf_visible` — visibility queries

`leaf_pvs` decompresses one leaf's PVS into a caller-supplied scratch buffer
(reused across calls → zero steady-state allocation) and returns a span of
`(leaves().size() + 7) / 8` bytes. `vis_offset == −1` yields an all-visible
bitset, matching engine behavior for unvissed maps. `leaf_visible` applies the
*bit i ↔ leaf i+1* rule so callers never have to remember it:

```cpp
inline std::span<const std::uint8_t>
Bsp::leaf_pvs(std::size_t leaf, std::vector<std::uint8_t>& scratch) const {
    if (leaf >= views_.leaves.size())
        throw ParseError(ErrorKind::BadReference, "leaf index out of range");
    const std::size_t rows = (views_.leaves.size() + 7) / 8;
    scratch.assign(rows, 0xFF);                       // default: all visible
    const std::int32_t ofs = views_.leaves[leaf].vis_offset;
    if (ofs >= 0)
        detail::decode_pvs(views_.visibility, static_cast<std::size_t>(ofs),
                           rows, scratch.data());
    return scratch;
}

inline bool Bsp::leaf_visible(std::span<const std::uint8_t> pvs,
                              std::size_t leaf) noexcept {
    if (leaf == 0 || leaf - 1 >= pvs.size() * 8) return false; // leaf 0 never visible
    return (pvs[(leaf - 1) >> 3] >> ((leaf - 1) & 7)) & 1;
}
```

### 6.6 `textures` — decoded miptex directory

Returns one `TextureView` per directory slot (empty slots included, with zero
width/height), walking the lump with the checks of §5.7. This is the one
accessor that allocates (a small vector); call it once at load time and cache
the result if you need it per-frame.

### 6.7 `point_contents` — hull traversal

A complete, useful BSP query in ~20 lines, and the reference example of the
child-encoding rules: descend from `headnode[hull]`, choose front/back by the
plane equation, and interpret a negative child as a leaf index (hull 0) or a
contents value (hulls 1–3). Returns what a *point* occupies — use hull 2 for
player-sized queries, since the hull is already expanded (§2.6).

```cpp
inline Contents Bsp::point_contents(const Model& m, Vec3 p, int hull) const {
    if (hull < 0 || static_cast<std::size_t>(hull) >= NUM_HULLS)
        throw ParseError(ErrorKind::BadReference, "hull index out of range");
    std::int32_t c = m.headnode[hull];
    for (;;) {
        if (c < 0)
            return hull == 0
                ? static_cast<Contents>(detail::at(views_.leaves, ~c, "leaf").contents)
                : static_cast<Contents>(c);
        const Plane& pl = hull == 0
            ? views_.planes[detail::at(views_.nodes,     c, "node").plane]
            : views_.planes[detail::at(views_.clipnodes, c, "clipnode").plane];
        const float d = pl.normal.x * p.x + pl.normal.y * p.y + pl.normal.z * p.z - pl.dist;
        c = hull == 0 ? views_.nodes[c].children[d >= 0 ? 0 : 1]
                      : views_.clipnodes[c].children[d >= 0 ? 0 : 1];
    }
}
```

---

## 7. Usage examples

A consumer translation unit is an ordinary source file — includes and one
import. (Draft 1's example did not compile: `std::byte` is not implicitly
constructible from `char`, so the `istreambuf_iterator<char>` range constructor
is ill-formed. `from_file` replaces it.)

```cpp
#include <format>
#include <iostream>
#include <vector>
import quake.bsp;

int main() try {
    const auto map = quake::bsp::Bsp::from_file("start.bsp");

    std::cout << std::format("models:   {}\nvertices: {}\nfaces:    {}\nleaves:   {}\n",
                             map.models().size(), map.vertices().size(),
                             map.faces().size(),  map.leaves().size());

    // Polygon of face 0, in winding order.
    std::vector<std::uint16_t> poly;
    map.face_vertex_indices(map.faces()[0], poly);

    // Which leaves can be seen from leaf 5?
    std::vector<std::uint8_t> scratch;
    const auto pvs = map.leaf_pvs(5, scratch);
    for (std::size_t l = 1; l < map.leaves().size(); ++l)
        if (quake::bsp::Bsp::leaf_visible(pvs, l)) { /* mark leaf l visible */ }

    // Embedded textures.
    for (const auto& tex : map.textures())
        if (tex.width)
            std::cout << std::format("{}: {}x{}, {} palette bytes\n",
                                     tex.name, tex.width, tex.height, tex.palette.size());

    // What is at the player start, using the player-sized hull?
    const auto c = map.point_contents(map.models()[0], {480, 256, 24}, /*hull=*/2);
    std::cout << (c == quake::bsp::Contents::Empty ? "in open space\n" : "inside solid!\n");
}
catch (const quake::bsp::ParseError& e) {
    std::cerr << "BSP error: " << e.what() << '\n';
    return 1;
}
```

Trusted-data hot path (skip semantic validation; structural checks still run):

```cpp
auto map = quake::bsp::Bsp::from_file("trusted.bsp",
                                     quake::bsp::ParseOptions{ .validate_references = false });
```

*(If your standard library has C++23 `<print>`, `std::println` replaces the
`format`/`iostream` pair; the library itself stays C++20.)*

---

## 8. Error catalog

Every message names the lump; reference errors also name the index.
`ParseError::kind` allows programmatic handling without string matching.

| `ErrorKind` | Trigger | Example message |
|---|---|---|
| `Io` | open/size/read failure in `from_file` | `cannot open 'start.bsp'` |
| `Truncated` | blob < 124 bytes | `blob smaller than 124-byte BSP header` |
| `BadVersion` | version ≠ 29 (incl. BSP2/2PSB detection) | `unsupported BSP version 30 (expected 29)` |
| `BadBounds` | negative or out-of-bounds lump directory entry | `lump 'faces' exceeds blob` |
| `BadElementSize` | lump length not a multiple of record size | `lump 'nodes' size not a multiple of element` |
| `Misaligned` | lump offset violates `alignof(T)` | `lump 'texinfo' misaligned` |
| `BadReference` | any §5.4 check, or a helper's index check | `face 1204: surfedge range out of bounds` |
| `BadTexture` | malformed miptex directory/entry/palette | `texture 7: mip 2 exceeds textures lump` |
| `UnsupportedEndian` | big-endian host in v1 | `BSP29 is little-endian; …` |

---

## 9. Testing & conformance plan

1. **Compile-time:** the §4.1 `static_assert`s are themselves tests — they run
   on every platform in CI.
2. **Golden files:** parse the shareware `start.bsp` plus a corpus covering
   edge cases (no vis lump, no lightmaps, empty texture slots, animated `+N`
   textures, brush models, sky/water contents). Compare lump counts and
   checksums against a reference implementation.
3. **Malformed corpus (one test per row, each expecting the catalogued kind):**
   truncated header; version 30/38/BSP2; negative offset; offset+length overflow
   (including 32-bit wraparound cases); length not divisible by record size;
   offset ≡ 2 (mod 4); face → surfedge past end; surfedge → edge past end;
   edge → vertex past end; node child → leaf past end; marksurface → face past
   end; `vis_offset` past visibility lump; PVS zero-run overshooting `rows`;
   miptex offset past lump; palette count ≠ 256; unterminated 16-char texture
   name.
4. **Fuzzing:** a libFuzzer harness feeding arbitrary bytes to `parse()` under
   ASan+UBSan; the invariant is "returns `ParsedLumps` or throws `ParseError`,
   never anything else."
5. **Semantic equivalence:** with validation on vs. off, every helper must
   behave identically on valid files (relaxed mode changes *when* errors
   surface, not *what* valid data means).
6. **Lifetime tests:** spans survive move; moved-from object is empty; `Load`
   failure leaves the object untouched; `clone()` is independent.

---

## 10. Performance notes

- **Parse:** O(15) directory checks + O(1) header copy; zero allocations on
  success. With validation: one linear pass over faces, nodes, clipnodes,
  leaves, edges, surfedges, marksurfaces, models, and the texture directory —
  still comfortably sub-millisecond for stock maps.
- **Memory:** exactly the blob (typical stock maps: 0.5–3 MB) plus ~15 spans
  (~240 B). No per-lump copies, ever.
- **Access:** all accessors are O(1) span returns. `face_vertex_indices` is
  O(edges of face); `leaf_pvs` is O(rows) into reused scratch; `textures()` is
  O(texture count) and allocates one small vector; `point_contents` is O(tree
  depth) ≈ 20–30 plane tests.
- **Cache behavior:** lumps are contiguous, index-ordered arrays — the format's
  1996 design goals still pay off. Validation walks them sequentially.

---

## 11. Portability notes

- **Endianness:** little-endian host required in v1, checked via `std::endian`
  with a clear error (§5.5). The planned decode path will `memcpy` + byte-swap
  records into owned storage behind the same API, selected at parse time.
- **Floats:** IEEE-754 binary32 asserted at compile time.
- **Alignment:** enforced per lump; the header is read via `memcpy`, so even a
  blob at an odd address parses correctly up to the point a typed lump demands
  alignment.
- **No pragmas, no compiler extensions:** layout is guaranteed by
  `static_assert`, not by `#pragma pack` (which is non-standard and would also
  make pointers-to-members legally hazardous).
- **32-bit hosts:** all bounds arithmetic uses the subtraction idiom, so
  `off + len` wraparound cannot occur.

---

## 12. Future extensions

| Concern | v1 approach | Planned extension |
|---|---|---|
| Ownership sharing | `Bsp` sole owner; spans borrow | `shared_ptr<const vector<byte>>` backing for views that outlive the `Bsp` |
| Big-endian hosts | rejected with clear error | decode path: `read_le<T>` + owned record storage, same API |
| Extended formats | BSP2/2PSB detected & rejected | 32-bit-index variants behind a format tag; Half-Life v30 later |
| Error model | `ParseError` exception | `std::expected<ParsedLumps, ParseError>` facade (C++23) for exceptions-free shops |
| Stdlib imports | global module fragment `#include`s | `import std;` once the project adopts C++23 |
| Entities | `string_view` | zero-copy key/value tokenizer: `for (Entity e : map.entities())` |
| PVS | decode-to-scratch | lazy bitset iterator that walks the RLE without materializing |
| Lightmaps | raw bytes + offset | `face_lightmap(f)` computing extents/styles and returning strided views |
| Traversal | `point_contents` | box traces against hulls, `walk_bsp` visitor, portal enumeration |
| Writing | read-only | serializer with directory re-layout (round-trip tested against golden files) |

---

## 13. Design FAQ

**Why one module with partitions instead of several small modules?**
One import for consumers, one export surface to version, one ODR domain.
Partitions give us the internal separation (stable types vs. churning
implementation) without publishing four module names we'd have to keep
compatible forever. And an implementation partition gives us a real
compile-time firewall that separate headers never could.

**Why spans instead of decoded `vector`s?**
The data is already in its final layout. Copying it would double memory and add
a parse-time allocation per lump for zero benefit. The `static_assert`s +
alignment + endianness checks make the zero-copy path *provably* safe, and
C++20's implicit object creation rules make it *legally* safe.

**Why validate references by default?**
The failure mode without it is a renderer crashing on someone else's corrupt
map, far from the parser. The cost is one linear pass. Trust should be an
explicit opt-out, not an implicit assumption.

**Why exceptions?**
All-or-nothing parsing with rich messages is naturally exception-shaped, and
the strong guarantee in `Load` falls out for free. The `ErrorKind` enum keeps
programmatic handling possible, and an `expected` facade is planned for
exceptions-free codebases.

**Why keep raw indices at all, if helpers exist?**
Because consumers are index-driven: PVS bitsets are leaf indices, marksurfaces
are face indices, editors round-trip them. Helpers are conveniences layered
over the data, never a replacement for it.

**Why is leaf 0 special-cased everywhere?**
Because it is special in the format: a solid dummy that exists so negative node
children always have somewhere to point. The API encodes that fact once
(`leaf_visible` returns false for it) so consumers can't get it wrong.

---

## Appendix A: Glossary

| Term | Meaning |
|---|---|
| **BSP** | Binary Space Partitioning; the tree and the file format built around it |
| **Lump** | One named data block of the file, located via the header directory |
| **Node / Leaf** | Internal splitting plane / convex cell of the BSP tree |
| **Hull** | A collision variant of the tree, expanded by an object's size |
| **Model** | The world (index 0) or a movable brush sub-tree (doors, platforms) |
| **PVS** | Potentially Visible Set: per-leaf bitset of possibly-visible leaves |
| **Surfedge** | Signed edge index; the sign selects traversal direction |
| **Marksurface** | A face index listed per leaf |
| **TexInfo** | Texture projection: S/T vectors with interleaved shifts |
| **Miptex** | Embedded paletted texture with four pre-filtered mip levels |
| **Lightmap / luxel** | Baked brightness grid; one sample per 16×16 world units |
| **Lightstyle** | Named flicker/pulse pattern; faces carry up to four |
| **Contents** | What a region is made of (empty, solid, water, lava, …) |
| **Worldspawn** | Entity 0; the static world, always model 0 |

## Appendix B: Changes from Draft 1

| # | Draft 1 | Draft 2 | Why |
|---|---|---|---|
| 1 | Layout diagram used dotted names (`quake.bsp.types`) | Colon partitions only; explicit "no submodules" rule (§3.1) | Requirement; dotted names imply separate named modules |
| 2 | `TexInfo { Vec3 vecs[2]; float shift[2]; … }` | `float vecs[2][4]` | **Layout bug:** shifts are interleaved per vector in the file; Draft 1 misread every texture projection |
| 3 | `Model { … vis_offset; num_faces; first_face; }` | `… visleafs; first_face; num_faces;` | **Layout bug:** field order swapped, and the field is a leaf *count*, not an offset (id `bspfile.h`) |
| 4 | `#pragma pack(push,1)` | Plain structs + `static_assert` layout proofs | Non-standard pragma unnecessary; all records are naturally aligned |
| 5 | `import <cstdint>;` etc. | Global module fragment `#include`s | Header units are not portably supported in C++20 toolchains |
| 6 | Header read via `reinterpret_cast` | `memcpy` + version check with BSP2/2PSB detection | Alignment-independent; better diagnostics |
| 7 | `off + len > size` | `off > size \|\| len > size − off` | Overflow-safe on 32-bit hosts |
| 8 | `view_bytes` called twice for entities | Called once | Minor waste; also strips trailing NULs now |
| 9 | Bounds + alignment only | Semantic validation checklist, default ON (§5.4) | Catches corrupt cross-references at parse time |
| 10 | Copy/move semantics unspecified | Copy deleted, move preserves spans, `clone()`, strong-guarantee `Load` (§6.1–6.2) | Lifetime contract was the biggest unspecified hazard |
| 11 | Textures/PVS listed as "extensions" | First-class checked helpers: `textures()`, `leaf_pvs()`, `point_contents()` | They are the three things every consumer needs next |
| 12 | Usage example built `vector<byte>` from `char` iterators | `Bsp::from_file` | Draft 1 example did not compile (`byte` is not implicitly constructible from `char`) |
| 13 | `struct Vertex { Vec3 v; }` | `using Vertex = Vec3;` | Removes a pointless nesting level (`v.v.x` → `v.x`) |
| 14 | No implementation partition shown | `:detail` implementation partition (§5.6) | Demonstrates the BMI firewall; keeps internals out of the public surface |

---

## References

- **[id Software, `bspfile.h`][ref-bspfile]** (Quake source release) —
  authoritative BSP29 record layouts, contents values, and tool limits.
- **[Quake Wiki, *Quake BSP Format*][ref-quakewiki]** — format overview,
  BSP29 vs. BSP2/2PSB lineage.
- **[Max McGuire et al., *Unofficial Quake Specs v3.4*, §4 "Level Map
  Models"][ref-qspec]** — narrative descriptions of the tree, PVS RLE, texture
  naming, and lightmap rationale.

[ref-bspfile]: https://github.com/id-Software/Quake/blob/master/WinQuake/bspfile.h
[ref-quakewiki]: https://quakewiki.org/wiki/Quake_BSP_Format
[ref-qspec]: https://www.gamers.org/dEngine/quake/spec/quake-spec34/qkspec_4.htm
