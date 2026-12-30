# Voxed Modern v1.4

Everything ships in a single archive: `Voxed_Modern_v1.4.zip`.
Extract it anywhere and you are ready to edit maps.
The 2048 map ships uncompressed inside the archive (no nested zip).

## What changed since v1.3

- Continuous Paint strokes and reliable physical Shift / right-mouse polling.
  Left Shift + right mouse button repeats a color sphere every 150 ms while held.
- Esc releases or recaptures the mouse. Camera look and editor mouse buttons are
  suspended while it is released.
- Undo now stores 8 complete user actions. A Paint stroke is undone as a whole,
  from button press to release, including strokes crossing several map regions.
- Automatic snapshots every 5 minutes when the voxel data changes, with at most
  20 snapshots per map. Camera movement alone does not create a snapshot.
- Snapshots are stored beside `voxed.exe` in
  `Snapshots\\<map>_<YYYY-MM-DD_HH-MM-SS>.vxl`, using `untitled` for an
  unsaved map.
- Left Shift+Backspace restores the latest snapshot after confirmation. When the
  undo history is empty, Backspace offers the same restore option. Restoring
  clears the undo history; older snapshots can be opened with Alt+F2.
- Right Shift+Backspace keeps the existing shortcut for removing the most recent
  edit cursor.

## Highlights

- Modern controls: ZQSD / WASD camera, mouse look, Space / Ctrl to fly
- Left Shift or mouse button 5 = fast camera movement (x4)
- Extensible box: place or remove a voxel, then extend it with the arrow keys
  and Right Shift / Right Ctrl (voxel to line, line to plane, plane to volume)
- EDIT / PAINT modes, continuous painting, 8-action undo (Backspace)
- Timestamped autosave snapshots every 5 minutes (Left Shift+Backspace to restore)
- Blank startup map with a reference floor and zone grid lines (every 64 / 256
  / 512 voxels, red center lines across the middle)
- Insert .VXL maps (up to 1024x1024, e.g. Ace of Spades 512x512 levels) as
  classic voxels: real geometry with collision, 1:1 scale, cached as .vox
  (bypasses the KVX 256x256 importer limit)
- Faithful colors when stamping .VXL maps: the 255 most frequent colors are
  kept exactly (frequency-based palette)
- Mirror / turn inserted models (kvx or vox) with A / E
- Tiny camera collision radius (0.25 voxel): fly through one-voxel-wide gaps
- Mini edit cursor on placed blocks and blobs, movable with the arrow key

## What is in the archive

| File | Description |
|---|---|
| `voxed.exe` | The editor (32-bit, Windows) |
| `voxdata.zip` | Required data package: keep it next to `voxed.exe` |
| `README.md` | Full documentation |
| `Maps/Ghost_Town_2048.vxl` | The "Ghost Town" map by Serious_Sim, converted to 2048x2048 (testing purposes) |
| `Maps/Ghost_Town.vxl` | The original 512x512 map (try it with F: it is stamped into the current map) |
| `Maps/Ghost_Town.txt` | Original description of the map |

## Getting started

1. Extract the archive anywhere.
2. Launch: `voxed.exe Maps\\\\Ghost_Town_2048.vxl` (or double-click `voxed.exe`
   for a blank map with a reference grid).
