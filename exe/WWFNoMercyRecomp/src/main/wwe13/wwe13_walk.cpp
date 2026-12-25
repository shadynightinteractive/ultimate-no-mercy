// wwe13_walk.cpp -- a folder arena's own walk from its own pieces (wwe13_walk.h). A port of mod gen/arenas_collide.py (solve,
// edges_of, trace, dp, simplify_loop, wall_kind, result_of) and of the ringstage part of gen/arenas_walls.py (rs_path_door,
// rs_floors, rs_crash_target, the arrival), step for step and number for number: Python's floor division and round (half to
// even) where it has them, its first-of-equals where it takes a min or a max. tools/wwe13/walk_twin.py runs the Python on the
// same triangles and compares.
//
// The walk (out): {"version": 1, "mouth_z", "aisle_x", "door_id" (its door record, 0 none), "front", "crowd_z", "crowd_y",
//   "grid": {"x0", "z0", "w", "h", "cells": [height / 2 per GRID cell, row by row from z0; 255 not walkable]},
//   "path": [[ax, az, bx, bz, kind]...]  -- from the aisle's mouth (-aisle_x, mouth_z) round the stage back to (aisle_x,
//            mouth_z), the walkable side on the right of each; kind 0 a drop (the floor's edge), 1 a crash, 2 the door,
//   "props": [[[ax, az, bx, bz]...]...] -- closed loops round what stands on the walkable ground (each a crash),
//   "floors": [[x0, x1, z0, z1, y0, y1]...] -- the raised ground as strips (the floor records the game's rays read),
//   "floor_end": the aisle's own floor's end (the first raised strip by the middle), "arrive": [x, z] (by the door, or the
//   back), "crash_test": [x, z, prop] (QA: a crash wall facing the ring with room in front)}
#include "wwe13_walk.h"
#include <algorithm>
#include <cfenv>
#include <cmath>
#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <unordered_map>
#include <unordered_set>

namespace wwe13_walk {
namespace {

constexpr int CELL = 20, GRID = 40, STEP = 24, BODY0 = 12, BODY1 = 110, LOW_TOP = 170, ROOM = 3, BUMP = 2, BEHIND = 90,
              BACK_MARGIN = 60, X0 = -2400, X1 = 2400;
constexpr double UP = 0.70, SIMPLIFY = 14.0;
constexpr int DOOR_HALF = 90, DOOR_MIN = 80, DOOR_STEP = 40;

using Cell = std::pair<int, int>;
struct CellHash { size_t operator()(const Cell& c) const { return std::hash<int64_t>()((int64_t(c.first) << 32) ^ uint32_t(c.second)); } };
using CellSet = std::unordered_set<Cell, CellHash>;
template <class V> using CellMap = std::unordered_map<Cell, V, CellHash>;
using Pt = std::pair<int, int>;               // (x, z) on the cells' corners: whole numbers

// Floor division on floats, as Python's // does.
double fdiv(double a, double b) { return std::floor(a / b); }                 // (Python's // on floats)
// Floor division on integers, as Python's // does (rounding toward minus
// infinity).
int idiv(int a, int b) { int q = a / b; if ((a % b != 0) && ((a < 0) != (b < 0))) q--; return q; }   // (Python's // on ints)
// Rounds to the nearest whole number, halves to even, as Python's round()
// does.
long long pyround(double v) { std::fesetround(FE_TONEAREST); return (long long)std::nearbyint(v); }

// The unit normal of a triangle (for a degenerate one, the unnormalised
// vector).
std::array<double, 3> norm(const Tri& t) {
    const auto& a = t[0]; const auto& b = t[1]; const auto& c = t[2];
    const double ux = b[0] - a[0], uy = b[1] - a[1], uz = b[2] - a[2], vx = c[0] - a[0], vy = c[1] - a[1], vz = c[2] - a[2];
    const double nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx;
    double l = std::sqrt(nx * nx + ny * ny + nz * nz);
    if (l == 0.0) l = 1.0;
    return { nx / l, ny / l, nz / l };
}

// the cells an x-z polygon passes through (arenas_collide cells_of)
std::vector<Cell> cells_of(const std::vector<std::array<double, 2>>& poly, int x0, int zmin, int nx, int nz) {
    std::set<Cell> out;
    double zlo_ = poly[0][1], zhi_ = poly[0][1];
    for (const auto& p : poly) { zlo_ = std::min(zlo_, p[1]); zhi_ = std::max(zhi_, p[1]); }
    const int k0 = int(fdiv(zlo_ - zmin, CELL)), k1 = int(fdiv(zhi_ - zmin, CELL));
    const size_t n = poly.size();
    for (int k = std::max(0, k0); k <= std::min(nz - 1, k1); k++) {
        const double zlo = zmin + k * CELL, zhi = zmin + (k + 1) * CELL;
        std::vector<double> xs;
        for (size_t j = 0; j < n; j++) {
            const auto& a = poly[j]; const auto& b = poly[(j + 1) % n];
            if ((a[1] < zlo && b[1] < zlo) || (a[1] > zhi && b[1] > zhi)) continue;
            if (a[1] == b[1]) { xs.push_back(a[0]); xs.push_back(b[0]); continue; }
            const double t0 = std::max(0.0, std::min(1.0, (zlo - a[1]) / (b[1] - a[1])));
            const double t1 = std::max(0.0, std::min(1.0, (zhi - a[1]) / (b[1] - a[1])));
            xs.push_back(a[0] + t0 * (b[0] - a[0])); xs.push_back(a[0] + t1 * (b[0] - a[0]));
        }
        if (xs.empty()) continue;
        const int i0 = int(fdiv(*std::min_element(xs.begin(), xs.end()) - x0, CELL));
        const int i1 = int(fdiv(*std::max_element(xs.begin(), xs.end()) - x0, CELL));
        for (int i = std::max(0, i0); i <= std::min(nx - 1, i1); i++) out.insert({ i, k });
    }
    return { out.begin(), out.end() };
}
// A triangle's three points seen from above: (x, z) of each.
std::vector<std::array<double, 2>> xz(const Tri& t) { return { { t[0][0], t[0][2] }, { t[1][0], t[1][2] }, { t[2][0], t[2][2] } }; }

// the triangle cut to y0..y1, its x-z outline (slab)
std::vector<std::array<double, 2>> slab(const Tri& tri, double y0, double y1) {
    std::vector<std::array<double, 3>> p(tri.begin(), tri.end());
    for (int pass = 0; pass < 2; pass++) {
        const double lim = pass == 0 ? y0 : y1;
        auto keep = [&](double v) { return pass == 0 ? v >= y0 : v <= y1; };
        std::vector<std::array<double, 3>> q;
        for (size_t i = 0; i < p.size(); i++) {
            const auto& a = p[i]; const auto& b = p[(i + 1) % p.size()];
            const bool ka = keep(a[1]), kb = keep(b[1]);
            if (ka) q.push_back(a);
            if (ka != kb) {
                const double t = (lim - a[1]) / (b[1] - a[1]);
                q.push_back({ a[0] + t * (b[0] - a[0]), a[1] + t * (b[1] - a[1]), a[2] + t * (b[2] - a[2]) });
            }
        }
        p = q;
        if (p.empty()) return {};
    }
    std::vector<std::array<double, 2>> out;
    for (const auto& v : p) out.push_back({ v[0], v[2] });
    return out;
}

// The height of a triangle's plane at (x, z), by barycentric coordinates.
// Returns false for a triangle that is vertical seen from above.
bool height_at(const Tri& t, double x, double z, double& h) {
    const auto& a = t[0]; const auto& b = t[1]; const auto& c = t[2];
    const double d = (b[2] - c[2]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[2] - c[2]);
    if (std::fabs(d) < 1e-6) return false;
    double l0 = ((b[2] - c[2]) * (x - c[0]) + (c[0] - b[0]) * (z - c[2])) / d;
    double l1 = ((c[2] - a[2]) * (x - c[0]) + (a[0] - c[0]) * (z - c[2])) / d;
    double l2 = 1 - l0 - l1;
    if (l0 < -1e-3 || l1 < -1e-3 || l2 < -1e-3) {
        l0 = std::max(0.0, l0); l1 = std::max(0.0, l1); l2 = std::max(0.0, l2);
        const double s = l0 + l1 + l2;
        l0 /= s; l1 /= s; l2 /= s;
    }
    h = l0 * a[1] + l1 * b[1] + l2 * c[1];
    return true;
}

// the first of the floors within STEP of h, nearest to h (Python's min with a key: the first of equals)
bool nearest(const std::vector<double>& fs, double h, double& out) {
    bool any = false; double best = 0;
    for (double f : fs) if (std::fabs(f - h) <= STEP && (!any || std::fabs(f - h) < std::fabs(best - h))) { best = f; any = true; }
    if (any) out = best;
    return any;
}

// Flood fill over grid cells: every cell reachable from the start through
// neighbouring cells that pass the test.
CellSet flood(const Cell& start, const std::function<bool(const Cell&)>& ok) {
    CellSet seen{ start };
    std::vector<Cell> todo{ start };
    while (!todo.empty()) {
        const Cell c = todo.back(); todo.pop_back();
        for (const Cell d : { Cell{ 1, 0 }, Cell{ -1, 0 }, Cell{ 0, 1 }, Cell{ 0, -1 } }) {
            const Cell e{ c.first + d.first, c.second + d.second };
            if (!seen.count(e) && ok(e)) { seen.insert(e); todo.push_back(e); }
        }
    }
    return seen;
}

struct Solve {
    int x0 = X0, zmin = 0, nx = 0, nz = 0, front = 0;
    CellMap<std::vector<double>> floors;
    CellMap<double> ground;
    CellSet blocked, screen_blocked, walk;
    std::vector<Tri> steep;
};

// Works out where a wrestler can walk on an arena's entrance set: rasterises
// the set's and the crowd's triangles to a grid, finds the aisle and the
// ground, marks what is in the way, and floods from the start to get the
// walkable cells.
void solve(const std::vector<Tri>& set_tris, const std::vector<Tri>& crowd_tris,
           const std::vector<Tri>* screen_walls, const Params& P, Solve& r) {
    double zmax = -1e300;
    for (const Tri& t : set_tris) for (const auto& p : t) zmax = std::max(zmax, p[2]);
    zmax += 2 * CELL;
    const int x0 = P.x_max > 0 ? -P.x_max : X0, x1 = P.x_max > 0 ? P.x_max : X1;
    const int zmin = P.mouth_z;
    const int nx = (x1 - x0) / CELL, nz = int(fdiv(zmax - zmin, CELL)) + 1;
    r.x0 = x0; r.zmin = zmin; r.nx = nx; r.nz = nz;
    auto& floors = r.floors;
    for (const Tri& t : set_tris) {
        const auto n = norm(t);
        if (std::fabs(n[1]) >= UP) {
            for (const Cell& c : cells_of(xz(t), x0, zmin, nx, nz)) {
                double h;
                if (height_at(t, x0 + (c.first + .5) * CELL, zmin + (c.second + .5) * CELL, h)) floors[c].push_back(h);
            }
        } else r.steep.push_back(t);
    }
    // the aisle: up the middle at its height, wherever the pieces have no floor, till they've had one for a while
    const int cx = (0 - x0) / CELL, half = P.aisle_x / CELL;
    double y = 0.0; int run = 0;
    for (int k = 0; k < nz; k++) {
        std::vector<double> have;
        auto it = floors.find({ cx, k });
        if (it != floors.end()) for (double f : it->second) if (std::fabs(f - y) <= STEP) have.push_back(f);
        if (!have.empty()) {
            double best = have[0];
            for (double f : have) if (std::fabs(f - y) < std::fabs(best - y)) best = f;
            y = best; run++;
            if (run > 40) break;
        } else {
            run = 0;
            for (int i = cx - half; i < cx + half; i++) floors[{ i, k }].push_back(y);
        }
    }
    // the ground
    const Cell start{ cx, 0 };
    auto& ground = r.ground;
    ground[start] = 0.0;
    std::vector<Cell> todo{ start };
    while (!todo.empty()) {
        const Cell c = todo.back(); todo.pop_back();
        const double h = ground[c];
        for (const Cell d : { Cell{ 1, 0 }, Cell{ -1, 0 }, Cell{ 0, 1 }, Cell{ 0, -1 } }) {
            const Cell e{ c.first + d.first, c.second + d.second };
            if (ground.count(e)) continue;
            auto f = floors.find(e);
            if (f == floors.end()) continue;
            double g;
            if (nearest(f->second, h, g)) { ground[e] = g; todo.push_back(e); }
        }
    }
    // what's in a man's way
    auto& blocked = r.blocked;
    for (const Tri& t : r.steep) {
        for (const Cell& c : cells_of(xz(t), x0, zmin, nx, nz)) {
            auto g = ground.find(c);
            if (g == ground.end()) continue;
            const auto cut = slab(t, g->second + BODY0, g->second + BODY1);
            if (cut.empty()) continue;
            const auto cc = cells_of(cut, x0, zmin, nx, nz);
            if (std::find(cc.begin(), cc.end(), c) != cc.end()) blocked.insert(c);
        }
    }
    if (screen_walls) {
        for (const Tri& t : *screen_walls) {
            const auto n = norm(t);
            if (std::fabs(n[1]) >= UP) continue;
            for (const Cell& c : cells_of(xz(t), x0, zmin, nx, nz)) {
                auto g = ground.find(c);
                if (g == ground.end()) continue;
                const auto cut = slab(t, g->second + BODY0, g->second + BODY1);
                if (cut.empty()) continue;
                const auto cc = cells_of(cut, x0, zmin, nx, nz);
                if (std::find(cc.begin(), cc.end(), c) != cc.end()) {
                    blocked.insert(c);
                    r.screen_blocked.insert(c);
                    if (zmin + c.second * CELL >= P.door_line) {
                        const Cell behind{ c.first, c.second + 1 };
                        if (ground.count(behind)) {
                            blocked.insert(behind);
                            r.screen_blocked.insert(behind);
                        }
                    }
                }
            }
        }
    }
    for (const auto& [c, g] : ground) {
        auto f = floors.find(c);
        if (f != floors.end()) for (double v : f->second) if (g + STEP < v && v < g + LOW_TOP) blocked.insert(c);
    }
    for (const Tri& t : crowd_tris)
        for (const Cell& c : cells_of(xz(t), x0, zmin, nx, nz)) if (ground.count(c)) blocked.insert(c);
    // the aisle between the barricades, to the door line: walkable, whatever stands by it
    for (int k = 0; k < idiv(P.door_line - zmin, CELL) + 1; k++)
        for (int i = cx - half; i < cx + half; i++) { blocked.erase({ i, k }); ground.emplace(Cell{ i, k }, 0.0); }
    // the aisle's own sides: up to the stage's front, nobody off it
    auto x_of = [&](int i) { return x0 + i * CELL; };
    int front = P.door_line;
    const int lo = cx - half - 1, hi = cx + half;
    int gap = 0;
    for (int k = idiv(P.door_line - zmin, CELL); k < nz; k++) {
        bool closed_l = false, closed_r = false;
        for (int j = 0; j < 3; j++) {
            const Cell l{ lo - j, k }, rr{ hi + j, k };
            if (blocked.count(l) || !ground.count(l)) closed_l = true;
            if (blocked.count(rr) || !ground.count(rr)) closed_r = true;
        }
        if (closed_l && closed_r) { gap = 0; front = zmin + (k + 1) * CELL; }
        else if (++gap > 4) break;
    }
    r.front = front;
    double zback = -1e300;
    for (const Tri& t : r.steep) zback = std::max(zback, std::max({ t[0][2], t[1][2], t[2][2] }));
    zback = (r.steep.empty() ? zmax : zback) + BACK_MARGIN;
    CellSet free_;
    for (const auto& [c, g] : ground) {
        (void)g;
        if (blocked.count(c)) continue;
        if (!(zmin + (c.second + 1) * CELL <= zback)) continue;
        if (zmin + c.second * CELL >= front || (x_of(c.first) >= -P.aisle_x && x_of(c.first) + CELL <= P.aisle_x)) free_.insert(c);
    }
    CellSet fit;
    for (const Cell& c : free_) {
        bool all = true;
        for (int a = 0; a < ROOM && all; a++) for (int b = 0; b < ROOM && all; b++) all = free_.count({ c.first + a, c.second + b }) > 0;
        if (all) fit.insert(c);
    }
    CellSet seen_fit;
    for (const Cell& c : fit)
        if (c.second == 0 && !seen_fit.count(c)) for (const Cell& e : flood(c, [&](const Cell& x) { return fit.count(x) > 0; })) seen_fit.insert(e);
    for (const Cell& c : seen_fit) for (int a = 0; a < ROOM; a++) for (int b = 0; b < ROOM; b++) r.walk.insert({ c.first + a, c.second + b });
    if (!r.walk.count(start)) r.walk = flood(start, [&](const Cell& x) { return free_.count(x) > 0; });
}

// the walkable area's edge, each piece with the walkable side on its right
std::map<Pt, std::vector<Pt>> edges_of(const CellSet& walk, int x0, int zmin) {
    std::map<Pt, std::vector<Pt>> out;
    std::vector<Cell> cells(walk.begin(), walk.end());
    std::sort(cells.begin(), cells.end());
    for (const Cell& c : cells) {
        const int i = c.first, k = c.second, x = x0 + i * CELL, z = zmin + k * CELL;
        if (!walk.count({ i, k - 1 }) && k > 0) out[{ x + CELL, z }].push_back({ x, z });
        if (!walk.count({ i, k + 1 })) out[{ x, z + CELL }].push_back({ x + CELL, z + CELL });
        if (!walk.count({ i - 1, k })) out[{ x, z }].push_back({ x, z + CELL });
        if (!walk.count({ i + 1, k })) out[{ x + CELL, z + CELL }].push_back({ x + CELL, z });
    }
    return out;
}

// Takes the next edge out of a point when tracing an outline, removing it
// from the set. Where several edges leave the point, the one chosen is the
// one that turns furthest to one side of the edge just walked (the smallest
// cross product), which keeps the trace hugging the outline.
bool take(std::map<Pt, std::vector<Pt>>& edges, const Pt& a, const Pt* came, Pt& b) {
    auto it = edges.find(a);
    if (it == edges.end() || it->second.empty()) return false;
    auto& opts = it->second;
    if (opts.size() == 1 || !came) { b = opts.front(); opts.erase(opts.begin()); return true; }
    const int dx = a.first - came->first, dz = a.second - came->second;
    size_t best = 0; long long bt = 0;
    for (size_t j = 0; j < opts.size(); j++) {
        // The cross product of the edge just walked with each candidate; the
        // smallest one turns furthest to one side.
        const long long t = (long long)dx * (opts[j].second - a.second) - (long long)dz * (opts[j].first - a.first);
        if (j == 0 || t < bt) { bt = t; best = j; }
    }
    b = opts[best]; opts.erase(opts.begin() + long(best));
    return true;
}

// Traces the outline of the walkable area from its edges into one path from
// the aisle's start, plus any closed loops inside it (props). Fails with a
// reason if an edge runs out or never ends.
bool trace(std::map<Pt, std::vector<Pt>> edges, const Params& P, int zmin, std::vector<Pt>& path, std::vector<std::vector<Pt>>& loops, std::string& why) {
    path = { { -P.aisle_x, zmin } };
    Pt a = path[0], came{}; bool have = false;
    for (;;) {
        Pt b;
        if (!take(edges, a, have ? &came : nullptr, b)) { why = "the edge stops at " + std::to_string(a.first) + "," + std::to_string(a.second); return false; }
        path.push_back(b); came = a; have = true; a = b;
        if (a == Pt{ P.aisle_x, zmin }) break;
        if (path.size() > 100000) { why = "the edge goes on and on"; return false; }
    }
    std::vector<Pt> keys;
    for (const auto& kv : edges) keys.push_back(kv.first);
    for (const Pt& s : keys) {
        while (!edges[s].empty()) {
            std::vector<Pt> lp{ s };
            Pt c = s, cm{}; bool hv = false;
            for (;;) {
                Pt b;
                if (!take(edges, c, hv ? &cm : nullptr, b)) { why = "a loop stops"; return false; }
                if (b == s) break;
                lp.push_back(b); cm = c; hv = true; c = b;
            }
            loops.push_back(lp);
        }
    }
    return true;
}

// Simplifies a line of points with the Douglas-Peucker method to a tolerance.
std::vector<Pt> dp(const std::vector<Pt>& pts, double tol) {
    if (pts.size() < 3) return pts;
    const Pt a = pts.front(), b = pts.back();
    const double dx = b.first - a.first, dz = b.second - a.second, l = std::hypot(dx, dz);
    double far = -1.0; size_t at = 0;
    for (size_t i = 1; i + 1 < pts.size(); i++) {
        const Pt& p = pts[i];
        const double d = l != 0.0 ? std::fabs((p.first - a.first) * dz - (p.second - a.second) * dx) / l : std::hypot(p.first - a.first, p.second - a.second);
        if (d > far) { far = d; at = i; }
    }
    if (far <= tol) return { a, b };
    auto one = dp(std::vector<Pt>(pts.begin(), pts.begin() + long(at) + 1), tol);
    const auto two = dp(std::vector<Pt>(pts.begin() + long(at), pts.end()), tol);
    one.pop_back();
    one.insert(one.end(), two.begin(), two.end());
    return one;
}

// Simplifies a closed loop: split at its two farthest-apart points, and each
// half simplified.
std::vector<Pt> simplify_loop(const std::vector<Pt>& lp, double tol) {
    size_t a = 0; long long best = -1;
    for (size_t i = 0; i < lp.size(); i++) {
        const long long d = (long long)(lp[i].first - lp[0].first) * (lp[i].first - lp[0].first) + (long long)(lp[i].second - lp[0].second) * (lp[i].second - lp[0].second);
        if (d > best) { best = d; a = i; }
    }
    auto one = dp(std::vector<Pt>(lp.begin(), lp.begin() + long(a) + 1), tol);
    std::vector<Pt> rest(lp.begin() + long(a), lp.end()); rest.push_back(lp[0]);
    auto two = dp(rest, tol);
    one.pop_back(); two.pop_back();
    one.insert(one.end(), two.begin(), two.end());
    return one;
}

// Twice the signed area of a loop.
long long area2(const std::vector<Pt>& lp) {
    long long s = 0;
    for (size_t i = 0; i < lp.size(); i++) { const Pt& p = lp[i]; const Pt& q = lp[(i + 1) % lp.size()]; s += (long long)p.first * q.second - (long long)q.first * p.second; }
    return s;
}

// The convex hull of a set of points.
std::vector<Pt> convex_hull(const std::vector<Pt>& lp) {
    std::vector<Pt> ps = lp;
    std::sort(ps.begin(), ps.end());
    ps.erase(std::unique(ps.begin(), ps.end()), ps.end());
    if (ps.size() <= 2) return ps;
    auto cross = [](const Pt& o, const Pt& a, const Pt& b) -> long long {
        return (long long)(a.first - o.first) * (b.second - o.second) - (long long)(a.second - o.second) * (b.first - o.first);
    };
    std::vector<Pt> lo, hi;
    for (const Pt& p : ps) {
        while (lo.size() >= 2 && cross(lo[lo.size() - 2], lo.back(), p) <= 0) lo.pop_back();
        lo.push_back(p);
    }
    for (auto it = ps.rbegin(); it != ps.rend(); ++it) {
        while (hi.size() >= 2 && cross(hi[hi.size() - 2], hi.back(), *it) <= 0) hi.pop_back();
        hi.push_back(*it);
    }
    lo.pop_back(); hi.pop_back();
    lo.insert(lo.end(), hi.begin(), hi.end());
    if ((area2(lo) > 0) != (area2(lp) > 0)) std::reverse(lo.begin(), lo.end());
    return lo;
}

// 1 a crash (something behind the wall in a man's way), 0 a drop (the floor's edge, nothing there)
int wall_kind(const Pt& a, const Pt& b, const Solve& r) {
    const double dx = b.first - a.first, dz = b.second - a.second;
    double L = std::hypot(dx, dz); if (L == 0.0) L = 1.0;
    const double bx = -dz / L, bz = dx / L;
    const int n = std::max(1, int(fdiv(L, CELL)));
    int hits = 0;
    for (int j = 0; j < n; j++) {
        const double t = (j + .5) / n, x = a.first + t * dx, z = a.second + t * dz;
        const Cell c0{ int(fdiv(x - bx * CELL * .7 - r.x0, CELL)), int(fdiv(z - bz * CELL * .7 - r.zmin, CELL)) };
        const auto gi = r.ground.find(c0);
        const double g = gi == r.ground.end() ? 0.0 : gi->second;
        bool found = false;
        for (int s = 1; s < BUMP + 2 && !found; s++) {
            const Cell c{ int(fdiv(x + bx * s * CELL * .7 - r.x0, CELL)), int(fdiv(z + bz * s * CELL * .7 - r.zmin, CELL)) };
            if (r.blocked.count(c)) found = true;
        }
        if (!found) {
            const double px = x + bx * BEHIND / 2.0, pz = z + bz * BEHIND / 2.0;
            for (const Tri& t3 : r.steep) {
                const double xmax = std::max({ t3[0][0], t3[1][0], t3[2][0] }), xmin = std::min({ t3[0][0], t3[1][0], t3[2][0] });
                const double zmx = std::max({ t3[0][2], t3[1][2], t3[2][2] }), zmn = std::min({ t3[0][2], t3[1][2], t3[2][2] });
                if (xmax < px - BEHIND || xmin > px + BEHIND || zmx < pz - BEHIND || zmn > pz + BEHIND) continue;
                const auto cut = slab(t3, g + BODY0, g + BODY1);
                if (cut.empty()) continue;
                for (const auto& q : cut) {
                    const double d = (q[0] - x) * bx + (q[1] - z) * bz;
                    if (0 <= d && d <= BEHIND && std::fabs((q[0] - x) * bz - (q[1] - z) * bx) <= std::max<double>(CELL * 2, BEHIND)) { found = true; break; }
                }
                if (found) break;
            }
        }
        if (found) hits++;
    }
    return hits * 3 >= n ? 1 : 0;
}

}  // namespace

// Makes the walk-in data for an arena: solves the walkable area, traces and
// simplifies its outline and the props inside it, and writes the walls, the
// door, the map and the raised floor strips in the form the game's own arenas
// have them. why says what went wrong.
bool make(const std::vector<Tri>& set_tris, const std::vector<Tri>& crowd_tris, const Params& P,
          nlohmann::json& out, std::string& why, const std::vector<Tri>* screen_walls) {
    if (set_tris.empty()) { why = "no aisle pieces"; return false; }
    Solve r;
    solve(set_tris, crowd_tris, screen_walls, P, r);
    std::vector<Pt> path;
    std::vector<std::vector<Pt>> loops;
    if (!trace(edges_of(r.walk, r.x0, r.zmin), P, r.zmin, path, loops, why)) return false;
    path = dp(path, SIMPLIFY);
    std::vector<std::vector<Pt>> props;
    for (const auto& lp : loops) {
        auto h = convex_hull(lp);
        if (h.size() < 3 || area2(h) == 0) h = lp;
        auto s = simplify_loop(h, SIMPLIFY);
        if (s.size() < 3) s = h;
        if (area2(s) == 0) { why = "a prop of no area"; return false; }
        props.push_back(s);
    }
    struct W { Pt a, b; int kind; };
    std::vector<W> ws;
    for (size_t i = 0; i + 1 < path.size(); i++) ws.push_back({ path[i], path[i + 1], wall_kind(path[i], path[i + 1], r) });
    // the running game's map
    int minx = INT32_MAX, maxx = INT32_MIN, minz = INT32_MAX, maxz = INT32_MIN;
    for (const Cell& c : r.walk) {
        const int x = r.x0 + c.first * CELL, z = r.zmin + c.second * CELL;
        minx = std::min(minx, x); maxx = std::max(maxx, x); minz = std::min(minz, z); maxz = std::max(maxz, z);
    }
    const int gx0 = idiv(minx, GRID) * GRID, gx1 = (idiv(maxx, GRID) + 1) * GRID, gz0 = idiv(minz, GRID) * GRID, gz1 = (idiv(maxz, GRID) + 1) * GRID;
    const int gw = (gx1 - gx0) / GRID, gh = (gz1 - gz0) / GRID;
    constexpr int NONE = INT32_MIN;
    std::vector<std::vector<int>> grid(size_t(gh), std::vector<int>(size_t(gw), NONE));    // (NONE: None)
    for (int gk = 0; gk < gh; gk++)
        for (int gi = 0; gi < gw; gi++) {
            double sum = 0; int have = 0, all = 0;
            for (int a = 0; a < GRID / CELL; a++)
                for (int b = 0; b < GRID / CELL; b++) {
                    const Cell c{ idiv(gx0 + gi * GRID + a * CELL - r.x0, CELL), idiv(gz0 + gk * GRID + b * CELL - r.zmin, CELL) };
                    all++;
                    if (r.walk.count(c)) { sum += r.ground.at(c); have++; }
                }
            if (have * 2 >= all) grid[size_t(gk)][size_t(gi)] = int(pyround(sum / have));
        }
    const int front = std::min(r.front, maxz + CELL - 100);
    double crowd_z = 0, crowd_y = 0; bool rows = false;
    for (const Tri& t : crowd_tris) {
        const double ymax = std::max({ t[0][1], t[1][1], t[2][1] }), zmx = std::max({ t[0][2], t[1][2], t[2][2] });
        const double axmin = std::min({ std::fabs(t[0][0]), std::fabs(t[1][0]), std::fabs(t[2][0]) });
        if (ymax <= 300 && zmx > P.door_line && axmin <= 1200) {
            for (const auto& v : t) { if (!rows || v[2] > crowd_z) crowd_z = v[2]; if (!rows || v[1] > crowd_y) crowd_y = v[1]; rows = true; }
        }
    }
    const int bbox3 = maxz + CELL;
    // Helper to test whether an (x, z) point sits on a walkable grid cell.
    auto clear = [&](double x, double z) {
        const int i = int(fdiv(x - gx0, GRID)), k = int(fdiv(z - gz0, GRID));
        return i >= 0 && i < gw && k >= 0 && k < gh && grid[size_t(k)][size_t(i)] != NONE;
    };
    // Helper to test whether any closed prop loop occludes x in [mx-10, mx+10] between front and mz-20.
    auto prop_los_ok = [&](int mx, int mz) -> bool {
        for (const auto& lp : props) {
            for (size_t pi = 0; pi < lp.size(); pi++) {
                const Pt& a = lp[pi], &b = lp[(pi + 1) % lp.size()];
                const int xmin = std::min(a.first, b.first), xmax = std::max(a.first, b.first);
                if (xmax < mx - 10 || xmin > mx + 10) continue;
                int z_at = std::min(a.second, b.second);
                if (a.first != b.first) {
                    const int cx = std::max(xmin, std::min(xmax, mx));
                    z_at = a.second + int(std::llround(double(b.second - a.second) * double(cx - a.first) / double(b.first - a.first)));
                }
                if (z_at > front && z_at < mz - 20) return false;
            }
        }
        return true;
    };
    // Place the backstage Irish-whip door at the actual unobstructed visual entrance opening on the stage perimeter.
    // Searches the full stage width so off-center portals and stages with center minitron/prop islands get their
    // trigger at the real opening instead of behind a solid center prop or on a solid low-Y video wall.
    struct D { Pt a, b; int crash, door; };
    std::vector<D> wd;
    for (const W& w : ws) wd.push_back({ w.a, w.b, w.kind, 0 });
    bool have_door = false; Pt door_at{};
    if (P.door_id) {
        auto along = [&](size_t k) { const Pt a = wd[k].a, b = wd[k].b; return b.first - a.first > 0 && std::abs(b.second - a.second) <= b.first - a.first; };
        auto along_wide = [&](size_t k) { const Pt a = wd[k].a, b = wd[k].b; return b.first - a.first > 0 && std::abs(b.second - a.second) <= 2 * (b.first - a.first); };
        auto step = [&](size_t k) { const Pt a = wd[k].a, b = wd[k].b; return a.first == b.first && std::abs(b.second - a.second) > 0 && std::abs(b.second - a.second) <= DOOR_STEP; };
        auto z_at = [&](size_t k, int x) { const Pt a = wd[k].a, b = wd[k].b; return a.second + idiv((b.second - a.second) * (x - a.first), b.first - a.first); };
        auto backed_by_screen = [&](size_t k, int l, int h) -> bool {
            if (r.screen_blocked.empty()) return false;
            const Pt a = wd[k].a, b = wd[k].b;
            const double dx = b.first - a.first, dz = b.second - a.second;
            double L = std::hypot(dx, dz); if (L == 0.0) L = 1.0;
            const double bx = -dz / L, bz = dx / L;
            const int samples = std::max(3, (h - l) / CELL);
            int hits = 0;
            for (int s = 0; s < samples; s++) {
                const int sx = l + idiv((h - l) * (2 * s + 1), 2 * samples);
                const int sz = z_at(k, sx);
                bool hit = false;
                for (int d = 1; d <= 3 && !hit; d++) {
                    const Cell c{ int(fdiv(sx + bx * d * CELL * 0.7 - r.x0, CELL)),
                                  int(fdiv(sz + bz * d * CELL * 0.7 - r.zmin, CELL)) };
                    if (r.screen_blocked.count(c)) hit = true;
                }
                if (hit) hits++;
            }
            return hits * 2 > samples;
        };
        using Score = std::tuple<int, int, int, int, int, int, int, int>;
        bool any = false; Score best_score{}; size_t bi = 0; int blo = 0, bhi = 0;
        auto consider_win = [&](size_t k, int l, int h, int min_w) {
            if (h - l < min_w) return;
            const int mx = idiv(l + h, 2);
            if (std::abs(mx) > 1800) return;
            const int zm = z_at(k, mx);
            const int deep_stage = (zm >= front + 60) ? 1 : 0;
            const int los_ok = prop_los_ok(mx, zm) ? 1 : 0;
            const int not_screen = backed_by_screen(k, l, h) ? 0 : 1;
            const int clear_front = (clear(mx, zm - 40) && clear(mx, zm - 80)) ? 1 : 0;
            // Bucket center proximity by 80u so an actual center opening always beats a far wing,
            // while among openings in the same X band, the deeper back-of-stage recess wins.
            const int center_bucket = -(std::abs(mx) / 80);
            const Score sc{ los_ok, not_screen, clear_front, deep_stage, center_bucket, zm, h - l, -int(k) };
            if (!any || sc > best_score) { any = true; best_score = sc; bi = k; blo = l; bhi = h; }
        };
        auto scan_pass = [&](bool wide, int min_w) {
            for (size_t k = 1; k + 1 < wd.size(); k++) {
                if (!(wide ? along_wide(k) : along(k))) continue;
                const int sa = wd[k].a.first, sb = wd[k].b.first;
                if (sb - sa < min_w) continue;
                // Always test the centered [-DOOR_HALF, +DOOR_HALF] window when this edge crosses center.
                if (sa < DOOR_HALF && sb > -DOOR_HALF) {
                    consider_win(k, std::max(sa, -DOOR_HALF), std::min(sb, DOOR_HALF), min_w);
                }
                // Slide full-width (180u) and flanking-corridor (100u, 80u) windows across the edge so
                // off-center portals and narrow flanking gaps beside wide center props/screens are found.
                const int widths[3] = { std::min(2 * DOOR_HALF, sb - sa), std::min(DOOR_MIN + 20, sb - sa), std::min(DOOR_MIN, sb - sa) };
                for (int wi = 0; wi < 3; wi++) {
                    const int win_w = widths[wi];
                    if (win_w < min_w) continue;
                    if (wi > 0 && win_w == widths[wi - 1]) continue;
                    for (int x = sa; x + win_w <= sb; x += CELL * 2) {
                        consider_win(k, x, x + win_w, min_w);
                    }
                    consider_win(k, sb - win_w, sb, min_w);
                }
            }
        };
        scan_pass(false, DOOR_MIN);
        if (!any) scan_pass(true, DOOR_MIN);
        if (!any) scan_pass(true, DOOR_MIN / 2);
        if (any) {
            size_t i = bi, j = bi;
            int lo = blo, hi = bhi;
            if (hi - lo < 2 * DOOR_HALF) {
                const int mid = idiv(lo + hi, 2);
                const int want_lo = mid - DOOR_HALF, want_hi = mid + DOOR_HALF;
                while (lo > want_lo && i >= 3 && step(i - 1) && along(i - 2)) {
                    const int nlo = std::max(wd[i - 2].a.first, want_lo);
                    if (backed_by_screen(i - 2, nlo, wd[i - 2].b.first)) break;
                    i -= 2; lo = nlo;
                }
                while (hi < want_hi && j + 2 <= wd.size() - 2 && step(j + 1) && along(j + 2)) {
                    const int nhi = std::min(wd[j + 2].b.first, want_hi);
                    if (backed_by_screen(j + 2, wd[j + 2].a.first, nhi)) break;
                    j += 2; hi = nhi;
                }
            }
            const Pt d0{ lo, z_at(i, lo) }, d1{ hi, z_at(j, hi) };
            const Pt a = wd[i].a, b = wd[j].b;
            const int cra = wd[i].crash, crb = wd[j].crash;
            std::vector<D> mid;
            if (d0 != a) mid.push_back({ a, d0, cra, 0 });
            mid.push_back({ d0, d1, 1, P.door_id });
            if (d1 != b) mid.push_back({ d1, b, crb, 0 });
            std::vector<D> nw(wd.begin(), wd.begin() + long(i));
            nw.insert(nw.end(), mid.begin(), mid.end());
            nw.insert(nw.end(), wd.begin() + long(j) + 1, wd.end());
            wd = nw;
            have_door = true; door_at = { idiv(d0.first + d1.first, 2), idiv(d0.second + d1.second, 2) };
        }
    }
    // the raised ground as floor strips (rs_floors)
    struct S { int x0, x1, z0, z1, y0, y1; };
    std::vector<S> strips, fl;
    for (int k = 0; k < gh; k++) {
        const auto& row = grid[size_t(k)];
        int i = 0;
        while (i < gw) {
            const int h = row[size_t(i)];
            if (h == NONE || h < 8) { i++; continue; }
            int j = i;
            while (j + 1 < gw && row[size_t(j + 1)] != NONE && std::abs(row[size_t(j + 1)] - h) <= 4) j++;
            strips.push_back({ gx0 + i * GRID, gx0 + (j + 1) * GRID, gz0 + k * GRID, gz0 + (k + 1) * GRID, h, h });
            i = j + 1;
        }
    }
    for (const S& t : strips) {
        bool merged = false;
        for (S& o : fl) {
            if (o.x0 == t.x0 && o.x1 == t.x1 && o.z1 == t.z0) {
                const double n_ = double(o.z1 - o.z0) / GRID;
                const double slope = n_ != 0.0 ? double(o.y1 - o.y0) / n_ : 0.0;
                if (std::fabs((t.y0 + slope) - (n_ != 0.0 ? o.y1 + slope : double(t.y0))) <= 6 || (o.y1 == o.y0 && o.y0 == t.y0)) {
                    o.z1 = t.z1; o.y1 = t.y1; merged = true; break;
                }
            }
        }
        if (!merged) fl.push_back(t);
    }
    std::stable_sort(fl.begin(), fl.end(), [](const S& a, const S& b) { return (a.x1 - a.x0) * (a.z1 - a.z0) > (b.x1 - b.x0) * (b.z1 - b.z0); });
    if (fl.size() > 24) fl.resize(24);
    int floor_end = INT32_MAX;
    for (const S& o : fl) if (std::abs(o.x0 + o.x1) <= 400) floor_end = std::min(floor_end, o.z0);
    if (floor_end == INT32_MAX) floor_end = bbox3 + 200;
    const bool center_door = have_door && std::abs(door_at.first) <= 120;
    auto center_stage_arrive_z = [&]() -> int {
        const int ci0 = std::clamp(idiv(0 - gx0, GRID), 0, gw - 1);
        const int rk_start = std::clamp(idiv(front - gz0, GRID), 0, gh - 1);
        int center_max_z = front + 120;
        int gap = 0;
        for (int rk = rk_start; rk < gh; ++rk) {
            if (grid[size_t(rk)][size_t(ci0)] != NONE) {
                center_max_z = gz0 + rk * GRID;
                gap = 0;
            } else {
                gap++;
                if (gap >= 2 && rk > rk_start + 3) break;
            }
        }
        return std::max(front + 120, center_max_z - GRID);
    };
    Pt arrive = center_door ? Pt{ door_at.first, door_at.second - 60 } : Pt{ 0, center_stage_arrive_z() };
    // Never place Royal Rumble / backstage arrival behind a solid stage prop along arrive.first.
    // Pull arrive forward to 80u in front of any prop crossing arrive.first, and ensure it lands on walkable ground.
    {
        const int ax = arrive.first;
        int z_block = INT32_MAX;
        for (const auto& lp : props) {
            for (size_t i = 0; i < lp.size(); i++) {
                const Pt& a = lp[i], &b = lp[(i + 1) % lp.size()];
                if ((a.first <= ax && b.first >= ax) || (b.first <= ax && a.first >= ax)) {
                    int z_at = a.second;
                    if (a.first != b.first) {
                        z_at = a.second + int(std::llround(double(b.second - a.second) * double(ax - a.first) / double(b.first - a.first)));
                    } else {
                        z_at = std::min(a.second, b.second);
                    }
                    if (z_at > front && z_at < arrive.second) z_block = std::min(z_block, z_at);
                }
            }
        }
        if (z_block != INT32_MAX) {
            arrive = { ax, std::max(front + 40, z_block - 80) };
        }
        while (arrive.second > front + 40 && !clear(arrive.first, arrive.second)) {
            arrive.second -= 20;
        }
    }
    // QA: a crash wall facing the ring with room in front of it, a prop's if there is one (rs_crash_target)
    bool qany = false; std::tuple<int, double> qbest{}; std::array<int, 3> q{ 0, bbox3, 0 };
    auto consider = [&](int prop, const Pt& a, const Pt& b, int crash) {
        if (!crash) return;
        const double dx = b.first - a.first, dz = b.second - a.second, L = std::sqrt(dx * dx + dz * dz);
        if (L < 40 || dz / L * dz / L > 0.25 || dx <= 0) return;
        double mx = (a.first + b.first) / 2.0; const double mz = (a.second + b.second) / 2.0;
        if (have_door && std::fabs(mz - door_at.second) < 60 && std::fabs(mx - door_at.first) < DOOR_HALF + 50) {
            mx = door_at.first - (DOOR_HALF + 60);
            if (mx < std::min(a.first, b.first) + 20) mx = door_at.first + DOOR_HALF + 60;
            if (mx > std::max(a.first, b.first) - 20) return;
        }
        for (int d = 40; d < 340; d += 40) for (int o : { -40, 0, 40 }) if (!clear(mx + o, mz - d)) return;
        const auto score = std::make_tuple(prop, -std::fabs(mx));
        if (!qany || score > qbest) { qany = true; qbest = score; q = { int(mx), int(mz), prop }; }
    };
    for (const auto& s : props) for (size_t i = 0; i < s.size(); i++) consider(1, s[i], s[(i + 1) % s.size()], 1);
    for (const W& w : ws) consider(0, w.a, w.b, w.kind);
    // out
    nlohmann::json cells = nlohmann::json::array();
    for (const auto& row : grid) for (int h : row) cells.push_back(h == NONE ? 255 : std::max(0, std::min(254, idiv(h + 1, 2))));
    nlohmann::json jp = nlohmann::json::array(), jr = nlohmann::json::array(), jf = nlohmann::json::array();
    for (const D& d : wd) jp.push_back({ d.a.first, d.a.second, d.b.first, d.b.second, d.door ? 2 : d.crash });
    for (const auto& s : props) {
        nlohmann::json one = nlohmann::json::array();
        for (size_t i = 0; i < s.size(); i++) one.push_back({ s[i].first, s[i].second, s[(i + 1) % s.size()].first, s[(i + 1) % s.size()].second });
        jr.push_back(one);
    }
    for (const S& o : fl) jf.push_back({ o.x0, o.x1, o.z0, o.z1, o.y0, o.y1 });
    out = { { "version", kWalkVersion }, { "mouth_z", P.mouth_z }, { "aisle_x", P.aisle_x }, { "door_line", P.door_line }, { "door_id", P.door_id }, { "front", front },
            { "crowd_z", int(crowd_z) }, { "crowd_y", int(crowd_y) },
            { "grid", { { "x0", gx0 }, { "z0", gz0 }, { "w", gw }, { "h", gh }, { "cells", cells } } },
            { "path", jp }, { "props", jr }, { "floors", jf }, { "floor_end", floor_end },
            { "arrive", { arrive.first, arrive.second } }, { "crash_test", { q[0], q[1], q[2] } } };
    return true;
}

bool upgrade_walk_to_current(nlohmann::json& walk) {
    if (!walk.is_object()) return false;
    const int ver = walk.value("version", 0);
    if (ver < 1 || ver >= kWalkVersion) return false;
    if (!walk.contains("grid") || !walk["grid"].is_object()) return false;
    const auto& g = walk["grid"];
    const int gw = g.value("w", 0), gh = g.value("h", 0);
    const int gx0 = g.value("x0", 0), gz0 = g.value("z0", 0);
    if (gw <= 0 || gh <= 0 || !g.contains("cells") || !g["cells"].is_array() ||
        g["cells"].size() != size_t(gw) * size_t(gh)) {
        return false;
    }
    const auto& cells = g["cells"];
    const int front = walk.value("front", 0);
    if (walk.contains("arrive") && walk["arrive"].is_array() && walk["arrive"].size() >= 2) {
        const int arr_x = walk["arrive"][0].get<int>();
        if (std::abs(arr_x) > 120) {
            const int ci0 = std::clamp(idiv(0 - gx0, GRID), 0, gw - 1);
            const int rk_start = std::clamp(idiv(front - gz0, GRID), 0, gh - 1);
            int center_max_z = front + 120;
            int gap = 0;
            for (int rk = rk_start; rk < gh; ++rk) {
                if (cells[size_t(rk * gw + ci0)].get<int>() != 255) {
                    center_max_z = gz0 + rk * GRID;
                    gap = 0;
                } else {
                    gap++;
                    if (gap >= 2 && rk > rk_start + 3) break;
                }
            }
            int arr_z = std::max(front + 120, center_max_z - GRID);
            // Respect any solid center-crossing stage prop along X=0, matching wwe13_walk::make().
            if (walk.contains("props") && walk["props"].is_array()) {
                int z_block = INT32_MAX;
                for (const auto& lp : walk["props"]) {
                    if (!lp.is_array()) continue;
                    for (const auto& seg : lp) {
                        if (!seg.is_array() || seg.size() < 4) continue;
                        const int ax = seg[0].get<int>(), az = seg[1].get<int>();
                        const int bx = seg[2].get<int>(), bz = seg[3].get<int>();
                        if ((ax <= 0 && bx >= 0) || (bx <= 0 && ax >= 0)) {
                            int z_at = az;
                            if (ax != bx) {
                                z_at = az + int(std::llround(double(bz - az) * double(0 - ax) / double(bx - ax)));
                            } else {
                                z_at = std::min(az, bz);
                            }
                            if (z_at > front && z_at < arr_z) z_block = std::min(z_block, z_at);
                        }
                    }
                }
                if (z_block != INT32_MAX) {
                    arr_z = std::max(front + 40, z_block - 80);
                }
            }
            while (arr_z > front + 40) {
                const int rk = std::clamp(idiv(arr_z - gz0, GRID), 0, gh - 1);
                if (cells[size_t(rk * gw + ci0)].get<int>() != 255) break;
                arr_z -= 20;
            }
            walk["arrive"] = { 0, arr_z };
        }
    }
    walk["version"] = kWalkVersion;
    return true;
}

}  // namespace wwe13_walk
