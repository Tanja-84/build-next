/* chars.h — говорящие лица. */
#ifndef CHARS_H
#define CHARS_H
#include "types.h"
enum { CH_VELENA, CH_LORENZ, CH_ZHMYH, CH_SELIE, CH_OZRIK, CH_URGA, CH_COUNT, CH_AGATA, CH_GROB, CH_AELVIN, CH_MUTE, CH_MIRA, CH_OFFICER, CH_PEASANT, CH_OLDMAN, CH_SOLDIER, CH_ORC, CH_ELF, CH_MAGE, CH_ALIEN, CH_PIRATE, CH_PRIEST, CH_NEWS, CH_GOD, CH_N };
typedef struct { const char *name; s8 pitch; u8 timbre; } Char;                 /* голос лепета: сдвиг в полутонах и тембр */
extern const Char chars[CH_N];
void port_char(u8 who, u8 fr);                                /* портрет в T_PORT: 0 молчит, 1 говорит, 2 моргнул */
void blip_voice(u8 who, u8 c);
void talk_more(void); u8 script_next(void);
#endif
