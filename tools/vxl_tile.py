#!/usr/bin/env python3
#MODERN: tile a Ken Silverman .VXL map to a bigger square map (e.g. 1024x1024 -> 2048x2048)
#Auto-detects the header variant (with or without the 96-byte camera block)
#and the pyspades/Ace-of-Spades span variant. On any parse error, prints a
#hexdump of the first bytes so the failure can be diagnosed from the CI log.
import struct, sys

def hexd(b, n=256):
    return " ".join("%02x" % c for c in b[:n])

def parse_ken(data, sx, sy):
    # slab chain: byte link (longs to next slab, 0 = last), byte z0, byte z1,
    # byte filler, then (z1-z0+1) 32-bit colors
    cols = []
    pos = 0
    for i in range(sx*sy):
        start = pos
        guard = 0
        while True:
            guard += 1
            if guard > 4096 or pos + 4 > len(data): return None, i, pos
            link = data[pos]; z0 = data[pos+1]; z1 = data[pos+2]
            if link == 0:
                pos += (z1 - z0 + 2) * 4
                break
            pos += link * 4
        if pos > len(data): return None, i, start
        cols.append(data[start:pos])
    if pos != len(data): return None, sx*sy, pos
    return cols, -1, pos

def parse_spades(data, sx, sy):
    # pyspades/AoS variant: per column, spans of
    # (u32 air_count, u32 color_count, color_count * u32 colors),
    # terminated by a span with color_count == 0
    cols = []
    pos = 0
    for i in range(sx*sy):
        start = pos
        guard = 0
        while True:
            guard += 1
            if guard > 4096 or pos + 8 > len(data): return None, i, pos
            air, num = struct.unpack_from("<II", data, pos)
            pos += 8
            if num == 0: break
            if pos + num*4 > len(data): return None, i, pos
            pos += num*4
        cols.append(data[start:pos])
    if pos != len(data): return None, sx*sy, pos
    return cols, -1, pos

def main():
    src, dst = sys.argv[1], sys.argv[2]
    n = int(sys.argv[3]) if len(sys.argv) > 3 else 2048
    with open(src, "rb") as f: buf = f.read()
    print("file size: %d bytes" % len(buf))
    if len(buf) < 12: raise SystemExit("file too small")
    magic, sx, sy = struct.unpack("<III", buf[:12])
    print("header: magic=%08x xsiz=%d ysiz=%d" % (magic, sx, sy))
    print("first 128 bytes: " + hexd(buf, 128))
    if magic != 0x09072000:
        print("ERROR: bad magic")
        raise SystemExit(1)
    if sx > n or sy > n:
        print("ERROR: source %dx%d bigger than target %d" % (sx, sy, n))
        raise SystemExit(1)
    strategies = []
    for camlen in (96, 0):
        strategies.append(("ken cam=%d" % camlen, parse_ken, buf[12+camlen:], camlen))
        strategies.append(("spades cam=%d" % camlen, parse_spades, buf[12+camlen:], camlen))
    for name, fn, data, camlen in strategies:
        cols, badidx, pos = fn(data, sx, sy)
        if cols is not None:
            print("parse OK with strategy: %s" % name)
            if camlen:
                cam = buf[12:108]
            else:
                cam = struct.pack("<3d", sx*0.5, sy*0.5, 32.0) \
                       + struct.pack("<3d", 1.0, 0.0, 0.0) \
                       + struct.pack("<3d", 0.0, 0.0, 1.0) \
                       + struct.pack("<3d", 0.0, -1.0, 0.0)
            with open(dst, "wb") as f:
                f.write(struct.pack("<III", 0x09072000, n, n))
                f.write(cam)
                for y in range(n):
                    rowbase = (y % sy) * sx
                    for x in range(n):
                        f.write(cols[rowbase + (x % sx)])
            print("wrote %s (%dx%d, %d tiles of %dx%d)" % (dst, n, n, (n//sx)*(n//sy), sx, sy))
            return
        print("strategy %s failed at column %d, offset %d of %d" % (name, badidx, pos, len(data)))
    print("ERROR: no strategy could parse this file")
    raise SystemExit(1)

if __name__ == "__main__":
    main()
