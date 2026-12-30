# Voxed Modern

Voxed is Ken Silverman's voxel map editor for the Voxlap engine ([http://advsys.net/ken](http://advsys.net/ken)).  
This build ("Modernized Voxed") keeps the original engine, but replaces the 1996-era  
controls with modern, familiar ones.   
Only the most basic editing features of the original were kept as per the scope specs of this project (basic 2048x2048 maps editor).

## What is in this package


| File                       | Description                                                                                                            |
| -------------------------- | ---------------------------------------------------------------------------------------------------------------------- |
| `voxed.exe`                | The editor (32-bit, Windows)                                                                                           |
| `Maps/Ghost_Town_2048.vxl` | The Ace of Spades map "Ghost Town" (by Serious\_Sim), converted to this engine's 2048x2048 format for testing purposes |
| `Maps/Ghost_Town.txt`      | Original description of the map                                                                                        |


## Getting started

- Double-click `voxed.exe`, or launch it with a map:

```
voxed.exe Maps\Ghost_Town_2048.vxl
```

- Dragging the .vxl file onto voxed.exe works too  

- Starting up voxed then pressing "Alt-F2" also brings the load menu (use it to load a 2048x2048 map).  
- To paste smaller maps (up to 1024x1024, e.g. Ace of Spades 512x512 levels) into the current map, use F: the .vxl is converted to .vox on the fly and stamped as classic, editable voxels.  
This can be used to paste together smaller maps.

Launched without arguments, the editor opens a **blank map**: a single bottom  
layer used as a reference floor, colored as a 16x16 grey checkerboard  
with 1-voxel zone grid lines: black every 64 voxels, neon green every 256,  
neon pink every 512, and red center lines (3 voxels thick) across the middle.  
Everything above the floor is empty air, ready to build.  
The camera starts hovering above the center of the floor.

## Modern bindings

### Camera


| Input                      | Action                                                                   |
| -------------------------- | ------------------------------------------------------------------------ |
| Z / S                      | Move forward / backward                                                  |
| Q / D                      | Strafe left / right                                                      |
| Space                      | Fly up                                                                   |
| Left Ctrl                  | Fly down                                                                 |
| Left Shift (hold)          | Fast movement (x4)                                                        |
| Mouse button 5 / X2 (hold) | Fast movement (x4)                                                       |
| Mouse                      | Look around (vertical axis is not inverted; `Y` still toggles inversion) |


**Keys are matched by physical position (scancodes): ZQSD on AZERTY = WASD on QWERTY.**  
Press **Esc** to release or recapture the mouse. While the mouse is released,  
camera look and editor mouse buttons are suspended; keyboard shortcuts remain available.
  


### Edit / Paint modes


| Input                    | Action                   |
| ------------------------ | ------------------------ |
| Enter, or mouse button 4 | Toggle EDIT / PAINT mode |


- **EDIT mode**: place and remove blocks.
- **PAINT mode**: recolor voxels without touching the geometry.

### Mouse buttons (left = build, right = remove)


| Input               | EDIT mode                                                                                                      | PAINT mode                                 |
| ------------------- | -------------------------------------------------------------------------------------------------------------- | ------------------------------------------ |
| Left click          | Place a block on the aimed surface: it becomes an extensible box (see below) marked by the blinking edit cursor | Apply the current color                    |
| Right click         | Delete the aimed block: it becomes an extensible box (see below)                                               | Pipette: lift the color of the aimed voxel |
| Hold a button       | Auto-repeat: immediate, then every 150 ms after a short delay (EDIT mode); no delay, every frame (PAINT mode) | Continuous painting; Shift + Left/Right click repeats the brush every frame |
| Shift + Left click  | Add a sphere (blob) of the current brush radius, one per click                                                 | Paint a color sphere; hold to repeat every frame in PAINT mode |
| Shift + Right click | Delete that sphere                                                                                             | Paint a color sphere; hold to repeat every frame in PAINT mode |


### Extensible box (EDIT mode)

Left click places a 1-voxel block, right click removes one: this initial voxel  
becomes an **extensible box**. While it is live (blinking), the arrow keys and  
Right Shift / Right Ctrl extend it one voxel at a time: one voxel becomes a  
line, a line becomes a plane, a plane becomes a volume.  
The box is validated automatically by the next mouse action (or press \\ to  
discard it). Backspace undoes it like any other edit.

### Brush size


| Input       | Action                          |
| ----------- | ------------------------------- |
| Mouse wheel | Brush radius from 1 to 64       |
| A / E       | Radius -1 / +1 (hold to repeat)<br>Mirror/turn during insertion mode (kvx or vox model) |


### Edit cursor (the 3D cursor used by the shape tools)


| Input                      | Action                                                                                                     |
| -------------------------- | ---------------------------------------------------------------------------------------------------------- |
| Arrow keys                 | Move the edit cursor                                                                                       |
| Right Shift / Right Ctrl   | Cursor up / down                                                                                           |
| O                          | Drop a floating cursor (shape tools need 2 or 3 of them)                                                   |
| Right Shift+Backspace      | Remove the most recent cursor                                                                              |
| Middle click (wheel click) | Toggle CURSOR MOVE mode: the camera freezes and ZQSD / arrows / Space / Ctrl steer the edit cursor instead |


### Undo


| Input          | Action                                                    |
| -------------- | --------------------------------------------------------- |
| Backspace      | Undo the last user action (history of 8 actions)          |
| Left Shift+Backspace | Restore the latest autosave snapshot, after confirmation |
| \\ (backslash) | Revert / re-apply the live preview of the last shape edit |


Backspace works everywhere, including while the color selector is open (it just  
closes it). Every mouse edit is undoable: place / remove block, paint strokes,  
blobs, shapes. One complete Paint stroke, from button press to release, is one  
undo step even when it crosses several map regions. The history holds the last  
8 user actions and is cleared when a new map is loaded. If the history is empty,  
Backspace offers to restore the latest snapshot instead.

### Autosave snapshots (Windows)

Every 5 minutes, Voxed saves a snapshot only when the voxel data has changed.  
Camera movement alone does not create one. Up to 20 snapshots are kept per map,  
in `Snapshots` beside `voxed.exe`. Files are named `<map>_<YYYY-MM-DD_HH-MM-SS>.vxl`,  
or `untitled_<YYYY-MM-DD_HH-MM-SS>.vxl` for an unsaved map; a suffix is added if  
needed to avoid overwriting a file.

**Left Shift+Backspace** asks for confirmation before restoring the latest snapshot.  
Restoring replaces the current map and clears the undo history, so it cannot be  
undone. Older snapshots remain available through **Alt+F2** (load a .VXL file).

### Other keys


| Key         | Action                                                                                                                      |
| ----------- | --------------------------------------------------------------------------------------------------------------------------- |
| Tab         | Lift the color under the crosshair                                                                                          |
| X           | Paint color permanently                                                                                                     |
| G           | Color selector                                                                                                              |
| F           | Insert a .KV6/.KVX/.VOX model, or stamp a .VXL map into the map as classic voxels (real geometry with collision, 1:1 scale) |
| C           | Select a .PNG texture                                                                                                       |
| V           | Project-paint the selected .PNG                                                                                             |
| K / Shift+K | Insert / delete ellipsoid                                                                                                   |
| M / Shift+M | Insert / delete 3D convex hull                                                                                              |
| F11         | Debug overlay (keyboard / movement diagnosis)                                                                               |


### Inserting a .VXL map (F)

Press F and pick a .VXL file (up to 1024x1024, e.g. an Ace of Spades 512x512  
level): it is converted on the fly and stamped into the map as **classic**  
**voxels**: real geometry with collision, at 1:1 scale, centered on the aim  
point and resting on the surface. The stamp is one undo step (Backspace).

Technical notes:

- The engine's KVX importer is limited to 256x256 models (hard-coded table  
for voxlap), so the conversion produces a .VOX file instead, which the same  
importer reads without any size limit: a whole 512x512 map fits in one file.
- VOX/KVX models use a 256-color palette with 6 bits per channel: colors are  
quantized (a rounding of at most 3/255 per channel). The 255 most frequent  
colors of the map are kept exactly; rarer colors map to their nearest  
neighbor, so heavily colored maps stay faithful despite the palette limit.
- Underground voxels are solid, following VXL semantics: interior voxels reuse  
the last exposed color of their run, and everything below the last slab of a  
column is filled the same way. Air pockets (caves, tunnels) are preserved.
- The result is cached as a .vox file next to the source .vxl: delete it to  
force a new conversion.
- The old behavior (conversion to a .KV6 sprite: movable, mirrorable, but  
without collision and at 1:2 scale) is kept in the source code, but .VXL  
files now insert as classic voxels.

The mini edit cursor (small blinking cross placed by left click and blobs)  
shares the arrow keys with the floating shape cursors: it moves only when  
no floating cursor exists.

The complete original key reference is in `voxedhlp.txt` (shipped with the source  
repository).

## About Ghost Town 2048

"Ghost Town" is an Ace of Spades map by Serious\_Sim, originally 512x512.  
This engine uses 2048x2048 maps, so the map was converted losslessly and tiled  
4x4: the 2048x2048 version is 16 copies of the original, and the edges wrap  
seemlessly. Colors and geometry are untouched.  
Not meant for actual gameplay (boring and repetitive).

## Credits

- Voxlap engine and Voxed editor: Ken Silverman ([http://advsys.net/ken](http://advsys.net/ken))
- Modern bindings and build pipeline: TheRealSerius
- Map "Ghost Town": Serious\_Sim (Ace of Spades community)
