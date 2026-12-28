/* mission.h — общее для сценариев похода. */
#ifndef MISSION_H
#define MISSION_H
#include "game.h"
#define F(f) (g.flags & (f))
#define KB(b) (1ul << (b))
#define KR(r) TECH_ROLE(r)
/* что открыто: растёт от миссии к миссии */
#define K1 (KB(BT_HQ) | KB(BT_MEAT) | KB(BT_BARR) | KB(BT_REF) | KB(BT_WALL) | KR(R_HARV) | KR(R_INF) | KR(R_RNG))
#define K2 (K1 | KB(BT_TOWER) | KB(BT_STAB) | KR(R_MNT))
#define K3 (K2 | KR(R_HVY) | KB(BT_WORK) | KR(R_SIEGE))
#define K4 (K3 | KB(BT_ALTAR) | KR(R_CAST))
#define K5 (K4 | KB(BT_MAST) | KR(R_FLY))
#define KSEA (KB(BT_DOCK) | KR(R_SHIP))
#define FACS(me, e1, e2, e3, ally) {FC_NEUT, me, e1, e2, e3, ally, FC_NEUT, FC_NEUT}
#define V CH_VELENA
#define L CH_LORENZ
#define Z CH_ZHMYH
#define S CH_SELIE
#define O CH_OZRIK
#define U CH_URGA
#define C CH_COUNT
static inline void hero_at(u8 h, u16 c) { Unit *u = hero_place(h, c); if (u) u->dir = 4; }
/* кто поспел к этой миссии: уровни не ниже положенных */
static inline void hero_min(u8 h, u8 lv) { if (heroes[h].level < lv) { heroes[h].level = lv; heroes[h].xp = 0; } }
extern const Battle b_m1, b_m2, b_m3, b_m4, b_m5, b_m6, b_m7, b_m8, b_m9, b_m10, b_m11, b_m12, b_m13;
#define DECL(n) void n##_brief(void); void n##_after(void);
DECL(m1) DECL(m2) DECL(m3) DECL(m4) DECL(m5) DECL(m6) DECL(m7) DECL(m8) DECL(m9) DECL(m10) DECL(m11) DECL(m12) DECL(m13)
#endif
