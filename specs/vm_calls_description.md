# Quake 1 QuakeC "syscalls" — the builtin functions

QuakeC has **no instruction literally called "syscall"**, but the exact equivalent
exists: **builtin functions** ("builtins" / BF). They are C functions inside the
engine that QuakeC can call — the VM→engine boundary. Verified against id's
[WinQuake pr_cmds.c][prcmds], [QuakeWorld server pr_cmds.c][qwcmds] and the official
QuakeC [defs.qc][defsqc] (all three agree on the numbering).

## How a "syscall" works

A builtin is declared in QuakeC as `name = #N;`. In `progs.dat` its `dfunction_t`
has `first_statement = -N`. When the VM hits `OP_CALLn` and sees a negative
`first_statement`, it dispatches into the engine instead of interpreting bytecode:

```
QC:  traceline(v1, v2, nomonsters, forent)
  → OP_CALL4 on function f
  → pr_functions[f].first_statement == -16
  → pr_builtins[16]()  ==  PF_traceline()   (engine C)
  → reads args from OFS_PARM0..3, writes trace_* globals / OFS_RETURN
```

- **Arguments**: `OFS_PARM0 + i*3` (3 words each, so a vector fits). `pr_argc` = N.
- **Return**: written to `OFS_RETURN` (words 1..3).
- **Variadic** builtins (`bprint`, `sprint`, `dprint`, `centerprint`) concatenate all
  string args via `PF_VarString`.
- The table `pr_builtins[]` is **engine-specific**; the numbers in `progs.dat` must
  match the engine (guarded by the version/CRC checks at load).

### Message destinations (for the `Write*` builtins)

| const | value | target |
|---|---|---|
| `MSG_BROADCAST` | 0 | unreliable, to all clients |
| `MSG_ONE` | 1 | reliable, to `msg_entity` only |
| `MSG_ALL` | 2 | reliable, to all clients |
| `MSG_INIT` | 3 | the signon/init buffer (spawn time only) |
| `MSG_MULTICAST` | 4 | (QuakeWorld) multicast set |

## Vanilla Quake 1 builtin table (#1–#78)

Gaps are reserved/removed slots. Signatures are the QuakeC prototypes.

| # | signature | description |
|---|---|---|
| 1 | `void(vector ang) makevectors` | build `v_forward`/`v_right`/`v_up` from angles |
| 2 | `void(entity e, vector o) setorigin` | move an entity and relink it into the world (the only safe teleport) |
| 3 | `void(entity e, string m) setmodel` | assign a precached model; sets `modelindex` and bbox |
| 4 | `void(entity e, vector min, vector max) setsize` | set bounding box (`mins`/`maxs`/`size`) and relink |
| 5 | — | removed (was `setabssize`) |
| 6 | `void() break` | debug breakpoint (dumps to debugger) |
| 7 | `float() random` | random float in [0, 1) |
| 8 | `void(entity e, float chan, string samp, float vol, float atten) sound` | play a sound on an entity channel |
| 9 | `vector(vector v) normalize` | unit-length vector |
| 10 | `void(string e) error` | fatal server error: dump `self`, abort |
| 11 | `void(string e) objerror` | object error: dump `self`, remove it, abort program |
| 12 | `float(vector v) vlen` | vector length |
| 13 | `float(vector v) vectoyaw` | yaw angle (degrees) of a direction |
| 14 | `entity() spawn` | allocate a new edict |
| 15 | `void(entity e) remove` | free an edict |
| 16 | `void(vector v1, vector v2, float nomonsters, entity forent) traceline` | ray trace; fills the `trace_*` globals |
| 17 | `entity() checkclient` | return a visible client for AI to target (PVS-checked, cycled) |
| 18 | `entity(entity start, .string fld, string match) find` | next entity whose string field equals `match` |
| 19 | `string(string s) precache_sound` | register a sound (spawn time only) |
| 20 | `string(string s) precache_model` | register/load a model (spawn time only) |
| 21 | `void(entity client, string s) stuffcmd` | queue console commands on a client |
| 22 | `entity(vector org, float rad) findradius` | chain of entities within a radius (via `.chain`) |
| 23 | `void(string s, ...) bprint` | broadcast print to all clients |
| 24 | `void(entity client, string s, ...) sprint` | print to one client |
| 25 | `void(string s, ...) dprint` | developer/console debug print |
| 26 | `string(float f) ftos` | float → string |
| 27 | `string(vector v) vtos` | vector → string |
| 28 | `void() coredump` | print all edicts |
| 29 | `void() traceon` | enable QC statement tracing |
| 30 | `void() traceoff` | disable tracing |
| 31 | `void(entity e) eprint` | print one edict's fields |
| 32 | `float(float yaw, float dist) walkmove` | move `self` with collision; returns success |
| 33 | — | removed |
| 34 | `float() droptofloor` | drop `self` up to 256 units onto the floor; TRUE if landed |
| 35 | `void(float style, string value) lightstyle` | set an animated lightstyle, broadcast to clients |
| 36 | `float(float v) rint` | round to nearest integer |
| 37 | `float(float v) floor` | floor |
| 38 | `float(float v) ceil` | ceil |
| 39 | — | removed |
| 40 | `float(entity e) checkbottom` | true if the entity stands on solid ground |
| 41 | `float(vector v) pointcontents` | `CONTENT_*` at a point |
| 42 | — | removed |
| 43 | `float(float f) fabs` | absolute value |
| 44 | `vector(entity e, float speed) aim` | auto-aim shooting vector for a player |
| 45 | `float(string s) cvar` | read a console variable's value |
| 46 | `void(string s) localcmd` | queue commands into the server console buffer |
| 47 | `entity(entity e) nextent` | next non-free edict (iterate all entities) |
| 48 | `void(vector o, vector d, float color, float count) particle` | spawn a particle effect (removed in QW) |
| 49 | `void() ChangeYaw` | turn `self` toward `ideal_yaw` at `yaw_speed` |
| 50 | — | removed |
| 51 | `vector(vector v) vectoangles` | direction vector → pitch/yaw angles |
| 52 | `void(float to, float f) WriteByte` | write a byte to a client message |
| 53 | `void(float to, float f) WriteChar` | write a signed char |
| 54 | `void(float to, float f) WriteShort` | write a 16-bit short |
| 55 | `void(float to, float f) WriteLong` | write a 32-bit long |
| 56 | `void(float to, float f) WriteCoord` | write a coordinate (1/8-unit precision) |
| 57 | `void(float to, float f) WriteAngle` | write an angle (8-bit) |
| 58 | `void(float to, string s) WriteString` | write a string |
| 59 | `void(float to, entity s) WriteEntity` | write an entity number (short) |
| 60–66 | — | reserved (planned `bWrite*` broadcast variants; never used) |
| 67 | `void(float step) movetogoal` | move `self` toward `goalentity` with collision (AI) |
| 68 | `string(string s) precache_file` | no-op at runtime; used by `qcc -copy` to bundle files |
| 69 | `void(entity e) makestatic` | bake entity into the signon as static, then free it |
| 70 | `void(string s) changelevel` | change to another map |
| 71 | — | removed |
| 72 | `void(string var, string val) cvar_set` | set a console variable |
| 73 | `void(entity client, string s, ...) centerprint` | print to the center of one client's screen |
| 74 | `void(vector pos, string samp, float vol, float atten) ambientsound` | add a static ambient sound to the level signon |
| 75 | `string(string s) precache_model2` | registered-version model precache (separate index space) |
| 76 | `string(string s) precache_sound2` | registered-version sound precache |
| 77 | `string(string s) precache_file2` | registered-version file precache |
| 78 | `void(entity e) setspawnparms` | restore `parm1..16` from the client's saved spawn parms (coop) |

## QuakeWorld additions (#79–#82)

| # | signature | description |
|---|---|---|
| 79 | `void(entity killer, entity killee) logfrag` | log a frag to the server log |
| 80 | `string(entity e, string key) infokey` | read a server/client info key (`ip`, `ping`, userinfo) |
| 81 | `float(string s) stof` | string → float |
| 82 | `void(vector where, float set) multicast` | begin a multicast message to a subset of clients |

(QW also drops `particle` #48 and changes `bprint`/`sprint` to take a print-level arg.)

## Extensions (not vanilla)

The 2021 re-release and source ports add more builtins beyond #78, e.g.
`checkextension(#99)` plus named extension functions (`localsound`, `draw_*`,
`bot_*`, …). FTE/DarkPlaces define hundreds more (CSQC, file I/O, etc.). These are
**engine extensions**, not part of original Quake 1, and are queried by name.

## Gotchas

1. Numbers are an engine ABI: `progs.dat` and the engine must agree, or calls land
   on the wrong C function.
2. `precache_*` only work during spawn/loading (`ss_loading`); calling later is a run error.
3. `ftos`/`vtos` return a pointer to one static temp buffer — the result is clobbered
   by the next call.
4. `setorigin`/`setsize` relink the entity; writing `.origin` directly breaks collision.
5. `traceline`/`movetogoal`/`walkmove` return results partly through globals
   (`trace_*`), not just `OFS_RETURN`.
6. `Write*` need a valid `MSG_*` destination; `MSG_ONE` uses the global `msg_entity`.

## Sources

- [id Software: WinQuake pr_cmds.c][prcmds] (builtin bodies + dispatch table)
- [id Software: QuakeWorld server pr_cmds.c][qwcmds] (QW table + #79–82)
- [id Software: quake-rerelease-qc defs.qc][defsqc] (QuakeC declarations + numbers)
- [Quake Wiki: List of builtin functions][qwlist]

[prcmds]: https://github.com/id-Software/Quake/blob/master/WinQuake/pr_cmds.c
[qwcmds]: https://github.com/id-Software/Quake/blob/master/QW/server/pr_cmds.c
[defsqc]: https://github.com/id-Software/quake-rerelease-qc/blob/main/quakec/defs.qc
[qwlist]: https://quakewiki.org/wiki/List_of_builtin_functions
