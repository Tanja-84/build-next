// scene.h — большие картины: перспективная камера, рельеф, вода, туман, клубы дыма, точечный свет. На выходе RGB, палитры подбирает gen_scenes.py.
#pragma once
#include <array>
#include "figures.h"
#define main units_main
namespace uu {
#include "units.cpp"
}
#undef main
#define main bld_main
namespace bb {
#include "buildings.cpp"
}
#undef main
#define main port_main
namespace pp {
#include "portraits.cpp"
}
#undef main
struct PM { V3 c; float spec, gloss, emis, tex, tf, wrap; };
static float g_lin(int v) { return powf(v / 255.f, 2.2f); }
static V3 lin(int h) { return v3(g_lin(h >> 16 & 255), g_lin(h >> 8 & 255), g_lin(h & 255)); }
static std::vector<PM> MT;
static int M(int hex, float spec = .08f, float gl = 12, float emis = 0, float tex = 0, float tf = .3f, float wrap = .2f) { MT.push_back({lin(hex), spec, gl, emis, tex, tf, wrap}); return (int)MT.size() - 1; }
enum { T_DOGS, T_EMP, T_HORDE, T_COURT, T_COLL, T_HIVE, T_GREY, NTEAM };
static void base_mats() {
    MT.clear();
    auto d = [&](int id, int hex, float spec = .05f, float gl = 12, float emis = 0, float tex = .12f, float tf = .5f) { while ((int)MT.size() <= id) MT.push_back({{.5f, .5f, .5f}, 0, 12, 0, 0, 1, .2f}); MT[id] = {lin(hex), spec, gl, emis, tex, tf, .2f}; };
    d(SKIN, 0xDCA27A, .10f); d(PALE, 0xE8DCD0, .12f); d(ORC, 0x7E9C48, .12f); d(STEEL, 0xA8B2C0, .7f, 22); d(IRON, 0x5A5E68, .45f, 16); d(LEATHER, 0x74482A); d(WOOD, 0x936238, .04f, 10, 0, .25f, .8f); d(DWOOD, 0x553722, .04f, 10, 0, .25f, .8f); d(GOLD, 0xE0AC3C, .8f, 20); d(WHITE, 0xE6E0D4, .06f); d(BONE, 0xD6C8A0, .12f, 14, 0, .2f, .5f); d(BLOND, 0xDDBB66, .2f); d(RED, 0x9A3C18, .2f);
    d(BLACK, 0x26242C, .15f); d(GREYH, 0x9A9AA0, .1f); d(LEAF, 0x54823A, .03f, 9, 0, .5f, .4f); d(LEAFD, 0x2F562B, .03f, 9, 0, .5f, .4f); d(HIDE, 0x8A6644, .04f, 9, 0, .3f, .4f); d(FUR, 0x7A5234, .05f, 9, 0, .3f, .6f); d(FURD, 0x46424E, .06f, 9, 0, .3f, .6f); d(FURW, 0xCCC8C4, .05f, 9, 0, .3f, .6f);
    d(EYE, 0x0C0A10, .4f, 30); d(FIRE, 0xFFB040, 0, 9, 1.9f, 0); d(STONE, 0x98928A, .05f, 9, 0, .3f, .35f); d(STONED, 0x5E5A58, .05f, 9, 0, .3f, .35f); d(GLOW, 0xFFB428, .3f, 20, 1.5f, 0); d(COLD, 0x58D4E6, .3f, 20, 1.2f, 0); d(CLOTHG, 0x4C6C38); d(SHELL, 0x564E62, .5f, 18, 0, .25f, .4f); d(PINK, 0xD08070, .3f); d(DARKM, 0x302E38, .5f, 18); d(THATCH, 0xB08A44, .03f, 9, 0, .4f, .9f); d(SAND, 0xC4A272, .03f, 9, 0, .2f, .5f); d(TEAM, 0xD06A24); d(TEAMD, 0x8A4014); d(SHELLT, 0xD06A24, .4f);
    static const int tc[NTEAM][2] = {{0xD8702A, 0x8E4416}, {0x3E68C8, 0x243E86}, {0xB8322A, 0x701A1C}, {0xB84C98, 0x742C62}, {0x7E56B8, 0x4A3078}, {0x2EA298, 0x1A6260}, {0x86868C, 0x505056}};
    for (int t = 0; t < NTEAM; t++) { d(NMAT + t * 2, tc[t][0], .06f); d(NMAT + t * 2 + 1, tc[t][1], .06f); }
}
typedef std::function<void(Model &)> MFn;
// вставить готовую модель: место, поворот, масштаб, цвет стороны
static void put(Model &dst, const MFn &fn, V3 p, float rz = 0, float s = 1, int team = 0, const std::map<int, int> &re = {}) {
    Model t; t.move(p.x, p.y, p.z); t.rot(rotz(rz)); t.scale(s); fn(t); int g0 = dst.ngrp;
    for (auto q : t.P) { q.grp += g0; if (q.mat == TEAM || q.mat == SHELLT) q.mat = NMAT + team * 2; else if (q.mat == TEAMD) q.mat = NMAT + team * 2 + 1; auto it = re.find(q.mat); if (it != re.end()) q.mat = it->second; dst.P.push_back(q); }
    dst.ngrp += t.ngrp + 1; dst.group(0); }
static MFn unit(const char *n, float walk = -1, int atk = -1) { for (auto &u : uu::U) if (u.name == n) { auto f = u.fn; Pose p; p.walk = walk; p.atk = atk; return [f, p](Model &m) { f(m, p); }; } fprintf(stderr, "нет юнита %s\n", n); exit(1); }
static MFn bld(const char *n) { for (auto &b : bb::B) if (b.name == n) { auto f = b.fn; int fac = b.fac; return [f, fac](Model &m) { bb::F = fac; f(m); }; } fprintf(stderr, "нет здания %s\n", n); exit(1); }
static MFn hum(const Hum &h, float walk = -1, int atk = -1) { Pose p; p.walk = walk; p.atk = atk; return [h, p](Model &m) { human(m, h, p); }; }
struct PL { V3 p, c; float r; float glow; };                 // точечный свет: место, цвет, радиус, сила ореола
struct Puff { V3 p; float r, d; V3 c; float nf, na; bool add; };  // клуб: дым (add=false) или сияние
struct Pic {
    int W = 320, H = 144; V3 eye = {0, -100, 30}, at = {0, 0, 20}; float fov = 50, roll = 0; float cx = .5f, cy = .5f; float far = 4000;
    V3 L = norm(v3(-.5f, -.5f, .6f)), lc = {1.2f, 1.1f, .95f}, ac = {.20f, .24f, .34f}, gc = {.10f, .08f, .07f}, rc = {0, 0, 0}, rd = norm(v3(.8f, .6f, .3f));
    V3 fc = {.3f, .3f, .4f}; float fog = 0, fogz = 1e9f, fogb = 0; bool skyfog = true;
    std::function<float(float, float)> hgt; float hmax = 1e9f, hk = .55f; std::function<PM(V3, V3)> gcol; std::function<V3(V3)> sky, sun; float wat = -1e9f; V3 watc = {.02f, .05f, .08f}; float wav = .06f, wavf = .12f; float wrefl = 1;
    std::vector<PL> pl; std::vector<Puff> pf; std::vector<std::pair<int, V3>> live; float vig = .35f, exp = 1, sat = 1.12f, con = 1.0f, edge = .35f; float shk = 9, shm = 60; bool shadows = true; Model m; std::function<V3(V3 col, float x, float y)> post; std::function<void(PM &, int, V3, V3)> mfn;
};
struct Ctx { const Pic &P; Scene s, sh, ne; float px, em = 0; Ctx(const Pic &p) : P(p) { s.m = sh.m = ne.m = &p.m; px = 2 * tanf(p.fov * PI / 360) / p.W; }
    static void cull(Scene &s, V3 o, V3 d, float spread, float maxt, float ext = 0) { s.act.clear(); const auto &PP = s.m->P; for (size_t i = 0; i < PP.size(); i++) { const Prim &p = PP[i]; V3 c = p.t == CAP ? (p.p + p.q) * .5f : p.p; float R = p.br + p.k + p.nz + ext; V3 v = c - o; float t = dot(v, d); if (t < -R || t - R > maxt) continue; float dd = dot(v, v) - t * t; float q = R + spread * std::max(t, 0.f) + .2f; if (dd < q * q) s.act.push_back((int)i); } }
    static void nearp(Scene &s, V3 o, float R0) { s.act.clear(); const auto &PP = s.m->P; for (size_t i = 0; i < PP.size(); i++) { const Prim &p = PP[i]; V3 c = p.t == CAP ? (p.p + p.q) * .5f : p.p; float R = p.br + p.k + p.nz + R0; V3 v = c - o; if (dot(v, v) < R * R) s.act.push_back((int)i); } }
    float ter(V3 p) const { return (p.z - P.hgt(p.x, p.y)) * P.hk; }
    // что = 0 небо, 1 модель, 2 земля, 3 вода
    int march(Scene &sc, V3 o, V3 d, float &t, float maxt, int steps = 260) const {
        float tw = 1e9f; if (P.wat > -1e8f && d.z < -1e-5f && o.z > P.wat) tw = (P.wat - o.z) / d.z; bool md = !sc.act.empty(), th = (bool)P.hgt; float lim = std::min(maxt, tw);
        for (int n = 0; n < steps && t < lim; n++) { V3 p = o + d * t; float e = 1e9f; int w = 0; if (md) { e = sc.dist(p) * .92f; w = 1; } if (th) { float h = p.z > P.hmax ? (d.z < -1e-4f ? (p.z - P.hmax) / -d.z + .5f : 1e8f) : ter(p); if (p.z > P.hmax && d.z >= 0 && !md) break; if (h < e) { e = h; w = 2; } } if (!w) break; float eps = std::max(.01f, t * px * .35f); if (e < eps) return w; t += std::max(e, eps); }
        if (tw < maxt && tw < 1e8f) { t = tw; return 3; } return 0; }
    V3 tnorm(V3 p, float e) const { float h = P.hgt(p.x, p.y); return norm(v3(h - P.hgt(p.x + e, p.y), h - P.hgt(p.x, p.y + e), e)); }
    float shadow(V3 p, V3 l) { cull(sh, p, l, .02f, P.shm, .5f); bool md = !sh.act.empty(), th = (bool)P.hgt; float t = .5f, r = 1; for (int i = 0; i < 56 && t < P.shm; i++) { V3 q = p + l * t; float e = 1e9f; if (md) e = sh.dist(q); if (th && q.z < P.hmax) e = std::min(e, ter(q)); if (e < .03f) return 0; r = std::min(r, P.shk * e / t); t += std::max(e, .25f + t * .02f); } return clampf(r, 0, 1); }
    V3 fogmix(V3 c, V3 o, V3 d, float t) const { if (P.fog <= 0) return c; float a = 1 - expf(-P.fog * t); if (P.fogz < 1e8f) { float z = o.z + d.z * t; float hh = expf(-std::max(0.f, (z + o.z) * .5f) / P.fogz); a = 1 - expf(-P.fog * t * hh - P.fogb * t); } V3 fc = P.fc; if (P.skyfog && P.sky) { V3 q = norm(v3(d.x, d.y, std::max(d.z, .015f))); fc = mix(P.fc, P.sky(q), .5f); } return mix(c, fc, clampf(a, 0, 1)); }
    V3 lit(V3 p, V3 n, V3 d, const PM &q, float aov) {
        V3 c = q.c; if (q.tex > 0) c = c * std::max(.1f, 1 + q.tex * (fbm(p * q.tf, 3) - .5f) * 2);
        float nl = dot(n, P.L), df = clampf((nl + q.wrap) / (1 + q.wrap), 0, 1); if (df > 0 && P.shadows) df *= shadow(p + n * .2f, P.L);
        V3 hv = norm(P.L - d); float sp = q.spec * powf(clampf(dot(n, hv), 0, 1), q.gloss) * df * 1.6f; V3 lt = P.lc * df + (P.ac * (.55f + .45f * n.z) + P.gc * (.5f - .5f * n.z)) * aov;
        V3 add = {0, 0, 0}; for (auto &l : P.pl) { V3 v = l.p - p; float r2 = dot(v, v), r = sqrtf(r2); if (r > l.r * 6) continue; V3 ld = v * (1 / (r + 1e-4f)); float k = clampf(dot(n, ld) * .8f + .2f, 0, 1) / (1 + r2 / (l.r * l.r)); lt = lt + l.c * (k * mixf(.5f, 1, aov)); V3 h2 = norm(ld - d); add = add + l.c * (q.spec * powf(clampf(dot(n, h2), 0, 1), q.gloss) * k); }
        float rm = powf(clampf(1 + dot(n, d), 0, 1), 2.5f) * clampf(dot(n, P.rd) + .3f, 0, 1); return c * lt + P.lc * sp + add + P.rc * (rm * aov) * (c + v3(.15f, .15f, .15f)) + c * q.emis; }
    V3 trace(V3 o, V3 d, int depth, float &tz, int &what) {
        float t = .2f; Scene &sc = depth ? ne : s; if (depth) cull(ne, o, d, px * 2, P.far, 0); int w = march(sc, o, d, t, P.far, depth ? 120 : 280); what = w; tz = w ? t : P.far; V3 c;
        if (w == 0) { c = P.sky ? P.sky(d) : P.fc; if (P.sun) c = c + P.sun(d); }
        else { V3 p = o + d * t;
            if (w == 1) { float e = std::max(.04f, t * px * .6f); V3 n = s.normal(p, e); if (depth) n = ne.normal(p, e); int mi = sc.map(p, true).mat; PM q = MT[mi]; if (P.mfn) P.mfn(q, mi, p, n); float ao; { Scene a2; a2.m = &P.m; nearp(a2, p, 7.f); ao = a2.act.empty() ? 1 : a2.ao(p, n, 1.4f); if (P.hgt) { float h = p.z - P.hgt(p.x, p.y); ao *= mixf(.55f, 1, clampf(h / 5.f, 0, 1)); } } if (!depth) em = q.emis; c = lit(p, n, d, q, ao); }
            else if (w == 2) { V3 n = tnorm(p, std::max(.25f, t * px)); PM q = P.gcol(p, n); if (!depth) em = q.emis; float ao = 1; if (!P.m.P.empty()) { Scene a2; a2.m = &P.m; nearp(a2, p, 7.f); if (!a2.act.empty()) ao = a2.ao(p, n, 1.4f); } c = lit(p, n, d, q, ao); }
            else { float a = P.wav / (1 + t * .004f); V3 q = v3(p.x * P.wavf, p.y * P.wavf * 1.8f, 3.3f); V3 n = norm(v3((noise3(q) - noise3(q + v3(1.1f, .4f, 0)) + (noise3(q * 2.7f) - .5f) * .6f) * a * 2, (noise3(q + v3(9, 3, 1)) - noise3(q + v3(9.6f, 4.1f, 1)) + (noise3(q * 2.7f + v3(5, 5, 5)) - .5f) * .6f) * a * 2, 1)); float fr = powf(1 - clampf(-dot(n, d), 0, 1), 3.5f) * .85f + .08f; V3 r = d - n * (2 * dot(n, d)); if (r.z < .01f) r.z = .01f; r = norm(r); V3 rc = P.fc; if (!depth) { float tt; int ww; rc = trace(p + v3(0, 0, .3f), r, 1, tt, ww); } else if (P.sky) rc = P.sky(r); float sp = powf(clampf(dot(r, P.L), 0, 1), 60) * 1.5f; V3 lt = {0, 0, 0}; for (auto &l : P.pl) { V3 v = l.p - p; float r2 = dot(v, v); lt = lt + l.c * (.35f / (1 + r2 / (l.r * l.r))); V3 ld = norm(v); lt = lt + l.c * (powf(clampf(dot(r, ld), 0, 1), 24) / (1 + r2 / (l.r * l.r * 9)) * .8f); } c = mix(P.watc + P.watc * lt * 4, rc * P.wrefl, fr) + P.lc * sp + lt * .12f; }
            c = fogmix(c, o, d, t); }
        for (auto &f : P.pf) { V3 v = f.p - o; float tt = dot(v, d); if (tt - f.r * 1.6f > tz || tt < f.r * .1f) continue; float dd = dot(v, v) - tt * tt; float r2 = f.r * f.r; if (dd > r2 * 4) continue; float a = f.d * expf(-dd / r2 * 1.8f) * clampf((tz - (tt - f.r)) / (2 * f.r), 0, 1); if (f.na > 0) { V3 q = (o + d * tt) * f.nf; a *= clampf(1 + f.na * (fbm(q, 4) - .5f) * 4, 0, 1.6f); } if (f.add) c = c + f.c * a; else c = mix(c, f.c, clampf(a, 0, 1)); }
        for (auto &l : P.pl) if (l.glow > 0) { V3 v = l.p - o; float tt = dot(v, d); if (tt < 0 || tt > tz + l.r) continue; float dd = dot(v, v) - tt * tt; float g = l.r * .22f * (1 + tt * px * 3 / (l.r * .22f)) ; c = c + l.c * (l.glow * .30f / (1 + dd / (g * g)) / (1 + dd / (l.r * l.r * 4)) * clampf((tz + l.r - tt) / l.r, 0, 1)); }
        return c; }
};
static std::vector<uint8_t> shoot(Pic &P, int ss, std::vector<uint8_t> *glow = nullptr) {      // glow — где светится сам материал: огонь, ихор, окна
    int W = P.W, H = P.H; if (glow) glow->assign(W * H, 0); std::vector<V3> img(W * H); std::vector<float> z(W * H), md(W * H); V3 fw = norm(P.at - P.eye), rt = norm(cross(fw, v3(0, 0, 1))), up = cross(rt, fw); if (P.roll != 0) { float c = cosf(P.roll), s = sinf(P.roll); V3 r2 = rt * c + up * s, u2 = up * c - rt * s; rt = r2; up = u2; } float k = 2 * tanf(P.fov * PI / 360) / W;
    std::sort(P.pf.begin(), P.pf.end(), [&](const Puff &a, const Puff &b) { return dot(a.p - P.eye, fw) > dot(b.p - P.eye, fw); });
    #pragma omp parallel for schedule(dynamic, 2)
    for (int y = 0; y < H; y++) { Ctx C(P); for (int x = 0; x < W; x++) { auto ray = [&](float sx, float sy) { return norm(fw + rt * ((sx - W * P.cx) * k) + up * ((H * P.cy - sy) * k)); }; Ctx::cull(C.s, P.eye, ray(x + .5f, y + .5f), k * 1.0f, P.far); V3 a = {0, 0, 0}; float zz = 0, mm = 0, gg = 0; for (int j = 0; j < ss; j++) for (int i = 0; i < ss; i++) { float tz; int w; C.em = 0; V3 c = C.trace(P.eye, ray(x + (i + .5f) / ss, y + (j + .5f) / ss), 0, tz, w); c = v3(std::min(c.x, 6.f), std::min(c.y, 6.f), std::min(c.z, 6.f)); a = a + c; zz += tz; mm += w == 1; gg += clampf(C.em, 0, 1); } if (glow) (*glow)[y * W + x] = (uint8_t)(gg / (ss * ss) * 255); img[y * W + x] = a * (1.f / (ss * ss)); z[y * W + x] = zz / (ss * ss); md[y * W + x] = mm / (ss * ss); } }
    std::vector<uint8_t> out(W * H * 3);
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { V3 c = img[y * W + x]; float zz = z[y * W + x], e = 0; const int dx[4] = {1, -1, 0, 0}, dy[4] = {0, 0, 1, -1}; for (int q = 0; q < 4; q++) { int X = x + dx[q], Y = y + dy[q]; if (X < 0 || Y < 0 || X >= W || Y >= H || md[Y * W + X] < .4f) continue; e = std::max(e, (zz - z[Y * W + X]) / std::max(20.f, z[Y * W + X])); } if (zz < P.far * .98f) c = c * (1 - P.edge * smooth(.045f, .16f, e));
        float u = (x + .5f) / W - .5f, v = (y + .5f) / H - .5f; c = c * (P.exp * (1 - P.vig * smooth(.25f, .85f, u * u * 1.6f + v * v * 1.6f + .12f))); if (P.post) c = P.post(c, (x + .5f) / W, (y + .5f) / H);
        float Y = dot(c, v3(.3f, .59f, .11f)); c = v3(Y, Y, Y) + (c - v3(Y, Y, Y)) * P.sat; auto g = [&](float v) { v = std::max(v, 0.f); v *= .82f; v = v * (1 + v * .08f) / (1 + v * .50f) * 1.22f; v = powf(clampf(v, 0, 1.2f), 1 / 2.05f); v = v + (v * v * (3 - 2 * v) - v) * .35f * (v < 1); v = (v - .5f) * P.con + .5f; return (uint8_t)clampf(v * 255 + .5f, 0, 255); }; uint8_t *o = &out[(y * W + x) * 3]; o[0] = g(c.x); o[1] = g(c.y); o[2] = g(c.z); }
    return out; }
// ---- небо и облака
static float cloud(V3 d, float s, float t, int o = 5, float sy = 1) { float k = 1 / (d.z + .06f); return fbm(v3(d.x * k * s + t, d.y * k * s * sy, t * .7f), o); }
static float stars(V3 d, float dens = .9965f) { V3 q = d * 130.f; int X = (int)floorf(q.x), Y = (int)floorf(q.y), Z = (int)floorf(q.z); float h = hashf(X, Y, Z); if (h < dens) return 0; V3 f = {q.x - X - .5f, q.y - Y - .5f, q.z - Z - .5f}; float r = dot(f, f); return clampf(1 - r * 9, 0, 1) * (.35f + .65f * hashf(Z, X, Y)); }
static V3 disc(V3 d, V3 s, float ang, V3 c, float soft = .15f) { float a = acosf(clampf(dot(d, s), -1, 1)); return c * (1 - smooth(ang * (1 - soft), ang * (1 + soft), a)); }
static float halo(V3 d, V3 s, float w) { float a = acosf(clampf(dot(d, s), -1, 1)); return 1 / (1 + a * a / (w * w)); }
static float ridge(V3 p, int o = 5) { float s = 0, a = .5f, t = 0; while (o--) { float n = 1 - fabsf(noise3(p) * 2 - 1); s += a * n * n; t += a; p = p * 2.07f + v3(3.1f, 7.7f, 1.9f); a *= .5f; } return s / t; }
static void puffs(Pic &P, V3 a, V3 b, int n, float r0, float r1, float d, V3 c0, V3 c1, float nf = .1f, float na = .8f, float jit = .4f, int seed = 1) { for (int i = 0; i < n; i++) { float t = n > 1 ? i / (float)(n - 1) : 0, r = mixf(r0, r1, t); V3 p = mix(a, b, t) + v3(hashf(i, seed, 1) - .5f, hashf(i, seed, 2) - .5f, hashf(i, seed, 3) - .5f) * (r * jit * 2); P.pf.push_back({p, r, d * (1 - t * .5f), mix(c0, c1, t), nf, na, false}); } }
static void torch(Pic &P, V3 p, float s = 1, bool pole = true) { P.m.group(); if (pole) { P.m.cap(p - v3(0, 0, 12 * s), p, .5f * s, .6f * s, DWOOD); } P.m.group(.8f * s); P.m.sph(p + v3(0, 0, 1.2f * s), 1.5f * s, FIRE); P.m.sph(p + v3(.3f * s, 0, 3.0f * s), .9f * s, FIRE); P.pl.push_back({p + v3(0, 0, 2 * s), v3(2.6f, 1.25f, .38f), 16 * s, .55f}); }
// крупный план: бюст из мастерской портретов (смотрит на зрителя, −y); fr: 0 молчит, 1 говорит, 2 глаза закрыты
static void face(Model &dst, const char *n, V3 p, float rz = 0, float s = 1, int fr = 0, bool gold = false) { static auto V = pp::build(); for (auto &q : V) { if (strcmp(q.n, n)) continue; pp::MT.clear(); Model t; t.move(p.x, p.y, p.z); t.rot(rotz(rz)); t.scale(s); pp::Lk L; q.f(t, L, fr); if (gold) { pp::MT[pp::mIris] = {lin(0xFFC830), .5f, 20, 2.4f, 0, 1, 0}; pp::MT[pp::mWhite] = {lin(0xFFE8A0), .3f, 20, .9f, 0, 1, 0}; } int m0 = (int)MT.size(), g0 = dst.ngrp; for (auto &x : pp::MT) MT.push_back({x.c, x.spec, x.gloss, x.emis, x.tex, x.tf / s, .22f}); for (auto a : t.P) { a.mat += m0; a.grp += g0; dst.P.push_back(a); } dst.ngrp += t.ngrp + 1; dst.group(0); return; } fprintf(stderr, "нет лица %s\n", n); exit(1); }
// лицо бога: лежит навзничь, макушка влево; roll — поворот к зрителю
static void god_head(Model &dst, V3 p, float s, int mat, float roll = 0, float nz = 0, float nf = .02f, int fr = 2, bool lying = true) { pp::MT.clear(); Model t; t.move(p.x, p.y, p.z); if (lying) { t.rot(rotx(roll)); t.rot({{{0, 0, -1}, {1, 0, 0}, {0, -1, 0}}}); } else t.rot(rotz(roll)); t.scale(s); t.nz = nz; t.nf = nf * s; pp::F f; f.yaw = 0; f.jw = 1.06f; f.jl = 1.08f; f.nose = 1.35f; f.nosew = 1.15f; f.browt = .9f; f.lipt = 1.2f; f.cheek = 1.1f; f.gaze = 0; f.age = .7f; pp::head(t, f, fr); int g0 = dst.ngrp; for (auto a : t.P) { a.mat = mat; a.grp += g0; dst.P.push_back(a); } dst.ngrp += t.ngrp + 1; dst.group(0); }
static void pine(Model &m, V3 p, float h, int mat = LEAFD, int snow = -1) { m.group(); m.cap(p, p + v3(0, 0, h * .4f), h * .035f, h * .03f, DWOOD); for (int i = 0; i < 4; i++) { float z = h * (.24f + i * .2f), r = h * (.24f - i * .05f); m.group(); m.cone(p + v3(0, 0, z), r, r * .18f, h * .15f, mat); if (snow >= 0) { m.group(); m.cone(p + v3(-r * .06f, -r * .04f, z + h * .035f), r * .84f, r * .14f, h * .125f, snow); } } }
static void oak(Model &m, V3 p, float h, int mat = LEAF, int seed = 1) { m.group(h * .05f); m.cap(p, p + v3(h * .03f, 0, h * .45f), h * .07f, h * .045f, DWOOD); m.nz = h * .05f; m.nf = 14.f / h; m.group(h * .06f); for (int i = 0; i < 6; i++) { float a = i * 1.05f + seed; m.sph(p + v3(sinf(a) * h * .2f, cosf(a) * h * .2f, h * (.55f + .12f * (i % 3))), h * .2f, mat); } m.sph(p + v3(0, 0, h * .8f), h * .22f, mat); m.nz = 0; m.group(); }
static void boulder(Model &m, V3 p, float r, int mat = STONE, float q = .7f) { m.nz = r * .28f; m.nf = 1.1f / r; m.group(); m.ell(p, r, r * .9f, r * q, mat); m.nz = 0; }
// нефтяная вышка-качалка для ихора
static void derrick(Model &m, V3 p, float s, int mat = IRON, float t = 0) { m.push(); m.move(p.x, p.y, p.z); m.scale(s); m.group(); for (int i = 0; i < 4; i++) { float a = i & 1 ? 1.f : -1.f, b = i & 2 ? 1.f : -1.f; m.cap(v3(a * 9, b * 9, 0), v3(a * 1.8f, b * 1.8f, 56), .9f, .7f, mat); } for (int k = 0; k < 5; k++) { float z0 = k * 11.f, z1 = z0 + 11, r0 = 9 - 7.2f * z0 / 56, r1 = 9 - 7.2f * z1 / 56; for (int i = 0; i < 4; i++) { float an = i * PI / 2; auto R = [&](float x, float r, float z) { return v3(cosf(an) * x - sinf(an) * -r, sinf(an) * x + cosf(an) * -r, z); }; m.cap(R(-r0, r0, z0), R(r1, r1, z1), .42f, .4f, mat); m.cap(R(r0, r0, z0), R(-r1, r1, z1), .42f, .4f, mat); m.cap(R(-r1, r1, z1), R(r1, r1, z1), .5f, .5f, mat); } } m.group(); m.box(v3(0, 0, 57), 3.4f, 3.4f, 1.2f, mat, .2f); m.pop(); (void)t; }
static void nodder(Model &m, V3 p, float s, float tilt, int mat = IRON) { m.push(); m.move(p.x, p.y, p.z); m.scale(s); m.group(); m.cap(v3(-4, -3, 0), v3(0, 0, 20), 1.1f, .9f, mat); m.cap(v3(4, -3, 0), v3(0, 0, 20), 1.1f, .9f, mat); m.cap(v3(-4, 3, 0), v3(0, 0, 20), 1.1f, .9f, mat); m.cap(v3(4, 3, 0), v3(0, 0, 20), 1.1f, .9f, mat); m.push(); m.move(0, 0, 20); m.rot(roty(tilt)); m.group(); m.box(v3(0, 0, 1), 17, 1.3f, 1.4f, mat, .3f); m.group(.6f); m.cyl(v3(16, 0, -.5f), 5.2f, 1.6f, GOLD, .3f, rotx(PI / 2)); m.group(); m.box(v3(-15, 0, -1), 4, 2.6f, 4, DARKM, .6f); m.pop(); m.group(); m.cap(v3(19.5f, 0, 18), v3(19.5f, 0, 0), .5f, .5f, mat); m.cyl(v3(19.5f, 0, 1.6f), 2.4f, 1.6f, mat, .3f); m.pop(); }
static void stack(Pic &P, V3 p, float h, float r, int mat, V3 smoke, V3 wind, float sm = 1, int seed = 1) { P.m.group(); P.m.cone(p + v3(0, 0, h * .5f), r * 1.25f, r * .85f, h * .5f, mat); P.m.group(); P.m.tor(p + v3(0, 0, h), r * .9f, r * .16f, IRON); P.m.tor(p + v3(0, 0, h * .72f), r * 1.0f, r * .12f, NMAT + T_HORDE * 2); if (sm > 0) puffs(P, p + v3(0, 0, h + r), p + v3(0, 0, h + r) + wind, 14, r * 1.1f, r * 6.5f, .85f * sm, smoke * .6f, smoke, .9f / r * .16f, .8f, .30f, seed); }
static void banner(Model &m, V3 p, float h, float w, float l, int mat, int dir = 1) { m.group(); m.cap(p, p + v3(0, 0, h), .7f, .5f, DWOOD); m.group(.3f); int n = 9; for (int i = 0; i < n; i++) m.box(p + v3(dir * (i + .5f) * l / n, sinf(i * .9f) * 1.4f, h - w * .5f - 1 + sinf(i * 1.0f) * w * .06f), l / n * .62f, .45f, w * .5f * (1 - i * .03f), mat, .2f); }
static int gFlame = 1;                                       // 0 — пламя не рисовать, только свет: в игре огонь живой, спрайтом (tools/gen_flame.py)
static void fire(Pic &P, V3 p, float s, float glow = .8f, bool smoke = true, V3 wind = {20, 10, 90}) { P.m.nz = s * .18f; P.m.nf = 1.6f / s; P.m.group(s * .4f); for (int i = 0; i < 6 && gFlame; i++) { float a = i * 1.05f; P.m.cap(p + v3(sinf(a) * s * .7f, cosf(a) * s * .5f, 0), p + v3(sinf(a) * s * .35f + s * .2f * (i & 1), cosf(a) * s * .2f, s * (1.1f + .5f * (i % 3))), s * .42f, s * .08f, FIRE); } P.m.nz = 0; P.m.group(); P.pl.push_back({p + v3(0, 0, s * 1.4f), v3(3.0f, 1.25f, .32f), s * 6, glow}); if (smoke) puffs(P, p + v3(0, 0, s * 1.8f), p + wind * (s / 6), 9, s * .8f, s * 4.0f, .7f, v3(.30f, .10f, .05f), v3(.05f, .04f, .06f), .35f / s, .9f, .3f, (int)(p.x + p.y)); }
