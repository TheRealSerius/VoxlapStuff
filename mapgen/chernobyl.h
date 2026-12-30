#pragma once
// Chernobyl / STALKER land use for the validated drawn terrain masks.
// Six provisional domains: SW village, central flooded city, E/SE emerged
// city, freight north of that city, NW industry and a military camp on the
// NE heights. Constructible cores stay flat outside the road carriageway.
// Water and the drawn mask boundaries are preserved. Only the military domain
// may flatten terrain inside the existing mountain/plateau masks.

#define CHERNOBYL_ZONE_NONE 0
#define CHERNOBYL_ZONE_VILLAGE 1
#define CHERNOBYL_ZONE_FLOODED 2
#define CHERNOBYL_ZONE_URBAN 3
#define CHERNOBYL_ZONE_FREIGHT 4
#define CHERNOBYL_ZONE_INDUSTRIAL 5
#define CHERNOBYL_ZONE_MILITARY 6
#define CHERNOBYL_ZONE_COUNT 7

static unsigned char *CHERNOBYL_ZONE = NULL;
static unsigned char *CHERNOBYL_CORE = NULL;
static float *CHERNOBYL_W[CHERNOBYL_ZONE_COUNT] = { NULL };
static float *CHERNOBYL_FLAT = NULL;

// cx, cy, rx, ry, noise phase. Positions are provisional and easy to tune.
static const double CHERNOBYL_DOMAINS[CHERNOBYL_ZONE_COUNT][5] = {
    { 0, 0, 1, 1, 0 },
    { 360, 1560, 360, 300, 41.7 },   // south-west village
    { 820, 1080, 480, 570, 61.7 },   // central flooded city
    { 1490, 1370, 370, 340, 67.3 },  // east/south-east emerged city
    { 1430, 930, 380, 230, 73.9 },   // freight, north of emerged city
    { 480, 470, 400, 310, 79.1 },    // north-west industrial zone
    { 1580, 250, 430, 270, 83.5 }    // military camp on the heights
};

static const int CHERNOBYL_TARGET_Z[CHERNOBYL_ZONE_COUNT] = {
    254, 232, 254, 224, 214, 226, 50
};
static const char *CHERNOBYL_ZONE_NAMES[CHERNOBYL_ZONE_COUNT] = {
    "none", "village", "flooded", "urban", "freight", "industrial", "military"
};
static int CHERNOBYL_BASE_MIN[CHERNOBYL_ZONE_COUNT];
static int CHERNOBYL_BASE_MAX[CHERNOBYL_ZONE_COUNT];
static int CHERNOBYL_BASE_STEP[CHERNOBYL_ZONE_COUNT];
static int CHERNOBYL_CORE_COUNT[CHERNOBYL_ZONE_COUNT];

static void chernobyl_init() {
    const int N = VSID * VSID;
    CHERNOBYL_ZONE = (unsigned char *)calloc(N, 1);
    CHERNOBYL_CORE = (unsigned char *)calloc(N, 1);
    CHERNOBYL_FLAT = (float *)malloc(sizeof(float) * N);
    if (!CHERNOBYL_ZONE || !CHERNOBYL_CORE || !CHERNOBYL_FLAT) {
        fprintf(stderr, "chernobyl: out of memory\n"); exit(1);
    }
    for (int z = 1; z < CHERNOBYL_ZONE_COUNT; z++) {
        CHERNOBYL_W[z] = (float *)malloc(sizeof(float) * N);
        if (!CHERNOBYL_W[z]) { fprintf(stderr, "chernobyl: out of memory\n"); exit(1); }
    }
    for (int z = 0; z < CHERNOBYL_ZONE_COUNT; z++) {
        CHERNOBYL_BASE_MIN[z] = 256; CHERNOBYL_BASE_MAX[z] = 0;
        CHERNOBYL_BASE_STEP[z] = 0; CHERNOBYL_CORE_COUNT[z] = 0;
    }
}

// Full weight inside normalized radius 0.60, then a broad 0.40-radius blend.
// Low-frequency warp removes perfect ellipse edges without voxel-scale noise.
static double chernobyl_domain_weight(int x, int y, double cx, double cy,
                                      double rx, double ry, double phase) {
    const double dx = (x - cx) / rx, dy = (y - cy) / ry;
    double d = sqrt(dx * dx + dy * dy);
    d += noise3d(x / 190.0, y / 190.0, phase, 255) * 0.08;
    return 1.0 - smoothstep((d - 0.60) / 0.40);
}

static void chernobyl_evaluate(int i, int x, int y, bool water,
                               bool mountain, bool plateau) {
    int zone = CHERNOBYL_ZONE_NONE;
    double best = 0.0;
    for (int z = 1; z < CHERNOBYL_ZONE_COUNT; z++) {
        const double *d = CHERNOBYL_DOMAINS[z];
        double w = chernobyl_domain_weight(x, y, d[0], d[1], d[2], d[3], d[4]);
        const bool allowed = z == CHERNOBYL_ZONE_MILITARY
            ? ((mountain || plateau) && !water)
            : (!(mountain || plateau) && (z == CHERNOBYL_ZONE_FLOODED || !water));
        if (!allowed) w = 0.0;
        CHERNOBYL_W[z][i] = (float)w;
        if (w > best) { best = w; zone = z; }
    }
    if (best < 0.0001) zone = CHERNOBYL_ZONE_NONE;
    CHERNOBYL_ZONE[i] = (unsigned char)zone;

    // No flattening at the waterline. The military camp alone may level a
    // constructible core inside the existing high-ground masks, at z=50.
    const double shore = smoothstep(((double)DIST_WATER[i] - 32.0) / 96.0);
    double flat = 0.0;
    if (!water && zone != CHERNOBYL_ZONE_NONE) {
        if (zone == CHERNOBYL_ZONE_MILITARY)
            flat = (mountain || plateau) ? best : 0.0;
        else if (!mountain && !plateau)
            flat = best * shore;
    }
    CHERNOBYL_FLAT[i] = (float)flat;
    CHERNOBYL_CORE[i] = flat >= 0.999 ? (unsigned char)zone : CHERNOBYL_ZONE_NONE;
}

static double chernobyl_max_weight(int i) {
    double best = 0.0;
    for (int z = 1; z < CHERNOBYL_ZONE_COUNT; z++)
        best = std::max(best, (double)CHERNOBYL_W[z][i]);
    return best;
}

static double chernobyl_target_z(int i) {
    const int zone = CHERNOBYL_ZONE[i];
    if (zone == CHERNOBYL_ZONE_NONE) return Z_LAND_MAX;
    double sum = 0.0, weighted = 0.0;
    for (int z = 1; z < CHERNOBYL_ZONE_COUNT; z++) {
        const double w = CHERNOBYL_W[z][i];
        sum += w;
        weighted += w * CHERNOBYL_TARGET_Z[z];
    }
    if (sum <= 0.0 || chernobyl_max_weight(i) >= 0.999) return CHERNOBYL_TARGET_Z[zone];
    return weighted / sum;
}

// Zero on water itself: the validated #0C2318 -> #1C3A24 water is untouched.
// On flooded-city land, the fringe fades to silt #3B4032 over 144 blocks.
static double chernobyl_flood_at(int i, bool water) {
    if (water || LAYOUT_MOUNTAIN[i] || LAYOUT_PLATEAU[i]) return 0.0;
    const double shore = 1.0 - smoothstep(((double)DIST_WATER[i] - 24.0) / 144.0);
    return clampd((double)CHERNOBYL_W[CHERNOBYL_ZONE_FLOODED][i] * shore * 0.90, 0.0, 0.90);
}

static Col chernobyl_zone_color(int zone, double patch, double rust) {
    if (zone == CHERNOBYL_ZONE_VILLAGE) {
        Col c = mixc(col3(101, 94, 83), col3(89, 96, 68), patch * 0.45);
        return mixc(c, col3(69, 67, 58), 0.12 + 0.08 * patch);
    }
    if (zone == CHERNOBYL_ZONE_FLOODED)
        return mixc(col3(69, 67, 58), col3(59, 64, 50), 0.35 + 0.45 * patch);
    if (zone == CHERNOBYL_ZONE_URBAN) {
        Col c = mixc(col3(91, 88, 78), col3(111, 107, 97), patch);
        return mixc(c, col3(69, 67, 58), 0.16 + 0.10 * patch);
    }
    if (zone == CHERNOBYL_ZONE_FREIGHT) {
        Col c = mixc(col3(101, 94, 83), col3(85, 80, 73), patch);
        return mixc(c, col3(90, 75, 58), 0.38 + 0.22 * patch);
    }
    if (zone == CHERNOBYL_ZONE_INDUSTRIAL) {
        Col c = mixc(col3(85, 80, 73), col3(101, 94, 83), patch);
        c = mixc(c, col3(90, 75, 58), smoothstep((patch - 0.52) / 0.48) * 0.48);
        return mixc(c, col3(112, 81, 58), rust * 0.35);
    }
    if (zone == CHERNOBYL_ZONE_MILITARY) {
        Col c = mixc(col3(89, 96, 68), col3(61, 71, 47), patch);
        return mixc(c, col3(85, 80, 73), 0.22 + 0.18 * patch);
    }
    return col3(0, 0, 0);
}

static Col chernobyl_color(int i, int x, int y, Col base) {
    double sum = 0.0;
    for (int z = 1; z < CHERNOBYL_ZONE_COUNT; z++) sum += CHERNOBYL_W[z][i];
    if (sum <= 0.0001) return base;

    const double patch = clampd(0.5 + fbm(x / 140.0, y / 140.0, 81.2, 3) * 1.4
        + noise3d(x / 38.0, y / 38.0, 82.4, 255) * 0.25, 0.0, 1.0);
    const double rust = smoothstep((noise3d(x / 24.0, y / 24.0, 88.1, 255) - 0.42) / 0.25);
    double r = 0.0, g = 0.0, b = 0.0;
    for (int z = 1; z < CHERNOBYL_ZONE_COUNT; z++) {
        const double w = CHERNOBYL_W[z][i];
        const Col c = chernobyl_zone_color(z, patch, rust);
        r += c.r * w; g += c.g * w; b += c.b * w;
    }
    Col c = col3(r / sum, g / sum, b / sum);
    const double broad = fbm(x / 130.0, y / 130.0, 90.1, 3) * 5.0;
    const double detail = noise3d(x / 17.0, y / 17.0, 91.7, 255) * 3.0;
    c.r += broad + detail; c.g += broad * 0.90 + detail; c.b += broad * 0.75 + detail * 0.8;
    return mixc(base, c, clampd(sum, 0.0, 1.0) * 0.94);
}

static void chernobyl_measure_base() {
    const int N = VSID * VSID;
    for (int i = 0; i < N; i++) {
        const int zone = CHERNOBYL_CORE[i];
        if (zone == CHERNOBYL_ZONE_NONE) continue;
        CHERNOBYL_CORE_COUNT[zone]++;
        CHERNOBYL_BASE_MIN[zone] = std::min(CHERNOBYL_BASE_MIN[zone], H[i]);
        CHERNOBYL_BASE_MAX[zone] = std::max(CHERNOBYL_BASE_MAX[zone], H[i]);
        const int x = i % VSID, y = i / VSID;
        if (x + 1 < VSID && CHERNOBYL_CORE[i + 1] == zone)
            CHERNOBYL_BASE_STEP[zone] = std::max(CHERNOBYL_BASE_STEP[zone], abs(H[i] - H[i + 1]));
        if (y + 1 < VSID && CHERNOBYL_CORE[i + VSID] == zone)
            CHERNOBYL_BASE_STEP[zone] = std::max(CHERNOBYL_BASE_STEP[zone], abs(H[i] - H[i + VSID]));
    }
}

static void chernobyl_report(FILE *f) {
    const int N = VSID * VSID;
    int domainCount[CHERNOBYL_ZONE_COUNT] = { 0 };
    int finalMin[CHERNOBYL_ZONE_COUNT], finalMax[CHERNOBYL_ZONE_COUNT];
    int finalStep[CHERNOBYL_ZONE_COUNT] = { 0 };
    int adjusted[CHERNOBYL_ZONE_COUNT] = { 0 };
    int floodedLand = 0, floodedWater = 0;
    for (int z = 0; z < CHERNOBYL_ZONE_COUNT; z++) { finalMin[z] = 256; finalMax[z] = 0; }
    for (int i = 0; i < N; i++) {
        const int zone = CHERNOBYL_ZONE[i];
        if (zone != CHERNOBYL_ZONE_NONE) domainCount[zone]++;
        if (WATER[i] && CHERNOBYL_W[CHERNOBYL_ZONE_FLOODED][i] > 0.20F) floodedWater++;
        if (!WATER[i] && chernobyl_flood_at(i, false) > 0.05) floodedLand++;
        const int core = CHERNOBYL_CORE[i];
        if (core == CHERNOBYL_ZONE_NONE) continue;
        finalMin[core] = std::min(finalMin[core], H[i]);
        finalMax[core] = std::max(finalMax[core], H[i]);
        if (H[i] != CHERNOBYL_TARGET_Z[core]) adjusted[core]++;
        const int x = i % VSID, y = i / VSID;
        if (x + 1 < VSID && CHERNOBYL_CORE[i + 1] == core)
            finalStep[core] = std::max(finalStep[core], abs(H[i] - H[i + 1]));
        if (y + 1 < VSID && CHERNOBYL_CORE[i + VSID] == core)
            finalStep[core] = std::max(finalStep[core], abs(H[i] - H[i + VSID]));
    }
    fprintf(f, "Chernobyl land use: six provisional domains; shore fade=32..128; military flattening only inside drawn heights\n");
    for (int z = CHERNOBYL_ZONE_VILLAGE; z <= CHERNOBYL_ZONE_MILITARY; z++) {
        fprintf(f, "zone %-10s: domain=%d columns, flat core=%d, target z=%d, base z=%d..%d, final z=%d..%d, base/final max step=%d/%d, non-target final=%d\n",
                CHERNOBYL_ZONE_NAMES[z], domainCount[z], CHERNOBYL_CORE_COUNT[z],
                CHERNOBYL_TARGET_Z[z], CHERNOBYL_BASE_MIN[z], CHERNOBYL_BASE_MAX[z],
                finalMin[z], finalMax[z], CHERNOBYL_BASE_STEP[z], finalStep[z], adjusted[z]);
    }
    fprintf(f, "flooded-city fringe: land columns=%d; flooded-domain water columns=%d (validated water palette unchanged)\n",
            floodedLand, floodedWater);
}
