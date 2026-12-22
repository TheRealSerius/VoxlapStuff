# Voxed Modern v1.0

First release of Voxed Modern: Ken Silverman's Voxlap voxel map editor with
modern, familiar controls.

## Highlights

- Modern controls: ZQSD / WASD camera, mouse look, Space / Ctrl to fly
- EDIT / PAINT modes, auto-repeat on held buttons, 8-level undo (Backspace)
- Blank startup map with a reference floor and zone grid lines (every 64 / 256
  / 512 voxels, red center lines across the middle)
- Insert .VXL maps (up to 1024x1024, e.g. Ace of Spades 512x512 levels) as
  classic voxels: real geometry with collision, 1:1 scale, cached as .vox
  (bypasses the KVX 256x256 importer limit)
- Tiny camera collision radius (0.25 voxel): fly through one-voxel-wide gaps
- Mini edit cursor on placed blocks and blobs, movable with the arrow keys

## Files in this release

| File | Description |
|---|---|
| `voxed.exe` | The editor (32-bit, Windows) |
| `voxdata.zip` | Required data package: keep it next to `voxed.exe` |
| `Ghost_Town_2048.vxl` | The "Ghost Town" map by Serious_Sim, converted to 2048x2048 |
| `Maps/Ghost_Town.vxl` | The original 512x512 map (try it with F: it is stamped into the current map) |
| `Maps/Ghost_Town.txt` | Original description of the map |
| `README.md` | Full documentation |

## Getting started

1. Put `voxed.exe` and `voxdata.zip` in the same folder.
2. Create a `Maps` folder and put the .vxl files in it.
3. Launch: `voxed.exe Maps\Ghost_Town_2048.vxl` (or double-click `voxed.exe`
   for a blank map with a reference grid).
