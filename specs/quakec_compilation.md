# Compiling QuakeC — `progs.src`, `progs.dat` and the compilers

The engine does not read `.qc` files. The compiler builds them all into a single file, **`progs.dat`**, and the engine loads that. Which files to read, and in what order, comes from the list in **`progs.src`**. Verified against id's compiler ([qcc.c][qccc], [pr_comp.c][prcomp], [readme.txt][readme]), the engine ([pr_edict.c][predict], [sv_main.c][svmain], [common.c][commonc]) and FTEQCC ([qccmain.c][qccmain]).

Key points:

- `progs.src`: first word is the output file, every later word is a source file, compiled in order.
- Compilation is **one pass, top to bottom** — a name must be declared before it is used.
- `defs.qc` must come first: its two system blocks are matched against the engine by a **CRC (5927)**.
- The output goes in a mod folder next to `id1`, and you run the engine with `-game`.
- The engine reloads `progs.dat` at every map start — recompile, then restart the map.
- id's `qcc` and modern **FTEQCC** read the same `progs.src` format, but resolve the output path differently.

## 1. `progs.src`

The start of `progs.src` in v101qc:

```
../progs.dat

defs.qc
subs.qc
fight.qc
ai.qc
combat.qc
items.qc
weapons.qc
world.qc
client.qc
player.qc
monsters.qc
doors.qc
buttons.qc
triggers.qc
plats.qc
misc.qc
```

Further down the file lists the monster files, and it ends with lines like `tarbaby.qc // registered`.

- The **first word** is the output file. `../progs.dat` puts it in the parent folder.
- Every following word is a source file. The compiler processes them in the order listed.
- Words are separated by spaces or newlines. Blank lines do not matter.
- `//` starts a comment that runs to the end of the line.

## 2. Order matters

The compiler reads the files once, top to bottom. A name must be declared before code uses it, or id's qcc stops with an error like `file:line:Unknown value "name"`.

If a function is defined in a later file, declare it without a body first. The start of `client.qc`:

```c
// prototypes
void () W_WeaponFrame;
void() W_SetCurrentAmmo;
void() player_pain;
void() player_stand1;
void (vector org) spawn_tfog;
void (vector org, entity death_owner) spawn_tdeath;
```

- `player_pain` and `player_stand1` are defined in `player.qc`; `spawn_tfog` and `spawn_tdeath` in `triggers.qc`. Both files come after `client.qc` in `progs.src`.
- The two `W_` functions are already defined in `weapons.qc`, earlier in the list. Redeclaring a name is fine as long as the type is the same.
- **Every declared function needs a body somewhere.** If none appears, id's qcc prints `function name was not defined` and stops with `compilation errors`.

## 3. `defs.qc` goes first

Some globals and fields the engine reads directly, **by position**. `defs.qc` declares them in two blocks:

- **System globals**, from `self` to the marker `void end_sys_globals;` — including `time`, `parm1`–`parm16` and the entry points such as `StartFrame`.
- **System fields**, from `.modelindex` to the marker `void end_sys_fields;` — including `.origin`, `.think` and `.health`.

The engine has the same lists built in, as two C structures. Compiler and engine check them against each other with a checksum:

1. On every compile, id's qcc writes both blocks into a C header, **`progdefs.h`** (`globalvars_t` and `entvars_t`).
2. It computes a 16-bit CRC of that header and stores it in `progs.dat`.
3. Loading `progs.dat`, the engine compares that CRC with its own `PROGHEADER_CRC` — **5927** in the id engine.
4. If they differ, the engine exits with `progs.dat system vars have been modified, progdefs.h is out of date`.

Therefore:

- **Put `defs.qc` first** in `progs.src`. Any global or field declared earlier would land inside the system blocks.
- **Never add, remove, rename, retype or reorder** anything above `end_sys_globals` or `end_sys_fields`. Even a name change changes the CRC.
- Add your own globals and fields **after `end_sys_fields`**. That is what v101qc does: the rest of `defs.qc` holds constants, globals and fields the engine never reads.

## 4. Where `progs.dat` goes

A mod is a folder next to `id1`. id's qcc readme suggests this layout:

```
/quake/quake.exe
/quake/id1/
/quake/mygame/progs.dat
/quake/mygame/progs/progs.src
/quake/mygame/progs/world.qc
/quake/mygame/progs/client.qc
/quake/mygame/progs/... etc ...
```

Compile inside `mygame/progs`. Because `progs.src` names `../progs.dat`, the result lands in `mygame`. Then run Quake with the folder name:

```
quake -game mygame
```

- The engine looks in `mygame` first and falls back to `id1`. It finds your new `progs.dat` and takes everything else from `id1`.
- The console command `path` prints the search order.
- **`-game` requires the registered version.** The shareware version exits with `You must have the registered version to use modified games`.

## 5. When the engine loads it

The engine loads `progs.dat` at **every map start**, before it creates any entity. After recompiling, restart the map to pick up the new code.

Problems with the file stop the engine before the map loads:

| Message | Cause |
|---|---|
| `PR_LoadProgs: couldn't load progs.dat` | No `progs.dat` in the game folders |
| `progs.dat has wrong version number (N should be 6)` | Not a Quake progs file |
| `progs.dat system vars have been modified, progdefs.h is out of date` | System globals or fields do not match |

Mismatches between the map and your code show up later, while entities are created, as console messages like `'key' is not a field` and `No spawn function for:`.

## 6. id's `qcc`

This is the compiler id Software used. Run it in the folder containing `progs.src`:

```
qcc
```

- `qcc -src <directory>` reads `progs.src` (and the source files) from another folder. **The output path is still resolved from the folder you run qcc in.**
- `qcc -help` (or `-?`) lists the options; it also has `-copy <srcdir> <destdir>`, `-pak <srcdir> <packfile>` and `-bspmodels <gamedir>` for data-tree work.
- It prints `outputfile: <name>`, then `compiling <name>` for each file.
- Errors print as `file:line:message`. qcc recovers by skipping to the next global definition, finishes the current file, then stops. More than 10 errors abort earlier.
- It writes `progdefs.h` into the current folder. That file is only of interest to engine programmers.

## 7. FTEQCC

FTEQCC is a modern QuakeC compiler, part of the FTEQW project. It reads the same `progs.src` format and is run the same way:

```
fteqcc
```

- It looks for `progs.src` in the current folder. If a **`preprogs.src`** is there, it uses that instead.
- `-src <directory>` reads `progs.src` from another folder; `-srcfile <path>` names the starting `.src` explicitly. Unlike id's qcc, the output name inside the `.src` is resolved relative to the `.src` file's folder.
- `-o <file>` overrides the output path.
- `-O0` disables optimisations; `-O1`, `-O2` and `-O3` enable progressively more (`-O2` may change some behaviour, `-O3` is experimental).
- `-Wall` turns on a large number of warnings.
- `-T<target>` selects the output format — `q1`, `h2`, `qtest`, `fte_5768`, `dp`, `kk7`. The default is the standard Quake format the id engine understands.
- `-help` lists the main options.

If the program grows too large for the standard format, FTEQCC switches format and prints a message beginning **`Forcing target to`**. The id engine rejects such a file with the wrong-version-number error.

There is also a GUI build, **`fteqccgui`**, which can debug code in FTEQW. The full manual is linked from the FTE tools readme: [FTEQCC documentation][fteqccdoc].

## 8. Gotchas

1. The engine never reads `.qc` — only `progs.dat`. Recompile, then restart the map.
2. `progs.src` order is compilation order: declare before use, or prototype.
3. Every declared function needs a body, or qcc fails with `function … was not defined`.
4. `defs.qc` must be first, and nothing above `end_sys_globals` / `end_sys_fields` may change — even a rename breaks the CRC.
5. Add new globals and fields **after** `end_sys_fields`, never inside the system blocks.
6. id's qcc resolves the output path from the working directory; FTEQCC resolves it from the `.src` folder. `-o` overrides it in FTEQCC.
7. `-game` needs the registered version; `path` shows the search order.
8. FTEQCC silently prefers `preprogs.src` over `progs.src` when both exist.
9. A `Forcing target to` message means the output is no longer id-compatible — the engine will reject it.
10. `progdefs.h` is a by-product for engine developers, not something you edit.

## Sources

- QuakeC v1.01 sources, released by id Software under the GPL in [Quake-Tools][qtools] — `progs.src`, `defs.qc`, `client.qc`
- id's QuakeC compiler `qcc` and its readme, also in Quake-Tools — [qcc.c][qccc], [pr_comp.c][prcomp], [readme.txt][readme]
- Load-time checks and game folders: id's Quake engine sources ([Quake][quake]) — [pr_edict.c][predict], [sv_main.c][svmain], [common.c][commonc] and `progdefs.h`
- FTEQCC: the FTEQW sources ([fteqw][fteqw]) — [engine/qclib/qccmain.c][qccmain] and [ftetools_readme.txt][ftetools]

[qtools]: https://github.com/id-Software/Quake-Tools
[qccc]: https://github.com/id-Software/Quake-Tools/blob/master/qcc/qcc.c
[prcomp]: https://github.com/id-Software/Quake-Tools/blob/master/qcc/pr_comp.c
[readme]: https://github.com/id-Software/Quake-Tools/blob/master/qcc/readme.txt
[quake]: https://github.com/id-Software/Quake
[predict]: https://github.com/id-Software/Quake/blob/master/WinQuake/pr_edict.c
[svmain]: https://github.com/id-Software/Quake/blob/master/WinQuake/sv_main.c
[commonc]: https://github.com/id-Software/Quake/blob/master/WinQuake/common.c
[fteqw]: https://github.com/fte-team/fteqw
[qccmain]: https://github.com/fte-team/fteqw/blob/master/engine/qclib/qccmain.c
[ftetools]: https://github.com/fte-team/fteqw/blob/master/ftetools_readme.txt
[fteqccdoc]: https://fte.triptohell.info/moodles/fteqcc/README.html
