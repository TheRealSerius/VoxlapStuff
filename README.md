# Voxed Modern

Voxed is Ken Silverman's voxel map editor for the Voxlap engine (http://advsys.net/ken).
This build ("VoxlapStuff") keeps the original engine, but replaces the 1996-era
controls with modern, familiar ones.

## What is in this package

| File | Description |
|---|---|
| `voxed.exe` | The editor (32-bit, Windows) |
| `Maps/Ghost_Town_2048.vxl` | The Ace of Spades map "Ghost Town" (by Serious_Sim), converted to this engine's 2048x2048 format |
| `Maps/Ghost_Town.txt` | Original description of the map |

## Getting started

Double-click `voxed.exe`, or launch it with a map:

```
voxed.exe Maps\Ghost_Town_2048.vxl
```

(Dragging the .vxl file onto voxed.exe works too.)

Launched without arguments, the editor opens a **blank map**: a single bottom
layer used as a reference floor, colored as a subtle 16x16 gray checkerboard
with 1-voxel zone grid lines: black every 64 voxels, neon green every 256,
neon pink every 512. Everything above the floor is empty air, ready to build.
The camera starts hovering above the center of the floor.

## Modern bindings

### Camera

| Input | Action |
|---|---|
| Z / S | Move forward / backward |
| Q / D | Strafe left / right |
| Space | Fly up |
| Left Ctrl | Fly down |
| Left Shift (hold) | Slow movement (x0.25) |
| Mouse button 5 / X2 (hold) | Fast movement (x4) |
| Mouse | Look around (vertical axis is not inverted; `Y` still toggles inversion) |

Keys are matched by physical position (scancodes): ZQSD on AZERTY = WASD on QWERTY.

### Edit / Paint modes

| Input | Action |
|---|---|
| Enter, or mouse button 4 / X1 | Toggle EDIT / PAINT mode |

- **EDIT mode**: place and remove blocks.
- **PAINT mode**: recolor voxels without touching the geometry.

### Mouse buttons (left = build, right = remove)

| Input | EDIT mode | PAINT mode |
|---|---|---|
| Left click | Place a block on the aimed surface (the edit cursor follows the new block, like the original editor) | Apply the current color |
| Right click | Delete the aimed block | Pipette: lift the color of the aimed voxel |
| Hold a button | Auto-repeat: immediate, then every 150 ms after a short delay (EDIT mode); no delay, every 150 ms (PAINT mode) | Same |
| Shift + Left click | Add a sphere (blob) of the current brush radius, one per click | Paint a color sphere of the brush radius |
| Shift + Right click | Delete that sphere | - |

### Brush size

| Input | Action |
|---|---|
| Mouse wheel | Brush radius from 1 to 64 |
| A / E | Radius -1 / +1 (hold to repeat) |

### Edit cursor (the 3D cursor used by the shape tools)

| Input | Action |
|---|---|
| Arrow keys | Move the edit cursor |
| Right Shift / Right Ctrl | Cursor up / down |
| O | Drop a floating cursor (shape tools need 2 or 3 of them) |
| Shift+Backspace | Remove the most recent cursor |
| Middle click (wheel click) | Toggle CURSOR MOVE mode: the camera freezes and ZQSD / arrows / Space / Ctrl steer the edit cursor instead |

### Undo

| Input | Action |
|---|---|
| Backspace | Undo, step by step (history of the last 8 edits) |
| \ (backslash) | Revert / re-apply the live preview of the last shape edit |

Backspace works everywhere, including while the color selector is open (it just
closes it). Every mouse edit is undoable: place / remove block, paint strokes,
blobs, shapes - each edit is one undo step. The history is cleared when a new
map is loaded.

### Other handy keys (unchanged from the original Voxed)

| Key | Action |
|---|---|
| Tab | Lift the color under the crosshair |
| X | Paint color permanently |
| G | Color selector |
| F | Insert a .KV6/.KVX/.VOX model, or a .VXL map (512x512 Ace of Spades maps are converted to a movable, mirrorable sprite on the fly) |
| C | Select a .PNG texture |
| V | Project-paint the selected .PNG |
| K / Shift+K | Insert / delete ellipsoid |
| M / Shift+M | Insert / delete 3D convex hull |
| F11 | Debug overlay (keyboard / movement diagnosis) |

### Inserting a .VXL map as a model (F)

Press F and pick a .VXL file: small maps (up to 1024x1024, e.g. Ace of
Spades 512x512 levels) are converted on the fly into a sprite, like .KV6
models. The sprite can then be moved with the arrow keys / PgUp / PgDn,
rotated with , and ., mirrored with KP. and dragged with the mouse.
The converted model is cached as a .kv6 file next to the source .vxl:
delete it to force a new conversion. Large 2048x2048 maps are not
supported as sprites (use the tiled conversion instead).

The complete original key reference is in `voxedhlp.txt` (shipped with the source
repository).

## About Ghost Town 2048

"Ghost Town" is an Ace of Spades map by Serious_Sim, originally 512x512.
This engine uses 2048x2048 maps, so the map was converted losslessly and tiled
4x4: the 2048x2048 version is 16 copies of the original, and the edges wrap
seamlessly. Colors and geometry are untouched.

## Credits

- Voxlap engine and Voxed editor: Ken Silverman (http://advsys.net/ken)
- Modern bindings and build pipeline: TheRealSerius
- Map "Ghost Town": Serious_Sim (Ace of Spades community)
