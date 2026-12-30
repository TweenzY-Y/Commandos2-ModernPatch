# Commandos2-ModernPatch — technical notes

Reference target: Steam `Comm2.exe` (8 379 904 bytes, SHA-256
`3645321656e05fab2cb91cff7d416152c9276d821ffef85cd0399bd4a15d1aaa`), 32-bit, fixed
image base `0x400000` (no ASLR). The executable has full MSVC RTTI (≈950 classes),
which was used to name objects; `src/rtti_vtables.h` maps vtable addresses to class
names for the diagnostics. Many code references go through an incremental-linking
jump table at `0x401000+`.

The mod is a proxy `ddraw.dll` (the game imports only `DirectDrawCreate`). At load it
checks the build (string `NoLimitedFps` at `0xAEC13C`, a known vtable entry) and
patches `call rel32` sites, vtable slots and a few function entries. It forwards
DirectDraw to cnc-ddraw (`Commandos2-ModernPatch\cnc-ddraw\ddraw.dll`, config passed through
`CNC_DDRAW_CONFIG_FILE`) or to the system `ddraw.dll`.

## Game versions

The GOG release `comm2.exe` (8 192 056 bytes, SHA-256
`f4ca330c86ad3fad293a26ba2d3425dbb69002494e6fb524e13936fcb60253be`, identical to the
Steam `Legacy\comm2.exe`) is the original 2001 build (MSVC 6, no RTTI); the Steam
executable is a 2016 rebuild of the same code (MSVC 9). Object layouts (CJuego, mission,
camera, objects, inventory, canvas) are the same; code and data addresses differ. All
addresses are variables in `addr::`, set to the Steam values and replaced by
`UseGogAddresses()` when the GOG build is detected ("NoLimitedFps" at `0xB06508` and the
world viewer vtable `0xAEB90C`). Features not ported yet have address 0 and are skipped.
GOG-specific differences: the WinMain loop locals (lock info `+0x18`, no-draw flag
`+0x17`, video `+0x90`, have-video `+0x9C`, surface info `+0x11C`); the face sequence
draw pushes `edi` before its check (separate stub); `CJuego::DrawCursor` calls the cursor
draw instead of jumping to it; the cursor's set-position inlines the immediate draw and
calls the inner draw `0x90AD70` (thiscall, 3 arguments) from `0x90AC69` and `0x90AD5F`.
The GOG addresses were found by aligning the calls and data references of matching
functions, starting from the main loop and unique strings, and checked by comparing the
disassembly.

GOG build, pause menu and interface scaling: `CMAMenuInGame` vtable `0xAE8E60` (draw
`0x464150`: world `0x464168`, screen size `0x464178`, backdrop blit `0x4325c0` at
`0x4641f0`; activate `0x464270`: menu size `0x46427d`/`0x464289`, layout `0x4642d0`).
The in-game menu's "show window + layout" (Steam `0x7ab030`) is inlined at many places,
so the layout's screen size (`0x47acb6` in `0x47aca0`) is forced while the pause menu is
the current screen. Mission activate `0x464e9d`/`0x464eb7`, loading screens `0x517935`,
`0x518fbf`, `0x51a519`; video set mode `0x40ee70`. Cursor reads `0x415288`, `0x40eeb7`,
thunk `0x404d88`. Inventory manager draw wrapper `0x49a180` (called at `0x45bd08`,
`0x4619eb`), mission draw in it at `0x4c53f2`; notebook `0x52ab20` at `0x461828`. The root
window class (`V_CVentana`) is not identifiable without RTTI: its vtable is read from the
first mission's root window (`mission+0x59C` -> `+4`).

GOG build, cheats and inventory quick clicks: mission input `0x60ec10` (called at
`0x51cb10`), password matcher `0x718fc0` at `0x60ec66` (object `0xB652A8`, original password
`GONZOANDJON`), cheat flag `CJuego+0xEA`; grid event case table `0x5d5540`. The water
rasterizer and span renderer are inlined into larger functions in this build, so the
water optimizations are not available. The camera's map draw wrapper is inlined too; the
map background cache hooks the inner map draw instead (see below).

GOG build, HD mode and map fixes: size getters `0x4ecf30`/`0x4ecf80`/`0x4ecfd0`/`0x4ed010`/
`0x4ed070`, clamps `0x4ecf12`/`0x4ec4cf`, `SetVideoMode` `0x4546e0` (six callers), label
`0x476110` (lookup `0x414ef0` at `0x47614a`), steps `0x476374`, `0x476b7e`, `0x476d28`
(previous) and `0x476c60`, `0x476deb` (next); map blitters (dispatchers `0x953890` scaled,
`0x953c50` zoom 1.0, picked at `0x953ea0`): `0x95ef80`/`0x95f7f0`/`0x95c140` (called at
`0x953c15`/`0x953c22`/`0x953bdb`) and `0x958e20`/`0x95dc70`/`0x95e4b0` (called at
`0x953e34`/`0x953e68`/`0x953e75`), tile cache cap `0x9522ce`; `WindowFromPoint` IAT
`0xBAAC18`, called at `0x402411`/`0x40eecd`.

## Main loop

`WinMain` loop (≈`0x4051f0`–`0x40536f`), one iteration =

1. message pump `0x4027e0`, DirectInput/cursor update `0x8ed9d0`,
2. `CJuego::Update` `0x7956f0` — one logic tick (screen `vtbl[2]`; for the mission
   `0x44bc10`, tick counter `mission+0x5A4`),
3. canvas init `0x7caf00`, `Lock` `0x7cde80`,
4. `CJuego::Frame` `0x792e10` — screen `vtbl[3]` draw, cursor `0x81e990`, and the
   frame limiter `0x7922b0` (sleeps to `1000/25` ms; target fps `mission+0x5B0`),
5. `Unlock` `0x7cdf00`, `Present` `0x7ce430`, canvas reset `0x7cacd0`.

Globals: `CJuego*` `0xBCBAD4` (screen state `+0x2C`, transition `+0xEC`, limiter flag
`+0xC4`, cursor object `+0xD0`), mission `0xBD57EC`, adaptive frame skipping
`0xBB432C`. Screen state 1 = mission (`CMAJuego`), 7 = inventory (`CMAInventario`);
`0x790f40` returns the current screen object.

Rendering is software, 16-bit 565, into a locked DirectDraw surface; the WinMain stack
frame holds the canvas (`esp+0x44`), video object (`+0x5C`), lock info (`+0x14`) and
surface info (`+0xE8`).

## Frame pacing (hooks at `0x405239`, `0x40529b`, `0x40535c`)

- After `Update`: record the tick time on a fixed 40 ms schedule, clear adaptive
  frame skipping.
- `Frame`: disable the game's limiter (`CJuego+0xC4`), draw with interpolation
  factor 0.
- End of iteration: until the next tick is due, repeat the WinMain sequence
  (init canvas, lock, `Frame`, unlock, present) with a growing interpolation factor,
  then wait for the tick deadline.

Frame clock: all frames (the tick's own frame and the extra frames) follow one steady
clock of `1000 / MaxFps` ms. After the update the tick's frame waits for its slot (before
the surface is locked) and is drawn with the matching interpolation factor; extra frames
take the following slots until the next tick is due. With `Debug=1` the log contains a
histogram of frame intervals (4 ms buckets) every 5 seconds.

## Interpolation

- **Camera** — world viewer `CVentanaVisorMundo` (vtable `0xAF37C4`), `vtbl[2]` is its
  draw. Camera object at `viewer+0xDC`: position `+0x68/+0x6C`, zoom `+0x74`. Replaced
  during the draw and restored.
- **Objects** — every renderable container is projected to the screen by `0x7f7240`
  (thiscall, 4 args; call sites `0x7e6960`, `0x7e8d80`, `0x80382f`) from its world
  position at `+0x14`. Projections are cached per draw id (`mission+0x634`), so extra
  frames re-project. Containers holding `CVisualGraficoPolygon` (`0xAF7024`, vision
  cones; visuals array `+0x8C`, count `+0x90`) or drawn at several positions within one
  tick are not interpolated. Jumps over 150 units snap.

- **Zoom** — `cam+0x74` is world units per screen pixel (screen = (world − pos) / zoom),
  but the draw uses values derived from it once per tick (camera setup `0x7ebfff`):
  `+0x70` = 1 / zoom and the view size `+0x94/+0x98` = window size (`+0x80/+0x84`) ×
  zoom; the map background (`cam+0x10C`) has its own drawing scale `+0x2C` = camera
  scale (`+0x28`) × `+0x24` (1 / bitmap level scale) and `+0x30` = 1 / `+0x2C`. All of
  them are set for the interpolated zoom during the draw and restored afterwards (the
  game's background update would also reload map tiles, and change the bitmap level).
  Zoom and position changes between two ticks form a scaling around one fixed screen
  point (per axis S = (pos1 − pos0) / (zoom0 − zoom1)); the zoom is interpolated
  geometrically and the position chosen so that this point stays in place.
- **Rotation** (interiors, Alt + middle mouse button) — angle at `cam+0x28` (2^32 = one
  turn) and the projection matrix at `cam+0x38` (see `0x7e1c60`: `x = c*px + s*py + T0`,
  `y = s*kB*px - c*kB*py + ... + T1`, rows at `+0x38/+0x3C`, `+0x44/+0x48`,
  `+0x50/+0x54`, translation `+0x5C/+0x60`; screen = (proj - pos) * `+0x70`). The angle
  is interpolated, the matrix rebuilt, and the position chosen so that the ground point
  W which the game's own change from tick to tick leaves in place stays in place: with
  ground rows R = [[c, s], [r, q]] (`+0x38/+0x3C`, `+0x50/+0x54`), W solves
  (R0 − R1) W = pos0 − pos1 + T1 − T0. A turn of 45° or more in one tick (outdoor maps:
  Alt + left / right mouse button turns the view by 90° at once) is a view switch: the
  angle and the position snap, as in the original. Interiors are rendered
  in 3D into an image (`cam+0xA0`) only when the camera's changed flag `cam+0x124` is set
  (world draw `0x7ea8a7`), once per tick; during a rotation the flag is set for extra
  frames so the room is rendered with the interpolated angle. While the middle button is
  held the cursor is not polled in extra frames (the rotation uses the cursor movement).
- **Tilt** (peeking through a door up/down) — the z column of the matrix (`+0x40/+0x4C/+0x58`)
  and the row factors kA/kB change; they are interpolated with the angle. When the fixed
  point cannot be solved (tilt only, near-horizontal view in the door peek window) the
  position is interpolated linearly.

## Per-draw animations (must not advance in extra frames)

Found with heap diffs and hardware write watchpoints (`Debug=2`):

- 3D portraits: `CVisorSecuencias3D` draw `0x92a5f0` advances one keyframe per call —
  extra frames jump to its draw-only tail `0x92a673`.
- Animated arrow cursor: `0x437d30` → `0x51c270` (15 frames, called from the mission draw
  at `0x44bd10`) — skipped in extra frames.
- Text input caret (save name, "keyed mission"): the text field draw `0x87f090` does
  `inc [this+0x1C]` per call and toggles the caret (`[this+0x20]`) every 4 calls — in
  extra frames the counter is pre-decremented (call sites `0x79c057`, `0x7b7ecf`,
  `0x7ba3de`, `0x7bb1f8`, `0x87f19a`).
- Inventory pick-up shine (bonus books): the inventory manager's draw `0x8a00b0` advances
  the effect (`0x92fd70`, call `0x8a01b9`: sweep offset +6 per step, then fade level -4)
  and draws it (`0x92fe20`, call `0x8a01d3`) on every draw. The step only runs in tick
  frames; extra frames draw an in-between frame made with the effect's frame generator
  `0x92fbc0` (pure: returns a new image) and delete it afterwards.
- Briefings (`CMABriefing` `0xB1333C`): the map fly-over advances per draw — no extra
  frames on that screen.

## Mouse

All cursor reads use `GetCursorPos` (IAT `0xC19DF8`). The arrow sprite position is
polled once per tick by `0x402e00`; the mod calls it before every extra frame.
Inventory drag: inventory manager `[[0xBD57F0]]`, grid window `+0x4C`
(`CVentanaCuadriculaInv`, dragged item `+0xA0`, outline position `+0xA4/+0xA8`); the
item is drawn by the manager's draw `0x8a00b0` at `+0x58/+0x5C`. These are shifted by
the cursor movement since the tick during extra frames.

## Resolution

Video mode index at options (`0xBCBADC`) `+0x54`: 0–3 = 640×480, 800×600, 1024×768 and
1280×720 (Steam) / 1280×1024 (GOG; its options screen offers only 0–2). The patch adds
mode 4 with the `HDResolution` size: the size getters (by index `0x413f20`/`0x413f60`,
current `0x413fa0`/`0x413fe0`/`0x414040` — the latter returns its output pointer) are
replaced; the clamps to 3 in the setter (`0x415ba2`) and the options loader (`0x414d89`,
key `MODOVIDEO`) are raised to 4 (the original game clamps a saved 4 back to 3). Video
options screen (`CPantallaMenuOpcionesVideo`, mode at `+0xD4`): the previous/next steps
(`0x7b3973`, `0x7b39d3`; inlined five times in the GOG build) call the patch instead;
applying a mode builds the size from a 4-entry switch (0×0 otherwise) and calls
`CJuego::SetVideoMode` (`0x7920d0`, from `0x402a76`/`0x7b391b`): 0×0 with mode 4 becomes
the HD size. The label (`0x7b30d0`, called at `0x7b3951`) has no entry for mode 4: it is
drawn as mode 0 with the resource text lookup (`0x8dfea0` at `0x7b3112`, fourcc key ->
char*) answered with the HD label. Earlier versions replaced mode 3 on Steam: players who
had it are moved to mode 4 once (`HDModeMigrated` in the ini). Menus are fixed 640×480 (`0x414020`/`0x414030`); `CMAMenuInGame`
(`0xB176AC`) activation (`0x7ab1a9`, `0x7ab1b5`) is patched to keep the game resolution
— its draw (`0x7aaec0`) and the menu layout (`0x7ae010`) already centre a 640×480 menu
on larger screens.

### Game bug: crash at high resolutions

The camera's map draw picks a blit dispatcher by zoom at `0x857b36`: `0x857570` for a
zoom other than 1.0, `0x8578c0` for zoom 1.0. Each dispatcher calls one of three
blitters, depending on the lighting:

| Dispatcher | Blitters | Call sites |
|---|---|---|
| scaled `0x857570` | `0x856880`, `0x856ea0`, `0x854440` | `0x857851`, `0x85788f`, `0x8577ea` |
| zoom 1.0 `0x8578c0` | `0x851420`, `0x8553f0`, `0x855c40` | `0x857a26`, `0x857a88`, `0x857ac8` |

They split the source area into 64×64 tiles and keep per-tile bookkeeping in arrays of
a fixed size. The scaled blitters keep one entry per tile column/row on the stack: 24
columns (`esp+0x64`, 12-byte entries) and 22 rows (`esp+0x188`, 16-byte entries). All of
them fill a row of tile pointers at `0xC10248` (fill functions `0x84b9f0` / `0x848000`).
At 1920×1080 a zoomed view spans ~28 columns and the game crashes when zooming in; from
2560 pixels wide or 1440 high it crashes already at zoom 1.0, right after a mission
loads (also without the rest of the patch). The patch hooks all six call sites and
splits large blits into rectangles of at most 16 tiles per side (the zoom-1.0 blitters
draw one source pixel per screen pixel):

```
bool Blit(uint16_t* dst, int pitchPx, float srcX, float srcY, int w, int h, uint32_t extra)
```

(thiscall, `ret 0x1c`; `this+0x30` = source pixels per screen pixel, `this+0x20` =
source pixels per world unit; note that the function pushes `ecx` early, so its own
`[esp+...]` argument references are shifted by 4). This fix is applied whenever the
build check passes, independent of `Enabled`.

### Cursor stops before the screen edge

The game only takes the mouse position while `WindowFromPoint(cursor)` returns its window
(arrow poll `0x402e00`, call at `0x402e51`; mouse input at `0x8eda0b`). cnc-ddraw reports
the cursor in game pixels, so with a game resolution larger than the desktop (the image
is scaled down) the point leaves the real screen before the game's right and bottom
edge and the cursor stops there in missions. The patch replaces both calls: while the
game window is in the foreground, points inside the current video mode (`0x8ed510`)
belong to the game window.

### Game bug: holes in the map when zoomed out

The map tile cache is set up at `0x858730`: (screen tiles + 1) × zoom-out factor
columns and rows, with the columns capped at 24 (`mov eax, 0x18` at `0x8587ce`, matching
the blitter arrays above). Zoomed out at 1920×1080 about 62 columns are visible; tiles
outside the cache are skipped by the blitter (tile state `!= 2`), leaving holes that show
old frame contents. Since large blits are split, the cap is raised to 96 columns.

## Full-screen pause menu

The pause menu is told the screen is 640×480 (`GetScreenSize` `0x8ed510` at `0x7aaee8`
and, via `0x7ab077`, at `0x7ae026`), so it lays out in the top-left corner. Per frame:
the world is drawn in HD (`0x7aaed8`), the corner is saved; the translucent backdrop
blit (`0x7aaf61` → `0x7d3fe0`) is rendered once onto black and white to recover alpha
and premultiplied colour (cached, pre-scaled); menu windows are what differs from
"backdrop over world". After the frame the corner is restored, the backdrop is blended
over the HD world and the windows are drawn scaled. The arrow is drawn afterwards at the
real mouse position (`0x793199`, `0x791138`). `GetCursorPos` for logic (`0x8e1567`,
`0x8ed9f5`, thunk `0x4067dc`) and mouse messages (window subclass) are mapped back to
menu space; the arrow poll `0x402e41` is not, because the game also draws the arrow
immediately on mouse moves (`0x81ea20` → `0x81e830`).

## HD menus

Steam version, with cnc-ddraw. The Modding Toolkit makes the pictures from the player's own game, in
`Commandos2-ModernPatch\hd`. A screen without its folder there is drawn by the game as before, and
`HDMenuArt=0` (not in the ini by default) turns all of them off, like starting the game with `Enabled=0`.

The game keeps running its own 640x480 screen underneath. The patch draws the finished picture over
it and translates the mouse from the new controls to the old ones, and writes the names, lists
and values that change with a font of the pack. The files of each part are listed at the top of its
header: `src/menu_hd.h` (screens), `controls_hd.h` (Configure Controls, which edits the key mapping
itself), `back_hd.h` (BACK button), `loading_hd.h`, `history_hd.h` (texts that open a mission),
`photo_hd.h` (torn photos) and `video_hd.h` (videos, played instead of `DATA\WOFIP`).

## Interface scaling (`UIScale`)

The mission's windows are a flat list under its root window (window manager
`mission+0x59C`, root at `+4`, `V_CVentana` vtable `0xAF2E94`, draw = slot 2): the world
viewer (`CVentanaVisorMundo`, `0xAF37C4`) covering the screen and small interface windows
at native size (CVentana rect `+0x34`..`+0x40`, children list sentinel `+0x4C`, first node
`+0x50`, node `+4` next, `+8` window). Before the root draws, the rectangles of the
non-viewer children are united per screen quarter. The world viewer hook saves these
areas right after the main viewer has drawn; after the root has drawn, whatever differs
is the interface (whichever routine drew it). The world is put back and the interface is
drawn enlarged ("sharp bilinear"), anchored to its corner; unchanged pixels enclosed by
interface pixels (same colour as the world by chance) are filled in.

Mouse: mouse messages (window subclass) and the game's `GetCursorPos` reads (`0x8e1567`,
`0x8ed9f5`, thunk `0x4067dc`) inside an enlarged area are mapped back to the original
area — the windows' hover state comes from the messages, clicks from the event
dispatcher `0x796580`. The arrow is drawn at the real mouse position (`0x793199`,
`0x791138`); the extra-frame inventory drag shift maps the polled cursor too.

Inventory: the manager's draw (thunk `0x8a5940` → `0x8a00b0`, from `0x7a7678` and
`0x7a8486`) first draws the whole mission (`0x44bcf0` at `0x8a00cd`, i.e. after the
interface composite), then the dragged item with its shadow and the pick-up shine in the
game's coordinates. After the mission draw the interface areas and a box around the
game's mouse position are saved and filled black; the manager's draw is repeated over
white (mission draw and shine step skipped) to recover alpha and premultiplied colour.
The areas are drawn enlarged at their places, the box enlarged around the real mouse.
Only the bounding box of what the manager actually drew (not black over black or not
white over white) is processed; usually that is just the dragged item or nothing.

Speed: the enlargement precomputes the source columns and rows once per blit, blends
the three RGB565 channels with one integer multiplication (5-bit weights), copies pixels
that need no blending and only covers the destination of the non-empty mask. The
interface composite keeps the enlarged result per area (screen runs of drawn pixels);
when an area's interface layer, mask and placement equal the previous frame's, the runs
are copied back instead of enlarging again (the result does not depend on the world
below, as the composite has no translucent pixels).

Mission notebook / object info (`CMAManual`, vtable `0xB16F14`, state 15; draw
`0x7a82b0` = mission, then `0x5e94c0` at `0x7a82c8`): what the notebook draws over the
mission is enlarged per screen quarter, anchored to the corner, with the mouse mapped
back while it is shown.

### Loading screens

The mission loading screen (object `[0xBCBB14]`, begin `0x4079d0` called at `0x44c901`;
generic "Loading, please wait" begin `0x4075c0` called at `0x44d4c5`/`0x44e076`) draws a
fixed 640×480 layout and presents frames itself. Originally the display was 640×480
whenever it appeared from the pause menu; with the HD pause menu, and in the mission
(quick save / load), it appeared in a corner or small in the middle. Before it starts the
patch switches the video mode to 640×480 with the video object's own mode change
(`[0xC15BDC]`: `0x8ed510` get, `0x8ed530` set) — the game's SetMode `0x402a00` would also
notify the half-loaded mission (`0x7920d0`) and crash. After the update, if the game is
still on the same screen (quick save), the previous mode is restored; otherwise the
briefing / mission set their resolution. `CMAJuego::Activate` (`0x7abc10`) keeps 640×480
while a mission reload is pending (byte `+9`, reload `0x447640` at `0x7abc46`) and switches
to the game resolution afterwards.

## Zoom memory

Entering or leaving a building, or looking into one, shows another scene in the world
viewer through `0x483a10` (GOG `0x51e780`; thiscall: scene index, ?, ?, x, y, scale,
?, ?; `ret 0x20`). The scale is screen pixels per world unit (camera `+0x70`); most
callers pass -1, which the game replaces with the scene's default (scene `+0x118`), the
outdoor map passes its default explicitly. Scenes: list at `[0xBCEE6C]+0x7A0` (GOG
`[0xB64A28]+0x79C`; data `+4`, count `+8`, 0x288 bytes each), kind `+0xEC` (0 = outdoor
map); viewer: scene `+0x124`, camera `+0xDC`; main viewer `[[mission]+0x1C]+0x24`. For
the main viewer the patch stores the zoom relative to the scene's default when the scene
changes, separately for outdoor maps and interiors, and passes the remembered zoom when
the caller asks for the default. The memory is reset when the mission changes.

## Diagnostics

Always on: a vectored exception handler logs access violations inside the game code
(address, registers and the last map-background blits) to `Commandos2-ModernPatch.log`
before the game terminates.

`Debug=1`: frame statistics, the mission's window tree (classes, vtables, rectangles)
shortly after each state change, and the current screen's vtable when it changes.

`Debug=2`: heap scan for RTTI objects, per-extra-frame memory diffs with owner
attribution, automatic captures in menus/inventory and hardware watchpoints (DR0–DR3 via
`SetThreadContext` + vectored exception handler) logging the writing instruction and
the call stack.

## Enemy view with the right mouse button (`RightClickEnemyView`)

The addresses are those of the Steam version; `UseGogAddresses` has the GOG ones. The
mission's mouse handler asks at `0x897994` whether the thing under the mouse belongs to the
player (`0x88e3a0`), both when the right button is pressed and when it is released, and not
when there is a cursor to cancel. The patch hooks that call and acts on the release if the
press reached it too and the mouse did not move (a drag draws the selection box).

What the mouse can point at depends on the cursor (`+0x30` of the mission interface
`[[0xBD57EC]+0x18]`: 0 normal, 3 eye), and the normal one passes through enemies. The
patch looks again (`0x4847a0`) with the eye cursor set for that call only. The camera keeps
its last answer with its mouse position (`+0x1E4`/`+0x1E8`), so that is invalidated before
and after. Then it calls the game's own functions on the mission `[0xBCEE6C]`: show a view
`0x451540`, hide it `0x4515a0`, put the eye on the ground `0x4514e0`, remove it `0x4515b0`;
`0x4ee1e0` tells whether somebody's view can be shown.

## Cheats

The mission input handler `0x4a87b0` (called at `0x4477ae`) passes typed characters
(`WM_CHAR`) to a password matcher (`0x5ca430` on `0xBCF134`, call at `0x4a8826`); on a
match it sets `CJuego+0xEA`, which enables the cheat keys (table `0xB933A0`, 7 entries of
0x1C bytes: modifiers, key, handler, arguments). The Steam build changed the password
from `GONZOANDJON` (original, Legacy) to `PYROFOREVER`. The patch replaces the matcher
to accept both in any letter case, and with `Cheats=1` sets the flag before every input
event.

## Letter keys for the camera, key presets

The addresses are those of the Steam version; `UseGogAddresses` has the GOG ones. The key
mapping `MAPEADOINPUT.MSB` is read from the player's OUTPUT folder, or from `DATA\INTERFAZ`
when there is none; lines are `( ACTION ( KEY KEY ) )` and an action can have several. The
file in `DATA` is binary in the GOG version (`BSMB`, see `BinaryKeyMap`); the game reads
both forms. The mapping object holds the keys from `+4` (0x68 bytes each) and for
every action a count and a list of combinations at `+0x3898`/`+0x389C` (12 bytes per
action). `0x793760` (`[0xBCBAD4]`) loads the file again.

- **Scrolling:** `0x79b340` tells whether an action's key is held, but only 32 keys are
  tracked and no letter is one of them, so a letter mapped to `SCROLL_UP` never scrolls. The
  patch answers for letters (alone or with ALT) at the calls for `SCROLL_x` (`0x439c2c`..),
  `CAMARA_LEFT/RIGHT` (`0x439cdb`, `0x439d1f`) and `VEHICULO_x` (`0x89bacc`.., `0x8cb2c6`..).
- **Buttons:** the action buttons cut the key's name to one letter (`0x939db9`, drawn at
  `0x939e52`); the patch draws the whole combination and widens the box behind it.
- **Presets:** made from the game's own mapping (`0x8e7d70`, reads a game file as text) and
  written to OUTPUT. A mapping that is no preset is first saved as `MAPEADOINPUT-OWN.MSB`.
- **Configure Controls:** the panel loads with `0x7c08f0` (argument 1 = Reset) and writes
  with `0x7c0820`, always the default mapping with single letters. For a mapping with more
  than that, the patch writes once when it opens, and on closing carries only the
  differences into the real mapping.

## Settings menu (Ctrl+Shift+F10)

The hotkey is polled in the update hook. While the menu is open the game's logic update
(`0x7956f0`) is skipped, so the game is paused while frames (including extra frames) are
still drawn; the window subclass consumes mouse and keyboard messages, and the logic stays
paused until the keys/buttons used to close the menu are released. The panel is drawn with
GDI into a 32-bit DIB only when it changes, converted to RGB565 and copied over every
presented frame (after the pause composite); the rest of the screen is darkened, the game's arrow is not drawn
(cursor draw hooks `0x793199`/`0x791138`, and the immediate draw on position
changes `0x81e910` at `0x81ea45`; the extra frames do not poll the cursor) and the system arrow (drawn over black and white for alpha) is drawn at the mouse position.

Every change is written to the ini immediately (`WritePrivateProfileString`, comments
are kept). Options that can change while the game runs take effect at once (hooks for
`UIScale`/`PauseMenuScale` are installed on demand; `HDResolution` applies when the video mode is next set); `HDMenus`,
`CncDDraw`, `Optimizations`, `Debug` and `Profile` apply after a restart. The main hooks
are installed also with `Enabled=0` (they pass everything through) so smoothing can be
switched on from the menu.

## Configuration file

`GetPrivateProfile*` does not understand a UTF-8 byte order mark: the section header
would not match and every setting would silently fall back to its default. A BOM is
stripped from the ini at startup.

## Performance: water rendering

Water (`CBitmapAgua`, vtable `0xB1B508`) is drawn by a software polygon rasterizer
(`0x834000`–`0x83b000`) every frame, so with extra frames its cost scales with the frame
rate. Two hot functions are replaced (`Optimizations=1`, default):

- `0x839840` — texture coordinates at a polygon edge for a scanline (x87 code with a
  manual float-to-int truncation) — SSE version.
- `0x83a2d0` — the water span renderer for one run of the water mask on a screen row
  (256×256 8-bit texture through a 16-bit palette); the original keeps its pixel loop
  state in global variables. Literal C translation with the loop in registers.

Both are compared with the originals on random inputs at startup and only applied if
the results are identical.

## Profiler

`Profile=1` (development only) starts a thread that samples the main thread's EIP about
every millisecond and logs the hottest game code addresses (16-byte buckets) and, for
samples outside the game, the nearest game return address, every 10 seconds. Samples in
the patch itself are logged as offsets in `ddraw.dll`; build with `/link /MAP` to look
them up.

## Performance: map background cache

The camera's map draw `0x7e7de0` (thiscall(canvas, context), called from the world
draw at `0x7eaeab` before the objects) draws the background tiles and the animated
water. Between two logic ticks its output only depends on the camera, so the patch
keeps a copy of what the tick frame drew (per camera, canvas clip rectangle) and, in
extra frames whose camera state (position, zoom, view size, flags) and canvas are
identical, copies it back instead of drawing again. While the camera moves everything
is drawn normally. Part of `Optimizations=1`.

GOG build: the wrapper is inlined into the world draw `0x90fbf0`, which calls the inner
map draw `0x90e030` (Steam `0x7e75b0`; thiscall(canvas, background, origin), `ret 0xC`)
at `0x90fd50` with a canvas clipped to the view. The patch caches that call; the
background pointer takes the place of the context flags in the cache key.

### Game bug: crash while drawing a polygon outline

The polygon outline routine `0x81b340` (GOG `0x9469f0`) allocates three row buffers of
width + 2 bytes (allocations at `0x81b3b9`, `0x81b3c3`, `0x81b3cb`; GOG `0x946a67`,
`0x946a71`, `0x946a7b`), but its neighbour scan (`0x81b5dd`) reads index width + 2. When
a buffer ends at the end of a memory page this is an access violation. The patch
allocates them with 4 extra zero bytes.

### Game bug: crash during an alarm

The routine that turns an effect image into a sprite (row loop `0x80a790`, GOG
`0x90c3d0`; many of them during an alarm) reads, for every non-empty pixel, the pixel
above it at row pointer − row size. For row 0 that is memory before the image, and the
value is used as a table index. The patch gives row 0 a copy of itself preceded by a
row of zeros (row pointer load at `0x80a79a`, GOG `0x90c537`).

### Game bug: crash with many key combinations

The key mapping (`MAPEADOINPUT.MSB`, loaded by `0x7a5c50`) keeps for every key a fixed
list of 20 actions that use it (key record of 0x68 bytes: count at `+0x14`, list at
`+0x18`), and `0x7a5f10` appends without checking the limit. ALT is already in 19 of the
default mapping's entries, so two more ALT combinations overwrite the next key and crash
the game. The list is only searched for actions whose last key was pressed, so the patch
lists a combination under its last key only. GOG: loaded by `0x466640`, appended at
`0x4668e4`.

### Game bug: quick clicks ignored in the inventory

The game detects double clicks itself (`0x7967b0`): a left click within the Windows
double-click time and 5 pixels of the previous one becomes event `0x208` instead of
`0x202`. The inventory grid (`CVentanaCuadriculaInv`, handler `0x930790`) only reacts to
`0x202`, so quickly picking up and dropping an item in the same place did nothing. Its
switch maps `event - 0x201` through the byte table at `0x93092C`; the patch sends `0x208`
to the `0x202` case, as the game already does for `0x20A`/`0x204`. Applied independent of
`Enabled`.

### Game bug: no mission starts after an incorrect key

The Missions screen (`CPantallaMenuMisiones`) keeps the last key entered in KEYED MISSION
and tries it on every start (`0x7c36a0`, GOG `0x48e060`). An emptied field does not replace
it (`0x885d40`, GOG `0x8e1730`, ignores blank text), so after an incorrect key every start
ends in "INCORRECT KEY". The patch clears the key and the field at the call that opens the
message (`0x7c37e6`, GOG `0x48e1a2`). Once the message is answered the game repeats the
click on Start Game and gets to that call again; only then is the key cleared, because
without a key the repeated click would start the selected mission. Applied independent of `Enabled`.
