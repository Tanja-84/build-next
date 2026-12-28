// kiln.h — «печь»: модели из примитивов (поля расстояний), обжиг в пиксели.
// Режим рампы: материал + яркость → индекс палитры (спрайты, здания). Режим RGB: портреты и сцены.
#pragma once
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <string>
#include <functional>
#include <algorithm>
#include <map>
struct V3 { float x, y, z; };
static inline V3 v3(float x, float y, float z) { return {x, y, z}; }
static inline V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
static inline V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
static inline V3 operator*(V3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
static inline V3 operator*(V3 a, V3 b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }
static inline V3 operator-(V3 a) { return {-a.x, -a.y, -a.z}; }
static inline float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline float len(V3 a) { return sqrtf(dot(a, a)); }
static inline V3 norm(V3 a) { float l = len(a); return l > 1e-9f ? a * (1 / l) : v3(0, 0, 1); }
static inline V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
static inline float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static inline float mixf(float a, float b, float t) { return a + (b - a) * t; }
static inline V3 mix(V3 a, V3 b, float t) { return a + (b - a) * t; }
static inline float smooth(float a, float b, float x) { float t = clampf((x - a) / (b - a), 0, 1); return t * t * (3 - 2 * t); }
static const float PI = 3.14159265f;
struct M3 { V3 r[3]; };
static inline V3 mul(const M3 &m, V3 v) { return {dot(m.r[0], v), dot(m.r[1], v), dot(m.r[2], v)}; }
static inline M3 mul(const M3 &a, const M3 &b) { M3 o; V3 c0 = {b.r[0].x, b.r[1].x, b.r[2].x}, c1 = {b.r[0].y, b.r[1].y, b.r[2].y}, c2 = {b.r[0].z, b.r[1].z, b.r[2].z};
    for (int i = 0; i < 3; i++) o.r[i] = {dot(a.r[i], c0), dot(a.r[i], c1), dot(a.r[i], c2)}; return o; }
static inline M3 transpose(const M3 &m) { return {{{m.r[0].x, m.r[1].x, m.r[2].x}, {m.r[0].y, m.r[1].y, m.r[2].y}, {m.r[0].z, m.r[1].z, m.r[2].z}}}; }
static inline M3 I3() { return {{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}}; }
static inline M3 rotx(float a) { float c = cosf(a), s = sinf(a); return {{{1, 0, 0}, {0, c, -s}, {0, s, c}}}; }
static inline M3 roty(float a) { float c = cosf(a), s = sinf(a); return {{{c, 0, s}, {0, 1, 0}, {-s, 0, c}}}; }
static inline M3 rotz(float a) { float c = cosf(a), s = sinf(a); return {{{c, -s, 0}, {s, c, 0}, {0, 0, 1}}}; }
static inline float hashf(int x, int y, int z) { uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)z * 2147483647u; h = (h ^ (h >> 13)) * 1274126177u; return ((h ^ (h >> 16)) & 0xFFFF) / 65535.f; }
static inline float noise3(V3 p) { int X = (int)floorf(p.x), Y = (int)floorf(p.y), Z = (int)floorf(p.z); float fx = p.x - X, fy = p.y - Y, fz = p.z - Z;
    fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy); fz = fz * fz * (3 - 2 * fz);
    float a = mixf(mixf(hashf(X, Y, Z), hashf(X + 1, Y, Z), fx), mixf(hashf(X, Y + 1, Z), hashf(X + 1, Y + 1, Z), fx), fy);
    float b = mixf(mixf(hashf(X, Y, Z + 1), hashf(X + 1, Y, Z + 1), fx), mixf(hashf(X, Y + 1, Z + 1), hashf(X + 1, Y + 1, Z + 1), fx), fy); return mixf(a, b, fz); }
// периодический шум для тайлов: по x — зеркало с шагом 16, по y — решётка с периодом g_perY мировых единиц
static bool g_per = false; static float g_perY = 21.53f;
static inline float noise3p(V3 w, float nf) { float x = fabsf(w.x - 16.f * floorf(w.x / 16.f + .5f)); int N = std::max(2, (int)lroundf(g_perY * nf)); float yy = w.y / g_perY * N; int Y = (int)floorf(yy); float fy = yy - Y; auto wr = [&](int a) { a %= N; return a < 0 ? a + N : a; }; V3 p = {x * nf + .37f, 0, w.z * nf + .11f}; int X = (int)floorf(p.x), Z = (int)floorf(p.z); float fx = p.x - X, fz = p.z - Z; fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy); fz = fz * fz * (3 - 2 * fz); auto H = [&](int a, int b, int c) { return hashf(X + a, wr(Y + b) + 7, Z + c + 31); };
    float a = mixf(mixf(H(0, 0, 0), H(1, 0, 0), fx), mixf(H(0, 1, 0), H(1, 1, 0), fx), fy), b = mixf(mixf(H(0, 0, 1), H(1, 0, 1), fx), mixf(H(0, 1, 1), H(1, 1, 1), fx), fy); return mixf(a, b, fz); }
static inline float fbm(V3 p, int o = 4) { float s = 0, a = .5f, t = 0; while (o--) { s += a * noise3(p); t += a; p = p * 2.03f + v3(7.1f, 3.7f, 1.3f); a *= .5f; } return s / t; }

enum PT { SPH, ELL, BOX, CAP, CYL, CONE, TOR, ROOF, PYR };
struct Prim { PT t; V3 p; M3 m; float a, b, c, r; V3 q; int mat, grp; float k; int op; /*0 +, 1 −, 2 краска*/ float br; float nz, nf; };
struct MatDef { V3 col; float spec, gloss, emis; std::vector<int> ramp; float tex, texf; float lo, hi; float wrap; };

struct Model {
    std::vector<Prim> P; std::vector<M3> stR; std::vector<V3> stT; M3 R = I3(); V3 T = {0, 0, 0}; float S = 1; std::vector<float> stS;
    int grp = 0, ngrp = 1; float k = 0; float nz = 0, nf = 1; int op = 0;
    void push() { stR.push_back(R); stT.push_back(T); stS.push_back(S); }
    void pop() { R = stR.back(); T = stT.back(); S = stS.back(); stR.pop_back(); stT.pop_back(); stS.pop_back(); }
    void move(float x, float y, float z) { T = T + mul(R, v3(x, y, z) * S); }
    void rot(const M3 &m) { R = mul(R, m); }
    void scale(float s) { S *= s; }
    int group(float kk = 0) { grp = ngrp++; k = kk; return grp; }
    V3 W(V3 p) const { return T + mul(R, p * S); }
    Prim &add(PT t, V3 p, float a, float b, float c, float r, int mat, float br, const M3 &lr = I3()) {
        Prim q; q.t = t; q.p = W(p); q.m = transpose(mul(R, lr)); q.a = a * S; q.b = b * S; q.c = c * S; q.r = r * S; q.mat = mat; q.grp = grp; q.k = k * S; q.op = op; q.br = br * S + 0.01f; q.nz = nz * S; q.nf = nf / S; q.q = q.p; P.push_back(q); return P.back(); }
    void sph(V3 p, float r, int m) { add(SPH, p, r, 0, 0, 0, m, r); }
    void ell(V3 p, float a, float b, float c, int m, const M3 &lr = I3()) { add(ELL, p, a, b, c, 0, m, std::max(a, std::max(b, c)), lr); }
    void box(V3 p, float a, float b, float c, int m, float r = 0, const M3 &lr = I3()) { add(BOX, p, a, b, c, r, m, sqrtf(a * a + b * b + c * c), lr); }
    void cyl(V3 p, float rad, float hh, int m, float r = 0, const M3 &lr = I3()) { add(CYL, p, rad, hh, 0, r, m, sqrtf(rad * rad + hh * hh), lr); } // ось z
    void cone(V3 p, float r1, float r2, float hh, int m, const M3 &lr = I3()) { add(CONE, p, r1, r2, hh, 0, m, sqrtf(std::max(r1, r2) * std::max(r1, r2) + hh * hh), lr); }
    void tor(V3 p, float R_, float r, int m, const M3 &lr = I3()) { add(TOR, p, R_, r, 0, 0, m, R_ + r, lr); }
    void roof(V3 p, float hw, float hl, float h, int m, const M3 &lr = I3()) { add(ROOF, p, hw, hl, h, 0, m, sqrtf(hw * hw + hl * hl + h * h), lr); } // конёк вдоль y, основание z=0
    void pyr(V3 p, float hw, float hl, float h, int m, const M3 &lr = I3()) { add(PYR, p, hw, hl, h, 0, m, sqrtf(hw * hw + hl * hl + h * h), lr); }
    void cap(V3 p0, V3 p1, float r0, float r1, int m) { Prim &q = add(CAP, p0, r0, r1, 0, 0, m, 0); q.q = W(p1); q.br = len(q.q - q.p) * .5f + std::max(r0, r1) * S + .01f; }
};
static inline float prim_d(const Prim &p, V3 w) {
    if (p.t == CAP) { // круглый конус между точками
        V3 ba = p.q - p.p, pa = w - p.p; float l2 = dot(ba, ba), r1 = p.a, r2 = p.b, rr = r1 - r2;
        if (l2 < 1e-8f) return len(pa) - std::max(r1, r2);
        float a2 = l2 - rr * rr, il2 = 1 / l2, y = dot(pa, ba), z = y - l2; V3 t = pa * l2 - ba * y; float x2 = dot(t, t), y2 = y * y * l2, z2 = z * z * l2;
        if (a2 <= 0) return std::min(len(pa) - r1, len(w - p.q) - r2);
        float k = (rr > 0 ? 1.f : rr < 0 ? -1.f : 0.f) * rr * rr * x2;
        if ((z > 0 ? 1.f : -1.f) * a2 * z2 > k) return sqrtf(x2 + z2) * il2 - r2;
        if ((y > 0 ? 1.f : -1.f) * a2 * y2 < k) return sqrtf(x2 + y2) * il2 - r1;
        return (sqrtf(x2 * a2 * il2) + y * rr) * il2 - r1;
    }
    V3 q = mul(p.m, w - p.p);
    switch (p.t) {
    case SPH: return len(q) - p.a;
    case ELL: { V3 k = {q.x / p.a, q.y / p.b, q.z / p.c}; float k0 = len(k); V3 k2 = {k.x / p.a, k.y / p.b, k.z / p.c}; float k1 = len(k2); return k1 < 1e-6f ? -std::min(p.a, std::min(p.b, p.c)) : k0 * (k0 - 1) / k1; }
    case BOX: { float x = fabsf(q.x) - p.a + p.r, y = fabsf(q.y) - p.b + p.r, z = fabsf(q.z) - p.c + p.r; float mx = std::max(x, 0.f), my = std::max(y, 0.f), mz = std::max(z, 0.f); return sqrtf(mx * mx + my * my + mz * mz) + std::min(std::max(x, std::max(y, z)), 0.f) - p.r; }
    case CYL: { float x = sqrtf(q.x * q.x + q.y * q.y) - p.a + p.r, y = fabsf(q.z) - p.b + p.r; float mx = std::max(x, 0.f), my = std::max(y, 0.f); return sqrtf(mx * mx + my * my) + std::min(std::max(x, y), 0.f) - p.r; }
    case CONE: { float qx = sqrtf(q.x * q.x + q.y * q.y), qy = q.z, h = p.c, r1 = p.a, r2 = p.b; float k2x = r2 - r1, k2y = 2 * h; float cax = qx - std::min(qx, qy < 0 ? r1 : r2), cay = fabsf(qy) - h;
        float t = clampf(((r2 - qx) * k2x + (h - qy) * k2y) / (k2x * k2x + k2y * k2y), 0, 1), cbx = qx - r2 + k2x * t, cby = qy - h + k2y * t; float s = (cbx < 0 && cay < 0) ? -1.f : 1.f; return s * sqrtf(std::min(cax * cax + cay * cay, cbx * cbx + cby * cby)); }
    case TOR: { float x = sqrtf(q.x * q.x + q.y * q.y) - p.a; return sqrtf(x * x + q.z * q.z) - p.b; }
    case ROOF: { float l = sqrtf(p.a * p.a + p.c * p.c); return std::max(std::max(fabsf(q.y) - p.b, -q.z), (fabsf(q.x) * p.c + q.z * p.a - p.a * p.c) / l); }
    case PYR: { float l1 = sqrtf(p.a * p.a + p.c * p.c), l2 = sqrtf(p.b * p.b + p.c * p.c); return std::max(-q.z, std::max((fabsf(q.x) * p.c + q.z * p.a - p.a * p.c) / l1, (fabsf(q.y) * p.c + q.z * p.b - p.b * p.c) / l2)); }
    default: return 1e9f;
    }
}
struct Hit { float d; int mat; };
struct Scene {
    const Model *m; std::vector<int> act;
    // активные примитивы — вдоль луча
    void cull(V3 o, V3 d) { act.clear(); for (size_t i = 0; i < m->P.size(); i++) { const Prim &p = m->P[i]; V3 c = p.t == CAP ? (p.p + p.q) * .5f : p.p; if (p.t == ROOF || p.t == PYR) c = p.p; V3 v = c - o; float t = dot(v, d); float dd = len(v - d * t); if (dd < p.br + p.k + p.nz + 1.2f) act.push_back((int)i); } }
    void all() { act.resize(m->P.size()); for (size_t i = 0; i < act.size(); i++) act[i] = (int)i; }
    Hit map(V3 w, bool wantmat) const {
        Hit h = {1e9f, 0}; float gd = 1e9f; int gm = 0, cg = -1;
        for (size_t ii = 0; ii < act.size(); ii++) {
            const Prim &p = m->P[act[ii]];
            if (p.grp != cg) { if (gd < h.d) { h.d = gd; h.mat = gm; } gd = 1e9f; cg = p.grp; }
            if (p.op == 2) { if (wantmat && prim_d(p, w) < 0.02f) gm = p.mat; continue; }
            if (gd > 1e8f || p.op == 1) {} else { V3 c = p.t == CAP ? (p.p + p.q) * .5f : p.p; float far = len(w - c) - p.br - p.k; if (far > gd + .01f && far > 0) continue; }
            float d = prim_d(p, w);
            if (p.nz > 0) d += p.nz * ((g_per ? noise3p(w, p.nf) : noise3(w * p.nf)) * 2 - 1);
            if (p.op == 1) { if (p.k > 0) { float hh = std::max(p.k - fabsf(gd + d), 0.f) / p.k; gd = std::max(gd, -d) + hh * hh * p.k * .25f; } else gd = std::max(gd, -d); continue; }
            if (p.k > 0 && gd < 1e8f) { float hh = std::max(p.k - fabsf(gd - d), 0.f) / p.k; if (d < gd) gm = p.mat; gd = std::min(gd, d) - hh * hh * p.k * .25f; }
            else if (d < gd) { gd = d; gm = p.mat; }
        }
        if (gd < h.d) { h.d = gd; h.mat = gm; }
        return h;
    }
    float dist(V3 w) const { return map(w, false).d; }
    V3 normal(V3 p, float e) const { V3 a = {1, -1, -1}, b = {-1, -1, 1}, c = {-1, 1, -1}, d = {1, 1, 1}; return norm(a * dist(p + a * e) + b * dist(p + b * e) + c * dist(p + c * e) + d * dist(p + d * e)); }
    float shadow(V3 p, V3 l, float maxt, float kk) const { float t = .4f, r = 1; for (int i = 0; i < 48 && t < maxt; i++) { float d = dist(p + l * t); if (d < .02f) return 0; r = std::min(r, kk * d / t); t += std::max(d, .15f); } return clampf(r, 0, 1); }
    float ao(V3 p, V3 n, float s) const { float o = 0, sc = 1; for (int i = 1; i <= 4; i++) { float h = s * i; o += (h - dist(p + n * h)) * sc; sc *= .6f; } return clampf(1 - o / s * .45f, 0, 1); }
};
struct Look { V3 light = norm(v3(-.55f, -.55f, .85f)); float amb = .30f, dif = .85f, rim = .0f; float pitch = 48; float stretch = 1; float ss = 4; bool outline = true; bool edge = true; float edgeZ = 2.2f; bool shadows = true; float maxShadow = 40; int outIdx = 1; float dither = .5f; };

// Обжиг в индексы: w×h, центр (cx, cy) — точка мира (0,0,0) на экране.
static std::vector<uint8_t> bake(const Model &mdl, const std::vector<MatDef> &mats, int w, int h, float cx, float cy, const Look &L) {
    std::vector<uint8_t> out(w * h, 0); std::vector<float> zb(w * h, -1e9f), shd(w * h, 0); std::vector<int> mt(w * h, -1);
    float ph = L.pitch * PI / 180; V3 fw = {0, cosf(ph), -sinf(ph)}, up = {0, sinf(ph), cosf(ph)}, rt = {1, 0, 0}; int ss = (int)L.ss;
    #pragma omp parallel for schedule(dynamic, 2)
    for (int y = 0; y < h; y++) { Scene s, sh; s.m = sh.m = &mdl; sh.all();
        for (int x = 0; x < w; x++) {
            int cnt = 0; std::map<int, std::pair<float, float>> acc; float zmin = 0;
            for (int j = 0; j < ss; j++) for (int i = 0; i < ss; i++) {
                float sx = x + (i + .5f) / ss - cx, sy = (cy - (y + (j + .5f) / ss)) / L.stretch; V3 o = rt * sx + up * sy - fw * 120.f;
                if (!i && !j) s.cull(rt * (x + .5f - cx) + up * ((cy - y - .5f) / L.stretch) - fw * 120.f, fw);
                if (s.act.empty()) continue;
                float t = 0; bool hit = false; for (int n = 0; n < 160 && t < 240; n++) { float d = s.dist(o + fw * t); if (d < .015f) { hit = true; break; } t += std::max(d * .9f, .01f); }
                if (!hit) continue;
                V3 p = o + fw * t, n = s.normal(p, .06f); int m = s.map(p, true).mat; const MatDef &M = mats[m];
                float nl = dot(n, L.light), df = clampf((nl + M.wrap) / (1 + M.wrap), 0, 1); if (L.shadows && df > 0) df *= mixf(.25f, 1, sh.shadow(p + n * .15f, L.light, L.maxShadow, 10));
                float a = sh.ao(p, n, 1.1f); V3 hv = norm(L.light - fw); float sp = M.spec * powf(clampf(dot(n, hv), 0, 1), M.gloss);
                float v = (L.amb * (.6f + .4f * n.z) + L.dif * df) * mixf(.45f, 1, a) + sp + M.emis; if (M.tex > 0) v += M.tex * ((g_per ? noise3p(p, M.texf) : fbm(p * M.texf, 3)) - .5f) * 2;
                v = M.lo + (M.hi - M.lo) * clampf(v, 0, 1.15f); auto &A = acc[m]; A.first += v; A.second += 1; cnt++; zmin += t;
            }
            if (cnt * 2 < ss * ss) continue;
            int bm = -1; float bc = 0; for (auto &a : acc) if (a.second.second > bc) { bc = a.second.second; bm = a.first; }
            zb[y * w + x] = -zmin / cnt; shd[y * w + x] = acc[bm].first / acc[bm].second; mt[y * w + x] = bm;
        } }
    static const float B4[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { int i = y * w + x; if (mt[i] < 0) continue; const auto &r = mats[mt[i]].ramp; int n = (int)r.size(); float v = shd[i];
        if (L.edge) { float z = zb[i]; bool e = false; const int dx[4] = {1, -1, 0, 0}, dy[4] = {0, 0, 1, -1}; for (int k = 0; k < 4; k++) { int X = x + dx[k], Y = y + dy[k]; if (X < 0 || Y < 0 || X >= w || Y >= h || mt[Y * w + X] < 0) continue; if (zb[Y * w + X] > z + L.edgeZ) e = true; } if (e) v -= .32f; }
        float f = v * n + (B4[(y & 3) * 4 + (x & 3)] / 16.f - .47f) * L.dither; int k = (int)floorf(f); out[i] = (uint8_t)r[k < 0 ? 0 : k >= n ? n - 1 : k]; }
    if (L.outline) { std::vector<uint8_t> o2 = out; for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) if (!out[y * w + x]) { bool nb = (x > 0 && out[y * w + x - 1]) || (x + 1 < w && out[y * w + x + 1]) || (y > 0 && out[y * w + x - w]) || (y + 1 < h && out[y * w + x + w]); if (nb) o2[y * w + x] = (uint8_t)L.outIdx; } out = o2; }
    return out;
}
