// squant.cpp — картина RGB → N палитр по 15 цветов Mega Drive (у каждого тайла своя), растр Байера 4x4.
// squant вход.raw W H палитр сила_растра выход [зерно] [вес_соседей] [веса_тайлов|-] [вес_шва]   → W*H байт индексов, W/8*H/8 байт номеров палитр, палитры u16 (big-endian) по 16
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <algorithm>
#include <random>
#include <map>
struct L3 { float x, y, z; };
static const float LV[8] = {0, 52, 87, 116, 144, 172, 206, 255};
static L3 lab(float r, float g, float b) { auto f = [](float c) { c /= 255; return sqrtf(c * c * .55f + c * .45f); }; r = f(r); g = f(g); b = f(b); return {(.35f * r + .55f * g + .10f * b) * 1.30f, (.55f * r - .45f * g - .10f * b) * 1.55f, (.22f * r + .38f * g - .60f * b) * .95f}; }
static inline float d2(L3 a, L3 b) { float x = a.x - b.x, y = a.y - b.y, z = a.z - b.z; return x * x + y * y + z * z; }
static uint16_t word(int k) { int r = k & 7, g = k >> 3 & 7, b = k >> 6; return (uint16_t)(b << 9 | g << 5 | r << 1); }
struct Mix { int a, b; float t; L3 m; float e; };
static Mix mixof(L3 q, const std::vector<int> &P, const L3 *pc) { int a = 0; for (int i = 1; i < 16; i++) if (d2(q, pc[P[i]]) < d2(q, pc[P[a]])) a = i; L3 A = pc[P[a]]; Mix r = {a, a, 0, A, d2(q, A)}; for (int i = 0; i < 16; i++) { if (i == a) continue; L3 V = {pc[P[i]].x - A.x, pc[P[i]].y - A.y, pc[P[i]].z - A.z}; float vv = V.x * V.x + V.y * V.y + V.z * V.z; if (vv > .055f || vv < 1e-6f) continue; float t = ((q.x - A.x) * V.x + (q.y - A.y) * V.y + (q.z - A.z) * V.z) / vv; t = std::min(.5f, std::max(0.f, t)); L3 mm = {A.x + V.x * t, A.y + V.y * t, A.z + V.z * t}; float e = d2(q, mm) + vv * .05f * (t > 0); if (e < r.e) r = {a, i, t, mm, e}; } return r; }
int main(int c, char **v) {
    if (c < 7) return 1; int W = atoi(v[2]), H = atoi(v[3]), K = atoi(v[4]); float amt = (float)atof(v[5]); int seed = c > 7 ? atoi(v[7]) : 1; float edgew = c > 8 ? (float)atof(v[8]) : .5f;
    std::vector<float> tw(W * H / 64, 1.f); if (c > 9 && v[9][0] != '-') { FILE *g = fopen(v[9], "rb"); std::vector<uint8_t> b(tw.size()); if (!g || fread(b.data(), 1, b.size(), g) != b.size()) return 3; fclose(g); for (size_t i = 0; i < b.size(); i++) tw[i] = b[i] / 16.f; }   // вес тайла при подборе палитры: 16 — обычный
    float seamw = c > 10 ? (float)atof(v[10]) : 0;
    std::vector<uint8_t> im(W * H * 3); FILE *f = fopen(v[1], "rb"); if (!f || fread(im.data(), 1, im.size(), f) != im.size()) return 2; fclose(f);
    L3 pc[512]; for (int k = 0; k < 512; k++) pc[k] = lab(LV[k & 7], LV[k >> 3 & 7], LV[k >> 6]);
    // уникальные цвета (5 бит на канал) и гистограммы тайлов
    int TW = W / 8, TH = H / 8, N = TW * TH; std::vector<int> um(32768, -1); std::vector<L3> uc; std::vector<int> cnt; std::vector<L3> px(W * H); std::vector<std::vector<std::pair<int, float>>> th(N);
    for (int t = 0; t < N; t++) { std::map<int, float> h; for (int j = 0; j < 8; j++) for (int i = 0; i < 8; i++) { int x = t % TW * 8 + i, y = t / TW * 8 + j; uint8_t *p = &im[(y * W + x) * 3]; L3 q = lab(p[0], p[1], p[2]); px[y * W + x] = q; int k = (p[0] >> 3) << 10 | (p[1] >> 3) << 5 | p[2] >> 3; if (um[k] < 0) { um[k] = (int)uc.size(); uc.push_back({0, 0, 0}); cnt.push_back(0); } int u = um[k]; uc[u].x += q.x; uc[u].y += q.y; uc[u].z += q.z; cnt[u]++; h[u] += tw[t]; } th[t].assign(h.begin(), h.end()); }
    int U = (int)uc.size(); for (int u = 0; u < U; u++) { uc[u].x /= cnt[u]; uc[u].y /= cnt[u]; uc[u].z /= cnt[u]; }
    std::vector<float> D(U * 512); for (int u = 0; u < U; u++) for (int k = 0; k < 512; k++) D[u * 512 + k] = d2(uc[u], pc[k]);
    struct Res { double e; std::vector<int> tp; std::vector<std::vector<int>> pal; }; const int TRY = 4; std::vector<Res> R(TRY);
    #pragma omp parallel for schedule(dynamic, 1)
    for (int tr = 0; tr < TRY; tr++) {
        std::mt19937 g(seed * 101 + tr * 7919); auto rnd = [&](int n) { return (int)(g() % (unsigned)n); }; std::vector<L3> tm(N); for (int t = 0; t < N; t++) { L3 s = {0, 0, 0}; for (auto &q : th[t]) { s.x += uc[q.first].x * q.second; s.y += uc[q.first].y * q.second; s.z += uc[q.first].z * q.second; } float q64 = 64 * tw[t]; tm[t] = {s.x / q64, s.y / q64, s.z / q64}; }
        std::vector<int> tp(N, 0); { std::vector<L3> ce; ce.push_back(tm[rnd(N)]); while ((int)ce.size() < K) { int b = 0; float bd = -1; for (int q = 0; q < 40; q++) { int t = rnd(N); float m = 9; for (auto &x : ce) m = std::min(m, d2(tm[t], x)); if (m > bd) { bd = m; b = t; } } ce.push_back(tm[b]); }
            for (int it = 0; it < 15; it++) { std::vector<L3> s(K, {0, 0, 0}); std::vector<int> n(K, 0); for (int t = 0; t < N; t++) { int b = 0; for (int k = 1; k < K; k++) if (d2(tm[t], ce[k]) < d2(tm[t], ce[b])) b = k; tp[t] = b; s[b].x += tm[t].x; s[b].y += tm[t].y; s[b].z += tm[t].z; n[b]++; } for (int k = 0; k < K; k++) if (n[k]) ce[k] = {s[k].x / n[k], s[k].y / n[k], s[k].z / n[k]}; } }
        std::vector<std::vector<int>> pal(K); double last = 1e18; std::vector<float> w(U), m1(U), m2(U); std::vector<int> n1(U);
        for (int round = 0; round < 14; round++) {
            for (int k = 0; k < K; k++) { // веса: свои тайлы и, слабее, соседние — чтобы на стыке палитр были общие цвета
                std::fill(w.begin(), w.end(), 0.f); int own = 0; for (int t = 0; t < N; t++) { float a = 0; if (tp[t] == k) { a = 1; own++; } else { int x = t % TW, y = t / TW; if ((x && tp[t - 1] == k) || (x + 1 < TW && tp[t + 1] == k) || (y && tp[t - TW] == k) || (y + 1 < TH && tp[t + TW] == k)) a = edgew; } if (a > 0) for (auto &q : th[t]) w[q.first] += a * q.second; }
                if (own < 3) for (int i = 0; i < 40; i++) for (auto &q : th[rnd(N)]) w[q.first] += q.second;
                std::vector<int> act; for (int u = 0; u < U; u++) if (w[u] > 0) act.push_back(u);
                auto &P = pal[k]; if (P.empty()) { P.push_back(0); while (P.size() < 16) { double tot = 0; for (int u : act) { float m = 9; for (int p : P) m = std::min(m, D[u * 512 + p]); m1[u] = m; tot += m * w[u]; } double r = tot * (g() / 4294967296.0); int s = act.back(); for (int u : act) { r -= m1[u] * w[u]; if (r <= 0) { s = u; break; } } int b = 0; for (int q = 1; q < 512; q++) if (D[s * 512 + q] < D[s * 512 + b]) b = q; if (std::find(P.begin(), P.end(), b) != P.end()) b = rnd(512); P.push_back(b); } }
                // точная замена: для каждого места лучший из 512 цветов
                int pass = round < 3 ? 2 : 3; for (int ps = 0; ps < pass; ps++) { bool ch = false; for (int j = 1; j < 16; j++) { for (int u : act) { float m = 9; const float *d = &D[u * 512]; for (int i = 0; i < 16; i++) if (i != j) m = std::min(m, d[P[i]]); m1[u] = m; } float sum[512]; memset(sum, 0, sizeof sum); for (int u : act) { const float *d = &D[u * 512]; float m = m1[u], ww = w[u]; for (int q = 0; q < 512; q++) sum[q] += ww * (d[q] < m ? d[q] : m); } int b = P[j]; float bs = sum[b] * .9999f; for (int q = 0; q < 512; q++) if (sum[q] < bs) { bs = sum[q]; b = q; } if (b != P[j] && std::find(P.begin(), P.end(), b) == P.end()) { P[j] = b; ch = true; } } if (!ch) break; } }
            std::vector<float> E(N * K); std::vector<float> best(U); double tot = 0;
            for (int k = 0; k < K; k++) { for (int u = 0; u < U; u++) { float m = 9; for (int p : pal[k]) m = std::min(m, D[u * 512 + p]); best[u] = m; } for (int t = 0; t < N; t++) { float s = 0; for (auto &q : th[t]) s += q.second * best[q.first]; E[t * K + k] = s; } }
            double avg = 0; for (int t = 0; t < N; t++) { float m = 1e9f; for (int k = 0; k < K; k++) m = std::min(m, E[t * K + k]); avg += m; } avg /= N; bool ch = false;
            for (int ps = 0; ps < 3; ps++) for (int t = 0; t < N; t++) { int x = t % TW, y = t / TW, b = 0; float bs = 1e9f; for (int k = 0; k < K; k++) { int nb = (x && tp[t - 1] == k) + (x + 1 < TW && tp[t + 1] == k) + (y && tp[t - TW] == k) + (y + 1 < TH && tp[t + TW] == k); float s = E[t * K + k] - (float)avg * .16f * nb; if (s < bs) { bs = s; b = k; } } if (b != tp[t]) { tp[t] = b; ch = true; } }
            for (int t = 0; t < N; t++) tot += E[t * K + tp[t]]; if (!ch && round > 3) { last = tot; break; } last = tot; }
        R[tr] = {last, tp, pal}; }
    int bi = 0; for (int i = 1; i < TRY; i++) if (R[i].e < R[bi].e) bi = i; auto &B = R[bi]; fprintf(stderr, "squant: ошибка %.4f\n", sqrt(B.e / (W * H)));
    if (seamw > 0) { // шов: на стыке тайлов с разными палитрами перепад цвета должен быть таким же, как на самой картине
        std::vector<L3> Q((size_t)N * K * 64); std::vector<float> E(N * K);
        #pragma omp parallel for
        for (int t = 0; t < N; t++) for (int k = 0; k < K; k++) { float e = 0; for (int i = 0; i < 64; i++) { Mix m = mixof(px[(t / TW * 8 + i / 8) * W + t % TW * 8 + i % 8], B.pal[k], pc); Q[((size_t)t * K + k) * 64 + i] = m.m; e += m.e; } E[t * K + k] = e; }
        auto seam = [&](int t, int k, int u, int ku, int dir) { float s = 0; for (int i = 0; i < 8; i++) { int a = dir == 0 ? i * 8 + 7 : dir == 1 ? i * 8 : dir == 2 ? 56 + i : i, b = dir == 0 ? i * 8 : dir == 1 ? i * 8 + 7 : dir == 2 ? i : 56 + i; L3 p = px[(t / TW * 8 + a / 8) * W + t % TW * 8 + a % 8], q = px[(u / TW * 8 + b / 8) * W + u % TW * 8 + b % 8], P = Q[((size_t)t * K + k) * 64 + a], R2 = Q[((size_t)u * K + ku) * 64 + b]; s += d2({P.x - p.x, P.y - p.y, P.z - p.z}, {R2.x - q.x, R2.y - q.y, R2.z - q.z}); } return s; };
        int moved = 0; for (int ps = 0; ps < 12; ps++) { bool ch = false; for (int t = 0; t < N; t++) { int x = t % TW, y = t / TW, b = B.tp[t]; float bs = 1e9f; for (int k = 0; k < K; k++) { float s = E[t * K + k]; if (x + 1 < TW) s += seamw * seam(t, k, t + 1, B.tp[t + 1], 0); if (x) s += seamw * seam(t, k, t - 1, B.tp[t - 1], 1); if (y + 1 < TH) s += seamw * seam(t, k, t + TW, B.tp[t + TW], 2); if (y) s += seamw * seam(t, k, t - TW, B.tp[t - TW], 3); if (k == B.tp[t]) s *= .999f; if (s < bs) { bs = s; b = k; } } if (b != B.tp[t]) { B.tp[t] = b; ch = true; moved++; } } if (!ch) break; }
        fprintf(stderr, "squant: швов поправлено %d\n", moved); }
    std::vector<uint8_t> out(W * H); static const float B4[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
    for (auto &p : B.pal) std::sort(p.begin() + 1, p.end(), [&](int a, int b) { return pc[a].x < pc[b].x; });
    #pragma omp parallel for
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { const auto &P = B.pal[B.tp[y / 8 * TW + x / 8]]; Mix m = mixof(px[y * W + x], P, pc); int a = m.a, b = m.b; float bt = m.t;
        bool sw = P[b] > P[a]; float t = sw ? bt : 1 - bt; float th2 = (B4[(y & 3) * 4 + (x & 3)] + .5f) / 16; bool useb = sw ? th2 < (bt * amt * 2 > 1 ? .5f : .5f - (.5f - bt) * 1.0f) * (amt * 1.6f > 1 ? 1 : amt * 1.6f) : th2 >= 1 - bt * (amt * 1.6f > 1 ? 1 : amt * 1.6f); (void)t; out[y * W + x] = (uint8_t)(b != a && useb ? b : a); }
    f = fopen(v[6], "wb"); fwrite(out.data(), 1, out.size(), f); for (int t = 0; t < N; t++) fputc(B.tp[t], f); for (auto &p : B.pal) for (int i = 0; i < 16; i++) { uint16_t w = word(p[i]); fputc(w >> 8, f); fputc(w & 255, f); } fclose(f); }
