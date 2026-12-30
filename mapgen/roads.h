#pragma once
// Drawn road graph for mapgen.cpp. Included after the PNG writer and before
// the VXL writer. Layout polylines come from layout.h; shared node heights,
// 1/8 profiles, 25x25 flat pads and four aligned marsh bridges are enforced here.
// Dark centers are wider/recessed; brown roadsides have a 5-block verge and a 30-block grass blend.

#include <queue>
#include <limits>
#include <functional>

#define ROAD_GRADE_LIMIT 0.125           // 1 block of rise per 8 blocks maximum
#define ROAD_RADIUS 7.0                 // 14-block total road width
#define ROAD_COLOR_VERGE 5.0            // full brown for 5 blocks beyond the road edge
#define ROAD_COLOR_GRADIENT 30.0        // then 30 blocks back to the local grass color
#define ROAD_COLOR_START (ROAD_RADIUS + ROAD_COLOR_VERGE)       // 12 from the centerline
#define ROAD_COLOR_END (ROAD_COLOR_START + ROAD_COLOR_GRADIENT) // 42 from the centerline
#define ROAD_DARK_RADIUS 6.2            // old 4.7 + 1.5: dark width +3 blocks total
#define ROAD_CENTER_DROP 1              // dark driving surface below the light border
#define ROAD_BRIDGE_CENTER_Z (Z_WATER - 6)                 // driving surface: 6 above water
#define ROAD_BRIDGE_PROFILE_Z (ROAD_BRIDGE_CENTER_Z - ROAD_CENTER_DROP) // light border
#define ROAD_TUNNEL_CLEARANCE 9         // minimum free height above the road

static unsigned char *ROAD = NULL;       // 0 none, 1 ground, 2 viaduct, 3 tunnel, 4 embankment
static int *ROAD_Z = NULL;               // road surface z at each road column
static float *ROAD_D = NULL;             // distance to the nearest centerline
static int *ROAD_OVID = NULL;            // 0 or index+1 in ROAD_OV
static unsigned char *ROAD_SPECIAL = NULL; // multi-span VXL column or neighbor
static unsigned char *ROAD_BRIDGE_WATER = NULL; // drawn-bridge water column already stamped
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

static int ROAD_ROUTES_OK = 0, ROAD_ROUTES_TOTAL = 0;
static int ROAD_COUNTS[5] = { 0, 0, 0, 0, 0 }; // ground, bridge/viaduct, tunnel, embankment
static int ROAD_MOUNTAIN_TUNNELS = 0, ROAD_MOUNTAIN_VIADUCTS = 0;
static int ROAD_MOUNTAIN_EMBANKMENTS = 0;
static int ROAD_MARSH_BRIDGES = 0, ROAD_MARSH_EMBANKMENTS = 0;
static int ROAD_GRADE_VIOLATIONS = 0;
static int ROAD_TUNNEL_CLEARANCE_ERRORS = 0;
static double ROAD_MAX_GRADE = 0.0;
static int ROAD_CONNECTED = 0, ROAD_TOTAL = 0;
static int ROAD_MOUNTAIN_MAX_ALT = 0;
static int ROAD_MAX_ALT = 0;
static double ROAD_MAX_VIADUCT_RUN = 0.0;
static std::vector<std::string> ROAD_REPORT;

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

struct RoadPoint { double x, y, s, z; int iz; };
struct RoadGraphNode {
    double x, y, z, originalZ;
    int iz, degree;
    bool fixedPlateau;
    bool bridgeEnd;
};
struct RoadGraphEdge {
    int a, b;
    bool bridge;
    double length;
    std::vector<RoadPoint> pts;
};
static std::vector<RoadGraphNode> ROAD_NODES;
static std::vector<RoadGraphEdge> ROAD_EDGES;
static int ROAD_MAX_DELTA8 = 0;
static int ROAD_NODE_CONSTRAINT_ERRORS = 0;
static int ROAD_PLATEAU_ERRORS = 0;
static int ROAD_PAD_FULL = 0, ROAD_PAD_BLEND = 0;
static int ROAD_DRAWN_BRIDGES_OK = 0;
static int ROAD_PROFILE_FALLBACKS = 0;
static int ROAD_BRIDGE_MAX_Z = 0;
static int ROAD_BRIDGE_CENTER_MIN_Z = 256, ROAD_BRIDGE_CENTER_MAX_Z = 0;
static int ROAD_RECESS_ERRORS = 0;
static int ROAD_COLOR_FULL = 0, ROAD_COLOR_BLEND = 0;

static double road_sample_height(double x, double y) {
    x = clampd(x, 0.0, VSID - 1.001);
    y = clampd(y, 0.0, VSID - 1.001);
    const int x0 = (int)x, y0 = (int)y, x1 = x0 + 1, y1 = y0 + 1;
    const double fx = x - x0, fy = y - y0;
    const double a = ROAD_BASE_H[y0 * VSID + x0] * (1 - fx) + ROAD_BASE_H[y0 * VSID + x1] * fx;
    const double b = ROAD_BASE_H[y1 * VSID + x0] * (1 - fx) + ROAD_BASE_H[y1 * VSID + x1] * fx;
    return a * (1 - fy) + b * fy;
}

static bool road_plateau_at(const RoadPoint &p) {
    const int x = road_iclamp((int)floor(p.x + 0.5), 0, VSID - 1);
    const int y = road_iclamp((int)floor(p.y + 0.5), 0, VSID - 1);
    return LAYOUT_PLATEAU[y * VSID + x] != 0;
}

static double road_path_length(const std::vector<RoadPoint> &p) {
    double length = 0.0;
    for (size_t i = 1; i < p.size(); i++)
        length += hypot(p[i].x - p[i - 1].x, p[i].y - p[i - 1].y);
    return length;
}

static std::vector<RoadPoint> road_resample(const LayoutEdge &edge) {
    std::vector<RoadPoint> p;
    for (unsigned int k = 0; k < edge.count; k++) {
        const short *xy = LAYOUT_ROAD_POINTS[edge.offset + k];
        RoadPoint q = { (double)xy[0], (double)xy[1], 0, 0, 0 };
        p.push_back(q);
    }
    if (!edge.bridge) {
        // One Chaikin pass softens the vectorized drawing without moving nodes.
        for (int pass = 0; pass < 1 && p.size() > 2; pass++) {
            std::vector<RoadPoint> q;
            q.push_back(p.front());
            for (size_t i = 0; i + 1 < p.size(); i++) {
                RoadPoint a = { 0.75 * p[i].x + 0.25 * p[i + 1].x,
                                0.75 * p[i].y + 0.25 * p[i + 1].y, 0, 0, 0 };
                RoadPoint b = { 0.25 * p[i].x + 0.75 * p[i + 1].x,
                                0.25 * p[i].y + 0.75 * p[i + 1].y, 0, 0, 0 };
                q.push_back(a); q.push_back(b);
            }
            q.push_back(p.back());
            p.swap(q);
        }
    }
    std::vector<RoadPoint> r;
    for (size_t i = 0; i + 1 < p.size(); i++) {
        const double len = hypot(p[i + 1].x - p[i].x, p[i + 1].y - p[i].y);
        if (len < 1e-9) continue;
        const int n = std::max(1, (int)ceil(len));
        for (int k = 0; k < n; k++) {
            const double t = (double)k / n;
            RoadPoint q = { p[i].x + (p[i + 1].x - p[i].x) * t,
                            p[i].y + (p[i + 1].y - p[i].y) * t, 0, 0, 0 };
            r.push_back(q);
        }
    }
    r.push_back(p.back());
    for (size_t i = 0; i < r.size(); i++) {
        if (i) r[i].s = r[i - 1].s + hypot(r[i].x - r[i - 1].x, r[i].y - r[i - 1].y);
        r[i].z = road_sample_height(r[i].x, r[i].y);
    }
    // Broad smoothing keeps integer steps separated instead of following noise.
    std::vector<double> smooth(r.size(), 0.0);
    for (size_t i = 0; i < r.size(); i++) {
        const int a = std::max(0, (int)i - 12), b = std::min((int)r.size() - 1, (int)i + 12);
        double sum = 0.0;
        for (int j = a; j <= b; j++) sum += r[j].z;
        smooth[i] = sum / (b - a + 1);
    }
    for (size_t i = 0; i < r.size(); i++) r[i].z = smooth[i];
    return r;
}

static bool road_node_fixed(const RoadGraphNode &n) {
    return n.fixedPlateau || n.bridgeEnd;
}

static double road_node_fixed_z(const RoadGraphNode &n) {
    return n.fixedPlateau ? 50.0 : (double)ROAD_BRIDGE_PROFILE_Z;
}

static void roads_constrain_nodes() {
    // Shared node heights are projected onto every edge's 1/8 length budget.
    // Drawn bridge approaches are fixed at the requested height, not merely capped.
    for (int iteration = 0; iteration < 800; iteration++) {
        for (size_t i = 0; i < ROAD_NODES.size(); i++) {
            RoadGraphNode &n = ROAD_NODES[i];
            if (road_node_fixed(n)) n.z = road_node_fixed_z(n);
            else {
                n.z = n.z * 0.998 + n.originalZ * 0.002;
                n.z = clampd(n.z, 45.0, Z_LAND_MAX);
            }
        }
        for (size_t k = 0; k < ROAD_EDGES.size(); k++) {
            RoadGraphEdge &e = ROAD_EDGES[k];
            RoadGraphNode &a = ROAD_NODES[e.a], &b = ROAD_NODES[e.b];
            const double budget = std::max(0.0, e.length * ROAD_GRADE_LIMIT - 1.0);
            const double diff = b.z - a.z;
            const double excess = fabs(diff) - budget;
            if (excess <= 0.0) continue;
            const double direction = diff > 0.0 ? 1.0 : -1.0;
            const bool aFixed = road_node_fixed(a), bFixed = road_node_fixed(b);
            if (aFixed && bFixed) continue;
            if (aFixed) b.z -= direction * excess;
            else if (bFixed) a.z += direction * excess;
            else {
                a.z += direction * excess * 0.5;
                b.z -= direction * excess * 0.5;
            }
            if (!aFixed) a.z = clampd(a.z, 45.0, Z_LAND_MAX);
            if (!bFixed) b.z = clampd(b.z, 45.0, Z_LAND_MAX);
        }
    }
    for (size_t i = 0; i < ROAD_NODES.size(); i++) {
        RoadGraphNode &n = ROAD_NODES[i];
        if (road_node_fixed(n)) n.z = road_node_fixed_z(n);
        else n.z = clampd(n.z, 45.0, Z_LAND_MAX);
        n.iz = road_iclamp((int)floor(n.z + 0.5), 45, Z_LAND_MAX);
        n.z = n.iz;
    }
    // Remove any one-block rounding conflict at shared nodes.
    for (int iteration = 0; iteration < 300; iteration++) {
        bool changed = false;
        for (size_t k = 0; k < ROAD_EDGES.size(); k++) {
            RoadGraphEdge &e = ROAD_EDGES[k];
            RoadGraphNode &a = ROAD_NODES[e.a], &b = ROAD_NODES[e.b];
            const int budget = (int)floor(e.length * ROAD_GRADE_LIMIT + 0.000001);
            const int diff = b.iz - a.iz;
            const int excess = abs(diff) - budget;
            if (excess <= 0) continue;
            const int direction = diff > 0 ? 1 : -1;
            const bool aFixed = road_node_fixed(a), bFixed = road_node_fixed(b);
            if (aFixed && bFixed) continue;
            if (aFixed) b.iz -= direction * excess;
            else if (bFixed) a.iz += direction * excess;
            else {
                a.iz += direction * ((excess + 1) / 2);
                b.iz -= direction * (excess / 2);
            }
            if (!aFixed) a.iz = road_iclamp(a.iz, 45, Z_LAND_MAX);
            if (!bFixed) b.iz = road_iclamp(b.iz, 45, Z_LAND_MAX);
            a.z = a.iz; b.z = b.iz; changed = true;
        }
        if (!changed) break;
    }
    ROAD_NODE_CONSTRAINT_ERRORS = 0;
    for (size_t k = 0; k < ROAD_EDGES.size(); k++) {
        const RoadGraphEdge &e = ROAD_EDGES[k];
        const int dz = abs(ROAD_NODES[e.a].iz - ROAD_NODES[e.b].iz);
        if (dz > e.length * ROAD_GRADE_LIMIT + 0.001) ROAD_NODE_CONSTRAINT_ERRORS++;
    }
}

static int road_profile_violations(const std::vector<RoadPoint> &r, int *maxDelta) {
    int violations = 0;
    *maxDelta = 0;
    for (size_t i = 0; i < r.size(); i++) {
        for (size_t j = i + 1; j < r.size() && r[j].s - r[i].s <= 8.0; j++) {
            const int dz = abs(r[j].iz - r[i].iz);
            *maxDelta = std::max(*maxDelta, dz);
            if (dz > 1) violations++;
        }
    }
    return violations;
}

// Construct a guaranteed 1/8 integer ramp between two feasible shared nodes.
// Unit changes are separated by MORE than eight blocks, so even a closed
// eight-block verification window cannot contain two changes in one direction.
static void roads_linear_profile(std::vector<RoadPoint> &r, int startZ, int endZ) {
    const int delta = endZ - startZ;
    const int steps = abs(delta);
    const int direction = delta > 0 ? 1 : (delta < 0 ? -1 : 0);
    const double length = r.back().s;
    double first = length * 0.5, gap = 8.0;
    if (steps > 1) {
        const double extra = std::max(0.0, length - 8.0 * (steps - 1));
        gap = 8.0 + std::min(1.0, extra / (4.0 * (steps - 1)));
        first = (length - gap * (steps - 1)) * 0.5;
    }
    for (size_t i = 0; i < r.size(); i++) {
        int changed = 0;
        if (steps > 0 && r[i].s >= first)
            changed = std::min(steps, (int)floor((r[i].s - first) / gap) + 1);
        r[i].iz = road_iclamp(startZ + direction * changed, 45, Z_LAND_MAX);
    }
    r.front().iz = startZ;
    r.back().iz = endZ;
}

static void roads_profile_edge(RoadGraphEdge &e, const LayoutEdge &src) {
    std::vector<RoadPoint> &r = e.pts;
    r = road_resample(src);
    if (r.size() < 2) return;
    const RoadGraphNode &a = ROAD_NODES[e.a], &b = ROAD_NODES[e.b];
    std::vector<double> desired(r.size(), 0.0);
    for (size_t i = 0; i < r.size(); i++) {
        desired[i] = road_plateau_at(r[i]) ? 50.0 : r[i].z;
        const int px = road_iclamp((int)floor(r[i].x + 0.5), 0, VSID - 1);
        const int py = road_iclamp((int)floor(r[i].y + 0.5), 0, VSID - 1);
        if (src.bridge && ROAD_BASE_WATER[py * VSID + px])
            desired[i] = (double)ROAD_BRIDGE_PROFILE_Z;
        if (road_plateau_at(r[i])) r[i].z = 50.0;
    }
    desired.front() = a.z; desired.back() = b.z;
    r.front().z = a.z; r.back().z = b.z;

    // Alternate data attraction and forward/backward Lipschitz projections.
    for (int iteration = 0; iteration < 100; iteration++) {
        for (size_t i = 1; i + 1 < r.size(); i++)
            r[i].z = r[i].z * 0.94 + desired[i] * 0.06;
        r.front().z = a.z; r.back().z = b.z;
        for (size_t i = 1; i < r.size(); i++) {
            const double budget = (r[i].s - r[i - 1].s) * ROAD_GRADE_LIMIT;
            r[i].z = clampd(r[i].z, r[i - 1].z - budget, r[i - 1].z + budget);
        }
        for (size_t i = r.size() - 1; i-- > 0;) {
            const double budget = (r[i + 1].s - r[i].s) * ROAD_GRADE_LIMIT;
            r[i].z = clampd(r[i].z, r[i + 1].z - budget, r[i + 1].z + budget);
        }
        r.front().z = a.z; r.back().z = b.z;
        for (size_t i = 0; i < r.size(); i++)
            if (road_plateau_at(r[i])) r[i].z = 50.0;
    }
    for (size_t i = 0; i < r.size(); i++) {
        r[i].iz = road_iclamp((int)floor(r[i].z + 0.5), 45, Z_LAND_MAX);
        if (road_plateau_at(r[i])) r[i].iz = 50;
    }
    r.front().iz = a.iz; r.back().iz = b.iz;

    // Integer projection over every pair at most eight blocks apart.
    for (int iteration = 0; iteration < 160; iteration++) {
        bool changed = false;
        for (size_t i = 0; i < r.size(); i++) {
            const size_t begin = i > 10 ? i - 10 : 0;
            for (size_t j = begin; j < i; j++) {
                if (r[i].s - r[j].s > 8.0) continue;
                const int diff = r[i].iz - r[j].iz;
                if (abs(diff) <= 1) continue;
                const int move = diff > 0 ? -1 : 1;
                const bool fixedI = i == 0 || i + 1 == r.size() || road_plateau_at(r[i]);
                const bool fixedJ = j == 0 || j + 1 == r.size() || road_plateau_at(r[j]);
                if (!fixedI) { r[i].iz += move; changed = true; }
                else if (!fixedJ) { r[j].iz -= move; changed = true; }
            }
        }
        if (!changed) break;
    }

    // The light border is at z=248; the recessed driving surface will be z=249,
    // exactly six blocks above the z=255 marsh surface.
    for (size_t i = 0; i < r.size(); i++) {
        const int x = road_iclamp((int)floor(r[i].x + 0.5), 0, VSID - 1);
        const int y = road_iclamp((int)floor(r[i].y + 0.5), 0, VSID - 1);
        if (src.bridge && ROAD_BASE_WATER[y * VSID + x])
            r[i].iz = ROAD_BRIDGE_PROFILE_Z;
    }
    int routeMaxDelta = 0;
    int routeViolations = road_profile_violations(r, &routeMaxDelta);
    if (routeViolations > 0) {
        // Keep the terrain-following profile whenever possible. If fixed end
        // heights make the local integer projection oscillate, blend it toward
        // a constructive graded ramp until an actually verified profile wins.
        std::vector<RoadPoint> linear = r;
        roads_linear_profile(linear, a.iz, b.iz);
        bool solved = false;
        for (int attempt = 0; attempt <= 4 && !solved; attempt++) {
            const double terrainWeight = 1.0 - 0.25 * attempt;
            for (size_t i = 0; i < r.size(); i++) {
                const double v = desired[i] * terrainWeight + linear[i].iz * (1.0 - terrainWeight);
                r[i].iz = road_iclamp((int)floor(v + 0.5), 45, Z_LAND_MAX);
                const int x = road_iclamp((int)floor(r[i].x + 0.5), 0, VSID - 1);
                const int y = road_iclamp((int)floor(r[i].y + 0.5), 0, VSID - 1);
                if (road_plateau_at(r[i])) r[i].iz = 50;
                if (src.bridge && ROAD_BASE_WATER[y * VSID + x]) r[i].iz = ROAD_BRIDGE_PROFILE_Z;
            }
            r.front().iz = a.iz; r.back().iz = b.iz;
            int candidateMax = 0;
            const int candidateViolations = road_profile_violations(r, &candidateMax);
            if (candidateViolations == 0) {
                routeViolations = 0; routeMaxDelta = candidateMax; solved = true;
            }
        }
        if (solved) ROAD_PROFILE_FALLBACKS++;
        else routeViolations = road_profile_violations(r, &routeMaxDelta);
    }
    ROAD_GRADE_VIOLATIONS += routeViolations;
    ROAD_MAX_DELTA8 = std::max(ROAD_MAX_DELTA8, routeMaxDelta);
    ROAD_MAX_GRADE = std::max(ROAD_MAX_GRADE, routeMaxDelta / 8.0);
    if (src.bridge) {
        for (size_t i = 0; i < r.size(); i++) {
            const int x = road_iclamp((int)floor(r[i].x + 0.5), 0, VSID - 1);
            const int y = road_iclamp((int)floor(r[i].y + 0.5), 0, VSID - 1);
            if (ROAD_BASE_WATER[y * VSID + x]) ROAD_BRIDGE_MAX_Z = std::max(ROAD_BRIDGE_MAX_Z, r[i].iz);
        }
    }
    for (size_t i = 0; i < r.size(); i++) r[i].z = r[i].iz;
}

static void roads_apply_pads() {
    const int N = VSID * VSID;
    float *distance = (float *)malloc(sizeof(float) * N);
    float *inner = (float *)malloc(sizeof(float) * N);
    float *colorDistance = (float *)malloc(sizeof(float) * N);
    int *padZ = (int *)malloc(sizeof(int) * N);
    unsigned char *priority = (unsigned char *)malloc(N);
    if (!distance || !inner || !colorDistance || !padZ || !priority) {
        fprintf(stderr, "roads pads: out of memory\n"); exit(1);
    }
    for (int i = 0; i < N; i++) {
        distance[i] = colorDistance[i] = 1e30F;
        inner[i] = 12.0F; padZ[i] = 0; priority[i] = 255;
    }

    // Ordinary 25x25 cores follow their local road profile. A separate distance
    // field reaches 42 blocks: 5 beyond the road edge, then a 30-block blend.
    for (size_t k = 0; k < ROAD_EDGES.size(); k++) {
        const std::vector<RoadPoint> &pts = ROAD_EDGES[k].pts;
        for (size_t n = 0; n < pts.size(); n++) {
            const int cx = (int)floor(pts[n].x + 0.5), cy = (int)floor(pts[n].y + 0.5);
            const double radius = 12.0, outer = radius + 12.0, colorOuter = ROAD_COLOR_END;
            for (int dy = -(int)colorOuter; dy <= (int)colorOuter; dy++) {
                for (int dx = -(int)colorOuter; dx <= (int)colorOuter; dx++) {
                    const int x = cx + dx, y = cy + dy;
                    if (x < 1 || y < 1 || x >= VSID - 1 || y >= VSID - 1) continue;
                    const int i = y * VSID + x;
                    const double d = hypot((double)dx, (double)dy);
                    if (d > colorOuter) continue;
                    if (d < colorDistance[i]) colorDistance[i] = (float)d;
                    if (d > outer || ROAD_BASE_WATER[i] || LAYOUT_PLATEAU[i] || priority[i] == 0) continue;
                    if (d >= distance[i]) continue;
                    distance[i] = (float)d; inner[i] = (float)radius;
                    padZ[i] = pts[n].iz; priority[i] = 1;
                }
            }
        }
    }
    // A junction has one shared height, not a different height at every sample.
    // Its wider pad overrides ordinary pads, then blends over 12 blocks.
    for (size_t n = 0; n < ROAD_NODES.size(); n++) {
        if (ROAD_NODES[n].degree < 3) continue;
        const int cx = (int)floor(ROAD_NODES[n].x + 0.5);
        const int cy = (int)floor(ROAD_NODES[n].y + 0.5);
        const double radius = 20.0, outer = radius + 12.0, colorOuter = ROAD_COLOR_END;
        for (int dy = -(int)colorOuter; dy <= (int)colorOuter; dy++) {
            for (int dx = -(int)colorOuter; dx <= (int)colorOuter; dx++) {
                const int x = cx + dx, y = cy + dy;
                if (x < 1 || y < 1 || x >= VSID - 1 || y >= VSID - 1) continue;
                const int i = y * VSID + x;
                const double d = hypot((double)dx, (double)dy);
                if (d > colorOuter) continue;
                if (d < colorDistance[i]) colorDistance[i] = (float)d;
                if (d > outer || ROAD_BASE_WATER[i] || LAYOUT_PLATEAU[i]) continue;
                if (priority[i] == 0 && d >= distance[i]) continue;
                distance[i] = (float)d; inner[i] = (float)radius;
                padZ[i] = ROAD_NODES[n].iz; priority[i] = 0;
            }
        }
    }
    ROAD_PAD_FULL = ROAD_PAD_BLEND = 0;
    for (int i = 0; i < N; i++) {
        if (distance[i] >= 1e29F) continue;
        const double w = 1.0 - smoothstep((distance[i] - inner[i]) / 12.0);
        if (w <= 0.0) continue;
        const int old = H[i];
        H[i] = road_iclamp((int)floor(old * (1.0 - w) + padZ[i] * w + 0.5), 45, Z_LAND_MAX);
        if (w >= 0.999) ROAD_PAD_FULL++; else ROAD_PAD_BLEND++;
    }
    // The yellow summit is never reshaped by a road or a pad.
    for (int i = 0; i < N; i++) {
        if (LAYOUT_PLATEAU[i] && !ROAD_BASE_WATER[i]) H[i] = 50;
        ROAD_BASE_H[i] = H[i];
    }

    // Full brown for five blocks beyond the 7-block road radius, then a smooth
    // 30-block gradient back to the exact local grass color (12..42 from center).
    // Water keeps its validated marsh palette. Rock/snow are applied afterwards.
    ROAD_COLOR_FULL = ROAD_COLOR_BLEND = 0;
    for (int i = 0; i < N; i++) {
        const double d = colorDistance[i];
        if (ROAD_BASE_WATER[i] || d > ROAD_COLOR_END) continue;
        const int x = i % VSID, y = i / VSID;
        const unsigned packed = BASE_TOP[i];
        const Col local = col3((packed >> 16) & 255, (packed >> 8) & 255, packed & 255);
        const double brownTint = fbm(x / 27.0, y / 27.0, 71.3, 3) * 18.0
                               + noise3d(x / 7.0, y / 7.0, 72.4, 255) * 5.0;
        const Col brown = col3(118.0 + brownTint,
                               84.0 + brownTint * 0.62,
                               54.0 + brownTint * 0.28);
        const double blend = d <= ROAD_COLOR_START ? 0.0
                            : smoothstep((d - ROAD_COLOR_START) / ROAD_COLOR_GRADIENT);
        const double weight = 0.82 * (1.0 - blend);
        BASE_TOP[i] = road_color(mixc(local, brown, weight));
        if (d <= ROAD_COLOR_START) ROAD_COLOR_FULL++; else ROAD_COLOR_BLEND++;
    }
    color_surface();
    for (int i = 0; i < N; i++) ROAD_BASE_TOP[i] = TOP[i];
    free(distance); free(inner); free(colorDistance); free(padZ); free(priority);
}

static void roads_stamp(const std::vector<RoadPoint> &pts, bool drawnBridge) {
    for (size_t k = 0; k < pts.size(); k++) {
        const int cx = (int)floor(pts[k].x + 0.5), cy = (int)floor(pts[k].y + 0.5);
        for (int dy = -8; dy <= 8; dy++) {
            for (int dx = -8; dx <= 8; dx++) {
                const int x = cx + dx, y = cy + dy;
                if (x < 1 || y < 1 || x >= VSID - 1 || y >= VSID - 1) continue;
                const double d = hypot((double)dx, (double)dy);
                if (d > ROAD_RADIUS) continue;
                const int i = y * VSID + x;
                const bool bridgeWater = drawnBridge && ROAD_BASE_WATER[i];
                // Once a drawn bridge owns a water column, terrestrial samples
                // must not pull its deck toward the shore. Water samples still
                // compete by distance and all impose the same light profile z.
                if (bridgeWater) {
                    if (ROAD_BRIDGE_WATER[i] && d >= ROAD_D[i]) continue;
                } else {
                    if (ROAD_BRIDGE_WATER[i] || d >= ROAD_D[i]) continue;
                }
                const int ground = ROAD_BASE_H[i];
                const int rz = bridgeWater ? ROAD_BRIDGE_PROFILE_Z
                                           : road_iclamp(pts[k].iz, 45, Z_LAND_MAX);
                const int fill = ground - rz;
                const int cut = rz - ground;
                int kind = 1;
                const bool marsh = ROAD_BASE_BIOME[i] == BIOME_MARSH || ROAD_BASE_BIOME[i] == BIOME_WATER;
                if (ROAD_BASE_WATER[i] && (drawnBridge || fill > 1)) kind = 2;
                else if (marsh && fill > 1) kind = 4;
                else if (fill > 20) kind = 4;
                else if (cut >= ROAD_TUNNEL_CLEARANCE + 1) kind = 3;

                const bool darkCenter = d <= ROAD_DARK_RADIUS;
                const int drop = darkCenter && !LAYOUT_PLATEAU[i] ? ROAD_CENTER_DROP : 0;
                const int surfaceZ = road_iclamp(rz + drop, 45, Z_LAND_MAX);
                if (drop && surfaceZ != rz + ROAD_CENTER_DROP) ROAD_RECESS_ERRORS++;

                ROAD_D[i] = (float)d;
                if (bridgeWater) ROAD_BRIDGE_WATER[i] = 1;
                ROAD_Z[i] = surfaceZ; // actual driving/border surface, used by clearance tests
                ROAD[i] = (unsigned char)kind;
                road_clear_overlay(i);
                H[i] = ground;
                TOP[i] = ROAD_BASE_TOP[i];
                WATER[i] = ROAD_BASE_WATER[i];
                BIOME[i] = ROAD_BASE_BIOME[i];
                const unsigned asphalt = darkCenter ? road_rgb(65, 65, 71) : road_rgb(110, 105, 88);
                if (kind == 1 || kind == 4) {
                    H[i] = surfaceZ;
                    TOP[i] = asphalt;
                    if (ROAD_BASE_WATER[i]) { WATER[i] = 0; BIOME[i] = BIOME_PLAINS; }
                } else if (kind == 2) {
                    RoadOverlay &ov = road_overlay_for(i);
                    ov.roadZ = surfaceZ; ov.roadColor = asphalt; ov.groundColor = ROAD_BASE_TOP[i];
                    RoadInterval deck = { surfaceZ, surfaceZ + 1, road_rgb(105, 105, 100) };
                    ov.add.push_back(deck);
                    if (d < 1.3 && ((int)floor(pts[k].s) % 18 == 0) && ground >= surfaceZ + 2) {
                        RoadInterval pillar = { surfaceZ + 2, std::min(ground, MAXZ - 1), road_rgb(119, 114, 105) };
                        ov.add.push_back(pillar);
                    }
                    TOP[i] = asphalt;
                    if (drawnBridge && ROAD_BASE_WATER[i] && darkCenter) {
                        ROAD_BRIDGE_CENTER_MIN_Z = std::min(ROAD_BRIDGE_CENTER_MIN_Z, surfaceZ);
                        ROAD_BRIDGE_CENTER_MAX_Z = std::max(ROAD_BRIDGE_CENTER_MAX_Z, surfaceZ);
                    }
                } else {
                    RoadOverlay &ov = road_overlay_for(i);
                    ov.roadZ = surfaceZ; ov.roadColor = asphalt; ov.groundColor = ROAD_BASE_TOP[i];
                    RoadInterval air = { surfaceZ - ROAD_TUNNEL_CLEARANCE, surfaceZ - 1, 0 };
                    ov.cut.push_back(air);
                    TOP[i] = ROAD_BASE_TOP[i];
                }
            }
        }
    }
}

static void roads_measure_route(const std::vector<RoadPoint> &pts) {
    double viaductRun = 0.0;
    for (size_t k = 0; k < pts.size(); k++) {
        const int x = road_iclamp((int)floor(pts[k].x + 0.5), 0, VSID - 1);
        const int y = road_iclamp((int)floor(pts[k].y + 0.5), 0, VSID - 1);
        const int i = y * VSID + x;
        const int biome = ROAD_BASE_BIOME[i];
        if (ROAD[i]) {
            const int altitude = 255 - ROAD_Z[i];
            ROAD_MAX_ALT = std::max(ROAD_MAX_ALT, altitude);
            if (biome == BIOME_MOUNTAIN || biome == BIOME_PLATEAU)
                ROAD_MOUNTAIN_MAX_ALT = std::max(ROAD_MOUNTAIN_MAX_ALT, altitude);
        }
        const bool landViaduct = ROAD[i] == 2 && !ROAD_BASE_WATER[i] && biome != BIOME_MARSH;
        if (landViaduct) {
            if (k) viaductRun += hypot(pts[k].x - pts[k - 1].x, pts[k].y - pts[k - 1].y);
            ROAD_MAX_VIADUCT_RUN = std::max(ROAD_MAX_VIADUCT_RUN, viaductRun);
        } else viaductRun = 0.0;
    }
}

static void roads_finalize() {
    const int N = VSID * VSID;
    ROAD_TOTAL = 0;
    int start = -1;
    for (int i = 0; i < N; i++) {
        if (LAYOUT_PLATEAU[i] && !ROAD_BASE_WATER[i] && H[i] != 50) ROAD_PLATEAU_ERRORS++;
        if (!ROAD[i]) continue;
        const int biome = ROAD_BASE_BIOME[i], kind = ROAD[i];
        if (kind == 3 && ROAD_BASE_H[i] > ROAD_Z[i] - ROAD_TUNNEL_CLEARANCE - 1)
            ROAD_TUNNEL_CLEARANCE_ERRORS++;
        ROAD_TOTAL++;
        ROAD_COUNTS[ROAD[i]]++;
        if ((biome == BIOME_MOUNTAIN || biome == BIOME_PLATEAU) && kind == 3) ROAD_MOUNTAIN_TUNNELS++;
        if ((biome == BIOME_MOUNTAIN || biome == BIOME_PLATEAU) && kind == 2) ROAD_MOUNTAIN_VIADUCTS++;
        if ((biome == BIOME_MOUNTAIN || biome == BIOME_PLATEAU) && kind == 4) ROAD_MOUNTAIN_EMBANKMENTS++;
        if ((biome == BIOME_MARSH || biome == BIOME_WATER) && kind == 2) ROAD_MARSH_BRIDGES++;
        if (biome == BIOME_MARSH && kind == 4) ROAD_MARSH_EMBANKMENTS++;
        if (start < 0) start = i;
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
    if (start >= 0) { queue.push_back(start); seen[start] = 1; }
    for (size_t q = 0; q < queue.size(); q++) {
        const int i = queue[q];
        const int x = i % VSID, y = i / VSID;
        const int nb[4] = { x > 0 ? i - 1 : -1, x < VSID - 1 ? i + 1 : -1,
                            y > 0 ? i - VSID : -1, y < VSID - 1 ? i + VSID : -1 };
        for (int k = 0; k < 4; k++) {
            const int j = nb[k];
            if (j >= 0 && ROAD[j] && !seen[j]) { seen[j] = 1; queue.push_back(j); }
        }
    }
    ROAD_CONNECTED = (int)queue.size();
}

static void roads_generate() {
    const int N = VSID * VSID;
    ROAD = (unsigned char *)calloc(N, 1);
    ROAD_Z = (int *)calloc(N, sizeof(int));
    ROAD_D = (float *)malloc(sizeof(float) * N);
    ROAD_OVID = (int *)calloc(N, sizeof(int));
    ROAD_SPECIAL = (unsigned char *)calloc(N, 1);
    ROAD_BRIDGE_WATER = (unsigned char *)calloc(N, 1);
    ROAD_BASE_H = (int *)malloc(sizeof(int) * N);
    ROAD_BASE_TOP = (unsigned *)malloc(sizeof(unsigned) * N);
    ROAD_BASE_WATER = (unsigned char *)malloc(N);
    ROAD_BASE_BIOME = (unsigned char *)malloc(N);
    if (!ROAD || !ROAD_Z || !ROAD_D || !ROAD_OVID || !ROAD_SPECIAL || !ROAD_BRIDGE_WATER ||
        !ROAD_BASE_H || !ROAD_BASE_TOP || !ROAD_BASE_WATER || !ROAD_BASE_BIOME) {
        fprintf(stderr, "roads: out of memory\n"); exit(1);
    }
    for (int i = 0; i < N; i++) {
        ROAD_D[i] = 1e30f;
        ROAD_BASE_H[i] = H[i]; ROAD_BASE_TOP[i] = TOP[i];
        ROAD_BASE_WATER[i] = WATER[i]; ROAD_BASE_BIOME[i] = BIOME[i];
    }

    ROAD_NODES.clear(); ROAD_EDGES.clear();
    for (int i = 0; i < LAYOUT_NODE_COUNT; i++) {
        const LayoutNode &src = LAYOUT_NODES[i];
        RoadGraphNode n;
        n.x = src.x; n.y = src.y; n.degree = 0;
        n.originalZ = clampd(road_sample_height(n.x, n.y), 45.0, Z_LAND_MAX);
        n.z = n.originalZ; n.iz = (int)floor(n.z + 0.5);
        const int x = road_iclamp((int)floor(n.x + 0.5), 0, VSID - 1);
        const int y = road_iclamp((int)floor(n.y + 0.5), 0, VSID - 1);
        n.fixedPlateau = LAYOUT_PLATEAU[y * VSID + x] != 0;
        n.bridgeEnd = false;
        if (n.fixedPlateau) { n.z = n.originalZ = 50.0; n.iz = 50; }
        ROAD_NODES.push_back(n);
    }
    ROAD_ROUTES_TOTAL = LAYOUT_EDGE_COUNT;
    ROAD_ROUTES_OK = 0;
    for (int i = 0; i < LAYOUT_EDGE_COUNT; i++) {
        const LayoutEdge &src = LAYOUT_EDGES[i];
        RoadGraphEdge e;
        e.a = src.a; e.b = src.b; e.bridge = src.bridge != 0;
        if (e.bridge) {
            RoadGraphNode &a = ROAD_NODES[e.a], &b = ROAD_NODES[e.b];
            a.bridgeEnd = b.bridgeEnd = true;
            a.z = a.originalZ = b.z = b.originalZ = (double)ROAD_BRIDGE_PROFILE_Z;
            a.iz = b.iz = ROAD_BRIDGE_PROFILE_Z;
        }
        e.pts = road_resample(src);
        e.length = road_path_length(e.pts);
        ROAD_NODES[e.a].degree++; ROAD_NODES[e.b].degree++;
        ROAD_EDGES.push_back(e);
    }
    roads_constrain_nodes();
    for (size_t k = 0; k < ROAD_EDGES.size(); k++)
        roads_profile_edge(ROAD_EDGES[k], LAYOUT_EDGES[k]);
    roads_apply_pads();
    for (size_t k = 0; k < ROAD_EDGES.size(); k++) {
        roads_stamp(ROAD_EDGES[k].pts, ROAD_EDGES[k].bridge);
        roads_measure_route(ROAD_EDGES[k].pts);
        if (ROAD_EDGES[k].bridge) {
            bool bridgeOk = false;
            const std::vector<RoadPoint> &pts = ROAD_EDGES[k].pts;
            for (size_t n = 0; n < pts.size(); n++) {
                const int x = road_iclamp((int)floor(pts[n].x + 0.5), 0, VSID - 1);
                const int y = road_iclamp((int)floor(pts[n].y + 0.5), 0, VSID - 1);
                const int i = y * VSID + x;
                if (ROAD_BASE_WATER[i] && ROAD[i] == 2) { bridgeOk = true; break; }
            }
            if (bridgeOk) ROAD_DRAWN_BRIDGES_OK++;
        }
        ROAD_ROUTES_OK++;
        char buf[256];
        snprintf(buf, sizeof(buf), "segment %02d: %.1f blocks, %d samples, nodes %d-%d%s",
                 (int)k, ROAD_EDGES[k].length, (int)ROAD_EDGES[k].pts.size(),
                 ROAD_EDGES[k].a, ROAD_EDGES[k].b, ROAD_EDGES[k].bridge ? ", drawn bridge" : "");
        ROAD_REPORT.push_back(buf);
    }
    roads_finalize();
    free(ROAD_BASE_H); ROAD_BASE_H = NULL;
    free(ROAD_BASE_TOP); ROAD_BASE_TOP = NULL;
    free(ROAD_BASE_WATER); ROAD_BASE_WATER = NULL;
    free(ROAD_BASE_BIOME); ROAD_BASE_BIOME = NULL;
    free(ROAD_D); ROAD_D = NULL;
    free(ROAD_BRIDGE_WATER); ROAD_BRIDGE_WATER = NULL;
    printf("roads: %d/%d segments, %d columns, max grade %.4f, violations %d\n",
           ROAD_ROUTES_OK, ROAD_ROUTES_TOTAL, ROAD_TOTAL, ROAD_MAX_GRADE, ROAD_GRADE_VIOLATIONS);
}

static void roads_write_debug(const char *path) {
    const int P = 512, S = VSID / P;
    std::vector<unsigned char> rgb(P * P * 3);
    const unsigned char colors[5][3] = {
        { 0, 0, 0 }, { 235, 190, 55 }, { 55, 205, 235 }, { 235, 75, 55 }, { 235, 145, 55 }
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
    fprintf(f, "roads: %d/%d drawn segments completed; aligned drawn bridges=%d/4\n",
            ROAD_ROUTES_OK, ROAD_ROUTES_TOTAL, ROAD_DRAWN_BRIDGES_OK);
    for (size_t i = 0; i < ROAD_REPORT.size(); i++) fprintf(f, "%s\n", ROAD_REPORT[i].c_str());
    fprintf(f, "road columns: ground=%d viaduct/bridge=%d tunnel=%d embankment=%d total=%d\n",
            ROAD_COUNTS[1], ROAD_COUNTS[2], ROAD_COUNTS[3], ROAD_COUNTS[4], ROAD_TOTAL);
    fprintf(f, "road works: mountain tunnels=%d viaducts=%d embankments=%d, marsh bridges=%d embankments=%d\n",
            ROAD_MOUNTAIN_TUNNELS, ROAD_MOUNTAIN_VIADUCTS, ROAD_MOUNTAIN_EMBANKMENTS,
            ROAD_MARSH_BRIDGES, ROAD_MARSH_EMBANKMENTS);
    fprintf(f, "road width: %.1f blocks total; dark center %.1f (+3.0), light border outside it\n",
            2.0 * ROAD_RADIUS, 2.0 * ROAD_DARK_RADIUS);
    fprintf(f, "road center recess=%d block; recess errors=%d (plateau remains flat)\n",
            ROAD_CENTER_DROP, ROAD_RECESS_ERRORS);
    fprintf(f, "roadside color: full brown %.0f blocks beyond road edge, then %.0f-block gradient; centerline distances %.0f..%.0f; full/blend columns=%d/%d\n",
            ROAD_COLOR_VERGE, ROAD_COLOR_GRADIENT, ROAD_COLOR_START, ROAD_COLOR_END,
            ROAD_COLOR_FULL, ROAD_COLOR_BLEND);
    fprintf(f, "max road altitude all/mountain=%d/%d; longest land viaduct run=%.1f blocks\n",
            ROAD_MAX_ALT, ROAD_MOUNTAIN_MAX_ALT, ROAD_MAX_VIADUCT_RUN);
    fprintf(f, "tunnel clearance: %d blocks minimum; roof/clearance errors=%d\n",
            ROAD_TUNNEL_CLEARANCE, ROAD_TUNNEL_CLEARANCE_ERRORS);
    fprintf(f, "road max grade: %.6f (limit %.3f), max rise per 8 blocks=%d, 8-block pair violations=%d\n",
            ROAD_MAX_GRADE, ROAD_GRADE_LIMIT, ROAD_MAX_DELTA8, ROAD_GRADE_VIOLATIONS);
    fprintf(f, "shared node constraint errors=%d; graded profile fallbacks=%d\n",
            ROAD_NODE_CONSTRAINT_ERRORS, ROAD_PROFILE_FALLBACKS);
    fprintf(f, "drawn bridge driving surface z min/max over water=%d/%d (target %d: exactly 6 blocks above water)\n",
            ROAD_BRIDGE_CENTER_MIN_Z, ROAD_BRIDGE_CENTER_MAX_Z, ROAD_BRIDGE_CENTER_Z);
    fprintf(f, "drawn bridge light-border profile maximum z=%d (target %d: one block above driving surface)\n",
            ROAD_BRIDGE_MAX_Z, ROAD_BRIDGE_PROFILE_Z);
    fprintf(f, "flat road pads (border/profile level): full 25x25-core columns=%d, transition columns=%d; junction radius=20 blocks\n",
            ROAD_PAD_FULL, ROAD_PAD_BLEND);
    fprintf(f, "plateau flatness errors (target z=50)=%d\n", ROAD_PLATEAU_ERRORS);
    fprintf(f, "road connectivity: %d/%d columns (%.2f%%)\n", ROAD_CONNECTED, ROAD_TOTAL,
            ROAD_TOTAL ? 100.0 * ROAD_CONNECTED / ROAD_TOTAL : 0.0);
}
