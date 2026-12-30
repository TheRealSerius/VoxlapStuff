# Voxed Modern v1.5

Everything ships in a single archive: `Voxed_Modern_v1.5.zip`.
Extract it anywhere and you are ready to edit maps.
The 2048 map ships uncompressed inside the archive (no nested zip).

## What changed since v1.4

- Left Shift+left mouse button now repeats the Paint brush, in addition to
  Left Shift+right mouse button.
- Both brush buttons apply one blob per frame with no initial or follow-up
  delay, producing a continuous stroke instead of separated disks.
- Simple Paint application remains continuous. Edit-mode repeat and the Paint
  pipette are unchanged.

## Highlights

- Modern controls: ZQSD / WASD camera, mouse look, Space / Ctrl to fly
- Left Shift or mouse button 5 = fast camera movement (x4)
- Extensible box: place or remove a voxel, then extend it with the arrow keys
  and Right Shift / Right Ctrl (voxel to line, line to plane, plane to volume)
- EDIT / PAINT modes, continuous painting, 8-action undo (Backspace)
- Shift+Left/Right brush: continuous painting every frame in PAINT mode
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
