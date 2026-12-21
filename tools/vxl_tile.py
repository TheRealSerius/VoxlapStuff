#!/usr/bin/env python3
#MODERN: tile a Ken Silverman .VXL map to a bigger square map (e.g. 1024x1024 -> 2048x2048)
#VXL file format: magic, xsiz, ysiz, camera vectors (24*4 bytes), then column data.
#Each column is a chain of slabs: byte link (longs to next slab, 0 = last),
#byte z0, byte z1, byte filler, then (z1-z0+1) 32-bit colors.
#Columns are copied verbatim and tiled (modulo) to fill the target map.
import struct, sys

def main():
    src, dst = sys.argv[1], sys.argv[2]
    n = int(sys.argv[3]) if len(sys.argv) > 3 else 2048
    with open(src, "rb") as f: buf = f.read()
    magic, sx, sy = struct.unpack("<III", buf[:12])
    if magic != 0x09072000:
        raise SystemExit("not a VXL file (magic %08x)" % magic)
    cam = buf[12:12+96]
    data = buf[12+96:]
    print("source: %dx%d, %d bytes of column data" % (sx, sy, len(data)))
    if sx > n or sy > n:
        raise SystemExit("source (%dx%d) bigger than target %d" % (sx, sy, n))
    cols = []
    pos = 0
    for i in range(sx*sy):
        start = pos
        guard = 0
        while True:
            guard += 1
            if guard > 4096 or pos >= len(data):
                raise SystemExit("corrupt column %d at offset %d" % (i, start))
            link = data[pos]
            z0 = data[pos+1]; z1 = data[pos+2]
            if link == 0:
                pos += (z1 - z0 + 2) * 4
                break
            pos += link * 4
        if pos > len(data):
            raise SystemExit("corrupt column %d (overrun)" % i)
        cols.append(data[start:pos])
    if pos != len(data):
        raise SystemExit("column data mismatch: walked %d of %d bytes" % (pos, len(data)))
    if z1 > 255:
        print("WARNING: source z-dimension exceeds 255")
    with open(dst, "wb") as f:
        f.write(struct.pack("<III", 0x09072000, n, n))
        f.write(cam)
        for y in range(n):
            rowbase = (y % sy) * sx
            for x in range(n):
                f.write(cols[rowbase + (x % sx)])
    print("wrote %s (%dx%d, %d tiles)" % (dst, n, n, (n//sx)*(n//sy)))

if __name__ == "__main__":
    main()
