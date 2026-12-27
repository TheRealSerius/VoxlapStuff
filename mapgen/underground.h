#pragma once
// Independent procedural undergrounds for mapgen.cpp. Included after roads.h.
// Voxlap z grows downwards: tunnels have at least five air blocks and a solid floor.

#define UG_FLOOR 252
#define UG_GRID 16
#define UG_GW (VSID / UG_GRID)

struct UgInterval { int z0, z1; };
struct UgColumn {
    int index;
    int floorZ;
    int airTop;
    unsigned color;
    unsigned char kind; // 1 metro, 2 lab, 3 mine, 5..7 stairs
    unsigned char feature; // 0 tunnel, 1 station/hub, 2 experiment, 3 hangar, 4 mine room
    unsigned char walk;
    std::vector<UgInterval> cut;
    UgColumn() : index(-1), floorZ(-1), airTop(MAXZ), color(0), kind(0), feature(0), walk(0) {}
};

static int *UG_ID = NULL;                 // column index -> UG_COLS index + 1
static unsigned char *UG_SPECIAL = NULL; // multi-span VXL column or neighbor
static unsigned char *UG_OK = NULL;      // walkable clearance verified
static std::vector<UgColumn> UG_COLS;
static std::vector<std::string> UG_REPORT;
static int UG_WALK_TOTAL = 0, UG_WALK_REACHED = 0, UG_CLEARANCE_ERRORS = 0;
static int UG_MAX_STEP = 0, UG_ENTRANCES_REACHED = 0, UG_CONFLICTS = 0, UG_STEP_ERRORS = 0;
static int UG_NET_TOTAL[3] = { 0, 0, 0 }, UG_NET_REACHED[3] = { 0, 0, 0 };
static int UG_NET_CLEARANCE[3] = { 0, 0, 0 };
static int UG_MIN_AIR = MAXZ, UG_MAX_AIR = 0;
static int UG_CONNECTED = 0;
static int UG_HUB[3] = { -1, -1, -1 };
static int UG_ENTRANCE[3][3] = { { 0, 0, 0 }, { 0, 0, 0 }, { 0, 0, 0 } };

static UgColumn *ug_find_column(int i) {
    if (!UG_ID || !UG_ID[i]) return NULL;
    return &UG_COLS[UG_ID[i] - 1];
}
static int ug_network(int kind) {
    if (kind >= 1 && kind <= 3) return kind - 1;
    if (kind >= 5 && kind <= 7) return kind - 5;
    return -1;
}
static UgColumn &ug_column_for(int i) {
    if (!UG_ID[i]) {
        UG_ID[i] = (int)UG_COLS.size() + 1;
        UG_COLS.push_back(UgColumn());
        UG_COLS.back().index = i;
    }
    return UG_COLS[UG_ID[i] - 1];
}

// Hooks called by the road/VXL multi-span writer.
static bool ug_writer_needed(int i) {
    return UG_SPECIAL && UG_SPECIAL[i];
}
static void ug_apply_solid(int i, int z, bool *solid) {
    UgColumn *c = ug_find_column(i);
    if (!c) return;
    for (size_t k = 0; k < c->cut.size(); k++)
        if (z >= c->cut[k].z0 && z <= c->cut[k].z1) { *solid = false; return; }
}
static unsigned ug_scale_color(unsigned c, unsigned num, unsigned den) {
    const unsigned r = ((c >> 16) & 255) * num / den;
    const unsigned g = ((c >> 8) & 255) * num / den;
    const unsigned b = (c & 255) * num / den;
    return (r << 16) | (g << 8) | b;
}
static bool ug_color_xy(int i, int z, unsigned *color) {
    UgColumn *c = ug_find_column(i);
    if (!c) return false;
    bool nearCut = false;
    for (size_t k = 0; k < c->cut.size(); k++) {
        if (z >= c->cut[k].z0 - 1 && z <= c->cut[k].z1 + 1) { nearCut = true; break; }
    }
    if (!nearCut) return false;
    const int x = i % VSID, y = i / VSID;
    const int network = ug_network(c->kind);
    const bool floor = c->walk && z == c->floorZ;
    unsigned base = c->color;

    if (network == 1) {
        // Secret lab: white/light-grey walls and a real black/white floor checker.
        if (floor) base = ((x + y) & 1) ? 0xd8d8d8 : 0x30343a;
        else {
            base = ug_scale_color(base, 7, 8);
            if (c->feature == 2 && z == c->airTop - 1) base = 0x75c9d4;
            if (c->feature == 3 && z == c->airTop - 1) base = 0x8d99a6;
        }
    } else if (network == 2) {
        // Mine: stone walls/floor, brown vertical posts and ceiling beams.
        if (floor) base = 0x4a4640;
        else {
            base = ug_scale_color(0x77736b, 4, 5);
            if (z >= c->airTop && z < c->floorZ && (x + y) % 12 == 0) base = 0x6a4326;
            if (z == c->airTop - 1 && (x + y) % 8 < 2) base = 0x5b3a22;
        }
    } else {
        // Metro: dark tunnel floor, light station platforms and blue-grey ceilings.
        if (floor) base = c->feature == 1 ? 0x9a9a92 : 0x3f4448;
        else {
            base = ug_scale_color(base, 4, 5);
            if (c->feature == 1 && z == c->airTop - 1) base = 0x9fb7c9;
        }
    }
    *color = base;
    return true;
}

static void ug_cut(int i, int z0, int z1) {
    if (z0 < 0) z0 = 0;
    if (z1 >= MAXZ) z1 = MAXZ - 1;
    if (z0 > z1) return;
    // Record the requested ceiling now. The actual cut is rebuilt once after
    // the final floor is known, so overlapping stamps cannot cut a final floor.
    UgColumn &c = ug_column_for(i);
    c.airTop = std::min(c.airTop, z0);
}
static void ug_walk(int i, int floorZ, unsigned color, int kind) {
    ug_cut(i, floorZ - 5, floorZ - 1);
    UgColumn &c = ug_column_for(i);
    // Overlap between successive stamps of the same staircase is normal.
    // Only different networks crossing at incompatible floors are conflicts.
    if (c.walk && c.floorZ != floorZ && c.kind != kind) UG_CONFLICTS++;
    if (!c.walk) c.feature = 0;
    c.floorZ = floorZ;
    c.color = color;
    c.kind = (unsigned char)kind;
    c.walk = 1;
}
static void ug_disc(int cx, int cy, int floorZ, unsigned color, int kind) {
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++) {
            const int x = cx + dx, y = cy + dy;
            if (x < 1 || y < 1 || x >= VSID - 1 || y >= VSID - 1) continue;
            ug_walk(y * VSID + x, floorZ, color, kind);
        }
}
static void ug_line(int x0, int y0, int x1, int y1, int floorZ, unsigned color, int kind) {
    const int n = std::max(abs(x1 - x0), abs(y1 - y0));
    if (n == 0) { ug_disc(x0, y0, floorZ, color, kind); return; }
    for (int k = 0; k <= n; k++) {
        const int x = (int)floor(x0 + (x1 - x0) * (double)k / n + 0.5);
        const int y = (int)floor(y0 + (y1 - y0) * (double)k / n + 0.5);
        ug_disc(x, y, floorZ, color, kind);
    }
}
static void ug_wide_disc(int cx, int cy, int radius, int floorZ,
                         unsigned color, int kind, int airTop) {
    for (int dy = -radius; dy <= radius; dy++)
        for (int dx = -radius; dx <= radius; dx++) {
            if (dx * dx + dy * dy > radius * radius) continue;
            const int x = cx + dx, y = cy + dy;
            if (x < 1 || y < 1 || x >= VSID - 1 || y >= VSID - 1) continue;
            const int i = y * VSID + x;
            ug_cut(i, airTop, floorZ - 1);
            ug_walk(i, floorZ, color, kind);
        }
}
static void ug_wide_line(int x0, int y0, int x1, int y1, int floorZ,
                         unsigned color, int kind, int airTop, int radius) {
    const int n = std::max(abs(x1 - x0), abs(y1 - y0));
    if (n == 0) { ug_wide_disc(x0, y0, radius, floorZ, color, kind, airTop); return; }
    for (int k = 0; k <= n; k++) {
        const int x = (int)floor(x0 + (x1 - x0) * (double)k / n + 0.5);
        const int y = (int)floor(y0 + (y1 - y0) * (double)k / n + 0.5);
        ug_wide_disc(x, y, radius, floorZ, color, kind, airTop);
    }
}
static void ug_room(int cx, int cy, int hx, int hy, int airTop,
                    int floorZ, unsigned color, int kind, int feature) {
    for (int y = cy - hy; y <= cy + hy; y++)
        for (int x = cx - hx; x <= cx + hx; x++) {
            if (x < 1 || y < 1 || x >= VSID - 1 || y >= VSID - 1) continue;
            const int i = y * VSID + x;
            ug_cut(i, airTop, floorZ - 1);
            ug_walk(i, floorZ, color, kind);
            ug_column_for(i).feature = (unsigned char)feature;
        }
}

static int ug_find_site(int cx, int cy, int radius, int biome) {
    int best = -1;
    double bestScore = 1e30;
    for (int y = std::max(8, cy - radius); y <= std::min(VSID - 9, cy + radius); y += 8) {
        for (int x = std::max(8, cx - radius); x <= std::min(VSID - 9, cx + radius); x += 8) {
            const int i = y * VSID + x;
            if (WATER[i] || H[i] < 205 || H[i] > 240) continue;
            double score = hypot((double)(x - cx), (double)(y - cy)) * 0.25
                         + abs(H[i] - 226) * 3.0;
            if (BIOME[i] != biome) score += 5000.0;
            for (int dy = -2; dy <= 2; dy++)
                for (int dx = -2; dx <= 2; dx++)
                    if (ROAD[i + dy * VSID + dx]) score += 200.0;
            if (score < bestScore) { bestScore = score; best = i; }
        }
    }
    return best;
}

struct UgStairPoint { int x, y, floorZ; };
static bool ug_build_stairs(int hub, int variant, int network) {
    const int hx = hub % VSID, hy = hub / VSID;
    const int dx[8] = { 1, 1, 0, -1, -1, -1, 0, 1 };
    const int dy[8] = { 0, 1, 1, 1, 0, -1, -1, -1 };
    std::vector<UgStairPoint> best;
    int bestDir = -1;
    for (int k = 0; k < 8; k++) {
        const int d = (k + variant) & 7;
        // Diagonal directions are normalized to keep one-block sampling.
        const double len = (dx[d] && dy[d]) ? sqrt(2.0) : 1.0;
        const int sx = dx[d], sy = dy[d];
        std::vector<UgStairPoint> path;
        for (int step = 0; step <= 180; step++) {
            // Grid steps avoid duplicate columns on diagonals. Distance along
            // the staircase remains normalized, so the grade stays 1 per 2.
            const double distance = step * len;
            const int floorZ = UG_FLOOR - (distance > 24.0 ? (int)((distance - 24.0) / 2.0) : 0);
            if (floorZ < 196) break;
            const int x = hx + sx * step;
            const int y = hy + sy * step;
            if (x < 2 || y < 2 || x >= VSID - 2 || y >= VSID - 2) break;
            bool ok = true;
            for (int yy = -1; yy <= 1 && ok; yy++)
                for (int xx = -1; xx <= 1; xx++) {
                    const int i = (y + yy) * VSID + x + xx;
                    if (WATER[i] || ROAD[i] || H[i] > floorZ) { ok = false; break; }
                    if (distance > 24.0) {
                        UgColumn *existing = ug_find_column(i);
                        if (existing && existing->walk) { ok = false; break; }
                    }
                }
            if (!ok) break;
            UgStairPoint p = { x, y, floorZ };
            path.push_back(p);
            if (step >= 8 && H[y * VSID + x] == floorZ && floorZ >= 205 && floorZ <= 240) {
                if (best.empty() || path.size() < best.size()) { best = path; bestDir = d; }
                break;
            }
        }
    }
    if (best.empty()) return false;
    const unsigned colors[3] = { 0x707880, 0x9a9a88, 0x8a6848 };
    for (size_t k = 0; k < best.size(); k++)
        ug_disc(best[k].x, best[k].y, best[k].floorZ, colors[network], 5 + network);
    UG_ENTRANCE[network][0] = best.back().x;
    UG_ENTRANCE[network][1] = best.back().y;
    UG_ENTRANCE[network][2] = best.back().floorZ;
    char buf[256];
    snprintf(buf, sizeof(buf), "underground network %d: entrance %d,%d floor z=%d, stairs %d samples (dir %d)",
             network + 1, best.back().x, best.back().y, best.back().floorZ,
             (int)best.size(), bestDir);
    UG_REPORT.push_back(buf);
    return true;
}

static void ug_build_metro(int hub) {
    const int x = hub % VSID, y = hub / VSID;
    const unsigned c = 0x707880, station = 0x8799a8;
    // Wide 5-block tunnels, 7 blocks high; central station is 16 blocks high.
    ug_room(x, y, 16, 12, 236, UG_FLOOR, c, 1, 1);
    const int dx[4] = { 1, 0, -1, 0 }, dy[4] = { 0, 1, 0, -1 };
    int ex[4], ey[4];
    for (int d = 0; d < 4; d++) {
        ex[d] = x + dx[d] * 125; ey[d] = y + dy[d] * 125;
        ug_wide_line(x, y, ex[d], ey[d], UG_FLOOR, c, 1, 245, 2);
        ug_room(ex[d], ey[d], 10, 8, 240, UG_FLOOR, station, 1, 1);
    }
    for (int d = 0; d < 4; d++) {
        const int n = (d + 1) & 3;
        ug_wide_line(ex[d], ey[d], ex[n], ey[n], UG_FLOOR, c, 1, 245, 2);
    }
}
static void ug_build_lab(int hub) {
    const int x = hub % VSID, y = hub / VSID;
    const unsigned c = 0xc9ccc9, experiment = 0xb8d4d4, hangar = 0xb0b4b8;
    ug_room(x, y, 18, 14, 238, UG_FLOOR, c, 2, 1);
    const int dx[4] = { 1, -1, 0, 0 }, dy[4] = { 0, 0, 1, -1 };
    for (int d = 0; d < 4; d++) {
        const int ex = x + dx[d] * 100, ey = y + dy[d] * 100;
        ug_line(x, y, ex, ey, UG_FLOOR, c, 2);
        ug_room(ex, ey, 11, 9, 242, UG_FLOOR, experiment, 2, 2);
    }
    // Two large 20-block-high underground hangars with wide access corridors.
    const int hx[2] = { x + 75, x - 75 }, hy[2] = { y - 65, y + 65 };
    for (int d = 0; d < 2; d++) {
        ug_wide_line(x, y, hx[d], hy[d], UG_FLOOR, c, 2, 245, 2);
        ug_room(hx[d], hy[d], 20, 14, 232, UG_FLOOR, hangar, 2, 3);
    }
}
static unsigned ug_rng_state = 1;
static unsigned ug_rng() {
    ug_rng_state = ug_rng_state * 1664525u + 1013904223u;
    return ug_rng_state;
}
static void ug_build_mine(int hub) {
    const int x = hub % VSID, y = hub / VSID;
    const unsigned c = 0x77736b;
    ug_room(x, y, 14, 11, 240, UG_FLOOR, c, 3, 4);
    for (int d = 0; d < 4; d++) {
        const double a = (3.14159265358979323846 * 2.0 * d / 4.0)
                       + (double)(ug_rng() % 1000) / 5000.0;
        const int len = 90 + (int)(ug_rng() % 60);
        const int bend = (int)(ug_rng() % 41) - 20;
        const int mx = x + (int)(cos(a) * len * 0.55) + (int)(-sin(a) * bend);
        const int my = y + (int)(sin(a) * len * 0.55) + (int)(cos(a) * bend);
        const int ex = x + (int)(cos(a) * len), ey = y + (int)(sin(a) * len);
        ug_line(x, y, mx, my, UG_FLOOR, c, 3);
        ug_line(mx, my, ex, ey, UG_FLOOR, c, 3);
        ug_room(ex, ey, 7 + (int)(ug_rng() % 4), 7 + (int)(ug_rng() % 4),
                238, UG_FLOOR, c, 3, 4);
    }
}

static std::vector<int> ug_astar(int start, int goal) {
    const int N = UG_GW * UG_GW;
    const int sx = (start % VSID) / UG_GRID, sy = (start / VSID) / UG_GRID;
    const int gx = (goal % VSID) / UG_GRID, gy = (goal / VSID) / UG_GRID;
    const int s = sy * UG_GW + sx, g = gy * UG_GW + gx;
    std::vector<double> dist(N, std::numeric_limits<double>::infinity());
    std::vector<int> came(N, -1);
    std::vector<unsigned char> closed(N, 0);
    typedef std::pair<double, int> QE;
    std::priority_queue<QE, std::vector<QE>, std::greater<QE> > open;
    dist[s] = 0.0; open.push(QE(0.0, s));
    const int dx[8] = { 1, -1, 0, 0, 1, 1, -1, -1 };
    const int dy[8] = { 0, 0, 1, -1, 1, -1, 1, -1 };
    while (!open.empty()) {
        const int cur = open.top().second; open.pop();
        if (closed[cur]) continue;
        if (cur == g) break;
        closed[cur] = 1;
        const int cx = cur % UG_GW, cy = cur / UG_GW;
        const int ci = (cy * UG_GRID) * VSID + cx * UG_GRID;
        for (int d = 0; d < 8; d++) {
            const int nx = cx + dx[d], ny = cy + dy[d];
            if (nx < 0 || ny < 0 || nx >= UG_GW || ny >= UG_GW) continue;
            const int ni = ny * UG_GW + nx;
            if (closed[ni]) continue;
            const int fi = (ny * UG_GRID) * VSID + nx * UG_GRID;
            if (WATER[fi] || H[fi] > 240) continue;
            const double step = d < 4 ? (double)UG_GRID : UG_GRID * sqrt(2.0);
            const double nd = dist[cur] + step + abs(H[fi] - H[ci]) * 0.08;
            if (nd < dist[ni]) {
                dist[ni] = nd; came[ni] = cur;
                const double hx = abs(nx - gx) * UG_GRID, hy = abs(ny - gy) * UG_GRID;
                open.push(QE(nd + hypot(hx, hy) * 0.7, ni));
            }
        }
    }
    std::vector<int> path;
    if (came[g] < 0 && s != g) return path;
    for (int cur = g; cur >= 0; cur = came[cur]) {
        path.push_back((cur / UG_GW) * UG_GRID * VSID + (cur % UG_GW) * UG_GRID);
        if (cur == s) break;
    }
    std::reverse(path.begin(), path.end());
    return path;
}
static bool ug_connect(int a, int b, const char *name) {
    std::vector<int> path = ug_astar(a, b);
    if (path.empty()) {
        char buf[256]; snprintf(buf, sizeof(buf), "underground connector %s: A* failed", name);
        UG_REPORT.push_back(buf);
        return false;
    }
    const unsigned c = 0x707078;
    int px = a % VSID, py = a / VSID;
    for (size_t k = 0; k < path.size(); k++) {
        const int x = path[k] % VSID, y = path[k] / VSID;
        ug_line(px, py, x, y, UG_FLOOR, c, 4);
        px = x; py = y;
    }
    ug_line(px, py, b % VSID, b / VSID, UG_FLOOR, c, 4);
    char buf[256]; snprintf(buf, sizeof(buf), "underground connector %s: %d grid points", name, (int)path.size());
    UG_REPORT.push_back(buf);
    return true;
}

static bool ug_walk_clearance(int i) {
    UgColumn *c = ug_find_column(i);
    if (!c || !c->walk || c->floorZ < 5 || c->floorZ >= MAXZ) return false;
    const int x = i % VSID, y = i / VSID;
    for (int z = c->floorZ - 5; z < c->floorZ; z++)
        if (road_solid_xy(x, y, z)) return false;
    return road_solid_xy(x, y, c->floorZ);
}

static void underground_generate(unsigned int sd) {
    const int N = VSID * VSID;
    UG_ID = (int *)calloc(N, sizeof(int));
    UG_SPECIAL = (unsigned char *)calloc(N, 1);
    UG_OK = (unsigned char *)calloc(N, 1);
    if (!UG_ID || !UG_SPECIAL || !UG_OK) { fprintf(stderr, "underground: out of memory\n"); exit(1); }
    ug_rng_state = sd ^ 0x9e3779b9u;

    UG_HUB[0] = ug_find_site(480, 480, 300, 1);
    UG_HUB[1] = ug_find_site(1560, 480, 300, 2);
    UG_HUB[2] = ug_find_site(1580, 1080, 480, 3);
    const char *names[3] = { "metro", "secret lab", "mine" };
    for (int n = 0; n < 3; n++) {
        if (UG_HUB[n] < 0) {
            char buf[256]; snprintf(buf, sizeof(buf), "underground %s: no valid site", names[n]);
            UG_REPORT.push_back(buf);
        }
    }
    if (UG_HUB[0] < 0 || UG_HUB[1] < 0 || UG_HUB[2] < 0) return;

    ug_build_metro(UG_HUB[0]);
    ug_build_lab(UG_HUB[1]);
    ug_build_mine(UG_HUB[2]);
    // Each biome keeps an independent network with its own surface entrance.
    // Stairs are carved last and may not reuse an existing gallery outside
    // the central room: this prevents conflicting floor heights at crossings.
    for (int n = 0; n < 3; n++)
        if (!ug_build_stairs(UG_HUB[n], n * 3 + 1, n)) {
            char buf[256]; snprintf(buf, sizeof(buf), "underground %s: no valid staircase", names[n]);
            UG_REPORT.push_back(buf);
        }

    // Rebuild exactly one air interval per column from its final floor. This
    // prevents an overlapping deeper stamp from cutting a shallower final floor.
    for (size_t k = 0; k < UG_COLS.size(); k++) {
        UgColumn &c = UG_COLS[k];
        c.cut.clear();
        if (c.walk && c.airTop < c.floorZ) {
            UgInterval air = { c.airTop, c.floorZ - 1 };
            c.cut.push_back(air);
        }
    }

    // Entrances can open a trench in the original surface. Recompute the actual
    // top solid voxel so top.png and heightmap.csv remain truthful.
    for (size_t k = 0; k < UG_COLS.size(); k++) {
        const int i = UG_COLS[k].index;
        if (ROAD[i]) continue;
        const int x = i % VSID, y = i / VSID;
        int actualH = MAXZ - 1;
        for (int z = 0; z < MAXZ; z++) if (road_solid_xy(x, y, z)) { actualH = z; break; }
        if (actualH != H[i]) {
            H[i] = actualH;
            TOP[i] = UG_COLS[k].color;
            WATER[i] = 0;
        }
    }
    for (size_t k = 0; k < UG_COLS.size(); k++) {
        const int i = UG_COLS[k].index;
        UG_SPECIAL[i] = 1;
        if (i % VSID > 0) UG_SPECIAL[i - 1] = 1;
        if (i % VSID < VSID - 1) UG_SPECIAL[i + 1] = 1;
        if (i >= VSID) UG_SPECIAL[i - VSID] = 1;
        if (i + VSID < N) UG_SPECIAL[i + VSID] = 1;
    }

    // Verify five-block minimum clearance and every adjacent floor step.
    std::vector<int> queue;
    for (size_t k = 0; k < UG_COLS.size(); k++) {
        const int i = UG_COLS[k].index;
        if (!UG_COLS[k].walk) continue;
        UG_WALK_TOTAL++;
        const int network = ug_network(UG_COLS[k].kind);
        if (network >= 0) UG_NET_TOTAL[network]++;
        const int air = UG_COLS[k].floorZ - UG_COLS[k].airTop;
        UG_MIN_AIR = std::min(UG_MIN_AIR, air);
        UG_MAX_AIR = std::max(UG_MAX_AIR, air);
        if (ug_walk_clearance(i)) UG_OK[i] = 1;
        else {
            UG_CLEARANCE_ERRORS++;
            if (network >= 0) UG_NET_CLEARANCE[network]++;
        }
    }
    for (size_t k = 0; k < UG_COLS.size(); k++) {
        const int i = UG_COLS[k].index;
        if (!UG_OK[i]) continue;
        const int x = i % VSID, y = i / VSID;
        const int nb[2] = { x < VSID - 1 ? i + 1 : -1, y < VSID - 1 ? i + VSID : -1 };
        for (int d = 0; d < 2; d++) {
            const int j = nb[d];
            if (j < 0 || !UG_OK[j]) continue;
            UgColumn *a = ug_find_column(i), *b = ug_find_column(j);
            if (!a || !b || !a->walk || !b->walk || ug_network(a->kind) != ug_network(b->kind)) continue;
            const int step = abs(a->floorZ - b->floorZ);
            UG_MAX_STEP = std::max(UG_MAX_STEP, step);
            if (step > 1) UG_STEP_ERRORS++;
        }
    }

    // Independent flood-fill per biome, including its own surface entrance.
    const char *networkNames[3] = { "metro", "secret lab", "mine" };
    UG_CONNECTED = UG_CLEARANCE_ERRORS == 0 && UG_CONFLICTS == 0 && UG_STEP_ERRORS == 0;
    for (int network = 0; network < 3; network++) {
        std::vector<unsigned char> seen(N, 0);
        queue.clear();
        if (UG_HUB[network] >= 0 && UG_OK[UG_HUB[network]]) {
            seen[UG_HUB[network]] = 1;
            queue.push_back(UG_HUB[network]);
        }
        for (size_t q = 0; q < queue.size(); q++) {
            const int i = queue[q];
            UgColumn *c = ug_find_column(i);
            const int x = i % VSID, y = i / VSID;
            const int nb[4] = { x > 0 ? i - 1 : -1, x < VSID - 1 ? i + 1 : -1,
                                y > 0 ? i - VSID : -1, y < VSID - 1 ? i + VSID : -1 };
            for (int d = 0; d < 4; d++) {
                const int j = nb[d];
                if (j < 0 || seen[j] || !UG_OK[j]) continue;
                UgColumn *n = ug_find_column(j);
                if (!n || !n->walk || ug_network(n->kind) != network) continue;
                if (abs(n->floorZ - c->floorZ) > 1) continue;
                seen[j] = 1;
                queue.push_back(j);
            }
        }
        UG_NET_REACHED[network] = (int)queue.size();
        UG_WALK_REACHED += UG_NET_REACHED[network];
        const int entrance = UG_ENTRANCE[network][1] * VSID + UG_ENTRANCE[network][0];
        const bool entranceOK = entrance >= 0 && entrance < N && seen[entrance];
        if (entranceOK) UG_ENTRANCES_REACHED++;
        char buf[256];
        snprintf(buf, sizeof(buf), "underground %s: %d/%d columns (%.2f%%), entrance=%s, clearance errors=%d",
                 networkNames[network], UG_NET_REACHED[network], UG_NET_TOTAL[network],
                 UG_NET_TOTAL[network] ? 100.0 * UG_NET_REACHED[network] / UG_NET_TOTAL[network] : 0.0,
                 entranceOK ? "YES" : "NO", UG_NET_CLEARANCE[network]);
        UG_REPORT.push_back(buf);
        if (UG_NET_TOTAL[network] == 0 || UG_NET_REACHED[network] != UG_NET_TOTAL[network] || !entranceOK)
            UG_CONNECTED = 0;
    }
    if (UG_WALK_REACHED != UG_WALK_TOTAL || UG_ENTRANCES_REACHED != 3) UG_CONNECTED = 0;
    printf("underground: %d/%d walk columns, entrances %d/3, air %d..%d, clearance errors %d, step errors %d, conflicts %d\n",
           UG_WALK_REACHED, UG_WALK_TOTAL, UG_ENTRANCES_REACHED, UG_MIN_AIR, UG_MAX_AIR,
           UG_CLEARANCE_ERRORS, UG_STEP_ERRORS, UG_CONFLICTS);
}

static void underground_write_debug(const char *path) {
    const int P = 512, S = VSID / P;
    std::vector<unsigned char> rgb(P * P * 3);
    const unsigned char colors[8][3] = {
        { 0, 0, 0 }, { 45, 205, 235 }, { 240, 220, 80 }, { 235, 145, 55 },
        { 235, 235, 235 }, { 45, 145, 175 }, { 180, 165, 55 }, { 175, 95, 35 }
    };
    for (int y = 0; y < P; y++) for (int x = 0; x < P; x++) {
        int best = 0;
        for (int yy = 0; yy < S; yy++) for (int xx = 0; xx < S; xx++) {
            const int i = (y * S + yy) * VSID + x * S + xx;
            UgColumn *c = ug_find_column(i);
            if (c && c->walk && c->kind > best) best = c->kind;
        }
        const int o = (y * P + x) * 3;
        if (best) {
            rgb[o] = colors[best][0]; rgb[o + 1] = colors[best][1]; rgb[o + 2] = colors[best][2];
        } else {
            const unsigned bg = TOP[(y * S) * VSID + x * S];
            rgb[o] = (unsigned char)(((bg >> 16) & 255) * 0.35);
            rgb[o + 1] = (unsigned char)(((bg >> 8) & 255) * 0.35);
            rgb[o + 2] = (unsigned char)((bg & 255) * 0.35);
        }
    }
    write_png(path, P, P, rgb.data());
}

static void underground_report(FILE *f) {
    fprintf(f, "underground walk columns: %d\n", UG_WALK_TOTAL);
    for (size_t i = 0; i < UG_REPORT.size(); i++) fprintf(f, "%s\n", UG_REPORT[i].c_str());
    fprintf(f, "underground independent networks: %d/%d columns (%.2f%%), entrances=%d/3, air min/max=%d/%d, max step=%d, clearance errors=%d, step errors=%d, floor conflicts=%d\n",
            UG_WALK_REACHED, UG_WALK_TOTAL,
            UG_WALK_TOTAL ? 100.0 * UG_WALK_REACHED / UG_WALK_TOTAL : 0.0,
            UG_ENTRANCES_REACHED, UG_MIN_AIR, UG_MAX_AIR, UG_MAX_STEP,
            UG_CLEARANCE_ERRORS, UG_STEP_ERRORS, UG_CONFLICTS);
    fprintf(f, "underground navigable: %s\n", UG_CONNECTED ? "YES" : "NO");
}
