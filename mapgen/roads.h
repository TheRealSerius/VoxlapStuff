#pragma once
// Procedural road network for mapgen.cpp. Included after the PNG writer and
// before the VXL writer. Terrain arrays H/TOP/BIOME/WATER are owned by mapgen.

#include <queue>
#include <limits>
#include <functional>

#define ROAD_GRID 4
#define ROAD_GW (VSID / ROAD_GRID)
#define ROAD_GRADE_LIMIT 0.2
#define ROAD_RADIUS 7.0                 // doubled from the original 3.5 blocks
#define ROAD_MOUNTAIN_TUNNEL_Z 165.0    // road stays at or below altitude 90
#define ROAD_TUNNEL_CLEARANCE 9         // minimum free height above the road

static unsigned char *ROAD = NULL;       // 0 none, 1 ground, 2 viaduct, 3 tunnel, 4 embankment
static int *ROAD_Z = NULL;               // road surface z at each road column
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

static int ROAD_ROUTES_OK = 0, ROAD_ROUTES_TOTAL = 0;
static int ROAD_COUNTS[5] = { 0, 0, 0, 0, 0 }; // ground, bridge/viaduct, tunnel, embankment
static int ROAD_MOUNTAIN_TUNNELS = 0, ROAD_MOUNTAIN_VIADUCTS = 0;
static int ROAD_MOUNTAIN_EMBANKMENTS = 0;
static int ROAD_MARSH_BRIDGES = 0, ROAD_MARSH_EMBANKMENTS = 0;
static int ROAD_GRADE_VIOLATIONS = 0;
static int ROAD_TUNNEL_CLEARANCE_ERRORS = 0;
static int ROAD_MAX_DELTA5 = 0;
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

static int road_find_endpoint(int cx, int cy, int radius) {
    int best = -1;
    double bestScore = 1e30;
    const int x0 = std::max(4, ((cx - radius) / ROAD_GRID) * ROAD_GRID);
    const int x1 = std::min(VSID - 4, ((cx + radius) / ROAD_GRID) * ROAD_GRID);
    const int y0 = std::max(4, ((cy - radius) / ROAD_GRID) * ROAD_GRID);
    const int y1 = std::min(VSID - 4, ((cy + radius) / ROAD_GRID) * ROAD_GRID);
    for (int y = y0; y <= y1; y += ROAD_GRID) {
        for (int x = x0; x <= x1; x += ROAD_GRID) {
            const int i = y * VSID + x;
            if (ROAD_BASE_WATER[i]) continue;
            const int h = ROAD_BASE_H[i];
            int slope = 0;
            slope = std::max(slope, abs(h - ROAD_BASE_H[i - 1]));
            slope = std::max(slope, abs(h - ROAD_BASE_H[i + 1]));
            slope = std::max(slope, abs(h - ROAD_BASE_H[i - VSID]));
            slope = std::max(slope, abs(h - ROAD_BASE_H[i + VSID]));
            double score = hypot((double)(x - cx), (double)(y - cy)) +
                           slope * 35.0 + abs(h - 225) * 0.8;
            if (h < 110) score += 500.0;
            if (score < bestScore) { bestScore = score; best = i; }
        }
    }
    return best;
}

// A* on a 4-block grid. Slope/water/mountain costs shape the horizontal
// path; the exact 1/5 grade is enforced later on the full-resolution profile.
static std::vector<int> road_astar(int start, int goal) {
    const int N = ROAD_GW * ROAD_GW;
    const int sx = (start % VSID) / ROAD_GRID, sy = (start / VSID) / ROAD_GRID;
    const int gx = (goal % VSID) / ROAD_GRID, gy = (goal / VSID) / ROAD_GRID;
    const int s = sy * ROAD_GW + sx, g = gy * ROAD_GW + gx;
    std::vector<double> dist(N, std::numeric_limits<double>::infinity());
    std::vector<int> came(N, -1);
    std::vector<unsigned char> closed(N, 0);
    typedef std::pair<double, int> QE;
    std::priority_queue<QE, std::vector<QE>, std::greater<QE> > open;
    dist[s] = 0.0;
    open.push(QE(0.0, s));
    const int dx[8] = { 1, -1, 0, 0, 1, 1, -1, -1 };
    const int dy[8] = { 0, 0, 1, -1, 1, -1, 1, -1 };
    while (!open.empty()) {
        const int cur = open.top().second;
        open.pop();
        if (closed[cur]) continue;
        if (cur == g) break;
        closed[cur] = 1;
        const int cx = cur % ROAD_GW, cy = cur / ROAD_GW;
        const int ci = (cy * ROAD_GRID) * VSID + cx * ROAD_GRID;
        for (int d = 0; d < 8; d++) {
            const int nx = cx + dx[d], ny = cy + dy[d];
            if (nx < 0 || ny < 0 || nx >= ROAD_GW || ny >= ROAD_GW) continue;
            const int ni = ny * ROAD_GW + nx;
            if (closed[ni]) continue;
            const int fi = (ny * ROAD_GRID) * VSID + nx * ROAD_GRID;
            const double step = (d < 4 ? 4.0 : 4.0 * sqrt(2.0));
            const int dh = abs(ROAD_BASE_H[fi] - ROAD_BASE_H[ci]);
            double cost = step + dh * dh * 1.8 + std::max(0, dh - 2) * 25.0;
            if (ROAD_BASE_WATER[fi]) {
                const int waterBiome = ROAD_BASE_BIOME[fi];
                // Marsh channels are meant to be bridged; avoid only long sea
                // crossings. The old uniform penalty caused huge coastal detours.
                if (waterBiome == 4) cost += 30.0;
                else if (waterBiome == 6) cost += 900.0;
                else cost += 220.0;
            }
            if (ROAD_BASE_H[fi] < 110) cost += 150.0;
            if (ROAD[fi]) cost *= 0.70;
            const double nd = dist[cur] + cost;
            if (nd < dist[ni]) {
                dist[ni] = nd;
                came[ni] = cur;
                const double hx = abs(nx - gx) * ROAD_GRID;
                const double hy = abs(ny - gy) * ROAD_GRID;
                open.push(QE(nd + hypot(hx, hy) * 0.65, ni));
            }
        }
    }
    std::vector<int> path;
    if (came[g] < 0 && s != g) return path;
    for (int cur = g; cur >= 0; cur = came[cur]) {
        const int x = (cur % ROAD_GW) * ROAD_GRID;
        const int y = (cur / ROAD_GW) * ROAD_GRID;
        path.push_back(y * VSID + x);
        if (cur == s) break;
    }
    std::reverse(path.begin(), path.end());
    return path;
}

struct RoadPoint { double x, y, s, z; int iz; };
static double road_sample_height(double x, double y) {
    x = clampd(x, 0.0, VSID - 1.001);
    y = clampd(y, 0.0, VSID - 1.001);
    const int x0 = (int)x, y0 = (int)y, x1 = x0 + 1, y1 = y0 + 1;
    const double fx = x - x0, fy = y - y0;
    const double a = ROAD_BASE_H[y0 * VSID + x0] * (1 - fx) + ROAD_BASE_H[y0 * VSID + x1] * fx;
    const double b = ROAD_BASE_H[y1 * VSID + x0] * (1 - fx) + ROAD_BASE_H[y1 * VSID + x1] * fx;
    return a * (1 - fy) + b * fy;
}

static std::vector<RoadPoint> road_profile(const std::vector<int> &path, double *routeMaxGrade,
                                           bool mountainTunnel = false) {
    std::vector<RoadPoint> p;
    for (size_t i = 0; i < path.size(); i++) {
        RoadPoint q = { (double)(path[i] % VSID), (double)(path[i] / VSID), 0, 0, 0 };
        p.push_back(q);
    }
    if (mountainTunnel && p.size() > 2) {
        // Keep the mountain tunnel centerline rectilinear: merge only exactly
        // collinear A* grid steps, without Chaikin rounding or shortcut cuts.
        // Other roads retain their smoothed, natural curves.
        std::vector<RoadPoint> q;
        q.push_back(p.front());
        for (size_t i = 1; i + 1 < p.size(); i++) {
            const double ax = p[i].x - p[i - 1].x, ay = p[i].y - p[i - 1].y;
            const double bx = p[i + 1].x - p[i].x, by = p[i + 1].y - p[i].y;
            const double cross = ax * by - ay * bx;
            const double dot = ax * bx + ay * by;
            if (fabs(cross) > 1e-9 || dot <= 0.0) q.push_back(p[i]);
        }
        q.push_back(p.back());
        p.swap(q);
    } else {
        // Two Chaikin passes remove grid zigzags on ordinary roads.
        for (int pass = 0; pass < 2 && p.size() > 2; pass++) {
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
    // Resample to at most one block between points and compute distance s.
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
    // Smooth the desired ground profile over a 25-block window.
    std::vector<double> smooth(r.size(), 0.0);
    for (size_t i = 0; i < r.size(); i++) {
        const int a = std::max(0, (int)i - 12), b = std::min((int)r.size() - 1, (int)i + 12);
        double sum = 0.0;
        for (int j = a; j <= b; j++) sum += r[j].z;
        smooth[i] = sum / (b - a + 1);
    }
    // Upper z caps for the northern plateaus. The cap is propagated along
    // the route at the grade limit so the quantized profile can approach it
    // without a last-minute step that would break the 1/5 constraint.
    std::vector<double> northCap(r.size(), 255.0);
    for (size_t i = 0; i < r.size(); i++) {
        const int x = road_iclamp((int)floor(r[i].x + 0.5), 0, VSID - 1);
        const int y = road_iclamp((int)floor(r[i].y + 0.5), 0, VSID - 1);
        // Cap the whole stamped width near northern biomes, including edges.
        bool northNear = false;
        for (int yy = std::max(0, y - 7); yy <= std::min(VSID - 1, y + 7) && !northNear; yy++)
            for (int xx = std::max(0, x - 7); xx <= std::min(VSID - 1, x + 7); xx++) {
                const int b = ROAD_BASE_BIOME[yy * VSID + xx];
                if (b == 1 || b == 2) { northNear = true; break; }
            }
        // Two blocks of margin keep the stamped width at z<=215 even when
        // the one-block quantization is between two allowed steps.
        if (northNear) northCap[i] = 213.0;
        // Voxlap z grows downwards: max(z,165) limits altitude to 90.
        // Apply it wherever terrain is high, including biome overlaps, so no
        // ordinary route can climb over a summit outside the mountain id.
        if (smooth[i] < ROAD_MOUNTAIN_TUNNEL_Z)
            smooth[i] = ROAD_MOUNTAIN_TUNNEL_Z;
    }
    for (size_t i = 1; i < r.size(); i++)
        northCap[i] = std::min(northCap[i], northCap[i - 1] +
                               ROAD_GRADE_LIMIT * (r[i].s - r[i - 1].s));
    for (size_t i = r.size() - 1; i-- > 0;)
        northCap[i] = std::min(northCap[i], northCap[i + 1] +
                               ROAD_GRADE_LIMIT * (r[i + 1].s - r[i].s));
    for (size_t i = 0; i < r.size(); i++)
        smooth[i] = std::min(smooth[i], northCap[i]);
    // Quantize as one-block steps separated by at least five blocks. Comparing
    // every pair closer than five blocks would incorrectly forbid any step and
    // force the whole route to remain perfectly flat.
    int current = road_iclamp((int)floor(smooth[0] + 0.5), 1, Z_LAND_MAX);
    current = std::min(current, (int)floor(northCap[0] + 0.5));
    double lastChange = 0.0;
    r[0].iz = current;
    for (size_t i = 1; i < r.size(); i++) {
        int desired = road_iclamp((int)floor(smooth[i] + 0.5), 1, Z_LAND_MAX);
        desired = std::min(desired, (int)floor(northCap[i] + 0.5));
        desired = road_iclamp(desired, current - 1, current + 1);
        if (desired != current && r[i].s - lastChange >= 5.0) {
            current = desired;
            lastChange = r[i].s;
        }
        r[i].iz = current;
    }

    // Verify exact five-block windows on the stepped profile, both at samples
    // and between samples. A rise of one block per window gives grade 0.2.
    *routeMaxGrade = 0.0;
    int routeMaxDelta5 = 0;
    for (size_t i = 0; i < r.size(); i++) {
        for (int part = 0; part < 2; part++) {
            if (part == 1 && i + 1 == r.size()) continue;
            const double end = part == 0 ? r[i].s : (r[i].s + r[i + 1].s) * 0.5;
            if (end < 5.0) continue;
            const double start = end - 5.0;
            size_t lo = 0, hi = r.size();
            while (lo < hi) {
                const size_t mid = (lo + hi) / 2;
                if (r[mid].s <= start) lo = mid + 1; else hi = mid;
            }
            if (lo == 0) continue;
            const int dz = abs(r[i].iz - r[lo - 1].iz);
            routeMaxDelta5 = std::max(routeMaxDelta5, dz);
            if (dz > 1) ROAD_GRADE_VIOLATIONS++;
        }
    }
    *routeMaxGrade = routeMaxDelta5 / 5.0;
    ROAD_MAX_GRADE = std::max(ROAD_MAX_GRADE, *routeMaxGrade);
    ROAD_MAX_DELTA5 = std::max(ROAD_MAX_DELTA5, routeMaxDelta5);
    return r;
}

static void roads_stamp(const std::vector<RoadPoint> &pts) {
    for (size_t k = 0; k < pts.size(); k++) {
        const int cx = (int)floor(pts[k].x + 0.5), cy = (int)floor(pts[k].y + 0.5);
        for (int dy = -8; dy <= 8; dy++) {
            for (int dx = -8; dx <= 8; dx++) {
                const int x = cx + dx, y = cy + dy;
                if (x < 1 || y < 1 || x >= VSID - 1 || y >= VSID - 1) continue;
                const double d = hypot((double)dx, (double)dy);
                if (d > ROAD_RADIUS) continue;
                const int i = y * VSID + x;
                if (d >= ROAD_D[i]) continue;
                const int ground = ROAD_BASE_H[i];
                const int rz = road_iclamp(pts[k].iz, 1, Z_LAND_MAX);
                const int fill = ground - rz; // positive: road above terrain
                const int cut = rz - ground;  // positive: road below terrain
                int kind = 1;
                const bool marsh = ROAD_BASE_BIOME[i] == 4;
                if (ROAD_BASE_WATER[i] && fill > 1) kind = 2; // bridge over water
                else if (marsh && fill > 1) kind = 4;         // low marsh embankment
                else if (fill > 20) kind = 4;                 // solid land embankment, not a long viaduct
                else if (cut >= ROAD_TUNNEL_CLEARANCE + 1) kind = 3; // roofed tunnel, 9-block clearance

                ROAD_D[i] = (float)d;
                ROAD_Z[i] = rz;
                ROAD[i] = (unsigned char)kind;
                road_clear_overlay(i);
                H[i] = ground;
                TOP[i] = ROAD_BASE_TOP[i];
                WATER[i] = ROAD_BASE_WATER[i];
                BIOME[i] = ROAD_BASE_BIOME[i];
                const unsigned asphalt = d <= 4.70 ? road_rgb(65, 65, 71) : road_rgb(110, 105, 88);

                if (kind == 1 || kind == 4) {
                    // Ground road or solid marsh/mountain embankment.
                    H[i] = rz;
                    TOP[i] = asphalt;
                    if (ROAD_BASE_WATER[i]) { WATER[i] = 0; BIOME[i] = 0; }
                } else if (kind == 2) {
                    RoadOverlay &ov = road_overlay_for(i);
                    ov.roadZ = rz;
                    ov.roadColor = asphalt;
                    ov.groundColor = ROAD_BASE_TOP[i];
                    RoadInterval deck = { rz, rz + 1, road_rgb(105, 105, 100) };
                    ov.add.push_back(deck);
                    // Slim pillars every 18 blocks, down to land or bottom water.
                    if (d < 1.3 && ((int)floor(pts[k].s) % 18 == 0) && ground >= rz + 2) {
                        RoadInterval pillar = { rz + 2, std::min(ground, MAXZ - 1), road_rgb(119, 114, 105) };
                        ov.add.push_back(pillar);
                    }
                    TOP[i] = asphalt; // top PNG shows the deck, CSV keeps ground H
                } else {
                    RoadOverlay &ov = road_overlay_for(i);
                    ov.roadZ = rz;
                    ov.roadColor = asphalt;
                    ov.groundColor = ROAD_BASE_TOP[i];
                    RoadInterval air = { rz - ROAD_TUNNEL_CLEARANCE, rz - 1, 0 };
                    ov.cut.push_back(air); // 9 free blocks above the road surface
                    TOP[i] = ROAD_BASE_TOP[i]; // terrain remains visible above tunnel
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
            if (biome == 3) ROAD_MOUNTAIN_MAX_ALT = std::max(ROAD_MOUNTAIN_MAX_ALT, altitude);
        }
        const bool landViaduct = ROAD[i] == 2 && !ROAD_BASE_WATER[i] && biome != 4;
        if (landViaduct) {
            if (k) viaductRun += hypot(pts[k].x - pts[k - 1].x, pts[k].y - pts[k - 1].y);
            ROAD_MAX_VIADUCT_RUN = std::max(ROAD_MAX_VIADUCT_RUN, viaductRun);
        } else {
            viaductRun = 0.0;
        }
    }
}

static void roads_finalize() {
    const int N = VSID * VSID;
    ROAD_TOTAL = 0;
    int start = -1;
    for (int i = 0; i < N; i++) {
        if (!ROAD[i]) continue;
        const int biome = ROAD_BASE_BIOME[i], kind = ROAD[i];
        // Final dominant-biome safety net after all overlapping routes have
        // been stamped. Only solid ground/embankment columns can need it;
        // tunnel and bridge columns retain their base terrain height.
        if (!ROAD_BASE_WATER[i] && (biome == 1 || biome == 2) && H[i] > 215) {
            H[i] = 215;
            if (kind == 1 || kind == 4) ROAD_Z[i] = 215;
        }
        // A roofed tunnel needs solid rock at rz-10 above its 9 air blocks.
        if (kind == 3 && ROAD_BASE_H[i] > ROAD_Z[i] - ROAD_TUNNEL_CLEARANCE - 1)
            ROAD_TUNNEL_CLEARANCE_ERRORS++;
        ROAD_TOTAL++;
        ROAD_COUNTS[ROAD[i]]++;
        if (biome == 3 && kind == 3) ROAD_MOUNTAIN_TUNNELS++;
        if (biome == 3 && kind == 2) ROAD_MOUNTAIN_VIADUCTS++;
        if (biome == 3 && kind == 4) ROAD_MOUNTAIN_EMBANKMENTS++;
        if (biome == 4 && kind == 2) ROAD_MARSH_BRIDGES++;
        if (biome == 4 && kind == 4) ROAD_MARSH_EMBANKMENTS++;
        if (start < 0) start = i;
        if (ROAD_OVID[i]) {
            ROAD_SPECIAL[i] = 1;
            if (i % VSID > 0) ROAD_SPECIAL[i - 1] = 1;
            if (i % VSID < VSID - 1) ROAD_SPECIAL[i + 1] = 1;
            if (i >= VSID) ROAD_SPECIAL[i - VSID] = 1;
            if (i + VSID < N) ROAD_SPECIAL[i + VSID] = 1;
        }
    }
    // Flood-fill the actual stamped road cells to verify network connectivity.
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
    ROAD_BASE_H = (int *)malloc(sizeof(int) * N);
    ROAD_BASE_TOP = (unsigned *)malloc(sizeof(unsigned) * N);
    ROAD_BASE_WATER = (unsigned char *)malloc(N);
    ROAD_BASE_BIOME = (unsigned char *)malloc(N);
    if (!ROAD || !ROAD_Z || !ROAD_D || !ROAD_OVID || !ROAD_SPECIAL ||
        !ROAD_BASE_H || !ROAD_BASE_TOP || !ROAD_BASE_WATER || !ROAD_BASE_BIOME) {
        fprintf(stderr, "roads: out of memory\n"); exit(1);
    }
    for (int i = 0; i < N; i++) {
        ROAD_D[i] = 1e30f;
        ROAD_BASE_H[i] = H[i];
        ROAD_BASE_TOP[i] = TOP[i];
        ROAD_BASE_WATER[i] = WATER[i];
        ROAD_BASE_BIOME[i] = BIOME[i];
    }
    // Shared graph nodes prevent separate endpoint searches from leaving
    // disconnected spurs. Every biome node has at least two through-connections.
    const int village = road_find_endpoint(1024, 1780, 240);
    const int city = road_find_endpoint(480, 480, 240);
    const int military = road_find_endpoint(1560, 480, 240);
    const int marsh = road_find_endpoint(320, 1150, 300);
    const int industrial = road_find_endpoint(1020, 1120, 220);
    const int mountainSouth = road_find_endpoint(1780, 1380, 140);
    const int coastEast = road_find_endpoint(1580, 1720, 180);
    const int coastCenter = road_find_endpoint(1024, 1810, 180);
    const int coastWest = road_find_endpoint(480, 1720, 180);
    // Alternating east/west waypoints force real switchbacks across the range.
    const int lacet1 = road_find_endpoint(1720, 680, 100);
    const int lacet2 = road_find_endpoint(1940, 820, 100);
    const int lacet3 = road_find_endpoint(1650, 960, 100);
    const int lacet4 = road_find_endpoint(1930, 1130, 100);
    const int lacet5 = road_find_endpoint(1640, 1270, 100);

    ROAD_ROUTES_TOTAL = 6;
    auto addRoute = [&](const char *name, const std::vector<int>& nodes, bool mountainTunnel) {
        bool ok = nodes.size() >= 2;
        for (size_t k = 0; k < nodes.size(); k++) if (nodes[k] < 0) ok = false;
        std::vector<int> path;
        for (size_t seg = 0; ok && seg + 1 < nodes.size(); seg++) {
            std::vector<int> part = road_astar(nodes[seg], nodes[seg + 1]);
            if (part.empty()) { ok = false; break; }
            const size_t first = path.empty() ? 0 : 1;
            for (size_t k = first; k < part.size(); k++) path.push_back(part[k]);
        }
        if (!ok || path.size() < 2) {
            char buf[256]; snprintf(buf, sizeof(buf), "route %s: endpoint or A* failed", name);
            ROAD_REPORT.push_back(buf);
            return;
        }
        double routeGrade = 0.0;
        std::vector<RoadPoint> pts = road_profile(path, &routeGrade, mountainTunnel);
        roads_stamp(pts);
        roads_measure_route(pts);
        ROAD_ROUTES_OK++;
        char buf[256];
        snprintf(buf, sizeof(buf), "route %s: %.1f blocks, %d samples, max grade %.4f",
                 name, pts.back().s, (int)pts.size(), routeGrade);
        ROAD_REPORT.push_back(buf);
    };

    addRoute("village-city", { village, city }, false);
    addRoute("city-military", { city, military }, false);
    addRoute("city-industrial", { city, industrial }, false);
    addRoute("industrial-village", { industrial, village }, false);
    addRoute("military-mountain-lacets",
             { military, lacet1, lacet2, lacet3, lacet4, lacet5, mountainSouth }, true);
    addRoute("coastal-mountain-marsh-industrial",
             { mountainSouth, coastEast, coastCenter, coastWest, marsh, industrial }, false);
    roads_finalize();
    free(ROAD_BASE_H); ROAD_BASE_H = NULL;
    free(ROAD_BASE_TOP); ROAD_BASE_TOP = NULL;
    free(ROAD_BASE_WATER); ROAD_BASE_WATER = NULL;
    free(ROAD_BASE_BIOME); ROAD_BASE_BIOME = NULL;
    free(ROAD_D); ROAD_D = NULL;
    printf("roads: %d/%d routes, %d columns, max grade %.4f, violations %d\n",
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
    fprintf(f, "roads: %d/%d routes completed\n", ROAD_ROUTES_OK, ROAD_ROUTES_TOTAL);
    for (size_t i = 0; i < ROAD_REPORT.size(); i++) fprintf(f, "%s\n", ROAD_REPORT[i].c_str());
    fprintf(f, "road columns: ground=%d viaduct/bridge=%d tunnel=%d embankment=%d total=%d\n",
            ROAD_COUNTS[1], ROAD_COUNTS[2], ROAD_COUNTS[3], ROAD_COUNTS[4], ROAD_TOTAL);
    fprintf(f, "road works: mountain tunnels=%d viaducts=%d embankments=%d, marsh bridges=%d embankments=%d\n",
            ROAD_MOUNTAIN_TUNNELS, ROAD_MOUNTAIN_VIADUCTS, ROAD_MOUNTAIN_EMBANKMENTS,
            ROAD_MARSH_BRIDGES, ROAD_MARSH_EMBANKMENTS);
    fprintf(f, "road width: %.1f blocks; max road altitude all/mountain=%d/%d; longest land viaduct run=%.1f blocks\n",
            2.0 * ROAD_RADIUS, ROAD_MAX_ALT, ROAD_MOUNTAIN_MAX_ALT, ROAD_MAX_VIADUCT_RUN);
    fprintf(f, "tunnel clearance: %d blocks minimum; roof/clearance errors=%d; mountain centerline=straight grid segments\n",
            ROAD_TUNNEL_CLEARANCE, ROAD_TUNNEL_CLEARANCE_ERRORS);
    fprintf(f, "road max grade: %.6f (limit %.2f), max rise per 5 blocks=%d, 5-block window violations=%d\n",
            ROAD_MAX_GRADE, ROAD_GRADE_LIMIT, ROAD_MAX_DELTA5, ROAD_GRADE_VIOLATIONS);
    fprintf(f, "road connectivity: %d/%d columns (%.2f%%)\n", ROAD_CONNECTED, ROAD_TOTAL,
            ROAD_TOTAL ? 100.0 * ROAD_CONNECTED / ROAD_TOTAL : 0.0);
}
