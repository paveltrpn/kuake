# Ironwail simple CSQC (`csprogs.dat`) — HUD-only client QuakeC

**Client-side QuakeC (CSQC)** is QuakeC that runs on the client instead of the server. It compiles into its own `csprogs.dat` and runs in its own virtual machine with its own globals and entities. The server's `progs.dat` never sees it, and it never sees the server's variables — it knows about the game only what the engine copies into it.

**Ironwail supports one small form of CSQC: a HUD in QuakeC.** This spec describes that form, and only that form. Verified against the Ironwail 0.8.2 sources ([host.c][hostc], [pr_edict.c][predict], [sbar.c][sbarc], [gl_screen.c][glscreen], [cl_main.c][clmain]). Key points:

- Separate file, separate VM, **no shared state** with the server progs.
- **HUD only**: the engine draws the world as usual, then calls CSQC to draw a 2D status bar and scoreboard on top.
- Uses the **same system globals and fields as the server progs** (progs version 6, id system CRC **5927**).
- Only **four entry points** exist; full-CSQC modules are detected and rejected.
- The file is **client-local**: never downloaded, never compared with the server's copy, never checksummed.

## 1. Full CSQC vs simple CSQC

There are two kinds of CSQC:

- **Full CSQC** — in engines like FTEQW, QSS and DarkPlaces. The engine hands the whole frame to QuakeC: CSQC builds the 3D scene, owns client-side entities, reads input and parses its own messages from the server. It uses its own set of system globals and fields.
- **Simple CSQC** — a HUD-only interface. The engine draws the world as usual, then calls CSQC to draw a 2D status bar and scoreboard over it. It uses the **same** system globals and fields as the server's `progs.dat`.

Ironwail implements only simple CSQC. When it finds a full-CSQC module it prints `csprogs.dat - full csqc is not supported` and ignores the file.

## 2. What it can and cannot do

Ironwail looks for four CSQC entry points and nothing else. The other full-CSQC entry points are never called, and the builtins they need are not in Ironwail's table.

| Not in Ironwail | So CSQC cannot |
|---|---|
| `CSQC_UpdateView`, scene and render builtins | Draw or change the 3D view, move the camera, add models |
| `CSQC_Ent_Update`, `CSQC_Ent_Remove`; `spawn`/`remove` are server-only | Own client-side entities. The VM has only `world` |
| `CSQC_InputEvent`, `CSQC_Input_Frame` | Read keys or the mouse |
| `CSQC_ConsoleCommand` | Handle console commands. `registercommand` creates the name, but typing the command prints `gamecode not running, cannot "name"` |
| `CSQC_Parse_Event`, `CSQC_Parse_TempEntity`, `CSQC_Parse_Print`, `CSQC_Parse_CenterPrint`, `CSQC_Event_Sound` | Receive custom messages, prints or sounds from the server |
| `sound`, `traceline`, `find`, `makevectors` are server-only | Play sounds, trace, search entities or build view vectors |

What it **can** do:

- Draw pictures, text and filled rectangles in 2D.
- Read the stats the server sends, including custom ones (`getstatf`/`getstati`).
- Read player names, frags and colors for a scoreboard.
- Read and set cvars, run console commands via `localcmd`, and use the string and math builtins.

Calling a builtin that CSQC lacks is a runtime error: `unimplemented builtin`. Any CSQC runtime error ends the game with `Program error`, exactly like a server QuakeC error.

## 3. How Ironwail loads it

`CL_LoadCSProgs` in `host.c` decides whether the client gets a CSQC module:

1. If `pr_checkextension` is 0 or `cl_nocsqc` is non-zero, it stops. The engine draws its classic HUD.
2. It loads `csprogs.dat`. The file is kept if it loaded and defines `CSQC_DrawHud` **or** `CSQC_DrawScores`.
3. Otherwise it loads `progs.dat` into the client VM and keeps it if it defines `CSQC_DrawHud` — for mods that merged their HUD code into their server progs.
4. If the kept file has no `CSQC_DrawHud`, CSQC is disabled. A `csprogs.dat` with only `CSQC_DrawScores` disables CSQC, and `progs.dat` is **not** tried.
5. Otherwise it sets some globals and `world` fields, then calls `CSQC_Init`.

| Cvar | Default | Effect |
|---|---|---|
| `pr_checkextension` | 1 | 0 disables all QuakeC extensions, including CSQC |
| `cl_nocsqc` | 0 | Non-zero forbids the client from loading any CSQC module |

Both are checked only at map load; a change takes effect on the next map. Neither is saved to the config file.

A file is skipped with a console message if its header is wrong:

| Message | Reason |
|---|---|
| `csprogs.dat ABI set not supported` | Not progs version 6 |
| `csprogs.dat - full csqc is not supported` | Compiled with full-CSQC system definitions (CRC 22390) |
| `csprogs.dat - obsolete csqc is not supported` | Compiled with old DarkPlaces CSQC definitions (CRC 52195) |
| `csprogs.dat system vars are not supported` | Any other system globals or fields |

(The loader also recognizes QuakeWorld (54730), prerelease (26940), Tenebrae (32401) and Hexen II (38488 / 26905 / 14046) CRCs and prints a matching "not supported" message.)

After a skipped `csprogs.dat`, the engine still tries `progs.dat`.

## 4. When it loads and unloads

The client loads CSQC fresh **for every map**:

- When the first signon message arrives from the server — right after the server info and before the client requests the map's entities. This happens on every map start, level change, savegame load, reconnect and demo playback.
- At that moment the client state has just been cleared. Stats have not arrived yet, so `getstatf` returns 0 inside `CSQC_Init`.

`CSQC_Shutdown` runs when the client state is cleared:

- When the next server info arrives, on the next map or when connecting.
- When the local server starts a new map, before loading it.
- **Not** on quitting the game and **not** on a plain `disconnect`. After a disconnect the module stays loaded until the next map clears it.

Every load is a **new VM**. Globals start over from their compiled values, so nothing survives from one map to the next.

## 5. Server and client copies

The client loads `csprogs.dat` from its **own** game folders. Ironwail does not download it, compare it with the server's copy, or send a checksum. A client connecting to a remote server uses whatever `csprogs.dat` sits in its own `-game` folder. If the two sides disagree about custom stat numbers, the HUD shows wrong values and nothing warns about it.

## 6. Entry points

Ironwail finds these functions by name. Only `CSQC_DrawHud` is required.

| Function | Signature | When called |
|---|---|---|
| `CSQC_Init` | `void(float apilevel, string enginename, float engineversion)` | Once, after loading |
| `CSQC_DrawHud` | `void(vector virtsize, float showscores)` | Every frame, instead of the status bar |
| `CSQC_DrawScores` | `void(vector virtsize, float showscores)` | Every frame after `CSQC_DrawHud`, and during intermission |
| `CSQC_Shutdown` | `void()` | Once, before the module is cleared |

### `CSQC_Init`

Ironwail passes:

| Parameter | Value |
|---|---|
| `apilevel` | Always 0 |
| `enginename` | `"Ironwail"` |
| `engineversion` | 10000 × major + 100 × minor + patch — **802** for Ironwail 0.8.2 |

Other engines that support simple CSQC pass their own name, so check the name to detect Ironwail:

```c
void(float apilevel, string enginename, float engineversion) CSQC_Init =
{
  if (enginename == "Ironwail" && engineversion >= 802)
    dprint("Ironwail 0.8.2 or later\n");
};
```

`==` on strings compares their text. `dprint` prints only when `developer` is on.

Uplifter's `CSQC_Init` fills tables, then hides the weapon model because the HUD draws the weapon itself. From `airquake_hud.qc` in Uplifter:

```c
  // Hide the v_model since CSQC draws the weapon HUD instead
  localcmd("r_drawviewmodel 0\n");
```

### `CSQC_DrawHud`

Ironwail calls `CSQC_DrawHud` from `Sbar_Draw` on every screen draw. It **fully replaces** the classic status bar:

- The engine draws no status bar, no inventory, and no `hudstyle` layout.
- The 3D view no longer reserves space at the bottom for a status bar. Only `viewsize` below 100 shrinks it.
- `viewsize` does not clip or hide the CSQC HUD the way it clips the classic one at 110 and above. CSQC is called at any value and can read the cvar itself.
- The engine still draws the crosshair, center messages, the pause and network icons, the FPS counter and clock, the console and the menu. CSQC draws **after** the center message and **before** the console and menu.
- While the console covers the whole screen, nothing is drawn.

Parameters:

- **`virtsize`** — the HUD canvas size in virtual pixels: `virtsize_x` width, `virtsize_y` height, `virtsize_z` = 0. It is the screen size divided by the HUD scale `scr_sbarscale`, which is clamped so the width never drops below 320. Coordinates start at the top-left corner.
- **`showscores`** — 1 while the `+showscores` key (default Tab) is held, otherwise 0. It is **not** turned on when the player dies.

### `CSQC_DrawScores`

`CSQC_DrawScores` is optional. If defined, Ironwail calls it:

- Every frame, right after `CSQC_DrawHud`, with the same parameters, unless the menu is open. It is called **regardless of `showscores`**, so check `showscores` before drawing a scoreboard.
- During the end-of-level intermission, **instead of** the engine's intermission screen. `CSQC_DrawHud` is not called then. `showscores` still reflects the Tab key, so distinguish the two cases with the `intermission` global.

If it is not defined:

- In deathmatch the engine draws its own scoreboard over the CSQC HUD while Tab is held or the player is dead.
- In single player and coop, Tab draws nothing.
- During intermission the engine draws its usual intermission screen.

So an **empty** `CSQC_DrawScores` hides both the engine scoreboard and the engine intermission screen. Uplifter does exactly that:

```c
void(vector virtsize, float showscores) CSQC_DrawScores =
{
};
```

### What draws when

| Situation | What Ironwail draws |
|---|---|
| Normal play, loading plaque, new-game dialog | `CSQC_DrawHud`, then `CSQC_DrawScores` if defined and the menu is closed |
| Intermission (`svc_intermission`) | `CSQC_DrawScores` if defined, else the engine's intermission screen |
| Finale (`svc_finale`) | The engine's finale picture. No CSQC call |
| Cutscene (`svc_cutscene`) | Like normal play. The classic status bar would be hidden, but `CSQC_DrawHud` still runs |
| Console covers the screen | Nothing |

During intermission with the console or menu open, the engine takes the normal-play path.

### `CSQC_Shutdown`

Takes no parameters. Ironwail calls it once before clearing the module, at the moments listed in [§4](#4-when-it-loads-and-unloads). There is nothing to save: the next map loads a fresh VM anyway.

## 7. Globals the engine fills

CSQC has the same system globals as the server, but Ironwail writes only some of them. The rest keep their compiled values.

| Variable | Value | When set |
|---|---|---|
| `time` | The client's copy of server time | At load and before every call |
| `frametime` | Duration of the last frame in seconds | Before every draw call |
| `mapname` | Map name, e.g. `e1m1` | At load |
| `deathmatch` | 1 if the server is deathmatch, else 0. **Never 2 or 3** | At load |
| `coop` | 1 if the game is not deathmatch and has more than one player slot | At load |
| `total_monsters` | `STAT_TOTALMONSTERS` | At load |
| `total_secrets` | `STAT_TOTALSECRETS` | At load |

The server sends the totals only after CSQC has loaded, so `total_monsters` and `total_secrets` are usually 0. Read `STAT_TOTALMONSTERS` and `STAT_TOTALSECRETS` via `getstatf` instead.

`coop` is 1 on a multiplayer server where both coop and deathmatch are 0, because the server only tells the client "deathmatch" or "not deathmatch".

`self`, `other`, `skill`, `serverflags`, `teamplay` and the rest are never set.

Ironwail also fills these **extra globals** if the module declares them — with exactly these names and types, after the system globals:

| Variable | Type | Value | When set |
|---|---|---|---|
| `cltime` | float | Real engine time, independent of the server clock | Before every draw call |
| `clframetime` | float | Same as `frametime` | Before every draw call |
| `maxclients` | float | Number of player slots on the server | At load |
| `player_localnum` | float | The local player's slot, from 0 | At load |
| `player_localentnum` | float | The entity the client views from, usually the player, from 1 | Before every draw call |
| `intermission` | float | 1 during intermission | Only before the intermission `CSQC_DrawScores` |
| `intermission_time` | float | Server time when intermission started, in whole seconds | Only before the intermission `CSQC_DrawScores` |
| `view_angles` | vector | **Never written** | Never |
| `clientcommandframe` | float | **Never written** | Never |
| `servercommandframe` | float | **Never written** | Never |

"Before every draw call" means before `CSQC_DrawHud` and before the intermission `CSQC_DrawScores`. The regular `CSQC_DrawScores` runs in the same frame as `CSQC_DrawHud` and sees the same values.

`intermission` is not reset within a map. It starts at 0 again when the next map loads a new VM. `player_localnum` is a guess from the view entity — correct in normal play.

Globals named `autocvar_` followed by a cvar name work in CSQC too: the engine creates the cvar and keeps the global up to date.

## 8. The `world` entity

The CSQC VM has one entity: `world`. At load Ironwail fills some of its fields:

| Field | Value |
|---|---|
| `.solid` | `SOLID_BSP` |
| `.modelindex` | 1 |
| `.model` | The map file, e.g. `maps/e1m1.bsp` |
| `.mins`, `.maxs` | The map bounds |
| `.message` | The level title from the map's worldspawn, e.g. `the Slipgate Complex` |

`world.message` is handy as a scoreboard title.

## 9. Building `csprogs.dat`

CSQC compiles like any progs, from its own `.src` file. In FTEQCC, point at it with `-srcfile`:

```
fteqcc64 -srcfile csrc/csprogs.src
```

The output name and the source files inside the `.src` are relative to the `.src` file's folder, not the current folder. Keep CSQC sources in a separate folder, apart from the server's `progs.src`.

### System definitions

Ironwail loads CSQC with the same check as the server progs: the file must be **progs version 6**, and the CRC of its system definitions must be **5927** — id's value. So the standard system globals and fields must compile first, exactly as in `defs.qc`, down to `void end_sys_fields;`. Full-CSQC definitions, as used by FTEQW and QSS, have a different CRC and Ironwail rejects them.

Two ways to get them:

1. Include the server's `defs.qc`. It declares server entry points like `StartFrame` without bodies, which FTEQCC rejects in a CSQC build — wrap it in `#pragma noref 1` / `#pragma noref 0`, as in the example below.
2. Use an extensions file that declares the system block for simple CSQC, as Uplifter does.

### `CSQC` and `CSQC_SIMPLE`

FTEQCC does not define `CSQC` or `CSQC_SIMPLE` itself. They are conventions of the extensions files that QSS and FTEQW generate with the `pr_dumpplatform` command: `CSQC` selects the client-side parts, `CSQC_SIMPLE` selects the simple HUD interface with the standard system block. Ironwail has no `pr_dumpplatform` command. From `qsextensions.qc` in Uplifter, generated by QSS 0.94.1:

```c
#if !defined(CSQC) && !defined(SSQC) && !defined(MENU)
#define CSQC
#ifndef CSQC_SIMPLE
#define CSQC_SIMPLE
#endif
#endif
```

If neither `CSQC` nor `SSQC` is defined, the file defines both names itself. Further down, `#if defined(CSQC_SIMPLE) || defined(SSQC)` guards the standard system globals and fields — without `CSQC_SIMPLE` a CSQC build gets no system block and would need full-CSQC definitions. You can also pass them on the command line: `-DCSQC -DCSQC_SIMPLE`.

The QSS extensions file declares many builtins that Ironwail lacks. Check every builtin against [§2](#2-what-it-can-and-cannot-do) before using it.

### Uplifter's build

Uplifter keeps server code in `src/` and CSQC in `csrc/`. Its `csprogs.src`:

```
../csprogs.dat

qsextensions.qc
airquake_hud.qc
```

Its `build.bat` compiles both progs in turn:

```bat
"%FTEQCC%" -src "%HERE%src"
"%FTEQCC%" -srcfile "%HERE%csrc\csprogs.src"
```

`-src` compiles `progs.src` in the given folder into `progs.dat`; `-srcfile` compiles `csprogs.src` into `csprogs.dat`, into the mod folder above `csrc`. The script then copies both files into the game folder and launches Ironwail with `-game uplifter`.

## 10. Minimal CSQC

An example, not taken from any mod. It shows the player's health at the bottom left and the level title while Tab is held. It compiles with FTEQCC against `defs.qc` from v101qc without warnings.

Folders:

```
mymod/src/progs.src
mymod/src/defs.qc
mymod/src/... the rest of the server code
mymod/csrc/csprogs.src
mymod/csrc/csdefs.qc
mymod/csrc/hud.qc
```

`csrc/csprogs.src`:

```
../csprogs.dat

csdefs.qc
hud.qc
```

`csrc/csdefs.qc`:

```c
// Example: CSQC definitions for Ironwail.

// The system globals and fields, shared with the server's progs.
#pragma noref 1
#include "../src/defs.qc"
#pragma noref 0

// Builtins the HUD needs that defs.qc lacks (numbers from Ironwail's builtin table).
float(float stnum, optional float firstbit, optional float bitcount) getstatf = #331;
float(vector position, vector size, vector rgb, float alpha, optional float drawflag) drawfill = #323;
float(vector position, string text, vector size, vector rgb, float alpha, float drawflag) drawstring = #326;
string(string s1, ...) strcat = #115;
```

`csrc/hud.qc`:

```c
// Example: a minimal Ironwail CSQC HUD.

const float STAT_HEALTH = 0;

void(float apilevel, string enginename, float engineversion) CSQC_Init =
{
  if (enginename == "Ironwail")
    dprint(strcat("CSQC on Ironwail ", ftos(engineversion), "\n"));
};

void(vector virtsize, float showscores) CSQC_DrawHud =
{
  local vector pos;

  pos_x = 16;
  pos_y = virtsize_y - 24;
  drawfill(pos - '4 4 0', '120 16 0', '0 0 0', 0.5, 0);
  drawstring(pos, strcat("Health ", ftos(getstatf(STAT_HEALTH))), '8 8 0', '1 1 1', 1, 0);

  if (showscores)
    drawstring('16 16 0', world.message, '8 8 0', '1 1 1', 1, 0);
};
```

Notes:

- `#pragma noref 1` silences FTEQCC's warnings about the server entry points in `defs.qc` that have no bodies here. `defs.qc` still provides the system block, so the CRC is 5927.
- `ftos` and `dprint` come from `defs.qc`. It also declares builtins like `spawn`, but CSQC cannot call them.
- `STAT_HEALTH` is stat 0.
- `pos` is built from `virtsize`, so the rectangle stays at the bottom left at any resolution and HUD scale.
- There is no `CSQC_DrawScores`, so in deathmatch the engine's scoreboard still appears on Tab.

Compile from `mymod`:

```
fteqcc64 -srcfile csrc/csprogs.src
```

If you want a full-featured HUD to start from, the simple-CSQC status bar from the QSS DevKit also works in Ironwail.

## 11. Distribution

Put `csprogs.dat` in the mod folder, next to `progs.dat`:

```
quake/ironwail.exe
quake/id1/
quake/mymod/progs.dat
quake/mymod/csprogs.dat
```

Ironwail finds it through the normal search path, so it can also live inside the mod's pak files. Every player needs the same `csprogs.dat`, including clients connecting to a server — nothing is downloaded or verified. Ironwail's Mods menu shows a folder that contains only a `csprogs.dat`. Players who want the classic HUD back can set `cl_nocsqc 1` before loading a map.

## 12. Gotchas

1. **HUD only.** Full-CSQC modules are rejected; only four entry points exist. No 3D, no input, no client entities, no custom server messages.
2. The system block must match the **server's** (version 6, CRC 5927). Full-CSQC definitions will not load.
3. A `csprogs.dat` with only `CSQC_DrawScores` disables CSQC entirely — `progs.dat` is not tried after it.
4. Fresh VM per map; nothing persists. `CSQC_Shutdown` is not called on quit or plain disconnect.
5. Stats are 0 in `CSQC_Init`; the `total_monsters`/`total_secrets` globals are usually 0 — use `getstatf`.
6. `coop` is 1 on any non-deathmatch multiplayer server; `deathmatch` is never 2 or 3.
7. `CSQC_DrawScores` runs every frame regardless of Tab; during intermission it replaces the engine screen — distinguish via the `intermission` global. An empty `CSQC_DrawScores` hides the engine scoreboard and intermission screen.
8. The file is client-local: no download, no checksum. Mismatched custom stat numbers silently show wrong values.
9. `viewsize` does not clip the CSQC HUD, and the 3D view no longer reserves status-bar space.
10. Missing builtins raise `unimplemented builtin`, and any runtime error kills the game with `Program error`. `registercommand` names exist but cannot run.
11. `pr_checkextension` / `cl_nocsqc` are read only at map load and are not archived.
12. `intermission`/`intermission_time` are set only before the intermission `CSQC_DrawScores`; `view_angles`, `clientcommandframe`, `servercommandframe` are declared but never written.

## Sources

- [Ironwail 0.8.2 sources][ironwail]: `host.c` (`CL_LoadCSProgs`, `Host_ClearMemory`, `cl_nocsqc`), `cl_main.c` (`CL_ClearState`, `CL_SignonReply`), `cl_parse.c`, `pr_edict.c` (`PR_LoadProgs`, `PR_EnableExtensions`, `PR_InitBuiltins`), `pr_cmds.c` (builtin table, `pr_checkextension`), `pr_exec.c`, `progs.h`, `progdefs.q1`, `sbar.c` (`Sbar_Draw`, `Sbar_IntermissionOverlay`), `gl_screen.c` (`SCR_UpdateScreen`, `SCR_CalcRefdef`), `gl_draw.c` (`CANVAS_CSQC`), `sv_main.c` (`SV_SendServerinfo`), `host_cmd.c`, `cmd.c`, `quakedef.h`, `protocol.h`
- Uplifter mod CSQC (the QuakeBook author's mod): `csrc/csprogs.src`, `csrc/qsextensions.qc`, `csrc/airquake_hud.qc`, `build.bat`
- Original id1 QuakeC v1.01: `defs.qc` ([Quake-Tools][qtools])
- [FTEQCC][fteqcc] (git-30, 2025-09-26): command-line help and test compiles of the example
- [QSS (QuakeSpasm-Spiked][qss]): `pr_dumpplatform` extensions-file conventions, QSS DevKit simple-CSQC HUD

[ironwail]: https://github.com/andrei-drexler/ironwail
[hostc]: https://github.com/andrei-drexler/ironwail/blob/v0.8.2/Quake/host.c
[predict]: https://github.com/andrei-drexler/ironwail/blob/v0.8.2/Quake/pr_edict.c
[sbarc]: https://github.com/andrei-drexler/ironwail/blob/v0.8.2/Quake/sbar.c
[glscreen]: https://github.com/andrei-drexler/ironwail/blob/v0.8.2/Quake/gl_screen.c
[clmain]: https://github.com/andrei-drexler/ironwail/blob/v0.8.2/Quake/cl_main.c
[qtools]: https://github.com/id-Software/Quake-Tools
[fteqcc]: https://www.fteqcc.org/
[qss]: https://github.com/Shpoike/Quakespasm
