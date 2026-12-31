#pragma once
// Orthogonalized drawn roads for mapgen.cpp. Included after the PNG writer
// and before the VXL writer. All 56 source links keep their 46 shared nodes;
// a 64-block routing grid allows terrain-aware deviations. Flooded approaches
// descend at most one block per eight blocks; water stays at z=255 and fades
// into the validated water color. No fixed-height bridges, smoothing or pads.
// Each road-enclosed land component is a fixed-height plateau. Roads are
// open cuts below the adjacent plateaus; cliffs at zone boundaries are
// intentional. Tunnel roofs and water columns are never terraced.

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
#define ROAD_CENTER_DROP 1              // shoulder terrain is one block above the road
#define ROAD_TERRACE_RADIUS ROAD_COLOR_END // flat road-delimited terrain shelf
#define ROAD_TUNNEL_CLEARANCE 9         // minimum free height above a cut road
#define GRID_SPACING 64
#define GRID_OFFSET 32
#define GRID_SIDE 32
#define GRID_BEND_PENALTY 18.0
#define GRID_OCCUPANCY_PENALTY 160.0
#define GRID_WATER_PENALTY 500.0
#define GRID_DEVIATION_FREE 48.0
#define GRID_DEVIATION_SOFT 192.0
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
static unsigned char *ROAD_TERRACE = NULL; // intentional road-delimited terrain shelf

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
    int sourceEdge;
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
static int *GRID_TERRACE_NEAREST = NULL; // nearest center for the terrain shelf
static float *GRID_COLOR_D = NULL;
static float *GRID_DIST_LAND = NULL;
static int GRID_OCCUPANCY[GRID_SIDE * GRID_SIDE];
static unsigned char GRID_NODE_COARSE[GRID_SIDE * GRID_SIDE];
static int GRID_NODE_CELL[LAYOUT_NODE_COUNT];
static int GRID_NODE_MAP[LAYOUT_NODE_COUNT];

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
static int ROAD_RELIEF_COLUMNS = 0, ROAD_MAX_DEVIATION = 0;
static int ROAD_BENDS = 0, ROAD_SHARED_CELLS = 0, ROAD_ROUTING_ERRORS = 0;
static int ROAD_FLOODED_LAND = 0, ROAD_DEEP_WATER_COLOR_ERRORS = 0;
static int ROAD_COLOR_FULL = 0, ROAD_COLOR_BLEND = 0;
static int ROAD_MAX_ALT = 0;
static int ROAD_SOURCE_EDGES = 0;
static int ROAD_TERRACE_COLUMNS = 0, ROAD_TERRACE_CHANGED = 0;
static int ROAD_TERRACE_ROAD_COLUMNS = 0, ROAD_TERRACE_PROTECTED = 0;
static int ROAD_TERRACE_DELTA_MIN = 0, ROAD_TERRACE_DELTA_MAX = 0;
static int ROAD_SHOULDER_PAIRS = 0, ROAD_SHOULDER_ERRORS = 0;
static int ROAD_RECESS_MIN = 0, ROAD_RECESS_MAX = 0;
static int ROAD_PLOT_COUNT[CHERNOBYL_ZONE_COUNT] = { 0 };
static int ROAD_PLOT_MIN[CHERNOBYL_ZONE_COUNT] = { 0 };
static int ROAD_PLOT_MAX[CHERNOBYL_ZONE_COUNT] = { 0 };
static int ROAD_PLOT_STEP[CHERNOBYL_ZONE_COUNT] = { 0 };
static int ROAD_PROFILE_DELTA_COUNT[CHERNOBYL_ZONE_COUNT] = { 0 };
static double ROAD_PROFILE_DELTA_SUM[CHERNOBYL_ZONE_COUNT] = { 0 };
static double ROAD_PROFILE_DELTA_MAX[CHERNOBYL_ZONE_COUNT] = { 0 };

static double grid_desired_height(int i) {
    if (ROAD_BASE_WATER[i]) return Z_WATER;
    const double d = DIST_WATER[i];
    if (d < GRID_FLOOD_RAMP)
        return clampd(Z_WATER - ceil(d / 8.0), 45.0, (double)Z_LAND_MAX);
    return clampd((double)ROAD_BASE_H[i], 45.0, (double)Z_LAND_MAX);
}

static int grid_snap_coordinate(double v) {
    int k = (int)floor((v - GRID_OFFSET) / GRID_SPACING + 0.5);
    k = road_iclamp(k, 0, GRID_SIDE - 1);
    return GRID_OFFSET + k * GRID_SPACING;
}

static int grid_coarse_index(int x, int y) {
    return ((y - GRID_OFFSET) / GRID_SPACING) * GRID_SIDE
         + (x - GRID_OFFSET) / GRID_SPACING;
}

static void grid_coarse_xy(int g, int &x, int &y) {
    x = GRID_OFFSET + (g % GRID_SIDE) * GRID_SPACING;
    y = GRID_OFFSET + (g / GRID_SIDE) * GRID_SPACING;
}

static double grid_point_segment_distance(double px, double py,
        double ax, double ay, double bx, double by) {
    const double dx = bx - ax, dy = by - ay;
    const double denom = dx * dx + dy * dy;
    if (denom <= 1e-9) return hypot(px - ax, py - ay);
    const double u = clampd(((px - ax) * dx + (py - ay) * dy) / denom, 0.0, 1.0);
    return hypot(px - (ax + u * dx), py - (ay + u * dy));
}

static double grid_original_distance(const LayoutEdge &edge, double x, double y) {
    double best = 1e30;
    for (unsigned int k = 0; k + 1 < edge.count; k++) {
        const short *a = LAYOUT_ROAD_POINTS[edge.offset + k];
        const short *b = LAYOUT_ROAD_POINTS[edge.offset + k + 1];
        best = std::min(best, grid_point_segment_distance(x, y, a[0], a[1], b[0], b[1]));
    }
    return best;
}

static bool grid_edge_allows_water(const LayoutEdge &edge) {
    if (edge.bridge) return true;
    for (unsigned int k = 0; k + 1 < edge.count; k++) {
        const short *a = LAYOUT_ROAD_POINTS[edge.offset + k];
        const short *b = LAYOUT_ROAD_POINTS[edge.offset + k + 1];
        const double length = hypot((double)(b[0] - a[0]), (double)(b[1] - a[1]));
        const int steps = std::max(1, (int)ceil(length / 8.0));
        for (int s = 0; s <= steps; s++) {
            const double t = (double)s / steps;
            const int x = road_iclamp((int)floor(a[0] + (b[0] - a[0]) * t + 0.5), 0, VSID - 1);
            const int y = road_iclamp((int)floor(a[1] + (b[1] - a[1]) * t + 0.5), 0, VSID - 1);
            if (ROAD_BASE_WATER[y * VSID + x]) return true;
        }
    }
    return false;
}

// Dijkstra on a 32x32 coarse grid. The fifth state is the initial direction.
// Cost keeps the original corridor, favors gentle terrain and penalizes bends,
// new water crossings and unplanned crossings of already routed edges.
static std::vector<int> grid_route_edge(const LayoutEdge &edge) {
    const int start = GRID_NODE_CELL[edge.a], goal = GRID_NODE_CELL[edge.b];
    const bool allowsWater = grid_edge_allows_water(edge);
    const int stateCount = GRID_SIDE * GRID_SIDE * 5;
    const double infinity = std::numeric_limits<double>::infinity();
    std::vector<double> dist(stateCount, infinity);
    std::vector<int> previous(stateCount, -1);
    std::vector<unsigned char> closed(stateCount, 0);
    typedef std::pair<double, int> QueueEntry;
    std::priority_queue<QueueEntry, std::vector<QueueEntry>,
                        std::greater<QueueEntry> > queue;
    const int startState = start * 5 + 4;
    dist[startState] = 0.0;
    queue.push(QueueEntry(0.0, startState));
    int goalState = -1;
    const int dx[4] = { 1, -1, 0, 0 }, dy[4] = { 0, 0, 1, -1 };
    while (!queue.empty()) {
        const double cost = queue.top().first;
        const int state = queue.top().second;
        queue.pop();
        if (closed[state]) continue;
        closed[state] = 1;
        const int cell = state / 5, direction = state % 5;
        if (cell == goal) { goalState = state; break; }
        const int gx = cell % GRID_SIDE, gy = cell / GRID_SIDE;
        int x, y; grid_coarse_xy(cell, x, y);
        const int ma = y * VSID + x;
        for (int nd = 0; nd < 4; nd++) {
            const int nx = gx + dx[nd], ny = gy + dy[nd];
            if (nx < 0 || ny < 0 || nx >= GRID_SIDE || ny >= GRID_SIDE) continue;
            const int nb = ny * GRID_SIDE + nx;
            int wx, wy; grid_coarse_xy(nb, wx, wy);
            const int mb = wy * VSID + wx;
            const double deviation = grid_original_distance(edge, wx, wy);
            double step = GRID_SPACING;
            step += std::max(0.0, deviation - GRID_DEVIATION_FREE) * 0.10;
            step += std::max(0.0, deviation - GRID_DEVIATION_SOFT) * 1.0;
            step += abs(ROAD_BASE_H[mb] - ROAD_BASE_H[ma]) * 0.35;
            if (direction != 4 && direction != nd) step += GRID_BEND_PENALTY;
            if (ROAD_BASE_WATER[mb] && !allowsWater && nb != goal) step += GRID_WATER_PENALTY;
            if (GRID_OCCUPANCY[nb] && !GRID_NODE_COARSE[nb]) step += GRID_OCCUPANCY_PENALTY;
            const int ns = nb * 5 + nd;
            const double candidate = cost + step;
            if (candidate < dist[ns]) {
                dist[ns] = candidate;
                previous[ns] = state;
                queue.push(QueueEntry(candidate, ns));
            }
        }
    }
    if (goalState < 0) {
        fprintf(stderr, "grid roads: no orthogonal route for edge %d..%d\n", edge.a, edge.b);
        exit(1);
    }
    std::vector<int> path;
    for (int state = goalState; state >= 0; state = previous[state]) path.push_back(state / 5);
    std::reverse(path.begin(), path.end());
    return path;
}

static void grid_add_adjacency(int a, int b) {
    if (a == b) return;
    for (int slot = 0; slot < GRID_DEGREE[a]; slot++)
        if (GRID_NB[a * 4 + slot] == b) return;
    const int da = GRID_DEGREE[a]++, db = GRID_DEGREE[b]++;
    if (da >= 4 || db >= 4) {
        fprintf(stderr, "grid roads: adjacency overflow at %d..%d\n", a, b);
        exit(1);
    }
    GRID_NB[a * 4 + da] = b;
    GRID_NB[b * 4 + db] = a;
}

static void grid_build_lines() {
    ROAD_SOURCE_EDGES = LAYOUT_EDGE_COUNT;
    GRID_LINES.clear();
    memset(GRID_OCCUPANCY, 0, sizeof(GRID_OCCUPANCY));
    memset(GRID_NODE_COARSE, 0, sizeof(GRID_NODE_COARSE));
    ROAD_MAX_DEVIATION = 0; ROAD_BENDS = 0; ROAD_SHARED_CELLS = 0; ROAD_ROUTING_ERRORS = 0;
    for (int n = 0; n < LAYOUT_NODE_COUNT; n++) {
        const int x = grid_snap_coordinate(LAYOUT_NODES[n].x);
        const int y = grid_snap_coordinate(LAYOUT_NODES[n].y);
        GRID_NODE_CELL[n] = grid_coarse_index(x, y);
        GRID_NODE_MAP[n] = y * VSID + x;
        GRID_NODE_COARSE[GRID_NODE_CELL[n]] = 1;
        for (int m = 0; m < n; m++) if (GRID_NODE_MAP[m] == GRID_NODE_MAP[n]) {
            fprintf(stderr, "grid roads: snapped nodes %d and %d collapse\n", m, n);
            exit(1);
        }
    }
    for (int k = 0; k < LAYOUT_EDGE_COUNT; k++) {
        const LayoutEdge &edge = LAYOUT_EDGES[k];
        const std::vector<int> path = grid_route_edge(edge);
        for (size_t n = 0; n < path.size(); n++) {
            int x, y; grid_coarse_xy(path[n], x, y);
            ROAD_MAX_DEVIATION = std::max(ROAD_MAX_DEVIATION,
                (int)ceil(grid_original_distance(edge, x, y)));
            if (GRID_OCCUPANCY[path[n]] && !GRID_NODE_COARSE[path[n]]) ROAD_SHARED_CELLS++;
            GRID_OCCUPANCY[path[n]]++;
        }
        for (size_t n = 2; n < path.size(); n++) {
            int ax, ay, bx, by, cx, cy;
            grid_coarse_xy(path[n - 2], ax, ay); grid_coarse_xy(path[n - 1], bx, by);
            grid_coarse_xy(path[n], cx, cy);
            if (bx - ax != cx - bx || by - ay != cy - by) ROAD_BENDS++;
        }
        std::vector<int> run;
        int x, y; grid_coarse_xy(path[0], x, y);
        run.push_back(y * VSID + x);
        for (size_t n = 1; n < path.size(); n++) {
            int bx, by; grid_coarse_xy(path[n], bx, by);
            if (x != bx && y != by) ROAD_ROUTING_ERRORS++;
            const int sx = bx > x ? 1 : (bx < x ? -1 : 0);
            const int sy = by > y ? 1 : (by < y ? -1 : 0);
            while (x != bx || y != by) {
                x += sx; y += sy;
                run.push_back(y * VSID + x);
            }
        }
        if (run.front() != GRID_NODE_MAP[edge.a] || run.back() != GRID_NODE_MAP[edge.b])
            ROAD_ROUTING_ERRORS++;
        GridLine line;
        line.sourceEdge = k;
        line.runs.push_back(run);
        for (size_t n = 0; n < run.size(); n++) {
            const int i = run[n];
            if (!GRID_CENTER[i]) {
                GRID_CENTER[i] = 1;
                GRID_DESIRED[i] = grid_desired_height(i);
                GRID_Z[i] = GRID_DESIRED[i];
                GRID_FIXED[i] = ROAD_BASE_WATER[i] ? 1 : 0;
                if (GRID_FIXED[i]) GRID_Z[i] = Z_WATER;
            }
            if (n) grid_add_adjacency(run[n - 1], i);
        }
        GRID_LINES.push_back(line);
    }
    if (ROAD_ROUTING_ERRORS) {
        fprintf(stderr, "grid roads: %d non-orthogonal/routing errors\n", ROAD_ROUTING_ERRORS);
        exit(1);
    }
    ROAD_INTERSECTIONS = 0;
    const int N = VSID * VSID;
    for (int i = 0; i < N; i++) if (GRID_DEGREE[i] >= 3) ROAD_INTERSECTIONS++;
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
    for (int i = 0; i < N; i++) if (GRID_CENTER[i]) {
        const int upper = GRID_FIXED[i] ? Z_WATER : Z_LAND_MAX;
        GRID_IZ[i] = road_iclamp((int)floor(GRID_Z[i] + 0.5), 45, upper);
    }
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
                        GRID_IZ[ia] = road_iclamp(GRID_IZ[ia], 45, fa ? Z_WATER : Z_LAND_MAX);
                        GRID_IZ[ib] = road_iclamp(GRID_IZ[ib], 45, fb ? Z_WATER : Z_LAND_MAX);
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

// Geometry, road-delimited plateaus and full-carriageway profile solving.
// The routing graph above is unchanged. Every enclosed land component gets
// one fixed height; roads are open cuts below the adjacent terrain, never
// embankments. Cliffs between different plateau heights are intentional.

static int *GRID_PLATEAU_ID = NULL;      // component id, -1 on roads/water
static int *GRID_ROAD_INDEX = NULL;      // compact full-carriageway node index
static int *GRID_REQUIRED_Z = NULL;      // minimum road z from nearby land
static int *GRID_ROAD_IZ = NULL;         // final integer z per road node
static std::vector<int> GRID_ROAD_NODES;
static std::vector<int> GRID_PLATEAU_TARGET;
static std::vector<int> GRID_PLATEAU_SIZE;
static std::vector<unsigned char> GRID_PLATEAU_EXTERIOR;
static int GRID_PLATEAU_COUNT = 0;
static int ROAD_PLATEAU_INTERNAL_STEP = 0;
static int ROAD_FULL_MAX_STEP = 0, ROAD_FULL_EDGE_VIOLATIONS = 0;
static int ROAD_LOWER_VIOLATIONS = 0, ROAD_LOWER_CONTINUOUS_VIOLATIONS = 0;
static int ROAD_SHOULDER_ABOVE1 = 0, ROAD_PLATEAU_INTERIOR_COUNT = 0;
static double ROAD_FULL_CONTINUOUS_MAX = 0.0;

// Compute only the distance/nearest-center fields. This is independent of
// heights and must happen before finding the land components.
static void grid_compute_geometry() {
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
                        if (d < GRID_COLOR_D[j]) {
                            GRID_COLOR_D[j] = (float)d;
                            GRID_TERRACE_NEAREST[j] = c;
                        }
                        if (d > ROAD_RADIUS || d >= ROAD_D[j] || x < 1 || y < 1 ||
                            x >= VSID - 1 || y >= VSID - 1) continue;
                        ROAD_D[j] = (float)d;
                        GRID_NEAREST[j] = c;
                    }
                }
            }
        }
}

// Find the actual enclosed regions outside the 14-block carriageway. Any
// component touching the map boundary is exterior and keeps its natural
// terrain. Interior components receive the rounded median of their original
// height, capped at z=253 so a one-block recess remains possible on land.
static void grid_build_plateaus() {
    const int N = VSID * VSID;
    GRID_PLATEAU_ID = (int *)malloc(sizeof(int) * N);
    GRID_ROAD_INDEX = (int *)malloc(sizeof(int) * N);
    if (!GRID_PLATEAU_ID || !GRID_ROAD_INDEX) {
        fprintf(stderr, "grid plateaus: out of memory\n"); exit(1);
    }
    for (int i = 0; i < N; i++) {
        GRID_PLATEAU_ID[i] = -1;
        GRID_ROAD_INDEX[i] = -1;
        ROAD_TERRACE[i] = 0;
    }
    GRID_PLATEAU_TARGET.clear();
    GRID_PLATEAU_SIZE.clear();
    GRID_PLATEAU_EXTERIOR.clear();
    std::vector<int> queue;
    for (int start = 0; start < N; start++) {
        if (GRID_PLATEAU_ID[start] >= 0 || GRID_NEAREST[start] >= 0 || ROAD_BASE_WATER[start]) continue;
        const int id = (int)GRID_PLATEAU_TARGET.size();
        GRID_PLATEAU_TARGET.push_back(-1);
        GRID_PLATEAU_SIZE.push_back(0);
        GRID_PLATEAU_EXTERIOR.push_back(0);
        queue.clear();
        queue.push_back(start);
        GRID_PLATEAU_ID[start] = id;
        bool exterior = false;
        for (size_t q = 0; q < queue.size(); q++) {
            const int i = queue[q], x = i % VSID, y = i / VSID;
            if (x == 0 || y == 0 || x == VSID - 1 || y == VSID - 1) exterior = true;
            const int nb[4] = { x > 0 ? i - 1 : -1, x < VSID - 1 ? i + 1 : -1,
                                y > 0 ? i - VSID : -1, y < VSID - 1 ? i + VSID : -1 };
            for (int k = 0; k < 4; k++) {
                const int j = nb[k];
                if (j < 0 || GRID_PLATEAU_ID[j] >= 0 || GRID_NEAREST[j] >= 0 || ROAD_BASE_WATER[j]) continue;
                GRID_PLATEAU_ID[j] = id;
                queue.push_back(j);
            }
        }
        GRID_PLATEAU_SIZE[id] = (int)queue.size();
        GRID_PLATEAU_EXTERIOR[id] = exterior ? 1 : 0;
        if (exterior) continue;
        int hist[256] = { 0 };
        for (size_t q = 0; q < queue.size(); q++)
            hist[road_iclamp(ROAD_BASE_H[queue[q]], 0, 255)]++;
        const int rankLo = ((int)queue.size() - 1) / 2, rankHi = (int)queue.size() / 2;
        int accumulated = 0, lo = -1, hi = -1;
        for (int z = 0; z < 256; z++) {
            accumulated += hist[z];
            if (lo < 0 && accumulated > rankLo) lo = z;
            if (accumulated > rankHi) { hi = z; break; }
        }
        if (lo < 0 || hi < 0) { lo = hi = 254; }
        const int target = road_iclamp((lo + hi + 1) / 2, 45, 253);
        GRID_PLATEAU_TARGET[id] = target;
        for (size_t q = 0; q < queue.size(); q++) {
            const int i = queue[q];
            H[i] = target;
            ROAD_TERRACE[i] = 1;
        }
    }
    GRID_PLATEAU_COUNT = (int)GRID_PLATEAU_TARGET.size();
    ROAD_PLATEAU_INTERIOR_COUNT = 0;
    for (size_t id = 0; id < GRID_PLATEAU_TARGET.size(); id++)
        if (GRID_PLATEAU_TARGET[id] >= 0) ROAD_PLATEAU_INTERIOR_COUNT++;

    // A land column at z=254 cannot have a one-block road recess while also
    // respecting the land maximum z=254. Raise only the narrow exterior
    // shoulder band by one block in altitude; fixed plateau targets are <=253.
    for (int i = 0; i < N; i++) {
        if (GRID_NEAREST[i] >= 0 || ROAD_BASE_WATER[i]) continue;
        if (GRID_COLOR_D[i] <= ROAD_RADIUS + 8.0 && H[i] >= 254) H[i] = 253;
    }
    color_surface();

    GRID_ROAD_NODES.clear();
    for (int i = 0; i < N; i++) if (GRID_NEAREST[i] >= 0) {
        GRID_ROAD_INDEX[i] = (int)GRID_ROAD_NODES.size();
        GRID_ROAD_NODES.push_back(i);
    }
}

// Dijkstra envelope on the complete road-column graph. Edge length is one
// block and the grade is 1/8. For the lower envelope we solve the nonnegative
// transformed problem V=min(255-lower_j+distance/8), then L=255-V.
static void grid_road_envelope(const std::vector<double> &initial, std::vector<double> &out) {
    const int n = (int)GRID_ROAD_NODES.size();
    const double infinity = std::numeric_limits<double>::infinity();
    typedef std::pair<double, int> QueueEntry;
    std::priority_queue<QueueEntry, std::vector<QueueEntry>, std::greater<QueueEntry> > queue;
    out.assign(n, infinity);
    for (int k = 0; k < n; k++) {
        out[k] = initial[k];
        queue.push(QueueEntry(out[k], k));
    }
    while (!queue.empty()) {
        const double distance = queue.top().first;
        const int a = queue.top().second;
        queue.pop();
        if (distance != out[a]) continue;
        const int i = GRID_ROAD_NODES[a], x = i % VSID, y = i / VSID;
        const int nb[4] = { x > 0 ? i - 1 : -1, x < VSID - 1 ? i + 1 : -1,
                            y > 0 ? i - VSID : -1, y < VSID - 1 ? i + VSID : -1 };
        for (int d = 0; d < 4; d++) {
            const int j = nb[d];
            if (j < 0) continue;
            const int b = GRID_ROAD_INDEX[j];
            if (b < 0) continue;
            const double candidate = distance + ROAD_GRADE_LIMIT;
            if (candidate + 0.000000001 < out[b]) {
                out[b] = candidate;
                queue.push(QueueEntry(candidate, b));
            }
        }
    }
}

static void grid_solve_full_road_profiles() {
    const int N = VSID * VSID;
    const int n = (int)GRID_ROAD_NODES.size();
    if (n <= 0) { fprintf(stderr, "grid plateaus: empty road graph\n"); exit(1); }

    // Separable maximum filter over the non-road land around each road
    // column. Radius 8 covers the shoulder of the 14-block carriageway.
    int *constraint = (int *)calloc(N, sizeof(int));
    int *temporary = (int *)calloc(N, sizeof(int));
    GRID_REQUIRED_Z = (int *)calloc(N, sizeof(int));
    if (!constraint || !temporary || !GRID_REQUIRED_Z) {
        fprintf(stderr, "grid plateaus: out of memory\n"); exit(1);
    }
    for (int i = 0; i < N; i++) {
        if (GRID_NEAREST[i] < 0 && !ROAD_BASE_WATER[i])
            constraint[i] = road_iclamp(H[i] + 1, 45, 254);
    }
    const int radius = 8;
    for (int y = 0; y < VSID; y++) for (int x = 0; x < VSID; x++) {
        int best = 0;
        const int x0 = std::max(0, x - radius), x1 = std::min(VSID - 1, x + radius);
        for (int xx = x0; xx <= x1; xx++) best = std::max(best, constraint[y * VSID + xx]);
        temporary[y * VSID + x] = best;
    }
    for (int y = 0; y < VSID; y++) for (int x = 0; x < VSID; x++) {
        int best = 0;
        const int y0 = std::max(0, y - radius), y1 = std::min(VSID - 1, y + radius);
        for (int yy = y0; yy <= y1; yy++) best = std::max(best, temporary[yy * VSID + x]);
        GRID_REQUIRED_Z[y * VSID + x] = best;
    }
    free(constraint); free(temporary);

    std::vector<int> lower(n, 45);
    std::vector<double> desired(n, 45.0), initial(n, 0.0), upper, lowerEnvelope;
    GRID_ROAD_IZ = (int *)malloc(sizeof(int) * n);
    if (!GRID_ROAD_IZ) { fprintf(stderr, "grid plateaus: out of memory\n"); exit(1); }
    for (int k = 0; k < n; k++) {
        const int i = GRID_ROAD_NODES[k];
        if (ROAD_BASE_WATER[i]) {
            lower[k] = 255;
            desired[k] = 255.0;
            continue;
        }
        int lo = GRID_REQUIRED_Z[i];
        if (lo <= 0) lo = H[i] + 1;
        lower[k] = road_iclamp(lo, 45, 254);
        const int c = GRID_NEAREST[i];
        const double baseDesired = c >= 0 ? GRID_DESIRED[c] : (double)H[i];
        desired[k] = clampd(std::max(baseDesired, (double)lower[k]), 45.0, 255.0);
    }
    for (int k = 0; k < n; k++) initial[k] = desired[k];
    grid_road_envelope(initial, upper);
    for (int k = 0; k < n; k++) initial[k] = 255.0 - (double)lower[k];
    grid_road_envelope(initial, lowerEnvelope);

    std::vector<double> continuous(n, 0.0);
    ROAD_FULL_CONTINUOUS_MAX = 0.0;
    ROAD_LOWER_VIOLATIONS = 0;
    ROAD_LOWER_CONTINUOUS_VIOLATIONS = 0;
    for (int k = 0; k < n; k++) {
        const int i = GRID_ROAD_NODES[k];
        double z = clampd(std::max(upper[k], 255.0 - lowerEnvelope[k]), 45.0, 255.0);
        if (ROAD_BASE_WATER[i]) z = 255.0;
        continuous[k] = z;
        if (z + 0.000001 < (double)lower[k]) ROAD_LOWER_CONTINUOUS_VIOLATIONS++;
        int q = (int)floor(z + 0.5);
        q = ROAD_BASE_WATER[i] ? 255 : road_iclamp(q, lower[k], 254);
        GRID_ROAD_IZ[k] = q;
        if (q < lower[k]) ROAD_LOWER_VIOLATIONS++;
    }
    // Centerline values are retained for the established report and audits.
    for (int i = 0; i < N; i++) if (GRID_CENTER[i]) {
        const int k = GRID_ROAD_INDEX[i];
        if (k >= 0) GRID_IZ[i] = GRID_ROAD_IZ[k];
        else GRID_IZ[i] = road_iclamp((int)floor(GRID_DESIRED[i] + 0.5), 45,
                                     ROAD_BASE_WATER[i] ? 255 : 254);
    }
    ROAD_FULL_MAX_STEP = 0;
    ROAD_FULL_EDGE_VIOLATIONS = 0;
    for (int k = 0; k < n; k++) {
        const int i = GRID_ROAD_NODES[k], x = i % VSID, y = i / VSID;
        const int nb[2] = { x < VSID - 1 ? i + 1 : -1, y < VSID - 1 ? i + VSID : -1 };
        for (int d = 0; d < 2; d++) {
            const int j = nb[d];
            if (j < 0) continue;
            const int b = GRID_ROAD_INDEX[j];
            if (b < 0) continue;
            const double cd = fabs(continuous[k] - continuous[b]);
            ROAD_FULL_CONTINUOUS_MAX = std::max(ROAD_FULL_CONTINUOUS_MAX, cd);
            const int delta = abs(GRID_ROAD_IZ[k] - GRID_ROAD_IZ[b]);
            ROAD_FULL_MAX_STEP = std::max(ROAD_FULL_MAX_STEP, delta);
            if (delta > 1) ROAD_FULL_EDGE_VIOLATIONS++;
        }
    }
    ROAD_CONTINUOUS_MAX_STEP = ROAD_FULL_CONTINUOUS_MAX;
    grid_measure_integer_grade();
    ROAD_INTEGER_FALLBACK = 0;
    free(GRID_REQUIRED_Z); GRID_REQUIRED_Z = NULL;
}

// Color the roads and stamp the solved full-carriageway heights. All land
// roads are ordinary open-cut columns; no fill, viaduct or tunnel overlay is
// created. Water keeps its established palette and fixed z=255 behavior.
static void grid_color_and_stamp() {
    const int N = VSID * VSID;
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
        const int k = GRID_ROAD_INDEX[j];
        if (k < 0) continue;
        const int surfaceZ = GRID_ROAD_IZ[k];
        ROAD_Z[j] = surfaceZ;
        ROAD_PROFILE_Z[j] = surfaceZ;
        TOP[j] = ROAD_BASE_TOP[j];
        WATER[j] = ROAD_BASE_WATER[j];
        BIOME[j] = ROAD_BASE_BIOME[j];
        road_clear_overlay(j);
        const Col asphalt = grid_asphalt_color(j, ROAD_D[j]);
        if (ROAD_BASE_WATER[j]) {
            ROAD[j] = 5;
            H[j] = Z_WATER;
            WATER[j] = 1;
            BIOME[j] = BIOME_WATER;
            TOP[j] = road_color(grid_water_road_color(j, asphalt));
        } else {
            // Open cut: the neighboring plateau remains at its fixed height,
            // while this carriageway column is lower by at least one block.
            ROAD[j] = 1;
            H[j] = surfaceZ;
            WATER[j] = 0;
            TOP[j] = road_color(asphalt);
        }
    }
    std::vector<unsigned> savedTop(N, 0);
    for (int i = 0; i < N; i++) if (ROAD[i]) savedTop[i] = TOP[i];
    color_surface();
    for (int i = 0; i < N; i++) if (ROAD[i]) TOP[i] = savedTop[i];
}

static void grid_finalize() {
    const int N = VSID * VSID;
    ROAD_TOTAL = 0; ROAD_MAX_ALT = 0; ROAD_FLOODED_LAND = 0;
    ROAD_DEEP_WATER_COLOR_ERRORS = 0; ROAD_PROTECTED_ERRORS = 0; ROAD_PLATEAU_ERRORS = 0;
    ROAD_RELIEF_COLUMNS = 0; ROAD_TUNNEL_CLEARANCE_ERRORS = 0;
    ROAD_TERRACE_COLUMNS = 0; ROAD_TERRACE_CHANGED = 0; ROAD_TERRACE_PROTECTED = 0;
    ROAD_TERRACE_ROAD_COLUMNS = 0;
    ROAD_TERRACE_DELTA_MIN = 0; ROAD_TERRACE_DELTA_MAX = 0;
    ROAD_SHOULDER_PAIRS = 0; ROAD_SHOULDER_ERRORS = 0; ROAD_SHOULDER_ABOVE1 = 0;
    ROAD_RECESS_MIN = 256; ROAD_RECESS_MAX = -256;
    ROAD_PLATEAU_INTERNAL_STEP = 0;
    for (int k = 0; k < 6; k++) ROAD_COUNTS[k] = 0;
    for (int z = 0; z < CHERNOBYL_ZONE_COUNT; z++) {
        ROAD_PLOT_COUNT[z] = 0; ROAD_PLOT_MIN[z] = 256; ROAD_PLOT_MAX[z] = 0; ROAD_PLOT_STEP[z] = 0;
        ROAD_PROFILE_DELTA_COUNT[z] = 0; ROAD_PROFILE_DELTA_SUM[z] = 0.0; ROAD_PROFILE_DELTA_MAX[z] = 0.0;
    }
    for (int i = 0; i < N; i++) {
        if (GRID_CENTER[i]) {
            const int zone = CHERNOBYL_ZONE[i];
            if (zone != CHERNOBYL_ZONE_NONE) {
                const double delta = fabs(GRID_IZ[i] - GRID_DESIRED[i]);
                ROAD_PROFILE_DELTA_COUNT[zone]++;
                ROAD_PROFILE_DELTA_SUM[zone] += delta;
                ROAD_PROFILE_DELTA_MAX[zone] = std::max(ROAD_PROFILE_DELTA_MAX[zone], delta);
            }
        }
        if (ROAD[i] && (LAYOUT_MOUNTAIN[i] || LAYOUT_PLATEAU[i])) ROAD_RELIEF_COLUMNS++;
        if (ROAD_TERRACE[i] && !ROAD[i] && !ROAD_BASE_WATER[i]) {
            ROAD_TERRACE_COLUMNS++;
            const int delta = H[i] - ROAD_BASE_H[i];
            if (delta) ROAD_TERRACE_CHANGED++;
            ROAD_TERRACE_DELTA_MIN = std::min(ROAD_TERRACE_DELTA_MIN, delta);
            ROAD_TERRACE_DELTA_MAX = std::max(ROAD_TERRACE_DELTA_MAX, delta);
            if (LAYOUT_MOUNTAIN[i] || LAYOUT_PLATEAU[i]) ROAD_TERRACE_PROTECTED++;
        }
        // The old drawn summit mask is retained only outside the new plateaus
        // and the narrow road-shoulder adjustment band.
        if (LAYOUT_PLATEAU[i] && !ROAD_BASE_WATER[i] && !ROAD[i] && !ROAD_TERRACE[i] &&
            GRID_COLOR_D[i] > ROAD_RADIUS + 8.0 && H[i] != 50) ROAD_PLATEAU_ERRORS++;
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
        // Direct audit of the user's requested fixed-height islands.
        const int id = GRID_PLATEAU_ID[i];
        if (id >= 0 && GRID_PLATEAU_TARGET[id] >= 0 && !ROAD[i] && !ROAD_BASE_WATER[i]) {
            const int x = i % VSID, y = i / VSID;
            if (x + 1 < VSID && GRID_PLATEAU_ID[i + 1] == id)
                ROAD_PLATEAU_INTERNAL_STEP = std::max(ROAD_PLATEAU_INTERNAL_STEP, abs(H[i] - H[i + 1]));
            if (y + 1 < VSID && GRID_PLATEAU_ID[i + VSID] == id)
                ROAD_PLATEAU_INTERNAL_STEP = std::max(ROAD_PLATEAU_INTERNAL_STEP, abs(H[i] - H[i + VSID]));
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

    // Audit actual final shoulders and every adjacent pair of road columns.
    ROAD_FULL_MAX_STEP = 0; ROAD_FULL_EDGE_VIOLATIONS = 0;
    for (int i = 0; i < N; i++) {
        if (!ROAD[i]) continue;
        const int x = i % VSID, y = i / VSID;
        if (x + 1 < VSID && ROAD[i + 1]) {
            const int d = abs(ROAD_Z[i] - ROAD_Z[i + 1]);
            ROAD_FULL_MAX_STEP = std::max(ROAD_FULL_MAX_STEP, d);
            if (d > 1) ROAD_FULL_EDGE_VIOLATIONS++;
        }
        if (y + 1 < VSID && ROAD[i + VSID]) {
            const int d = abs(ROAD_Z[i] - ROAD_Z[i + VSID]);
            ROAD_FULL_MAX_STEP = std::max(ROAD_FULL_MAX_STEP, d);
            if (d > 1) ROAD_FULL_EDGE_VIOLATIONS++;
        }
        if (ROAD[i] != 1 || ROAD_BASE_WATER[i]) continue;
        const int nb[4] = { x > 0 ? i - 1 : -1, x < VSID - 1 ? i + 1 : -1,
                            y > 0 ? i - VSID : -1, y < VSID - 1 ? i + VSID : -1 };
        for (int k = 0; k < 4; k++) {
            const int j = nb[k];
            if (j < 0 || ROAD[j] || ROAD_BASE_WATER[j]) continue;
            const int recess = ROAD_Z[i] - H[j];
            ROAD_SHOULDER_PAIRS++;
            ROAD_RECESS_MIN = std::min(ROAD_RECESS_MIN, recess);
            ROAD_RECESS_MAX = std::max(ROAD_RECESS_MAX, recess);
            if (recess < ROAD_CENTER_DROP) ROAD_SHOULDER_ERRORS++;
            if (recess > ROAD_CENTER_DROP) ROAD_SHOULDER_ABOVE1++;
        }
    }
    if (!ROAD_SHOULDER_PAIRS) ROAD_RECESS_MIN = ROAD_RECESS_MAX = 0;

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
    ROAD_TERRACE = (unsigned char *)calloc(N, 1);
    GRID_CENTER = (unsigned char *)calloc(N, 1);
    GRID_FIXED = (unsigned char *)calloc(N, 1);
    GRID_DEGREE = (unsigned char *)calloc(N, 1);
    GRID_NB = (int *)calloc((size_t)N * 4, sizeof(int));
    GRID_Z = (double *)malloc(sizeof(double) * N);
    GRID_DESIRED = (double *)malloc(sizeof(double) * N);
    GRID_IZ = (int *)calloc(N, sizeof(int));
    GRID_NEAREST = (int *)malloc(sizeof(int) * N);
    GRID_TERRACE_NEAREST = (int *)malloc(sizeof(int) * N);
    GRID_COLOR_D = (float *)malloc(sizeof(float) * N);
    GRID_DIST_LAND = (float *)malloc(sizeof(float) * N);
    if (!ROAD || !ROAD_Z || !ROAD_PROFILE_Z || !ROAD_D || !ROAD_OVID || !ROAD_SPECIAL ||
        !ROAD_BASE_H || !ROAD_BASE_TOP || !ROAD_BASE_WATER || !ROAD_BASE_BIOME || !ROAD_TERRACE ||
        !GRID_CENTER || !GRID_FIXED || !GRID_DEGREE || !GRID_NB || !GRID_Z || !GRID_DESIRED || !GRID_IZ ||
        !GRID_NEAREST || !GRID_TERRACE_NEAREST || !GRID_COLOR_D || !GRID_DIST_LAND) {
        fprintf(stderr, "grid roads: out of memory\n"); exit(1);
    }
    for (int i = 0; i < N; i++) {
        ROAD_D[i] = GRID_COLOR_D[i] = 1e30F;
        GRID_NEAREST[i] = GRID_TERRACE_NEAREST[i] = -1;
        ROAD_BASE_H[i] = H[i]; ROAD_BASE_TOP[i] = TOP[i];
        ROAD_BASE_WATER[i] = WATER[i]; ROAD_BASE_BIOME[i] = BIOME[i];
    }
    unsigned char *land = (unsigned char *)malloc(N);
    if (!land) { fprintf(stderr, "grid roads: out of memory\n"); exit(1); }
    for (int i = 0; i < N; i++) land[i] = ROAD_BASE_WATER[i] ? 0 : 1;
    layout_distance(land, GRID_DIST_LAND);
    free(land);

    grid_build_lines();
    grid_compute_geometry();
    grid_build_plateaus();
    grid_solve_full_road_profiles();
    grid_color_and_stamp();
    grid_finalize();

    free(GRID_Z); GRID_Z = NULL; free(GRID_DESIRED); GRID_DESIRED = NULL;
    free(GRID_IZ); GRID_IZ = NULL; free(GRID_CENTER); GRID_CENTER = NULL;
    free(GRID_FIXED); GRID_FIXED = NULL; free(GRID_DEGREE); GRID_DEGREE = NULL;
    free(GRID_NB); GRID_NB = NULL;
    free(GRID_NEAREST); GRID_NEAREST = NULL;
    free(GRID_TERRACE_NEAREST); GRID_TERRACE_NEAREST = NULL;
    free(GRID_COLOR_D); GRID_COLOR_D = NULL;
    free(GRID_DIST_LAND); GRID_DIST_LAND = NULL; free(ROAD_D); ROAD_D = NULL;
    free(ROAD_PROFILE_Z); ROAD_PROFILE_Z = NULL;
    free(ROAD_BASE_H); ROAD_BASE_H = NULL; free(ROAD_BASE_TOP); ROAD_BASE_TOP = NULL;
    free(ROAD_BASE_WATER); ROAD_BASE_WATER = NULL; free(ROAD_BASE_BIOME); ROAD_BASE_BIOME = NULL;
    free(GRID_ROAD_INDEX); GRID_ROAD_INDEX = NULL;
    free(GRID_ROAD_IZ); GRID_ROAD_IZ = NULL;
    GRID_ROAD_NODES.clear();
    // GRID_PLATEAU_ID and the target/size vectors intentionally remain for the
    // plateau debug PNG and report written later by main().
    GRID_LINES.clear();
    printf("grid roads: %d source edges, %d intersections, %d columns, max rise/8=%d, violations=%d, flooded violations=%d\n",
           ROAD_SOURCE_EDGES, ROAD_INTERSECTIONS, ROAD_TOTAL, ROAD_MAX_DELTA8,
           ROAD_GRADE_VIOLATIONS, ROAD_FLOOD_GRADE_VIOLATIONS);
}

static void roads_write_debug(const char *path) {
    const int P = 512, S = VSID / P;
    std::vector<unsigned char> rgb(P * P * 3);
    const unsigned char colors[6][3] = {
        { 0, 0, 0 }, { 235, 190, 55 }, { 55, 205, 235 },
        { 235, 75, 55 }, { 235, 145, 55 }, { 40, 110, 95 }
    };
    for (int y = 0; y < P; y++) for (int x = 0; x < P; x++) {
        const int center = (y * S) * VSID + x * S;
        unsigned bg = TOP[center];
        int best = 0;
        for (int yy = 0; yy < S; yy++) for (int xx = 0; xx < S; xx++) {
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
    write_png(path, P, P, rgb.data());
}

// Debug view of the actual flood-fill plateaus, not the source drawing.
static void roads_write_plateau_debug(const char *path) {
    const int P = 512, S = VSID / P;
    std::vector<unsigned char> rgb(P * P * 3);
    static const unsigned char palette[20][3] = {
        {255,106,0},{63,73,127},{0,255,255},{250,7,255},{255,127,182},
        {127,51,0},{87,0,127},{255,233,127},{5,9,255},{240,240,240},
        {200,180,255},{180,255,200},{255,180,180},{180,220,255},{255,220,180},
        {220,180,255},{180,255,255},{255,255,180},{200,200,200},{255,255,255}
    };
    for (int y = 0; y < P; y++) for (int x = 0; x < P; x++) {
        const int i = (y * S) * VSID + x * S;
        const int o = (y * P + x) * 3;
        if (ROAD[i]) {
            rgb[o] = 255; rgb[o + 1] = 0; rgb[o + 2] = 0;
        } else if (WATER[i]) {
            rgb[o] = 0; rgb[o + 1] = 127; rgb[o + 2] = 70;
        } else {
            const int id = GRID_PLATEAU_ID ? GRID_PLATEAU_ID[i] : -1;
            if (id >= 0 && id < (int)GRID_PLATEAU_TARGET.size() && GRID_PLATEAU_TARGET[id] >= 0) {
                const unsigned char *c = palette[id % 20];
                rgb[o] = c[0]; rgb[o + 1] = c[1]; rgb[o + 2] = c[2];
            } else {
                rgb[o] = 255; rgb[o + 1] = 255; rgb[o + 2] = 255;
            }
        }
    }
    write_png(path, P, P, rgb.data());
}

static void roads_report(FILE *f) {
    fprintf(f, "roads: %d/%d drawn graph edges replaced on orthogonal coarse grid, nodes=%d, spacing=%d, offset=%d\n",
            ROAD_SOURCE_EDGES, LAYOUT_EDGE_COUNT, LAYOUT_NODE_COUNT, GRID_SPACING, GRID_OFFSET);
    fprintf(f, "grid intersections=%d; shared-height conflicts=%d; routing errors=%d; max deviation=%d blocks; bends=%d; shared non-node cells=%d; height pads=0; fixed-height bridges=0\n",
            ROAD_INTERSECTIONS, ROAD_NODE_CONSTRAINT_ERRORS, ROAD_ROUTING_ERRORS,
            ROAD_MAX_DEVIATION, ROAD_BENDS, ROAD_SHARED_CELLS);
    fprintf(f, "road columns: open-cut ground=%d viaduct=0 tunnel=%d embankment=%d flooded-water=%d total=%d\n",
            ROAD_COUNTS[1], ROAD_COUNTS[3], ROAD_COUNTS[4], ROAD_COUNTS[5], ROAD_TOTAL);
    fprintf(f, "road width: %.1f blocks; shoulder recess target=%d; max road altitude=%d\n",
            2.0 * ROAD_RADIUS, ROAD_CENTER_DROP, ROAD_MAX_ALT);
    fprintf(f, "road-delimited plateaus: components=%d interior=%d columns=%d changed=%d protected-relief columns=%d; terrain delta z=%d..%d; internal max step=%d\n",
            GRID_PLATEAU_COUNT, ROAD_PLATEAU_INTERIOR_COUNT, ROAD_TERRACE_COLUMNS,
            ROAD_TERRACE_CHANGED, ROAD_TERRACE_PROTECTED, ROAD_TERRACE_DELTA_MIN,
            ROAD_TERRACE_DELTA_MAX, ROAD_PLATEAU_INTERNAL_STEP);
    for (int id = 0; id < (int)GRID_PLATEAU_TARGET.size(); id++) {
        const int z = GRID_PLATEAU_TARGET[id];
        if (z >= 0)
            fprintf(f, "plateau zone %02d: columns=%d, fixed z=%d, altitude=%d\n",
                    id, GRID_PLATEAU_SIZE[id], z, 255 - z);
        else
            fprintf(f, "plateau zone %02d: exterior columns=%d, natural terrain retained\n",
                    id, GRID_PLATEAU_SIZE[id]);
    }
    fprintf(f, "road shoulders: pairs=%d, recess z=%d..%d blocks, below-target errors=%d, intentional cliff pairs above target=%d (tunnels/water excluded)\n",
            ROAD_SHOULDER_PAIRS, ROAD_RECESS_MIN, ROAD_RECESS_MAX,
            ROAD_SHOULDER_ERRORS, ROAD_SHOULDER_ABOVE1);
    fprintf(f, "full carriageway: continuous max step=%.9f; integer adjacent max=%d, violations=%d; lower-bound violations continuous/integer=%d/%d\n",
            ROAD_FULL_CONTINUOUS_MAX, ROAD_FULL_MAX_STEP, ROAD_FULL_EDGE_VIOLATIONS,
            ROAD_LOWER_CONTINUOUS_VIOLATIONS, ROAD_LOWER_VIOLATIONS);
    fprintf(f, "roadside color: dusty #4F4C43, distances %.0f..%.0f; full/blend columns=%d/%d\n",
            ROAD_COLOR_START, ROAD_COLOR_END, ROAD_COLOR_FULL, ROAD_COLOR_BLEND);
    fprintf(f, "road max rise per 8 blocks=%d (limit 1), pair violations=%d, reported grade=%.6f\n",
            ROAD_MAX_DELTA8, ROAD_GRADE_VIOLATIONS, ROAD_MAX_GRADE);
    fprintf(f, "flooded approaches: land ramp columns=%d, submerged water columns=%d, max rise/8=%d, violations=%d, grade=%.6f\n",
            ROAD_FLOODED_LAND, ROAD_COUNTS[5], ROAD_FLOOD_MAX_DELTA8,
            ROAD_FLOOD_GRADE_VIOLATIONS, ROAD_FLOOD_MAX_GRADE);
    fprintf(f, "deep-water exact-color errors=%d; tunnel clearance=%d, errors=%d\n",
            ROAD_DEEP_WATER_COLOR_ERRORS, ROAD_TUNNEL_CLEARANCE, ROAD_TUNNEL_CLEARANCE_ERRORS);
    fprintf(f, "relief-following road columns=%d (allowed); protected mask errors=%d; non-road plateau flatness errors=%d\n",
            ROAD_RELIEF_COLUMNS, ROAD_PROTECTED_ERRORS, ROAD_PLATEAU_ERRORS);
    for (int z = CHERNOBYL_ZONE_VILLAGE; z <= CHERNOBYL_ZONE_MILITARY; z++) {
        const int count = ROAD_PROFILE_DELTA_COUNT[z];
        fprintf(f, "road profile %-10s: centers=%d, mean |z-desired|=%.2f, max=%.2f blocks\n",
                CHERNOBYL_ZONE_NAMES[z], count,
                count ? ROAD_PROFILE_DELTA_SUM[z] / count : 0.0, ROAD_PROFILE_DELTA_MAX[z]);
        fprintf(f, "building plots %-10s: columns=%d, z=%d..%d, max adjacent step=%d (roads excluded; plateau cliffs included)\n",
                CHERNOBYL_ZONE_NAMES[z], ROAD_PLOT_COUNT[z], ROAD_PLOT_MIN[z], ROAD_PLOT_MAX[z], ROAD_PLOT_STEP[z]);
    }
    fprintf(f, "road connectivity: largest component=%d/%d columns (%.2f%%), components=%d\n",
            ROAD_CONNECTED, ROAD_TOTAL, ROAD_TOTAL ? 100.0 * ROAD_CONNECTED / ROAD_TOTAL : 0.0,
            ROAD_COMPONENTS);
}
