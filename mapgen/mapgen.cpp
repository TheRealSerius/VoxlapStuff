// mapgen.cpp - Procedural 2048x2048x256 map generator for VoxlapStuff / Ace of Spades
// (c) 2026 Simon Laik / TheRealSerius. Terrain noise ported from classicgen
// (Tom Dobrowolski / Ken Silverman, non-commercial license, see pyspades).
// VXL slab writer follows the public-domain stb/nothings save_vxl() layout.
//
// Milestone 6: flat constructible biome floors, central industrial zone,
// straighter mountain tunnels with 9-block minimum clearance.
// Raised north biomes, edge-fed meandering river with blended water colors,
// irregular marsh shore and doubled-width connected roads are preserved.
// Mountain through-route uses lacets and mid-height tunnels, not summit viaducts.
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
static unsigned *TOP = NULL;     // 0xRRGGBB top color per column (water blend included)
static unsigned char *BIOME = NULL;
static unsigned char *WATER = NULL;  // 1 = water surface at Z_WATER
static unsigned char *WATER_KIND = NULL; // 1 sea, 2 marsh lake, 3 river, 4 delta
#define BIOME_COUNT 8
#define BIOME_INDUSTRIAL 7
static const char *BIOME_NAMES[BIOME_COUNT] = {
    "plains", "city", "military", "mountains", "marsh", "village", "sea", "industrial"
};
static int BIOME_Z_MIN[BIOME_COUNT], BIOME_Z_MAX[BIOME_COUNT];

#define WATER_SEA 1
#define WATER_MARSH 2
#define WATER_RIVER 3
#define WATER_DELTA 4

static double segment_dist2(double px, double py, double ax, double ay, double bx, double by) {
    const double vx = bx - ax, vy = by - ay;
    const double len2 = vx * vx + vy * vy;
    double t = len2 > 0.0 ? ((px - ax) * vx + (py - ay) * vy) / len2 : 0.0;
    t = clampd(t, 0.0, 1.0);
    const double dx = px - (ax + vx * t), dy = py - (ay + vy * t);
    return dx * dx + dy * dy;
}
static double polyline_dist2(double x, double y, const std::vector<int>& pts) {
    double best = 1e30;
    const int count = (int)pts.size() / 2;
    for (int k = 0; k + 1 < count; k++) {
        const double ax = pts[k * 2], ay = pts[k * 2 + 1];
        const double bx = pts[k * 2 + 2], by = pts[k * 2 + 3];
        // Channels never exceed 20 blocks including their banks. This broad
        // phase keeps the detailed meander polylines inexpensive per column.
        if (x < std::min(ax, bx) - 40.0 || x > std::max(ax, bx) + 40.0 ||
            y < std::min(ay, by) - 40.0 || y > std::max(ay, by) + 40.0)
            continue;
        best = std::min(best, segment_dist2(x, y, ax, ay, bx, by));
    }
    return best;
}
// Source exactly on the north map edge, north-west passage, meanders through
// the marsh, then three distributaries forming a delta in the southern sea.
static const int RIVER_MAIN[] = {
    1820, 0, 1820, 120, 1510, 220, 1190, 150, 900, 260, 610, 170, 300, 330,
    190, 570, 410, 740, 220, 920, 320, 1150,
    430, 1360, 650, 1450, 520, 1610, 760, 1710, 960, 1810
};
static const int RIVER_DELTA_LEFT[] = { 960, 1810, 850, 1880, 770, 1960, 700, 2047 };
static const int RIVER_DELTA_MID[] = { 960, 1810, 1000, 1900, 970, 1980, 1024, 2047 };
static const int RIVER_DELTA_RIGHT[] = { 960, 1810, 1100, 1880, 1180, 1970, 1260, 2047 };

// Add rounded, alternating meanders between the named waypoints. The source
// and delta split stay fixed; smoothing keeps the NW and marsh crossings anchored.
static void river_curve(const int *raw, int count, double amplitude, std::vector<int>& out) {
    const double pi = 3.14159265358979323846;
    std::vector<int> points;
    points.push_back(raw[0]); points.push_back(raw[1]);
    for (int k = 0; k + 1 < count; k++) {
        const double ax = raw[k * 2], ay = raw[k * 2 + 1];
        const double bx = raw[k * 2 + 2], by = raw[k * 2 + 3];
        const double vx = bx - ax, vy = by - ay;
        const double len = hypot(vx, vy);
        if (len < 0.001) continue;
        const int steps = std::max(2, (int)ceil(len / 34.0));
        const int waves = len > 480.0 ? 2 : 1;
        const double variation = 0.72 + 0.28 * sin(1.37 * k + 0.4);
        double amp = std::min(amplitude * variation, len * 0.10) * ((k & 1) ? -1.0 : 1.0);
        if (len < 150.0) amp *= 0.35; // short links stay calm, not uniformly wavy
        for (int j = 1; j <= steps; j++) {
            const double t = (double)j / steps;
            const double offset = amp * sin(pi * t) * sin(2.0 * pi * waves * t);
            const double px = ax + vx * t - vy / len * offset;
            const double py = ay + vy * t + vx / len * offset;
            points.push_back((int)floor(px + 0.5));
            points.push_back((int)floor(py + 0.5));
        }
    }
    // Two Chaikin passes remove the remaining angular canal-like corners.
    for (int pass = 0; pass < 2; pass++) {
        std::vector<int> smooth;
        smooth.push_back(points[0]); smooth.push_back(points[1]);
        for (size_t k = 0; k + 3 < points.size(); k += 2) {
            const double ax = points[k], ay = points[k + 1];
            const double bx = points[k + 2], by = points[k + 3];
            smooth.push_back((int)floor(0.75 * ax + 0.25 * bx + 0.5));
            smooth.push_back((int)floor(0.75 * ay + 0.25 * by + 0.5));
            smooth.push_back((int)floor(0.25 * ax + 0.75 * bx + 0.5));
            smooth.push_back((int)floor(0.25 * ay + 0.75 * by + 0.5));
        }
        const size_t n = points.size();
        smooth.push_back(points[n - 2]); smooth.push_back(points[n - 1]);
        points.swap(smooth);
    }
    out.swap(points);
}
static std::vector<int> RIVER_MAIN_CURVE, RIVER_DELTA_LEFT_CURVE;
static std::vector<int> RIVER_DELTA_MID_CURVE, RIVER_DELTA_RIGHT_CURVE;
static void build_river_paths() {
    river_curve(RIVER_MAIN, sizeof(RIVER_MAIN) / (2 * sizeof(int)), 34.0, RIVER_MAIN_CURVE);
    river_curve(RIVER_DELTA_LEFT, 4, 18.0, RIVER_DELTA_LEFT_CURVE);
    river_curve(RIVER_DELTA_MID, 4, 18.0, RIVER_DELTA_MID_CURVE);
    river_curve(RIVER_DELTA_RIGHT, 4, 18.0, RIVER_DELTA_RIGHT_CURVE);
}

//-------------------------- terrain generation -----------------------------
static void generate(unsigned int sd) {
    set_seed(sd);
    noiseinit();
    build_river_paths();
    const int N = VSID * VSID;
    H = (int *)malloc(sizeof(int) * N);
    TOP = (unsigned *)malloc(sizeof(unsigned) * N);
    BIOME = (unsigned char *)malloc(N);
    WATER = (unsigned char *)malloc(N);
    WATER_KIND = (unsigned char *)malloc(N);
    if (!H || !TOP || !BIOME || !WATER || !WATER_KIND) { fprintf(stderr, "out of memory\n"); exit(1); }

    for (int y = 0; y < VSID; y++) {
        for (int x = 0; x < VSID; x++) {
            const int i = y * VSID + x;
            // Two-scale domain warp: irregular, harmonious biome boundaries.
            double wx = x + 150.0 * noise3d(x / 256.0, y / 256.0, 3.7, 255)
                          + 55.0 * noise3d(x / 73.0, y / 73.0, 12.4, 255);
            double wy = y + 150.0 * noise3d(x / 256.0, y / 256.0, 8.1, 255)
                          + 55.0 * noise3d(x / 73.0, y / 73.0, 17.9, 255);

            double wCity = blob(wx, wy, 480, 480, 620);     // north-west
            double wMil = blob(wx, wy, 1560, 480, 560);     // north-east
            double wMtn = blob(wx, wy, 1780, 1080, 720);    // east
            double wMarsh = blob(wx, wy, 320, 1150, 600);   // west
            double wVil = blob(wx, wy, 1024, 1780, 620);    // south coast
            // Central industrial zone, between marsh and mountains. Radius is
            // tuned against the reported marsh/industrial area ratio.
            double wIndustrial = blob(wx, wy, 1020, 1120, 430);
            double sum = wCity + wMil + wMtn + wMarsh + wVil + wIndustrial;
            double wPlains = sum < 1.0 ? 1.0 - sum : 0.0;
            double W = wPlains + sum;
            if (W <= 0.0) W = 1.0;

            double n1 = fbm(x / 512.0, y / 512.0, 1.3, 4);
            double n2 = fbm(x / 64.0, y / 64.0, 7.7, 3);
            double fine = noise3d(x / 9.0, y / 9.0, 19.3, 255);

            // Constructible biome floors are constant in their cores. The
            // weighted biome blend below only slopes at the transitions.
            // Voxlap z grows downwards, so smaller z means higher ground.
            double hPlains = 228.0;
            // Raised northern plateaus: at least 40 blocks above the bottom.
            double hCity = 210.0;
            double hMil = 208.0;
            // Warped multifractal uplift instead of zero-crossing ridges:
            // broad massifs and peaks, without branching "worm" patterns.
            double mwx = x + 70.0 * noise3d(x / 180.0, y / 180.0, 15.2, 255);
            double mwy = y + 70.0 * noise3d(x / 180.0, y / 180.0, 18.6, 255);
            double mountain = fbm(mwx / 240.0, mwy / 240.0, 5.5, 5);
            double uplift = clampd(0.55 + mountain * 1.4, 0.0, 1.2);
            double hMtn = 232.0 - uplift * 150.0 + n1 * 10.0 + n2 * 5.0 + fine * 2.0;
            // Marsh banks are two blocks above the bottom-level water.
            double hMarsh = 253.0;
            double hVil = 228.0;
            double hIndustrial = 220.0;

            double h = (hPlains * wPlains + hCity * wCity + hMil * wMil +
                        hMtn * wMtn + hMarsh * wMarsh + hVil * wVil +
                        hIndustrial * wIndustrial) / W;

            // The southern sea is moved south to leave more land for the
            // coastal village and the east-west coastal road.
            double ycoast = 1930.0 + 70.0 * noise3d(x / 300.0, 0.0, 2.2, 255);
            double sea = smoothstep((y - (ycoast - 25.0)) / 70.0);

            // A mostly flooded marsh lake with elongated, low earth banks.
            // Higher bank threshold and broader core keep water in the majority.
            double bankWarp = 35.0 * noise3d(x / 180.0, y / 180.0, 23.1, 255);
            double bankN = fbm((x + bankWarp) / 150.0, y / 85.0, 21.3, 4)
                         + 0.25 * noise3d(x / 32.0, y / 32.0, 22.4, 255);
            double banks = smoothstep((bankN - 0.30) / 0.14);
            double marshCore = smoothstep((wMarsh - 0.08) / 0.38);
            double marshWater = (1.0 - banks) * marshCore;
            // Irregular western shore: the old raw-x fade made a straight wall.
            // Keep a small land margin at the map edge, but vary its width strongly.
            double westEdge = 125.0 + 95.0 * noise3d(y / 150.0, x / 240.0, 61.1, 255)
                            + 40.0 * noise3d(y / 52.0, x / 70.0, 62.2, 255);
            westEdge = std::max(45.0, westEdge);
            double edgeWest = smoothstep((x - westEdge) / 100.0);
            double edgeX = edgeWest * smoothstep((VSID - 1 - x) / 180.0);
            double edgeY = smoothstep(y / 180.0) * smoothstep((VSID - 1 - y) / 180.0);
            marshWater *= edgeX * edgeY;

            // River and delta channels, all forced to the same lowest water z.
            const double riverWidth = 12.0 + 3.0 * noise3d(x / 90.0, y / 90.0, 51.2, 255);
            const double deltaWidth = 8.0 + 2.0 * noise3d(x / 65.0, y / 65.0, 52.7, 255);
            const double riverD = sqrt(polyline_dist2(x, y, RIVER_MAIN_CURVE));
            double deltaD = sqrt(polyline_dist2(x, y, RIVER_DELTA_LEFT_CURVE));
            deltaD = std::min(deltaD, sqrt(polyline_dist2(x, y, RIVER_DELTA_MID_CURVE)));
            deltaD = std::min(deltaD, sqrt(polyline_dist2(x, y, RIVER_DELTA_RIGHT_CURVE)));
            const double riverMask = 1.0 - smoothstep((riverD - riverWidth) / 5.0);
            const double deltaMask = 1.0 - smoothstep((deltaD - deltaWidth) / 4.0);
            const double channelMask = std::max(riverMask, deltaMask);
            // Color weights fade channels out inside lakes and the sea. This
            // removes the differently colored river stripe crossing the marsh.
            const double seaColorW = sea;
            const double marshColorW = marshWater * (1.0 - sea);
            const double channelColorW = channelMask * (1.0 - marshWater) * (1.0 - sea);
            const double colorWSum = seaColorW + marshColorW + channelColorW;

            double waterMask = std::max(sea, std::max(marshWater, channelMask));
            if (waterMask > 0.0)
                h = h * (1.0 - waterMask) + Z_WATER * waterMask;

            bool water = waterMask > 0.985;
            int waterKind = 0;
            if (water) {
                // Debug/report kind follows the dominant blended color, not the
                // raw channel mask, so a channel inside a lake counts as lake.
                if (seaColorW >= marshColorW && seaColorW >= channelColorW)
                    waterKind = WATER_SEA;
                else if (marshColorW >= channelColorW)
                    waterKind = WATER_MARSH;
                else if (deltaMask > riverMask && deltaMask > 0.50)
                    waterKind = WATER_DELTA;
                else
                    waterKind = WATER_RIVER;
                h = Z_WATER;
            } else if (h > Z_LAND_MAX) h = Z_LAND_MAX;
            h = clampd(h, 2.0, 255.0);
            int hi = (int)floor(h + 0.5);
            if (water) hi = Z_WATER;
            else if (hi > Z_LAND_MAX) hi = Z_LAND_MAX;
            H[i] = hi;
            WATER[i] = water ? 1 : 0;
            WATER_KIND[i] = water ? (unsigned char)waterKind : 0;

            // Biome id (for the debug PNG and later model placement).
            int b = 0; double best = wPlains;
            if (wCity > best) { best = wCity; b = 1; }
            if (wMil > best) { best = wMil; b = 2; }
            if (wMtn > best) { best = wMtn; b = 3; }
            if (wMarsh > best) { best = wMarsh; b = 4; }
            if (wVil > best) { best = wVil; b = 5; }
            if (wIndustrial > best) { best = wIndustrial; b = BIOME_INDUSTRIAL; }
            if (water && waterKind == WATER_SEA) b = 6;
            else if (water && waterKind == WATER_MARSH) b = 4;
            // River and delta columns keep their underlying biome identity.
            BIOME[i] = (unsigned char)b;

            // Flatten the dominant part of every constructible biome, not only
            // the radial core. The dominance margin fades to zero at biome
            // boundaries, and shore columns keep their natural water blend.
            if (!water && b != 3 && b != 6) {
                const double weights[7] = { wPlains, wCity, wMil, wMtn, wMarsh, wVil, wIndustrial };
                const int own = b == BIOME_INDUSTRIAL ? 6 : b;
                double second = 0.0;
                for (int k = 0; k < 7; k++)
                    if (k != own) second = std::max(second, weights[k]);
                double flatW = smoothstep((best - second - 0.04) / 0.22);
                if (waterMask > 0.05)
                    flatW *= 1.0 - smoothstep((waterMask - 0.05) / 0.45);
                double floorZ = 228.0;
                if (b == 1) floorZ = 210.0;
                else if (b == 2) floorZ = 208.0;
                else if (b == 4) floorZ = 253.0;
                else if (b == BIOME_INDUSTRIAL) floorZ = 220.0;
                h = clampd(h * (1.0 - flatW) + floorZ * flatW, 2.0, Z_LAND_MAX);
                hi = (int)floor(h + 0.5);
                H[i] = hi;
            }

            // Richer, distinct biome palettes with broad and fine variation.
            double tint = n2 * 8.0 + n1 * 5.0 + fine * 5.0;
            Col cPlains = col3(66 + tint, 104 + tint, 38 + tint * 0.4);
            Col cCity = col3(105 + tint * 0.35, 100 + tint * 0.35, 92 + tint * 0.35);
            Col cMil = col3(103 + tint * 0.5, 108 + tint * 0.5, 68 + tint * 0.3);
            Col cMtn = col3(120 + tint * 0.4, 115 + tint * 0.4, 110 + tint * 0.4);
            Col cMarsh = col3(43 + tint * 0.4, 66 + tint * 0.5, 38 + tint * 0.25);
            Col cVil = col3(80 + tint * 0.6, 110 + tint * 0.7, 40 + tint * 0.3);
            Col cIndustrial = col3(125 + tint * 0.25, 108 + tint * 0.25, 82 + tint * 0.2);
            Col c = col3(0, 0, 0);
            c.r = (cPlains.r * wPlains + cCity.r * wCity + cMil.r * wMil + cMtn.r * wMtn + cMarsh.r * wMarsh + cVil.r * wVil + cIndustrial.r * wIndustrial) / W;
            c.g = (cPlains.g * wPlains + cCity.g * wCity + cMil.g * wMil + cMtn.g * wMtn + cMarsh.g * wMarsh + cVil.g * wVil + cIndustrial.g * wIndustrial) / W;
            c.b = (cPlains.b * wPlains + cCity.b * wCity + cMil.b * wMil + cMtn.b * wMtn + cMarsh.b * wMarsh + cVil.b * wVil + cIndustrial.b * wIndustrial) / W;

            // Broad, noisy snow line: no high-frequency "wormy" threshold.
            double snowLine = 96.0 + 10.0 * noise3d(x / 260.0, y / 260.0, 44.0, 255);
            double snow = smoothstep((snowLine - hi) / 20.0) * clampd(wMtn * 1.5, 0.0, 1.0);
            if (snow > 0.0) c = mixc(c, col3(235, 240, 245), snow);

            if (water) {
                // Continuous palette mixing at river/lake and delta/sea joins.
                double wave = noise3d(x / 38.0, y / 38.0, 31.7, 255)
                            + 0.5 * noise3d(x / 11.0, y / 11.0, 37.1, 255);
                const double t = clampd(0.5 + wave * 0.7, 0.0, 1.0);
                const Col cMarshWater = mixc(col3(12, 35, 24), col3(28, 58, 36), t);
                const Col cChannel = mixc(col3(20, 48, 43), col3(38, 76, 62), t);
                const Col cSea = mixc(col3(25, 65, 92), col3(55, 105, 125), t);
                const double invW = colorWSum > 0.0001 ? 1.0 / colorWSum : 0.0;
                c = col3((cSea.r * seaColorW + cMarshWater.r * marshColorW + cChannel.r * channelColorW) * invW,
                         (cSea.g * seaColorW + cMarshWater.g * marshColorW + cChannel.g * channelColorW) * invW,
                         (cSea.b * seaColorW + cMarshWater.b * marshColorW + cChannel.b * channelColorW) * invW);
            }

            TOP[i] = ((unsigned)clampd(c.r, 0, 255) << 16) |
                     ((unsigned)clampd(c.g, 0, 255) << 8) |
                     (unsigned)clampd(c.b, 0, 255);
        }
    }

    // Guarantee the requested northern ground clearance on dominant land
    // columns. Voxlap z grows downwards: z=215 is 40 blocks above z=255.
    for (int i = 0; i < VSID * VSID; i++) {
        if (!WATER[i] && (BIOME[i] == 1 || BIOME[i] == 2) && H[i] > 215)
            H[i] = 215;
    }

    // Base land-height ranges per biome, measured before roads alter the surface.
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

    // Second pass: real slope-based rock, shore foam/sand and sun shading.
    for (int y = 0; y < VSID; y++) {
        for (int x = 0; x < VSID; x++) {
            const int i = y * VSID + x;
            const int left = y * VSID + (x > 0 ? x - 1 : x);
            const int right = y * VSID + (x < VSID - 1 ? x + 1 : x);
            const int up = (y > 0 ? y - 1 : y) * VSID + x;
            const int down = (y < VSID - 1 ? y + 1 : y) * VSID + x;
            int hL = H[left], hR = H[right], hU = H[up], hD = H[down];
            double slope = (abs(hL - hR) + abs(hU - hD)) * 0.5;
            int waterN = WATER[left] + WATER[right] + WATER[up] + WATER[down];
            double r = (TOP[i] >> 16) & 255, g = (TOP[i] >> 8) & 255, b = TOP[i] & 255;
            Col c = col3(r, g, b);
            if (WATER[i]) {
                // One subtle shore treatment for every water body avoids a
                // second discrete color seam after the palette blending above.
                double foam = clampd((4 - waterN) * 0.12, 0.0, 0.40);
                c = mixc(c, col3(105, 140, 125), foam * 0.35);
            } else {
                if (waterN > 0 && slope < 2.5)
                    c = mixc(c, col3(150, 138, 96), 0.25 + waterN * 0.08);
                c = mixc(c, col3(135, 120, 105), clampd((slope - 1.5) / 3.0, 0.0, 1.0) * 0.82);
                double shade = clampd(1.0 + (hL - hR) * 0.06 + (hU - hD) * 0.03, 0.72, 1.28);
                c.r *= shade; c.g *= shade; c.b *= shade;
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
#include "roads.h"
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
    std::vector<unsigned char> prev(P * P * 3), biom(P * P * 3), heights(P * P * 3), water(P * P * 3);
    const unsigned char bpal[BIOME_COUNT][3] = {
        { 120, 140, 70 }, { 160, 160, 160 }, { 140, 150, 90 },
        { 200, 200, 205 }, { 90, 110, 70 }, { 220, 190, 90 }, { 40, 80, 160 },
        { 180, 125, 75 }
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
            // Water debug uses the actual blended colors, never discrete kinds.
            int wr = 0, wg = 0, wb = 0, wn = 0;
            for (int yy = 0; yy < S; yy++)
                for (int xx = 0; xx < S; xx++) {
                    const int j = (y * S + yy) * VSID + x * S + xx;
                    if (!WATER[j]) continue;
                    wr += (TOP[j] >> 16) & 255;
                    wg += (TOP[j] >> 8) & 255;
                    wb += TOP[j] & 255;
                    wn++;
                }
            water[(y * P + x) * 3 + 0] = (unsigned char)(wn ? wr / wn : 22);
            water[(y * P + x) * 3 + 1] = (unsigned char)(wn ? wg / wn : 27);
            water[(y * P + x) * 3 + 2] = (unsigned char)(wn ? wb / wn : 24);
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
    int counts[BIOME_COUNT] = { 0 }, waterCounts[5] = { 0 }, marshBanks[3] = { 0, 0, 0 };
    int marshTotal = 0, marshWaterCount = 0;
    int northAltMin[3] = { 256, 256, 256 }, northAltMax[3] = { 0, 0, 0 }, northLand[3] = { 0, 0, 0 };
    for (int i = 0; i < VSID * VSID; i++) {
        if (H[i] < hmin) hmin = H[i];
        if (H[i] > hmax) hmax = H[i];
        counts[BIOME[i]]++;
        if (!WATER[i] && (BIOME[i] == 1 || BIOME[i] == 2)) {
            const int b = BIOME[i], altitude = 255 - H[i];
            northAltMin[b] = std::min(northAltMin[b], altitude);
            northAltMax[b] = std::max(northAltMax[b], altitude);
            northLand[b]++;
        }
        if (WATER[i]) {
            waterCount++;
            if (WATER_KIND[i] >= 1 && WATER_KIND[i] <= 4) waterCounts[WATER_KIND[i]]++;
        } else {
            if (H[i] < landMin) landMin = H[i];
            if (H[i] > landMax) landMax = H[i];
        }
        if (BIOME[i] == 4) {
            marshTotal++;
            if (WATER[i] && WATER_KIND[i] == WATER_MARSH) marshWaterCount++;
            else if (!WATER[i] && H[i] >= 252 && H[i] <= 254) marshBanks[H[i] - 252]++;
        }
    }
    snprintf(path, sizeof(path), "%s\\report.txt", outdir);
    f = fopen(path, "wb");
    if (f) {
        fprintf(f, "mapgen report\nseed: %u\n", sd);
        fprintf(f, "height z: min=%d max=%d\n", hmin, hmax);
        fprintf(f, "land height z: min=%d max=%d\n", landMin, landMax);
        fprintf(f, "water: z=%d (lowest possible), %d columns (%.2f%%)\n", Z_WATER, waterCount, 100.0 * waterCount / (VSID * VSID));
        fprintf(f, "water sea: %d (%.2f%%), marsh lake: %d (%.2f%%), river: %d (%.2f%%), delta: %d (%.2f%%)\n",
                waterCounts[1], 100.0 * waterCounts[1] / (VSID * VSID),
                waterCounts[2], 100.0 * waterCounts[2] / (VSID * VSID),
                waterCounts[3], 100.0 * waterCounts[3] / (VSID * VSID),
                waterCounts[4], 100.0 * waterCounts[4] / (VSID * VSID));
        fprintf(f, "marsh core: water %d/%d columns (%.2f%%), banks 3/2/1 blocks high: %d/%d/%d\n",
                marshWaterCount, marshTotal, marshTotal ? 100.0 * marshWaterCount / marshTotal : 0.0,
                marshBanks[0], marshBanks[1], marshBanks[2]);
        fprintf(f, "VXL color alpha: 128\n");
        for (int b = 0; b < BIOME_COUNT; b++)
            fprintf(f, "biome %-9s: %d columns (%.1f%%), base land z=%d..%d\n",
                    BIOME_NAMES[b], counts[b], 100.0 * counts[b] / (VSID * VSID),
                    BIOME_Z_MIN[b], BIOME_Z_MAX[b]);
        fprintf(f, "industrial/marsh surface ratio: %.3f (target about 0.500)\n",
                counts[4] ? (double)counts[BIOME_INDUSTRIAL] / counts[4] : 0.0);
        fprintf(f, "north ground altitude above bottom (target >=40): city min/max=%d/%d land=%d; military min/max=%d/%d land=%d\n",
                northAltMin[1], northAltMax[1], northLand[1],
                northAltMin[2], northAltMax[2], northLand[2]);
        fprintf(f, "heightmap.csv: %d rows (debug only; client reads map.vxl; Calc row limit is 1048576)\n",
                VSID * VSID);
        roads_report(f);
        underground_report(f);
        fprintf(f, "total time: %.1fs\n", (double)(clock() - t0) / CLOCKS_PER_SEC);
        fclose(f);
    }
    printf("done in %.1fs -> %s\n", (double)(clock() - t0) / CLOCKS_PER_SEC, outdir);
    return 0;
}
