// mapgen.cpp - Procedural 2048x2048x256 map generator for VoxlapStuff / Ace of Spades
// (c) 2026 Simon Laik / TheRealSerius. Terrain noise ported from classicgen
// (Tom Dobrowolski / Ken Silverman, non-commercial license, see pyspades).
// VXL slab writer follows the public-domain stb/nothings save_vxl() layout.
//
// Terrain masks extracted from Simon's 2048x2048 drawing: one marsh water body,
// north-east mountain and flat plateau. The 56 drawn road links are replaced
// on a 64-block orthogonal grid, preserving all 46 nodes and gentle flooded approaches.
// Coastal/inland rise and road grade are limited to 1 block per 8 blocks.
// No road height pads: land beside at-grade roads forms shelves one block above
// the carriageway, while tunnel roofs and water keep their original treatment.
// South/north olive gradient, slope-based gray rock and scattered snow; no baked lighting.
// Flat road centers use the Chernobyl palette; dusty verges fade over 30 blocks.
// Six provisional land uses: SW village, central flooded city, E/SE city,
// northern freight, NW industry and a military camp on the NE heights.
// Procedural undergrounds are disabled pending Simon's replacement assets.
// VXL + PNG + debug CSV + report output. KVX model placement comes later.
//
// Usage: mapgen.exe [seed] [outdir]
//   no args   -> random seed, output in outputYYYYMMDD_HHMMSS\
//   seed only -> output in outputYYYYMMDD_HHMMSS\
//   outdir    -> explicit output directory (used by CI)

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include <vector>
#include <string>
#include <algorithm>
#include <direct.h>

#define VSID 2048
#define MAXZ 256
#define Z_WATER 255
#define Z_LAND_MAX 254

//------------------------- classicgen Perlin noise -------------------------
static unsigned int seed = 0;
static void set_seed(unsigned int value) { seed = value; }
static unsigned int get_random() {
    seed = seed * 214013 + 2531011;
    return (seed >> 16) & 0x7FFF;
}
static unsigned char noisep[512], noisep15[512];
static void noiseinit() {
    int i, j, k;
    for (i = 255; i >= 0; i--) noisep[i] = i;
    for (i = 255; i > 0; i--) {
        j = ((get_random() * (i + 1)) >> 15);
        k = noisep[i]; noisep[i] = noisep[j]; noisep[j] = k;
    }
    for (i = 255; i >= 0; i--) noisep[i + 256] = noisep[i];
    for (i = 511; i >= 0; i--) noisep15[i] = noisep[i] & 15;
}
static inline float fgrad(int h, float x, float y, float z) {
    switch (h & 15) {
        case 0: return (x + y);  case 1: return (-x + y);
        case 2: return (x - y);  case 3: return (-x - y);
        case 4: return (x + z);  case 5: return (-x + z);
        case 6: return (x - z);  case 7: return (-x - z);
        case 8: return (y + z);  case 9: return (-y + z);
        case 10: return (y - z); case 11: return (-y - z);
        case 12: return (x + y); case 13: return (-x + y);
        case 14: return (y - z); case 15: return (-y - z);
    }
    return 0;
}
static double noise3d(double fx, double fy, double fz, int mask) {
    int i, l[6], a[4];
    float p[3], f[8];
    l[0] = (int)floor(fx); p[0] = (float)(fx - l[0]); l[0] &= mask; l[3] = (l[0] + 1) & mask;
    l[1] = (int)floor(fy); p[1] = (float)(fy - l[1]); l[1] &= mask; l[4] = (l[1] + 1) & mask;
    l[2] = (int)floor(fz); p[2] = (float)(fz - l[2]); l[2] &= mask; l[5] = (l[2] + 1) & mask;
    i = noisep[l[0]]; a[0] = noisep[i + l[1]]; a[2] = noisep[i + l[4]];
    i = noisep[l[3]]; a[1] = noisep[i + l[1]]; a[3] = noisep[i + l[4]];
    f[0] = fgrad(noisep15[a[0] + l[2]], p[0], p[1], p[2]);
    f[1] = fgrad(noisep15[a[1] + l[2]], p[0] - 1, p[1], p[2]);
    f[2] = fgrad(noisep15[a[2] + l[2]], p[0], p[1] - 1, p[2]);
    f[3] = fgrad(noisep15[a[3] + l[2]], p[0] - 1, p[1] - 1, p[2]); p[2]--;
    f[4] = fgrad(noisep15[a[0] + l[5]], p[0], p[1], p[2]);
    f[5] = fgrad(noisep15[a[1] + l[5]], p[0] - 1, p[1], p[2]);
    f[6] = fgrad(noisep15[a[2] + l[5]], p[0], p[1] - 1, p[2]);
    f[7] = fgrad(noisep15[a[3] + l[5]], p[0] - 1, p[1] - 1, p[2]); p[2]++;
    p[2] = (3.0f - 2.0f * p[2]) * p[2] * p[2];
    p[1] = (3.0f - 2.0f * p[1]) * p[1] * p[1];
    p[0] = (3.0f - 2.0f * p[0]) * p[0] * p[0];
    f[0] = (f[4] - f[0]) * p[2] + f[0];
    f[1] = (f[5] - f[1]) * p[2] + f[1];
    f[2] = (f[6] - f[2]) * p[2] + f[2];
    f[3] = (f[7] - f[3]) * p[2] + f[3];
    f[0] = (f[2] - f[0]) * p[1] + f[0];
    f[1] = (f[3] - f[1]) * p[1] + f[1];
    return (f[1] - f[0]) * p[0] + f[0];
}
static double fbm(double x, double y, double z, int oct) {
    double d = 0, a = 1.0;
    for (int o = 0; o < oct; o++) {
        d += noise3d(x, y, z, 255) * a;
        x *= 2; y *= 2; a *= 0.5;
    }
    return d;
}

//----------------------------- helpers -------------------------------------
static inline double clampd(double v, double a, double b) { return v < a ? a : (v > b ? b : v); }
static inline double smoothstep(double t) {
    t = clampd(t, 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}
// Smooth radial biome mask: 1 inside r*0.45, 0 outside r, smooth between.
static double blob(double x, double y, double cx, double cy, double r) {
    double dx = x - cx, dy = y - cy;
    double d = sqrt(dx * dx + dy * dy);
    return 1.0 - smoothstep((d - r * 0.45) / (r * 0.55));
}
struct Col { double r, g, b; };
static inline Col mixc(Col a, Col b, double t) {
    Col c = { a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t };
    return c;
}
static inline Col col3(double r, double g, double b) { Col c = { r, g, b }; return c; }

//----------------------------- globals -------------------------------------
static int *H = NULL;            // top solid z per column (voxlap z: 0=ceiling, 255=floor)
static unsigned *TOP = NULL;     // 0xRRGGBB final top color per column
static unsigned *BASE_TOP = NULL; // unlit biome/water color before slope/rock/snow
static unsigned char *BIOME = NULL;
static unsigned char *WATER = NULL;      // 1 = marsh water surface at Z_WATER
static unsigned char *WATER_KIND = NULL; // always 1 on water: no sea/river/delta

#define BIOME_COUNT 5
#define BIOME_PLAINS 0
#define BIOME_MOUNTAIN 1
#define BIOME_PLATEAU 2
#define BIOME_MARSH 3
#define BIOME_WATER 4
static const char *BIOME_NAMES[BIOME_COUNT] = {
    "plains", "mountain", "plateau", "marsh banks", "marsh water"
};
static int BIOME_Z_MIN[BIOME_COUNT], BIOME_Z_MAX[BIOME_COUNT];
static float *DIST_WATER = NULL;
static float *DIST_MOUNTAIN_IN = NULL;
static float *DIST_PLATEAU_OUT = NULL;
static int SNOW_COLUMNS = 0;

#include "layout.h"
#include "chernobyl.h"

// Two-pass chamfer distance to the nearest set pixel, in map blocks.
static void layout_distance(const unsigned char *mask, float *d) {
    const int N = VSID * VSID;
    const float INF = 1e20F;
    const float DIAG = 1.41421356F;
    for (int i = 0; i < N; i++) d[i] = mask[i] ? 0.0F : INF;
    for (int y = 0; y < VSID; y++) {
        for (int x = 0; x < VSID; x++) {
            const int i = y * VSID + x;
            if (d[i] == 0.0F) continue;
            float best = d[i];
            if (x > 0) best = std::min(best, d[i - 1] + 1.0F);
            if (y > 0) {
                best = std::min(best, d[i - VSID] + 1.0F);
                if (x > 0) best = std::min(best, d[i - VSID - 1] + DIAG);
                if (x + 1 < VSID) best = std::min(best, d[i - VSID + 1] + DIAG);
            }
            d[i] = best;
        }
    }
    for (int y = VSID - 1; y >= 0; y--) {
        for (int x = VSID - 1; x >= 0; x--) {
            const int i = y * VSID + x;
            if (d[i] == 0.0F) continue;
            float best = d[i];
            if (x + 1 < VSID) best = std::min(best, d[i + 1] + 1.0F);
            if (y + 1 < VSID) {
                best = std::min(best, d[i + VSID] + 1.0F);
                if (x + 1 < VSID) best = std::min(best, d[i + VSID + 1] + DIAG);
                if (x > 0) best = std::min(best, d[i + VSID - 1] + DIAG);
            }
            d[i] = best;
        }
    }
}

//-------------------------- terrain generation -----------------------------
static void color_surface();
static void generate(unsigned int sd) {
    set_seed(sd);
    noiseinit();
    layout_init();
    const int N = VSID * VSID;
    H = (int *)malloc(sizeof(int) * N);
    TOP = (unsigned *)malloc(sizeof(unsigned) * N);
    BASE_TOP = (unsigned *)malloc(sizeof(unsigned) * N);
    BIOME = (unsigned char *)malloc(N);
    WATER = (unsigned char *)malloc(N);
    WATER_KIND = (unsigned char *)malloc(N);
    DIST_WATER = (float *)malloc(sizeof(float) * N);
    DIST_MOUNTAIN_IN = (float *)malloc(sizeof(float) * N);
    DIST_PLATEAU_OUT = (float *)malloc(sizeof(float) * N);
    if (!H || !TOP || !BASE_TOP || !BIOME || !WATER || !WATER_KIND ||
        !DIST_WATER || !DIST_MOUNTAIN_IN || !DIST_PLATEAU_OUT) {
        fprintf(stderr, "out of memory\n"); exit(1);
    }

    layout_distance(LAYOUT_WATER, DIST_WATER);
    unsigned char *outsideMountain = (unsigned char *)malloc(N);
    if (!outsideMountain) { fprintf(stderr, "out of memory\n"); exit(1); }
    for (int i = 0; i < N; i++) outsideMountain[i] = LAYOUT_MOUNTAIN[i] ? 0 : 1;
    layout_distance(outsideMountain, DIST_MOUNTAIN_IN);
    free(outsideMountain);
    layout_distance(LAYOUT_PLATEAU, DIST_PLATEAU_OUT);
    chernobyl_init();

    SNOW_COLUMNS = 0;
    const double pi = 3.14159265358979323846;
    for (int y = 0; y < VSID; y++) {
        for (int x = 0; x < VSID; x++) {
            const int i = y * VSID + x;
            const bool water = LAYOUT_WATER[i] != 0;
            const bool mountain = LAYOUT_MOUNTAIN[i] != 0;
            const bool plateau = LAYOUT_PLATEAU[i] != 0;
            chernobyl_evaluate(i, x, y, water, mountain, plateau);

            // One block of rise per eight blocks inland from every marsh shore.
            const double inland = (double)DIST_WATER[i] / 8.0;
            const double broad = fbm(x / 420.0, y / 420.0, 1.3, 4) * 3.2;
            const double detail = noise3d(x / 38.0, y / 38.0, 7.7, 255) * 0.9;
            const double reliefFade = smoothstep(DIST_WATER[i] / 48.0);
            double h = 254.0 - inland + (broad + detail) * reliefFade;

            if (mountain && !water) {
                // t=0 on the blue foothill line, t=1 on the yellow summit line.
                const double dIn = std::max(1.0F, DIST_MOUNTAIN_IN[i]);
                const double dOut = std::max(1.0F, DIST_PLATEAU_OUT[i]);
                const double t = smoothstep(dIn / (dIn + dOut));
                const double relief = (fbm(x / 170.0, y / 170.0, 5.5, 5) * 22.0
                                     + noise3d(x / 45.0, y / 45.0, 15.2, 255) * 5.0)
                                     * sin(pi * t);
                h = h * (1.0 - t) + 50.0 * t + relief;
                h = std::max(45.0, h); // altitude 210 maximum above z=255
            }
            if (plateau && !water) h = 50.0; // altitude 205, perfectly flat
            if (water) h = Z_WATER;
            if (!water && CHERNOBYL_FLAT[i] > 0.0F) {
                const double w = CHERNOBYL_FLAT[i];
                h = h * (1.0 - w) + chernobyl_target_z(i) * w;
            }
            h = clampd(h, 45.0, water ? 255.0 : (double)Z_LAND_MAX);
            const int hi = water ? Z_WATER : (int)floor(h + 0.5);
            H[i] = hi;
            WATER[i] = water ? 1 : 0;
            WATER_KIND[i] = water ? 1 : 0; // the only water kind is marsh
            if (water) BIOME[i] = BIOME_WATER;
            else if (plateau) BIOME[i] = BIOME_PLATEAU;
            else if (mountain) BIOME[i] = BIOME_MOUNTAIN;
            else if (DIST_WATER[i] < 100.0F) BIOME[i] = BIOME_MARSH;
            else BIOME[i] = BIOME_PLAINS;

            // Desaturated Chernobyl marsh: olive grass, moss and muddy banks.
            // All variation comes from color noise, never baked sun/shadow light.
            const double latitude = (double)y / (VSID - 1);
            const double patch = clampd(0.5
                + fbm(x / 155.0, y / 155.0, 21.3, 4) * 1.7
                + noise3d(x / 41.0, y / 41.0, 20.2, 255) * 0.30, 0.0, 1.0);
            const Col south = mixc(col3(89, 96, 68), col3(74, 70, 52), patch);
            const Col north = mixc(col3(61, 71, 47), col3(89, 96, 68), patch);
            Col c = mixc(north, south, latitude);
            const double tint = fbm(x / 61.0, y / 61.0, 22.4, 3) * 5.0
                              + noise3d(x / 13.0, y / 13.0, 23.8, 255) * 3.0;
            c.r += tint * 0.75; c.g += tint * 0.80; c.b += tint * 0.55;
            if (BIOME[i] == BIOME_MARSH)
                c = mixc(c, col3(74, 70, 52), 0.48); // #4A4634 marsh banks
            if (mountain && !water)
                c = mixc(c, col3(85, 80, 73), 0.38);
            if (!water) c = chernobyl_color(i, x, y, c);

            if (water) {
                // Preserve Simon's validated marsh water palette exactly.
                const double wave = noise3d(x / 38.0, y / 38.0, 31.7, 255)
                                  + 0.5 * noise3d(x / 11.0, y / 11.0, 37.1, 255);
                const double t = clampd(0.5 + wave * 0.7, 0.0, 1.0);
                c = mixc(col3(12, 35, 24), col3(28, 58, 36), t);
            }
            TOP[i] = ((unsigned)clampd(c.r, 0, 255) << 16) |
                     ((unsigned)clampd(c.g, 0, 255) << 8) |
                     (unsigned)clampd(c.b, 0, 255);
            BASE_TOP[i] = TOP[i];
        }
    }

    chernobyl_measure_base();
    for (int b = 0; b < BIOME_COUNT; b++) {
        BIOME_Z_MIN[b] = 256;
        BIOME_Z_MAX[b] = 0;
    }
    for (int i = 0; i < N; i++) {
        const int b = BIOME[i];
        if (WATER[i] || b >= BIOME_COUNT) continue;
        BIOME_Z_MIN[b] = std::min(BIOME_Z_MIN[b], H[i]);
        BIOME_Z_MAX[b] = std::max(BIOME_Z_MAX[b], H[i]);
    }
    BIOME_Z_MIN[BIOME_WATER] = BIOME_Z_MAX[BIOME_WATER] = Z_WATER;
    color_surface();
}


// Recompute surface colors after terrain or road height changes. This pass
// contains no sun/shadow term; dynamic lighting belongs to the client.
static void color_surface() {
    SNOW_COLUMNS = 0;
// Slope-based gray rock, subtle shore treatment, and scattered snow.
for (int y = 0; y < VSID; y++) {
    for (int x = 0; x < VSID; x++) {
        const int i = y * VSID + x;
        const int left = y * VSID + (x > 0 ? x - 1 : x);
        const int right = y * VSID + (x < VSID - 1 ? x + 1 : x);
        const int up = (y > 0 ? y - 1 : y) * VSID + x;
        const int down = (y < VSID - 1 ? y + 1 : y) * VSID + x;
        const int hL = H[left], hR = H[right], hU = H[up], hD = H[down];
        const double slope = (abs(hL - hR) + abs(hU - hD)) * 0.5;
        const int waterN = WATER[left] + WATER[right] + WATER[up] + WATER[down];
        Col c = col3((BASE_TOP[i] >> 16) & 255, (BASE_TOP[i] >> 8) & 255, BASE_TOP[i] & 255);
        if (WATER[i]) {
            // No foam or shore tint on water: keep the validated palette exact.
            c = col3((BASE_TOP[i] >> 16) & 255, (BASE_TOP[i] >> 8) & 255, BASE_TOP[i] & 255);
        } else {
            if (waterN > 0 && slope < 2.5)
                c = mixc(c, col3(74, 70, 52), 0.25 + waterN * 0.08);
            const double flood = chernobyl_flood_at(i, false);
            if (flood > 0.0) c = mixc(c, col3(59, 64, 50), flood); // #3B4032 silt
            double rock = smoothstep((slope - 1.1) / 2.8);
            if (LAYOUT_MOUNTAIN[i]) rock = std::max(rock, smoothstep((slope - 0.8) / 2.2) * 0.75);
            const double gray = 112.0 + 28.0 * noise3d(x / 29.0, y / 29.0, 41.2, 255)
                              + 12.0 * fbm(x / 110.0, y / 110.0, 42.7, 3);
            c = mixc(c, col3(gray, gray, gray + 5), rock * 0.92);

            // Altitude >=200 means z<=55. Noise breaks the snow into patches;
            // the flat military core stays clear for construction.
            if (H[i] <= 55 && CHERNOBYL_CORE[i] != CHERNOBYL_ZONE_MILITARY) {
                const double patch = fbm(x / 95.0, y / 95.0, 44.0, 4)
                                   + 0.30 * noise3d(x / 23.0, y / 23.0, 45.1, 255);
                const double altitudeFade = smoothstep((56.0 - H[i]) / 10.0);
                const double snow = smoothstep((patch - 0.03) / 0.22) * altitudeFade;
                if (snow > 0.0) c = mixc(c, col3(235, 240, 245), snow * 0.92);
                if (snow > 0.50) SNOW_COLUMNS++;
            }
        }
        TOP[i] = ((unsigned)clampd(c.r, 0, 255) << 16) |
                 ((unsigned)clampd(c.g, 0, 255) << 8) |
                 (unsigned)clampd(c.b, 0, 255);
    }
}
}

//----------------------------- PNG writer ----------------------------------
// Minimal PNG encoder (RGB8, zlib "stored" blocks: no compression library).
static unsigned crc_table[256];
static void crc_init() {
    for (int n = 0; n < 256; n++) {
        unsigned c = n;
        for (int k = 0; k < 8; k++) c = (c & 1) ? (0xEDB88320 ^ (c >> 1)) : (c >> 1);
        crc_table[n] = c;
    }
}
static unsigned crc_update(unsigned c, const unsigned char *b, size_t n) {
    for (size_t i = 0; i < n; i++) c = crc_table[(c ^ b[i]) & 0xFF] ^ (c >> 8);
    return c;
}
static void put32be(FILE *f, unsigned v) {
    fputc((v >> 24) & 255, f); fputc((v >> 16) & 255, f);
    fputc((v >> 8) & 255, f); fputc(v & 255, f);
}
static void write_chunk(FILE *f, const char type[4], const unsigned char *data, size_t len) {
    put32be(f, (unsigned)len);
    fwrite(type, 1, 4, f);
    if (len) fwrite(data, 1, len, f);
    unsigned c = crc_update(0xFFFFFFFF, (const unsigned char *)type, 4);
    c = crc_update(c, data, len);
    put32be(f, c ^ 0xFFFFFFFF);
}
static void write_png(const char *path, int w, int h, const unsigned char *rgb) {
    // rgb: w*h*3 bytes, row major.
    crc_init();
    FILE *f = fopen(path, "wb");
    if (!f) { fprintf(stderr, "cannot write %s\n", path); return; }
    const unsigned char sig[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
    fwrite(sig, 1, 8, f);
    unsigned char ihdr[13] = { 0 };
    ihdr[0] = (w >> 24) & 255; ihdr[1] = (w >> 16) & 255; ihdr[2] = (w >> 8) & 255; ihdr[3] = w & 255;
    ihdr[4] = (h >> 24) & 255; ihdr[5] = (h >> 16) & 255; ihdr[6] = (h >> 8) & 255; ihdr[7] = h & 255;
    ihdr[8] = 8; ihdr[9] = 2; // 8-bit, truecolor RGB
    write_chunk(f, "IHDR", ihdr, 13);

    std::vector<unsigned char> raw;
    raw.reserve((size_t)h * (w * 3 + 1));
    for (int y = 0; y < h; y++) {
        raw.push_back(0); // filter: none
        raw.insert(raw.end(), rgb + (size_t)y * w * 3, rgb + (size_t)(y + 1) * w * 3);
    }
    std::vector<unsigned char> z;
    z.push_back(0x78); z.push_back(0x01); // zlib: deflate, no compression
    size_t pos = 0, total = raw.size();
    while (pos < total) {
        size_t n = total - pos;
        if (n > 65535) n = 65535;
        bool final = (pos + n >= total);
        z.push_back(final ? 1 : 0);
        z.push_back(n & 255); z.push_back((n >> 8) & 255);
        unsigned nn = (~(unsigned)n) & 0xFFFF;
        z.push_back(nn & 255); z.push_back((nn >> 8) & 255);
        z.insert(z.end(), raw.begin() + pos, raw.begin() + pos + n);
        pos += n;
    }
    unsigned a = 1, b = 0;
    for (size_t i = 0; i < raw.size(); i++) {
        a = (a + raw[i]) % 65521;
        b = (b + a) % 65521;
    }
    unsigned adler = (b << 16) | a;
    z.push_back((adler >> 24) & 255); z.push_back((adler >> 16) & 255);
    z.push_back((adler >> 8) & 255); z.push_back(adler & 255);
    write_chunk(f, "IDAT", z.data(), z.size());
    write_chunk(f, "IEND", NULL, 0);
    fclose(f);
}

//------------------------- roads and undergrounds ---------------------------
#include "grid_roads.h"
#include "underground.h"

//----------------------------- VXL writer ----------------------------------
static void put32le(FILE *f, unsigned v) {
    fputc(v & 255, f); fputc((v >> 8) & 255, f);
    fputc((v >> 16) & 255, f); fputc((v >> 24) & 255, f);
}
static void write_vxl(const char *path) {
    FILE *f = fopen(path, "wb");
    if (!f) { fprintf(stderr, "cannot write %s\n", path); exit(1); }
    put32le(f, 0x09072000);
    put32le(f, VSID);
    put32le(f, VSID);
    // Camera: above the terrain at the map center, looking north (-y).
    int cx = VSID / 2, cy = VSID / 2;
    double cz = H[cy * VSID + cx] - 12.0;
    if (cz < 2) cz = 2;
    double cam[12] = {
        (double)cx, (double)cy, cz,
        1.0, 0.0, 0.0,   // ist (right)
        0.0, 0.0, 1.0,   // ihei (down)
        0.0, -1.0, 0.0   // ifor (forward)
    };
    fwrite(cam, 8, 12, f); // 96-byte camera block

    for (int y = 0; y < VSID; y++) {
        for (int x = 0; x < VSID; x++) {
            if (roads_write_special(f, x, y)) continue;
            const int i = y * VSID + x;
            int h = H[i];
            int maxN = h;
            if (x > 0) maxN = std::max(maxN, H[i - 1]);
            if (x < VSID - 1) maxN = std::max(maxN, H[i + 1]);
            if (y > 0) maxN = std::max(maxN, H[i - VSID]);
            if (y < VSID - 1) maxN = std::max(maxN, H[i + VSID]);
            int topEnd = maxN > h ? maxN : h + 1;
            if (topEnd > MAXZ) topEnd = MAXZ;
            // Single span per column (terrain only for now): air above h,
            // colored surface voxels [h, topEnd), implicit rock below.
            unsigned char hdr[4] = { 0, (unsigned char)h, (unsigned char)(topEnd - 1), 0 };
            fwrite(hdr, 1, 4, f);
            for (int z = h; z < topEnd; z++) {
                unsigned col;
                if (z == h) col = TOP[i];
                else {
                    // Side-exposed subsurface: stone, darkened with depth.
                    double k = 1.0 - std::min(0.35, (z - h) / 200.0);
                    col = ((unsigned)(100 * k) << 16) | ((unsigned)(95 * k) << 8) | (unsigned)(90 * k);
                }
                fputc(col & 255, f);       // B
                fputc((col >> 8) & 255, f);  // G
                fputc((col >> 16) & 255, f); // R
                fputc(128, f);             // A (AoS convention)
            }
        }
    }
    fclose(f);
}

//----------------------------- output --------------------------------------
static void make_outdir(char *out, size_t n, const char *arg) {
    if (arg && arg[0]) {
        snprintf(out, n, "%s", arg);
    } else {
        time_t t = time(NULL);
        struct tm *tm = localtime(&t);
        char stamp[64];
        strftime(stamp, sizeof(stamp), "output%Y%m%d_%H%M%S", tm);
        snprintf(out, n, "%s", stamp);
    }
    _mkdir(out);
}

int main(int argc, char **argv) {
    unsigned int sd = (argc > 1) ? (unsigned int)atoi(argv[1]) : (unsigned int)time(NULL);
    char outdir[512];
    make_outdir(outdir, sizeof(outdir), argc > 2 ? argv[2] : NULL);
    printf("mapgen: seed=%u outdir=%s\n", sd, outdir);
    clock_t t0 = clock();

    generate(sd);
    printf("terrain generated in %.1fs\n", (double)(clock() - t0) / CLOCKS_PER_SEC);
    roads_generate();
    printf("roads generated in %.1fs\n", (double)(clock() - t0) / CLOCKS_PER_SEC);
    printf("undergrounds disabled pending replacement assets\n");

    char path[1024];
    snprintf(path, sizeof(path), "%s\\map.vxl", outdir); write_vxl(path);
    printf("vxl written in %.1fs\n", (double)(clock() - t0) / CLOCKS_PER_SEC);

    // Full-size top-color PNG (1 pixel = top voxel color of the column).
    std::vector<unsigned char> rgb((size_t)VSID * VSID * 3);
    for (int i = 0; i < VSID * VSID; i++) {
        rgb[i * 3 + 0] = (TOP[i] >> 16) & 255;
        rgb[i * 3 + 1] = (TOP[i] >> 8) & 255;
        rgb[i * 3 + 2] = TOP[i] & 255;
    }
    snprintf(path, sizeof(path), "%s\\top.png", outdir);
    write_png(path, VSID, VSID, rgb.data());

    // 512x512 preview (1 pixel = 4x4 columns) for quick inspection.
    const int P = 512, S = VSID / P;
    std::vector<unsigned char> prev(P * P * 3), biom(P * P * 3), heights(P * P * 3), water(P * P * 3), layout(P * P * 3);
    const unsigned char bpal[BIOME_COUNT][3] = {
        { 120, 140, 70 }, { 160, 160, 160 }, { 255, 244, 190 },
        { 90, 110, 70 }, { 0, 127, 70 }
    };
    for (int y = 0; y < P; y++) {
        for (int x = 0; x < P; x++) {
            int i = (y * S) * VSID + x * S;
            prev[(y * P + x) * 3 + 0] = (TOP[i] >> 16) & 255;
            prev[(y * P + x) * 3 + 1] = (TOP[i] >> 8) & 255;
            prev[(y * P + x) * 3 + 2] = TOP[i] & 255;
            int altitude = 255 - H[i];
            unsigned char hv = (unsigned char)clampd(altitude, 0, 255);
            heights[(y * P + x) * 3 + 0] = hv;
            heights[(y * P + x) * 3 + 1] = hv;
            heights[(y * P + x) * 3 + 2] = hv;
            unsigned char b = BIOME[i];
            biom[(y * P + x) * 3 + 0] = bpal[b][0];
            biom[(y * P + x) * 3 + 1] = bpal[b][1];
            biom[(y * P + x) * 3 + 2] = bpal[b][2];
            const int zone = CHERNOBYL_ZONE[i];
            if (zone != CHERNOBYL_ZONE_NONE && chernobyl_max_weight(i) > 0.20) {
                const unsigned char zpal[CHERNOBYL_ZONE_COUNT][3] = {
                    { 0, 0, 0 }, { 130, 140, 100 }, { 59, 64, 50 }, { 111, 107, 97 },
                    { 90, 75, 58 }, { 112, 81, 58 }, { 61, 71, 47 }
                };
                biom[(y * P + x) * 3 + 0] = zpal[zone][0];
                biom[(y * P + x) * 3 + 1] = zpal[zone][1];
                biom[(y * P + x) * 3 + 2] = zpal[zone][2];
            }
            // Water debug uses the validated marsh colors. Layout debug keeps the
            // drawn terrain masks but shows the new orthogonal roads in red.
            int wr = 0, wg = 0, wb = 0, wn = 0;
            bool roadBlock = false;
            for (int yy = 0; yy < S; yy++)
                for (int xx = 0; xx < S; xx++) {
                    const int j = (y * S + yy) * VSID + x * S + xx;
                    if (ROAD[j]) roadBlock = true;
                    if (!WATER[j]) continue;
                    wr += (TOP[j] >> 16) & 255;
                    wg += (TOP[j] >> 8) & 255;
                    wb += TOP[j] & 255;
                    wn++;
                }
            water[(y * P + x) * 3 + 0] = (unsigned char)(wn ? wr / wn : 22);
            water[(y * P + x) * 3 + 1] = (unsigned char)(wn ? wg / wn : 27);
            water[(y * P + x) * 3 + 2] = (unsigned char)(wn ? wb / wn : 24);
            unsigned char lr = 255, lg = 255, lb = 255;
            if (LAYOUT_WATER[i]) { lr = 0; lg = 127; lb = 70; }
            else if (LAYOUT_PLATEAU[i]) { lr = 255; lg = 244; lb = 190; }
            else if (LAYOUT_MOUNTAIN[i]) { lr = 215; lg = 225; lb = 255; }
            if (roadBlock) { lr = 255; lg = 0; lb = 0; }
            layout[(y * P + x) * 3 + 0] = lr;
            layout[(y * P + x) * 3 + 1] = lg;
            layout[(y * P + x) * 3 + 2] = lb;
        }
    }
    snprintf(path, sizeof(path), "%s\\preview512.png", outdir);
    write_png(path, P, P, prev.data());
    snprintf(path, sizeof(path), "%s\\biomes512.png", outdir);
    write_png(path, P, P, biom.data());
    snprintf(path, sizeof(path), "%s\\heights512.png", outdir);
    write_png(path, P, P, heights.data());
    snprintf(path, sizeof(path), "%s\\water512.png", outdir);
    write_png(path, P, P, water.data());
    snprintf(path, sizeof(path), "%s\\roads512.png", outdir);
    roads_write_debug(path);
    snprintf(path, sizeof(path), "%s\\layout512.png", outdir);
    write_png(path, P, P, layout.data());
    snprintf(path, sizeof(path), "%s\\plateaus512.png", outdir);
    roads_write_plateau_debug(path);

    // Height table: one "x,y,z" line per column (z = top solid voxel).
    snprintf(path, sizeof(path), "%s\\heightmap.csv", outdir);
    FILE *f = fopen(path, "wb");
    if (f) {
        for (int y = 0; y < VSID; y++)
            for (int x = 0; x < VSID; x++)
                fprintf(f, "%d,%d,%d\n", x, y, H[y * VSID + x]);
        fclose(f);
    }

    // Generation report.
    int hmin = 256, hmax = 0, landMin = 256, landMax = 0, waterCount = 0;
    int drawnWater = 0, mountainCount = 0, plateauCount = 0;
    int plateauMin = 256, plateauMax = 0;
    int counts[BIOME_COUNT] = { 0 };
    for (int i = 0; i < VSID * VSID; i++) {
        if (H[i] < hmin) hmin = H[i];
        if (H[i] > hmax) hmax = H[i];
        counts[BIOME[i]]++;
        if (LAYOUT_WATER[i]) drawnWater++;
        if (LAYOUT_MOUNTAIN[i]) mountainCount++;
        if (LAYOUT_PLATEAU[i]) {
            plateauCount++;
            plateauMin = std::min(plateauMin, H[i]);
            plateauMax = std::max(plateauMax, H[i]);
        }
        if (WATER[i]) waterCount++;
        else {
            if (H[i] < landMin) landMin = H[i];
            if (H[i] > landMax) landMax = H[i];
        }
    }
    snprintf(path, sizeof(path), "%s\\report.txt", outdir);
    f = fopen(path, "wb");
    if (f) {
        fprintf(f, "mapgen report - road-delimited fixed plateaus + orthogonalized drawn road graph\nseed: %u\n", sd);
        fprintf(f, "plateau heights are derived from each enclosed component and override the provisional Chernobyl target heights; six land-use color domains are preserved\n");
        fprintf(f, "height z: min=%d max=%d; land z: min=%d max=%d; maximum land altitude=%d\n",
                hmin, hmax, landMin, landMax, 255 - landMin);
        fprintf(f, "marsh water: drawn=%d columns (%.2f%%), remaining after roads=%d; type=marsh only, sea/river/delta=0\n",
                drawnWater, 100.0 * drawnWater / (VSID * VSID), waterCount);
        fprintf(f, "mountain: %d columns (%.2f%%); drawn plateau mask: %d columns (%.2f%%), z=%d..%d (new road-delimited plateaus may override target 50)\n",
                mountainCount, 100.0 * mountainCount / (VSID * VSID),
                plateauCount, 100.0 * plateauCount / (VSID * VSID), plateauMin, plateauMax);
        fprintf(f, "scattered snow columns at altitude >=200: %d\n", SNOW_COLUMNS);
        fprintf(f, "VXL color alpha: 128; baked lighting: none\n");
        for (int b = 0; b < BIOME_COUNT; b++)
            fprintf(f, "biome %-12s: %d columns (%.1f%%), base land z=%d..%d\n",
                    BIOME_NAMES[b], counts[b], 100.0 * counts[b] / (VSID * VSID),
                    BIOME_Z_MIN[b], BIOME_Z_MAX[b]);
        fprintf(f, "heightmap.csv: %d rows (debug only; client reads map.vxl; Calc row limit is 1048576)\n",
                VSID * VSID);
        chernobyl_report(f);
        roads_report(f);
        underground_report(f);
        fprintf(f, "total time: %.1fs\n", (double)(clock() - t0) / CLOCKS_PER_SEC);
        fclose(f);
    }
    printf("done in %.1fs -> %s\n", (double)(clock() - t0) / CLOCKS_PER_SEC, outdir);
    return 0;
}

