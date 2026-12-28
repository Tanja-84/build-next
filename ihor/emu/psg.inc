/* psg.inc — SN76489: три меандра и шум. Отсчёт раз в 16 тактов Z80. */
typedef struct { u16 tone[3]; u8 vol[4], noise, latch; int cnt[4]; u8 out[4]; u16 lfsr; } PSG;
static PSG psg;
static const s16 psg_vol[16] = {1024, 813, 646, 513, 408, 324, 257, 204, 162, 129, 102, 81, 65, 51, 41, 0};
static void psg_reset(void) { int i; memset(&psg, 0, sizeof psg); for (i = 0; i < 4; i++) { psg.vol[i] = 15; psg.out[i] = 1; } psg.lfsr = 0x8000; }
static void psg_write(u8 v) {
    int c;
    if (v & 0x80) {
        psg.latch = (v >> 4) & 7; c = psg.latch >> 1;
        if (psg.latch & 1) psg.vol[c] = v & 15;
        else if (c < 3) psg.tone[c] = (u16)((psg.tone[c] & 0x3F0) | (v & 15));
        else { psg.noise = v & 7; psg.lfsr = 0x8000; }
    } else {
        c = psg.latch >> 1;
        if (psg.latch & 1) psg.vol[c] = v & 15;
        else if (c < 3) psg.tone[c] = (u16)((psg.tone[c] & 15) | ((v & 63) << 4));
        else { psg.noise = v & 7; psg.lfsr = 0x8000; }
    }
}
static int psg_sample(void) {
    int i, s = 0;
    for (i = 0; i < 3; i++) {
        if (--psg.cnt[i] <= 0) { psg.cnt[i] = psg.tone[i] ? psg.tone[i] : 1; psg.out[i] ^= 1; }
        if (md_mute & (64u << i)) continue;
        s += (psg.tone[i] <= 1 || psg.out[i]) ? psg_vol[psg.vol[i]] : -psg_vol[psg.vol[i]];
    }
    if (--psg.cnt[3] <= 0) {
        int m = psg.noise & 3; psg.cnt[3] = m == 3 ? (psg.tone[2] ? psg.tone[2] : 1) : 0x10 << m;
        psg.out[3] ^= 1;
        if (psg.out[3]) { u16 l = psg.lfsr; int b = (psg.noise & 4) ? ((l ^ (l >> 3)) & 1) : (l & 1); psg.lfsr = (u16)((l >> 1) | (b << 15)); }
    }
    if (!(md_mute & 512u)) s += (psg.lfsr & 1) ? psg_vol[psg.vol[3]] : -psg_vol[psg.vol[3]];
    return s;
}
