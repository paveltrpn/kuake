# QuakeC entry points — when the engine calls your code

QuakeC never runs on its own. The engine calls it at specific moments. Some functions it calls **by name** — their names are fixed in `defs.qc`. Others it finds **through an entity**: the spawn function named by `.classname`, and the functions stored in `.think`, `.touch` and `.blocked`.

Before every call the engine sets the global `self`, and sometimes `other`. Inside the function, `self` is the entity the call belongs to. Verified against the engine ([sv_main.c][svmain], [sv_user.c][svuser], [sv_phys.c][svphys], [host.c][hostc], [host_cmd.c][hostcmd], [pr_edict.c][predict]) and [v101qc][v101qc].

Key points:

- Ten named functions are declared under "required prog functions" in `defs.qc`; `main` is never called.
- A map entity's `.classname` names its spawn function; `worldspawn` runs first, with `self == world`.
- Entity callbacks are `.think`, `.touch` and `.blocked`. **`.use` is not an engine callback.**
- Only `serverflags` and the sixteen `parm` values survive a level change; every other global is reset.
- `SetNewParms` runs once per client per game — not on level changes, restarts or savegame loads.
- `PutClientInServer` is also an ordinary function; v101qc calls it itself to respawn players.

## 1. Named functions

`defs.qc` declares them under the heading "required prog functions":

| Function | When called | `self` |
|---|---|---|
| `main` | Never. The engine does not call it | — |
| `StartFrame` | At the start of every server frame, before anything thinks or moves | `world` |
| `PlayerPreThink` | Every frame, for each connected client, before its think and movement | the player |
| `PlayerPostThink` | Every frame, for each connected client, after its movement | the player |
| `ClientKill` | The player uses the `kill` command and their health is above 0 | the player |
| `ClientConnect` | The client enters the level. Repeated on every level change | the player |
| `PutClientInServer` | Immediately after `ClientConnect` | the player |
| `ClientDisconnect` | A client already in the game leaves: disconnects, is kicked, or the server shuts down | the player |
| `SetNewParms` | The client connects for the first time in this game — not on a level change | not set |
| `SetChangeParms` | Just before the level change, once per client | the player |

- `main` is marked "only for testing" in `defs.qc`. In v101qc it is a list of `precache_file`/`precache_file2` calls (plus a `dprint` and a few `precache_sound` calls). The `precache_file` calls are collected by id's qcc **at compile time** for its `-copy` option and pak building; at runtime `precache_file` does nothing.
- You cannot simply delete `main`. It sits among the system globals that must match the engine, and id's qcc also refuses to finish compiling if a declared function has no body.
- `StartFrame` also sets `other` to `world`. The player functions do not set `other`.
- `ClientKill` is not called if the player is already dead. Instead the engine prints `Can't suicide -- allready dead!`.
- `SetNewParms` runs with whatever `self` happens to be. **Do not use `self` inside it.**
- `PutClientInServer` is also an ordinary function. v101qc calls it itself to respawn players in deathmatch and coop.
- `ClientDisconnect` only runs if the client had actually spawned; `self` is saved and restored around it.

`StartFrame` in `world.qc`:

```c
void() StartFrame =
{
	teamplay = cvar("teamplay");
	skill = cvar("skill");
	framecount = framecount + 1;
};
```

- The engine sets `deathmatch` and `coop` at level start, but never copies the `teamplay` and `skill` cvars into QuakeC. That is why v101qc reads them every frame itself.
- `framecount` is an ordinary QuakeC global declared further down in `defs.qc`. It counts frames for the rest of the code.

## 2. Spawn functions

On level load the engine reads the map's entity list. For each entity it fills the fields from the map's key/value pairs, then calls the QuakeC function whose name equals `classname`.

- `self` is the new entity. `time` is 1, because every level's clock starts at 1.
- The map's first entity is `worldspawn`. It becomes entity 0, `world`, so `worldspawn` runs first with `self == world`. In v101qc it precaches common sounds, sets up the light styles and sets `sv_gravity`.
- Entities whose `spawnflags` exclude them for the current skill or for deathmatch are removed **before** their spawn function runs.
- Any function with a matching name is called. `info_intermission` in `client.qc` has an empty body — it exists so the engine finds a spawn function and keeps the entity as a marker.

The engine warns about mismatches between the map and the QuakeC code:

| Console message | Cause | Result |
|---|---|---|
| `'key' is not a field` | A map key has no matching field | The key is ignored |
| `No classname for:` | The entity has no `classname` | The entity is removed |
| `No spawn function for:` | No QuakeC function named like the `classname` | The entity is removed |

Keys starting with `_` are silently discarded; the engine treats them as comments for the map tools.

## 3. Entity callbacks

These are function fields on every entity. The engine calls them if they are set.

| Field | When called | `self` | `other` |
|---|---|---|---|
| `.think` | `time` reaches `.nextthink` | the entity | `world` |
| `.touch` | The entity moves into another entity, or another moves into it | the entity | the other entity |
| `.touch` | Another entity moves overlapping it, and it is `SOLID_TRIGGER` | the trigger | the entity inside it |
| `.blocked` | A `MOVETYPE_PUSH` entity (door, platform) cannot move because something is in the way | the pusher | the blocker |

- The engine zeroes `.nextthink` before calling `.think`. To think again, the function must set a new `.nextthink`.
- When two entities collide, **both** `.touch` functions run: the mover's first, then the other's. `.touch` is skipped if its entity is `SOLID_NOT`.
- The engine saves `self` and `other` before `.touch` and restores them afterwards.
- A pusher with no `.blocked` function simply stays put until the way is clear.
- **`.use` is not an engine callback.** Only QuakeC calls it, e.g. in `SUB_UseTargets` in `subs.qc`.

## 4. One server frame

1. New network connections are accepted. A client new to the game gets `SetNewParms`.
2. Each client's messages are read. They carry movement and commands. `kill` calls `ClientKill`. The connection step `spawn` calls `ClientConnect` and then `PutClientInServer`. A departing client calls `ClientDisconnect`.
3. The world runs, unless the game is paused. In single player it is also paused while the console or menu is open.
   - `StartFrame`, with `self` and `other` both `world`.
   - Every entity, in number order — `world` is entity 0, then the client slots, then everything else:
     - **Client:** `PlayerPreThink`, then its `.think` if due, then its movement, then `PlayerPostThink`.
     - **`MOVETYPE_PUSH`:** its movement, which may call `.blocked`, then its `.think` if due.
     - **Most others:** `.think` if due, then their movement. `MOVETYPE_STEP` entities think after falling.
4. Updates are sent to the clients.

`.touch` functions run during step 3, whenever a move produces a collision or enters a trigger.

## 5. Level start and change

### A new game, started with `map`

1. Clients already in the game are disconnected, which calls `ClientDisconnect`. `serverflags` is reset to 0.
2. `progs.dat` is loaded again. Every QuakeC global returns to its compiled value.
3. The engine sets `deathmatch` or `coop`, `mapname` and `serverflags`.
4. Map entities are created: `worldspawn` first, then each spawn function in map order.
5. Two frames run so everything settles. Each calls `StartFrame` and runs every `.think` that is due. There are no clients yet.
6. A client connects. `SetNewParms` runs and the engine stores `parm1`–`parm16` for that client.
7. The client spawns. The engine clears the player entity, copies the stored values into `parm1`–`parm16`, and calls `ClientConnect` then `PutClientInServer`.

### A level change, via `changelevel`

The command is issued by the QuakeC builtin `changelevel`:

1. The engine saves `serverflags`. For each client it sets `self` to the player, calls `SetChangeParms` and stores `parm1`–`parm16`.
2. Clients are told to reconnect. The new level loads as in steps 2–5 above.
3. Each client spawns again, as in step 7. **`SetNewParms` is not called.**

Only `serverflags` and the sixteen `parm` values survive a level change. All other QuakeC globals are reset, and the player entity is cleared.

`SetChangeParms` in `client.qc`:

```c
void() SetChangeParms =
{
// remove items
	self.items = self.items - (self.items & 
	(IT_KEY1 | IT_KEY2 | IT_INVISIBILITY | IT_INVULNERABILITY | IT_SUIT | IT_QUAD) );
	
// cap super health
	if (self.health > 100)
		self.health = 100;
	if (self.health < 50)
		self.health = 50;
	parm1 = self.items;
	parm2 = self.health;
	parm3 = self.armorvalue;
	if (self.ammo_shells < 25)
		parm4 = 25;
	else
		parm4 = self.ammo_shells;
	parm5 = self.ammo_nails;
	parm6 = self.ammo_rockets;
	parm7 = self.ammo_cells;
	parm8 = self.weapon;
	parm9 = self.armortype * 100;
};
```

- Keys and powerups are taken away. Health is held between 50 and 100. The player gets at least 25 shells.
- v101qc uses `parm1`–`parm9`. `parm10`–`parm16` are free.
- `armortype` is a fraction like 0.3. It is stored multiplied by 100, and `DecodeLevelParms` multiplies it by 0.01 again.
- `SetNewParms` fills the same parms with starting values: shotgun and axe, 100 health, 25 shells. It sets `parm6` twice and never sets `parm7` — an oversight in the original.
- `PutClientInServer` calls `DecodeLevelParms`, which copies the parms back into the player's fields.

### Two more cases

- **`restart`** reloads the level without calling `SetChangeParms`. Clients get back the parms stored when the level began. v101qc uses this to respawn the player in single player.
- **Loading a saved game** restores each client's parms from the save. `SetNewParms`, `ClientConnect` and `PutClientInServer` are not called.

## 6. Gotchas

1. `main` is never called — it is a compile-time file list. But it cannot be removed: it is a system global, and qcc wants a body for every declared function.
2. `teamplay` and `skill` are not fed to QuakeC by the engine; v101qc reads the cvars in `StartFrame`.
3. `SetNewParms` has no meaningful `self` — never touch `self` there.
4. `ClientKill` is skipped when already dead; the engine prints `Can't suicide -- allready dead!` instead.
5. `ClientConnect`/`PutClientInServer` run on **every** level change; `SetNewParms` only on the first connection of the game.
6. `ClientDisconnect` only fires for clients that had spawned.
7. Spawn functions run at `time == 1`, with `worldspawn` first (`self == world`); skill/deathmatch-excluded entities are removed before their spawn function.
8. A missing spawn function or `classname` silently removes the entity, with only a console message.
9. `.use` is QuakeC-only; the engine never calls it.
10. Both `.touch` functions run on a collision, and `self`/`other` are restored afterwards — but a pusher without `.blocked` just stalls.
11. Only `serverflags` + `parm1`–`parm16` cross a level change; everything else is reset, including the player entity.
12. `SetNewParms` sets `parm6` twice and leaves `parm7` untouched — don't copy it as a template.
13. `restart` and savegame loads skip parts of the sequence: no `SetChangeParms` on restart, and no `SetNewParms`/`ClientConnect`/`PutClientInServer` on load.

## Sources

- QuakeC v1.01 sources, released by id Software under the GPL in [Quake-Tools][qtools] — `defs.qc`, `world.qc`, `client.qc`, `subs.qc`
- Engine behavior: id's Quake sources ([Quake][quake]) — [sv_main.c][svmain], [sv_user.c][svuser], [sv_phys.c][svphys], `world.c`, [host.c][hostc], [host_cmd.c][hostcmd], [pr_edict.c][predict] and `pr_cmds.c`
- `main` and `precache_file`: id's QuakeC compiler `qcc`, also in [Quake-Tools][qtools]

[qtools]: https://github.com/id-Software/Quake-Tools
[v101qc]: https://github.com/id-Software/Quake-Tools/tree/master/qcc/v101qc
[quake]: https://github.com/id-Software/Quake
[svmain]: https://github.com/id-Software/Quake/blob/master/WinQuake/sv_main.c
[svuser]: https://github.com/id-Software/Quake/blob/master/WinQuake/sv_user.c
[svphys]: https://github.com/id-Software/Quake/blob/master/WinQuake/sv_phys.c
[hostc]: https://github.com/id-Software/Quake/blob/master/WinQuake/host.c
[hostcmd]: https://github.com/id-Software/Quake/blob/master/WinQuake/host_cmd.c
[predict]: https://github.com/id-Software/Quake/blob/master/WinQuake/pr_edict.c
