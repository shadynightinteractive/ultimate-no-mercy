// See aki_crowd_rig.h.
#include "aki_crowd_rig.h"

#include <algorithm>
#include <cmath>
#include <map>

namespace aki_crowd {
namespace {

// ---- small vector maths ------------------------------------------------------------------------------------------------------
Vec3 add(const Vec3& a, const Vec3& b) { return { a[0] + b[0], a[1] + b[1], a[2] + b[2] }; }
Vec3 sub(const Vec3& a, const Vec3& b) { return { a[0] - b[0], a[1] - b[1], a[2] - b[2] }; }
Vec3 mul(const Vec3& a, float k) { return { a[0] * k, a[1] * k, a[2] * k }; }
float dot(const Vec3& a, const Vec3& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
Vec3 cross(const Vec3& a, const Vec3& b) { return { a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0] }; }
float len(const Vec3& a) { return std::sqrt(dot(a, a)); }
Vec3 unit(const Vec3& a) { const float l = len(a); return l > 1e-12f ? mul(a, 1.0f / l) : Vec3{ 0, 0, 0 }; }
Vec3 lerp(const Vec3& a, const Vec3& b, float t) { return add(mul(a, 1.0f - t), mul(b, t)); }
float smooth(float t) { t = std::min(1.0f, std::max(0.0f, t)); return t * t * (3.0f - 2.0f * t); }

// A 3x3 turn, q = M v (column vectors), stored by rows.
struct M3 { float m[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 }; };
Vec3 mv(const M3& M, const Vec3& v) {
    return { M.m[0] * v[0] + M.m[1] * v[1] + M.m[2] * v[2], M.m[3] * v[0] + M.m[4] * v[1] + M.m[5] * v[2], M.m[6] * v[0] + M.m[7] * v[1] + M.m[8] * v[2] };
}
M3 mm(const M3& A, const M3& B) {
    M3 o;
    for (int r = 0; r < 3; r++) for (int c = 0; c < 3; c++) o.m[r * 3 + c] = A.m[r * 3] * B.m[c] + A.m[r * 3 + 1] * B.m[3 + c] + A.m[r * 3 + 2] * B.m[6 + c];
    return o;
}
M3 transposed(const M3& A) { M3 o; for (int r = 0; r < 3; r++) for (int c = 0; c < 3; c++) o.m[r * 3 + c] = A.m[c * 3 + r]; return o; }
// The turn by ang about a unit axis (Rodrigues).
M3 axis_angle(const Vec3& a, float ang) {
    const float c = std::cos(ang), s = std::sin(ang), k = 1.0f - c;
    M3 o;
    o.m[0] = c + a[0] * a[0] * k;        o.m[1] = a[0] * a[1] * k - a[2] * s; o.m[2] = a[0] * a[2] * k + a[1] * s;
    o.m[3] = a[1] * a[0] * k + a[2] * s; o.m[4] = c + a[1] * a[1] * k;        o.m[5] = a[1] * a[2] * k - a[0] * s;
    o.m[6] = a[2] * a[0] * k - a[1] * s; o.m[7] = a[2] * a[1] * k + a[0] * s; o.m[8] = c + a[2] * a[2] * k;
    return o;
}
// The shortest turn that takes unit a onto unit b.
M3 arc(const Vec3& a, const Vec3& b) {
    const float c = std::min(1.0f, std::max(-1.0f, dot(a, b)));
    Vec3 ax = cross(a, b);
    if (len(ax) < 1e-6f) {
        if (c > 0) return M3{};
        ax = std::fabs(a[0]) < 0.9f ? cross(a, Vec3{ 1, 0, 0 }) : cross(a, Vec3{ 0, 1, 0 });     // (opposite: a half turn about any side axis)
    }
    return axis_angle(unit(ax), std::acos(c));
}
// A turn as its axis and angle. False for no turn at all.
bool to_axis_angle(const M3& R, Vec3& axis, float& ang) {
    const float c = std::min(1.0f, std::max(-1.0f, (R.m[0] + R.m[4] + R.m[8] - 1.0f) * 0.5f));
    ang = std::acos(c);
    if (ang < 1e-5f) return false;
    Vec3 a{ R.m[7] - R.m[5], R.m[2] - R.m[6], R.m[3] - R.m[1] };
    if (len(a) < 1e-5f) {                                   // (a half turn: the axis from the diagonal)
        a = { std::sqrt(std::max(0.0f, (R.m[0] + 1.0f) * 0.5f)), std::sqrt(std::max(0.0f, (R.m[4] + 1.0f) * 0.5f)), std::sqrt(std::max(0.0f, (R.m[8] + 1.0f) * 0.5f)) };
        if (R.m[1] < 0) a[1] = -a[1];
        if (R.m[2] < 0) a[2] = -a[2];
    }
    axis = unit(a);
    return true;
}

// ---- a part's box, and picking points ---------------------------------------------------------------------------------------
struct Box { Vec3 lo{ 1e30f, 1e30f, 1e30f }, hi{ -1e30f, -1e30f, -1e30f }, c{ 0, 0, 0 }; size_t n = 0; };
void grow(Box& b, const Vec3& p) {
    for (size_t k = 0; k < 3; k++) { b.lo[k] = std::min(b.lo[k], p[k]); b.hi[k] = std::max(b.hi[k], p[k]); b.c[k] += p[k]; }
    b.n++;
}
void close(Box& b) { if (b.n) b.c = mul(b.c, 1.0f / float(b.n)); }
Box box_of(const SrcPart& p) { Box b; for (const Vec3& v : p.pos) grow(b, v); close(b); return b; }

using Pick = std::vector<std::pair<int, int>>;              // (part index, point index)
bool base_part(const SrcPart& p) { return p.k < PART_FIRST_EXTRA || (p.k >= 22 && p.k <= 24); }
Pick pick_seg(const std::vector<SrcPart>& parts, std::initializer_list<Seg> segs) {
    Pick o;
    for (size_t i = 0; i < parts.size(); i++) {
        if (!base_part(parts[i]) || std::find(segs.begin(), segs.end(), parts[i].seg) == segs.end()) continue;
        for (size_t j = 0; j < parts[i].pos.size(); j++) o.push_back({ int(i), int(j) });
    }
    return o;
}
Pick pick_part(const std::vector<SrcPart>& parts, int k) {
    Pick o;
    for (size_t i = 0; i < parts.size(); i++)
        if (parts[i].k == k) for (size_t j = 0; j < parts[i].pos.size(); j++) o.push_back({ int(i), int(j) });
    return o;
}
const Vec3& at(const std::vector<SrcPart>& parts, const std::pair<int, int>& i) { return parts[size_t(i.first)].pos[size_t(i.second)]; }
Vec3 centroid(const std::vector<SrcPart>& parts, const Pick& s) {
    Vec3 c{ 0, 0, 0 };
    for (const auto& i : s) c = add(c, at(parts, i));
    return s.empty() ? c : mul(c, 1.0f / float(s.size()));
}
// The points of a pick nearest its end against u: the first frac of its length along u.
Pick ring(const std::vector<SrcPart>& parts, const Pick& s, const Vec3& u, float frac) {
    float t0 = 1e30f, t1 = -1e30f;
    for (const auto& i : s) { const float t = dot(at(parts, i), u); t0 = std::min(t0, t); t1 = std::max(t1, t); }
    Pick o;
    const float cut = t0 + frac * (t1 - t0) + 1e-3f;
    for (const auto& i : s) if (dot(at(parts, i), u) <= cut) o.push_back(i);
    return o;
}
// How far a ring's points stand from its middle, across u.
float ring_radius(const std::vector<SrcPart>& parts, const Pick& r, const Vec3& u) {
    const Vec3 c = centroid(parts, r);
    float m = 0;
    for (const auto& i : r) { const Vec3 d = sub(at(parts, i), c); m = std::max(m, len(sub(d, mul(u, dot(d, u))))); }
    return m;
}

// ---- the fan's own joints, found on its parts (the AKI model's space) ---------------------------------------------------------
struct Landmarks {
    Vec3 hip[2]{}, knee[2]{}, shoulder[2]{}, elbow[2]{}, wrist[2]{}, tip[2]{};      // 0 the right side, 1 the left
    Vec3 neck{};
    float sole_y = 0, top_y = 0;
    float ring_hip[2]{}, ring_shoulder[2]{}, ring_neck = 0;
    float right_sign = -1.0f;                                // which way along x the model's right side is
    Pick wrist_ring[2];
};

const Seg UPPER[2] = { Seg::UpperArmR, Seg::UpperArmL }, FORE[2] = { Seg::ForearmR, Seg::ForearmL }, HAND[2] = { Seg::HandR, Seg::HandL };
const Seg THIGH[2] = { Seg::ThighR, Seg::ThighL }, SHIN[2] = { Seg::ShinR, Seg::ShinL }, FOOT[2] = { Seg::FootR, Seg::FootL };
const int PALM[2] = { PART_R_PALM, PART_L_PALM };

bool landmarks(const std::vector<SrcPart>& parts, Landmarks& L, std::string& why) {
    const Vec3 up{ 0, 1, 0 };
    L.sole_y = 1e30f;
    const Box pelvis = box_of(*std::find_if(parts.begin(), parts.end(), [](const SrcPart& p) { return p.k == PART_PELVIS; }));
    for (int s = 0; s < 2; s++) {
        const char* side = s ? "left" : "right";
        // the arm: shoulder, elbow, wrist, fingertips, along the arm as it hangs or reaches
        const Pick ua = pick_seg(parts, { UPPER[s] }), fa = pick_seg(parts, { FORE[s] }), hd = pick_seg(parts, { HAND[s] });
        const Pick palm = pick_part(parts, PALM[s]);
        if (ua.empty() || fa.empty() || hd.empty() || palm.empty()) { why = std::string("the fan has no whole ") + side + " arm"; return false; }
        const Vec3 u0 = unit(sub(centroid(parts, hd), centroid(parts, ua)));
        const Pick sh = ring(parts, ua, u0, 0.15f), el = ring(parts, fa, u0, 0.12f);
        L.wrist_ring[s] = ring(parts, palm, u0, 0.15f);
        L.elbow[s] = centroid(parts, el);
        L.wrist[s] = centroid(parts, L.wrist_ring[s]);
        const Vec3 shc = centroid(parts, sh);
        const float len_ua = dot(sub(L.elbow[s], shc), u0);
        L.shoulder[s] = add(shc, mul(u0, 0.10f * len_ua));            // (the joint sits a little inside the cap)
        L.ring_shoulder[s] = ring_radius(parts, sh, u0);
        const Vec3 uh = unit(sub(L.wrist[s], L.elbow[s]));
        float reach = 0;
        for (const auto& i : hd) reach = std::max(reach, dot(sub(at(parts, i), L.wrist[s]), uh));
        L.tip[s] = add(L.wrist[s], mul(uh, reach));
        if (len_ua < 1e-2f || len(sub(L.wrist[s], L.elbow[s])) < 1e-2f || reach < 1e-2f) { why = std::string("the fan's ") + side + " arm has no length"; return false; }
        // the leg: hip, knee, sole
        const Pick th = pick_seg(parts, { THIGH[s] }), shn = pick_seg(parts, { SHIN[s] }), lower = pick_seg(parts, { SHIN[s], FOOT[s] });
        if (th.empty() || shn.empty()) { why = std::string("the fan has no whole ") + side + " leg"; return false; }
        const Vec3 v0 = unit(sub(centroid(parts, lower), centroid(parts, th)));
        const Pick hp = ring(parts, th, v0, 0.15f), kn = ring(parts, shn, v0, 0.12f);
        L.knee[s] = centroid(parts, kn);
        const Vec3 hpc = centroid(parts, hp);
        const float len_th = dot(sub(L.knee[s], hpc), v0);
        L.hip[s] = add(hpc, mul(v0, 0.10f * len_th));
        L.ring_hip[s] = ring_radius(parts, hp, v0);
        for (const auto& i : th) L.sole_y = std::min(L.sole_y, at(parts, i)[1]);
        for (const auto& i : lower) L.sole_y = std::min(L.sole_y, at(parts, i)[1]);
        if (len_th < 1e-2f || L.knee[s][1] - L.sole_y < 1e-2f || L.hip[s][1] <= L.knee[s][1]) { why = std::string("the fan's ") + side + " leg isn't standing"; return false; }
    }
    // the neck's base: the neck part's lower ring, or the head's own (No Mercy's head part carries its neck)
    Pick nk = pick_seg(parts, { Seg::Neck });
    if (nk.empty()) nk = pick_part(parts, PART_HEAD);
    const Pick nr = ring(parts, nk, up, 0.12f);
    L.neck = centroid(parts, nr);
    L.ring_neck = ring_radius(parts, nr, up);
    L.top_y = -1e30f;
    for (const auto& i : pick_part(parts, PART_HEAD)) L.top_y = std::max(L.top_y, at(parts, i)[1]);
    const float hip_y = 0.5f * (L.hip[0][1] + L.hip[1][1]);
    if (!(L.neck[1] > hip_y + 1e-2f) || !(L.top_y > L.neck[1] + 1e-2f)) { why = "the fan's head isn't above its hips"; return false; }
    L.right_sign = L.wrist[0][0] + L.elbow[0][0] + L.shoulder[0][0] < 3.0f * pelvis.c[0] ? -1.0f : 1.0f;
    return true;
}

// ---- a bone's placement: the fan's stretch along a0 -> a1 onto the bone's b0 -> b1 ---------------------------------------------
struct BoneXf { bool ok = false; Vec3 a0{}, b0{}, ua{}; float l = 1, c = 1; M3 R; };
Vec3 carry(const BoneXf& x, const Vec3& p) {
    const Vec3 d = sub(p, x.a0);
    const float al = dot(d, x.ua);
    const Vec3 s = add(mul(sub(d, mul(x.ua, al)), x.c), mul(x.ua, al * x.l));     // (across the bone by c, along it by l)
    return add(x.b0, mv(x.R, s));
}

struct Joint { Bone A = ROOT, B = ROOT; Vec3 J{}, u{}; float r = 1, gate = 0; };
enum { J_WAIST1, J_WAIST2, J_NECK1, J_NECK2, J_SH_R, J_EL_R, J_WR_R, J_SH_L, J_EL_L, J_WR_L, J_HIP_R, J_KN_R, J_HIP_L, J_KN_L, JOINTS };

// The child bone's share of a point at a joint: by how far along the limb the point is from the joint, half and half at
// the joint itself. gated (a point of the wider part the limb grows from, the chest at a shoulder): only near the joint.
float share(const Joint& j, const Vec3& p, bool gated) {
    const Vec3 d = sub(p, j.J);
    float c = smooth((dot(d, j.u) + j.r) / (2.0f * j.r));
    if (gated && j.gate > 0) c *= 1.0f - smooth((len(d) - j.gate) / std::max(j.r, 1e-3f));
    return c;
}

// (how deep in the skeleton each named bone hangs: a pair's first bone is the one nearer the root)
const int RANK[NAMED_BONES] = { 0, 1, 2, 1, 2, 1, 2, 3, 4, 5, 6, 3, 4, 5, 6, 3, 4 };

}  // namespace

const char* bone_name(Bone b) {
    static const char* const N[NAMED_BONES] = { "root", "r_momo", "r_sune", "l_momo", "l_sune", "koshi", "mune", "r_sakotsu", "r_ninoude",
                                                "r_kote", "r_te", "l_sakotsu", "l_ninoude", "l_kote", "l_te", "kubi", "atama" };
    return b >= 0 && b < NAMED_BONES ? N[b] : "";
}
const char* seg_name(Seg s) {
    static const char* const N[] = { "unknown", "pelvis", "torso", "neck", "head", "right upper arm", "right forearm", "right hand",
                                     "left upper arm", "left forearm", "left hand", "right thigh", "right shin", "right foot",
                                     "left thigh", "left shin", "left foot" };
    return N[size_t(s)];
}

// ---- the skeleton ----------------------------------------------------------------------------------------------------------
Skeleton Skeleton::reference() {
    // PACK_README.md, "Exact WWE '13 body 0 18-Bone T-Pose Bind Skeleton (Y-down, -Z forward, +X left, -X right)"
    static const struct { int parent; Vec3 p; } T[NAMED_BONES] = {
        { -1, { 0.0f, 0.0f, 0.0f } },                                              // 0 root
        { ROOT, { -11.25f, -1.21f, 0.0f } }, { R_MOMO, { -12.07f, 50.51f, 0.0f } },    // 1 r_momo, 2 r_sune
        { ROOT, { 11.33f, -1.21f, 0.0f } }, { L_MOMO, { 12.10f, 50.51f, 0.0f } },      // 3 l_momo, 4 l_sune
        { ROOT, { 0.0f, -14.70f, 0.0f } }, { KOSHI, { 0.01f, -40.21f, 0.0f } },        // 5 koshi, 6 mune
        { MUNE, { 0.01f, -57.85f, -1.47f } }, { R_SAKOTSU, { -19.60f, -58.86f, 2.79f } },  // 7 r_sakotsu, 8 r_ninoude
        { R_NINOUDE, { -47.84f, -58.37f, 3.71f } }, { R_KOTE, { -74.71f, -60.11f, 2.79f } },  // 9 r_kote, 10 r_te (the sign's bone)
        { MUNE, { 0.01f, -57.85f, -1.47f } }, { L_SAKOTSU, { 19.65f, -58.85f, 2.79f } },   // 11 l_sakotsu, 12 l_ninoude
        { L_NINOUDE, { 47.83f, -58.36f, 3.71f } }, { L_KOTE, { 74.66f, -60.08f, 2.86f } },    // 13 l_kote, 14 l_te
        { MUNE, { 0.01f, -66.04f, 0.83f } }, { KUBI, { 0.01f, -71.20f, 0.83f } } };        // 15 kubi, 16 atama
    Skeleton s;
    for (int i = 0; i < NAMED_BONES; i++) { s.bones.push_back({ bone_name(Bone(i)), T[i].parent, T[i].p }); s.at[size_t(i)] = i; }
    s.foot_y = 93.0f; s.head_y = -93.0f;                    // ("feet at Y = +93, pelvis at 0, top of head at Y = -93")
    return s;
}

bool Skeleton::make(std::vector<RigBone> bones, float foot_y, float head_y, Skeleton& out, std::string& why) {
    Skeleton s;
    s.bones = std::move(bones); s.foot_y = foot_y; s.head_y = head_y;
    if (s.bones.size() > 255) { why = "the body has more than 255 bones"; return false; }
    for (int b = 0; b < NAMED_BONES; b++) {
        s.at[size_t(b)] = -1;
        for (size_t i = 0; i < s.bones.size(); i++) if (s.bones[i].name == bone_name(Bone(b))) { s.at[size_t(b)] = int(i); break; }
        if (s.at[size_t(b)] < 0) { why = std::string("the body has no bone ") + bone_name(Bone(b)); return false; }
    }
    // a standing T-pose as the fan is put on it: y down, the right arm out along -x, the left along +x
    const bool arms = s.pos(R_TE)[0] < s.pos(R_KOTE)[0] && s.pos(R_KOTE)[0] < s.pos(R_NINOUDE)[0] && s.pos(R_NINOUDE)[0] < s.pos(L_NINOUDE)[0] &&
                      s.pos(L_NINOUDE)[0] < s.pos(L_KOTE)[0] && s.pos(L_KOTE)[0] < s.pos(L_TE)[0];
    const bool legs = s.pos(R_SUNE)[1] > s.pos(R_MOMO)[1] && s.pos(L_SUNE)[1] > s.pos(L_MOMO)[1] && foot_y > s.pos(R_SUNE)[1] && foot_y > s.pos(L_SUNE)[1] &&
                      s.pos(R_MOMO)[0] < s.pos(L_MOMO)[0];
    const bool spine = s.pos(KOSHI)[1] < s.pos(R_MOMO)[1] && s.pos(MUNE)[1] < s.pos(KOSHI)[1] && s.pos(KUBI)[1] < s.pos(MUNE)[1] &&
                       s.pos(ATAMA)[1] < s.pos(KUBI)[1] && head_y < s.pos(ATAMA)[1];
    if (!arms || !legs || !spine) { why = "the body's bind pose isn't a standing T-pose (y down, the right arm along -x)"; return false; }
    out = std::move(s);
    return true;
}

// ---- which segment each part is -----------------------------------------------------------------------------------------------
bool classify(std::vector<SrcPart>& parts, std::string& why) {
    auto find = [&](int k) -> SrcPart* { for (SrcPart& p : parts) if (p.k == k) return &p; return nullptr; };
    for (int k : { PART_PELVIS, PART_HEAD, PART_R_PALM, PART_R_FOREARM, PART_L_FOREARM, PART_L_PALM })
        if (!find(k) || find(k)->pos.empty()) { why = "the fan has no part " + std::to_string(k); return false; }
    std::vector<Box> box(parts.size());
    Box all;
    float longest = 0;
    for (size_t i = 0; i < parts.size(); i++) {
        if (parts[i].pos.empty() || parts[i].k < 1 || parts[i].k > PART_LAST) { why = "the fan has an empty or unnumbered part"; return false; }
        box[i] = box_of(parts[i]);
        for (const Vec3& v : parts[i].pos) grow(all, v);
        for (size_t k = 0; k < 3; k++) longest = std::max(longest, box[i].hi[k] - box[i].lo[k]);
        parts[i].seg = Seg::Unknown;
    }
    // One shared space: a standing person is much taller than its longest part. Parts each about their own joint (all of
    // them heaped at the origin) are not put together by guessing: that needs the game's skeleton, which isn't read here.
    if (all.hi[1] - all.lo[1] < 2.5f * longest) { why = "the fan's parts aren't in one shared space (each is about its own joint)"; return false; }
    auto bx = [&](int k) -> const Box& { return box[size_t(find(k) - parts.data())]; };
    Box pel = bx(PART_PELVIS);
    if (SrcPart* p22 = find(22)) {
        // Real WWF No Mercy ROM splits pelvis into k=1 (left half) and k=22 (right half); merge both so pel.c[0] == 0.
        Box merged;
        for (const Vec3& v : find(PART_PELVIS)->pos) grow(merged, v);
        for (const Vec3& v : p22->pos) grow(merged, v);
        close(merged);
        pel = merged;
        p22->seg = Seg::Pelvis;
    }
    if (SrcPart* p23 = find(23)) p23->seg = Seg::Torso;
    if (SrcPart* p24 = find(24)) p24->seg = Seg::Torso;
    const Box& head = bx(PART_HEAD);
    if (!(head.c[1] > pel.hi[1])) { why = "the fan's head isn't above its pelvis (the model isn't y-up)"; return false; }
    const float dr = bx(PART_R_FOREARM).c[0] - pel.c[0], dl = bx(PART_L_FOREARM).c[0] - pel.c[0];
    if (!(dr * dl < 0)) { why = "the fan's forearms aren't on two sides of it"; return false; }
    const float right = dr < 0 ? -1.0f : 1.0f;
    const float half = std::max(1e-3f, 0.5f * (pel.hi[0] - pel.lo[0]));
    find(PART_PELVIS)->seg = Seg::Pelvis; find(PART_HEAD)->seg = Seg::Head;
    find(PART_R_FOREARM)->seg = Seg::ForearmR; find(PART_L_FOREARM)->seg = Seg::ForearmL;
    find(PART_R_PALM)->seg = Seg::HandR; find(PART_L_PALM)->seg = Seg::HandL;
    if (SrcPart* p = find(PART_R_FINGERS)) p->seg = Seg::HandR;
    if (SrcPart* p = find(PART_L_FINGERS)) p->seg = Seg::HandL;
    // the body's other parts, by where they are
    std::vector<size_t> legs[2], mid;
    for (size_t i = 0; i < parts.size(); i++) {
        SrcPart& p = parts[i];
        if (!base_part(p) || p.seg != Seg::Unknown) continue;
        const float dx = box[i].c[0] - pel.c[0];
        const int side = dx * right > 0 ? 0 : 1;
        if (box[i].c[1] < pel.c[1]) {
            if (std::fabs(dx) < 0.05f * half) { why = "part " + std::to_string(p.k) + " is below the pelvis on neither side"; return false; }
            legs[side].push_back(i);
        } else if (std::fabs(dx) <= 0.5f * half) {
            mid.push_back(i);
        } else {
            p.seg = UPPER[side];
        }
    }
    for (int s = 0; s < 2; s++) {
        std::sort(legs[s].begin(), legs[s].end(), [&](size_t a, size_t b) { return box[a].c[1] > box[b].c[1]; });
        if (legs[s].size() < 2) { why = std::string("the fan's ") + (s ? "left" : "right") + " leg has fewer than two parts"; return false; }
        for (size_t n = 0; n < legs[s].size(); n++) parts[legs[s][n]].seg = n == 0 ? THIGH[s] : n == 1 ? SHIN[s] : FOOT[s];
        bool upper = false;
        for (const SrcPart& p : parts) upper = upper || p.seg == UPPER[s];
        if (!upper) { why = std::string("the fan has no ") + (s ? "left" : "right") + " upper arm"; return false; }
    }
    std::sort(mid.begin(), mid.end(), [&](size_t a, size_t b) { return box[a].c[1] < box[b].c[1]; });
    float widest = pel.hi[0] - pel.lo[0];
    for (size_t i : mid) widest = std::max(widest, box[i].hi[0] - box[i].lo[0]);
    for (size_t i : mid) parts[i].seg = Seg::Torso;
    if (!mid.empty()) {                                     // (a narrow part right under the head: a neck of its own)
        const size_t t = mid.back();
        if (box[t].hi[0] - box[t].lo[0] < 0.6f * widest && box[t].hi[1] >= head.lo[1] - 0.1f * (head.hi[1] - head.lo[1])) parts[t].seg = Seg::Neck;
    }
    // The extra passes: face (k=20) and hair/hat piece (k=21) ALWAYS belong to Seg::Head — never let
    // a protruding cap/hair bounding box dump a fan's face onto their torso! Other extras (belts, skirts,
    // waistbands, k=25..27) that span symmetrically across the centerline stay on centerline segments
    // (Pelvis / Torso / Neck / Head) so they never twist onto one thigh.
    for (size_t i = 0; i < parts.size(); i++) {
        if (base_part(parts[i])) continue;
        if (parts[i].k == PART_FIRST_EXTRA || parts[i].k == 21) {
            parts[i].seg = Seg::Head;
            continue;
        }
        const bool symmetric = (box[i].lo[0] < pel.c[0] - 0.15f * half) && (box[i].hi[0] > pel.c[0] + 0.15f * half);
        auto seg_allowed = [&](Seg s) {
            if (!symmetric) return true;
            return s == Seg::Pelvis || s == Seg::Torso || s == Seg::Neck || s == Seg::Head;
        };
        int best = -1; float best_vol = 1e30f, near_d = 1e30f; int nearest = -1;
        for (size_t j = 0; j < parts.size(); j++) {
            if (!base_part(parts[j]) || !seg_allowed(parts[j].seg)) continue;
            Vec3 e = mul(sub(box[j].hi, box[j].lo), 0.15f);
            bool in = true;
            for (size_t k = 0; k < 3; k++) in = in && box[i].c[k] >= box[j].lo[k] - e[k] - 1.0f && box[i].c[k] <= box[j].hi[k] + e[k] + 1.0f;
            const Vec3 sz = sub(box[j].hi, box[j].lo);
            const float vol = std::max(sz[0], 1.0f) * std::max(sz[1], 1.0f) * std::max(sz[2], 1.0f);
            if (in && vol < best_vol) { best_vol = vol; best = int(j); }
            const float d = len(sub(box[i].c, box[j].c));
            if (d < near_d) { near_d = d; nearest = int(j); }
        }
        parts[i].seg = (best >= 0) ? parts[size_t(best)].seg : (nearest >= 0 ? parts[size_t(nearest)].seg : Seg::Pelvis);
    }
    return true;
}

// ---- the T-pose and the weights -----------------------------------------------------------------------------------------------
bool assemble(std::vector<SrcPart> parts, const Skeleton& sk, const RigConfig& cfg, RigMesh& out, std::string& why) {
    out = RigMesh{};
    if (sk.bones.empty()) { why = "no skeleton"; return false; }
    for (const SrcPart& p : parts) {
        if (p.uv.size() != p.pos.size()) { why = "part " + std::to_string(p.k) + " has points without a picture place"; return false; }
        for (const auto& t : p.tris) for (uint16_t i : t) if (i >= p.pos.size()) { why = "part " + std::to_string(p.k) + " has a triangle past its points"; return false; }
    }
    if (!classify(parts, why)) return false;
    Landmarks L;
    if (!landmarks(parts, L, why)) return false;

    // Clean, distortion-free T-pose placement (zero per-bone stretch or tilt):
    // 1. Uniform height scale g maps the AKI standing figure cleanly onto WWE '13's body height,
    //    anchoring soles squarely on sk.foot_y and pelvis on hip_w (X/Z), with natural slim proportions.
    // 2. Head/face/hair stay rigid (uniform scale, never stretched or tilted into giraffe necks).
    // 3. Hanging arms rotate cleanly by exact +/-90 deg around Z at the shoulder pivot into WWE '13's
    //    horizontal T-pose so elbows never candy-wrapper twist and wrists land squarely on r_te / l_te.
    M3 F;
    if (L.right_sign < 0) { F.m[4] = -1; F.m[8] = -1; } else { F.m[0] = -1; F.m[4] = -1; }
    const float g = (sk.foot_y - sk.head_y) / (L.top_y - L.sole_y);
    const Vec3 hip_a = lerp(L.hip[0], L.hip[1], 0.5f);
    const Vec3 hip_w = lerp(sk.pos(R_MOMO), sk.pos(L_MOMO), 0.5f);
    // Align vertical origin so soles sit exactly on sk.foot_y and head top sits on sk.head_y.
    const float y_off = sk.foot_y - (-L.sole_y * g);
    const float x_off = hip_w[0] - (F.m[0] * hip_a[0]) * g * cfg.prop.torso_xz;
    const float z_off = hip_w[2] - (F.m[8] * hip_a[2]) * g * cfg.prop.torso_xz;

    auto base_to_w13 = [&](const Vec3& p, float xz_scale) -> Vec3 {
        const Vec3 fp = mv(F, p);
        return {
            (fp[0] - F.m[0] * hip_a[0]) * g * xz_scale + hip_w[0],
            fp[1] * g + y_off,
            (fp[2] - F.m[8] * hip_a[2]) * g * xz_scale + hip_w[2]
        };
    };

    const Bone MOMO[2] = { R_MOMO, L_MOMO }, SUNE[2] = { R_SUNE, L_SUNE };
    const Bone NIN[2] = { R_NINOUDE, L_NINOUDE }, KOTE[2] = { R_KOTE, L_KOTE }, TE[2] = { R_TE, L_TE };
    const float torso_xz = cfg.prop.torso_xz;
    const float leg_xz   = std::min(cfg.prop.leg_cross, 0.90f);
    const float head_sc  = 1.00f;  // 1:1:1 uniform aspect ratio (no vertical conehead stretch)
    const float arm_thk  = cfg.prop.arm_cross;

    // Precompute clean piecewise arm T-pose mapping (shoulder->elbow onto NIN->KOTE, elbow->wrist onto KOTE->TE)
    // so arms stay centered on their bone axes (zero A-pose shear), elbows land cleanly on KOTE, and slim/female
    // bodies never get crushed or length-stretched into toothpick forearms.
    struct ArmMap {
        Vec3 sh_f{}, el_f{}, wr_f{};
        Vec3 u_ua{}, u_fa{};
        float len_ua_a = 1.0f, len_fa_a = 1.0f;
        Vec3 ua_perp_bias{}, fa_perp_bias{};
        Vec3 b_sh{}, b_el{}, b_wr{};
        Vec3 d_ua{}, d_fa{};
        float len_ua_w = 1.0f, len_fa_w = 1.0f;
        M3 R_ua{}, R_fa{};
        float cross_scale = 1.0f;
        float hand_scale = 1.0f;
    };
    ArmMap arm_map[2];
    for (int s = 0; s < 2; s++) {
        ArmMap& am = arm_map[s];
        am.sh_f = mv(F, L.shoulder[s]);
        am.el_f = mv(F, L.elbow[s]);
        am.wr_f = mv(F, L.wrist[s]);
        const Vec3 v_ua_a = sub(am.el_f, am.sh_f);
        const Vec3 v_fa_a = sub(am.wr_f, am.el_f);
        am.len_ua_a = std::max(1e-2f, len(v_ua_a));
        am.len_fa_a = std::max(1e-2f, len(v_fa_a));
        am.u_ua = mul(v_ua_a, 1.0f / am.len_ua_a);
        am.u_fa = mul(v_fa_a, 1.0f / am.len_fa_a);

        am.b_sh = sk.pos(NIN[s]);
        am.b_el = sk.pos(KOTE[s]);
        am.b_wr = sk.pos(TE[s]);
        const Vec3 v_ua_w = sub(am.b_el, am.b_sh);
        const Vec3 v_fa_w = sub(am.b_wr, am.b_el);
        am.len_ua_w = std::max(1e-2f, len(v_ua_w));
        am.len_fa_w = std::max(1e-2f, len(v_fa_w));
        am.d_ua = mul(v_ua_w, 1.0f / am.len_ua_w);
        am.d_fa = mul(v_fa_w, 1.0f / am.len_fa_w);

        am.R_ua = arc(am.u_ua, am.d_ua);
        am.R_fa = arc(am.u_fa, am.d_fa);

        // Compute true perpendicular centroid bias of UpperArm and Forearm shafts so per-vertex radial
        // thickness floors expand evenly around each tube's own centreline (never fooled by bow/curvature).
        Vec3 ua_ps{ 0, 0, 0 }, fa_ps{ 0, 0, 0 };
        int ua_n = 0, fa_n = 0;
        for (const SrcPart& sp : parts) {
            if (sp.seg == UPPER[s]) {
                for (const Vec3& p : sp.pos) {
                    const Vec3 rel = sub(mv(F, p), am.sh_f);
                    const float al = dot(rel, am.u_ua);
                    ua_ps = add(ua_ps, sub(rel, mul(am.u_ua, al)));
                    ua_n++;
                }
            } else if (sp.seg == FORE[s]) {
                for (const Vec3& p : sp.pos) {
                    const Vec3 rel = sub(mv(F, p), am.el_f);
                    const float al = dot(rel, am.u_fa);
                    fa_ps = add(fa_ps, sub(rel, mul(am.u_fa, al)));
                    fa_n++;
                }
            }
        }
        if (ua_n > 0) am.ua_perp_bias = mul(ua_ps, 1.0f / float(ua_n));
        if (fa_n > 0) am.fa_perp_bias = mul(fa_ps, 1.0f / float(fa_n));

        // Scale arm cross-section proportionally with arm length so stretching a shorter/female arm onto WWE '13's
        // skeleton never thins it out, and enforce a realistic human forearm cross-section floor.
        const float avg_len_scale = 0.5f * (am.len_ua_w / am.len_ua_a + am.len_fa_w / am.len_fa_a);
        am.cross_scale = std::max(g, avg_len_scale * 0.96f) * arm_thk;
        float fa_rad_sum = 0.0f;
        int fa_rad_n = 0;
        for (const SrcPart& sp : parts) {
            if (sp.seg != FORE[s]) continue;
            for (const Vec3& p : sp.pos) {
                const Vec3 rel = sub(mv(F, p), am.el_f);
                const float al = dot(rel, am.u_fa);
                const Vec3 perp = sub(sub(rel, mul(am.u_fa, al)), am.fa_perp_bias);
                const float rad = len(perp);
                if (rad > 1e-3f) { fa_rad_sum += rad; fa_rad_n++; }
            }
        }
        if (fa_rad_n > 0) {
            const float avg_fa_rad = fa_rad_sum / float(fa_rad_n);
            constexpr float kMinForearmRadius = 4.6f;
            if (avg_fa_rad * am.cross_scale < kMinForearmRadius) {
                am.cross_scale = std::min(kMinForearmRadius / avg_fa_rad, g * 2.25f);
            }
        }
        am.hand_scale = std::clamp(am.cross_scale * 0.88f, g * 0.85f, g * 1.25f);
    }

    // Neck pivot in W13 space so the scaled head stays neatly anchored right on top of the neck (zero gap, zero stretch).
    const Vec3 neck_w_raw = base_to_w13(L.neck, torso_xz);
    const Vec3 head_c_raw = base_to_w13(Vec3{ hip_a[0], L.neck[1], hip_a[2] }, torso_xz);
    const float head_top_raw = (-L.top_y * g) + y_off;
    const float head_h_raw = std::max(1.0f, neck_w_raw[1] - head_top_raw);
    const float head_scale_y = (neck_w_raw[1] - sk.head_y) / head_h_raw;

    auto transform_point = [&](const Vec3& p, Seg seg) -> Vec3 {
        if (seg == Seg::UpperArmR || seg == Seg::ForearmR || seg == Seg::HandR ||
            seg == Seg::UpperArmL || seg == Seg::ForearmL || seg == Seg::HandL) {
            const int s = (seg == Seg::UpperArmL || seg == Seg::ForearmL || seg == Seg::HandL) ? 1 : 0;
            const ArmMap& am = arm_map[s];
            const Vec3 pf = mv(F, p);
            if (seg == Seg::UpperArmR || seg == Seg::UpperArmL) {
                const Vec3 rel = sub(pf, am.sh_f);
                const float al = dot(rel, am.u_ua);
                const Vec3 perp_raw = sub(rel, mul(am.u_ua, al));
                Vec3 perp_c = sub(perp_raw, am.ua_perp_bias);
                // Keep UpperArm cleanly within shoulder..elbow (no +11-unit overshoot past elbow that pinches on 90° bends)
                // and enforce a natural minimum radial thickness around the shaft centreline.
                const float along_w = std::clamp((al / am.len_ua_a) * am.len_ua_w, -6.0f, am.len_ua_w + 1.8f);
                Vec3 pw = mul(mv(am.R_ua, perp_c), am.cross_scale);
                const float r = len(pw);
                if (r > 0.25f && r < 4.9f) pw = mul(pw, 4.9f / r);
                return add(add(am.b_sh, mul(am.d_ua, along_w)), pw);
            }
            if (seg == Seg::ForearmR || seg == Seg::ForearmL) {
                const Vec3 rel = sub(pf, am.el_f);
                const float al = dot(rel, am.u_fa);
                const Vec3 perp_raw = sub(rel, mul(am.u_fa, al));
                Vec3 perp_c = sub(perp_raw, am.fa_perp_bias);
                const float t_fa = std::clamp(al / am.len_fa_a, -0.08f, 1.05f);
                const float along_w = t_fa * am.len_fa_w;
                Vec3 pw = mul(mv(am.R_fa, perp_c), am.cross_scale);
                const float min_r = 4.7f - 0.7f * std::clamp(t_fa, 0.0f, 1.0f);  // natural taper: 4.7 elbow -> 4.0 wrist
                const float r = len(pw);
                if (r > 0.25f && r < min_r) pw = mul(pw, min_r / r);
                return add(add(am.b_el, mul(am.d_fa, along_w)), pw);
            }
            // Hand: uniform scale about wrist pivot so wrist ring lands squarely on r_te / l_te with natural proportions.
            const Vec3 rel = sub(pf, am.wr_f);
            return add(am.b_wr, mul(mv(am.R_fa, rel), am.hand_scale));
        }
        if (seg == Seg::Head || seg == Seg::Neck) {
            const Vec3 q = base_to_w13(p, head_sc);
            // Anchor bottom of neck seamlessly to torso collar while keeping exact head height to sk.head_y.
            const float dy = q[1] - neck_w_raw[1];
            return { head_c_raw[0] + (q[0] - head_c_raw[0]), neck_w_raw[1] + dy * head_scale_y, head_c_raw[2] + (q[2] - head_c_raw[2]) };
        }
        if (seg == Seg::ThighR || seg == Seg::ShinR || seg == Seg::FootR ||
            seg == Seg::ThighL || seg == Seg::ShinL || seg == Seg::FootL) {
            return base_to_w13(p, leg_xz);
        }
        return base_to_w13(p, torso_xz);
    };

    // Clean, anatomically smooth 2-bone weights computed directly in W13 T-pose space (zero jaw/neck shear,
    // rigid head/face on ATAMA, smooth blends across waist, shoulders, elbows, wrists, hips, and knees).
    struct W2 { Bone a = ROOT, b = ROOT; uint16_t w1 = 0; };
    auto make_w2 = [](Bone A, Bone B, float t) -> W2 {
        t = std::clamp(t, 0.0f, 1.0f);
        if (A == B) return { A, A, 0 };
        if (RANK[A] > RANK[B] || (RANK[A] == RANK[B] && A > B)) { std::swap(A, B); t = 1.0f - t; }
        const long q = std::lround(double(WEIGHT_ONE) * double(t));
        if (q <= 0) return { A, A, 0 };
        if (q >= WEIGHT_ONE) return { B, B, 0 };
        return { A, B, uint16_t(q) };
    };
    auto sstep = [](float e0, float e1, float x) -> float {
        const float u = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
        return u * u * (3.0f - 2.0f * u);
    };
    const float y_root  = sk.pos(ROOT)[1];
    const float y_koshi = sk.pos(KOSHI)[1];
    const float y_mune  = sk.pos(MUNE)[1];
    const float y_kubi  = sk.pos(KUBI)[1];
    const float y_atama = sk.pos(ATAMA)[1];
    const float y_knee  = 0.5f * (sk.pos(R_SUNE)[1] + sk.pos(L_SUNE)[1]);

    // Locate the chin (lowest point / max Y in W13 Y-down space of face part 20) so only the neck
    // cylinder strictly below the chin blends onto KUBI/MUNE and the entire face + jaw stays 100% rigid on ATAMA.
    float face_chin_y = neck_w_raw[1] - 4.0f;
    {
        float fmax = -1e30f;
        for (const SrcPart& sp : parts) {
            if (sp.k != PART_FIRST_EXTRA) continue;
            for (const Vec3& p : sp.pos) fmax = std::max(fmax, transform_point(p, sp.seg)[1]);
        }
        if (fmax > -1e20f) face_chin_y = std::min(fmax, neck_w_raw[1] - 1.0f);
    }

    auto weigh_w13 = [&](const Vec3& wp, Seg seg, int part_k) -> W2 {
        switch (seg) {
        case Seg::Pelvis:
            return make_w2(ROOT, KOSHI, sstep(y_root - 2.0f, y_koshi - 6.0f, wp[1]));
        case Seg::Torso:
            if (wp[1] > y_mune + 4.0f) return make_w2(KOSHI, MUNE, sstep(y_koshi + 2.0f, y_mune + 2.0f, wp[1]));
            return { MUNE, MUNE, 0 };
        case Seg::Neck:
            return make_w2(MUNE, KUBI, sstep(y_kubi + 6.0f, y_kubi - 2.0f, wp[1]));
        case Seg::Head:
            // Face (k=20) and hair/hat extras (k>=21) stay 100% rigid on ATAMA so jaw/forehead never shear.
            if (part_k >= PART_FIRST_EXTRA) return { ATAMA, ATAMA, 0 };
            // Blend only the lower neck cylinder strictly below the chin onto MUNE -> KUBI -> ATAMA
            // so nodding/cheering rotates the entire jaw + face + skull cleanly as one solid AKI head.
            if (wp[1] > face_chin_y + 1.5f) {
                const float neck_mid = 0.5f * (face_chin_y + 1.5f + neck_w_raw[1]);
                if (wp[1] > neck_mid) return make_w2(MUNE, KUBI, sstep(neck_w_raw[1] + 1.5f, neck_mid, wp[1]));
                return make_w2(KUBI, ATAMA, sstep(neck_mid, face_chin_y + 1.5f, wp[1]));
            }
            return { ATAMA, ATAMA, 0 };
        case Seg::ThighR: case Seg::ThighL: {
            const int s = (seg == Seg::ThighL) ? 1 : 0;
            if (wp[1] < y_root + 10.0f) return make_w2(ROOT, MOMO[s], sstep(y_root - 2.0f, y_root + 10.0f, wp[1]));
            return make_w2(MOMO[s], SUNE[s], sstep(y_knee - 10.0f, y_knee + 6.0f, wp[1]));
        }
        case Seg::ShinR: case Seg::ShinL: case Seg::FootR: case Seg::FootL: {
            const int s = (seg == Seg::ShinL || seg == Seg::FootL) ? 1 : 0;
            return make_w2(SUNE[s], MOMO[s], sstep(y_knee + 6.0f, y_knee - 10.0f, wp[1]));
        }
        case Seg::UpperArmR: case Seg::UpperArmL: {
            const int s = (seg == Seg::UpperArmL) ? 1 : 0;
            const float ax = std::fabs(wp[0]);
            const float x_sh = std::fabs(sk.pos(NIN[s])[0]);
            const float x_el = std::fabs(sk.pos(KOTE[s])[0]);
            if (ax < x_sh + 8.0f) return make_w2(MUNE, NIN[s], sstep(x_sh - 3.5f, x_sh + 6.5f, ax));
            return make_w2(NIN[s], KOTE[s], 0.45f * sstep(x_el - 4.5f, x_el + 2.0f, ax));
        }
        case Seg::ForearmR: case Seg::ForearmL: {
            const int s = (seg == Seg::ForearmL) ? 1 : 0;
            const float ax = std::fabs(wp[0]);
            const float x_el = std::fabs(sk.pos(KOTE[s])[0]);
            const float x_wr = std::fabs(sk.pos(TE[s])[0]);
            // Keep forearm rigid on KOTE along its shaft so wrist pronation/twists NEVER candy-wrapper pinch
            // the forearm cylinder into a toothpick ribbon; only lightly blend the elbow and wrist seam caps.
            if (ax < x_el + 4.5f) return make_w2(NIN[s], KOTE[s], 0.50f + 0.50f * sstep(x_el - 2.5f, x_el + 4.5f, ax));
            if (ax > x_wr - 2.5f) return make_w2(KOTE[s], TE[s], 0.25f * sstep(x_wr - 2.5f, x_wr + 1.5f, ax));
            return { KOTE[s], KOTE[s], 0 };
        }
        case Seg::HandR: case Seg::HandL: {
            const int s = (seg == Seg::HandL) ? 1 : 0;
            return { TE[s], TE[s], 0 };
        }
        default:
            return { ROOT, ROOT, 0 };
        }
    };

    // Transform all points cleanly first, weld coincident seam points to identical weights & positions.
    std::map<std::array<long long, 3>, uint32_t> where;
    std::vector<Vec3> placed;
    std::vector<W2> w2;
    std::vector<int> v_part;
    std::vector<uint32_t> first(parts.size());
    for (size_t i = 0; i < parts.size(); i++) {
        first[i] = uint32_t(w2.size());
        for (const Vec3& p : parts[i].pos) {
            const uint32_t me = uint32_t(w2.size());
            const std::array<long long, 3> key{ std::llround(double(p[0]) * 4.0), std::llround(double(p[1]) * 4.0), std::llround(double(p[2]) * 4.0) };
            const uint32_t at_first = where.emplace(key, me).first->second;
            if (at_first != me) out.welded++;
            const Vec3 wp = transform_point(p, parts[i].seg);
            placed.push_back(wp);
            w2.push_back(weigh_w13(wp, parts[i].seg, parts[i].k));
            v_part.push_back(parts[i].k);
            out.seam_of.push_back(at_first);
        }
    }
    auto same = [](const W2& a, const W2& b) { return a.a == b.a && a.b == b.b && a.w1 == b.w1; };
    std::map<uint32_t, std::vector<uint32_t>> unsettled;
    for (uint32_t i = 0; i < w2.size(); i++) if (!same(w2[i], w2[out.seam_of[i]])) unsettled[out.seam_of[i]];
    if (!unsettled.empty()) for (uint32_t i = 0; i < w2.size(); i++) { const auto it = unsettled.find(out.seam_of[i]); if (it != unsettled.end()) it->second.push_back(i); }
    for (const auto& group : unsettled) {
        const std::vector<uint32_t>& members = group.second;
        bool has_face_extra = false;
        for (uint32_t i : members) {
            if (v_part[i] == PART_FIRST_EXTRA || v_part[i] == 21) { has_face_extra = true; break; }
        }
        W2 pick = w2[members[0]];
        if (has_face_extra) {
            // Never pull face/hair/hat vertices off ATAMA onto the neck/chest bone during seam welding!
            pick = { ATAMA, ATAMA, 0 };
        } else {
            bool fork = false;
            for (uint32_t i : members) {
                const W2& c = w2[i];
                if (c.a == pick.a && c.b != pick.b && c.w1 && pick.w1) fork = true;
                if (RANK[c.a] < RANK[pick.a] || (RANK[c.a] == RANK[pick.a] && c.w1 < pick.w1)) pick = c;
            }
            if (fork) { pick.b = pick.a; pick.w1 = 0; }
        }
        for (uint32_t i : members) if (!same(w2[i], pick)) { w2[i] = pick; out.weld_fixed++; }
    }
    // Keep welded seam vertices at identical coordinates so zero cracks open in any pose.
    for (uint32_t i = 0; i < placed.size(); i++) {
        if (out.seam_of[i] != i) placed[i] = placed[out.seam_of[i]];
    }
    out.lo = { 1e30f, 1e30f, 1e30f }; out.hi = { -1e30f, -1e30f, -1e30f };
    out.skull_top = 1e30f;
    for (size_t i = 0; i < parts.size(); i++) {
        const SrcPart& sp = parts[i];
        for (size_t k = 0; k < sp.pos.size(); k++) {
            const uint32_t idx_v = first[i] + uint32_t(k);
            const W2& w = w2[idx_v];
            RigVertex v;
            v.p = placed[idx_v];
            v.u = sp.uv[k][0]; v.v = sp.uv[k][1];
            v.bone[0] = uint8_t(sk.at[size_t(w.a)]); v.bone[1] = uint8_t(sk.at[size_t(w.b)]); v.w1 = w.w1;
            v.part = uint8_t(sp.k); v.seg = sp.seg;
            for (size_t c = 0; c < 3; c++) { out.lo[c] = std::min(out.lo[c], v.p[c]); out.hi[c] = std::max(out.hi[c], v.p[c]); }
            if (sp.k == PART_HEAD) out.skull_top = std::min(out.skull_top, v.p[1]);
            out.v.push_back(v);
        }
    }
    for (int s = 0; s < 2; s++)
        for (const auto& i : L.wrist_ring[s]) (s ? out.wrist_l : out.wrist_r).push_back(first[size_t(i.first)] + uint32_t(i.second));

    // the triangles (each part's facing set outward from its segment's middle), the normals (shared across a seam), the shade
    std::array<Box, 17> mid;
    for (const RigVertex& v : out.v) grow(mid[size_t(v.seg)], v.p);
    for (Box& b : mid) close(b);
    std::vector<Vec3> nsum(out.v.size(), Vec3{ 0, 0, 0 });
    // A body part's triangle lying exactly under one of an extra pass (the face drawn over the head's own front, as the
    // game draws it in a pass of its own) is left out: in one draw the two would fight for the same depth.
    auto tri_key = [&](size_t i, const std::array<uint16_t, 3>& t) {
        std::array<uint32_t, 3> k{ out.seam_of[first[i] + t[0]], out.seam_of[first[i] + t[1]], out.seam_of[first[i] + t[2]] };
        std::sort(k.begin(), k.end());
        return k;
    };
    std::map<std::array<uint32_t, 3>, int> over;
    for (size_t i = 0; i < parts.size(); i++) if (!base_part(parts[i])) for (const auto& t : parts[i].tris) over[tri_key(i, t)]++;
    for (size_t i = 0; i < parts.size(); i++) {
        const SrcPart& sp = parts[i];
        const Vec3& c = mid[size_t(sp.seg)].c;
        double vote = 0;
        std::vector<Vec3> fn(sp.tris.size());
        for (size_t t = 0; t < sp.tris.size(); t++) {
            const Vec3 &a = out.v[first[i] + sp.tris[t][0]].p, &b = out.v[first[i] + sp.tris[t][1]].p, &d = out.v[first[i] + sp.tris[t][2]].p;
            fn[t] = cross(sub(b, a), sub(d, a));
            vote += double(dot(fn[t], sub(mul(add(add(a, b), d), 1.0f / 3.0f), c)));
        }
        const bool flip = vote < 0;
        for (size_t t = 0; t < sp.tris.size(); t++) {
            if (base_part(sp) && !over.empty() && over.count(tri_key(i, sp.tris[t]))) { out.hidden++; continue; }
            uint32_t q[3] = { first[i] + sp.tris[t][0], first[i] + sp.tris[t][1], first[i] + sp.tris[t][2] };
            if (flip) std::swap(q[1], q[2]);
            for (uint32_t x : q) { out.idx.push_back(x); nsum[out.seam_of[x]] = add(nsum[out.seam_of[x]], flip ? mul(fn[t], -1.0f) : fn[t]); }
        }
    }
    const Vec3 key = unit(Vec3{ 0.30f, -0.80f, -0.52f }), fill = unit(Vec3{ -0.55f, -0.25f, -0.50f });      // (to the lights: up is -y, the front -z)
    for (size_t i = 0; i < out.v.size(); i++) {
        RigVertex& v = out.v[i];
        v.n = unit(nsum[out.seam_of[i]]);
        if (len(v.n) < 0.5f) v.n = { 0, -1, 0 };
        const float s = cfg.shade.ambient + cfg.shade.key * std::max(0.0f, dot(v.n, key)) + cfg.shade.fill * std::max(0.0f, dot(v.n, fill));
        v.shade = uint8_t(std::lround(255.0f * std::min(1.0f, std::max(0.0f, s))));
        // Tag vertex recolor region by body segment so shader recoloring has zero cross-part seam bleed.
        if (v.seg == Seg::Torso || v.seg == Seg::UpperArmR || v.seg == Seg::UpperArmL || v.seg == Seg::ForearmR || v.seg == Seg::ForearmL) {
            v.region = 1;
        } else if (v.seg == Seg::Head) {
            v.region = (v.part == PART_HEAD || v.part == PART_FIRST_EXTRA || v.part == 21) ? 2 : 0;
        } else if (v.seg == Seg::Pelvis || v.seg == Seg::ThighR || v.seg == Seg::ThighL || v.seg == Seg::ShinR || v.seg == Seg::ShinL) {
            v.region = 3;
        } else {
            v.region = 0;
        }
    }
    if (out.idx.empty()) { why = "the fan has no triangles"; return false; }
    return true;
}

// ---- WWE '13's skinning ---------------------------------------------------------------------------------------------------------
void skin(const RigMesh& m, const Mat4* mats, size_t count, std::vector<Vec3>& out) {
    out.resize(m.v.size());
    static const Mat4 IDENT{ 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
    for (size_t i = 0; i < m.v.size(); i++) {
        const RigVertex& v = m.v[i];
        const Mat4& A = v.bone[0] < count ? mats[v.bone[0]] : IDENT;
        const float x = v.p[0], y = v.p[1], z = v.p[2];
        Vec3 o{ x * A[0] + y * A[4] + z * A[8] + A[12], x * A[1] + y * A[5] + z * A[9] + A[13], x * A[2] + y * A[6] + z * A[10] + A[14] };
        if (v.w1) {
            const Mat4& B = v.bone[1] < count ? mats[v.bone[1]] : IDENT;
            const float w1 = weight1(v), w0 = weight0(v);
            o[0] = w0 * o[0] + w1 * (x * B[0] + y * B[4] + z * B[8] + B[12]);
            o[1] = w0 * o[1] + w1 * (x * B[1] + y * B[5] + z * B[9] + B[13]);
            o[2] = w0 * o[2] + w1 * (x * B[2] + y * B[6] + z * B[10] + B[14]);
        }
        out[i] = o;
    }
}

void simplify_lod(const RigMesh& full, RigMesh& lod, float cell_size) {
    lod = RigMesh{};
    lod.lo = full.lo; lod.hi = full.hi; lod.skull_top = full.skull_top;
    if (full.v.empty() || full.idx.empty()) return;
    // UV-safe & head-preserving LOD simplification:
    // 1. Keep Seg::Head (head, face, hair, hats) at full silhouette/UV quality (~100 tris) so upper-deck
    //    fans NEVER collapse into boxy cubes or lose facial features.
    // 2. Include BOTH `part` AND a UV-island bucket `(gu, gv)` in the merge key so vertices from different
    //    atlas tiles or across mirrored UV seams NEVER merge and stretch unrelated textures across the body.
    // 3. Simplify torso, arms, hands, legs, and feet cleanly while averaging UV inside each (part, uv) cell.
    const float inv_body = 1.0f / std::max(cell_size * 0.80f, 2.0f);
    const float inv_limb = 1.0f / std::max(cell_size * 1.05f, 2.0f);
    struct Key {
        int32_t gx, gy, gz;
        int32_t gu, gv;
        uint8_t seg, reg, part;
        bool operator<(const Key& o) const {
            if (part != o.part) return part < o.part;
            if (seg != o.seg) return seg < o.seg;
            if (reg != o.reg) return reg < o.reg;
            if (gu != o.gu) return gu < o.gu;
            if (gv != o.gv) return gv < o.gv;
            if (gx != o.gx) return gx < o.gx;
            if (gy != o.gy) return gy < o.gy;
            return gz < o.gz;
        }
    };
    std::map<Key, uint32_t> cell_to_v;
    std::vector<uint32_t> remap(full.v.size(), 0u);
    std::vector<uint32_t> counts;
    for (size_t i = 0; i < full.v.size(); ++i) {
        const RigVertex& rv = full.v[i];
        if (rv.seg == Seg::Head) {
            // Preserve head/face/hair/hat vertices 1:1 with zero UV or geometry distortion.
            const uint32_t ni = uint32_t(lod.v.size());
            lod.v.push_back(rv);
            counts.push_back(1u);
            remap[i] = ni;
            continue;
        }
        const bool is_extremity = (rv.seg == Seg::HandR || rv.seg == Seg::HandL ||
                                   rv.seg == Seg::FootR || rv.seg == Seg::FootL ||
                                   rv.seg == Seg::ShinR || rv.seg == Seg::ShinL ||
                                   rv.seg == Seg::ThighR || rv.seg == Seg::ThighL);
        const float k = is_extremity ? inv_limb : inv_body;
        // 16x16 UV island cells prevent merging vertices across mirrored seams or different atlas tiles.
        const int32_t gu = int32_t(std::floor(rv.u * 16.0f));
        const int32_t gv = int32_t(std::floor(rv.v * 16.0f));
        const Key key{
            int32_t(std::floor(rv.p[0] * k)), int32_t(std::floor(rv.p[1] * k)), int32_t(std::floor(rv.p[2] * k)),
            gu, gv, uint8_t(rv.seg), rv.region, rv.part
        };
        auto it = cell_to_v.find(key);
        if (it == cell_to_v.end()) {
            const uint32_t ni = uint32_t(lod.v.size());
            cell_to_v.emplace(key, ni);
            lod.v.push_back(rv);
            counts.push_back(1u);
            remap[i] = ni;
        } else {
            const uint32_t ni = it->second;
            remap[i] = ni;
            const uint32_t c = counts[ni];
            const float w_old = float(c) / float(c + 1u);
            const float w_new = 1.0f / float(c + 1u);
            RigVertex& dst = lod.v[ni];
            for (int a = 0; a < 3; ++a) {
                dst.p[a] = dst.p[a] * w_old + rv.p[a] * w_new;
                dst.n[a] = dst.n[a] * w_old + rv.n[a] * w_new;
            }
            dst.u = dst.u * w_old + rv.u * w_new;
            dst.v = dst.v * w_old + rv.v * w_new;
            dst.shade = uint8_t(std::clamp(int(std::lround(dst.shade * w_old + rv.shade * w_new)), 0, 255));
            counts[ni] = c + 1u;
        }
    }
    for (RigVertex& rv : lod.v) {
        const float l = len(rv.n);
        if (l > 1e-4f) rv.n = { rv.n[0] / l, rv.n[1] / l, rv.n[2] / l };
        else rv.n = { 0.0f, -1.0f, 0.0f };
    }
    lod.idx.reserve(full.idx.size() / 2u);
    for (size_t t = 0; t + 2 < full.idx.size(); t += 3) {
        const uint32_t a = remap[full.idx[t]];
        const uint32_t b = remap[full.idx[t + 1]];
        const uint32_t c = remap[full.idx[t + 2]];
        if (a == b || b == c || a == c) continue;
        lod.idx.push_back(a); lod.idx.push_back(b); lod.idx.push_back(c);
    }
    // Fallback to full mesh if simplification collapsed too aggressively.
    if (lod.idx.size() < 30u) { lod = full; return; }
    lod.seam_of.resize(lod.v.size());
    for (size_t i = 0; i < lod.v.size(); ++i) lod.seam_of[i] = uint32_t(i);
}

}  // namespace aki_crowd
