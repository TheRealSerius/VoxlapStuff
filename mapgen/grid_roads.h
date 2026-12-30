#pragma once
// Orthogonal coarse-grid roads for mapgen.cpp. Included after the PNG writer
// and before the VXL writer. Sixteen axis-aligned lines share intersection
// heights. Flooded approaches descend at most one block per eight blocks;
// water crossings stay at z=255 and fade into the validated water color.
// No drawn polylines, fixed-height bridges, curved smoothing or height pads.

#include <queue>
#include <cmath>
#include <limits>
#include <functional>

#define ROAD_GRADE_LIMIT 0.125           // 1 block of rise per 8 blocks maximum
#define ROAD_RADIUS 7.0                 // 14-block total road width
#define ROAD_COLOR_VERGE 5.0            // full dust for 5 blocks beyond the road edge
#define ROAD_COLOR_GRADIENT 30.0        // then 30 blocks back to the local color
#define ROAD_COLOR_START (ROAD_RADIUS + ROAD_COLOR_VERGE)       // 12 from the centerline
#define ROAD_COLOR_END (ROAD_COLOR_START + ROAD_COLOR_GRADIENT) // 42 from the centerline
#define ROAD_DARK_RADIUS 6.2            // dark center, same flat height as the border
#define ROAD_CENTER_DROP 0              // flat carriageway simplifies building placement
#define ROAD_TUNNEL_CLEARANCE 9         // minimum free height above a cut road
#define GRID_SPACING 256
#define GRID_OFFSET 128
#define GRID_LINE_COUNT 8
#define GRID_FLOOD_RAMP 192.0           // land approach length toward z=255
#define GRID_FLOOD_COLOR_START 16.0
#define GRID_FLOOD_COLOR_END 144.0
#define GRID_WATER_FADE_START 16.0      // distance from land on water columns
#define GRID_WATER_FADE_END 96.0        // deeper water recover the exact base color

static unsigned char *ROAD = NULL;       // 0 none, 1 ground, 2 viaduct, 3 tunnel, 4 embankment
static int *ROAD_Z = NULL;               // actual road surface z at each road column
static int *ROAD_PROFILE_Z = NULL;       // shared centerline profile before stamping
static float *ROAD_D = NULL;             // distance to the nearest centerline
static int *ROAD_OVID = NULL;            // 0 or index+1 in ROAD_OV
static unsigned char *ROAD_SPECIAL = NULL; // multi-span VXL column or neighbor
static int *ROAD_BASE_H = NULL;
static unsigned *ROAD_BASE_TOP = NULL;
static unsigned char *ROAD_BASE_WATER = NULL;
static unsigned char *ROAD_BASE_BIOME = NULL;

struct RoadInterval { int z0, z1; unsigned color; };
struct RoadOverlay {
    std::vector<RoadInterval> add, cut;
    int roadZ;
    unsigned roadColor;
    unsigned groundColor;
    RoadOverlay() : roadZ(0), roadColor(0), groundColor(0) {}
};
static std::vector<RoadOverlay> ROAD_OV;

// Underground hooks are defined in underground.h, included after this file.
static bool ug_writer_needed(int i);
static void ug_apply_solid(int i, int z, bool *solid);
static bool ug_color_xy(int i, int z, unsigned *color);

static inline int road_iclamp(int v, int a, int b) { return v < a ? a : (v > b ? b : v); }
static inline unsigned road_rgb(int r, int g, int b) {
    return ((unsigned)road_iclamp(r, 0, 255) << 16) |
           ((unsigned)road_iclamp(g, 0, 255) << 8) |
           (unsigned)road_iclamp(b, 0, 255);
}
static inline unsigned road_color(Col c) {
    return road_rgb((int)c.r, (int)c.g, (int)c.b);
}
static void road_write_color(FILE *f, unsigned c) {
    fputc(c & 255, f);
    fputc((c >> 8) & 255, f);
    fputc((c >> 16) & 255, f);
    fputc(128, f);
}
static void road_clear_overlay(int i) {
    if (ROAD_OVID[i]) {
        ROAD_OV[ROAD_OVID[i] - 1] = RoadOverlay();
        ROAD_OVID[i] = 0;
    }
}
static RoadOverlay &road_overlay_for(int i) {
    if (!ROAD_OVID[i]) {
        ROAD_OVID[i] = (int)ROAD_OV.size() + 1;
        ROAD_OV.push_back(RoadOverlay());
    }
    return ROAD_OV[ROAD_OVID[i] - 1];
}

// Base terrain is solid from H to the floor. Overlays cut tunnels first,
// then add viaduct decks/pillars. Outside the map is treated as solid so we
// do not paint unnecessary boundary faces.
static bool road_solid_xy(int x, int y, int z) {
    if (z < 0 || z >= MAXZ) return false;
    if (x < 0 || y < 0 || x >= VSID || y >= VSID) return true;
    const int i = y * VSID + x;
    bool solid = z >= H[i];
    const int id = ROAD_OVID ? ROAD_OVID[i] : 0;
    if (id) {
        RoadOverlay &ov = ROAD_OV[id - 1];
        for (size_t k = 0; k < ov.cut.size(); k++)
            if (z >= ov.cut[k].z0 && z <= ov.cut[k].z1) { solid = false; break; }
        for (size_t k = 0; k < ov.add.size(); k++)
            if (z >= ov.add[k].z0 && z <= ov.add[k].z1) { solid = true; break; }
    }
    ug_apply_solid(i, z, &solid);
    return solid;
}
static bool road_surface_xy(int x, int y, int z) {
    if (!road_solid_xy(x, y, z)) return false;
    if (z == 0) return true;
    const bool below = z == MAXZ - 1 ? true : road_solid_xy(x, y, z + 1);
    return !road_solid_xy(x - 1, y, z) || !road_solid_xy(x + 1, y, z) ||
           !road_solid_xy(x, y - 1, z) || !road_solid_xy(x, y + 1, z) ||
           !road_solid_xy(x, y, z - 1) || !below;
}
static unsigned road_color_xy(int x, int y, int z) {
    const int i = y * VSID + x;
    const int id = ROAD_OVID[i];
    if (id) {
        RoadOverlay &ov = ROAD_OV[id - 1];
        if (z == ov.roadZ && road_solid_xy(x, y, z)) return ov.roadColor;
        if (z == H[i] && ov.groundColor) return ov.groundColor;
        for (size_t k = 0; k < ov.add.size(); k++)
            if (z >= ov.add[k].z0 && z <= ov.add[k].z1) return ov.add[k].color;
    }
    if (z == H[i]) return TOP[i];
    unsigned undergroundColor = 0;
    if (ug_color_xy(i, z, &undergroundColor)) return undergroundColor;
    const double k = 1.0 - std::min(0.35, abs(z - H[i]) / 200.0);
    return road_rgb((int)(100 * k), (int)(95 * k), (int)(90 * k));
}

// Write one multi-span column using the same span state machine as the
// public-domain stb/nothings save_vxl(). Returns false for ordinary columns.
static bool roads_write_special(FILE *f, int x, int y) {
    const int i = y * VSID + x;
    if ((!ROAD_SPECIAL || !ROAD_SPECIAL[i]) && !ug_writer_needed(i)) return false;
    int k = 0;
    while (k < MAXZ) {
        const int air_start = k;
        while (k < MAXZ && !road_solid_xy(x, y, k)) k++;
        const int top_start = k;
        while (k < MAXZ && road_surface_xy(x, y, k)) k++;
        const int top_end = k;
        while (k < MAXZ && road_solid_xy(x, y, k) && !road_surface_xy(x, y, k)) k++;
        const int bottom_start = k;
        int z = k;
        while (z < MAXZ && road_surface_xy(x, y, z)) z++;
        if (z != MAXZ)
            while (k < MAXZ && road_surface_xy(x, y, k)) k++;
        const int bottom_end = k;
        const int top_len = top_end - top_start;
        const int bottom_len = bottom_end - bottom_start;
        const int colors = top_len + bottom_len;
        if (colors + 1 > 255) {
            fprintf(stderr, "road VXL span overflow at %d,%d\n", x, y);
            exit(1);
        }
        const unsigned char hdr[4] = {
            (unsigned char)(k == MAXZ ? 0 : colors + 1),
            (unsigned char)top_start,
            (unsigned char)(top_end - 1),
            (unsigned char)air_start
        };
        fwrite(hdr, 1, 4, f);
        for (z = top_start; z < top_end; z++) road_write_color(f, road_color_xy(x, y, z));
        for (z = bottom_start; z < bottom_end; z++) road_write_color(f, road_color_xy(x, y, z));
    }
    return true;
}


struct GridLine {
    bool vertical;
    int fixed;
    std::vector<std::vector<int> > runs;
};
static std::vector<GridLine> GRID_LINES;
static unsigned char *GRID_CENTER = NULL;
static unsigned char *GRID_FIXED = NULL;   // water centerline cells fixed at z=255
static unsigned char *GRID_DEGREE = NULL;
static int *GRID_NB = NULL;             // four compact adjacency slots per cell
static double *GRID_Z = NULL;
static double *GRID_DESIRED = NULL;
static int *GRID_IZ = NULL;
static int *GRID_NEAREST = NULL;
static float *GRID_COLOR_D = NULL;
static float *GRID_DIST_LAND = NULL;

static int ROAD_COUNTS[6] = { 0, 0, 0, 0, 0, 0 }; // none, ground, unused, tunnel, embankment, flooded
static int ROAD_GRADE_VIOLATIONS = 0, ROAD_MAX_DELTA8 = 0;
static int ROAD_FLOOD_GRADE_VIOLATIONS = 0, ROAD_FLOOD_MAX_DELTA8 = 0;
static double ROAD_MAX_GRADE = 0.0, ROAD_FLOOD_MAX_GRADE = 0.0;
static double ROAD_CONTINUOUS_MAX_STEP = 0.0;
static int ROAD_INTEGER_FALLBACK = 0;
static int ROAD_TUNNEL_CLEARANCE_ERRORS = 0;
static int ROAD_CONNECTED = 0, ROAD_TOTAL = 0, ROAD_COMPONENTS = 0;
static int ROAD_INTERSECTIONS = 0, ROAD_NODE_CONSTRAINT_ERRORS = 0;
static int ROAD_PLATEAU_ERRORS = 0, ROAD_PROTECTED_ERRORS = 0;
static int ROAD_FLOODED_LAND = 0, ROAD_DEEP_WATER_COLOR_ERRORS = 0;
static int ROAD_COLOR_FULL = 0, ROAD_COLOR_BLEND = 0;
static int ROAD_MAX_ALT = 0;
static int ROAD_PLOT_COUNT[4] = { 0, 0, 0, 0 };
static int ROAD_PLOT_MIN[4] = { 256, 256, 256, 256 };
static int ROAD_PLOT_MAX[4] = { 0, 0, 0, 0 };
static int ROAD_PLOT_STEP[4] = { 0, 0, 0, 0 };

static double grid_desired_height(int i) {
    if (ROAD_BASE_WATER[i]) return Z_WATER;
    const double d = DIST_WATER[i];
    if (d < GRID_FLOOD_RAMP)
        return clampd(Z_WATER - ceil(d / 8.0), 45.0, (double)Z_WATER);
    return clampd((double)ROAD_BASE_H[i], 45.0, (double)Z_WATER);
}

static void grid_build_lines() {
    GRID_LINES.clear();
    for (int orientation = 0; orientation < 2; orientation++) {
        for (int k = 0; k < GRID_LINE_COUNT; k++) {
            GridLine line;
            line.vertical = orientation == 0;
            line.fixed = GRID_OFFSET + k * GRID_SPACING;
            std::vector<int> run;
            for (int t = 1; t < VSID - 1; t++) {
                const int x = line.vertical ? line.fixed : t;
                const int y = line.vertical ? t : line.fixed;
                const int i = y * VSID + x;
                const bool eligible = !LAYOUT_MOUNTAIN[i] && !LAYOUT_PLATEAU[i];
                if (!eligible) {
                    if (!run.empty()) { line.runs.push_back(run); run.clear(); }
                    continue;
                }
                if (!GRID_CENTER[i]) {
                    GRID_CENTER[i] = 1;
                    GRID_DESIRED[i] = grid_desired_height(i);
                    GRID_Z[i] = GRID_DESIRED[i];
                    GRID_FIXED[i] = ROAD_BASE_WATER[i] ? 1 : 0;
                    if (GRID_FIXED[i]) GRID_Z[i] = Z_WATER;
                }
                run.push_back(i);
            }
            if (!run.empty()) line.runs.push_back(run);
            for (size_t r = 0; r < line.runs.size(); r++) {
                const std::vector<int> &pts = line.runs[r];
                for (size_t n = 1; n < pts.size(); n++) {
                    const int a = pts[n - 1], b = pts[n];
                    const int da = GRID_DEGREE[a]++, db = GRID_DEGREE[b]++;
                    if (da >= 4 || db >= 4) {
                        fprintf(stderr, "grid roads: adjacency overflow\n"); exit(1);
                    }
                    GRID_NB[a * 4 + da] = b;
                    GRID_NB[b * 4 + db] = a;
                }
            }
            GRID_LINES.push_back(line);
        }
    }
    ROAD_INTERSECTIONS = 0;
    const int N = VSID * VSID;
    for (int i = 0; i < N; i++) if (GRID_DEGREE[i] >= 3) ROAD_INTERSECTIONS++;
    // Every intersection is one shared array cell, so conflicting node heights
    // are impossible by construction rather than repaired after stamping.
    ROAD_NODE_CONSTRAINT_ERRORS = 0;
}

static double grid_continuous_max_step() {
    double worst = 0.0;
    for (size_t l = 0; l < GRID_LINES.size(); l++)
        for (size_t r = 0; r < GRID_LINES[l].runs.size(); r++) {
            const std::vector<int> &pts = GRID_LINES[l].runs[r];
            for (size_t n = 1; n < pts.size(); n++)
                worst = std::max(worst, fabs(GRID_Z[pts[n]] - GRID_Z[pts[n - 1]]));
        }
    return worst;
}

static void grid_solve_profiles() {
    const int N = VSID * VSID;
    const double infinity = std::numeric_limits<double>::infinity();
    typedef std::pair<double, int> QueueEntry;
    std::priority_queue<QueueEntry, std::vector<QueueEntry>,
                        std::greater<QueueEntry> > queue;

    // Upper Lipschitz envelope: U[i] = min_j(desired[j] + dist(i,j)/8).
    // Every center starts as a source, so Dijkstra computes all shortest
    // paths at once. U never exceeds the desired height at its own cell.
    for (int i = 0; i < N; i++) if (GRID_CENTER[i]) {
        GRID_Z[i] = GRID_DESIRED[i];
        queue.push(QueueEntry(GRID_Z[i], i));
    }
    while (!queue.empty()) {
        const double distance = queue.top().first;
        const int a = queue.top().second;
        queue.pop();
        if (distance != GRID_Z[a]) continue;
        for (int slot = 0; slot < GRID_DEGREE[a]; slot++) {
            const int b = GRID_NB[a * 4 + slot];
            const double candidate = distance + ROAD_GRADE_LIMIT;
            if (candidate + 0.000000001 < GRID_Z[b]) {
                GRID_Z[b] = candidate;
                queue.push(QueueEntry(candidate, b));
            }
        }
    }

    // Lower envelope from fixed water: L[i] = 255-dist(i,water)/8.
    // GRID_IZ temporarily stores integer graph distances before quantization.
    std::queue<int> bfs;
    for (int i = 0; i < N; i++) if (GRID_CENTER[i]) {
        GRID_IZ[i] = GRID_FIXED[i] ? 0 : -1;
        if (GRID_FIXED[i]) bfs.push(i);
    }
    while (!bfs.empty()) {
        const int a = bfs.front();
        bfs.pop();
        for (int slot = 0; slot < GRID_DEGREE[a]; slot++) {
            const int b = GRID_NB[a * 4 + slot];
            if (GRID_IZ[b] >= 0) continue;
            GRID_IZ[b] = GRID_IZ[a] + 1;
            bfs.push(b);
        }
    }

    // The maximum of two 1/8-Lipschitz functions remains 1/8-Lipschitz.
    // Clamping and the fixed water value preserve that bound as well.
    for (int i = 0; i < N; i++) if (GRID_CENTER[i]) {
        const double lower = GRID_IZ[i] >= 0
            ? Z_WATER - GRID_IZ[i] * ROAD_GRADE_LIMIT : 45.0;
        GRID_Z[i] = std::max(GRID_Z[i], lower);
        GRID_Z[i] = clampd(GRID_Z[i], 45.0, (double)Z_WATER);
        if (!std::isfinite(GRID_Z[i])) {
            fprintf(stderr, "grid roads: non-finite profile at %d\n", i);
            exit(1);
        }
        if (GRID_FIXED[i]) GRID_Z[i] = Z_WATER;
    }
    ROAD_CONTINUOUS_MAX_STEP = grid_continuous_max_step();
}

static void grid_measure_integer_grade() {
    ROAD_GRADE_VIOLATIONS = 0; ROAD_MAX_DELTA8 = 0;
    ROAD_FLOOD_GRADE_VIOLATIONS = 0; ROAD_FLOOD_MAX_DELTA8 = 0;
    for (size_t l = 0; l < GRID_LINES.size(); l++)
        for (size_t r = 0; r < GRID_LINES[l].runs.size(); r++) {
            const std::vector<int> &pts = GRID_LINES[l].runs[r];
            for (size_t a = 0; a < pts.size(); a++) {
                const size_t end = std::min(pts.size(), a + 9);
                for (size_t b = a + 1; b < end; b++) {
                    const int ia = pts[a], ib = pts[b];
                    const int delta = abs(GRID_IZ[ib] - GRID_IZ[ia]);
                    ROAD_MAX_DELTA8 = std::max(ROAD_MAX_DELTA8, delta);
                    if (delta > 1) ROAD_GRADE_VIOLATIONS++;
                    const bool flooded = ROAD_BASE_WATER[ia] || ROAD_BASE_WATER[ib]
                                      || DIST_WATER[ia] < GRID_FLOOD_RAMP
                                      || DIST_WATER[ib] < GRID_FLOOD_RAMP;
                    if (flooded) {
                        ROAD_FLOOD_MAX_DELTA8 = std::max(ROAD_FLOOD_MAX_DELTA8, delta);
                        if (delta > 1) ROAD_FLOOD_GRADE_VIOLATIONS++;
                    }
                }
            }
        }
    ROAD_MAX_GRADE = ROAD_MAX_DELTA8 / 8.0;
    ROAD_FLOOD_MAX_GRADE = ROAD_FLOOD_MAX_DELTA8 / 8.0;
}

static void grid_quantize_profiles() {
    const int N = VSID * VSID;
    for (int i = 0; i < N; i++) if (GRID_CENTER[i])
        GRID_IZ[i] = road_iclamp((int)floor(GRID_Z[i] + 0.5), 45, Z_WATER);
    grid_measure_integer_grade();
    if (ROAD_GRADE_VIOLATIONS == 0) return;
    ROAD_INTEGER_FALLBACK = 1;
    for (int iteration = 0; iteration < 500 && ROAD_GRADE_VIOLATIONS > 0; iteration++) {
        for (size_t l = 0; l < GRID_LINES.size(); l++)
            for (size_t r = 0; r < GRID_LINES[l].runs.size(); r++) {
                const std::vector<int> &pts = GRID_LINES[l].runs[r];
                for (size_t a = 0; a < pts.size(); a++) {
                    const size_t end = std::min(pts.size(), a + 9);
                    for (size_t b = a + 1; b < end; b++) {
                        const int ia = pts[a], ib = pts[b];
                        const int diff = GRID_IZ[ib] - GRID_IZ[ia];
                        if (abs(diff) <= 1) continue;
                        const bool fa = GRID_FIXED[ia] != 0, fb = GRID_FIXED[ib] != 0;
                        if (fa && fb) continue;
                        const int direction = diff > 0 ? 1 : -1;
                        const int excess = abs(diff) - 1;
                        if (!fa && !fb) {
                            GRID_IZ[ia] += direction * ((excess + 1) / 2);
                            GRID_IZ[ib] -= direction * (excess / 2);
                        } else if (!fa) GRID_IZ[ia] += direction * excess;
                        else if (!fb) GRID_IZ[ib] -= direction * excess;
                        GRID_IZ[ia] = road_iclamp(GRID_IZ[ia], 45, Z_WATER);
                        GRID_IZ[ib] = road_iclamp(GRID_IZ[ib], 45, Z_WATER);
                    }
                }
            }
        grid_measure_integer_grade();
    }
}

static Col grid_asphalt_color(int i, double d) {
    Col c = d <= ROAD_DARK_RADIUS ? col3(46, 44, 36) : col3(79, 76, 67);
    if (ROAD_BASE_WATER[i]) return c;
    const double shore = 1.0 - smoothstep(((double)DIST_WATER[i] - GRID_FLOOD_COLOR_START)
                                         / (GRID_FLOOD_COLOR_END - GRID_FLOOD_COLOR_START));
    const double urban = chernobyl_flood_at(i, false);
    const double flood = clampd(std::max(shore, urban) * 0.85, 0.0, 0.85);
    return mixc(c, col3(59, 64, 50), flood);
}

static Col grid_water_road_color(int i, Col asphalt) {
    const double fade = smoothstep(((double)GRID_DIST_LAND[i] - GRID_WATER_FADE_START)
                                  / (GRID_WATER_FADE_END - GRID_WATER_FADE_START));
    const Col flooded = mixc(asphalt, col3(59, 64, 50), 0.60);
    const unsigned packed = ROAD_BASE_TOP[i];
    const Col water = col3((packed >> 16) & 255, (packed >> 8) & 255, packed & 255);
    return mixc(flooded, water, fade);
}

static void grid_color_and_stamp() {
    const int N = VSID * VSID;
    // One pass computes the 42-block color field and the nearest centerline
    // sample for the 14-block carriageway. There are deliberately no height pads.
    for (size_t l = 0; l < GRID_LINES.size(); l++)
        for (size_t r = 0; r < GRID_LINES[l].runs.size(); r++) {
            const std::vector<int> &pts = GRID_LINES[l].runs[r];
            for (size_t n = 0; n < pts.size(); n++) {
                const int c = pts[n], cx = c % VSID, cy = c / VSID;
                for (int dy = -(int)ROAD_COLOR_END; dy <= (int)ROAD_COLOR_END; dy++) {
                    for (int dx = -(int)ROAD_COLOR_END; dx <= (int)ROAD_COLOR_END; dx++) {
                        const int x = cx + dx, y = cy + dy;
                        if (x < 0 || y < 0 || x >= VSID || y >= VSID) continue;
                        const double d = hypot((double)dx, (double)dy);
                        if (d > ROAD_COLOR_END) continue;
                        const int j = y * VSID + x;
                        if (d < GRID_COLOR_D[j]) GRID_COLOR_D[j] = (float)d;
                        if (d > ROAD_RADIUS || d >= ROAD_D[j] || x < 1 || y < 1 ||
                            x >= VSID - 1 || y >= VSID - 1 || LAYOUT_MOUNTAIN[j] || LAYOUT_PLATEAU[j]) continue;
                        ROAD_D[j] = (float)d;
                        GRID_NEAREST[j] = c;
                    }
                }
            }
        }

    ROAD_COLOR_FULL = ROAD_COLOR_BLEND = 0;
    for (int j = 0; j < N; j++) {
        const double d = GRID_COLOR_D[j];
        if (ROAD_BASE_WATER[j] || d > ROAD_COLOR_END) continue;
        const int x = j % VSID, y = j / VSID;
        const unsigned packed = BASE_TOP[j];
        const Col local = col3((packed >> 16) & 255, (packed >> 8) & 255, packed & 255);
        const double tint = fbm(x / 27.0, y / 27.0, 71.3, 3) * 5.0
                          + noise3d(x / 11.0, y / 11.0, 72.4, 255) * 3.0;
        const Col dust = col3(79.0 + tint, 76.0 + tint * 0.90, 67.0 + tint * 0.75);
        const double blend = d <= ROAD_COLOR_START ? 0.0
                            : smoothstep((d - ROAD_COLOR_START) / ROAD_COLOR_GRADIENT);
        BASE_TOP[j] = road_color(mixc(local, dust, 0.82 * (1.0 - blend)));
        if (d <= ROAD_COLOR_START) ROAD_COLOR_FULL++; else ROAD_COLOR_BLEND++;
    }
    color_surface();
    for (int j = 0; j < N; j++) ROAD_BASE_TOP[j] = TOP[j];

    for (int j = 0; j < N; j++) {
        const int c = GRID_NEAREST[j];
        if (c < 0) continue;
        const int ground = ROAD_BASE_H[j];
        const int rz = road_iclamp(GRID_IZ[c], 45, Z_WATER);
        int surfaceZ = rz;
        int kind = 1;
        if (ROAD_BASE_WATER[j]) { kind = 5; surfaceZ = Z_WATER; }
        else {
            const int fill = ground - surfaceZ;
            const int cut = surfaceZ - ground;
            if (fill > 4) kind = 4;
            else if (cut >= ROAD_TUNNEL_CLEARANCE + 1) kind = 3;
        }
        ROAD[j] = (unsigned char)kind;
        ROAD_Z[j] = surfaceZ;
        ROAD_PROFILE_Z[j] = rz;
        H[j] = ground;
        TOP[j] = ROAD_BASE_TOP[j];
        WATER[j] = ROAD_BASE_WATER[j];
        BIOME[j] = ROAD_BASE_BIOME[j];
        road_clear_overlay(j);
        const Col asphalt = grid_asphalt_color(j, ROAD_D[j]);
        if (kind == 1 || kind == 4) {
            H[j] = surfaceZ;
            TOP[j] = road_color(asphalt);
        } else if (kind == 3) {
            RoadOverlay &ov = road_overlay_for(j);
            ov.roadZ = surfaceZ; ov.roadColor = road_color(asphalt); ov.groundColor = ROAD_BASE_TOP[j];
            const int z0 = std::max(0, surfaceZ - ROAD_TUNNEL_CLEARANCE);
            const int z1 = surfaceZ - 1;
            if (z1 >= z0) {
                RoadInterval air = { z0, z1, 0 };
                ov.cut.push_back(air);
            }
        } else if (kind == 5) {
            H[j] = Z_WATER;
            WATER[j] = 1;
            BIOME[j] = BIOME_WATER;
            TOP[j] = road_color(grid_water_road_color(j, asphalt));
        }
    }
}

static void grid_finalize() {
    const int N = VSID * VSID;
    ROAD_TOTAL = 0; ROAD_MAX_ALT = 0; ROAD_FLOODED_LAND = 0;
    ROAD_DEEP_WATER_COLOR_ERRORS = 0; ROAD_PROTECTED_ERRORS = 0; ROAD_PLATEAU_ERRORS = 0;
    ROAD_TUNNEL_CLEARANCE_ERRORS = 0;
    for (int k = 0; k < 6; k++) ROAD_COUNTS[k] = 0;
    for (int z = 0; z < 4; z++) {
        ROAD_PLOT_COUNT[z] = 0; ROAD_PLOT_MIN[z] = 256; ROAD_PLOT_MAX[z] = 0; ROAD_PLOT_STEP[z] = 0;
    }
    for (int i = 0; i < N; i++) {
        if (ROAD[i] && (LAYOUT_MOUNTAIN[i] || LAYOUT_PLATEAU[i])) ROAD_PROTECTED_ERRORS++;
        if (LAYOUT_PLATEAU[i] && !ROAD_BASE_WATER[i] && H[i] != 50) ROAD_PLATEAU_ERRORS++;
        const int zone = CHERNOBYL_CORE[i];
        if (zone && !ROAD[i] && !ROAD_BASE_WATER[i]) {
            ROAD_PLOT_COUNT[zone]++;
            ROAD_PLOT_MIN[zone] = std::min(ROAD_PLOT_MIN[zone], H[i]);
            ROAD_PLOT_MAX[zone] = std::max(ROAD_PLOT_MAX[zone], H[i]);
            const int x = i % VSID, y = i / VSID;
            if (x + 1 < VSID && CHERNOBYL_CORE[i + 1] == zone && !ROAD[i + 1])
                ROAD_PLOT_STEP[zone] = std::max(ROAD_PLOT_STEP[zone], abs(H[i] - H[i + 1]));
            if (y + 1 < VSID && CHERNOBYL_CORE[i + VSID] == zone && !ROAD[i + VSID])
                ROAD_PLOT_STEP[zone] = std::max(ROAD_PLOT_STEP[zone], abs(H[i] - H[i + VSID]));
        }
        if (!ROAD[i]) continue;
        const int kind = ROAD[i];
        ROAD_TOTAL++;
        ROAD_COUNTS[kind]++;
        ROAD_MAX_ALT = std::max(ROAD_MAX_ALT, 255 - ROAD_Z[i]);
        if (!ROAD_BASE_WATER[i] && DIST_WATER[i] < GRID_FLOOD_RAMP) ROAD_FLOODED_LAND++;
        if (kind == 5 && GRID_DIST_LAND[i] >= GRID_WATER_FADE_END && TOP[i] != ROAD_BASE_TOP[i])
            ROAD_DEEP_WATER_COLOR_ERRORS++;
        if (kind == 3 && ROAD_BASE_H[i] > ROAD_Z[i] - ROAD_TUNNEL_CLEARANCE - 1)
            ROAD_TUNNEL_CLEARANCE_ERRORS++;
        if (ROAD_OVID[i]) {
            ROAD_SPECIAL[i] = 1;
            if (i % VSID > 0) ROAD_SPECIAL[i - 1] = 1;
            if (i % VSID < VSID - 1) ROAD_SPECIAL[i + 1] = 1;
            if (i >= VSID) ROAD_SPECIAL[i - VSID] = 1;
            if (i + VSID < N) ROAD_SPECIAL[i + VSID] = 1;
        }
    }

    std::vector<unsigned char> seen(N, 0);
    std::vector<int> queue;
    ROAD_COMPONENTS = 0; ROAD_CONNECTED = 0;
    for (int start = 0; start < N; start++) {
        if (!ROAD[start] || seen[start]) continue;
        ROAD_COMPONENTS++;
        queue.clear(); queue.push_back(start); seen[start] = 1;
        for (size_t q = 0; q < queue.size(); q++) {
            const int i = queue[q], x = i % VSID, y = i / VSID;
            const int nb[4] = { x > 0 ? i - 1 : -1, x < VSID - 1 ? i + 1 : -1,
                                y > 0 ? i - VSID : -1, y < VSID - 1 ? i + VSID : -1 };
            for (int k = 0; k < 4; k++) {
                const int j = nb[k];
                if (j >= 0 && ROAD[j] && !seen[j]) { seen[j] = 1; queue.push_back(j); }
            }
        }
        ROAD_CONNECTED = std::max(ROAD_CONNECTED, (int)queue.size());
    }
}

static void roads_generate() {
    const int N = VSID * VSID;
    ROAD = (unsigned char *)calloc(N, 1);
    ROAD_Z = (int *)calloc(N, sizeof(int));
    ROAD_PROFILE_Z = (int *)calloc(N, sizeof(int));
    ROAD_D = (float *)malloc(sizeof(float) * N);
    ROAD_OVID = (int *)calloc(N, sizeof(int));
    ROAD_SPECIAL = (unsigned char *)calloc(N, 1);
    ROAD_BASE_H = (int *)malloc(sizeof(int) * N);
    ROAD_BASE_TOP = (unsigned *)malloc(sizeof(unsigned) * N);
    ROAD_BASE_WATER = (unsigned char *)malloc(N);
    ROAD_BASE_BIOME = (unsigned char *)malloc(N);
    GRID_CENTER = (unsigned char *)calloc(N, 1);
    GRID_FIXED = (unsigned char *)calloc(N, 1);
    GRID_DEGREE = (unsigned char *)calloc(N, 1);
    GRID_NB = (int *)calloc((size_t)N * 4, sizeof(int));
    GRID_Z = (double *)malloc(sizeof(double) * N);
    GRID_DESIRED = (double *)malloc(sizeof(double) * N);
    GRID_IZ = (int *)calloc(N, sizeof(int));
    GRID_NEAREST = (int *)malloc(sizeof(int) * N);
    GRID_COLOR_D = (float *)malloc(sizeof(float) * N);
    GRID_DIST_LAND = (float *)malloc(sizeof(float) * N);
    if (!ROAD || !ROAD_Z || !ROAD_PROFILE_Z || !ROAD_D || !ROAD_OVID || !ROAD_SPECIAL ||
        !ROAD_BASE_H || !ROAD_BASE_TOP || !ROAD_BASE_WATER || !ROAD_BASE_BIOME ||
        !GRID_CENTER || !GRID_FIXED || !GRID_DEGREE || !GRID_NB || !GRID_Z || !GRID_DESIRED || !GRID_IZ ||
        !GRID_NEAREST || !GRID_COLOR_D || !GRID_DIST_LAND) {
        fprintf(stderr, "grid roads: out of memory\n"); exit(1);
    }
    for (int i = 0; i < N; i++) {
        ROAD_D[i] = GRID_COLOR_D[i] = 1e30F;
        GRID_NEAREST[i] = -1;
        ROAD_BASE_H[i] = H[i]; ROAD_BASE_TOP[i] = TOP[i];
        ROAD_BASE_WATER[i] = WATER[i]; ROAD_BASE_BIOME[i] = BIOME[i];
    }
    unsigned char *land = (unsigned char *)malloc(N);
    if (!land) { fprintf(stderr, "grid roads: out of memory\n"); exit(1); }
    for (int i = 0; i < N; i++) land[i] = ROAD_BASE_WATER[i] ? 0 : 1;
    layout_distance(land, GRID_DIST_LAND);
    free(land);

    grid_build_lines();
    grid_solve_profiles();
    grid_quantize_profiles();
    grid_color_and_stamp();
    grid_finalize();

    free(GRID_Z); GRID_Z = NULL; free(GRID_DESIRED); GRID_DESIRED = NULL;
    free(GRID_IZ); GRID_IZ = NULL; free(GRID_CENTER); GRID_CENTER = NULL;
    free(GRID_FIXED); GRID_FIXED = NULL; free(GRID_DEGREE); GRID_DEGREE = NULL;
    free(GRID_NB); GRID_NB = NULL;
    free(GRID_NEAREST); GRID_NEAREST = NULL; free(GRID_COLOR_D); GRID_COLOR_D = NULL;
    free(GRID_DIST_LAND); GRID_DIST_LAND = NULL; free(ROAD_D); ROAD_D = NULL;
    free(ROAD_PROFILE_Z); ROAD_PROFILE_Z = NULL;
    free(ROAD_BASE_H); ROAD_BASE_H = NULL; free(ROAD_BASE_TOP); ROAD_BASE_TOP = NULL;
    free(ROAD_BASE_WATER); ROAD_BASE_WATER = NULL; free(ROAD_BASE_BIOME); ROAD_BASE_BIOME = NULL;
    GRID_LINES.clear();
    printf("grid roads: %d lines, %d intersections, %d columns, max rise/8=%d, violations=%d, flooded violations=%d\n",
           GRID_LINE_COUNT * 2, ROAD_INTERSECTIONS, ROAD_TOTAL, ROAD_MAX_DELTA8,
           ROAD_GRADE_VIOLATIONS, ROAD_FLOOD_GRADE_VIOLATIONS);
}

static void roads_write_debug(const char *path) {
    const int P = 512, S = VSID / P;
    std::vector<unsigned char> rgb(P * P * 3);
    const unsigned char colors[6][3] = {
        { 0, 0, 0 }, { 235, 190, 55 }, { 55, 205, 235 },
        { 235, 75, 55 }, { 235, 145, 55 }, { 40, 110, 95 }
    };
    for (int y = 0; y < P; y++) {
        for (int x = 0; x < P; x++) {
            const int center = (y * S) * VSID + x * S;
            unsigned bg = TOP[center];
            int best = 0;
            for (int yy = 0; yy < S; yy++)
                for (int xx = 0; xx < S; xx++) {
                    const int kind = ROAD[(y * S + yy) * VSID + x * S + xx];
                    if (kind > best) best = kind;
                }
            const int o = (y * P + x) * 3;
            if (best) {
                rgb[o] = colors[best][0]; rgb[o + 1] = colors[best][1]; rgb[o + 2] = colors[best][2];
            } else {
                rgb[o] = (unsigned char)(((bg >> 16) & 255) * 0.55);
                rgb[o + 1] = (unsigned char)(((bg >> 8) & 255) * 0.55);
                rgb[o + 2] = (unsigned char)((bg & 255) * 0.55);
            }
        }
    }
    write_png(path, P, P, rgb.data());
}

static void roads_report(FILE *f) {
    fprintf(f, "roads: orthogonal coarse grid, %d lines (%d vertical + %d horizontal), spacing=%d, offset=%d; drawn polylines used=0\n",
            GRID_LINE_COUNT * 2, GRID_LINE_COUNT, GRID_LINE_COUNT, GRID_SPACING, GRID_OFFSET);
    fprintf(f, "grid intersections=%d; shared-height conflicts=%d; non-orthogonal centerline edges=0; height pads=0\n",
            ROAD_INTERSECTIONS, ROAD_NODE_CONSTRAINT_ERRORS);
    fprintf(f, "road columns: ground=%d viaduct=0 tunnel=%d embankment=%d flooded-water=%d total=%d\n",
            ROAD_COUNTS[1], ROAD_COUNTS[3], ROAD_COUNTS[4], ROAD_COUNTS[5], ROAD_TOTAL);
    fprintf(f, "road width: %.1f blocks; center recess=%d; max road altitude=%d\n",
            2.0 * ROAD_RADIUS, ROAD_CENTER_DROP, ROAD_MAX_ALT);
    fprintf(f, "roadside color: dusty #4F4C43, distances %.0f..%.0f; full/blend columns=%d/%d\n",
            ROAD_COLOR_START, ROAD_COLOR_END, ROAD_COLOR_FULL, ROAD_COLOR_BLEND);
    fprintf(f, "profile solver: multi-source Lipschitz envelopes (Dijkstra+BFS), continuous max step=%.9f; integer fallback=%d\n",
            ROAD_CONTINUOUS_MAX_STEP, ROAD_INTEGER_FALLBACK);
    fprintf(f, "road max rise per 8 blocks=%d (limit 1), pair violations=%d, reported grade=%.6f\n",
            ROAD_MAX_DELTA8, ROAD_GRADE_VIOLATIONS, ROAD_MAX_GRADE);
    fprintf(f, "flooded approaches: land ramp columns=%d, submerged water columns=%d, max rise/8=%d, violations=%d, grade=%.6f\n",
            ROAD_FLOODED_LAND, ROAD_COUNTS[5], ROAD_FLOOD_MAX_DELTA8,
            ROAD_FLOOD_GRADE_VIOLATIONS, ROAD_FLOOD_MAX_GRADE);
    fprintf(f, "deep-water exact-color errors=%d; tunnel clearance=%d, errors=%d\n",
            ROAD_DEEP_WATER_COLOR_ERRORS, ROAD_TUNNEL_CLEARANCE, ROAD_TUNNEL_CLEARANCE_ERRORS);
    fprintf(f, "protected relief road columns/errors=%d; plateau flatness errors=%d\n",
            ROAD_PROTECTED_ERRORS, ROAD_PLATEAU_ERRORS);
    for (int z = CHERNOBYL_ZONE_URBAN; z <= CHERNOBYL_ZONE_FREIGHT; z++)
        fprintf(f, "building plots %-10s: columns=%d, z=%d..%d, max adjacent step=%d (roads excluded, no pads)\n",
                CHERNOBYL_ZONE_NAMES[z], ROAD_PLOT_COUNT[z], ROAD_PLOT_MIN[z], ROAD_PLOT_MAX[z], ROAD_PLOT_STEP[z]);
    fprintf(f, "road connectivity: largest component=%d/%d columns (%.2f%%), components=%d\n",
            ROAD_CONNECTED, ROAD_TOTAL, ROAD_TOTAL ? 100.0 * ROAD_CONNECTED / ROAD_TOTAL : 0.0,
            ROAD_COMPONENTS);
}
