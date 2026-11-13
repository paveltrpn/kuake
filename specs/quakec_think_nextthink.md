# QuakeC `.think` and `.nextthink` — deferred execution

Every entity has a `.think` function and a `.nextthink` time. When game time reaches `nextthink`, the engine calls `think`. QuakeC uses this for everything that happens later: animation, delayed removal, item respawns and monster AI. Verified against the engine ([sv_phys.c][svphys], [host.c][hostc], [pr_exec.c][prexec], [pr_edict.c][predict]) and [v101qc][v101qc].

Key points:

- `think` runs **once**. To run again, the function must set `nextthink` again.
- An entity thinks **at most once per frame**, and may think up to one frame early.
- `nextthink` ≤ 0 means "never think". New entities start at 0; `remove` sets -1.
- Inside `think`, the global `time` is the **scheduled** time, not the real one.
- `MOVETYPE_PUSH` movers use their own clock, `.ltime`, and see the **current** time instead.
- Setting `think` without `nextthink` does nothing at all.
- Never `remove(self)` inside a touch function — defer it through `think`.

## 1. The two fields

Both are declared in `defs.qc`:

```c
.void()	touch;
.void()	use;
.void()	think;
.void()	blocked;	// for doors or plats, called when can't push other

.float	nextthink;
```

`.think` holds a function. `.nextthink` is a time in seconds, on the same clock as the global `time`.

## 2. When the engine runs `think`

Every server frame the engine walks all entities. For each entity except `MOVETYPE_PUSH` movers (see [§7](#7-movers-and-ltime)), it checks `nextthink`:

| `nextthink` | What happens |
|---|---|
| 0 or less | Nothing. The entity does not think |
| Later than the end of this frame | Nothing yet |
| At or before the end of this frame, or in the past | The engine calls `think` |

Before calling `think` the engine:

1. Sets `nextthink` to 0.
2. Sets the global `time` to `nextthink`, or to the current time if `nextthink` is already in the past.
3. Sets `self` to the entity and `other` to `world`.

Consequences:

- **`think` runs once.** To run again, the function must set `nextthink` again.
- An entity thinks at most once per frame.
- `think` may run up to one frame early. Inside it, `time` is the scheduled time, not the real one. That is why `self.nextthink = time + 0.1` gives steps of exactly 0.1 seconds. The engine normally keeps frames no longer than 0.1 seconds, so such a chain does not drift.
- For most movetypes the entity thinks **before** it moves in that frame. If `think` removes the entity, the movement is skipped. `MOVETYPE_STEP` monsters think **after** falling.
- Players think between `PlayerPreThink` and `PlayerPostThink`.
- If `nextthink` comes due and `think` is empty, the engine stops the server with `PR_ExecuteProgram: NULL function`. **Always set both fields.**

## 3. The 0.1-second idiom

A delay of 0.1 seconds is the usual step. `monster_use` in `monsters.qc` delays the monster's reaction by one step:

```c
// delay reaction so if the monster is teleported, its sound is still
// heard
	self.enemy = activator;
	self.nextthink = time + 0.1;
	self.think = FoundTarget;
```

`FoundTarget` runs on the next think, 0.1 seconds later.

Frame functions set `nextthink = time + 0.1` for you.

Other delays work the same way. `StartItem` in `items.qc` waits a little longer:

```c
void() StartItem =
{
	self.nextthink = time + 0.2;	// items start after other solids
	self.think = PlaceItem;
};
```

## 4. `nextthink` values

| Value | Effect |
|---|---|
| 0 | Never thinks. New entities start at 0 |
| Negative, e.g. -1 | Never thinks. `remove` sets -1 |
| Positive, in the past | Thinks next frame, with `time` equal to the current time |
| In the future | Thinks when `time` reaches it |

`walkmonster_start` in `monsters.qc` relies on the "in the past" rule:

```c
void() walkmonster_start =
{
// delay drop to floor to make sure all doors have been spawned
// spread think times so they don't all happen at same time
	self.nextthink = self.nextthink + random()*0.5;
	self.think = walkmonster_start_go;
	total_monsters = total_monsters + 1;
};
```

- A new monster's `nextthink` is 0, so here it gets a value from 0 to 0.5.
- The engine creates map entities at server time **1.0**, so that value is already in the past. Every monster placed on the map runs `walkmonster_start_go` in the very first frame, despite the comment.
- `random()` can return exactly 0. Then `nextthink` stays 0 and that monster never starts. The probability is **1 in 32768**.

Setting `think` without `nextthink` does nothing. `armor_touch` in `items.qc` sets `nextthink` only in deathmatch:

```c
	self.solid = SOLID_NOT;
	self.model = string_null;
	if (deathmatch == 1)
		self.nextthink = time + 20;
	self.think = SUB_regen;
```

In single player `SUB_regen` never runs, and the armor does not come back.

## 5. Deferred removal

`SUB_Remove` in `subs.qc` simply removes `self`:

```c
void() SUB_Remove = {remove(self);};
```

Used as a `think`, it deletes the entity after a delay. `DropBackpack` in `items.qc` makes the backpack vanish after two minutes:

```c
	item.nextthink = time + 120;	// remove after 2 minutes
	item.think = SUB_Remove;
```

The same trick removes an entity from inside a touch function. `multi_trigger` in `triggers.qc` explains why:

```c
	if (self.wait > 0)
	{
		self.think = multi_wait;
		self.nextthink = time + self.wait;
	}
	else
	{	// we can't just remove (self) here, because this is a touch function
		// called wheil C code is looping through area links...
		self.touch = SUB_Null;
		self.nextthink = time + 0.1;
		self.think = SUB_Remove;
	}
```

- A trigger with `wait` re-arms itself through `multi_wait`.
- A one-shot trigger cannot safely remove itself during a touch, as the comment says. It clears its touch function and removes itself 0.1 seconds later.

## 6. Think chains

A think can set the next think, so entities run sequences. The rocket explosion in `weapons.qc` plays a sprite and removes itself:

```c
void() BecomeExplosion =
{
	self.movetype = MOVETYPE_NONE;
	self.velocity = '0 0 0';
	self.touch = SUB_Null;
	setmodel (self, "progs/s_explod.spr");
	self.solid = SOLID_NOT;
	s_explode1 ();
};
```

- `s_explode1`–`s_explode6` are frame functions. Each shows a frame and schedules the next one 0.1 seconds later.
- `s_explode6` hands over to `SUB_Remove`.

Monster animations are longer chains of the same kind. Each monster keeps the first function of each animation in its `th_` fields, e.g. `th_run`. A chain can end in three ways:

1. **Loop back to the start**, like the soldier's run cycle.
2. **Point at itself** on the last frame. `army_die10` in `soldier.qc` keeps showing its frame every 0.1 seconds:

```c
void()	army_die9	=[	$death9,	army_die10	] {};
void()	army_die10	=[	$death10,	army_die10	] {};
```

3. **Stop thinking.** `PlayerDead` in `player.qc` sets `self.nextthink = -1` on the last frame of the player's death animation.

## 7. Movers and `ltime`

`MOVETYPE_PUSH` entities — doors, platforms and trains — follow different rules. Their `nextthink` is measured against their own clock, `.ltime`, not against `time`.

| Rule | Ordinary entities | `MOVETYPE_PUSH` movers |
|---|---|---|
| Clock | `time` | `.ltime`, which advances with the object's own movement |
| Thinks when | `nextthink` falls in the current frame | `.ltime` passes `nextthink` during this frame's movement |
| `time` inside think | The scheduled time | The current time |

- `.ltime` grows every frame while the object has a later `nextthink`, whether it is moving or standing still. While the object is **blocked**, it stays put.
- The object moves only up to its `nextthink`. If `nextthink` is not later than `.ltime` — including 0 and -1 — the object does not move at all and `.ltime` stays put.
- Before the call the engine still sets `nextthink` to 0, `self` to the object and `other` to `world`.

`SUB_CalcMove` in `subs.qc` starts a move by setting both the velocity and the think time:

```c
// set nextthink to trigger a think when dest is reached
	self.nextthink = self.ltime + traveltime;

// scale the destdelta vector by the time spent traveling to get velocity
	self.velocity = vdestdelta * (1/traveltime);	// qcc won't take vec/float
```

When `.ltime` reaches the arrival time, the engine calls `SUB_CalcMoveDone`:

```c
void()	SUB_CalcMoveDone =
{
	setorigin(self, self.finaldest);
	self.velocity = '0 0 0';
	self.nextthink = -1;
	if (self.think1)
		self.think1();
};
```

- `setorigin` puts the object exactly at the destination.
- `self.nextthink = -1` stops the clock until a new move sets a new think time.
- `self.think1` is the function the caller passed to `SUB_CalcMove`. For a door going up, `door_go_up` in `doors.qc` passes `door_hit_top`.

## 8. Gotchas

1. `think` is one-shot — the engine zeroes `nextthink` before calling. Re-arm it or the chain stops.
2. Setting `think` without `nextthink` does nothing; setting `nextthink` without `think` is a fatal `PR_ExecuteProgram: NULL function`.
3. `nextthink` ≤ 0 never fires — 0 on new entities, -1 after `remove`.
4. Inside `think`, `time` is the scheduled time (pushers excepted), so `time + 0.1` chains keep exact 0.1 s steps.
5. A think may fire up to a frame early, and at most once per frame.
6. Think runs before movement for most movetypes (removing the entity skips the move), but after falling for `MOVETYPE_STEP`.
7. Map entities are spawned at server time 1.0, so `nextthink` values built from 0 are already in the past — `walkmonster_start`'s spread does not actually spread.
8. `random()` can return exactly 0 (1 in 32768), leaving `nextthink` at 0 and the monster permanently asleep.
9. Never `remove(self)` inside a touch function — clear `.touch` and defer removal by 0.1 s.
10. Pushers run on `.ltime`: a `nextthink` in the past freezes both movement and the clock, and a blocked mover's clock stops.
11. `SUB_CalcMoveDone` sets `nextthink = -1`, so a mover stays frozen until the next `SUB_CalcMove`.

## Sources

- QuakeC v1.01 sources, released by id Software under the GPL in [Quake-Tools][qtools] — `defs.qc`, `subs.qc`, `items.qc`, `triggers.qc`, `weapons.qc`, `monsters.qc`, `soldier.qc`, `doors.qc`, `player.qc`
- Engine behavior: id's Quake sources ([Quake][quake]) — [sv_phys.c][svphys] (`SV_RunThink`, `SV_Physics`, `SV_Physics_Pusher`, `SV_PushMove`, `SV_Physics_Step`), [host.c][hostc] (`Host_FilterTime` frame clamp), [sv_main.c][svmain] (`sv.time` start), [pr_exec.c][prexec] and [pr_edict.c][predict]

[qtools]: https://github.com/id-Software/Quake-Tools
[v101qc]: https://github.com/id-Software/Quake-Tools/tree/master/qcc/v101qc
[quake]: https://github.com/id-Software/Quake
[svphys]: https://github.com/id-Software/Quake/blob/master/WinQuake/sv_phys.c
[hostc]: https://github.com/id-Software/Quake/blob/master/WinQuake/host.c
[svmain]: https://github.com/id-Software/Quake/blob/master/WinQuake/sv_main.c
[prexec]: https://github.com/id-Software/Quake/blob/master/WinQuake/pr_exec.c
[predict]: https://github.com/id-Software/Quake/blob/master/WinQuake/pr_edict.c
