#!/usr/bin/env python3
#MODERN: tile a .VXL map to a bigger square map (e.g. 1024x1024 -> 2048x2048).
#Handles several VXL variants and auto-detects them:
#  ken96:    magic + xsiz + ysiz + 96-byte camera block + Ken slab columns
#  ken0:     magic + xsiz + ysiz + Ken slab columns (no camera block)
#  spades96/spades0: pyspades/Ace-of-Spades span columns
#  headless: raw Ken slab columns with NO header at all (dimension guessed
#            by structural validation: slab z strictly increases down a
#            column, 2 <= link <= z1-z0+2, exact file consumption).
import struct, sys

def hexd(b, n=128):
    return " ".join("%02x" % c for c in b[:n])

def walk_ken(data, sx, sy, strict):
    cols = []; pos = 0
    for i in range(sx*sy):
        start = pos; prevz1 = -1; guard = 0
        while True:
            guard += 1
            if guard > 1024 or pos + 4 > len(data): return None, i, pos
            link = data[pos]; z0 = data[pos+1]; z1 = data[pos+2]
            # last slab can be a 4-byte bottom marker with no colors
            # (z1 == z0-1: air above z0, unexposed solid below)
            if z1 < z0 - 1 or z1 > 255: return None, i, pos
            if z0 <= prevz1: return None, i, pos
            # link>0: total dwords = link (header + link-1 colors).
            # link-1 colors = (z1-z0+1) core exposed + extras for unexposed
            # voxels below the slab (compilestack/expandstack). So the real
            # constraint is link >= z1-z0+2 (core colors fit), upper bound
            # 257-z0. The old link <= z1-z0+2 rule was wrong.
            if link == 0:
                pos += (z1 - z0 + 2) * 4
                break
            if link < 2 or link < z1 - z0 + 2 or link > 257 - z0: return None, i, pos
            pos += link * 4
            prevz1 = z1
        if pos > len(data): return None, i, start
        cols.append(data[start:pos])
    if pos != len(data): return None, sx*sy, pos
    return cols, -1, pos

def walk_spades(data, sx, sy):
    cols = []; pos = 0
    for i in range(sx*sy):
        start = pos; guard = 0
        while True:
            guard += 1
            if guard > 1024 or pos + 8 > len(data): return None, i, pos
            air, num = struct.unpack_from("<II", data, pos)
            pos += 8
            if num == 0: break
            if pos + num*4 > len(data): return None, i, pos
            pos += num*4
        cols.append(data[start:pos])
    if pos != len(data): return None, sx*sy, pos
    return cols, -1, pos

def terrain_top(cols, count):
    m = 255
    for c in cols[:count]:
        if len(c) >= 3 and c[2] < m: m = c[2]
    return m

def defcam(sx, sy, ztop):
    return (struct.pack("<3d", sx*0.5, sy*0.5, max(2, ztop-6)) +
            struct.pack("<3d", 1.0, 0.0, 0.0) +
            struct.pack("<3d", 0.0, 0.0, 1.0) +
            struct.pack("<3d", 0.0, -1.0, 0.0))

def main():
    src, dst = sys.argv[1], sys.argv[2]
    n = int(sys.argv[3]) if len(sys.argv) > 3 else 2048
    with open(src, "rb") as f: buf = f.read()
    print("file size: %d bytes" % len(buf))
    print("first 128 bytes: " + hexd(buf))
    if len(buf) < 12: raise SystemExit("file too small")
    magic, hx, hy = struct.unpack("<III", buf[:12])
    print("read as header: magic=%08x xsiz=%d ysiz=%d" % (magic, hx, hy))
    found = None
    if magic == 0x09072000:
        for camlen in (96, 0):
            data = buf[12+camlen:]
            cols, bad, pos = walk_ken(data, hx, hy, True)
            if cols is not None:
                found = ("ken cam=%d" % camlen, cols, hx, hy, buf[12:108] if camlen else None, None)
                break
            print("ken cam=%d failed at column %d offset %d/%d" % (camlen, bad, pos, len(data)))
            cols, bad, pos = walk_spades(data, hx, hy)
            if cols is not None:
                found = ("spades cam=%d" % camlen, cols, hx, hy, buf[12:108] if camlen else None, None)
                break
            print("spades cam=%d failed at column %d offset %d/%d" % (camlen, bad, pos, len(data)))
    if found is None:
        # headless: guess dimensions by structural validation
        data = buf
        for s in (1024, 512, 2048, 256, 128):
            if s > n: continue
            if len(data) < s*s*4: continue
            cols, bad, pos = walk_ken(data, s, s, True)
            if cols is not None:
                found = ("headless %dx%d" % (s, s), cols, s, s, None, None)
                break
            print("headless %d failed at column %d offset %d/%d" % (s, bad, pos, len(data)))
            print("bytes around failure: " + hexd(data[max(0,pos-16):pos+96], 112))
    if found is None:
        print("ERROR: could not parse this file with any known variant")
        raise SystemExit(1)
    name, cols, sx, sy, cam, _ = found
    print("parse OK: %s, %d columns, avg %.2f bytes/column" % (name, len(cols), float(len(buf))/len(cols)))
    if sx > n or sy > n:
        print("ERROR: source %dx%d bigger than target %d" % (sx, sy, n))
        raise SystemExit(1)
    if cam is None:
        cam = defcam(sx, sy, terrain_top(cols, 4096))
        print("synthesized camera (terrain top z=%d)" % terrain_top(cols, 4096))
    with open(dst, "wb") as f:
        f.write(struct.pack("<III", 0x09072000, n, n))
        f.write(cam)
        for y in range(n):
            rowbase = (y % sy) * sx
            for x in range(n):
                f.write(cols[rowbase + (x % sx)])
    print("wrote %s (%dx%d, %d tiles of %dx%d)" % (dst, n, n, (n//sx)*(n//sy), sx, sy))

if __name__ == "__main__":
    main()
