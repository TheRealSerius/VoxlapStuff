# Voxed Modern v1.1

Everything ships in a single archive: `Voxed_Modern_v1.1.zip`.
Extract it anywhere and you are ready to edit maps.
The 2048 map ships uncompressed inside the archive (no nested zip).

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
2. Launch: `voxed.exe Maps\Ghost_Town_2048.vxl` (or double-click `voxed.exe`
   for a blank map with a reference grid).
