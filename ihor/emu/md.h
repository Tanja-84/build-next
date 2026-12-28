/* md.h — эмулятор Mega Drive для игры «Ихор»: интерфейс для стенда (native) и страницы (WASM). */
#ifndef MD_H
#define MD_H
#include <stdint.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
typedef int8_t s8; typedef int16_t s16; typedef int32_t s32; typedef int64_t s64;

enum { PAD_UP = 1, PAD_DOWN = 2, PAD_LEFT = 4, PAD_RIGHT = 8, PAD_B = 16, PAD_C = 32, PAD_A = 64, PAD_START = 128,
       PAD_Z = 256, PAD_Y = 512, PAD_X = 1024, PAD_MODE = 2048 };
enum { MOUSE_L = 1, MOUSE_R = 2, MOUSE_M = 4, MOUSE_START = 8 };

int  md_load(const u8 *rom, u32 size);
void md_reset(void);
void md_frame(void);                       /* один кадр 1/59.92 с */
const u32 *md_fb(void);                    /* 320x224, RGBA */
int  md_audio(s16 *out, int max_pairs);    /* забрать накопленный звук (стерео) */
void md_audio_rate(int hz);
void md_pad(int port, int buttons);
void md_mouse(int on, int dx, int dy, int buttons);
u8  *md_sram(void); int md_sram_dirty(void);
u16  md_ram16(u32 addr);                   /* чтение рабочей памяти консоли */
u8   md_ram8(u32 addr);
void md_ram_w16(u32 addr, u16 v);
void md_overclock(int percent);            /* 100 — как на железе */
void md_ym_clean(int on);                  /* 1 — YM3438 (Model 2) без «лесенки» */
void md_set_mute(uint32_t mask);
u32  md_state_size(void); void md_state_save(u8 *b); int md_state_load(const u8 *b);
#endif
