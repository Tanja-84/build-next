/* snd.c — временная заглушка */
#include "hw.h"
#include "snd.h"
u8 opt_music = 1, opt_sfx = 1, opt_voice = 1;
void snd_init(void) {} void snd_tick(void) {} void mus_play(u16 id) { (void)id; } void mus_stop(void) {} void mus_fade(void) {} void mus_duck(int o) { (void)o; }
void sfx(u16 id) { (void)id; } void sfx_at(u16 id, s16 x, s16 y) { (void)id; (void)x; (void)y; } void voice(u16 id) { (void)id; }
