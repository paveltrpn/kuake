# Quake 1 QuakeC VM (progs.dat, version 6)

Quake's gameplay logic isn't C — it's **QuakeC**, compiled by `qcc` into bytecode
(`progs.dat`) and run by a small interpreter in the engine ([pr_exec.c][pr_exec]).
It runs **server-side only** (in single-player, server and client share one process).
Verified against [pr_comp.h][pr_comp], [pr_exec.c][pr_exec], [pr_edict.c][pr_edict]
and [progdefs.q1][progdefs]. Key points:

- Everything is **little-endian**; the machine word is **32 bits**.
- It's **not a stack or register machine** — it's a *three-operand, memory-to-memory*
  VM: every instruction is `op(a, b, c)` where `a/b/c` are offsets into one flat
  global data array.
- **No heap, no real pointers, no runtime type checks.** Strings are immutable
  offsets; entities are indices; "locals" are fixed global slots (see below).

## progs.dat file map

```
0x00 ┌──────────────────────────────────────────────────────────┐
     │ HEADER (dprograms_t) — 60 bytes                          │
     │  version=6 | crc=5927                                    │
     │  ofs/num: statements | globaldefs | fielddefs            │
     │  ofs/num: functions  | strings     | globals             │
     │  entityfields                                            │
0x3C ├──────────────────────────────────────────────────────────┤
     │ STATEMENTS: dstatement_t × numstatements   (8 B each)    │
     │  u16 op | i16 a | i16 b | i16 c                          │
     ├──────────────────────────────────────────────────────────┤
     │ GLOBALDEFS: ddef_t × numglobaldefs         (8 B each)    │
     │ FIELDDEFS:  ddef_t × numfielddefs          (8 B each)    │
     │ FUNCTIONS:  dfunction_t × numfunctions     (36 B each)   │
     │ STRINGS:    null-terminated bytes (first = "")           │
     │ GLOBALS:    numglobals × 32-bit words                    │
     └──────────────────────────────────────────────────────────┘
```

Sections are located by the header's offsets (order in the file is not guaranteed;
the layout above is what `qcc` typically emits).

## Header — 60 bytes (`dprograms_t`)

| offset | field | meaning |
|---|---|---|
| 0x00 | `version` | always **6** (`PROG_VERSION`) |
| 0x04 | `crc` | **5927** (`PROGHEADER_CRC`) — ties progs to the engine's system vars |
| 0x08 | `ofs_statements` | bytecode offset |
| 0x0C | `numstatements` | statement 0 is reserved (error) |
| 0x10 | `ofs_globaldefs` | global variable definitions |
| 0x14 | `numglobaldefs` | |
| 0x18 | `ofs_fielddefs` | entity field definitions |
| 0x1C | `numfielddefs` | |
| 0x20 | `ofs_functions` | function table |
| 0x24 | `numfunctions` | function 0 is reserved (empty) |
| 0x28 | `ofs_strings` | string table |
| 0x2C | `numstrings` | string 0 is `""` |
| 0x30 | `ofs_globals` | initial global data |
| 0x34 | `numglobals` | number of 32-bit words |
| 0x38 | `entityfields` | 32-bit words per entity (`entvars`) |

## Records

```c
dstatement_t { unsigned short op; short a, b, c; }   // 8 B — one instruction
ddef_t       { unsigned short type, ofs; int s_name; } // 8 B — global/field def
dfunction_t  { int first_statement;  // <0 → builtin number = -first_statement
               int parm_start;       // word offset of this function's locals
               int locals;           // total words of parms + locals
               int profile;          // runtime counter
               int s_name, s_file;   // string-table offsets
               int numparms; byte parm_size[8]; }      // 36 B
```

`type` carries the flag `DEF_SAVEGLOBAL = 0x8000` (global is written to savegames).

## Data model & types

Every value lives in a 32-bit slot (`eval_t` union: string / float / vector[3] /
function / int / edict). A **vector occupies 3 consecutive slots**; everything else
is 1 slot. Types (`etype_t`):

| # | type | words | meaning |
|---|---|---|---|
| 0 | `ev_void` | 1 | — |
| 1 | `ev_string` | 1 | offset into the string table (immutable) |
| 2 | `ev_float` | 1 | IEEE-754 float (also used as int/bool) |
| 3 | `ev_vector` | 3 | x, y, z in consecutive slots |
| 4 | `ev_entity` | 1 | edict index |
| 5 | `ev_field` | 1 | word offset into an entity's `entvars` |
| 6 | `ev_function` | 1 | function index |
| 7 | `ev_pointer` | 1 | address produced by `OP_ADDRESS` |

## Global memory layout

```
global data word offsets:
┌────────┬──────────┬────────────────┬──────────────────────┐
│   0    │   1..3   │     4..27      │        28 ...        │
│  NULL  │  RETURN  │  PARM0..PARM7  │   globals + locals   │
│        │ 3 words  │  8 × 3 words   │     program data     │
└────────┴──────────┴────────────────┴──────────────────────┘
```

- `OFS_NULL=0`, `OFS_RETURN=1` (3 words), `OFS_PARM0=4` … `OFS_PARM7=25`
  (each parameter reserves **3 words** so it can hold a vector). Globals start at 28.
- **The locals quirk:** a function's locals/params are *not* stack-allocated at
  runtime — they sit at a **fixed** offset (`parm_start`) in the global array.
  To allow recursion/reentrancy, `PR_EnterFunction` saves the previous contents of
  that fixed region onto a separate `localstack` and restores them on return.

## Instruction set (66 opcodes)

```
one statement (8 bytes):
┌──────────┬────────┬────────┬────────┐
│ u16 op   │ i16 a  │ i16 b  │ i16 c  │
│ 2 B      │ 2 B    │ 2 B    │ 2 B    │
└──────────┴────────┴────────┴────────┘
a, b, c = signed 32-bit-word offsets into the global array; c is usually the result.
```

| ops | mnemonics | purpose |
|---|---|---|
| 0 | `DONE` | end / no-op |
| 1–9 | `MUL_F/V/FV/VF`, `DIV_F`, `ADD_F/V`, `SUB_F/V` | float/vector arithmetic |
| 10–19 | `EQ_*`, `NE_*` (F,V,S,E,FNC) | equality / inequality |
| 20–23 | `LE GE LT GT` | ordering |
| 24–29 | `LOAD_F/V/S/ENT/FLD/FNC` | entity field → global |
| 30 | `ADDRESS` | entity + field → pointer |
| 31–36 | `STORE_*` | global → global |
| 37–42 | `STOREP_*` | global → `*pointer` (entity field) |
| 43 | `RETURN` | copy 3 words to `OFS_RETURN`, leave function |
| 44–48 | `NOT_*` | logical negation |
| 49–50 | `IF`, `IFNOT` | conditional branch (signed offset in `b`) |
| 51–59 | `CALL0 … CALL8` | call with N arguments |
| 60 | `STATE` | animation state (see below) |
| 61 | `GOTO` | unconditional branch (offset in `a`) |
| 62–63 | `AND OR` | logical |
| 64–65 | `BITAND BITOR` | bitwise |

## Execution model

- **Interpreter loop** (`PR_ExecuteProgram`): fetch statement, resolve
  `a/b/c = &pr_globals[st->a/b/c]`, `switch(op)`. A **runaway guard** aborts after
  100000 statements per call ("runaway loop error").
- **Call stack**: `pr_stack[32]` of `{statement, function}`; overflow → run error.
- **Locals stack**: `localstack[2048]` words used only to save/restore the fixed
  locals region on entry/exit (see the quirk above).
- **Calls**: arguments are written to `OFS_PARM0..7`, then `OP_CALLn` enters the
  callee (params copied into its `parm_start`). Return value comes back in
  `OFS_RETURN`.
- **Builtins**: if `first_statement < 0`, it's an engine C function —
  `pr_builtins[-first_statement]()` (e.g. `spawn`, `traceline`, `sound`, `dprint`).
- **`OP_STATE`**: sets `self.frame = a`, `self.think = b`,
  `self.nextthink = time + 0.1` → the 10 fps animation/state primitive.
- **Errors**: `PR_RunError` prints the offending statement + a stack trace, then
  aborts via `Host_Error`.

## Engine integration

- The engine drives QC through entry points stored in globals: `main`, `StartFrame`,
  `PlayerPreThink`, `PlayerPostThink`, `ClientConnect`, `PutClientInServer`,
  `ClientDisconnect`, `ClientKill`, `SetNewParms`, `SetChangeParms`.
- **Entities = edicts**, each with an `entvars_t` block (`origin`, `velocity`,
  `angles`, `frame`, `health`, `think`, `nextthink`, `touch`, `use`, …),
  `entityfields` words long. Map entities (the BSP `ENTITIES` lump) are parsed and
  their `classname` selects a same-named spawn function, called with `self` = entity.
- Per-entity `think`/`touch`/`use`/`blocked` callbacks are scheduled via `nextthink`
  or triggered by collision/interaction.
- **Loading** (`PR_LoadProgs`): byte-swap, check `version == 6` and `crc == 5927`,
  set up section pointers, compute `pr_edict_size = entityfields*4 + edict overhead`.

## Gotchas

1. Memory-to-memory, not stack/register: operands are global word offsets; there is
   no operand stack. `c` is normally the destination.
2. Locals are fixed global slots; recursion works only via the 2048-word
   save/restore `localstack` — deep recursion overflows it.
3. No runtime bounds/type checking — a bad offset can corrupt engine memory; types
   are implied only by the opcode.
4. Vectors take 3 words; every parameter reserves 3 slots (`OFS_PARM0=4`, step 3).
5. Strings are immutable table offsets; there is no heap or runtime string building
   (builtins return temporary strings).
6. `crc=5927` locks the progs to the engine's system-variable layout; changing system
   vars requires a matching engine (source ports usually relax this check).
7. Statement 0 / function 0 / string 0 are reserved (error / empty / `""`).
8. Server-only: the client never executes QuakeC.

## Sources

- [id Software: pr_comp.h][pr_comp] (header, records, types, opcodes)
- [id Software: pr_exec.c][pr_exec] (interpreter, call/locals stacks, builtins)
- [id Software: pr_edict.c][pr_edict] (PR_LoadProgs, entities, CRC check)
- [id Software: progdefs.q1][progdefs] (PROGHEADER_CRC, globalvars_t, entvars_t)
- [id Software: Quake-Tools][qtools] (the `qcc` QuakeC compiler)

[pr_comp]: https://github.com/id-Software/Quake/blob/master/WinQuake/pr_comp.h
[pr_exec]: https://github.com/id-Software/Quake/blob/master/WinQuake/pr_exec.c
[pr_edict]: https://github.com/id-Software/Quake/blob/master/WinQuake/pr_edict.c
[progdefs]: https://github.com/id-Software/Quake/blob/master/WinQuake/progdefs.q1
[qtools]: https://github.com/id-Software/Quake-Tools
