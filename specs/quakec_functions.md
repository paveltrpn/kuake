# QuakeC functions — definition, builtins and frame states (original id `qcc` / v101qc)

A QuakeC function is a **global variable whose type is a function type**. You write the type, the name, `=` and the body. Functions can also be stored in fields, passed as parameters, received from the engine as **builtins**, or written in the shorthand form used for model animation. Verified against id's compiler ([pr_comp.c][prcomp], [pr_lex.c][prlex], [qcc.h][qcch], [readme.txt][readme]) and the engine ([pr_exec.c][prexec], [pr_cmds.c][prcmds]).

Key points:

- Functions must be **global**; you cannot define one inside another.
- At most **8 parameters**. Arguments are passed by value — vectors are copied whole, entities are references.
- A name must be declared before use, so **prototypes** are needed for functions defined in later files.
- Function values live in fields and parameters; **test before calling** — an unset function is a fatal `NULL function`.
- A builtin is `#number`, an index into the engine's table. The engine does **no** type checking.
- The frame shorthand `[frame, next]` compiles to one `state` instruction; the delay is always **0.1 s**.
- Parameter slots and the return slot are **shared**, so calls nested inside expressions are a trap.

## 1. Defining a function

`subs.qc` begins with the two smallest functions in the game:

```c
void() SUB_Null = {};

void() SUB_Remove = {remove(self);};
```

- `void()` is the type: a function with no parameters that returns nothing.
- The body goes in braces. The `;` after the closing brace is **required**.
- `SUB_Null` does nothing. It fills a function slot when no action is wanted, as in `self.touch = SUB_Null;`.
- `remove` is a builtin — a function provided by the engine.
- Functions must be global. You cannot define a function inside another one.

## 2. Parameters and return values

`anglemod` in `ai.qc` takes a float and returns a float:

```c
float(float v) anglemod =
{
	while (v >= 360)
		v = v - 360;
	while (v < 0)
		v = v + 360;
	return v;
};
```

- The return type comes first, then the parameters in parentheses, each with a type and a name.
- `return v;` ends the function and hands back a value.
- Arguments are passed **by value**. `anglemod` freely changes `v` without touching the caller's variable.
- A vector argument is copied whole. Each parameter slot in the engine is three values wide, to hold a vector.
- An `entity` argument references an entity. Changing `targ.health` inside the function changes that entity.

Locals need the keyword `local`. `infront` in `ai.qc` declares two:

```c
float(entity targ) infront =
{
	local vector	vec;
	local float		dot;

	makevectors (self.angles);
	vec = normalize (targ.origin - self.origin);
	dot = vec * v_forward;

	if ( dot > 0.3)
	{
		return TRUE;
	}
	return FALSE;
};
```

- Without `local`, qcc rejects a declaration inside a function.
- `makevectors` and `normalize` are builtins. `vec * v_forward` is the dot product of two vectors.
- `TRUE` and `FALSE` are floats from `defs.qc`, equal to 1 and 0.

## 3. Prototypes

qcc compiles files in `progs.src` order, each top to bottom. A name must be declared before use, or qcc stops with `Unknown value`. A **prototype** declares a function without a body. `ai.qc` needs two:

```c
float()	WizardCheckAttack;
float()	DogCheckAttack;

float() CheckAnyAttack =
{
	if (!enemy_vis)
		return;
	if (self.classname == "monster_army")
		return SoldierCheckAttack ();
	if (self.classname == "monster_ogre")
		return OgreCheckAttack ();
	if (self.classname == "monster_shambler")
		return ShamCheckAttack ();
	if (self.classname == "monster_demon1")
		return DemonCheckAttack ();
	if (self.classname == "monster_dog")
		return DogCheckAttack ();
	if (self.classname == "monster_wizard")
		return WizardCheckAttack ();
	return CheckAttack ();
};
```

- `WizardCheckAttack` and `DogCheckAttack` are defined in `wizard.qc` and `dog.qc`, which come after `ai.qc` in `progs.src`. The prototypes still let `CheckAnyAttack` call them.
- The other functions are defined or prototyped in `fight.qc`, which comes before `ai.qc`.
- A prototype must have the same type as the definition, or qcc reports `Type mismatch on redeclaration`. Defining the same function twice is also an error.
- `defs.qc` contains prototypes for many common functions, e.g. `void() SUB_Remove;`.
- **qcc does not check `return` statements against the return type.** `CheckAnyAttack` returns float, yet its first `return;` has no value.

## 4. Functions as values

Fields and parameters can hold a function. `defs.qc` declares the function fields the engine calls:

```c
.void()	touch;
.void()	use;
.void()	think;
.void()	blocked;	// for doors or plats, called when can't push other
```

and the fields monsters use for their states:

```c
.void()	th_stand;
.void()	th_walk;
.void()	th_run;
.void()	th_missile;
.void()	th_melee;
.void(entity attacker, float damage)	th_pain;
.void()	th_die;
```

- The leading `.` makes each of them a field, so every entity has its own.
- A function is assigned **by name, without parentheses**: `self.think = SUB_Remove;`.
- It is called through the field **with** parentheses. `Killed` in `combat.qc` calls `self.th_die ();`.

`T_Damage` in `combat.qc` calls `th_pain` with arguments:

```c
if (self.th_pain)
{
	self.th_pain (attacker, take);
// nightmare mode monsters don't go into pain frames often
	if (skill == 3)
		self.pain_finished = time + 5;
}
```

- `if (self.th_pain)` checks that the field is set. Calling an empty function field stops the server with `NULL function`.
- Functions can be compared with `==` and `!=`. `SUB_UseTargets` in `subs.qc` tests `if (self.use != SUB_Null)`.

A function can also be a parameter. `defs.qc` declares `SUB_CalcMove` as:

```c
void(vector tdest, float tspeed, void() func) SUB_CalcMove;
```

`SUB_CalcMove` stores `func` in `self.think1`. When the move finishes, `SUB_CalcMoveDone` in `subs.qc` calls it:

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

## 5. Builtins

A builtin is a function written in C inside the engine. QuakeC declares it with `#` and a number instead of a body. From `defs.qc`:

```c
void(vector ang)	makevectors		= #1;	// sets v_forward, etc globals
void(entity e, vector o) setorigin	= #2;
void(entity e, string m) setmodel	= #3;	// set movetype and solid first
void(entity e, vector min, vector max) setsize = #4;
// #5 was removed
void() break			= #6;
float() random			= #7;	// returns 0 - 1
void(entity e, float chan, string samp, float vol, float atten) sound = #8;
vector(vector v) normalize		= #9;
void(string e) error		= #10;
void(string e) objerror		= #11;
float(vector v) vlen		= #12;
float(vector v) vectoyaw		= #13;
entity() spawn			= #14;
void(entity e) remove		= #15;
```

- The number is an index into the engine's builtin table, `pr_builtin` in `pr_cmds.c`. That is the **only** link to the engine. The function name and parameter names are chosen by the QuakeC code.
- The declared type lets qcc check every call. **The engine checks nothing**: each builtin reads its arguments straight out of the parameter slots.
- The id engine's table covers numbers **0 to 78**. Slots **0, 5, 33, 39, 42, 50, 60 through 66, and 71** are empty. Calling one stops the server with `unimplemented bulitin` (sic). A number past the end of the table gives `Bad builtin call number`.

## 6. Frame functions

Animations are chains of small functions, one per model frame. qcc has a shorthand for them. The soldier's run cycle in `soldier.qc`:

```c
void()	army_run1	=[	$run1,		army_run2	] {
if (random() < 0.2)
	sound (self, CHAN_VOICE, "soldier/idle.wav", 1, ATTN_IDLE);
ai_run(11);};
void()	army_run2	=[	$run2,		army_run3	] {ai_run(15);};
void()	army_run3	=[	$run3,		army_run4	] {ai_run(10);};
void()	army_run4	=[	$run4,		army_run5	] {ai_run(10);};
void()	army_run5	=[	$run5,		army_run6	] {ai_run(8);};
void()	army_run6	=[	$run6,		army_run7	] {ai_run(15);};
void()	army_run7	=[	$run7,		army_run8	] {ai_run(10);};
void()	army_run8	=[	$run8,		army_run1	] {ai_run(8);};
```

- `[$run1, army_run2]` sits between `=` and the body: the frame number and the next function.
- qcc compiles it into a single `state` instruction at the start of the function. The engine executes it, setting three fields on `self`.
- Written out by hand, the start of `army_run2` does this. It is an illustration, not id code; it is valid inside a function in `soldier.qc` after `army_run3` is declared:

```c
self.frame = $run2;
self.think = army_run3;
self.nextthink = time + 0.1;
```

- The body runs **after** that, so it can change the fields again. `player_run` in `player.qc` sets `self.frame` itself. `PlayerDead` sets `self.nextthink = -1` to stop on the last frame.
- The engine calls `army_run3` 0.1 seconds later.
- `army_run8` points back to `army_run1`, so the cycle repeats until other code changes `think`.
- The next function is **automatically declared** as a `void()` function, so it needs no prototype.
- A state always acts on `self`.
- The comment in `monsters.qc` describes a three-value form, `[framenum, nexttime, nextthink]`. **id's qcc accepts only two values**, and the delay is always 0.1 seconds.

The frame may be a `$` macro or a plain number. The explosion sprite in `weapons.qc` uses numbers:

```c
void()	s_explode1	=	[0,		s_explode2] {};
void()	s_explode2	=	[1,		s_explode3] {};
void()	s_explode3	=	[2,		s_explode4] {};
void()	s_explode4	=	[3,		s_explode5] {};
void()	s_explode5	=	[4,		s_explode6] {};
void()	s_explode6	=	[5,		SUB_Remove] {};
```

`s_explode6` hands over to `SUB_Remove`, which deletes the entity after the last frame.

To start an animation, call its first function, as `army_die` does with `army_die1 ();`. Or store it in a field, as `monster_army` does with `self.th_run = army_run1;`.

## 7. Model macros

QuakeC files for animated models begin with lines starting with `$`. From `soldier.qc`:

```
$cd /raid/quake/id1/models/soldier3
$origin 0 -6 24
$base base
$skin skin

$frame stand1 stand2 stand3 stand4 stand5 stand6 stand7 stand8

$frame death1 death2 death3 death4 death5 death6 death7 death8
$frame death9 death10
```

| Command | What qcc does |
|---|---|
| `$frame` | Names frames. Each name becomes a number, from 0, in the order listed |
| `$cd`, `$origin`, `$base`, `$flags`, `$scale`, `$skin` | Skips the rest of the line |
| `$name` | Replaced by the frame number of `name` |

- Numbering continues across `$frame` lines and **restarts at 0 in each `.qc` file**. In `soldier.qc`, `$stand1` is 0 and `$death1` is 8.
- A frame macro is just a number, so you can do arithmetic with it. `player_stand1` in `player.qc` uses `self.frame = $axstnd1 + self.walkframe;`.
- An unknown name gives `Unknown frame macro`.
- **qcc never opens the model.** The numbers are only right if the `$frame` list follows the model's frame order.
- The skipped commands are meant for id's model tools. The qcc readme says `models.qc` and `sprites.qc` "don't actually generate any code, they are just parsed by modelgen and spritegen and included for completeness". Neither file is in `progs.src`.

## 8. Limits

| Limit | Value | Error |
|---|---|---|
| Function parameters | 8 | `More than eight parameters`, at compile time |
| Instructions per engine call | 100,000 | `runaway loop error` |
| Simultaneously active QuakeC functions | 31 | `stack overflow` |
| Parameters and locals of active calls | 2048 values | `PR_ExecuteProgram: locals stack overflow` |

- Arguments are passed through eight slots, `OFS_PARM0`–`OFS_PARM7` in the engine, **three values each**.
- The instruction counter resets every time the engine calls QuakeC: `think`, `touch`, `StartFrame` and so on. It counts every compiled instruction, including those in called functions. A builtin call counts as one. An infinite loop always ends with this error.
- The engine's call stack has 32 entries, so at most **31** QuakeC functions can be active at once. Builtins take no entry.
- A vector counts as three values.
- A runtime error prints the current instruction, a stack trace and the message, then shuts the server down with `Program error`. A dedicated server exits.

## 9. Recursion

A function can call itself. On each call the engine saves the function's parameters and locals and restores them when the call returns. **Intermediate expression results are not always saved.** If a value must survive a recursive call, store it in a local variable first.

## 10. Trap: calls inside expressions

id's qcc copies each argument into its parameter slot as soon as it is evaluated. A function call in a **later** argument fills the slots again and overwrites the earlier arguments. This example is not from id's code:

```c
sprint (self, ftos (self.health));	// wrong: ftos overwrites self
```

Call the inner function first and keep the result in a local:

```c
local string	s;

s = ftos (self.health);
sprint (self, s);
```

- A call in the **first** argument is safe, because nothing has been stored yet.
- Every call returns its value into the **same place**. In `random () + random ()` both operands read the second result. Store the first result in a local.

## 11. Gotchas

1. Functions are globals — no nesting, and the `;` after the closing brace is mandatory.
2. Declare before use: prototypes are required for functions defined in later `progs.src` files, with a matching type.
3. qcc does not check `return` against the declared return type — `CheckAnyAttack` returns float but has a bare `return;`.
4. Assign a function by name (`self.think = SUB_Remove;`), call it with parentheses. Calling an unset function field is a fatal `NULL function`.
5. Builtins are linked **only by number**; the engine does no type checking, and empty slots give `unimplemented bulitin`.
6. The frame shorthand takes exactly **two** values despite the three-value comment in `monsters.qc`; the delay is always 0.1 s, and the state acts on `self`.
7. The next frame function is auto-declared, so no prototype is needed — but the body runs *after* the state, and can override it.
8. `$frame` numbering restarts per file and qcc never checks the model — the list must match the model's frame order.
9. Never nest a call in a later argument: parameter slots are shared and get overwritten. Call it first, store the result.
10. All calls share one return slot — `random() + random()` reads the same value twice.
11. Recursion preserves declared locals but not expression temporaries — save anything that must survive into a local.
12. Limits are hard: 8 parameters, 100k instructions per engine call, 31 active functions, 2048 local values.

## Sources

- QuakeC v1.01 sources, released by id Software under the GPL in [Quake-Tools][qtools] — `subs.qc`, `ai.qc`, `combat.qc`, `soldier.qc`, `weapons.qc`, `player.qc`, `monsters.qc`, `defs.qc`
- Compiler behavior: id's QuakeC compiler `qcc` in the same repository — [pr_comp.c][prcomp], [pr_lex.c][prlex], the language notes in [qcc.h][qcch], and [readme.txt][readme]
- Engine behavior: id's Quake sources ([Quake][quake]) — [pr_exec.c][prexec], [pr_cmds.c][prcmds] and `pr_comp.h`

[qtools]: https://github.com/id-Software/Quake-Tools
[prcomp]: https://github.com/id-Software/Quake-Tools/blob/master/qcc/pr_comp.c
[prlex]: https://github.com/id-Software/Quake-Tools/blob/master/qcc/pr_lex.c
[qcch]: https://github.com/id-Software/Quake-Tools/blob/master/qcc/qcc.h
[readme]: https://github.com/id-Software/Quake-Tools/blob/master/qcc/readme.txt
[quake]: https://github.com/id-Software/Quake
[prexec]: https://github.com/id-Software/Quake/blob/master/WinQuake/pr_exec.c
[prcmds]: https://github.com/id-Software/Quake/blob/master/WinQuake/pr_cmds.c
