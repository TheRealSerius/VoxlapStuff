#pragma once
// Chernobyl / STALKER theme for the validated drawn layout.
// Three flat constructible cores sit on the terrain masks: urban west,
// industrial east of the marsh, and a freight yard in the south-east.
// The independent orthogonal road grid crosses them without height pads.
// Water, mountain and plateau masks are never reshaped. A shore fade preserves
// the gentle 1/8 coastal profile; only the urban land fringe takes silt colors.

#define CHERNOBYL_ZONE_NONE 0
#define CHERNOBYL_ZONE_URBAN 1
#define CHERNOBYL_ZONE_INDUSTRIAL 2
#define CHERNOBYL_ZONE_FREIGHT 3
#define CHERNOBYL_ZONE_COUNT 4

static unsigned char *CHERNOBYL_ZONE = NULL;
static unsigned char *CHERNOBYL_CORE = NULL;
static float *CHERNOBYL_W_URBAN = NULL;
static float *CHERNOBYL_W_INDUSTRIAL = NULL;
static float *CHERNOBYL_W_FREIGHT = NULL;
static float *CHERNOBYL_FLAT = NULL;

// Fixed elevations keep seeds comparable. Values sit near the middle of the
// original relief in each core, limiting both cuts and fills at the transitions.
static const int CHERNOBYL_TARGET_Z[CHERNOBYL_ZONE_COUNT] = { 254, 224, 222, 227 };
static const char *CHERNOBYL_ZONE_NAMES[CHERNOBYL_ZONE_COUNT] = {
    "none", "urban", "industrial", "freight"
};
static int CHERNOBYL_BASE_MIN[CHERNOBYL_ZONE_COUNT];
static int CHERNOBYL_BASE_MAX[CHERNOBYL_ZONE_COUNT];
static int CHERNOBYL_BASE_STEP[CHERNOBYL_ZONE_COUNT];
static int CHERNOBYL_CORE_COUNT[CHERNOBYL_ZONE_COUNT];

static void chernobyl_init() {
    const int N = VSID * VSID;
    CHERNOBYL_ZONE = (unsigned char *)calloc(N, 1);
    CHERNOBYL_CORE = (unsigned char *)calloc(N, 1);
    CHERNOBYL_W_URBAN = (float *)malloc(sizeof(float) * N);
    CHERNOBYL_W_INDUSTRIAL = (float *)malloc(sizeof(float) * N);
    CHERNOBYL_W_FREIGHT = (float *)malloc(sizeof(float) * N);
    CHERNOBYL_FLAT = (float *)malloc(sizeof(float) * N);
    if (!CHERNOBYL_ZONE || !CHERNOBYL_CORE || !CHERNOBYL_W_URBAN ||
        !CHERNOBYL_W_INDUSTRIAL || !CHERNOBYL_W_FREIGHT || !CHERNOBYL_FLAT) {
        fprintf(stderr, "chernobyl: out of memory\n"); exit(1);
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
    // Theme centers retained from the Chernobyl proposal; road geometry no
    // longer depends on the old drawn nodes or polylines.
    const double urban = chernobyl_domain_weight(x, y, 600, 760, 460, 520, 61.7);
    const double industrial = chernobyl_domain_weight(x, y, 1400, 1320, 360, 360, 67.3);
    const double freight = chernobyl_domain_weight(x, y, 1500, 1740, 470, 220, 73.9);
    CHERNOBYL_W_URBAN[i] = (float)urban;
    CHERNOBYL_W_INDUSTRIAL[i] = (float)industrial;
    CHERNOBYL_W_FREIGHT[i] = (float)freight;

    int zone = CHERNOBYL_ZONE_NONE;
    double best = 0.0;
    if (urban > best) { best = urban; zone = CHERNOBYL_ZONE_URBAN; }
    if (industrial > best) { best = industrial; zone = CHERNOBYL_ZONE_INDUSTRIAL; }
    if (freight > best) { best = freight; zone = CHERNOBYL_ZONE_FREIGHT; }
    if (best < 0.0001) zone = CHERNOBYL_ZONE_NONE;
    CHERNOBYL_ZONE[i] = (unsigned char)zone;

    // No flattening at the waterline: full strength starts 128 blocks inland.
    const double shore = smoothstep(((double)DIST_WATER[i] - 32.0) / 96.0);
    const double flat = (water || mountain || plateau || zone == CHERNOBYL_ZONE_NONE)
                      ? 0.0 : best * shore;
    CHERNOBYL_FLAT[i] = (float)flat;
    CHERNOBYL_CORE[i] = flat >= 0.999 ? (unsigned char)zone : CHERNOBYL_ZONE_NONE;
}

static double chernobyl_max_weight(int i) {
    return std::max((double)CHERNOBYL_W_URBAN[i],
           std::max((double)CHERNOBYL_W_INDUSTRIAL[i], (double)CHERNOBYL_W_FREIGHT[i]));
}

static double chernobyl_target_z(int i) {
    const int zone = CHERNOBYL_ZONE[i];
    if (zone == CHERNOBYL_ZONE_NONE) return Z_LAND_MAX;
    const double u = CHERNOBYL_W_URBAN[i];
    const double n = CHERNOBYL_W_INDUSTRIAL[i];
    const double f = CHERNOBYL_W_FREIGHT[i];
    const double sum = u + n + f;
    const double best = chernobyl_max_weight(i);
    if (sum <= 0.0 || best >= 0.999) return CHERNOBYL_TARGET_Z[zone];
    // Only transition overlaps blend elevations; full cores remain exactly flat.
    return (u * CHERNOBYL_TARGET_Z[CHERNOBYL_ZONE_URBAN]
          + n * CHERNOBYL_TARGET_Z[CHERNOBYL_ZONE_INDUSTRIAL]
          + f * CHERNOBYL_TARGET_Z[CHERNOBYL_ZONE_FREIGHT]) / sum;
}

// Zero on water itself: the validated #0C2318 -> #1C3A24 water is untouched.
// On urban land, the fringe fades to silt #3B4032 over 144 blocks from shore.
static double chernobyl_flood_at(int i, bool water) {
    if (water || LAYOUT_MOUNTAIN[i] || LAYOUT_PLATEAU[i]) return 0.0;
    const double shore = 1.0 - smoothstep(((double)DIST_WATER[i] - 24.0) / 144.0);
    return clampd((double)CHERNOBYL_W_URBAN[i] * shore * 0.90, 0.0, 0.90);
}

static Col chernobyl_color(int i, int x, int y, Col base) {
    const double u = CHERNOBYL_W_URBAN[i];
    const double n = CHERNOBYL_W_INDUSTRIAL[i];
    const double f = CHERNOBYL_W_FREIGHT[i];
    const double sum = u + n + f;
    if (sum <= 0.0001) return base;

    const double patch = clampd(0.5 + fbm(x / 140.0, y / 140.0, 81.2, 3) * 1.4
        + noise3d(x / 38.0, y / 38.0, 82.4, 255) * 0.25, 0.0, 1.0);
    Col urban = mixc(col3(91, 88, 78), col3(111, 107, 97), patch); // #5B584E/#6F6B61
    urban = mixc(urban, col3(69, 67, 58), 0.16 + 0.10 * patch);   // #45433A joints

    Col industrial = mixc(col3(85, 80, 73), col3(101, 94, 83), patch); // #555049/#655E53
    industrial = mixc(industrial, col3(90, 75, 58),
                      smoothstep((patch - 0.52) / 0.48) * 0.48);       // #5A4B3A
    const double rust = smoothstep((noise3d(x / 24.0, y / 24.0, 88.1, 255) - 0.42) / 0.25);
    industrial = mixc(industrial, col3(112, 81, 58), rust * 0.35);     // #70513A accents

    Col freight = mixc(col3(101, 94, 83), col3(85, 80, 73), patch);
    freight = mixc(freight, col3(90, 75, 58), 0.38 + 0.22 * patch);

    Col c = col3((urban.r * u + industrial.r * n + freight.r * f) / sum,
                 (urban.g * u + industrial.g * n + freight.g * f) / sum,
                 (urban.b * u + industrial.b * n + freight.b * f) / sum);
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
    int domainCount[CHERNOBYL_ZONE_COUNT] = { 0, 0, 0, 0 };
    int finalMin[CHERNOBYL_ZONE_COUNT], finalMax[CHERNOBYL_ZONE_COUNT];
    int finalStep[CHERNOBYL_ZONE_COUNT] = { 0, 0, 0, 0 };
    int adjusted[CHERNOBYL_ZONE_COUNT] = { 0, 0, 0, 0 };
    int floodedLand = 0, urbanWater = 0;
    for (int z = 0; z < CHERNOBYL_ZONE_COUNT; z++) { finalMin[z] = 256; finalMax[z] = 0; }
    for (int i = 0; i < N; i++) {
        const int zone = CHERNOBYL_ZONE[i];
        if (zone != CHERNOBYL_ZONE_NONE) domainCount[zone]++;
        if (WATER[i] && CHERNOBYL_W_URBAN[i] > 0.20F) urbanWater++;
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
    fprintf(f, "Chernobyl theme: flat cores use fixed targets; shore fade=32..128 blocks; water/mountain/plateau excluded\n");
    for (int z = CHERNOBYL_ZONE_URBAN; z <= CHERNOBYL_ZONE_FREIGHT; z++) {
        fprintf(f, "zone %-10s: domain=%d columns, flat core=%d, target z=%d, base z=%d..%d, final z=%d..%d, base/final max step=%d/%d, road-pad adjusted=%d\n",
                CHERNOBYL_ZONE_NAMES[z], domainCount[z], CHERNOBYL_CORE_COUNT[z],
                CHERNOBYL_TARGET_Z[z], CHERNOBYL_BASE_MIN[z], CHERNOBYL_BASE_MAX[z],
                finalMin[z], finalMax[z], CHERNOBYL_BASE_STEP[z], finalStep[z], adjusted[z]);
    }
    fprintf(f, "flooded urban fringe: land columns=%d; urban-envelope water columns=%d (validated water palette unchanged)\n",
            floodedLand, urbanWater);
}
