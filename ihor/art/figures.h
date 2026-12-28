// figures.h — материалы общей палитры и «скелетный» набор: гуманоид, скакуны, оружие.
#pragma once
#include "kiln.h"
// Общая палитра юнитов и зданий: 1 контур, 2-4 сталь→белый, 5-7 коричневые→кожа, 8-9 зелёные, 10 золото, 11-13 цвет стороны,
// 14 тёплый свет, 15 холодный свет (14-15 — только для зданий и сцен).
enum Mt { SKIN, PALE, ORC, STEEL, IRON, LEATHER, WOOD, DWOOD, GOLD, TEAM, TEAMD, WHITE, BONE, BLOND, RED, BLACK, GREYH, LEAF, LEAFD, HIDE, FUR, FURD, FURW, EYE, FIRE, STONE, STONED, GLOW, COLD, CLOTHG, SHELL, SHELLT, PINK, DARKM, THATCH, SAND, NMAT };
static std::vector<MatDef> make_mats() {
    std::vector<MatDef> M(NMAT);
    auto d = [&](int i, std::vector<int> r, float spec = 0, float gl = 20, float emis = 0, float tex = 0, float tf = .6f, float lo = 0, float hi = 1, float wrap = .25f) { M[i] = {{.5f, .5f, .5f}, spec, gl, emis, r, tex, tf, lo, hi, wrap}; };
    d(SKIN, {5, 6, 7, 7, 7, 4}); d(PALE, {6, 7, 7, 4, 4}); d(ORC, {1, 8, 8, 9, 9, 10}, .1f);
    d(STEEL, {1, 2, 2, 3, 3, 3, 4}, .5f, 14); d(IRON, {1, 2, 2, 3, 3}, .3f, 12); d(LEATHER, {1, 5, 5, 6, 6, 7}); d(WOOD, {5, 5, 6, 6, 7, 7}, 0, 20, 0, .12f, 1.2f); d(DWOOD, {1, 5, 5, 6, 6}, 0, 20, 0, .14f, 1.0f);
    d(GOLD, {5, 5, 6, 6, 10, 10, 10, 4}, .4f, 12); d(TEAM, {1, 11, 11, 12, 12, 13, 13}, .12f, 14); d(TEAMD, {1, 1, 11, 11, 12, 12}); d(WHITE, {2, 3, 3, 4, 4, 4}); d(BONE, {5, 6, 7, 7, 4, 4}, .1f, 14);
    d(BLOND, {5, 6, 10, 10, 7}); d(RED, {1, 5, 5, 6, 6}); d(BLACK, {1, 1, 1, 2, 2}); d(GREYH, {2, 3, 3, 4}); d(LEAF, {1, 8, 8, 9, 9, 9, 10}, 0, 20, 0, .25f, .9f); d(LEAFD, {1, 1, 8, 8, 8, 9}, 0, 20, 0, .25f, .9f);
    d(HIDE, {1, 5, 6, 6, 7, 7}, 0, 20, 0, .18f, .7f); d(FUR, {1, 5, 5, 6, 6, 7}, 0, 20, 0, .15f, 1.f); d(FURD, {1, 1, 2, 2, 3, 3}, 0, 20, 0, .15f, 1.f); d(FURW, {2, 3, 3, 4, 4, 4}, 0, 20, 0, .12f, 1.f);
    d(EYE, {1}); d(FIRE, {6, 10, 10, 10, 4, 4}, 0, 20, .42f); d(STONE, {1, 2, 3, 3, 3, 4}, 0, 20, 0, .13f, .9f); d(STONED, {1, 1, 2, 2, 3, 3}, 0, 20, 0, .15f, .9f); d(GLOW, {6, 14, 14, 10, 10, 4}, .25f, 12, .12f); d(COLD, {2, 15, 15, 15, 4}, .25f, 12, .2f);
    d(CLOTHG, {1, 8, 8, 9, 9}); d(SHELL, {1, 1, 2, 2, 3, 3, 4}, .35f, 14); d(SHELLT, {1, 11, 11, 12, 12, 13, 13, 4}, .35f, 14); d(PINK, {5, 6, 7, 7, 4}, .3f, 14); d(DARKM, {1, 1, 2, 2}, .4f, 10); d(THATCH, {5, 6, 6, 7, 10}, 0, 20, 0, .22f, 1.3f); d(SAND, {6, 6, 7, 7, 7, 4}, 0, 20, 0, .12f, .8f);
    return M;
}
enum Head { H_BARE, H_HOOD, H_HELM, H_HORN, H_HAT, H_WIZ, H_CROWN, H_PLUME, H_COOK, H_DIVER, H_SKULL, H_BAND, H_TRICORN, H_MASK, H_TOPK };
enum Weap { W_NONE, W_SWORD, W_AXE, W_BIGAXE, W_BOW, W_XBOW, W_GUN, W_SPEAR, W_STAFF, W_HAMMER, W_CLEAVER, W_TORCH, W_DAGGERS, W_SCYTHE, W_WHIP, W_RAPIER, W_CLAW };
enum Off { O_NONE, O_ROUND, O_KITE, O_TOWER, O_BOOK, O_LANTERN, O_POT, O_DAGGER, O_SKULLSH };
enum { F_ELF = 1, F_TUSK = 2, F_HUNCH = 4, F_BELLY = 8, F_ROBE = 16, F_PACK = 32, F_POTB = 64, F_LONGHAIR = 128, F_BEARD = 256, F_PADS = 512, F_QUIVER = 1024, F_NOLEGS = 2048, F_SIT = 4096, F_BRAID = 8192, F_CHAIN = 16384, F_WINGS = 32768 };
struct Hum { float ht = 1, wide = 1; int skin = SKIN, torso = TEAM, legs = LEATHER, boots = BLACK, arm = -1, head = H_BARE, headm = STEEL, hair = RED, weap = W_SWORD, off = O_NONE, offm = TEAM, cape = -1; unsigned fl = 0; float headsz = 1; int trim = GOLD; int hold = 0; }; // hold: 1 руки перед грудью (миска, письмо), 2 протянуты вперёд
struct Pose { float walk = -1; int atk = -1; float bob = 0; }; // walk: фаза 0..1; atk: 0 замах, 1 удар
static V3 limb2(Model &m, V3 a, V3 c, float up, float r0, float r1, int mat, V3 bend) { V3 b = (a + c) * .5f + bend * up; m.cap(a, b, r0, (r0 + r1) * .5f, mat); m.cap(b, c, (r0 + r1) * .5f, r1, mat); return b; }

static void weapon(Model &m, int w, V3 hand, V3 dir, V3 side, int metal = STEEL) {
    dir = norm(dir); V3 up = norm(cross(side, dir)); auto P = [&](float a, float b, float c = 0) { return hand + dir * a + up * b + side * c; };
    m.group();
    M3 f = {{side, up, dir}}; M3 fr = transpose(f); // локальная z — вдоль оружия
    switch (w) {
    case W_SWORD: m.cap(P(-1.6f, 0), P(1, 0), .55f, .5f, LEATHER); m.group(); m.box(P(1.2f, 0), .5f, 1.9f, .45f, GOLD, .2f, fr); m.group(); m.box(P(5.6f, 0), .42f, 1.0f, 4.4f, metal, .3f, fr); break;
    case W_RAPIER: m.sph(P(.8f, 0), 1.0f, GOLD); m.cap(P(1, 0), P(10, 0), .5f, .35f, metal); break;
    case W_AXE: m.cap(P(-2, 0), P(6.5f, 0), .55f, .5f, WOOD); m.group(); m.cyl(P(5.4f, 1.6f), 2.3f, .5f, metal, .2f, mul(fr, roty(PI / 2))); break;
    case W_BIGAXE: m.cap(P(-3.5f, 0), P(8.5f, 0), .65f, .6f, WOOD); m.group(); m.cyl(P(6.8f, 1.7f), 3.1f, .6f, metal, .2f, mul(fr, roty(PI / 2))); m.cyl(P(6.8f, -1.7f), 3.1f, .6f, metal, .2f, mul(fr, roty(PI / 2))); break;
    case W_CLEAVER: m.cap(P(-2, 0), P(1.5f, 0), .6f, .6f, WOOD); m.group(); m.box(P(5.f, .9f), .45f, 2.0f, 3.6f, metal, .3f, fr); break;
    case W_HAMMER: m.cap(P(-3, 0), P(7, 0), .6f, .6f, WOOD); m.group(); m.box(P(7.4f, 0), 1.7f, 3.0f, 1.7f, metal, .4f, fr); break;
    case W_SPEAR: m.cap(P(-6, 0), P(8, 0), .5f, .5f, WOOD); m.group(); m.cone(P(9.8f, 0), 1.2f, .1f, 2.2f, metal, fr); break;
    case W_STAFF: m.cap(P(-6, 0), P(6.5f, 0), .6f, .55f, WOOD); m.group(); m.sph(P(8.0f, 0), 1.8f, FIRE); break;
    case W_TORCH: m.cap(P(-2, 0), P(4, 0), .6f, .7f, WOOD); m.group(.8f); m.sph(P(5.2f, 0), 1.7f, FIRE); m.sph(P(7.0f, 0), 1.0f, FIRE); break;
    case W_DAGGERS: m.cap(P(0, 0), P(4.6f, 0), .7f, .3f, metal); break;
    case W_SCYTHE: m.cap(P(-6, 0), P(7, 0), .55f, .55f, WOOD); m.group(.5f); m.cap(P(7, 0), P(6.4f, 3.4f), .7f, .6f, metal); m.cap(P(6.4f, 3.4f), P(3.8f, 6.0f), .6f, .3f, metal); break;
    case W_CLAW: m.cap(P(0, .6f), P(4, 1.4f), .6f, .2f, BONE); m.cap(P(0, -.6f), P(4, -1.4f), .6f, .2f, BONE); break;
    case W_WHIP: m.cap(P(-1, 0), P(2, 0), .6f, .5f, LEATHER); m.group(); m.cap(P(2, 0), P(6, 2), .45f, .4f, LEATHER); m.cap(P(6, 2), P(9, -1), .4f, .3f, LEATHER); break;
    }
}
// Гуманоид, лицом вдоль +y. Высота по макушку ≈ 21*ht.
static void human(Model &m, const Hum &h, Pose p) {
    m.push(); m.scale(h.ht);
    float w = h.wide, H = 6.6f, sw = 0, lift0 = 0, lift1 = 0, bob = 0; int armm = h.arm < 0 ? h.torso : h.arm;
    if (h.fl & F_SIT) H = 2.2f;
    if (p.walk >= 0) { float a = p.walk * 2 * PI; sw = sinf(a) * 3.1f; lift0 = std::max(0.f, cosf(a)) * 1.6f; lift1 = std::max(0.f, -cosf(a)) * 1.6f; bob = fabsf(sinf(a)) * -.5f + .3f; }
    float lean = (h.fl & F_HUNCH) ? 1.7f : 0; if (p.atk == 0) lean -= .7f; if (p.atk == 1) lean += 1.6f;
    m.move(0, 0, bob);
    if (h.fl & F_ROBE) { m.group(.8f); m.cone(v3(0, lean * .2f, H * .62f), 3.7f * w, 2.7f * w, H * .62f + .6f, h.legs); if (p.walk >= 0) { m.sph(v3(1.4f * w, sw * .7f, 1.0f), 1.6f, h.legs); m.sph(v3(-1.4f * w, -sw * .7f, 1.0f), 1.6f, h.legs); } }
    else if (h.fl & F_SIT) { for (int s = -1; s <= 1; s += 2) { m.group(.4f); m.cap(v3(s * 1.5f * w, 0, H + 1), v3(s * 3.6f * w, 1.6f, H - 1), 1.7f, 1.4f, h.legs); m.cap(v3(s * 3.6f * w, 1.6f, H - 1), v3(s * 3.8f * w, .8f, H - 5), 1.3f, 1.1f, h.legs); m.group(); m.ell(v3(s * 3.8f * w, 1.4f, H - 5.6f), 1.3f, 2.0f, 1.1f, h.boots); } }
    else if (!(h.fl & F_NOLEGS)) for (int s = -1; s <= 1; s += 2) { float f = s * sw, li = s > 0 ? lift0 : lift1; m.group(.4f); V3 hip = v3(s * 1.55f * w, 0, H), ft = v3(s * 1.9f * w, f, 1.3f + li); limb2(m, hip, ft, .7f, 1.75f * w, 1.35f, h.legs, v3(0, 1, 0)); m.group(); m.ell(ft + v3(0, .7f, -.3f), 1.45f, 2.2f, 1.25f, h.boots); }
    V3 ch = v3(0, lean * .7f, H + 3.7f);
    m.group(1.0f);
    m.ell(ch + v3(0, 0, .6f), 3.35f * w, 2.35f * w, 3.3f, h.torso); m.ell(v3(0, lean * .3f, H + 1.2f), 2.6f * w, 2.1f * w, 2.0f, h.torso);
    if (h.fl & F_BELLY) m.ell(v3(0, lean * .4f + 1.4f, H + 1.8f), 3.3f * w, 3.0f * w, 3.0f, h.torso);
    m.group(); m.cyl(v3(0, lean * .3f + ((h.fl & F_BELLY) ? .9f : 0), H + .5f), (h.fl & F_BELLY ? 3.5f : 2.65f) * w, .65f, h.trim == GOLD ? LEATHER : h.trim, .2f);
    V3 shR = v3(3.45f * w, lean, H + 5.9f), shL = v3(-3.45f * w, lean, H + 5.9f), haR, haL, wd = v3(0, .55f, 1);
    float as = p.walk >= 0 ? sinf(p.walk * 2 * PI) * 1.6f : 0;
    haR = v3(4.5f * w, 1.9f + as + lean, H + 2.7f); haL = v3(-4.5f * w, 1.9f - as + lean, H + 2.9f);
    bool rng = h.weap == W_BOW || h.weap == W_XBOW || h.weap == W_GUN;
    if (rng) { haR = v3(1.4f, 2.2f + lean, H + 5.0f); haL = v3(-1.0f, 6.0f + lean, H + 5.2f); if (p.atk < 0) { haR = v3(2.4f, 2.2f + lean + as * .3f, H + 3.2f); haL = v3(-1.6f, 4.9f + lean + as * .3f, H + 3.6f); } if (p.atk == 1) { haR.y -= 1.2f; haL.y -= .8f; } }
    else if (p.atk == 0) { haR = v3(4.6f * w, -1.0f, H + 9.2f); wd = v3(.1f, -.75f, .8f); } else if (p.atk == 1) { haR = v3(1.8f * w, 5.2f + lean, H + 3.4f); wd = v3(-.35f, 1, -.18f); }
    if (h.hold == 1) { haR = v3(1.9f * w, 4.4f + lean, H + 3.6f); haL = v3(-1.9f * w, 4.4f + lean, H + 3.6f); } else if (h.hold == 2) { haR = v3(2.4f * w, 5.8f + lean, H + 4.6f); haL = v3(-2.4f * w, 5.8f + lean, H + 4.2f); }
    if (h.weap == W_SPEAR) { if (p.atk < 0) wd = v3(0, .12f, 1); else if (p.atk == 0) { haR = v3(4.6f * w, -1.5f, H + 5.f); wd = v3(-.1f, 1, .1f); } else { haR = v3(2.2f * w, 5.6f, H + 4.f); wd = v3(-.12f, 1, 0); } }
    if (h.weap == W_STAFF || h.weap == W_SCYTHE) { if (p.atk < 0) wd = v3(0, .1f, 1); else if (p.atk == 0) { haR = v3(4.3f * w, 1, H + 8); wd = v3(0, -.1f, 1); } else { haR = v3(3.0f * w, 5.2f, H + 6); wd = v3(-.1f, .9f, .5f); } }
    for (int s = 0; s < 2; s++) { V3 a = s ? shL : shR, b = s ? haL : haR; m.group(.4f); limb2(m, a, b, .9f, 1.45f * w, 1.15f, armm, v3(s ? -1.f : 1.f, -.6f, -.3f)); m.group(); m.sph(b, 1.35f, h.skin); }
    if (h.fl & F_PADS) { m.group(); m.ell(shR + v3(.4f, 0, .6f), 2.1f, 2.0f, 1.5f, h.headm); m.ell(shL + v3(-.4f, 0, .6f), 2.1f, 2.0f, 1.5f, h.headm); }
    if (h.cape >= 0) { m.group(.6f); m.cap(v3(-2.2f * w, lean - 2.2f, H + 5.8f), v3(-2.8f * w, -3.4f - sw * .2f, 2.0f), 1.0f, 1.5f, h.cape); m.cap(v3(2.2f * w, lean - 2.2f, H + 5.8f), v3(2.8f * w, -3.4f + sw * .2f, 2.0f), 1.0f, 1.5f, h.cape); m.cap(v3(0, lean - 2.4f, H + 5.8f), v3(0, -3.9f, 1.8f), 1.4f, 1.9f, h.cape); }
    // голова
    float R = 3.05f * h.headsz; V3 hd = v3(0, lean * 1.35f + .3f, H + 10.0f);
    if (h.fl & F_HUNCH) hd = v3(0, lean * 1.7f + 1.2f, H + 8.6f);
    m.group(.5f); m.ell(hd, R * .96f, R, R * 1.02f, h.skin);
    if (h.fl & F_TUSK) { m.ell(hd + v3(0, R * .45f, -R * .5f), R * .75f, R * .75f, R * .5f, h.skin); m.group(); m.cap(hd + v3(1.1f, R * 1.02f, -R * .55f), hd + v3(1.4f, R * 1.15f, .1f), .5f, .3f, BONE); m.cap(hd + v3(-1.1f, R * 1.02f, -R * .55f), hd + v3(-1.4f, R * 1.15f, .1f), .5f, .3f, BONE); }
    else { m.sph(hd + v3(0, R * 1.0f, -.1f), .55f, h.skin); }
    m.op = 2; m.sph(hd + v3(1.15f, R * .93f, .45f), .62f, EYE); m.sph(hd + v3(-1.15f, R * .93f, .45f), .62f, EYE); m.op = 0;
    if (h.fl & (F_ELF)) { m.group(); for (int s = -1; s <= 1; s += 2) m.cap(hd + v3(s * R * .85f, 0, .2f), hd + v3(s * R * 1.95f, -1.0f, 1.8f), .8f, .2f, h.skin); }
    if (h.fl & F_TUSK) { m.group(); for (int s = -1; s <= 1; s += 2) m.cap(hd + v3(s * R * .85f, 0, .3f), hd + v3(s * R * 1.6f, -.5f, 1.0f), .9f, .3f, h.skin); }
    if (h.hair >= 0 && h.head != H_HELM && h.head != H_DIVER && h.head != H_HOOD) { m.group(.6f); m.ell(hd + v3(0, -.75f, .75f), R * 1.03f, R * .98f, R * .98f, h.hair); if (h.fl & F_LONGHAIR) { m.cap(hd + v3(0, -R * .8f, 0), hd + v3(0, -R * 1.1f - .4f, -5.5f), 2.1f, 1.4f, h.hair); } if (h.fl & F_BRAID) { m.cap(hd + v3(0, -R * .9f, 0), hd + v3(1.4f, -R * 1.2f, -6.f), 1.2f, .8f, h.hair); } }
    if (h.fl & F_BEARD) { m.group(.7f); m.ell(hd + v3(0, R * .72f, -R * .55f), R * .8f, R * .5f, R * .6f, h.hair); m.cap(hd + v3(0, R * .85f, -R * .7f), hd + v3(0, R * .8f, -R * 1.6f), 1.5f, .7f, h.hair); }
    int hm = h.headm;
    switch (h.head) {
    case H_HOOD: m.group(.8f); m.ell(hd + v3(0, -.8f, .6f), R * 1.16f, R * 1.12f, R * 1.14f, hm); m.cap(hd + v3(0, -R * .6f, R * .7f), hd + v3(0, -R * 1.2f, R * .9f), 1.2f, .5f, hm); break;
    case H_HELM: m.group(); m.ell(hd + v3(0, -.25f, .5f), R * 1.12f, R * 1.14f, R * 1.08f, hm); m.op = 2; m.box(hd + v3(0, R * 1.05f, .1f), 1.9f, .8f, .5f, EYE); m.op = 0; m.group(); m.cap(hd + v3(0, R * 1.0f, R * .5f), hd + v3(0, -R * .9f, R * .9f), .5f, .5f, h.trim); break;
    case H_PLUME: m.group(); m.ell(hd + v3(0, -.25f, .5f), R * 1.12f, R * 1.14f, R * 1.08f, hm); m.op = 2; m.box(hd + v3(0, R * 1.05f, .1f), 1.9f, .8f, .5f, EYE); m.op = 0; m.group(.5f); m.cap(hd + v3(0, .6f, R * 1.1f), hd + v3(0, -2.0f, R * 1.65f), 1.0f, 1.4f, TEAM); m.cap(hd + v3(0, -2.0f, R * 1.65f), hd + v3(0, -4.4f, R * .8f), 1.4f, .8f, TEAM); break;
    case H_HORN: m.group(); m.ell(hd + v3(0, -.45f, .9f), R * 1.1f, R * 1.1f, R * .95f, hm); for (int s = -1; s <= 1; s += 2) { m.group(.3f); m.cap(hd + v3(s * R * .9f, -.3f, 1.4f), hd + v3(s * R * 1.65f, -.3f, 2.2f), 1.0f, .8f, BONE); m.cap(hd + v3(s * R * 1.65f, -.3f, 2.2f), hd + v3(s * R * 1.8f, -.3f, 4.4f), .8f, .2f, BONE); } break;
    case H_HAT: m.group(); m.cyl(hd + v3(0, -.2f, 1.3f), R * 1.65f, .35f, hm, .2f); m.group(.4f); m.cone(hd + v3(0, -.2f, 2.7f), R * .95f, R * .75f, 1.5f, hm); break;
    case H_TRICORN: m.group(.4f); m.ell(hd + v3(0, -.3f, 1.8f), R * 1.6f, R * 1.35f, .9f, hm); m.ell(hd + v3(0, -.4f, 2.4f), R * .95f, R * .95f, 1.7f, hm); m.group(); m.cap(hd + v3(-2.2f, -.6f, 3.0f), hd + v3(-4.4f, -2.2f, 5.0f), .9f, .4f, WHITE); break;
    case H_WIZ: m.group(); m.cyl(hd + v3(0, -.2f, 1.4f), R * 1.75f, .35f, hm, .2f); m.group(.4f); m.cone(hd + v3(0, -.6f, 4.4f), R * .95f, .5f, 3.0f, hm, rotx(.16f)); m.cap(hd + v3(0, -1.2f, 7.3f), hd + v3(1.0f, -2.6f, 8.6f), .7f, .3f, hm); break;
    case H_CROWN: m.group(); m.cone(hd + v3(0, -.2f, 2.2f), R * .92f, R * 1.02f, .9f, GOLD); for (int i = 0; i < 6; i++) { float a = i * PI / 3; m.cone(hd + v3(sinf(a) * R * .92f, cosf(a) * R * .92f - .2f, 3.7f), .7f, .1f, 1.0f, GOLD); } break;
    case H_COOK: m.group(); m.cyl(hd + v3(0, -.2f, 2.4f), R * .95f, 1.1f, WHITE, .2f); m.group(1.2f); for (int i = 0; i < 6; i++) { float a = i * PI / 3; m.sph(hd + v3(sinf(a) * 1.8f, cosf(a) * 1.8f - .2f, 4.6f), 1.8f, WHITE); } break;
    case H_DIVER: m.group(); m.ell(hd + v3(0, 0, .4f), R * 1.4f, R * 1.4f, R * 1.4f, GOLD); m.group(); m.tor(hd + v3(0, R * 1.18f, .5f), 1.8f, .55f, LEATHER, rotx(PI / 2)); m.group(); m.ell(hd + v3(0, R * 1.12f, .7f), 2.3f, 1.2f, 2.3f, EYE); m.op = 2; m.sph(hd + v3(.95f, R * 1.45f, 1.0f), .75f, hm); m.sph(hd + v3(-.95f, R * 1.45f, 1.0f), .75f, hm); m.op = 0; m.group(); m.cap(hd + v3(0, 0, R * 1.4f), hd + v3(0, 0, R * 1.85f), .9f, .9f, GOLD); break;
    case H_BAND: m.group(); m.cyl(hd + v3(0, -.15f, 1.2f), R * 1.06f, .7f, hm, .2f); m.cap(hd + v3(0, -R, 1.0f), hd + v3(1.8f, -R * 1.5f, -.4f), .7f, .4f, hm); break;
    case H_MASK: m.group(); m.ell(hd + v3(0, .4f, -.3f), R * 1.02f, R * .98f, R * .62f, hm); break;
    case H_TOPK: m.group(.4f); m.cap(hd + v3(0, -.4f, R * .8f), hd + v3(0, -1.2f, R * 1.7f), .9f, .7f, h.hair); m.cap(hd + v3(0, -1.2f, R * 1.7f), hd + v3(0, -4.2f, R * 1.0f), .8f, .3f, h.hair); break;
    }
    // руки и снаряжение
    V3 side = v3(1, 0, 0);
    if (h.weap == W_BOW) { V3 c = haL; m.group(.3f); V3 pr = c + v3(0, .2f, 0); float r = 5.2f; for (int i = -3; i < 3; i++) { float a0 = i * .36f, a1 = (i + 1) * .36f; m.cap(pr + v3(.2f * i, (cosf(a0) - 1) * r * .9f, sinf(a0) * r), pr + v3(.2f * (i + 1), (cosf(a1) - 1) * r * .9f, sinf(a1) * r), .55f, .5f, WOOD); } if (p.atk != 1) { m.group(); m.cap(haR + v3(-.6f, 0, 0), c + v3(.3f, 2.4f, .1f), .35f, .35f, WHITE); } }
    else if (h.weap == W_XBOW) { V3 d = norm(haL - haR); m.group(); m.cap(haR - d * 1.5f, haL + d * 2.2f, .8f, .7f, WOOD); m.group(.3f); m.cap(haL + d * 1.6f, haL + d * .2f + v3(3.6f, 0, 0), .6f, .4f, STEEL); m.cap(haL + d * 1.6f, haL + d * .2f + v3(-3.6f, 0, 0), .6f, .4f, STEEL); if (p.atk == 0) { m.group(); m.cap(haR, haL + d * 4, .35f, .35f, WHITE); } }
    else if (h.weap == W_GUN) { V3 d = norm(haL - haR); m.group(); m.cap(haR - d * 2.4f, haR + d * 1.0f, 1.1f, .8f, WOOD); m.group(); m.cap(haR + d * .5f, haL + d * 4.4f, .75f, .7f, IRON); if (p.atk == 1) { m.group(.6f); m.sph(haL + d * 6.4f, 2.0f, FIRE); m.sph(haL + d * 8.4f, 1.2f, FIRE); } }
    else if (h.weap != W_NONE) weapon(m, h.weap, haR, wd, side);
    if (h.weap == W_DAGGERS || h.off == O_DAGGER) weapon(m, W_DAGGERS, haL, p.atk == 1 ? v3(.3f, 1, 0) : v3(0, .8f, .5f), side);
    V3 so = haL + v3(-.9f, 1.0f, .6f);
    switch (h.off) {
    case O_ROUND: m.group(); m.ell(so, 3.3f, .9f, 3.3f, h.offm); m.group(); m.sph(so + v3(0, .8f, 0), 1.1f, h.trim); break;
    case O_SKULLSH: m.group(); m.ell(so, 3.4f, .9f, 3.4f, h.offm); m.group(.4f); m.sph(so + v3(0, 1.0f, .5f), 1.5f, BONE); m.sph(so + v3(0, 1.2f, -.9f), .9f, BONE); break;
    case O_KITE: m.group(.5f); m.box(so + v3(0, 0, .8f), 2.6f, .6f, 2.6f, h.offm, .5f); m.cone(so + v3(0, 0, -3.f), .4f, 2.6f, 1.8f, h.offm); m.op = 2; m.box(so + v3(0, 0, .3f), .6f, 1.4f, 5, h.trim); m.box(so + v3(0, 0, 1.2f), 5, 1.4f, .6f, h.trim); m.op = 0; break;
    case O_TOWER: m.group(); m.box(so + v3(0, .4f, -.4f), 2.9f, .7f, 4.6f, h.offm, .5f); m.op = 2; m.sph(so + v3(0, 1.0f, .4f), 1.3f, h.trim); m.op = 0; break;
    case O_BOOK: m.group(); m.box(haL + v3(-.4f, .9f, .6f), 1.9f, 1.4f, .7f, h.offm, .2f); break;
    case O_LANTERN: m.group(); m.box(haL + v3(0, .6f, -1.6f), 1.0f, 1.0f, 1.4f, FIRE, .3f); break;
    }
    if (h.fl & F_PACK) { m.group(.5f); m.box(v3(0, lean - 3.4f, H + 4.0f), 2.5f, 1.4f, 2.9f, LEATHER, .8f); }
    if (h.fl & F_POTB) { m.group(); m.ell(v3(0, lean - 4.2f, H + 4.6f), 3.7f, 3.0f, 3.5f, DARKM); m.group(); m.tor(v3(0, lean - 4.0f, H + 7.4f), 2.6f, .6f, IRON); }
    if (h.fl & F_QUIVER) { m.group(); m.cap(v3(1.4f, lean - 2.8f, H + 2.0f), v3(-1.2f, lean - 3.0f, H + 7.6f), 1.2f, 1.3f, LEATHER); m.sph(v3(-1.5f, lean - 3.1f, H + 8.8f), 1.0f, WHITE); }
    if (h.fl & F_CHAIN) { m.group(); for (int i = 0; i < 5; i++) m.sph(haL + v3(-.2f * i, .3f, -1.1f * i - 1), .75f, IRON); }
    if (h.fl & F_WINGS) { for (int s = -1; s <= 1; s += 2) { m.group(.4f); m.ell(v3(s * 4.6f, lean - 3.0f, H + 8.f), 4.2f, .5f, 2.4f, WHITE, roty(s * -.5f)); m.ell(v3(s * 3.8f, lean - 3.0f, H + 4.f), 2.8f, .5f, 1.7f, TEAM, roty(s * .5f)); } }
    m.pop();
}
// Четвероногий скакун/зверь. kind: 0 конь, 1 вепрь, 2 олень, 3 козёл, 4 волк, 5 медведь, 6 овца, 7 корова, 8 свинья
struct Beast { int kind = 0; float s = 1; int fur = FUR, mane = BLACK, armor = -1, saddle = LEATHER; };
static float beast(Model &m, const Beast &b, Pose p) { // → высота седла
    m.push(); m.scale(b.s);
    static const struct { float len, wid, hgt, leg, neck, hr, snout, lr; } T[9] = {{6.0f, 3.0f, 7.6f, 1.05f, 5.0f, 2.0f, 2.6f, 1.2f}, {5.4f, 3.5f, 5.0f, 1.1f, 1.2f, 2.9f, 2.8f, 1.3f}, {5.4f, 2.5f, 7.8f, .85f, 4.8f, 1.8f, 2.0f, 1.0f}, {4.8f, 2.5f, 6.0f, .85f, 3.2f, 1.9f, 1.8f, 1.0f}, {4.8f, 2.1f, 5.2f, .85f, 2.2f, 2.0f, 2.4f, 1.0f}, {6.2f, 3.9f, 5.6f, 1.6f, 1.6f, 2.9f, 1.9f, 1.8f}, {4.0f, 3.0f, 4.4f, .75f, 1.6f, 1.6f, 1.3f, .8f}, {6.0f, 3.2f, 6.0f, 1.1f, 2.0f, 2.2f, 2.0f, 1.1f}, {5.0f, 3.5f, 4.4f, 1.0f, .9f, 2.6f, 1.9f, 1.2f}};
    auto t = T[b.kind]; float a = p.walk >= 0 ? p.walk * 2 * PI : 0, on = p.walk >= 0 ? 1 : 0; float bob = on * fabsf(sinf(a)) * .7f; float lunge = p.atk == 1 ? 1.5f : p.atk == 0 ? -.8f : 0;
    m.move(0, lunge, bob);
    m.group(1.6f); m.ell(v3(0, -t.len * .42f, t.hgt), t.wid, t.len * .55f, t.wid * .98f, b.fur); m.ell(v3(0, t.len * .42f, t.hgt + .3f), t.wid * .98f, t.len * .55f, t.wid * 1.05f, b.fur); m.ell(v3(0, 0, t.hgt), t.wid * .95f, t.len * .7f, t.wid * .92f, b.fur);
    if (b.kind == 7) { m.op = 2; m.sph(v3(2.4f, -2.6f, t.hgt + 1.8f), 2.5f, b.mane); m.sph(v3(-2.4f, 1.8f, t.hgt + 1.6f), 2.5f, b.mane); m.sph(v3(1.2f, 4.0f, t.hgt + 2.6f), 1.9f, b.mane); m.sph(v3(-1.4f, -5.0f, t.hgt + 1.8f), 1.8f, b.mane); m.op = 0; }
    for (int i = 0; i < 4; i++) { float sx = i & 1 ? 1.f : -1.f, fy = i & 2 ? 1.f : -1.f, ph = a + ((i == 1 || i == 2) ? PI : 0); float sw = on * sinf(ph) * 2.6f, li = on * std::max(0.f, cosf(ph)) * 1.3f; V3 hip = v3(sx * t.wid * .62f, fy * t.len * .62f, t.hgt - t.wid * .45f), ft = v3(sx * t.wid * .66f, fy * t.len * .66f + sw, .8f + li); m.group(.6f); m.cap(hip, (hip + ft) * .5f + v3(0, fy * -.4f, 0), t.lr * 1.35f, t.lr, b.fur); m.cap((hip + ft) * .5f + v3(0, fy * -.4f, 0), ft, t.lr, t.lr * .8f, b.fur); m.group(); m.sph(ft, t.lr * .95f, BLACK); }
    V3 nb = v3(0, t.len * .85f, t.hgt + t.wid * .5f), hd = nb + v3(0, t.neck * .62f + .6f, t.neck * .82f); if (b.kind == 1 || b.kind == 8 || b.kind == 5) hd = nb + v3(0, 2.6f, -.2f); if (b.kind == 6 || b.kind == 7) hd = nb + v3(0, 2.4f, 1.0f); if (p.atk == 1) hd = hd + v3(0, .8f, -1.0f);
    m.group(1.0f); m.cap(nb + v3(0, -1.2f, -.6f), hd, t.wid * .75f, t.hr * .85f, b.fur); m.ell(hd, t.hr * .9f, t.hr * 1.1f, t.hr, b.fur); m.cap(hd, hd + v3(0, t.snout + t.hr * .3f, -t.snout * .45f), t.hr * .8f, t.hr * .5f, b.fur);
    m.op = 2; m.sph(hd + v3(t.hr * .85f, t.hr * .5f, .4f), .6f, EYE); m.sph(hd + v3(-t.hr * .85f, t.hr * .5f, .4f), .6f, EYE); m.sph(hd + v3(0, t.snout + t.hr * .8f, -t.snout * .45f), .8f, b.kind == 1 || b.kind == 8 ? PINK : EYE); m.op = 0;
    for (int s = -1; s <= 1; s += 2) { m.group(); m.cap(hd + v3(s * t.hr * .55f, -.3f, t.hr * .7f), hd + v3(s * t.hr * .8f, -.5f, t.hr * 1.45f), .6f, .25f, b.fur); }
    if (b.kind == 0) { m.group(.6f); for (int i = 0; i < 4; i++) { V3 q = mix(nb + v3(0, -1.6f, 1.4f), hd + v3(0, -1.2f, 1.6f), i / 3.f); m.sph(q, 1.2f, b.mane); } m.group(.5f); m.cap(v3(0, -t.len * .95f, t.hgt + 1), v3(0, -t.len * 1.35f, t.hgt - 3.6f), 1.0f, .6f, b.mane); }
    else if (b.kind == 4) { m.group(.5f); m.cap(v3(0, -t.len * .9f, t.hgt + .4f), v3(0, -t.len * 1.6f, t.hgt - .6f), 1.1f, .5f, b.fur); m.group(.6f); m.ell(nb + v3(0, -.8f, .8f), t.wid * .9f, 1.8f, 1.6f, b.mane); }
    else if (b.kind == 1) { m.group(.5f); for (int i = 0; i < 5; i++) m.sph(v3(0, t.len * (.7f - i * .3f), t.hgt + t.wid * .95f), 1.1f, b.mane); m.group(); for (int s = -1; s <= 1; s += 2) m.cap(hd + v3(s * 1.3f, t.snout + .6f, -1.8f), hd + v3(s * 2.5f, t.snout + 1.2f, .2f), .6f, .2f, BONE); }
    else if (b.kind == 2) { for (int s = -1; s <= 1; s += 2) { m.group(.2f); V3 q0 = hd + v3(s * .8f, -.4f, t.hr * .8f), q1 = q0 + v3(s * 2.2f, -1.4f, 2.4f), q2 = q1 + v3(s * .6f, .6f, 2.4f); m.cap(q0, q1, .55f, .5f, BONE); m.cap(q1, q2, .5f, .3f, BONE); m.cap(q1, q1 + v3(s * 1.4f, 1.8f, 1.0f), .45f, .25f, BONE); m.cap(q0 + v3(s * 1.0f, -.6f, 1.1f), q0 + v3(s * .7f, 1.6f, 2.0f), .4f, .25f, BONE); } }
    else if (b.kind == 3) { for (int s = -1; s <= 1; s += 2) { m.group(.3f); V3 q0 = hd + v3(s * .8f, -.2f, t.hr * .8f), q1 = q0 + v3(s * .8f, -1.8f, 1.6f), q2 = q1 + v3(s * .9f, -1.4f, -1.4f); m.cap(q0, q1, .8f, .7f, BONE); m.cap(q1, q2, .7f, .3f, BONE); } m.group(); m.cap(hd + v3(0, t.snout, -1.6f), hd + v3(0, t.snout - .2f, -3.6f), .7f, .2f, b.mane); }
    else if (b.kind == 6) { m.group(1.0f); for (int i = 0; i < 10; i++) { float q = i * 2.4f; m.sph(v3(sinf(q) * t.wid * .7f, (i - 4.5f) * .85f, t.hgt + cosf(q) * 1.3f + .8f), 1.7f, b.mane); } }
    else if (b.kind == 7) { for (int s = -1; s <= 1; s += 2) { m.group(); m.cap(hd + v3(s * 1.4f, 0, 1.4f), hd + v3(s * 3.0f, .2f, 2.6f), .6f, .2f, BONE); } }
    if (b.armor >= 0) { m.group(); m.ell(v3(0, t.len * .3f, t.hgt + .4f), t.wid * 1.12f, t.len * .7f, t.wid * 1.02f, b.armor); m.group(); m.ell(hd + v3(0, .2f, .5f), t.hr * 1.02f, t.hr * 1.15f, t.hr * .9f, b.armor); }
    if (b.saddle >= 0) { m.group(); m.ell(v3(0, -.4f, t.hgt + t.wid * .75f), t.wid * .98f, 2.6f, 1.0f, b.saddle); m.group(); m.box(v3(0, -.4f, t.hgt - .3f), t.wid * 1.05f, 2.2f, 1.9f, TEAM, .8f); }
    m.pop(); return (t.hgt + t.wid * .9f) * b.s + bob * b.s;
}
