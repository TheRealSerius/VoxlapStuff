# ngmap.exe

Converts between `.vxl` and `.ngmap`, a compressed map format. Voxed runs it
when a map is saved as `.ngmap` (Alt+F3), so keep it next to `voxed.exe`. It
is 64-bit because packing a 2048x2048x256 map takes about 1 GB, more than the
32-bit editor has to spare.

```
ngmap.exe encode Maps\Ghost_Town_2048.vxl Ghost_Town_2048.ngmap 100
ngmap.exe decode Ghost_Town_2048.ngmap back.vxl voxlap
```

The last number is the quality: 100 keeps every colour within one step per
channel (usually exactly) and is what Voxed uses. Lower values (80 by default) make smaller files with approximate
colours. `voxlap` writes the 2048x2048 header Voxed loads. The camera is not stored in
an `.ngmap`: a decoded map starts over the middle.

Build, from the root of the repository, in an x64 Visual Studio prompt:

```
cl /O2 /EHsc /MT /DNGMAP_NO_ZLIB /Itools\ngmap /Fe:ngmap.exe tools\ngmap\ngmap_cli.c tools\ngmap\ngmap\ngmap.cpp tools\ngmap\ngmap\vxl.cpp tools\ngmap\ngmap\jpge.cpp tools\ngmap\zstd\zstd.c
```

`ngmap/` and `ngmap_cli.c` come from <https://github.com/ngspades/server>
(`common/ngmap`, MIT, `LICENSE`), with jpge and stb_image (public domain).
`zstd/` is <https://github.com/facebook/zstd> 1.5.7 (BSD, `zstd/LICENSE`).
