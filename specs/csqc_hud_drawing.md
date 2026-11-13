# Ironwail CSQC HUD drawing — the 2D builtins (0.8.2)

Ironwail's CSQC draws the HUD with a small set of 2D builtins: filled boxes, pics, characters and strings, plus a clip rectangle. This spec covers each one as **Ironwail 0.8.2** implements it. Engines with full CSQC, such as FTEQW, add more drawing builtins (polygons, fonts, 3D scenes) — Ironwail does not have them. Verified against the Ironwail 0.8.2 sources ([pr_cmds.c][prcmds], [gl_draw.c][gldraw], [gl_screen.c][glscreen], [sbar.c][sbar]). Key points:

- **12 drawing builtins, #316–#328, CSQC-only** — the server QC cannot call them.
- The canvas is the window divided by a clamped `scr_sbarscale`; never narrower than 320 units. Top-left origin, Y grows down, fractional coordinates allowed.
- Pics are **gfx.wad lumps or raw `.lmp` files only**; palette index 255 is transparent.
- `rgb` multiplies (clamped to 0–1), `alpha` blends, **`drawflag` is ignored** — there is no additive mode.
- Text uses the conchars 8×8 font, **bytes not UTF-8**; red via +128 or a leading 1/2 marker; `^` color codes are disabled.
- The clip area is global and **never reset by the engine** — reset it before your draw function returns.

## 1. The drawing builtins

| Builtin | # | Signature |
|---|---|---|
| `iscachedpic` | 316 | `float(string name)` |
| `precache_pic` | 317 | `string(string name, optional float flags)` |
| `drawgetimagesize` | 318 | `vector(string picname)` |
| `drawcharacter` | 320 | `float(vector position, float character, vector size, vector rgb, float alpha, optional float drawflag)` |
| `drawrawstring` | 321 | `float(vector position, string text, vector size, vector rgb, float alpha, optional float drawflag)` |
| `drawpic` | 322 | `float(vector position, string pic, vector size, vector rgb, float alpha, optional float drawflag)` |
| `drawfill` | 323 | `float(vector position, vector size, vector rgb, float alpha, optional float drawflag)` |
| `drawsetcliparea` | 324 | `void(float x, float y, float width, float height)` |
| `drawresetcliparea` | 325 | `void(void)` |
| `drawstring` | 326 | `float(vector position, string text, vector size, vector rgb, float alpha, float drawflag)` |
| `stringwidth` | 327 | `float(string text, float usecolours, vector fontsize='8 8')` |
| `drawsubpic` | 328 | `void(vector pos, vector sz, string pic, vector srcpos, vector srcsz, vector rgb, float alpha, optional float drawflag)` |

- All of them are **CSQC only**. The server QC can't call them.
- Signatures are the ones in Ironwail's builtin table. Note that `drawflag` is **not optional** for `drawstring`.
- `draw_getimagesize` is another name for `drawgetimagesize`, set up with `#define` in the extensions file.
- There are no other drawing builtins. For text helpers such as `strconv` and `chr2str`, and for the stat builtins, see the Builtins spec.

## 2. When to draw

Call the drawing builtins **only from `CSQC_DrawHud` and `CSQC_DrawScores`**. Ironwail sets up the 2D canvas just before it calls them.

- During play, Ironwail draws the crosshair and the centre print first, then calls `CSQC_DrawHud`, then `CSQC_DrawScores`. **Your HUD covers the crosshair.** The console and the menu are drawn on top of your HUD.
- `CSQC_DrawScores` is skipped while the menu is open.
- During the end-of-level intermission, Ironwail calls only `CSQC_DrawScores`. During the end-of-episode text, it calls neither.
- Nothing is drawn while the console covers the whole screen.
- Load pics in `CSQC_Init` with `precache_pic`. It loads the image and draws nothing.

## 3. The canvas

Both entry points get the canvas size as their first parameter:

```c
void(vector virtsize, float showscores) CSQC_DrawHud =
```

- `virtsize_x` is the canvas width and `virtsize_y` its height. `virtsize_z` is 0.
- The origin `'0 0 0'` is the **top-left** corner. X grows to the right, Y grows down.
- The canvas covers the whole window. `virtsize` is the bottom-right corner.
- Positions and sizes are in canvas units. They can be fractions.
- Only x and y of a position or size vector are used. Leave z at 0.

### Scaling

Ironwail scales the CSQC canvas with the HUD scale cvar `scr_sbarscale`. The effective scale is `scr_sbarscale`, **clamped between 1 and the window width divided by 320**. The canvas size is the window size divided by that scale.

| Window | `scr_sbarscale` | Scale used | `virtsize` |
|---|---|---|---|
| 1920×1080 | 1 | 1 | `'1920 1080 0'` |
| 1920×1080 | 2 | 2 | `'960 540 0'` |
| 1920×1080 | 3 | 3 | `'640 360 0'` |
| 1920×1080 | 10 | 6 | `'320 180 0'` |
| 1280×720 | 2.5 | 2.5 | `'512 288 0'` |

- One canvas unit is *scale* screen pixels. At scale 1, units are pixels.
- The canvas is never narrower than 320 units. Its height follows the window's shape.
- `scr_sbarscale` defaults to 1. The *Scale* option in Ironwail's menu and the `scr_autoscale` command set it together with `scr_conscale`, `scr_menuscale` and `scr_crosshairscale`. **Only `scr_sbarscale` affects the CSQC canvas.**
- `scr_autoscale` picks `max(1, min(width/640, height/480))` — can be fractional, so `virtsize` is not always a whole number. For 1920×1080 it picks **2.25**, which gives a canvas of about **853×480**.
- `scr_pixelaspect` (the menu's *2D pixel aspect* option, for example 5:6) stretches 2D drawing. It makes the canvas shorter or narrower to match.
- `scr_sbaralpha` and `viewsize` apply to the classic status bar only. They don't fade or hide a CSQC HUD.

**Never assume a fixed size.** Place things relative to the edges of `virtsize`. Uplifter's weapon icon sits 6 units in from the bottom-right corner, above a bottom strip:

```c
vector picsize = [66 * 2, 34 * 2, 0];
vector picpos = [virtsize_x - picsize_x - 6, virtsize_y - picsize_y - 6 - MISSION_BAR_H, 0];
drawpic(picpos, wep_pics[wepid], picsize, '1 1 1', 0.9, 0);
```

From Uplifter's `airquake_hud.qc`.

- `[x, y, 0]` builds a vector from expressions. This is FTEQCC syntax.
- `MISSION_BAR_H` is the height of Uplifter's own strip along the bottom edge.

## 4. Common parameters

Most drawing builtins share these parameters.

| Parameter | Meaning |
|---|---|
| `position` | Top-left corner of what is drawn, in canvas units |
| `size` | Width and height in canvas units. For text, the size of one character |
| `rgb` | Colour, each component from 0 to 1. `'1 1 1'` leaves the image unchanged |
| `alpha` | Opacity from 0 (invisible) to 1 (opaque) |
| `drawflag` | **Ignored by Ironwail.** Pass 0 |

- `rgb` **multiplies** the colour of the pic or character. White text tinted `'1 0 0'` is red. A colour pic can only be darkened.
- Values outside 0 to 1 are clamped. `'2 2 2'` does not brighten anything.
- `drawpic`, `drawsubpic` and `drawfill` skip the call when `alpha` is 0 or less.
- In other engines `drawflag` selects a blend mode: 1 is additive in FTEQW and DarkPlaces. Ironwail never reads the parameter — every call uses normal alpha blending.
- The builtins declared as returning `float` don't set a return value in Ironwail. Ignore it.

Uplifter's lens flare code notes that the additive flag does nothing:

```c
// This engine ignores the additive drawflag but honours ALPHA, so we draw
// the pale gfx ALPHA-BLENDED at low opacity: a translucent veil of light
// that mixes into the sky, not opaque discs.
```

From Uplifter's `airquake_hud.qc`.

## 5. Pics

A pic is a 2D image, named by a string. `drawpic`, `drawsubpic`, `drawgetimagesize` and `precache_pic` all accept the same names.

### Pic names

| Name | Loaded from |
|---|---|
| `"gfx/face1"` (`gfx/`, then no `.`) | The lump `face1` in `gfx.wad` |
| `"face1"` with `precache_pic` flag 1 | The lump `face1` in `gfx.wad` |
| `"gfx/ranking.lmp"`, `"gfx/v_auto.lmp"` | That file, in the game directory or a pak |

- `gfx.wad` holds the status bar graphics. Lump names include `sbar`, `ibar`, `num_0` to `num_9`, `anum_0` to `anum_9`, `num_minus`, `num_colon`, `num_slash`, `inv_shotgun`, `sb_shells`, `sb_armor1`, `sb_key1`, `sb_quad` and `face1` to `face5`.
- Files must be in Quake's **`.lmp` pic format**. Ironwail reads the file as raw `.lmp` data. It does not decode `.tga`, `.png` or other image formats here, so don't name them.
- The `.lmp` files in id1 include the menu and intermission graphics, such as `gfx/ranking.lmp`, `gfx/complete.lmp` and `gfx/inter.lmp`.
- **Palette index 255 is transparent**, in both wad lumps and `.lmp` files.
- Each name is loaded once and kept. The list is cleared when the CSQC progs are unloaded (for example at a map change or disconnect) and when Ironwail reloads its textures.

### Missing pics

| Missing | What happens |
|---|---|
| A `gfx.wad` lump | The console prints `W_GetLumpName: name not found`. The pic is an 8×8 checkerboard placeholder |
| A file | Nothing is drawn. `drawgetimagesize` returns `'0 0 0'` |

For a missing wad lump, `drawgetimagesize` returns `'8 8 0'`, the size of the placeholder.

**In Ironwail 0.8.2 a missing file is only handled cleanly the first time.** The engine remembers the failed name, and later calls with it get an empty image: `iscachedpic` then returns true and `drawpic` may draw a solid quad. Check a pic once, for example in `CSQC_Init`, and don't draw it if it is missing.

### `precache_pic`

```c
string(string name, optional float flags) precache_pic = #317;
```

Loads a pic so that the first frame that draws it doesn't stall. Returns `name`, so you can store the result:

```c
face_pic = precache_pic("gfx/face1");
```

| Flag | Name in the extensions file | Effect |
|---|---|---|
| 1 | `PRECACHE_PIC_FROMWAD` | Load from `gfx.wad`. A `gfx/` prefix on the name is removed first |
| 4 | `PRECACHE_PIC_WRAP` | Load without padding or edge clamping, so the image can repeat (see `drawsubpic`) |
| 8 | `PRECACHE_PIC_MIPMAP` | Load with mipmaps |
| 512 | `PRECACHE_PIC_TEST` | Return `""` instead of `name` if the load fails |

- Flags only matter the **first time** Ironwail loads that image. After that the stored pic is used.
- Flag 512 only reports missing **files**. A missing wad lump gets the placeholder, so the call still returns `name`.
- Once a name is loaded, `drawpic` finds it by name. `precache_pic("face1", 1)` followed by `drawpic(pos, "face1", ...)` draws the wad lump.

### `iscachedpic`

```c
float(string name) iscachedpic = #316;
```

Returns 1 if `name` has already been loaded by this CSQC progs, 0 if not. It never loads anything.

- Only loads made by CSQC count. A pic the engine itself has loaded, such as the status bar, still returns 0 until your code loads it.
- Any of `precache_pic`, `drawpic`, `drawsubpic` or `drawgetimagesize` loads the name.

### `drawgetimagesize`

```c
vector(string picname) drawgetimagesize = #318;
```

Returns the size of a pic in its own pixels, as `'width height 0'`. Loads the pic if needed. The size comes from the `.lmp` or lump header. Missing pics give the values in [Missing pics](#missing-pics).

Use it to draw a pic at its natural size, or to scale it while keeping its shape.

### `drawpic`

```c
float(vector position, string pic, vector size, vector rgb, float alpha, optional float drawflag) drawpic = #322;
```

Draws the whole pic stretched to fill the box at `position` with size `size`. Loads the pic if needed.

- `size` is required. A zero size draws nothing. It does **not** mean "natural size" — pass `drawgetimagesize(pic)` for that.
- A negative width or height flips the image.

Uplifter's lens flare draws a glow pic centred on a point, scaled to 110 units:

```c
fsz = 110;
drawpic([sx - fsz*0.5, sy - fsz*0.5, 0], "gfx/lens_glow.lmp",
  [fsz, fsz, 0], '1 1 0.92', 0.5 * vis, 0);
```

From Uplifter's `airquake_hud.qc`.

- `'1 1 0.92'` tints the glow slightly yellow.
- `0.5 * vis` fades it as the sun moves off-axis.

### `drawsubpic`

```c
void(vector pos, vector sz, string pic, vector srcpos, vector srcsz, vector rgb, float alpha, optional float drawflag) drawsubpic = #328;
```

Draws part of a pic, stretched to fill the box at `pos` with size `sz`.

- `srcpos` is the top-left corner of the part, and `srcsz` its size. Both are **fractions of the whole image, from 0 to 1, not pixels**.
- `srcpos '0 0 0'` with `srcsz '1 1 0'` is the whole pic, the same as `drawpic`.
- `srcsz '0.5 1 0'` is the left half.
- To work in pixels, divide by `drawgetimagesize(pic)`.
- Values beyond 0 to 1 repeat the image **only if it was first loaded with `precache_pic` flag 4**. Otherwise the result depends on how the pic was stored: you may see its edge pixels stretched, or parts of other pics.

## 6. Filled boxes

```c
float(vector position, vector size, vector rgb, float alpha, optional float drawflag) drawfill = #323;
```

Fills the box at `position` with size `size` with a solid colour.

Uplifter's compass starts with a translucent black strip and a white centre line:

```c
// Background strip
drawfill([cx - strip_half, cy - 10, 0], [strip_half * 2, 20, 0], '0 0 0', 0.3, 0);

// Center marker (current heading)
drawfill([cx - 1, cy - 12, 0], [2, 24, 0], '1 1 1', 0.8, 0);
```

From Uplifter's `airquake_hud.qc`.

Passing `'0 0 0'` and `virtsize` covers the whole screen. Uplifter fades to black this way:

```c
if (black_alpha > 0)
{
  drawfill([0, 0, 0], virtsize, '0 0 0', black_alpha, 0);
}
```

From Uplifter's `airquake_hud.qc`.

## 7. Text

All text uses Quake's console font, the `conchars` lump in `gfx.wad`. It has 256 characters in a 16×16 grid, 8×8 pixels each.

- Codes 32 to 126 are ASCII.
- Codes 128 to 255 repeat codes 0 to 127 in Quake's red-brown text colour. Add 128 to a code to get its red version.
- Codes 0 to 31 are special symbols.
- The font is fixed-width. Each character advances by `size_x`.
- `size` stretches each character. `'8 8 0'` is the font's own size. `'16 16 0'` doubles it.
- Ironwail draws **bytes, not UTF-8 characters**. A byte of 128 or more is a red glyph, so text that reaches the engine as UTF-8, such as an em dash, shows as several odd characters.
- Spaces (32 and 160) are skipped, so drawing them costs nothing.

### `drawcharacter`

```c
float(vector position, float character, vector size, vector rgb, float alpha, optional float drawflag) drawcharacter = #320;
```

Draws one character, by code. Only the low 8 bits of `character` are used, so codes wrap at 256.

Uplifter draws its notoriety stars as `*` characters, 14 units wide:

```c
drawcharacter([xx + 4, sy + 4, 0], '*', [star_w - 8, star_h - 8, 0], col, alpha, 0);
```

From Uplifter's `airquake_hud.qc`.

- `'*'` in single quotes is a character constant. It is the float 42.
- `star_w` and `star_h` are 22, so each star is 14×14 units.

### `drawrawstring`

```c
float(vector position, string text, vector size, vector rgb, float alpha, optional float drawflag) drawrawstring = #321;
```

Draws text from left to right, one character per byte, all in `rgb` and `alpha`. No byte is treated specially.

### `drawstring`

```c
float(vector position, string text, vector size, vector rgb, float alpha, float drawflag) drawstring = #326;
```

Draws text like `drawrawstring`, with one difference:

- If the first byte is 1 or 2, it is not drawn, and the rest of the string is drawn with 128 added to every character. This turns the text red. The console uses the same markers for printed messages, where 1 also plays the chat sound.

**Ironwail 0.8.2 does not interpret `^` colour codes.** Its code for them (`^1`, `^x…`, `^U…` and others, as in FTEQW and DarkPlaces) is present but switched off, so `"^1Red"` draws all five characters in the colour given by `rgb`. Colour text with `rgb`, or with the red half of the font.

Uplifter draws a label twice, once offset by one unit in translucent black, as a drop shadow:

```c
w = strlen(label) * sz_x;
x = (virtsize_x - w) / 2;
y = 56;

// 1px black drop shadow for legibility over any background.
drawstring([x + 1, y + 1, 0], label, sz, '0 0 0', 0.7, 0);
drawstring([x, y, 0], label, sz, col, 1, 0);
```

From Uplifter's `airquake_hud.qc`.

- `strlen(label) * sz_x` is the width of the label. Because the font is fixed-width, this matches `stringwidth(label, FALSE, sz)`.
- Subtracting the width from `virtsize_x` and halving it centres the text.

### `stringwidth`

```c
float(string text, float usecolours, vector fontsize='8 8') stringwidth = #327;
```

Returns the width `text` would take when drawn, in canvas units: the number of characters times `fontsize_x`.

- `usecolours` 0 counts every byte. This matches `drawrawstring`.
- `usecolours` 1 skips a leading byte 1 or 2. This matches `drawstring`.
- `fontsize` defaults to `'8 8'`. Only its x is used.

## 8. Clipping

```c
void(float x, float y, float width, float height) drawsetcliparea = #324;
void(void) drawresetcliparea = #325;
```

`drawsetcliparea` limits all following drawing to a rectangle. Anything outside it is not drawn. `drawresetcliparea` removes the limit.

- The rectangle is in canvas units, like everything else. Ironwail rounds it to whole screen pixels.
- The parameters are four floats, not vectors.
- Clip areas don't nest. Each call replaces the previous rectangle.
- **Always call `drawresetcliparea` before your draw function returns.** Ironwail doesn't reset it for you. A clip area left on also clips what the engine draws after your HUD, such as the console and the menu, and the next frames, until something resets it.

## 9. Examples

### Centred text

An example, not from any mod:

```c
void(vector virtsize, string msg, float y) Hud_CenterPrint =
{
  local vector sz = '16 16 0';
  local float w = stringwidth(msg, TRUE, sz);

  drawstring([(virtsize_x - w) / 2, y, 0], msg, sz, '1 1 1', 1, 0);
};
```

`stringwidth` with `TRUE` matches what `drawstring` draws, even if `msg` starts with the red marker.

### A pic in the corner

An example, not from any mod:

```c
string face_pic;

void() Hud_Precache =
{
  face_pic = precache_pic("gfx/face1");  // gfx.wad lump "face1"
};

void(vector virtsize) Hud_DrawFace =
{
  local vector sz = drawgetimagesize(face_pic);  // '24 24 0'

  drawpic(virtsize - sz - '8 8 0', face_pic, sz, '1 1 1', 1, 0);
};
```

Call `Hud_Precache` from `CSQC_Init`, and `Hud_DrawFace` from `CSQC_DrawHud`.

`virtsize - sz - '8 8 0'` puts the pic's top-left corner so that its bottom-right corner is 8 units in from the corner of the screen.

### A bar cut from a pic

An example, not from any mod. It draws a pic dark, then the lit part on top, cut to a fraction of its width:

```c
void(vector pos, string pic, float frac) Hud_DrawBar =
{
  local vector full = drawgetimagesize(pic);

  if (frac < 0)
    frac = 0;
  if (frac > 1)
    frac = 1;

  drawpic(pos, pic, full, '0.3 0.3 0.3', 1, 0);    // dark background
  drawsubpic(pos, [full_x * frac, full_y, 0], pic,
    '0 0 0', [frac, 1, 0], '1 1 1', 1, 0);      // lit part
};
```

The box and the source part shrink by the same fraction, so the lit part is not squashed. `'0.3 0.3 0.3'` darkens the full pic to 30% brightness.

### A scrolling ticker

An example, not from any mod. The text scrolls right to left inside a box and is clipped to it:

```c
void(vector virtsize, string msg) Hud_Ticker =
{
  local float boxw = 200;
  local float boxx = (virtsize_x - boxw) / 2;
  local float w = stringwidth(msg, FALSE);
  local float x = boxx + boxw - (time * 40) % (w + boxw);

  drawfill([boxx, 4, 0], [boxw, 12, 0], '0 0 0', 0.5, 0);
  drawsetcliparea(boxx, 4, boxw, 12);
  drawstring([x, 6, 0], msg, '8 8 0', '1 1 1', 1, 0);
  drawresetcliparea();
};
```

- `time` is the client time, which Ironwail sets before each call to `CSQC_DrawHud`.
- `%` is FTEQCC's remainder operator. The text moves 40 units per second and starts again once it has crossed the box.
- `drawresetcliparea` runs before the function returns.

### Red text

An example, not from any mod. These lines draw red text in four ways:

```c
drawstring(pos, "\{2}Quad Damage", '8 8 0', '1 1 1', 1, 0);
drawstring(pos + '0 10 0', strconv(0, 2, 2, "Quad Damage"), '8 8 0', '1 1 1', 1, 0);
drawcharacter(pos + '0 20 0', 'Q' + 128, '8 8 0', '1 1 1', 1);
drawstring(pos + '0 30 0', "Quad", '8 8 0', '1 0.2 0.2', 1, 0);
```

- `\{2}` is FTEQCC's escape for the byte 2, the red marker that `drawstring` understands.
- `strconv(0, 2, 2, s)` returns `s` with its letters, digits and punctuation moved to the red half of the font. It works with `drawrawstring` too. See the Builtins spec.
- `'Q' + 128` is the code of the red Q.
- The last line tints the normal font with `rgb` instead. This gives a brighter red than the font's own.

All five examples on this page compile with FTEQCC.

## 10. Gotchas

1. **`drawflag` is ignored** — no additive blending. Fake glows with low `alpha` instead.
2. `drawpic` needs a size; zero draws nothing and does not mean "natural size" — use `drawgetimagesize`. Negative width/height flips the image.
3. `drawsubpic` source rects are **fractions, not pixels**; out-of-range UVs repeat only if the pic was first loaded with `precache_pic` flag 4 — otherwise you get stretched edges or scraps of other pics.
4. **Missing-file bug (0.8.2):** the failed name is cached, so later `iscachedpic` returns true and `drawpic` may draw a solid quad. Check pics once in `CSQC_Init` and skip missing ones.
5. `precache_pic` flag 512 only detects missing **files**; a missing wad lump silently becomes the 8×8 checkerboard placeholder.
6. Pics are `.lmp` or `gfx.wad` lumps only — no `.tga`/`.png` here. Palette 255 is transparent. Flags apply only on first load.
7. `^` colour codes are disabled in 0.8.2 — `"^1Red"` draws literally. Use the 1/2 marker, `strconv`, +128, or `rgb`. Text is bytes, not UTF-8.
8. **The clip area is global, never nested, never auto-reset.** A leaked clip rect clips the console, the menu and subsequent frames. Always `drawresetcliparea()` before returning.
9. The canvas size varies with `scr_sbarscale`, `scr_autoscale` (fractional!) and `scr_pixelaspect`. Place everything relative to `virtsize` edges; never hardcode 320×200 or the window size.
10. `scr_sbaralpha` and `viewsize` don't fade or hide a CSQC HUD; your HUD covers the crosshair, and the console/menu draw over your HUD.
11. The `float` return values of the drawing builtins are never set — ignore them. `drawstring`'s `drawflag` parameter is not optional in the signature.
12. The pic cache lives per CSQC load: it is cleared on map change/disconnect and on texture reloads — precache again in each `CSQC_Init`.

## Sources

- [Ironwail 0.8.2 sources][ironwail]: `pr_cmds.c` (the builtin table, the drawing builtins and their pic cache, `strconv`), `gl_draw.c` (pic loading, character, pic and fill drawing, clipping, the canvas transforms), `sbar.c` (calls to `CSQC_DrawHud` and `CSQC_DrawScores`), `gl_screen.c` (draw order, `scr_sbarscale`, `scr_autoscale`), `gl_vidsdl.c` (`scr_pixelaspect`), `menu.c` (the Scale option), `gl_texmgr.c` and `gl_shaders.h` (texture wrapping, colour tinting)
- Uplifter's CSQC (a mod by QuakeBook's author): `airquake_hud.qc`, and the extensions file `qsextensions.qc` for the flag names
- Example code compiled with [FTEQCC][fteqcc]

[ironwail]: https://github.com/andrei-drexler/ironwail
[prcmds]: https://github.com/andrei-drexler/ironwail/blob/v0.8.2/Quake/pr_cmds.c
[gldraw]: https://github.com/andrei-drexler/ironwail/blob/v0.8.2/Quake/gl_draw.c
[glscreen]: https://github.com/andrei-drexler/ironwail/blob/v0.8.2/Quake/gl_screen.c
[sbar]: https://github.com/andrei-drexler/ironwail/blob/v0.8.2/Quake/sbar.c
[fteqcc]: https://www.fteqcc.org/
