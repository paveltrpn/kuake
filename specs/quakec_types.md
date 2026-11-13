# QuakeC types — the original id `qcc` language (v101qc)

QuakeC has only a handful of types: `float`, `vector`, `string`, `entity`, function types and field types. The language is **strongly typed**: there are no casts, and id's compiler, `qcc`, rejects an operator applied to the wrong types with an error like `type mismatch for +`. This spec describes the **original id qcc** — the compiler v101qc was written for. Modern compilers such as FTEQCC accept a wider language and lift many of the restrictions below. Verified against the qcc sources ([pr_lex.c][prlex], [pr_comp.c][prcomp], [qcc.h][qcch]) and the engine ([pr_exec.c][prexec], [pr_cmds.c][prcmds]).

Key points:

- Everything numeric is a **32-bit float** — there is no integer or boolean type.
- A `vector` is three floats, with automatic `_x`/`_y`/`_z` float aliases; `*` on two vectors is the dot product.
- Strings are immutable references; `==` compares text; there is no concatenation.
- An initialized global is a **constant**: literals are folded into it, and it is not written to savegames.
- Precedence is **not** C's: `&`/`|` bind like `*`, `&&`/`||` sit *below* `=`, and `!` swallows everything up to comparison level.
- `&&` and `||` **never short-circuit**, and accept only floats.

## Type overview

| Type | Stores | Default value |
|---|---|---|
| `float` | A 32-bit floating-point number | 0 |
| `vector` | Three floats | `'0 0 0'` |
| `string` | A reference to read-only text | The null string, reads as `""` |
| `entity` | A reference to an entity | `world` |
| `void()` and other function types | A reference to a function | No function |
| `.float` and other field types | A field of every entity | — |

`void` is used only as a return type, and for the global markers `end_sys_globals` and `end_sys_fields` in `defs.qc`.

## 1. `float`

QuakeC has neither an integer nor a boolean type. Counters, flags, booleans and time are all floats. `defs.qc` defines the boolean values as floats:

```c
float	FALSE		= 0;
float	TRUE		= 1;
```

Number literals are strict:

- A literal must start with a digit or a minus sign. `.5` is an error — write `0.5`.
- There is no hexadecimal and no exponent notation. `0x10` and `1e3` are errors.
- A minus directly before a digit is part of the number. `a-5` is lexed as `a` followed by `-5`, which is an error. Write `a - 5`.
- There is no unary minus for variables. `-x` is an error — write `0 - x`.

`&` and `|` work on floats. The engine converts both sides to integers, discarding the fractional part, combines the bits, and stores the result as a float again. A 32-bit float holds every integer up to 16777216 (2^24) exactly, so a flags field has **24 usable bits**. The highest item bit in `defs.qc`, `IT_QUAD`, is 4194304 (2^22). See the `.flags` spec for setting, testing and clearing bits.

There is no `%`, `~`, `^`, `<<` or `>>`. For rounding, `defs.qc` declares the builtins `rint`, `floor` and `ceil`; `fabs` returns the absolute value.

## 2. `vector`

A vector is three floats. Positions, velocities, angles, sizes and colors are all vectors. A vector literal is three numbers in single quotes:

```c
vector	VEC_ORIGIN = '0 0 0';
vector	VEC_HULL_MIN = '-16 -16 -24';
vector	VEC_HULL_MAX = '16 16 32';
```

The parts of a literal must be plain numbers. `'x 0 0'` does not use the variable `x`.

Declaring a vector also declares three floats named after it with `_x`, `_y` and `_z`. This works for globals, locals, parameters and fields. `ChooseTurn` in `ai.qc` assembles a vector one component at a time:

```c
void(vector dest3) ChooseTurn =
{
	local vector	dir, newdir;

	dir = self.origin - dest3;

	newdir_x = trace_plane_normal_y;
	newdir_y = 0 - trace_plane_normal_x;
	newdir_z = 0;

	if (dir * newdir > 0)
	{
		dir_x = 0 - trace_plane_normal_y;
		dir_y = trace_plane_normal_x;
	}
	else
	{
		dir_x = trace_plane_normal_y;
		dir_y = 0 - trace_plane_normal_x;
	}

	dir_z = 0;
	self.ideal_yaw = vectoyaw(dir);
};
```

- `newdir_x` is the first float of `newdir`. Writing to it changes `newdir`.
- `0 - trace_plane_normal_x` negates the value, since there is no unary minus.
- `dir * newdir` multiplies two vectors. The result is a float — the dot product.
- `_x` is part of the name, not an operator. It works on a vector variable or field, e.g. `self.origin_x`, but not on an expression. `normalize(v)_x` is an error — store the result in a variable first.

A vector can be multiplied by a float, but not divided. `T_RadiusDamage` in `combat.qc` finds the center of a box by multiplying by 0.5:

```c
org = head.origin + (head.mins + head.maxs)*0.5;
```

## 3. `string`

A string references text that cannot be modified. QuakeC can assign strings, compare them with `==` and `!=`, and test them with `!` and `if`. Nothing else.

- There is no concatenation. `"a" + "b"` is a type mismatch.
- Among the v101qc builtins there is no way to read a string's characters or length.
- Assigning a string copies the reference, not the text.
- `==` and `!=` compare the text.
- A literal has only the escapes `\n` for a newline and `\"` for a quote. Anything else, including `\\`, gives the error `Unknown escape char`.

To print a message built from several parts, print each part. `health_touch` in `items.qc`:

```c
sprint(other, "You receive ");
s = ftos(self.healamount);
sprint(other, s);
sprint(other, " health\n");
```

`ftos` converts a float to a string; `vtos` does the same for a vector.

- Both return the **same temporary buffer** in the engine. The next call to either one overwrites it. Use the result immediately, as here, and never store it in a field.
- In the engine, `bprint`, `sprint`, `centerprint` and `dprint` concatenate all the strings passed to them. But `defs.qc` declares them with a single string parameter, so id's qcc rejects a second one with `too many parameters`.

## 4. `entity`

An `entity` value references one entity, or `world`. It can be assigned, compared with `==` and `!=`, tested, and its fields read or written through `.`, as in `self.health`. There is no arithmetic on entities.

`world` is entity 0. It is what an uninitialized entity variable or field references, and what `find` returns when nothing is found. See the Entities and fields spec.

## 5. Function types

A function type is a return type followed by a parameter list. A few declarations from `defs.qc`:

```c
void() SUB_Null;
float(entity targ, entity inflictor) CanDamage;
entity(entity start, .string fld, string match) find = #18;
```

- `void()` takes nothing and returns nothing. `float(entity targ, entity inflictor)` takes two entities and returns a float.
- Parameter names are part of the declaration. They matter only where the function body is written.
- A function takes **at most eight parameters**.

A function value can be stored, compared, tested and called. `SUB_UseTargets` in `subs.qc` calls another entity's `.use` field:

```c
if (self.use != SUB_Null)
{
	if (self.use)
		self.use ();
}
```

Calling an unset function stops the game with the error `NULL function`. Test it first, as here. See the Functions spec for defining and calling functions.

## 6. Field types

A type with a leading `.` declares a field. Every entity gets one. A few from `defs.qc`:

```c
.float	health;
.vector	origin;		// ***
.void()	think;
.void(entity attacker, float damage)	th_pain;
```

Fields must be declared outside functions. See the Entities and fields spec.

## 7. Globals, constants and locals

A variable declared outside a function is **global**. It is visible from its declaration onward, including in every file compiled after it in `progs.src` order. See the Compilation spec.

A global with an initial value is a **constant**. id's qcc does not stop you from assigning to it, but treats it as unchangeable:

- When the compiler meets a literal, it reuses any constant with the same value. `defs.qc` defines `FALSE` as 0 before any other 0, so every 0 in the code after that reads `FALSE`'s memory. If some function assigned `FALSE = 1;`, all those zeros would become ones.
- Constants are not written to savegames. Globals without an initial value are.
- A name can be declared many times, but given a value only once. This is how functions are prototyped before their bodies.

Inside a function, variables need the word `local`. `T_RadiusDamage` in `combat.qc` begins with:

```c
local float	points;
local entity	head;
local vector	org;
```

- A local is visible only in its own function.
- Locals are **not cleared** on entry to the function. Assign a value before reading one.
- id's qcc accepts an initializer on a local, as in `local float x = 5;`, but treats it as a constant the same way. A 5 in another function may end up reading that local. Assign on a separate line instead.

## 8. Truthiness

`if`, `while`, `!`, `&&` and `||` treat values as true or false. Each type has its own rule:

| Type | `if (x)` is true when | `!x` is true when |
|---|---|---|
| `float` | x is not 0 | x is 0 |
| `vector` | The first component is not 0. The other two are ignored | All three components are 0 |
| `string` | x is not the null string, even if it is `""` | x is the null string or `""` |
| `entity` | x is not `world` | x is `world` |
| function | x is set | x is not set |

`lightning_use` in `boss.qc` tests two find results:

```c
le1 = find( world, target, "lightning");
le2 = find( le1, target, "lightning");
if (!le1 || !le2)
{
	dprint ("missing lightning targets\n");
	return;
}
```

`find` returns `world` when nothing is found, so `!le1` means "not found".

Pitfalls:

- `if (v)` on a vector looks only at `v_x`. `'0 5 0'` is false. Compare against `'0 0 0'`, as `InitTrigger` in `subs.qc` does with `self.angles != '0 0 0'`.
- `if (s)` and `!s` disagree for a string equal to `""`. Both are true. `!s` and `s == ""` are consistent, so prefer those. `SUB_UseTargets` uses `self.message != ""`.
- `&&` and `||` in id's qcc accept only floats. `if (e && f)` with an entity `e` is a type mismatch. Use `!e` or a comparison with `world` to get a float first.
- `&&` and `||` always evaluate **both** sides. `if (e != world && e.health > 0)` still reads `e.health` when `e` is `world`.

## 9. Operators

| Operator | Works on | Result |
|---|---|---|
| `+` `-` | two floats or two vectors | same type |
| `*` | two floats | float |
| `*` | two vectors | float, the dot product |
| `*` | vector and float, either order | vector |
| `/` | two floats | float |
| `&` `\|` | two floats | float |
| `<` `<=` `>` `>=` | two floats | 1 or 0 |
| `==` `!=` | two values of the same type | 1 or 0 |
| `&&` `\|\|` | two floats | 1 or 0 |
| `!` | any value except a field | 1 or 0 |
| `=` | two values of the same type | the assigned value |
| `.` | entity and field | the field's type |

There is no `++`, `--`, `+=` or other compound assignment. Write `a = a + 1`.

### Precedence

Precedence is not C's. From strongest to weakest:

| Level | Operators |
|---|---|
| 1 | `.` and function calls |
| 2 | `*` `/` `&` `\|` |
| 3 | `+` `-` |
| 4 | `==` `!=` `<` `<=` `>` `>=` |
| 5 | `=`, right to left |
| 6 | `&&` `\|\|` |

- `&` and `|` bind as tightly as `*`. `a + b & 4` means `a + (b & 4)`.
- `&&` and `||` share one level, **below** `=`. `a = b && c` assigns `b` to `a`, then discards the `&&`. Use parentheses: `a = (b && c)`.
- `!` applies to everything after it, down to level 4. `!a == b` means `!(a == b)`, and `!a + b` means `!(a + b)`. It stops at `&&`, `||` and `=`.
- `=` returns the assigned value, so assignments chain. `W_FireSuperSpikes` in `weapons.qc` does `self.currentammo = self.ammo_nails = self.ammo_nails - 2;`.
- A function call's result cannot be followed by `.`. `spawn().owner` is an error — store the result in a variable first.
- When in doubt, add parentheses. v101qc writes `!(self.flags & FL_ONGROUND)` even though the parentheses are not needed there.

## 10. Gotchas

1. No int, no bool — everything is a float; `&`/`|` truncate to int, and only 24 bits are exact.
2. `.5`, `0x10`, `1e3`, `-x` and `a-5` are all errors. Write `0.5`, `0 - x`, `a - 5`.
3. Vector literals take numbers only; `'x 0 0'` silently ignores the variable.
4. `_x`/`_y`/`_z` are name suffixes, not operators — `normalize(v)_x` and `spawn().owner` are errors.
5. Vectors multiply by floats but never divide; `*` on two vectors is the dot product.
6. Strings: no concatenation, no length/char access; only `\n` and `\"` escapes.
7. `ftos`/`vtos` share one temp buffer — use the result immediately, never store it in a field.
8. Initialized globals (and locals!) are constants: literals fold into them, they're skipped in savegames, and assigning to them corrupts every shared literal.
9. Locals are not zeroed on entry — assign before reading; don't initialize them in the declaration.
10. `if (v)` tests only `v_x`; `if (s)` and `!s` disagree on `""` — prefer `s == ""` / `s != ""` and `v != '0 0 0'`.
11. `&&`/`||` are float-only and never short-circuit; both sides always run.
12. Precedence: `&`/`|` bind like `*`; `&&`/`||` sit below `=`; `!` swallows up to comparison level. Parenthesize.
13. Functions: max 8 parameters; calling an unset function is a fatal `NULL function`.

## Sources

- QuakeC v1.01 sources, released by id Software under the GPL in [Quake-Tools][qtools]
- Language rules: id's QuakeC compiler `qcc`, also in Quake-Tools — [pr_lex.c][prlex], [pr_comp.c][prcomp], `qcc.c`, and the language notes in [qcc.h][qcch]
- Runtime behavior: id's Quake engine sources ([Quake][quake]) — [pr_exec.c][prexec] (operators and truth tests), [pr_cmds.c][prcmds] (`ftos`, `vtos` and the print builtins), `pr_edict.c` (savegames)

[qtools]: https://github.com/id-Software/Quake-Tools
[prlex]: https://github.com/id-Software/Quake-Tools/blob/master/qcc/pr_lex.c
[prcomp]: https://github.com/id-Software/Quake-Tools/blob/master/qcc/pr_comp.c
[qcch]: https://github.com/id-Software/Quake-Tools/blob/master/qcc/qcc.h
[quake]: https://github.com/id-Software/Quake
[prexec]: https://github.com/id-Software/Quake/blob/master/WinQuake/pr_exec.c
[prcmds]: https://github.com/id-Software/Quake/blob/master/WinQuake/pr_cmds.c
