#pragma once
// Sparse gameplay validation for the heightmap + road-overlay representation.
// This is an audit only: it never settles, deletes or moves voxels. The full
// 2048x2048x256 volume is never allocated.

#include <vector>
#include <string>
#include <algorithm>

#define VALIDATION_PLAYER_CLEARANCE 3
#define VALIDATION_STEP_UP 1
#define VALIDATION_STEP_DOWN 3

static unsigned char *VALIDATION_ERROR = NULL;
static unsigned char *VALIDATION_WARNING = NULL;
static unsigned char *VALIDATION_FLOATING = NULL;
static bool VALIDATION_PASS = false;
static int VALIDATION_SURFACE_ERRORS = 0;
static int VALIDATION_SUPPORT_ERRORS = 0;
static int VALIDATION_CLEARANCE_ERRORS = 0;
static int VALIDATION_TUNNEL_ERRORS = 0;
static int VALIDATION_BLOCKED_STEPS = 0;
static int VALIDATION_ONE_WAY_STEPS = 0;
static int VALIDATION_REACHABLE = 0;
static int VALIDATION_STRONG = 0;
static int VALIDATION_FLOAT_RUNS = 0;
static int VALIDATION_FLOAT_COLUMNS = 0;
static long long VALIDATION_FLOAT_VOXELS = 0;
static std::vector<std::string> VALIDATION_SAMPLES;

static bool validation_ok() { return VALIDATION_PASS; }

static void validation_sample(const char *kind, int x, int y, int z, const char *detail) {
    if (VALIDATION_SAMPLES.size() >= 40) return;
    char buf[256];
    snprintf(buf, sizeof(buf), "%s at x=%d y=%d z=%d: %s", kind, x, y, z, detail);
    VALIDATION_SAMPLES.push_back(buf);
}

static void validation_check_roads() {
    const int N = VSID * VSID;
    VALIDATION_ERROR = (unsigned char *)calloc(N, 1);
    VALIDATION_WARNING = (unsigned char *)calloc(N, 1);
    VALIDATION_FLOATING = (unsigned char *)calloc(N, 1);
    if (!VALIDATION_ERROR || !VALIDATION_WARNING || !VALIDATION_FLOATING) {
        fprintf(stderr, "validation: out of memory\n");
        exit(1);
    }

    // Check the actual solid volume through road_solid_xy(), not a 2D projection.
    for (int y = 1; y < VSID - 1; y++) {
        for (int x = 1; x < VSID - 1; x++) {
            const int i = y * VSID + x;
            if (!ROAD[i]) continue;
            const int z = ROAD_Z[i];
            if (z < 0 || z >= MAXZ || !road_solid_xy(x, y, z)) {
                VALIDATION_SURFACE_ERRORS++;
                VALIDATION_ERROR[i] = 1;
                validation_sample("SURFACE", x, y, z, "road surface is not solid");
            }
            if (z >= 0 && z < MAXZ - 1 && !road_solid_xy(x, y, z + 1)) {
                VALIDATION_SUPPORT_ERRORS++;
                VALIDATION_ERROR[i] = 1;
                validation_sample("SUPPORT", x, y, z, "no solid voxel below road surface");
            }
            int clearance = VALIDATION_PLAYER_CLEARANCE;
            if (ROAD[i] == 3) clearance = ROAD_TUNNEL_CLEARANCE;
            bool clear = true;
            for (int d = 1; d <= clearance; d++) {
                const int az = z - d;
                if (az < 0 || road_solid_xy(x, y, az)) { clear = false; break; }
            }
            if (!clear) {
                if (ROAD[i] == 3) VALIDATION_TUNNEL_ERRORS++;
                else VALIDATION_CLEARANCE_ERRORS++;
                VALIDATION_ERROR[i] = 1;
                validation_sample(ROAD[i] == 3 ? "TUNNEL" : "CLEARANCE", x, y, z,
                                  "required air above road is obstructed");
            }
            if (ROAD[i] == 3) {
                const int roofZ = z - ROAD_TUNNEL_CLEARANCE - 1;
                if (roofZ < 0 || !road_solid_xy(x, y, roofZ)) {
                    VALIDATION_TUNNEL_ERRORS++;
                    VALIDATION_ERROR[i] = 1;
                    validation_sample("TUNNEL_ROOF", x, y, roofZ, "tunnel roof is not solid");
                }
            }
        }
    }

    // A directed edge allows at most one block up and three blocks down.
    // Check each undirected pair once, then use the same rule in both BFS passes.
    for (int y = 1; y < VSID - 1; y++) {
        for (int x = 1; x < VSID - 1; x++) {
            const int i = y * VSID + x;
            if (!ROAD[i]) continue;
            const int nb[2] = { i + 1, i + VSID };
            for (int k = 0; k < 2; k++) {
                const int j = nb[k];
                if (!ROAD[j]) continue;
                const int dz = ROAD_Z[j] - ROAD_Z[i];
                const bool forward = dz >= -VALIDATION_STEP_UP && dz <= VALIDATION_STEP_DOWN;
                const bool reverse = -dz >= -VALIDATION_STEP_UP && -dz <= VALIDATION_STEP_DOWN;
                if (!forward && !reverse) {
                    VALIDATION_BLOCKED_STEPS++;
                    VALIDATION_ERROR[i] = VALIDATION_ERROR[j] = 1;
                    validation_sample("BLOCKED_STEP", x, y, ROAD_Z[i], "step blocked in both directions");
                } else if (forward != reverse) {
                    VALIDATION_ONE_WAY_STEPS++;
                    VALIDATION_WARNING[i] = VALIDATION_WARNING[j] = 1;
                    validation_sample("ONE_WAY_STEP", x, y, ROAD_Z[i], "directional step warning");
                }
            }
        }
    }
}

static bool validation_edge(int from, int to) {
    if (from < 0 || to < 0 || !ROAD[from] || !ROAD[to]) return false;
    if (VALIDATION_ERROR[from] || VALIDATION_ERROR[to]) return false;
    const int dz = ROAD_Z[to] - ROAD_Z[from];
    return dz >= -VALIDATION_STEP_UP && dz <= VALIDATION_STEP_DOWN;
}

static void validation_flood_fill() {
    const int N = VSID * VSID;
    int start = -1;
    for (int i = 0; i < N; i++) {
        if (ROAD[i] && !VALIDATION_ERROR[i]) { start = i; break; }
    }
    if (start < 0) return;
    std::vector<unsigned char> forward(N, 0), backward(N, 0);
    std::vector<int> queue;
    queue.reserve(ROAD_TOTAL);
    forward[start] = 1;
    queue.push_back(start);
    for (size_t q = 0; q < queue.size(); q++) {
        const int i = queue[q], x = i % VSID, y = i / VSID;
        const int nb[4] = { x > 0 ? i - 1 : -1, x + 1 < VSID ? i + 1 : -1,
                            y > 0 ? i - VSID : -1, y + 1 < VSID ? i + VSID : -1 };
        for (int k = 0; k < 4; k++) {
            const int j = nb[k];
            if (j >= 0 && !forward[j] && validation_edge(i, j)) {
                forward[j] = 1;
                queue.push_back(j);
            }
        }
    }
    queue.clear();
    backward[start] = 1;
    queue.push_back(start);
    for (size_t q = 0; q < queue.size(); q++) {
        const int i = queue[q], x = i % VSID, y = i / VSID;
        const int nb[4] = { x > 0 ? i - 1 : -1, x + 1 < VSID ? i + 1 : -1,
                            y > 0 ? i - VSID : -1, y + 1 < VSID ? i + VSID : -1 };
        for (int k = 0; k < 4; k++) {
            const int j = nb[k];
            if (j >= 0 && !backward[j] && validation_edge(j, i)) {
                backward[j] = 1;
                queue.push_back(j);
            }
        }
    }
    for (int i = 0; i < N; i++) {
        if (forward[i]) VALIDATION_REACHABLE++;
        if (forward[i] && backward[i]) VALIDATION_STRONG++;
    }
}

struct ValidationSpan { int z0, z1; };
struct ValidationNode { int z0, z1, parent; };

static void validation_normalize(std::vector<ValidationSpan> &spans) {
    std::sort(spans.begin(), spans.end(), [](const ValidationSpan &a, const ValidationSpan &b) {
        return a.z0 < b.z0 || (a.z0 == b.z0 && a.z1 < b.z1);
    });
    std::vector<ValidationSpan> merged;
    for (size_t k = 0; k < spans.size(); k++) {
        ValidationSpan s = spans[k];
        s.z0 = road_iclamp(s.z0, 0, MAXZ - 1);
        s.z1 = road_iclamp(s.z1, 0, MAXZ - 1);
        if (s.z1 < s.z0) continue;
        if (!merged.empty() && s.z0 <= merged.back().z1 + 1)
            merged.back().z1 = std::max(merged.back().z1, s.z1);
        else
            merged.push_back(s);
    }
    spans.swap(merged);
}

static void validation_cut(std::vector<ValidationSpan> &spans, int z0, int z1) {
    std::vector<ValidationSpan> out;
    for (size_t k = 0; k < spans.size(); k++) {
        const ValidationSpan s = spans[k];
        if (z1 < s.z0 || z0 > s.z1) { out.push_back(s); continue; }
        if (s.z0 < z0) out.push_back({ s.z0, z0 - 1 });
        if (s.z1 > z1) out.push_back({ z1 + 1, s.z1 });
    }
    spans.swap(out);
}

static void validation_column_spans(int i, std::vector<ValidationSpan> &spans) {
    spans.clear();
    spans.push_back({ road_iclamp(H[i], 0, MAXZ - 1), MAXZ - 1 });
    const int id = ROAD_OVID ? ROAD_OVID[i] : 0;
    if (id) {
        const RoadOverlay &ov = ROAD_OV[id - 1];
        for (size_t k = 0; k < ov.cut.size(); k++)
            validation_cut(spans, ov.cut[k].z0, ov.cut[k].z1);
        for (size_t k = 0; k < ov.add.size(); k++)
            spans.push_back({ ov.add[k].z0, ov.add[k].z1 });
    }
    validation_normalize(spans);
    // Underground generation is disabled. If it is re-enabled, its solid
    // intervals must be added here as well as in road_solid_xy().
}

static int validation_find(std::vector<ValidationNode> &nodes, int a) {
    int root = a;
    while (nodes[root].parent != root) root = nodes[root].parent;
    while (nodes[a].parent != a) {
        const int next = nodes[a].parent;
        nodes[a].parent = root;
        a = next;
    }
    return root;
}

static void validation_union(std::vector<ValidationNode> &nodes, int a, int b) {
    a = validation_find(nodes, a);
    b = validation_find(nodes, b);
    if (a != b) nodes[b].parent = a;
}

static void validation_connectivity_audit() {
    const int N = VSID * VSID;
    unsigned char *selected = (unsigned char *)calloc(N, 1);
    std::vector<int> first(N, -1), count(N, 0);
    if (!selected) { fprintf(stderr, "validation: out of memory\n"); exit(1); }

    // Only overlay columns and their face neighbors need explicit nodes. Any
    // ordinary neighboring terrain span reaches z=255 and grounds the component.
    for (int y = 1; y < VSID - 1; y++) {
        for (int x = 1; x < VSID - 1; x++) {
            const int i = y * VSID + x;
            if (!ROAD_OVID[i]) continue;
            selected[i] = 1;
            selected[i - 1] = selected[i + 1] = 1;
            selected[i - VSID] = selected[i + VSID] = 1;
        }
    }
    std::vector<ValidationNode> nodes;
    std::vector<ValidationSpan> spans;
    for (int i = 0; i < N; i++) {
        if (!selected[i]) continue;
        validation_column_spans(i, spans);
        if (spans.empty()) continue; // touched but entirely empty column
        first[i] = (int)nodes.size();
        count[i] = (int)spans.size();
        for (size_t k = 0; k < spans.size(); k++) {
            ValidationNode n = { spans[k].z0, spans[k].z1, (int)nodes.size() };
            nodes.push_back(n);
        }
    }
    for (int y = 1; y < VSID - 1; y++) {
        for (int x = 1; x < VSID - 1; x++) {
            const int i = y * VSID + x;
            if (!selected[i] || count[i] == 0) continue;
            const int nb[2] = { i + 1, i + VSID };
            for (int d = 0; d < 2; d++) {
                const int j = nb[d];
                if (!selected[j] || count[j] == 0) continue;
                for (int a = 0; a < count[i]; a++) {
                    const int ai = first[i] + a;
                    for (int b = 0; b < count[j]; b++) {
                        const int bi = first[j] + b;
                        if (std::max(nodes[ai].z0, nodes[bi].z0) <= std::min(nodes[ai].z1, nodes[bi].z1))
                            validation_union(nodes, ai, bi);
                    }
                }
            }
        }
    }
    std::vector<unsigned char> grounded(nodes.size(), 0);
    for (size_t k = 0; k < nodes.size(); k++)
        if (nodes[k].z1 == MAXZ - 1) grounded[validation_find(nodes, (int)k)] = 1;
    for (int i = 0; i < N; i++) {
        if (count[i] == 0) continue;
        bool columnFlagged = false;
        for (int k = 0; k < count[i]; k++) {
            const int ni = first[i] + k;
            if (grounded[validation_find(nodes, ni)]) continue;
            const int x = i % VSID, y = i / VSID;
            VALIDATION_FLOAT_RUNS++;
            VALIDATION_FLOAT_VOXELS += nodes[ni].z1 - nodes[ni].z0 + 1;
            VALIDATION_FLOATING[i] = 1;
            if (!columnFlagged) { VALIDATION_FLOAT_COLUMNS++; columnFlagged = true; }
            validation_sample("FLOATING", x, y, nodes[ni].z0, "solid run has no face path to map floor");
        }
    }
    free(selected);
}

static void validation_write_preview(const char *path) {
    const int P = 512, S = VSID / P;
    std::vector<unsigned char> rgb(P * P * 3);
    for (int y = 0; y < P; y++) {
        for (int x = 0; x < P; x++) {
            int r = 0, g = 0, b = 0;
            int state = 0;
            for (int yy = 0; yy < S; yy++) {
                for (int xx = 0; xx < S; xx++) {
                    const int i = (y * S + yy) * VSID + x * S + xx;
                    if (VALIDATION_ERROR[i]) state = 3;
                    else if (VALIDATION_FLOATING[i] && state < 2) state = 2;
                    else if (VALIDATION_WARNING[i] && state < 1) state = 1;
                    if (state == 0) {
                        r = (TOP[i] >> 16) & 255; g = (TOP[i] >> 8) & 255; b = TOP[i] & 255;
                    }
                }
            }
            if (state == 1) { r = 235; g = 205; b = 55; }
            else if (state == 2) { r = 255; g = 140; b = 0; }
            else if (state == 3) { r = 235; g = 60; b = 50; }
            else { r /= 2; g /= 2; b /= 2; }
            const int o = (y * P + x) * 3;
            rgb[o] = (unsigned char)r; rgb[o + 1] = (unsigned char)g; rgb[o + 2] = (unsigned char)b;
        }
    }
    write_png(path, P, P, rgb.data());
}

static void validation_report(FILE *f) {
    fprintf(f, "3D validation: %s (audit only; no voxel deleted or moved)\n", VALIDATION_PASS ? "PASS" : "FAIL");
    fprintf(f, "player clearance=%d; steps up=%d down=%d; tunnel clearance/roof=%d\n",
            VALIDATION_PLAYER_CLEARANCE, VALIDATION_STEP_UP, VALIDATION_STEP_DOWN, ROAD_TUNNEL_CLEARANCE);
    fprintf(f, "surface errors=%d; support errors=%d; clearance errors=%d; tunnel/roof errors=%d\n",
            VALIDATION_SURFACE_ERRORS, VALIDATION_SUPPORT_ERRORS,
            VALIDATION_CLEARANCE_ERRORS, VALIDATION_TUNNEL_ERRORS);
    fprintf(f, "steps blocked both ways=%d; one-way warnings=%d\n",
            VALIDATION_BLOCKED_STEPS, VALIDATION_ONE_WAY_STEPS);
    fprintf(f, "directional flood fill from first clean road column: reachable=%d/%d; strongly reachable=%d/%d\n",
            VALIDATION_REACHABLE, ROAD_TOTAL, VALIDATION_STRONG, ROAD_TOTAL);
    fprintf(f, "floating solid runs=%d; columns=%d; voxels=%lld (sparse overlay graph, face connectivity to z=255)\n",
            VALIDATION_FLOAT_RUNS, VALIDATION_FLOAT_COLUMNS, VALIDATION_FLOAT_VOXELS);
    fprintf(f, "validation preview: red=error, orange=floating, yellow=one-way warning\n");
    for (size_t k = 0; k < VALIDATION_SAMPLES.size(); k++) fprintf(f, "%s\n", VALIDATION_SAMPLES[k].c_str());
}

static bool validation_run(const char *outdir) {
    VALIDATION_SURFACE_ERRORS = VALIDATION_SUPPORT_ERRORS = 0;
    VALIDATION_CLEARANCE_ERRORS = VALIDATION_TUNNEL_ERRORS = 0;
    VALIDATION_BLOCKED_STEPS = VALIDATION_ONE_WAY_STEPS = 0;
    VALIDATION_REACHABLE = VALIDATION_STRONG = 0;
    VALIDATION_FLOAT_RUNS = VALIDATION_FLOAT_COLUMNS = 0;
    VALIDATION_FLOAT_VOXELS = 0;
    VALIDATION_SAMPLES.clear();
    validation_check_roads();
    validation_flood_fill();
    validation_connectivity_audit();
    VALIDATION_PASS = VALIDATION_SURFACE_ERRORS == 0 && VALIDATION_SUPPORT_ERRORS == 0 &&
                      VALIDATION_CLEARANCE_ERRORS == 0 && VALIDATION_TUNNEL_ERRORS == 0 &&
                      VALIDATION_BLOCKED_STEPS == 0 && VALIDATION_FLOAT_RUNS == 0;
    char path[1024];
    snprintf(path, sizeof(path), "%s\\validation512.png", outdir);
    validation_write_preview(path);
    snprintf(path, sizeof(path), "%s\\validation.txt", outdir);
    FILE *f = fopen(path, "wb");
    if (f) { validation_report(f); fclose(f); }
    printf("validation: %s; errors surface/support/clearance/tunnel/blocked=%d/%d/%d/%d/%d; floating runs=%d; one-way=%d\n",
           VALIDATION_PASS ? "PASS" : "FAIL", VALIDATION_SURFACE_ERRORS, VALIDATION_SUPPORT_ERRORS,
           VALIDATION_CLEARANCE_ERRORS, VALIDATION_TUNNEL_ERRORS, VALIDATION_BLOCKED_STEPS,
           VALIDATION_FLOAT_RUNS, VALIDATION_ONE_WAY_STEPS);
    return VALIDATION_PASS;
}
