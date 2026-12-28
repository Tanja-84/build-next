/* wasm.c — тот же эмулятор Mega Drive, что и на стенде, собранный для браузера: clang --target=wasm32, без библиотек.
   Страница кладёт прошивку в stage, дальше зовёт frame() и забирает картинку и звук прямо из памяти модуля. */
#include "../emu/md.c"

#define API(name) __attribute__((export_name(#name)))
__attribute__((no_builtin("memset"))) void *memset(void *d, int c, size_t n) { u8 *p = d; while (n--) *p++ = (u8)c; return d; }
__attribute__((no_builtin("memcpy"))) void *memcpy(void *d, const void *s, size_t n) { u8 *p = d; const u8 *q = s; while (n--) *p++ = *q++; return d; }
__attribute__((no_builtin("memmove"))) void *memmove(void *d, const void *s, size_t n) { u8 *p = d; const u8 *q = s; if (p < q) while (n--) *p++ = *q++; else while (n--) p[n] = q[n]; return d; }

static u8 stage[ROM_MAX];                               /* сюда страница кладёт прошивку, здесь же меняются снимки состояния */
static s16 pcm[4096 * 2];

API(stage)      u8  *x_stage(void)             { return stage; }
API(load)       int  x_load(u32 n)             { int r = md_load(stage, n); md_reset(); return r; }
API(reset)      void x_reset(void)             { md_reset(); }
API(frame)      void x_frame(void)             { md_frame(); }
API(fb)         const u32 *x_fb(void)          { return md_fb(); }
API(pcm)        s16 *x_pcm(void)               { return pcm; }
API(audio)      int  x_audio(int max)          { return md_audio(pcm, max > 4096 ? 4096 : max); }
API(rate)       void x_rate(int hz)            { md_audio_rate(hz); }
API(pad)        void x_pad(int p, int b)       { md_pad(p, b); }
API(mouse)      void x_mouse(int on, int dx, int dy, int b) { md_mouse(on, dx, -dy, b); }   /* у приставочной мыши вверх — плюс */
API(pend)       int  x_pend(int axis)          { return axis ? -ms.dy : ms.dx; }     /* движение мыши, которое игра ещё не прочла; вниз — плюс, как на экране */
API(sram)       u8  *x_sram(void)              { return md_sram(); }
API(sram_dirty) int  x_sram_dirty(void)        { return md_sram_dirty(); }
API(ram8)       int  x_ram8(u32 a)             { return md_ram8(a); }
API(ram16)      int  x_ram16(u32 a)            { return (s16)md_ram16(a); }
API(ram_w16)    void x_ram_w16(u32 a, int v)   { md_ram_w16(a, (u16)v); }
API(rom_w8)     void x_rom_w8(u32 a, int v)     { if (a < rom_size) { u16 *p = &rom[a >> 1]; *p = (u16)(a & 1 ? (*p & 0xFF00) | (v & 255) : (*p & 0x00FF) | (v & 255) << 8); } }      /* подписи кнопок у игрока */
API(overclock)  void x_overclock(int p)        { md_overclock(p); }
API(ym_clean)   void x_ym_clean(int on)        { md_ym_clean(on); }
API(state_size) u32  x_state_size(void)        { return md_state_size(); }
API(state_save) void x_state_save(void)        { md_state_save(stage); }
API(state_load) int  x_state_load(void)        { return md_state_load(stage); }
